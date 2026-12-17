#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "../DSP/Envelope.h"

namespace rk61::dsp
{
// Número de operadores y algoritmos (D-036).
inline constexpr int fmNumOperators = 4;
inline constexpr int fmNumAlgorithms = 5;

struct FmOperatorParams
{
    float ratio = 1.0f;        // 0.25..16  múltiplo de la frecuencia de la nota
    float level = 0.0f;        // 0..1      portadora: volumen · modulador: índice de modulación
    float velSens = 0.5f;      // 0..1      cuánto sigue el nivel a la velocidad
    float attackMs = 1.0f, decayMs = 800.0f, sustain = 0.5f, releaseMs = 300.0f;
};

struct FmParams
{
    int   algorithm = 1;       // 0..4
    float feedback = 0.0f;     // 0..1  (operador 4 sobre sí mismo)
    float keyScale = 0.0f;     // 0..1  índice menor en las notas agudas (y mayor en las graves)
    std::array<FmOperatorParams, fmNumOperators> op {};
};

// Tabla de seno compartida (se crea al cargar el módulo, no en el hilo de audio).
struct FmSineTable
{
    static constexpr int size = 4096;
    std::array<float, size + 1> v {};
    FmSineTable()
    {
        for (int i = 0; i <= size; ++i)
            v[(size_t) i] = (float) std::sin (2.0 * 3.141592653589793 * i / size);
    }
};
inline const FmSineTable fmSineTable;

// =====================================================================================
//  FmModel — FM de 4 operadores (Fase 6), estilo DX.
//
//  Operadores numerados 1–4. El 4 es el de arriba de la cadena y lleva el feedback.
//  Algoritmos (> = modula a):
//    0  4>3>2>1             una portadora (1): bajos, brass, sonidos densos
//    1  4>3  +  2>1         dos pares (portadoras 1 y 3): piano eléctrico, campanas
//    2  (4>3, 2) > 1        3 y 2 modulan a 1: timbres tipo órgano o cuerda frotada
//    3  4, 3, 2 > 1         tres moduladores en una portadora: brillante, brass
//    4  4>3  +  2  +  1     tres portadoras: aditivo con un par FM
//
//  Cada operador es un seno de tabla (interpolado) con su ADSR. La fase del operador
//  modulado recibe el seno del modulador × su nivel × el índice máximo.
//  Sin asignaciones en el hilo de audio.
// =====================================================================================
class FmModel
{
public:
    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        for (auto& e : env)
            e.setSampleRate (sampleRate);
        reset();
    }

    void reset() noexcept
    {
        for (auto& e : env)
            e.reset();
        phase.fill (0.0);
        fbPrev1 = fbPrev2 = 0.0f;
        sounding = false;
    }

    void noteOn (int midiNote, float velocity, const FmParams& p) noexcept
    {
        note = midiNote;
        velocityNow = velocity;
        currentAlgorithm = std::clamp (p.algorithm, 0, fmNumAlgorithms - 1);
        for (int i = 0; i < fmNumOperators; ++i)
            opLevel[(size_t) i] = p.op[(size_t) i].level;
        const bool wasSilent = ! isActive();
        if (wasSilent)
        {
            phase.fill (0.0);
            fbPrev1 = fbPrev2 = 0.0f;
            for (auto& e : env)
                e.reset();
        }
        for (int i = 0; i < fmNumOperators; ++i)
        {
            const auto& o = p.op[(size_t) i];
            env[(size_t) i].setParameters (o.attackMs, o.decayMs, o.sustain, o.releaseMs);
            env[(size_t) i].noteOn();
        }
        sounding = true;
    }

    void noteOff() noexcept
    {
        for (auto& e : env)
            e.noteOff();
    }

    void reattack() noexcept
    {
        for (auto& e : env)
            if (e.isActive())
                e.noteOn();
    }

    void setReleaseScale (float scale) noexcept
    {
        for (auto& e : env)
            e.setReleaseScale (scale);
    }

    // Activo mientras alguna portadora siga sonando. Una portadora con sustain 0 que ya
    // se apagó (nivel ≈ 0 en la fase de sostenimiento) no cuenta: la voz se libera sola.
    bool isActive() const noexcept
    {
        if (! sounding)
            return false;
        for (int i = 0; i < fmNumOperators; ++i)
            if (isCarrier (currentAlgorithm, i) && opLevel[(size_t) i] > 1.0e-3f && alive (env[(size_t) i]))
                return true;
        return false;
    }

    // Mayor release entre las portadoras (ms): lo usa el parcial para su envolvente de puerta.
    static float maxCarrierReleaseMs (const FmParams& p) noexcept
    {
        float m = 1.0f;
        for (int i = 0; i < fmNumOperators; ++i)
            if (isCarrier (p.algorithm, i))
                m = std::max (m, p.op[(size_t) i].releaseMs);
        return m;
    }

