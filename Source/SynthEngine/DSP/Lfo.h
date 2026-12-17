#pragma once

#include <cmath>
#include <cstdint>

namespace rk61::dsp
{
// =====================================================================================
//  LFO por voz (se reinicia en cada nota: vibrato y barridos predecibles al tocar).
//
//  · Formas: Sine, Triangle, Saw, Square, S&H (muestreo y retención aleatorio).
//  · Salida bipolar -1..1, multiplicada por el fundido de entrada (delay), como en
//    los sintes de los 80: durante la primera mitad de 'delayMs' no hay efecto y en la
//    segunda mitad entra en rampa hasta su valor completo.
//  · Se avanza a ritmo de control: advance (numSamples) una vez por sub-bloque.
// =====================================================================================
enum class LfoWave { Sine = 0, Triangle = 1, Saw = 2, Square = 3, SampleHold = 4 };

class Lfo
{
public:
    void prepare (double sampleRate) noexcept { fs = sampleRate; }

    void noteOn (std::uint32_t randomSeed) noexcept
    {
        phase = 0.0;
        elapsedSamples = 0.0;
        rng = randomSeed != 0 ? randomSeed : 0x2545f491u;
        held = nextRandom();
    }

    // Avanza numSamples y devuelve el valor (-1..1) ya con el fundido de entrada.
    float advance (int numSamples, LfoWave wave, float rateHz, float delayMs) noexcept
    {
        phase += rateHz * numSamples / fs;
        if (phase >= 1.0)
        {
            phase -= std::floor (phase);
            if (wave == LfoWave::SampleHold)
                held = nextRandom();
        }

        elapsedSamples += numSamples;
        // Retardo clásico: la primera mitad sin efecto, la segunda entra en rampa.
        const double half = delayMs * 0.0005 * fs;
        const float fade = half <= 1.0 ? 1.0f : (float) std::fmax (0.0, std::fmin (1.0, (elapsedSamples - half) / half));

        return value (wave) * fade;
    }

private:
    float value (LfoWave wave) const noexcept
    {
        switch (wave)
        {
            case LfoWave::Sine:       return (float) std::sin (6.283185307179586 * phase);
            case LfoWave::Triangle:   return (float) (phase < 0.5 ? 4.0 * phase - 1.0 : 3.0 - 4.0 * phase);
            case LfoWave::Saw:        return (float) (2.0 * phase - 1.0);
            case LfoWave::Square:     return phase < 0.5 ? 1.0f : -1.0f;
            case LfoWave::SampleHold: return held;
        }
        return 0.0f;
    }

    float nextRandom() noexcept
    {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        return (float) ((double) rng / 2147483647.5 - 1.0);
    }

    double fs = 48000.0;
    double phase = 0.0;
    double elapsedSamples = 0.0;
    std::uint32_t rng = 0x2545f491u;
    float held = 0.0f;
};
}
