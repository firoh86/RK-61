#pragma once

#include <array>

#include "DelayLine.h"

namespace rk61::fx
{
// =====================================================================================
//  Chorus ochentero (inspirado en el ensemble BBD de los Juno).
//
//  · Una línea de retardo por canal, modulada por un LFO triangular; L y R en fase
//    opuesta → el sonido se abre en estéreo sin perder el centro.
//  · Modos: I (lento y amplio), II (más rápido e intenso), I+II (vibrato rápido y
//    superficial, el "brillo" del modo combinado).
//  · Paso bajo de ~9 kHz en la señal húmeda, como los circuitos BBD.
//  · setEnabled() hace un fundido de 30 ms: encender/apagar no produce clics.
//
//  Mismo efecto, mismo sitio del panel (D-067): además de los tres modos de chorus, dos modos más
//  que se eligen en el mismo desplegable:
//    · Phaser:  6 etapas de paso todo de 1.er orden que barren 250 Hz – 3,5 kHz con un LFO senoidal
//               (L y R desfasados 90°), con realimentación; Rate y Fdbk.
//    · Flanger: línea de 0,5 – 4,5 ms modulada con realimentación (peine); Rate y Fdbk.
//  En ambos, Mix 100 % = mitad seco, mitad efecto (la muesca más profunda).
// =====================================================================================
class Chorus
{
public:
    enum class Mode { I = 0, II = 1, Both = 2, Phaser = 3, Flanger = 4 };   // nuevos modos al final

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        lineL.prepare ((int) (0.02 * fs));
        lineR.prepare ((int) (0.02 * fs));
        lpL.setCutoff (9000.0f, fs);
        lpR.setCutoff (9000.0f, fs);
        wet.prepare (fs, 30.0f);
        reset();
    }

    void reset()
    {
        lineL.reset(); lineR.reset();
        lpL.reset(); lpR.reset();
        phase = 0.0;
        for (auto& s : ap) s = {};
        fbL = fbR = 0.0f;
        wet.setImmediate (enabled ? mix : 0.0f);
    }

    void setParameters (bool on, Mode newMode, float newMix, float newRateHz = 0.4f, float newFeedback = 0.5f) noexcept
    {
        enabled = on;
        mode = newMode;
        mix = newMix;
        rateHz = newRateHz;
        feedback = newFeedback;
        wet.setTarget (enabled ? mix : 0.0f);
    }

    void process (float* left, float* right, int numSamples) noexcept
    {
        if (! enabled && wet.current <= 0.0f && wet.remaining == 0)
            return;   // apagado y sin fundido pendiente: no gasta CPU

        if (mode == Mode::Phaser || mode == Mode::Flanger)
        {
            processSwept (left, right, numSamples);
            return;
        }

        // Parámetros de cada modo (frecuencia del LFO, retardo central y profundidad en ms)
        double rate = 0.513, centreMs = 3.5, depthMs = 1.85;
        if (mode == Mode::II)   { rate = 0.863; centreMs = 3.5; depthMs = 1.85; }
        if (mode == Mode::Both) { rate = 9.75;  centreMs = 3.3; depthMs = 0.25; }

        const double inc = rate / fs;
        const float centre = (float) (centreMs * 0.001 * fs);
        const float depth  = (float) (depthMs * 0.001 * fs);

        for (int i = 0; i < numSamples; ++i)
        {
            const float dryL = left[i];
            const float dryR = right != nullptr ? right[i] : dryL;

            phase += inc;
            if (phase >= 1.0) phase -= 1.0;
            const float tri = (float) (phase < 0.5 ? 4.0 * phase - 1.0 : 3.0 - 4.0 * phase);

            lineL.write (dryL);
            lineR.write (dryR);
            const float wL = lpL.process (lineL.read (centre + depth * tri));
            const float wR = lpR.process (lineR.read (centre - depth * tri));

            // Mezcla: con mix 0,5 → seco y húmedo a partes iguales (el clásico del Juno).
            // La compensación mantiene el volumen parecido con o sin chorus.
            const float m = wet.next();
            const float dryGain = 1.0f - 0.5f * m;
            left[i] = dryL * dryGain + wL * m;
            if (right != nullptr)
                right[i] = dryR * dryGain + wR * m;
        }
    }

private:
    // Phaser y flanger: comparten LFO, realimentación y mezcla.
    void processSwept (float* left, float* right, int numSamples) noexcept
    {
        const bool phaser = mode == Mode::Phaser;
        const double inc = std::clamp ((double) rateHz, 0.02, 12.0) / fs;
        const float fb = std::clamp (feedback, 0.0f, 0.9f) * (phaser ? 0.9f : 0.95f);
        const float logLo = std::log (250.0f), logHi = std::log (3500.0f);

        for (int i = 0; i < numSamples; ++i)
        {
            const float dryL = left[i];
            const float dryR = right != nullptr ? right[i] : dryL;

            phase += inc;
            if (phase >= 1.0) phase -= 1.0;
            const float lfoL = std::sin ((float) (6.283185307179586 * phase));
            const float lfoR = std::sin ((float) (6.283185307179586 * (phase + 0.25)));

            float wL, wR;
            if (phaser)
            {
                if ((i & 7) == 0)       // los coeficientes cambian despacio: basta cada 8 muestras
                {
                    apA[0] = allpassCoef (std::exp (logLo + (logHi - logLo) * (0.5f + 0.5f * lfoL)));
                    apA[1] = allpassCoef (std::exp (logLo + (logHi - logLo) * (0.5f + 0.5f * lfoR)));
                }
                wL = runAllpass (0, 0, dryL + fb * fbL, apA[0]);
                wR = runAllpass (1, 6, dryR + fb * fbR, apA[1]);
            }
            else
            {
                const float centre = (float) (2.5e-3 * fs), depth = (float) (2.0e-3 * fs);
                wL = lineL.read (centre + depth * lfoL);
                wR = lineR.read (centre + depth * lfoR);
                lineL.write (dryL + fb * lpL.process (wL));
                lineR.write (dryR + fb * lpR.process (wR));
            }
            fbL = std::clamp (wL, -4.0f, 4.0f);
            fbR = std::clamp (wR, -4.0f, 4.0f);

            // Mix 100 % = mitad seco + mitad efecto (muesca más profunda); el volumen no sube.
            const float g = 0.5f * wet.next();
            left[i] = dryL * (1.0f - g) + wL * g;
            if (right != nullptr)
                right[i] = dryR * (1.0f - g) + wR * g;
        }
    }

    float allpassCoef (float hz) const noexcept
    {
        const float t = std::tan (3.14159265f * std::min (hz, (float) (fs * 0.45)) / (float) fs);
        return (t - 1.0f) / (t + 1.0f);
    }

    // 6 etapas de paso todo de 1.er orden en serie (canal 0 usa ap[0..5], el 1 usa ap[6..11]).
    float runAllpass (int /*channel*/, int first, float x, float a) noexcept
    {
        for (int s = 0; s < 6; ++s)
        {
            const float y = a * x + ap[(size_t) (first + s)];
            ap[(size_t) (first + s)] = x - a * y;
            x = y;
        }
        return x;
    }

    double fs = 48000.0;
    float apA[2] { -0.5f, -0.5f };
    std::array<float, 12> ap {};
    float fbL = 0.0f, fbR = 0.0f;
    float rateHz = 0.4f, feedback = 0.5f;
    DelayLine lineL, lineR;
    OnePoleLP lpL, lpR;
    Smoothed wet;
    double phase = 0.0;

    bool  enabled = false;
    Mode  mode = Mode::I;
    float mix = 0.5f;
};
}
