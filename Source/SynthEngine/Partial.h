#pragma once

#include <array>
#include <atomic>
#include <cstdint>

#include "../Parameters/ParameterIDs.h"
#include "DSP/Envelope.h"
#include "DSP/Lfo.h"
#include "DSP/Oscillators.h"
#include "DSP/SvfFilter.h"
#include "FM/FmModel.h"
#include "Physical/EPianoModel.h"
#include "Physical/PianoModel.h"
#include "Physical/ModalModel.h"
#include "Physical/OrganModel.h"
#include "Physical/StringModel.h"

namespace rk61
{
// Voice drift (D-071): cada nota de una capa Analog nace con una pequeña desviación aleatoria (determinista, sale de la
// semilla de la nota) de afinación (±3 cents) y de cutoff (±5 %), como en los polisintetizadores analógicos. Sin mando:
// 1 = activo (por defecto), 0 = apagado (lo usan las pruebas, que miden alturas al cent).
inline std::atomic<float> voiceDriftAmount { 1.0f };

// Modulación común a todos los parciales (matriz, macros y rueda), por bloque.
struct ModulationParams
{
    struct Slot
    {
        ModSource source = ModSource::Off;
        ModDest   destination = ModDest::Cutoff;
        float     amount = 0.0f;           // -1..1
    };

    std::array<Slot, numModSlots> slots {};
    float wheel = 0.0f;                    // rueda de modulación 0..1 (suavizada)
    float macro1 = 0.0f, macro2 = 0.0f;    // 0..1
};

// Valores de un parcial, copiados del APVTS por el procesador en cada bloque.
struct PartialParams
{
    bool  active = false;
    float levelGain = 1.0f;          // lineal
    float pan = 0.0f;                // -1..1
    float tuneSemis = 0.0f;          // tune + fine/100

    dsp::Waveform wave = dsp::Waveform::Saw;
    float pulseWidth = 0.5f;
    int   unison = 1;
    float detuneCents = 15.0f;
    float spread = 0.5f;
    float syncSemis = 0.0f;          // hard sync: semitonos del esclavo sobre el maestro (0 = sin sync)

    dsp::FilterType filterType = dsp::FilterType::LP24;
    float cutoffHz = 8000.0f;
    float resonance = 0.15f;
    float filterEnvAmount = 0.0f;    // -1..1 → ±7 octavas
    float keyTrack = 0.5f;           // 0..1
    float velToCutoff = 0.0f;        // 0..1 → hasta +4 octavas
    float fltAttackMs = 5.0f, fltDecayMs = 600.0f, fltSustain = 0.0f, fltReleaseMs = 400.0f;

    float ampAttackMs = 2.0f, ampDecayMs = 800.0f, ampSustain = 0.6f, ampReleaseMs = 350.0f;
    float velToLevel = 1.0f;         // 0..1 → hasta 30 dB de rango dinámico

    dsp::LfoWave lfoWave = dsp::LfoWave::Sine;
    float lfoRateHz = 5.0f;
    float lfoDepth = 0.0f;
    LfoDest lfoDest = LfoDest::Pitch;
    float lfoDelayMs = 0.0f;
    float lfoWheel = 0.0f;           // profundidad extra con la rueda de modulación al máximo

    PartialMode mode = PartialMode::Analog;   // Fase 5: motor del parcial
    dsp::PianoParams piano;
    float pianoReso = 0.0f, pianoRoom = 0.0f;   // envíos al espacio del piano (Fase 12)
    dsp::FmParams fm;                // Fase 6
    dsp::EPianoParams ep;            // Fase 7
    dsp::StringParams str;           // Fase 9
    dsp::ModalParams md;             // Fase 11
    dsp::OrganParams organ;          // Fase 11b
};

// =====================================================================================
//  Partial — una capa de sonido dentro de la voz (modo Analog / 80s, Fase 2).
//
//  Cadena por muestra:
//    unison (1–7 osciladores desafinados y abiertos en estéreo) → filtro SVF estéreo
//    → envolvente de amplitud × nivel × velocidad × LFO de amplitud → panorama.
//  A ritmo de control (cada sub-bloque de ≤16 muestras): tono, LFO, cutoff.
//
//  En las fases 5–7 el parcial ganará los modos FM y Physical; la voz no cambia.
// =====================================================================================
class Partial
{
public:
    static constexpr int maxBlock = 16;   // tamaño máximo de sub-bloque de render()

