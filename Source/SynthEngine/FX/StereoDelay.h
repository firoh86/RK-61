#pragma once

#include "DelayLine.h"

namespace rk61::fx
{
// =====================================================================================
//  StereoDelay — eco estéreo con realimentación filtrada.
//
//  · Tiempo en ms (10–2000). Al cambiarlo, el tiempo se desliza suavemente (como una
//    cinta), en vez de saltar con un clic.
//  · La realimentación pasa por un paso alto (150 Hz) y un paso bajo (5 kHz): cada
//    repetición es algo más oscura, como en los delays de los 80, y los graves no se
//    acumulan. Una saturación suave impide que se desboque con feedback alto.
//  · ON/OFF corta la ENTRADA: al apagar, los ecos que ya suenan se extinguen solos.
//  · Mezcla aditiva: la señal seca no baja al subir el delay (mejor para tocar).
// =====================================================================================
class StereoDelay
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        lineL.prepare ((int) (2.1 * fs));
        lineR.prepare ((int) (2.1 * fs));
        hpL.setCutoff (150.0f, fs);  hpR.setCutoff (150.0f, fs);
        lpL.setCutoff (5000.0f, fs); lpR.setCutoff (5000.0f, fs);
        send.prepare (fs, 20.0f);
        reset();
    }

    void reset()
    {
        lineL.reset(); lineR.reset();
        hpL.reset(); hpR.reset(); lpL.reset(); lpR.reset();
        currentDelay = targetDelay;
        snapTime = true;    // el primer ajuste tras preparar fija el tiempo sin deslizarlo
        send.setImmediate (enabled ? 1.0f : 0.0f);
        silentSamples = 1 << 30;
    }

    void setParameters (bool on, float timeMs, float newFeedback, float newMix) noexcept
    {
        enabled = on;
        targetDelay = std::clamp (timeMs, 10.0f, 2000.0f) * 0.001f * (float) fs;
        if (snapTime)
        {
            currentDelay = targetDelay;
            snapTime = false;
        }
        feedback = std::clamp (newFeedback, 0.0f, 0.95f);
        mix = newMix;
        send.setTarget (enabled ? 1.0f : 0.0f);
    }

    void process (float* left, float* right, int numSamples) noexcept
    {
        // Apagado, sin fundido pendiente y con la línea entera en silencio (más de un
        // ciclo de retardo sin nada que repetir): no gasta CPU.
        if (! enabled && send.current <= 0.0f && send.remaining == 0 && silentSamples > (int) (2.1 * fs))
            return;

        // Deslizamiento del tiempo: como mucho 1/8 de la diferencia por bloque de 64 muestras.
        const float glide = std::min (1.0f, (float) numSamples / 512.0f);

        for (int i = 0; i < numSamples; ++i)
        {
            if ((i & 63) == 0)
                currentDelay += (targetDelay - currentDelay) * glide;

            const float inL = left[i];
            const float inR = right != nullptr ? right[i] : inL;
            const float s = send.next();

            const float echoL = lineL.read (currentDelay);
            const float echoR = lineR.read (currentDelay);

            // Realimentación filtrada y saturada suavemente
            const float fbL = softClip (lpL.process (hpL.process (echoL)) * feedback);
            const float fbR = softClip (lpR.process (hpR.process (echoR)) * feedback);

            const float wL = inL * s + fbL, wR = inR * s + fbR;
            lineL.write (wL);
            lineR.write (wR);

            const bool audible = std::abs (wL) + std::abs (wR) + std::abs (echoL) + std::abs (echoR) > 1.0e-6f;
            silentSamples = audible ? 0 : std::min (silentSamples + 1, 1 << 30);   // sin desbordar

            left[i] = inL + echoL * mix;
            if (right != nullptr)
                right[i] = inR + echoR * mix;
        }
    }

private:
    static float softClip (float x) noexcept { return x / (1.0f + std::abs (x) * 0.25f); }

    double fs = 48000.0;
    DelayLine lineL, lineR;
    OnePoleHP hpL, hpR;
    OnePoleLP lpL, lpR;
    Smoothed send;

    bool  enabled = false;
    float targetDelay = 18000.0f, currentDelay = 18000.0f;
    float feedback = 0.35f, mix = 0.25f;
    int   silentSamples = 1 << 30;
    bool  snapTime = true;
};
}
