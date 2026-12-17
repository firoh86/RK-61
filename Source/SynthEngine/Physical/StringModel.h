#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>

namespace rk61::dsp
{
// Parámetros de la cuerda pulsada (los fija el parcial en cada bloque).
struct StringParams
{
    float pick = 0.5f;        // 0..1  dureza de la pulsación: dedo blando ↔ púa dura
    float position = 0.25f;   // 0..1  punto de pulsación: cerca del puente (brillante, fino) ↔ centro (redondo)
    float damping = 0.4f;     // 0..1  pérdida de agudos en cada vuelta: más = más apagado con el tiempo
    float decayScale = 1.0f;  // 0.25..3  multiplica el tiempo de caída
    float stiffness = 0.2f;   // 0..1  rigidez: armónicos agudos algo más altos (cuerda gruesa de bajo)
    float noise = 0.3f;       // 0..1  golpe del dedo o de la púa
};

// =====================================================================================
//  StringModel — cuerda pulsada por guía de ondas (Karplus-Strong ampliado, Fase 9).
//
//  Lazo:  línea de retardo (lectura fraccionaria Hermite cúbica, admite bend y glide)
//         → filtro de pérdidas (un polo: los agudos se apagan antes; Damping)
//         → dos pasatodo de dispersión (rigidez de la cuerda; Stiff)
//         → ganancia de lazo ρ calculada para el T60 de la nota (Decay).
//  Afinación exacta: se resta el retardo de fase real del filtro y de la dispersión a la
//  frecuencia de la nota.
//
//  Excitación (un periodo): ruido filtrado según Pick y la velocidad, pasado por un peine
//  que anula los armónicos en nodo con el punto de pulsación (Position). Golpe aparte (Noise).
//  Sin asignaciones en el hilo de audio: los buffers se reservan en prepare().
// =====================================================================================
class StringModel
{
public:
    static constexpr int bufferSize = 8192;     // potencia de 2: La0 a 96 kHz con 2 octavas de bend
    static constexpr int mask = bufferSize - 1;

    // Reserva los buffers aquí (fuera del hilo de audio): 48 KB por cuerda no caben en la pila
    // ni conviene que agranden cada voz.
    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        line.assign ((size_t) bufferSize, 0.0f);
        excite.assign ((size_t) bufferSize / 2, 0.0f);
        reset();
    }

    void reset() noexcept
    {
        std::fill (line.begin(), line.end(), 0.0f);
        alive = false;
        write = 0;
        lp1 = 0.0f;
        ap1x = ap1y = ap2x = ap2y = 0.0f;
        dcX = dcY = 0.0f;
        thumpEnv = 0.0f;
        exciteLeft = 0;
    }

    // levelVelocity: cuánto manda la velocidad en la fuerza de la pulsación (0 = siempre igual,
    // como el plectro de un clave; 1 = de suave a fuerte). Lo da Amp > Velocity del parcial (D-055).
    void noteOn (int note, float velocity, std::uint32_t seed, const StringParams& p, float levelVelocity = 1.0f) noexcept
    {
        if (line.empty())
            return;                                  // sin preparar

        const float v = std::clamp (velocity, 0.0f, 1.0f);
        f0 = 440.0 * std::exp2 ((note - 69) / 12.0);
        pitchRatio = 1.0;

        // Lazo vacío: cada nota es una pulsación nueva (como en un bajo, la cuerda se vuelve a pulsar).
        std::fill (line.begin(), line.end(), 0.0f);
        lp1 = 0.0f;
        ap1x = ap1y = ap2x = ap2y = 0.0f;
        dcX = dcY = 0.0f;
        write = 0;

        cachedDamping = cachedStiff = -1.0f;
        t60 = std::clamp (5.0 * std::pow (f0 / 55.0, -0.3) * p.decayScale, 0.15, 20.0);
        updateLoop (p, 0.0f);

        // ---- Excitación: un periodo de ruido filtrado + peine del punto de pulsación ----
        const int period = std::clamp ((int) std::lround (sampleRate / f0), 4, bufferSize / 2 - 4);
        std::uint32_t rng = seed * 2654435761u + 0x9e3779b9u;
        auto noise = [&rng]
        {
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            return (float) ((double) rng / 4294967296.0) * 2.0f - 1.0f;
        };

        // Paso bajo de la pulsación: dedo blando ≈ 4·f0, púa dura ≈ 9 kHz; la velocidad lo abre.
        const double hard = std::clamp ((double) p.pick * 0.7 + (double) v * 0.3, 0.0, 1.0);
        const double fcExc = std::clamp (4.0 * f0 * std::pow (9000.0 / (4.0 * f0), hard), 60.0, 0.45 * sampleRate);
        const float a = (float) std::exp (-6.283185307179586 * fcExc / sampleRate);
        float lp = 0.0f, lp2 = 0.0f;
        for (int i = 0; i < period; ++i)
        {
            lp = (1.0f - a) * noise() + a * lp;
            lp2 = (1.0f - a) * lp + a * lp2;          // dos polos: más suave con el dedo
            excite[(size_t) i] = lp2;
        }

        // Peine: x[n] − x[n − P]; P = posición × periodo (0,04 … 0,5).
        const int pos = std::max (1, (int) std::lround ((0.04 + 0.46 * std::clamp ((double) p.position, 0.0, 1.0)) * period));
        for (int i = period - 1; i >= pos; --i)
            excite[(size_t) i] -= excite[(size_t) (i - pos)];

        // Normalización a energía fija y escala por la velocidad.
        double e = 0.0, mean = 0.0;
        for (int i = 0; i < period; ++i) mean += excite[(size_t) i];
        mean /= period;
        for (int i = 0; i < period; ++i) { excite[(size_t) i] -= (float) mean; e += excite[(size_t) i] * excite[(size_t) i]; }
        const float norm = (float) (1.0 / std::sqrt (std::max (1.0e-12, e / period)));
        // Las cuerdas agudas reciben menos energía (periodo corto) y caen antes: ≈ +1,5 dB por octava sobre Do2.
        const float registerTrim = (float) std::pow (2.0, 0.25 * std::max (0.0, (note - 36) / 12.0));
        const float lv = std::clamp (levelVelocity, 0.0f, 1.0f);
        const float amp = (1.0f - 0.75f * lv * (1.0f - v)) * norm * 0.35f * registerTrim;
        for (int i = 0; i < period; ++i)
            excite[(size_t) i] *= amp;
        exciteLeft = period;
        excitePos = 0;

        // Golpe del dedo/púa: ruido grave muy corto.
        thumpEnv = 0.25f * std::clamp (p.noise, 0.0f, 1.0f) * v;
        thumpDecay = (float) std::exp (-1.0 / (0.006 * sampleRate));
        thumpLpCoef = (float) (1.0 - std::exp (-6.283185307179586 * (600.0 + 2500.0 * p.pick) / sampleRate));
        thumpLp = 0.0f;
        thumpRng = rng | 1u;

        dcCoef = (float) std::exp (-6.283185307179586 * 15.0 / sampleRate);
        silentBlocks = 0;
        alive = true;
    }