    void prepare (double sampleRate);
    void reset();

    // hardStart = la voz estaba en silencio: fases, filtro y estados desde cero.
    void noteOn (int midiNote, float curvedVelocity, std::uint32_t seed, bool hardStart, const PartialParams& p);
    void setOrganPercussionArmed (bool armed) noexcept { ogPercArmed = armed; }
    void noteOff() noexcept;
    void reattack() noexcept;                    // legato que vuelve de un release
    void setReleaseScale (float scale) noexcept; // medio pedal / congelado

    bool isActive() const noexcept { return ampEnv.isActive() && (! pianoNote || piano.isAlive()) && (! fmNote || fm.isActive()) && (! epNote || epiano.isAlive()) && (! strNote || string.isAlive()) && (! mdNote || modal.isAlive()); }

    // Suma numSamples (≤ maxBlock) en left/right. pitchSemis = tono MIDI de la voz (con glide y bend).
    // mod = matriz de modulación, macros y rueda (la rueda también suma profundidad al LFO según p.lfoWheel).
    // sendReso / sendRoom: envíos al espacio del piano (pueden ser nulos).
    void render (float* left, float* right, int numSamples, float pitchSemis, const PartialParams& p,
                 const ModulationParams& mod, float* sendReso = nullptr, float* sendRoom = nullptr) noexcept;

private:
    void updateUnisonTables (const PartialParams& p) noexcept;

    double sampleRate = 48000.0;
    int   note = 60;
    float velocity = 1.0f;
    float velocityGain = 1.0f;

    dsp::Envelope ampEnv, filterEnv;
    dsp::SvfFilter filter;
    dsp::Lfo lfo;
    dsp::NoiseSource noise;

    // Motor Piano (Fase 5): solo se usa si la nota empezó en modo Piano.
    dsp::PianoModel piano;
    bool  pianoNote = false;
    dsp::FmModel fm;                                   // Motor FM (Fase 6)
    bool  fmNote = false;
    float driftSemis = 0.0f, driftCutoffOct = 0.0f;   // desviación de esta nota (voice drift)
    std::array<float, maxBlock> fmOut {};
    dsp::EPianoModel epiano;                           // Piano eléctrico (Fase 7)
    bool  epNote = false;
    dsp::StringModel string;                           // Cuerda pulsada (Fase 9)
    bool  strNote = false;
    dsp::ModalModel modal;                             // Percusión afinada (Fase 11)
    bool  mdNote = false;
    dsp::OrganModel organ;                             // Órgano (Fase 11b): sostiene mientras la envolvente lo haga
    bool  ogNote = false;
    float ogClick = 0.4f;
    std::uint32_t ogSeed = 1u;
    bool  ogPercArmed = true;
    float pianoRefSemis = 60.0f;                       // nota + afinación a la que se calculó el modelo
    std::array<float, maxBlock> pianoLeft {}, pianoRight {};
    // Timbre en Piano y E.Piano: estantería de agudos (±4 dB por octava de Timbre, D-056).
    float tiltLpL = 0.0f, tiltLpR = 0.0f, tiltCoef = 0.2f;

    std::array<double, maxUnison> phases {};
    std::array<double, maxUnison> syncPhases {};       // fase del oscilador esclavo (hard sync)
    std::array<float,  maxUnison> syncPending {};      // corrección PolyBLEP que cae en la muestra siguiente
    std::array<double, maxUnison> detuneRatio {};
    std::array<float,  maxUnison> gainLeft {}, gainRight {};
    int   cachedUnison = -1;
    float cachedDetune = -1.0f, cachedSpread = -1.0f;
};
}
