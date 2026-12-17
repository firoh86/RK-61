#pragma once

#include <array>
#include <functional>
#include "DelayLine.h"

namespace rk61::fx
{
// =====================================================================================
//  Reverb FDN (red de retardos con realimentación) de 8 líneas.
//
//  Entrada → predelay 12 ms → 4 difusores all-pass → 8 líneas de retardo mezcladas con
//  una matriz de Hadamard (energía constante) → salida estéreo decorrelada.
//
//  · Size: escala las longitudes de las líneas (habitación pequeña ↔ sala grande).
//  · Decay: tiempo de reverberación RT60 en segundos (0,3–10 s), exacto por línea.
//  · Tone: amortiguación de agudos en la realimentación (oscura ↔ brillante).
//  · Las líneas se modulan muy levemente (±0,25 ms, ritmos distintos) para que las
//    colas largas no suenen metálicas: importante en pads y pianos.
//  · ON/OFF corta la ENTRADA: al apagar, la cola se extingue sola, sin cortes.
// =====================================================================================
class Reverb
{
public:
    static constexpr int numLines = 8;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        predelay.prepare ((int) (0.05 * fs));
        for (auto& ap : diffusers)
            ap.line.prepare ((int) (0.02 * fs));
        for (auto& l : lines)
            l.prepare ((int) (0.25 * fs));
        send.prepare (fs, 20.0f);

        const float diffMs[4] = { 4.77f, 3.59f, 12.73f, 9.31f };
        for (int k = 0; k < 4; ++k)
            diffusers[(size_t) k].delay = std::max (1, (int) (diffMs[k] * 0.001 * fs));

        reset();
        updateCoefficients();
    }

    void reset()
    {
        predelay.reset();
        for (auto& ap : diffusers) ap.line.reset();
        for (auto& l : lines) l.reset();
        for (auto& d : damping) d.reset();
        lfoPhase = 0.0;
        send.setImmediate (enabled ? 1.0f : 0.0f);
        silentSamples = 1 << 30;
    }

    void setParameters (bool on, float newSize, float decaySeconds, float newTone, float newMix) noexcept
    {
        enabled = on;
        mix = newMix;
        send.setTarget (enabled ? 1.0f : 0.0f);

        const std::equal_to<float> same;
        if (! same (newSize, size) || ! same (decaySeconds, rt60) || ! same (newTone, tone))
        {
            size = newSize;
            rt60 = std::clamp (decaySeconds, 0.3f, 10.0f);
            tone = newTone;
            updateCoefficients();
        }
    }

    void process (float* left, float* right, int numSamples) noexcept
    {
        if (! enabled && send.current <= 0.0f && send.remaining == 0 && silentSamples > (int) (0.5 * fs))
            return;

        constexpr double twoPi = 6.283185307179586;
        const float modDepth = (float) (0.00025 * fs);

        for (int i = 0; i < numSamples; ++i)
        {
            const float inL = left[i];
            const float inR = right != nullptr ? right[i] : inL;
            const float s = send.next();

            // Entrada mono → predelay → difusores
            predelay.write ((inL + inR) * 0.5f * s);
            float x = predelay.readInt (predelayLength);
            for (auto& ap : diffusers)
                x = ap.process (x, 0.6f);

            // Modulación lenta (se actualiza cada 32 muestras)
            if ((i & 31) == 0)
            {
                lfoPhase += 32.0 / fs;
                if (lfoPhase > 1000.0) lfoPhase -= 1000.0;
                for (int k = 0; k < numLines; ++k)
                    modOffset[(size_t) k] = modDepth * (float) std::sin (twoPi * (0.31 + 0.071 * k) * lfoPhase + k * 0.9);
            }

            // Lectura de las 8 líneas + amortiguación
            std::array<float, numLines> y {};
            for (int k = 0; k < numLines; ++k)
                y[(size_t) k] = damping[(size_t) k].process (lines[(size_t) k].read (lengths[(size_t) k] + modOffset[(size_t) k]));

            // Salida estéreo: combinaciones distintas de las líneas (decorreladas)
            const float wetL = (y[0] - y[1] + y[2] - y[3] + y[4] - y[5] + y[6] - y[7]) * outputGain;
            const float wetR = (y[0] + y[1] - y[2] - y[3] + y[4] + y[5] - y[6] - y[7]) * outputGain;

            // Matriz de Hadamard 8×8 (transformada rápida, normalizada) + ganancia de decaimiento
            hadamard8 (y);
            for (int k = 0; k < numLines; ++k)
            {
                const float injected = x * ((k & 1) ? -0.5f : 0.5f);
                lines[(size_t) k].write (y[(size_t) k] * gains[(size_t) k] + injected);
            }

            left[i] = inL + wetL * mix;
            if (right != nullptr)
                right[i] = inR + wetR * mix;

            const bool audible = std::abs (x) + std::abs (wetL) + std::abs (wetR) > 1.0e-6f;
            silentSamples = audible ? 0 : std::min (silentSamples + 1, 1 << 30);
        }
    }

private:
    struct Allpass
    {
        DelayLine line;
        int delay = 100;

        float process (float x, float g) noexcept
        {
            const float delayed = line.readInt (delay);
            const float v = x + g * delayed;
            line.write (v);
            return delayed - g * v;
        }
    };

    static void hadamard8 (std::array<float, numLines>& v) noexcept
    {
        for (int h = 1; h < numLines; h <<= 1)
            for (int i = 0; i < numLines; i += h << 1)
                for (int j = i; j < i + h; ++j)
                {
                    const float a = v[(size_t) j], b = v[(size_t) (j + h)];
                    v[(size_t) j] = a + b;
                    v[(size_t) (j + h)] = a - b;
                }
        constexpr float norm = 0.35355339f;   // 1/√8
        for (auto& x : v) x *= norm;
    }

    void updateCoefficients() noexcept
    {
        const float baseMs[numLines] = { 31.71f, 37.11f, 40.23f, 44.14f, 48.73f, 53.39f, 58.29f, 65.37f };
        const float scale = 0.5f + 1.5f * std::clamp (size, 0.0f, 1.0f);

        for (int k = 0; k < numLines; ++k)
        {
            lengths[(size_t) k] = baseMs[k] * scale * 0.001f * (float) fs;
            // Ganancia para caer 60 dB en rt60 segundos: g = 10^(-3·L / (RT60·fs))
            gains[(size_t) k] = std::pow (10.0f, -3.0f * lengths[(size_t) k] / (rt60 * (float) fs));
            damping[(size_t) k].setCutoff (1500.0f * std::exp2 (3.4f * std::clamp (tone, 0.0f, 1.0f)), fs);
        }

        predelayLength = std::max (1, (int) (0.012 * fs));
    }

    double fs = 48000.0;
    DelayLine predelay;
    std::array<Allpass, 4> diffusers;
    std::array<DelayLine, numLines> lines;
    std::array<OnePoleLP, numLines> damping;
    std::array<float, numLines> lengths {}, gains {}, modOffset {};
    int predelayLength = 576;
    double lfoPhase = 0.0;
    Smoothed send;

    static constexpr float outputGain = 0.3f;

    bool  enabled = false;
    float size = 0.5f, rt60 = 2.0f, tone = 0.6f, mix = 0.2f;
    int   silentSamples = 1 << 30;
};
}
