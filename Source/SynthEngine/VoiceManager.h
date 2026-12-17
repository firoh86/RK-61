#pragma once

#include "MidiLearnMap.h"
#include <array>
#include <atomic>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>

#include "../Parameters/ParameterIDs.h"
#include "SynthVoice.h"

namespace rk61
{
// Ajustes globales que el procesador copia del APVTS en cada bloque.
struct GlobalSettings
{
    VelocityCurve velocityCurve = VelocityCurve::Normal;
    int   pitchBendRange = 2;           // semitonos
    VoiceMode voiceMode = VoiceMode::Poly;
    float glideTimeMs = 0.0f;
    GlideMode glideMode = GlideMode::Legato;
};

// Estado visible para la interfaz (escrito por el hilo de audio, leído por la UI).
struct MidiMonitorState
{
    std::atomic<int>   activeVoices { 0 };
    std::atomic<int>   lastNote { -1 };
    std::atomic<int>   lastVelocity { 0 };
    std::atomic<float> pedal { 0.0f };       // 0..1
    std::atomic<float> pitchBend { 0.0f };   // -1..1
    std::atomic<int>   modWheel { -1 };      // CC1 0..127 (-1 = nunca recibido)
    std::atomic<int>   cc74 { -1 };          // brillo: pendiente de pasar a la Macro 1 (-1 = nada nuevo)
    std::atomic<int>   cc71 { -1 };          // resonancia: pendiente de pasar a la Macro 2 (-1 = nada nuevo)
    std::atomic<int>   eventCounter { 0 };   // sube con cada mensaje MIDI recibido
    // Program Change (D-058): el dial y las flechas del GO:KEYS 3 lo envían al cambiar de sonido.
    std::atomic<int>   program { -1 };       // banco LSB × 128 + programa (-1 = nunca recibido)
    std::atomic<int>   programCounter { 0 }; // sube con cada Program Change
    // Clasificado aquí, mensaje a mensaje (un giro rápido puede mandar varios entre dos lecturas de la UI):
    std::atomic<int>   dialSteps { 0 };      // pasos del dial pendientes (+ siguiente, − anterior)
    std::atomic<int>   buttonValue { -1 };   // Program Change de un botón de categoría (salto o repetición)
    std::atomic<int>   buttonCounter { 0 };
    // Diagnóstico (D-059): último mensaje que el RK-61 aún no usa, para descubrir qué envía cada botón.
    // Se empaqueta en un entero: tipo (1 = CC, 2 = Program Change) · canal · número · valor.
    std::atomic<int>   lastOther { 0 };
    std::atomic<int>   lastNoteChannel { 0 }; // 1..16
};

// =====================================================================================
//  VoiceManager — reparte las notas entre 32 voces preasignadas.
//
//  · Poly: re-pulsar una tecla que suena reutiliza su voz; si no hay voces libres
//    roba con fundido de 4 ms, por este orden: voces en release → voces sostenidas
//    por el pedal → la voz más antigua.
//  · Mono: pila de notas (prioridad a la última), legato sin redisparar la envolvente.
//  · Glide: "Always" (siempre desde la última nota) o "Legato" (solo con tecla pulsada).
//  · Pedal CC64 continuo (medio pedal), pitch bend suavizado, CC120/121/123 y Panic.
//  · Nota con velocidad 0 = Note Off.
//  · No reserva memoria en el hilo de audio (todo se prepara en prepare()).
// =====================================================================================
class VoiceManager
{
public:
    void prepare (double sampleRate, int maxBlockSize);
    void reset();

    void setGlobalSettings (const GlobalSettings& newSettings);
    void setVoiceParams (const VoiceParams& newParams) noexcept
    {
        const float wheel = voiceParams.mod.wheel;   // la rueda es estado MIDI: no la pisa el procesador
        voiceParams = newParams;
        voiceParams.mod.wheel = wheel;
    }

    void handleMidiMessage (const juce::MidiMessage& message);
    // sendReso / sendRoom: envíos al espacio del piano, alineados con el principio del buffer (pueden ser nulos).
    void renderNextBlock (juce::AudioBuffer<float>& buffer, int startSample, int numSamples,
                          float* sendReso = nullptr, float* sendRoom = nullptr);
    // Para la resonancia por simpatía: ¿está pulsada la tecla? y el pedal actual (0..1).
    bool isKeyHeld (int note) const noexcept;
    float getPedal() const noexcept { return pedal; }

    // Silencia todo, suelta el pedal y centra el pitch bend.
    void panic();

    int getActiveVoiceCount() const noexcept;
    MidiMonitorState& getMonitor() noexcept { return monitor; }
    void setLearnMap (MidiLearnMap* map) noexcept { learnMap = map; }   // MIDI Learn (D-076); lo pone el procesador

private:
    void noteOn (int note, int velocity);
    void noteOff (int note);
    void setPedal (float value);
    void allNotesOff();
    void allSoundOff();

    void polyNoteOn (int note, float curvedVelocity);
    void monoNoteOn (int note, float curvedVelocity);
    void monoNoteOff (int note);

    SynthVoice& findVoiceToSteal();
    float curveVelocity (int velocity) const noexcept;
    int glideSamplesFor (bool anotherKeyHeld) const noexcept;
    bool anyKeyHeld() const noexcept;

    std::array<SynthVoice, maxVoices> voices;
    VoiceParams voiceParams;
    GlobalSettings settings;
    MidiMonitorState monitor;
    MidiLearnMap* learnMap = nullptr;

    double sampleRate = 44100.0;
    std::uint64_t ageCounter = 0;

    float pedal = 0.0f;
    float lastPlayedPitch = 60.0f;
    bool  hasLastPlayedPitch = false;

    // Rueda de modulación (CC1) 0..1, suavizada por bloque de render
    float modWheelTarget = 0.0f;
    int   bankLsb = 0;                       // CC32, llega antes del Program Change
    int   bankMsb = 0;                       // CC0
    int   lastProgram = -1;                  // para distinguir el dial (±1) de un botón (salto)

    // Pitch bend suavizado (semitonos)
    float bendTarget = 0.0f;
    float bendCurrent = 0.0f;
    float bendSmoothingCoef = 0.0f;
    float bendNormalised = 0.0f;      // -1..1, para recalcular si cambia el rango
    std::vector<float> bendBuffer;    // reservado en prepare()

    // Pila de notas del modo Mono
    static constexpr int monoStackSize = 16;
    std::array<int, monoStackSize> monoStack {};
    int monoStackCount = 0;
};
}
