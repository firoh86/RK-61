#pragma once

#include <cmath>

namespace rk61::fx
{
// =====================================================================================
//  Eq3 — ecualizador de 3 bandas con frecuencias fijas (D-013): solo ganancias.
//    Graves:  estantería a 120 Hz     Medios: campana a 1 kHz (Q 0,7)
//    Agudos:  estantería a 8 kHz      Rango: ±12 dB por banda
//  Siempre activo. Con las tres bandas a 0 dB no se procesa (cero coste, señal intacta).
//  Coeficientes RBJ, recalculados solo cuando cambia alguna ganancia.
// =====================================================================================
class Eq3
{
public:
    void prepare (double sampleRate) { fs = sampleRate; reset(); design(); }
    void reset() { for (auto& b : bands) b.resetState(); }

    void setGains (float lowDb, float midDb, float highDb) noexcept
    {
        if (std::abs (lowDb - gLow) < 1.0e-4f && std::abs (midDb - gMid) < 1.0e-4f && std::abs (highDb - gHigh) < 1.0e-4f)
            return;
        gLow = lowDb; gMid = midDb; gHigh = highDb;
        design();
    }

    void process (float* left, float* right, int numSamples) noexcept
    {
        const bool flat = std::abs (gLow) < 0.01f && std::abs (gMid) < 0.01f && std::abs (gHigh) < 0.01f;
        if (flat)
        {
            reset();   // al volver a usarse, empieza sin restos
            return;
        }

        for (int i = 0; i < numSamples; ++i)
        {
            float l = left[i];
            float r = right != nullptr ? right[i] : 0.0f;
            for (auto& b : bands)
            {
                l = b.process (l, 0);
                r = b.process (r, 1);
            }
            left[i] = l;
            if (right != nullptr)
                right[i] = r;
        }
    }

private:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        double z1[2] {}, z2[2] {};

        float process (float x, int ch) noexcept
        {
            const double y = b0 * x + z1[ch];
            z1[ch] = b1 * x - a1 * y + z2[ch];
            z2[ch] = b2 * x - a2 * y;
            return (float) y;
        }
        void resetState() noexcept { z1[0] = z1[1] = z2[0] = z2[1] = 0.0; }

        void set (double nb0, double nb1, double nb2, double a0, double na1, double na2) noexcept
        {
            b0 = nb0 / a0; b1 = nb1 / a0; b2 = nb2 / a0; a1 = na1 / a0; a2 = na2 / a0;
        }
    };

    void design() noexcept
    {
        constexpr double pi = 3.141592653589793;

        auto shelf = [this] (Biquad& bq, double f0, double gainDb, bool high)
        {
            const double A = std::pow (10.0, gainDb / 40.0);
            const double w0 = 2.0 * pi * f0 / fs, cw = std::cos (w0), sw = std::sin (w0);
            const double alpha = sw / 2.0 * std::sqrt (2.0);   // pendiente S = 1
            const double sA = 2.0 * std::sqrt (A) * alpha;
            if (! high)
                bq.set (A * ((A + 1) - (A - 1) * cw + sA), 2 * A * ((A - 1) - (A + 1) * cw), A * ((A + 1) - (A - 1) * cw - sA),
                        (A + 1) + (A - 1) * cw + sA, -2 * ((A - 1) + (A + 1) * cw), (A + 1) + (A - 1) * cw - sA);
            else
                bq.set (A * ((A + 1) + (A - 1) * cw + sA), -2 * A * ((A - 1) + (A + 1) * cw), A * ((A + 1) + (A - 1) * cw - sA),
                        (A + 1) - (A - 1) * cw + sA, 2 * ((A - 1) - (A + 1) * cw), (A + 1) - (A - 1) * cw - sA);
        };

        shelf (bands[0], 120.0, gLow, false);

        {   // campana a 1 kHz
            const double A = std::pow (10.0, gMid / 40.0);
            const double w0 = 2.0 * pi * 1000.0 / fs, cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * 0.7);
            bands[1].set (1 + alpha * A, -2 * cw, 1 - alpha * A, 1 + alpha / A, -2 * cw, 1 - alpha / A);
        }

        shelf (bands[2], 8000.0, gHigh, true);
    }

    double fs = 48000.0;
    Biquad bands[3];
    float gLow = 0.0f, gMid = 0.0f, gHigh = 0.0f;
};
}
