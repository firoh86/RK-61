#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace rk61::dsp
{
// =====================================================================================
//  SafetyLimiter — limitador de pico estéreo enlazado con look-ahead (1,5 ms).
//
//  Cómo funciona (sin escalones de ganancia, que se oirían como clics):
//   1. Ganancia necesaria por muestra:  g = min (1, techo / pico).
//   2. Mínimo deslizante de g sobre la ventana de look-ahead.
//   3. Release suave (exponencial) cuando la ganancia puede volver a subir.
//   4. Media móvil de longitud = look-ahead: la ganancia baja en rampa y llega
//      al valor necesario justo cuando el pico sale de la línea de retardo.
//   La señal se retrasa lo mismo que el look-ahead → latencia = getLatencySamples().
//
//  Toda la memoria se reserva en prepare(); process() es apto para el hilo de audio.
//  Provisional hasta la Fase 3, donde se añaden indicador de reducción y ajustes.
// =====================================================================================
class SafetyLimiter
{
public:
    void prepare (double sampleRate, int maxChannels = 2, float ceilingDb = -0.3f,
                  float lookaheadMs = 1.5f, float releaseMs = 80.0f)
    {
        lookahead = std::max (1, (int) std::lround (lookaheadMs * 0.001 * sampleRate));
        ceiling = std::pow (10.0f, ceilingDb / 20.0f);
        releaseCoef = 1.0f - (float) std::exp (-1.0 / (releaseMs * 0.001 * sampleRate));

        delay.assign ((size_t) maxChannels, std::vector<float> ((size_t) lookahead, 0.0f));
        targets.assign ((size_t) lookahead, 1.0f);
        smoothed.assign ((size_t) lookahead, 1.0f);
        reset();
    }

    void reset()
    {
        for (auto& d : delay)
            std::fill (d.begin(), d.end(), 0.0f);
        std::fill (targets.begin(), targets.end(), 1.0f);
        std::fill (smoothed.begin(), smoothed.end(), 1.0f);
        pos = 0;
        released = 1.0f;
        boxSum = (double) lookahead;
        lastMinGain = 1.0f;
    }

    int getLatencySamples() const noexcept { return lookahead; }

    // Reducción máxima del último bloque (1 = sin reducción). Para el futuro medidor.
    float getLastMinGain() const noexcept { return lastMinGain; }

    void process (float* left, float* right, int numSamples) noexcept
    {
        float minGain = 1.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            const float inL = left[i];
            const float inR = right != nullptr ? right[i] : 0.0f;

            // 1) Ganancia necesaria para la muestra que ENTRA.
            const float peak = std::max (std::abs (inL), std::abs (inR));
            targets[(size_t) pos] = peak > ceiling ? ceiling / peak : 1.0f;

            // 2) Mínimo sobre la ventana de look-ahead.
            float windowMin = 1.0f;
            for (float t : targets)
                windowMin = std::min (windowMin, t);

            // 3) Release suave; las bajadas se aceptan enseguida (la rampa la hace el paso 4).
            released = windowMin < released ? windowMin : released + (windowMin - released) * releaseCoef;

            // 4) Media móvil → rampa de ataque sin escalones.
            boxSum += (double) released - (double) smoothed[(size_t) pos];
            smoothed[(size_t) pos] = released;
            const float gain = (float) (boxSum / (double) lookahead);

            // Línea de retardo: sale la muestra que entró hace 'lookahead' muestras.
            float& dL = delay[0][(size_t) pos];
            const float outL = dL;
            dL = inL;
            left[i] = outL * gain;

            if (right != nullptr && delay.size() > 1)
            {
                float& dR = delay[1][(size_t) pos];
                const float outR = dR;
                dR = inR;
                right[i] = outR * gain;
            }

            pos = (pos + 1) % lookahead;
            minGain = std::min (minGain, gain);
        }

        lastMinGain = minGain;
    }

private:
    int lookahead = 72;
    float ceiling = 0.966f;
    float releaseCoef = 0.001f;

    std::vector<std::vector<float>> delay;
    std::vector<float> targets;
    std::vector<float> smoothed;
    int pos = 0;
    float released = 1.0f;
    double boxSum = 72.0;
    float lastMinGain = 1.0f;
};
}