    // Altura en vivo, relativa a la nota original (bend, glide, vibrato).
    void setPitchRatio (double ratio) noexcept
    {
        if (std::abs (ratio - pitchRatio) < 1.0e-7)
            return;
        pitchRatio = ratio;
        updateDelay();
    }

    bool isAlive() const noexcept { return alive; }

    // timbreOctaves: destino Timbre de la matriz (±3): más = menos pérdidas (más brillante).
    // Sobrescribe out con n muestras (mono).
    void render (float* out, int n, const StringParams& p, float timbreOctaves) noexcept
    {
        if (! alive)
        {
            std::fill (out, out + n, 0.0f);
            return;
        }

        updateLoop (p, timbreOctaves);

        float peak = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            // Lectura fraccionaria (Hermite cúbica) a "delay" muestras.
            const double rp = (double) write - delay;
            const int i1 = (int) std::floor (rp);
            const float d = (float) (rp - i1);
            const float xm1 = line[(size_t) ((i1 - 1) & mask)], x0 = line[(size_t) (i1 & mask)];
            const float x1 = line[(size_t) ((i1 + 1) & mask)], x2 = line[(size_t) ((i1 + 2) & mask)];
            const float y = x0 + d * (0.5f * (x1 - xm1) + d * (xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2
                                                         + d * (0.5f * (x2 - xm1) + 1.5f * (x0 - x1))));

            // Pérdidas (un polo) y dispersión (dos pasatodo).
            lp1 = lossB * y + lossA * lp1;
            const float a1 = ap1Coef * lp1 + ap1x - ap1Coef * ap1y;
            ap1x = lp1; ap1y = a1;
            const float a2 = ap1Coef * a1 + ap2x - ap1Coef * ap2y;
            ap2x = a1; ap2y = a2;

            float in = a2 * rho;
            if (exciteLeft > 0)
            {
                in += excite[(size_t) excitePos++];
                --exciteLeft;
            }
            line[(size_t) write] = in;
            write = (write + 1) & mask;

            // Salida: la cuerda + golpe, sin continua.
            float o = y;
            if (thumpEnv > 1.0e-6f)
            {
                thumpRng ^= thumpRng << 13; thumpRng ^= thumpRng >> 17; thumpRng ^= thumpRng << 5;
                const float w = (float) ((double) thumpRng / 4294967296.0) * 2.0f - 1.0f;
                thumpLp += thumpLpCoef * (w - thumpLp);
                o += thumpLp * thumpEnv;
                thumpEnv *= thumpDecay;
            }
            const float ob = o - dcX + dcCoef * dcY;
            dcX = o; dcY = ob;
            out[i] = ob * outputScale;
            peak = std::max (peak, std::abs (y));
        }

