#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Parameters/ParameterLayout.h"
#include "Presets/PresetManager.h"
#include "SynthEngine/VoiceManager.h"
#include "SynthEngine/MidiLearnMap.h"
#include "SynthEngine/MasterFX.h"
#include "SynthEngine/Physical/PianoSpace.h"
#include "SynthEngine/DSP/SafetyLimiter.h"
#include "SynthEngine/DSP/LoudnessMeter.h"

namespace rk61
{
// =====================================================================================
//  PluginProcessor — corazón del RK-61 (Standalone y VST3).
//
//  Reglas del hilo de audio (processBlock):
//   · sin reservas de memoria, sin archivos, sin locks, sin tocar la UI;
//   · los parámetros se leen desde punteros atómicos del APVTS cacheados en el constructor;
//   · los mensajes MIDI se procesan con precisión de muestra.
// =====================================================================================
class PluginProcessor : public juce::AudioProcessor,
                        private juce::Timer
{
public:
    PluginProcessor();
    ~PluginProcessor() override { stopTimer(); }

    // --- AudioProcessor ---------------------------------------------------------------
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override        { return "RK-61"; }
    bool acceptsMidi() const override                    { return true; }
    bool producesMidi() const override                   { return false; }
    bool isMidiEffect() const override                   { return false; }
    double getTailLengthSeconds() const override         { return 0.0; }

    int getNumPrograms() override                        { return 1; }
    int getCurrentProgram() override                     { return 0; }
    void setCurrentProgram (int) override                {}
    const juce::String getProgramName (int) override     { return presetManager.getCurrentPresetName(); }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // --- Acceso para el editor y las herramientas ---------------------------------------
    juce::AudioProcessorValueTreeState& getState() noexcept     { return apvts; }
    PresetManager& getPresetManager() noexcept                  { return presetManager; }
    MidiMonitorState& getMidiMonitor() noexcept                 { return voiceManager.getMonitor(); }
    // MIDI Learn (D-076): CC y canal asignados a parámetros. Se guarda aparte de los presets, en
    // %APPDATA%\Rubikeys\RK-61\midi_map.xml, y vale para todos los presets.
    MidiLearnMap& getMidiMap() noexcept                         { return midiMap; }
    int getMapIndex (const juce::String& paramId) const;        // −1 si no existe
    std::unique_ptr<juce::XmlElement> createMidiMapXml() const;
    void loadMidiMapXml (const juce::XmlElement&);
    static juce::File getMidiMapFile();
    static inline bool persistMidiMap = true;                   // las pruebas lo apagan para no tocar el archivo del usuario

    // Atiende un Program Change pendiente (lo llama un temporizador a 20 Hz; público para las pruebas).
    void pollProgramChange();
    int getActiveVoiceCount() const noexcept                    { return voiceManager.getActiveVoiceCount(); }

    // Medidor de salida (pico + LUFS) y reducción del limitador, para la UI.
    dsp::LoudnessMeter& getOutputMeter() noexcept                { return outputMeter; }
    float takeLimiterReductionDb() noexcept
    {
        return -dsp::LoudnessMeter::gainToDb (limiterMinGain.exchange (1.0f, std::memory_order_relaxed));
    }

    // Osciloscopio de la UI: últimas muestras de la salida (mono), sin bloqueos.
    struct ScopeBuffer
    {
        static constexpr int size = 4096;   // potencia de 2
        std::array<float, size> data {};
        std::atomic<int> writePos { 0 };

        void push (const float* l, const float* r, int n) noexcept
        {
            int w = writePos.load (std::memory_order_relaxed);
            for (int i = 0; i < n; ++i)
            {
                data[(size_t) w] = r != nullptr ? 0.5f * (l[i] + r[i]) : l[i];
                w = (w + 1) & (size - 1);
            }
            writePos.store (w, std::memory_order_release);
        }

        // Copia las últimas n muestras (n ≤ size) en dest, de la más antigua a la más reciente.
        void copyLatest (float* dest, int n) const noexcept
        {
            const int w = writePos.load (std::memory_order_acquire);
            for (int i = 0; i < n; ++i)
                dest[i] = data[(size_t) ((w - n + i) & (size - 1))];
        }
    };
    const ScopeBuffer& getScope() const noexcept                { return scope; }

    // Pánico desde la UI: se ejecuta al principio del siguiente bloque de audio.
    void requestPanic() noexcept                                { panicRequested = true; }

    // --- Teclado en pantalla y transposición (hilo de mensajes → hilo de audio, sin bloqueos) ---
    static constexpr int maxTransposeOctaves = 3;
    void uiNoteOn (int note, int velocity) noexcept             { pushUiEvent ({ true, note, velocity }); }
    void uiNoteOff (int note) noexcept                          { pushUiEvent ({ false, note, 0 }); }
    void uiPitchBend (int value14) noexcept                     { uiPitchBendPending.store (juce::jlimit (0, 16383, value14), std::memory_order_relaxed); }

    // Transposición en octavas (−3 … +3). Afecta al teclado en pantalla y al MIDI de entrada.
    // Se aplica al pulsar la nota: la que ya suena se suelta con el valor con el que empezó.
    int getTransposeOctaves() const noexcept                    { return transposeOctaves.load (std::memory_order_relaxed); }
    void setTransposeOctaves (int octaves) noexcept             { transposeOctaves.store (juce::jlimit (-maxTransposeOctaves, maxTransposeOctaves, octaves), std::memory_order_relaxed); }

    // Notas que están pulsadas ahora (tal como se pulsan, antes de transponer): teclado MIDI real y
    // teclado en pantalla. Bits 0–63 en lo, 64–127 en hi. Lo lee la UI para iluminar las teclas.
    void getHeldNotes (juce::uint64& lo, juce::uint64& hi) const noexcept
    {
        lo = heldNotesLo.load (std::memory_order_relaxed);
        hi = heldNotesHi.load (std::memory_order_relaxed);
    }

    // Teclado en pantalla desplegado o recogido (solo de la sesión; no se guarda en los presets).
    bool isKeyboardVisible() const noexcept                     { return keyboardVisible.load(); }
    void setKeyboardVisible (bool shown) noexcept               { keyboardVisible.store (shown); }

private:
    // Program Change → preset siguiente / anterior (D-058). En el hilo de mensajes, nunca en el de audio.
    void timerCallback() override       { pollProgramChange(); }
    int lastProgramCounter = 0, lastProgram = -1;

    void updateParameters();

    // Cola de notas del teclado en pantalla (un solo productor: el hilo de mensajes).
    struct UiEvent { bool on = false; int note = 0; int velocity = 0; };
    static constexpr int uiFifoSize = 256;
    juce::AbstractFifo uiFifo { uiFifoSize };
    std::array<UiEvent, (size_t) uiFifoSize> uiEvents {};
    std::atomic<int> uiPitchBendPending { -1 };
    std::atomic<juce::uint64> heldNotesLo { 0 }, heldNotesHi { 0 };
    void setNoteHeld (int note, bool held) noexcept
    {
        auto& word = note < 64 ? heldNotesLo : heldNotesHi;
        const juce::uint64 bit = (juce::uint64) 1 << (note & 63);
        if (held) word.fetch_or (bit, std::memory_order_relaxed);
        else      word.fetch_and (~bit, std::memory_order_relaxed);
    }
    std::atomic<int> transposeOctaves { 0 };
    std::atomic<bool> keyboardVisible { true };
    std::array<int, 128> soundedNote {};    // nota que suena por cada nota recibida (−1 = ninguna, −2 = descartada)

    void pushUiEvent (UiEvent e) noexcept
    {
        int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
        uiFifo.prepareToWrite (1, start1, size1, start2, size2);
        if (size1 > 0)       uiEvents[(size_t) start1] = e;
        else if (size2 > 0)  uiEvents[(size_t) start2] = e;
        else                 return;                       // cola llena: se descarta
        uiFifo.finishedWrite (1);
    }
    void drainUiEvents();                                  // hilo de audio
    void handleIncomingMidi (const juce::MidiMessage&);    // transpone y envía al VoiceManager

    juce::AudioProcessorValueTreeState apvts;
    PresetManager presetManager { apvts };
    VoiceManager voiceManager;
    MidiLearnMap midiMap;
    std::vector<juce::RangedAudioParameter*> mappable;   // todos los parámetros, por índice del mapa
    std::map<juce::String, int> mapIndex;                // ID → índice (solo se lee tras el constructor)
    void saveMidiMapFile() const;

    // Punteros cacheados a los valores atómicos del APVTS
    std::atomic<float>* masterGainDb = nullptr;
    std::atomic<float>* velCurve = nullptr;
    std::atomic<float>* pbRange = nullptr;
    std::atomic<float>* voiceMode = nullptr;
    std::atomic<float>* glideTime = nullptr;
    std::atomic<float>* glideMode = nullptr;

    // Punteros de cada parcial (mismo orden que ParamIDs::P)
    struct PartialPointers
    {
        std::atomic<float>* active = nullptr;     std::atomic<float>* level = nullptr;
        std::atomic<float>* pan = nullptr;        std::atomic<float>* tune = nullptr;
        std::atomic<float>* fine = nullptr;
        std::atomic<float>* wave = nullptr;       std::atomic<float>* pulseWidth = nullptr;
        std::atomic<float>* unison = nullptr;     std::atomic<float>* detune = nullptr;
        std::atomic<float>* sync = nullptr;
        std::atomic<float>* spread = nullptr;
        std::atomic<float>* fltType = nullptr;    std::atomic<float>* cutoff = nullptr;
        std::atomic<float>* resonance = nullptr;  std::atomic<float>* fltEnv = nullptr;
        std::atomic<float>* keyTrack = nullptr;   std::atomic<float>* fltVel = nullptr;
        std::atomic<float>* fltA = nullptr;       std::atomic<float>* fltD = nullptr;
        std::atomic<float>* fltS = nullptr;       std::atomic<float>* fltR = nullptr;
        std::atomic<float>* ampA = nullptr;       std::atomic<float>* ampD = nullptr;
        std::atomic<float>* ampS = nullptr;       std::atomic<float>* ampR = nullptr;
        std::atomic<float>* ampVel = nullptr;
        std::atomic<float>* lfoWave = nullptr;    std::atomic<float>* lfoRate = nullptr;
        std::atomic<float>* lfoDepth = nullptr;   std::atomic<float>* lfoDest = nullptr;
        std::atomic<float>* lfoDelay = nullptr;   std::atomic<float>* lfoWheel = nullptr;
        std::atomic<float>* mode = nullptr;       std::atomic<float>* pnHard = nullptr;
        std::atomic<float>* pnDecay = nullptr;    std::atomic<float>* pnDetune = nullptr;
        std::atomic<float>* pnInharm = nullptr;   std::atomic<float>* pnThump = nullptr;
        std::atomic<float>* pnBody = nullptr;     std::atomic<float>* pnWidth = nullptr;
        std::atomic<float>* pnReso = nullptr;     std::atomic<float>* pnRoom = nullptr;
        std::atomic<float>* pnRevMix = nullptr;   std::atomic<float>* pnRevLen = nullptr;
        std::atomic<float>* fmAlg = nullptr;      std::atomic<float>* fmFb = nullptr;
        std::atomic<float>* fmKey = nullptr;
        std::atomic<float>* epType = nullptr;     std::atomic<float>* epBell = nullptr;
        std::atomic<float>* epBark = nullptr;     std::atomic<float>* epTone = nullptr;
        std::atomic<float>* epDecay = nullptr;    std::atomic<float>* epTremRate = nullptr;
        std::atomic<float>* epTremDepth = nullptr;
        std::atomic<float>* stPick = nullptr;     std::atomic<float>* stPos = nullptr;
        std::atomic<float>* stDamp = nullptr;     std::atomic<float>* stDecay = nullptr;
        std::atomic<float>* stStiff = nullptr;    std::atomic<float>* stNoise = nullptr;
        std::atomic<float>* mdType = nullptr;     std::atomic<float>* mdHard = nullptr;
        std::atomic<float>* mdDecay = nullptr;    std::atomic<float>* mdDamp = nullptr;
        std::atomic<float>* mdPos = nullptr;      std::atomic<float>* mdMotRate = nullptr;
        std::atomic<float>* mdMotDepth = nullptr;
        std::array<std::atomic<float>*, 9> ogDb {};
        std::atomic<float>* ogPerc = nullptr;     std::atomic<float>* ogPercFast = nullptr;
        std::atomic<float>* ogClick = nullptr;    std::atomic<float>* ogVib = nullptr;
        struct FmOp
        {
            std::atomic<float>* ratio = nullptr;  std::atomic<float>* level = nullptr;  std::atomic<float>* vel = nullptr;
            std::atomic<float>* a = nullptr;      std::atomic<float>* d = nullptr;
            std::atomic<float>* s = nullptr;      std::atomic<float>* r = nullptr;
        };
        std::array<FmOp, 4> fmOps;
    };
    std::array<PartialPointers, maxPartials> partialPointers;
    std::array<double, maxPartials> epTremPhase {};
    std::array<double, maxPartials> mdMotorPhase {};  // fase global del motor del modo Modal
    double ogScannerPhase = 0.0;                      // fase global del escáner del órgano   // fase global del trémolo del E.Piano (todas las voces en sincronía)

    // Efectos master
    struct FxPointers
    {
        std::atomic<float>* chorusOn = nullptr;  std::atomic<float>* chorusMode = nullptr;  std::atomic<float>* chorusMix = nullptr;
        std::atomic<float>* modRate = nullptr;   std::atomic<float>* modFeedback = nullptr;
        std::atomic<float>* delayOn = nullptr;   std::atomic<float>* delayTime = nullptr;   std::atomic<float>* delayFeedback = nullptr;
        std::atomic<float>* delayMix = nullptr;
        std::atomic<float>* reverbOn = nullptr;  std::atomic<float>* reverbSize = nullptr;  std::atomic<float>* reverbDecay = nullptr;
        std::atomic<float>* reverbTone = nullptr; std::atomic<float>* reverbMix = nullptr;
        std::atomic<float>* eqLow = nullptr;     std::atomic<float>* eqMid = nullptr;       std::atomic<float>* eqHigh = nullptr;
        std::atomic<float>* leslieOn = nullptr;  std::atomic<float>* leslieSpeed = nullptr; std::atomic<float>* leslieDrive = nullptr;
        std::atomic<float>* leslieMix = nullptr;  std::atomic<float>* drive = nullptr;
    } fxPointers;
    MasterFX masterFx;
    // Espacio del piano (Fase 12, D-061): resonancia por simpatía/pedal y sala, con envíos de las notas.
    dsp::PianoSpace pianoSpace;
    std::vector<float> sendReso, sendRoom;

    // Modulación: macros + matriz
    std::atomic<float>* macro1 = nullptr;
    std::atomic<float>* macro2 = nullptr;
    struct ModSlotPointers { std::atomic<float>* source = nullptr; std::atomic<float>* destination = nullptr; std::atomic<float>* amount = nullptr; };
    std::array<ModSlotPointers, numModSlots> modPointers;
    VoiceParams voiceParams;   // reutilizado en cada bloque (sin reservas)

    juce::LinearSmoothedValue<float> masterGain;
    dsp::SafetyLimiter limiter;
    dsp::LoudnessMeter outputMeter;
    ScopeBuffer scope;
    std::atomic<float> limiterMinGain { 1.0f };
    std::atomic<bool> panicRequested { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginProcessor)
};
}