    // Genera numSamples (≤ 16) muestras mono en out (sobrescribe).
    //  baseHz  = frecuencia de la nota (con bend, afinación, vibrato)
    //  indexMul = multiplicador del índice de modulación (matriz: FM Index)
    void render (float* out, int numSamples, double baseHz, float indexMul, const FmParams& p) noexcept
    {
        currentAlgorithm = std::clamp (p.algorithm, 0, fmNumAlgorithms - 1);

        // Ritmo de control: incrementos, amplitudes por operador (sin envolvente) e índice.
        const float keyFactor = std::clamp (std::exp2 (-p.keyScale * (float) (note - 60) / 18.0f), 0.25f, 2.0f);
        std::array<double, fmNumOperators> inc {};
        std::array<float, fmNumOperators> gain {};
        for (int i = 0; i < fmNumOperators; ++i)
        {
            const auto& o = p.op[(size_t) i];
            inc[(size_t) i] = baseHz * (double) o.ratio / sampleRate;
            const float vel = (1.0f - o.velSens) + o.velSens * velocityNow;
            float g = o.level * o.level * vel;
            if (! isCarrier (currentAlgorithm, i))
                g *= keyFactor * indexMul * maxIndexCycles;     // radianes/2π de modulación
            gain[(size_t) i] = g;
        }
        const float fbAmount = p.feedback * 0.4f;
        const int alg = currentAlgorithm;
        for (int i = 0; i < fmNumOperators; ++i)
            opLevel[(size_t) i] = p.op[(size_t) i].level;

        for (int s = 0; s < numSamples; ++s)
        {
            float e[fmNumOperators];
            float env4 = 0.0f;
            for (int i = 0; i < fmNumOperators; ++i)
            {
                const float ev = env[(size_t) i].process();
                if (i == 3) env4 = ev;
                e[i] = ev * gain[(size_t) i];
            }

            // Operador 4 (con feedback). Índices 0..3 = operadores 1..4.
            // Como en el DX7, lo que se realimenta es la salida del operador CON su envolvente (y sin nivel si el
            // operador está a 0): al caer la envolvente, el feedback se apaga y el operador vuelve a ser casi un seno.
            const float fb = fbAmount * 0.5f * (fbPrev1 + fbPrev2);
            const float raw4 = sine (phase[3], fb);
            const float fbOut = (opLevel[3] > 1.0e-3f ? raw4 * env4 : 0.0f);
            fbPrev2 = fbPrev1;
            fbPrev1 = fbOut;
            const float y4 = raw4 * e[3];

            float y3, y2, y1, o;
            switch (alg)
            {
                default:
                case 0:   // 4>3>2>1
                    y3 = sine (phase[2], y4) * e[2];
                    y2 = sine (phase[1], y3) * e[1];
                    y1 = sine (phase[0], y2) * e[0];
                    o = y1;
                    break;
                case 1:   // 4>3 + 2>1
                    y3 = sine (phase[2], y4) * e[2];
                    y2 = sine (phase[1], 0.0f) * e[1];
                    y1 = sine (phase[0], y2) * e[0];
                    o = y1 + y3;
                    break;
                case 2:   // (4>3, 2) > 1
                    y3 = sine (phase[2], y4) * e[2];
                    y2 = sine (phase[1], 0.0f) * e[1];
                    y1 = sine (phase[0], y3 + y2) * e[0];
                    o = y1;
                    break;
                case 3:   // 4, 3, 2 > 1
                    y3 = sine (phase[2], 0.0f) * e[2];
                    y2 = sine (phase[1], 0.0f) * e[1];
                    y1 = sine (phase[0], y4 + y3 + y2) * e[0];
                    o = y1;
                    break;
                case 4:   // 4>3 + 2 + 1
                    y3 = sine (phase[2], y4) * e[2];
                    y2 = sine (phase[1], 0.0f) * e[1];
                    y1 = sine (phase[0], 0.0f) * e[0];
                    o = y1 + y2 + y3;
                    break;
            }

            out[s] = o * outputScale;

            for (int i = 0; i < fmNumOperators; ++i)
            {
                phase[(size_t) i] += inc[(size_t) i];
                phase[(size_t) i] -= std::floor (phase[(size_t) i]);
            }
        }
    }

private:
    static constexpr float maxIndexCycles = 2.0f;   // índice máximo ≈ 4π rad con nivel 1
    static constexpr float outputScale = 0.7f;

    // Portadoras por algoritmo (índices 0..3 = operadores 1..4).
    static bool isCarrier (int algorithm, int opIndex) noexcept
    {
        switch (algorithm)
        {
            case 0: case 2: case 3: return opIndex == 0;
            case 1:                 return opIndex == 0 || opIndex == 2;
            default:                return opIndex <= 2;     // algoritmo 4: operadores 1, 2 y 3
        }
    }

    static bool alive (const Envelope& e) noexcept
    {
        if (e.getStage() == Envelope::Stage::Idle)
            return false;
        return ! (e.getStage() == Envelope::Stage::Sustain && e.getLevel() < 1.0e-4f);
    }

    // Seno de tabla con interpolación lineal. phase en ciclos [0,1); mod en ciclos.
    static float sine (double ph, float modCycles) noexcept
    {
        double p = ph + (double) modCycles;
        p -= std::floor (p);
        const double x = p * FmSineTable::size;
        const int i = (int) x;
        const float f = (float) (x - i);
        return fmSineTable.v[(size_t) i] + f * (fmSineTable.v[(size_t) i + 1] - fmSineTable.v[(size_t) i]);
    }

    double sampleRate = 48000.0;
    int note = 60;
    float velocityNow = 1.0f;
    int currentAlgorithm = 1;
    bool sounding = false;
    std::array<Envelope, fmNumOperators> env;
    std::array<double, fmNumOperators> phase {};
    std::array<float, fmNumOperators> opLevel {};      // nivel de cada operador (una portadora a 0 no mantiene la voz)
    float fbPrev1 = 0.0f, fbPrev2 = 0.0f;
};
}