        // Se libera sola cuando la cuerda ya no suena (−90 dB) y la excitación terminó.
        if (exciteLeft == 0 && peak < 3.0e-5f && thumpEnv < 1.0e-6f)
        {
            if (++silentBlocks > 8)
                alive = false;
        }
        else
            silentBlocks = 0;
    }

private:
    // Recalcula pérdidas, dispersión, ganancia de lazo y retardo (solo si algo cambió).
    void updateLoop (const StringParams& p, float timbreOctaves) noexcept
    {
        const float damping = std::clamp (p.damping * std::exp2 (-timbreOctaves / 1.5f), 0.0f, 0.95f);
        const float stiff = std::clamp (p.stiffness, 0.0f, 1.0f);
        if (std::abs (damping - cachedDamping) < 1.0e-4f && std::abs (stiff - cachedStiff) < 1.0e-4f)
            return;
        cachedDamping = damping;
        cachedStiff = stiff;

        // Pérdidas: y = b·x + a·y1, con ganancia 1 en continua. Más Damping = polo más alto.
        // Las notas agudas pierden menos por vuelta (cada vuelta es más corta).
        // El coeficiente se define a 48 kHz y se traslada a la frecuencia de muestreo real para que
        // la cuerda suene igual a cualquiera (hallazgo AUD-005).
        const double rel = std::clamp (f0 / 110.0, 0.25, 16.0);
        const double a48 = std::clamp (0.85 * (double) damping / std::pow (rel, 0.35), 0.0, 0.92);
        // Se busca el coeficiente que da la misma pérdida por vuelta en un armónico de referencia.
        auto mag = [] (double a, double w) { return (1.0 - a) / std::abs (1.0 - a * std::polar (1.0, -w)); };
        const double fRef = std::min (5.0 * f0, 9000.0);
        const double target = mag (a48, 6.283185307179586 * fRef / 48000.0), wRef = 6.283185307179586 * fRef / sampleRate;
        double lo = 0.0, hi = 0.999;
        for (int it = 0; it < 30; ++it)
        {
            const double mid = 0.5 * (lo + hi);
            if (mag (mid, wRef) > target) lo = mid; else hi = mid;   // más coeficiente = más pérdida
        }
        lossA = (float) (a48 < 1.0e-6 ? 0.0 : 0.5 * (lo + hi));
        lossB = 1.0f - lossA;
        // Dispersión: pasatodo con coeficiente negativo (más retardo en graves que en agudos, así que
        // los armónicos altos suben). Se limita en notas agudas para que quepa en el periodo.
        const double period = sampleRate / f0;
        const double dMax = std::max (1.0, (period - 5.0) / 3.0);
        const double aMax = (dMax - 1.0) / (dMax + 1.0);
        ap1Coef = (float) -std::min (0.92 * std::sqrt ((double) stiff), aMax);
        updateDelay();
    }

    void updateDelay() noexcept
    {
        const double f = f0 * pitchRatio;
        const double w = 6.283185307179586 * f / sampleRate;
        const std::complex<double> z1 = std::polar (1.0, -w);

        // Retardo de fase del filtro de pérdidas y de los dos pasatodo a la frecuencia de la nota.
        const std::complex<double> hLoss = (double) lossB / (1.0 - (double) lossA * z1);
        const std::complex<double> hAp = ((double) ap1Coef + z1) / (1.0 + (double) ap1Coef * z1);
        const double phase = std::arg (hLoss) + 2.0 * std::arg (hAp);
        const double filterDelay = -phase / w;

        delay = std::clamp (sampleRate / f - filterDelay, 3.0, (double) bufferSize - 4.0);

        // Ganancia de lazo para el T60: tras f·T60 vueltas, −60 dB (contando la del filtro en f0).
        const double perTrip = std::pow (10.0, -3.0 / (f * t60));
        rho = (float) (perTrip / std::max (1.0e-6, std::abs (hLoss)));
        rho = std::min (rho, 0.99999f);
    }

    static constexpr float outputScale = 0.68f;

    double sampleRate = 48000.0, f0 = 110.0, pitchRatio = 1.0, t60 = 3.0, delay = 400.0;
    bool alive = false;
    int write = 0, silentBlocks = 0;
    std::vector<float> line, excite;
    int exciteLeft = 0, excitePos = 0;

    float lossA = 0.3f, lossB = 0.7f, ap1Coef = 0.0f, rho = 0.999f;
    float lp1 = 0.0f, ap1x = 0.0f, ap1y = 0.0f, ap2x = 0.0f, ap2y = 0.0f;
    float cachedDamping = -1.0f, cachedStiff = -1.0f;
    float dcCoef = 0.998f, dcX = 0.0f, dcY = 0.0f;
    float thumpEnv = 0.0f, thumpDecay = 0.99f, thumpLp = 0.0f, thumpLpCoef = 0.1f;
    std::uint32_t thumpRng = 1u;
};
}
