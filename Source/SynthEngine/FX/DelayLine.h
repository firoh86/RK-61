#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace rk61::fx
{
// =====================================================================================
//  DelayLine — línea de retardo circular con lectura fraccional (interpolación de Hermite).
//  La memoria se reserva en prepare(); write()/read() son aptos para el hilo de audio.
// =====================================================================================
class DelayLine
{
public:
    void prepare (int maxDelaySamples)
    {
        // Potencia de 2 para poder envolver con una máscara (rápido).
        int size = 1;
        while (size < maxDelaySamples + 4)
            size <<= 1;
        buffer.assign ((size_t) size, 0.0f);
        mask = size - 1;
        writePos = 0;
    }

    void reset() { std::fill (buffer.begin(), buffer.end(), 0.0f); writePos = 0; }

    void write (float x) noexcept
    {
        buffer[(size_t) writePos] = x;
        writePos = (writePos + 1) & mask;
    }

    // Lee x[n - delaySamples] (delaySamples ≥ 1), siendo x[n] lo último escrito con write().
    float read (float delaySamples) const noexcept
    {
        const float d = std::max (1.0f, delaySamples);
        const int   i = (int) d;
        const float f = d - (float) i;

        const int base = writePos - 1 - i;
        const float y0 = at (base + 1), y1 = at (base), y2 = at (base - 1), y3 = at (base - 2);

        // Hermite de 4 puntos (y1 = muestra entera, y2 = la siguiente más antigua)
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }

    // Lectura entera (más barata) para retardos fijos.
    float readInt (int delaySamples) const noexcept { return at (writePos - 1 - std::max (1, delaySamples)); }

private:
    float at (int index) const noexcept { return buffer[(size_t) (index & mask)]; }

    std::vector<float> buffer;
    int mask = 0;
    int writePos = 0;
};

// Filtro de un polo (paso bajo) para amortiguar agudos en realimentaciones.
struct OnePoleLP
{
    float a = 0.5f, z = 0.0f;

    void setCutoff (float hz, double sampleRate) noexcept
    {
        a = 1.0f - (float) std::exp (-2.0 * 3.141592653589793 * std::min ((double) hz, sampleRate * 0.45) / sampleRate);
    }
    float process (float x) noexcept { z += a * (x - z); return z; }
    void reset() noexcept { z = 0.0f; }
};

// Paso alto de un polo (quita graves acumulados en la realimentación).
struct OnePoleHP
{
    OnePoleLP lp;
    void setCutoff (float hz, double sampleRate) noexcept { lp.setCutoff (hz, sampleRate); }
    float process (float x) noexcept { return x - lp.process (x); }
    void reset() noexcept { lp.reset(); }
};

// Valor suavizado lineal por muestra (para ganancias y tiempos).
struct Smoothed
{
    float current = 0.0f, target = 0.0f, step = 0.0f;
    int   remaining = 0, length = 1;

    void prepare (double sampleRate, float timeMs) noexcept { length = std::max (1, (int) (timeMs * 0.001 * sampleRate)); }
    void setImmediate (float v) noexcept                    { current = target = v; remaining = 0; }

    void setTarget (float v) noexcept
    {
        if (std::abs (v - target) < 1.0e-7f) return;
        target = v;
        remaining = length;
        step = (target - current) / (float) length;
    }

    float next() noexcept
    {
        if (remaining > 0)
        {
            current += step;
            if (--remaining == 0) current = target;
        }
        return current;
    }
};
}
