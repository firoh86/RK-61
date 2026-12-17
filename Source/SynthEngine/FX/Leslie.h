#pragma once

#include <cmath>

#include "DelayLine.h"

namespace rk61::fx
{
// =====================================================================================
//  Leslie — altavoz rotativo (Fase 11b, D-054).
//
//  Entrada mono (como el Leslie real) → previo de válvulas (Drive, saturación suave)
//  → cruce a 800 Hz:
//     · Bocina (agudos): rotor ligero; Doppler marcado (retardo modulado) + modulación de amplitud.
//     · Tambor (graves): rotor pesado; sobre todo modulación de amplitud, poco Doppler.
//  Dos micrófonos a ±90° dan el estéreo. Cada rotor acelera y frena con su propia inercia
//  (bocina ≈ 0,8 s, tambor ≈ 3,5 s): el cambio Lento ↔ Rápido "sube" y "baja" como el real.
//  Velocidades: bocina 0,8 / 6,7 Hz · tambor 0,67 / 5,9 Hz.
//  Encender/apagar con fundido (sin clics). Memoria reservada en prepare().
// =====================================================================================
class Leslie
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        hornLine.prepare ((int) (0.004 * fs));
        drumLine.prepare ((int) (0.004 * fs));
        cross.setCutoff (800.0f, fs);
        wet.prepare (fs, 40.0f);
        reset();
    }

    void reset()
    {
        hornLine.reset();
        drumLine.reset();
        cross.reset();
        hornPhase = 0.0;
        drumPhase = 0.25;
        hornRate = slowHorn;
        drumRate = slowDrum;
        wet.setImmediate (enabled ? mix : 0.0f);
    }

    // fast: velocidad pedida (Lento/Rápido); drive 0..1; mix 0..1.
    void setParameters (bool on, bool fast, float newDrive, float newMix) noexcept
    {
        enabled = on;
        wantFast = fast;
        drive = newDrive;
        mix = newMix;
        wet.setTarget (enabled ? mix : 0.0f);
    }

    void process (float* left, float* right, int numSamples) noexcept
    {
        if (! enabled && wet.current <= 0.0f && wet.remaining == 0)
        {
            // Apagado: los rotores siguen su inercia "en silencio" para no saltar al encender.
            hornRate = wantFast ? fastHorn : slowHorn;
            drumRate = wantFast ? fastDrum : slowDrum;
            return;
        }

        const double hornTarget = wantFast ? fastHorn : slowHorn;
        const double drumTarget = wantFast ? fastDrum : slowDrum;
        const double hornCoef = 1.0 - std::exp (-1.0 / (0.8 * fs / 4.0));   // inercia: ~0,8 s hasta la velocidad
        const double drumCoef = 1.0 - std::exp (-1.0 / (3.5 * fs / 4.0));

        // Previo: ganancia y compensación para que subir Drive ensucie sin disparar el volumen.
        // Compensación: a un nivel de referencia (valor eficaz típico de un preset de órgano, ≈ 0,12) la
        // ganancia total es 1, así que encender el Leslie o subir Drive ensucia sin subir el volumen.
        const float preGain = 1.0f + 7.0f * drive * drive;
        const float postGain = 0.12f / std::tanh (0.12f * preGain);

        const float hornCentre = (float) (0.0012 * fs), hornDepth = (float) (0.00045 * fs);
        const float drumCentre = (float) (0.0012 * fs), drumDepth = (float) (0.00008 * fs);
        constexpr double twoPi = 6.283185307179586;

        for (int i = 0; i < numSamples; ++i)
        {
            const float dryL = left[i];
            const float dryR = right != nullptr ? right[i] : dryL;
            float x = 0.5f * (dryL + dryR);

            if (drive > 0.001f)
                x = std::tanh (x * preGain) * postGain;

            const float low = cross.process (x);
            const float high = x - low;

            hornRate += (hornTarget - hornRate) * hornCoef;
            drumRate += (drumTarget - drumRate) * drumCoef;
            hornPhase += hornRate / fs; hornPhase -= std::floor (hornPhase);
            drumPhase += drumRate / fs; drumPhase -= std::floor (drumPhase);

            hornLine.write (high);
            drumLine.write (low);

            // Micrófono izquierdo a −90°, derecho a +90°.
            const double ha = twoPi * hornPhase, da = twoPi * drumPhase;
            const float hsL = (float) std::sin (ha - 1.5707963), hsR = (float) std::sin (ha + 1.5707963);
            const float dsL = (float) std::sin (da - 1.5707963), dsR = (float) std::sin (da + 1.5707963);

            const float hL = hornLine.read (hornCentre + hornDepth * hsL) * (1.0f + 0.45f * hsL);
            const float hR = hornLine.read (hornCentre + hornDepth * hsR) * (1.0f + 0.45f * hsR);
            const float dL = drumLine.read (drumCentre + drumDepth * dsL) * (1.0f + 0.25f * dsL);
            const float dR = drumLine.read (drumCentre + drumDepth * dsR) * (1.0f + 0.25f * dsR);

            const float m = wet.next();
            left[i] = dryL * (1.0f - m) + (hL + dL) * m;
            if (right != nullptr)
                right[i] = dryR * (1.0f - m) + (hR + dR) * m;
        }
    }

    double getHornRate() const noexcept { return hornRate; }

private:
    static constexpr double slowHorn = 0.8, fastHorn = 6.7, slowDrum = 0.67, fastDrum = 5.9;

    double fs = 48000.0;
    DelayLine hornLine, drumLine;
    OnePoleLP cross;
    Smoothed wet;
    double hornPhase = 0.0, drumPhase = 0.25, hornRate = slowHorn, drumRate = slowDrum;

    bool  enabled = false, wantFast = false;
    float drive = 0.0f, mix = 1.0f;
};
}
