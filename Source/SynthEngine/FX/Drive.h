#pragma once

#include <cmath>

namespace rk61::fx
{
// =====================================================================================
//  Drive — saturación del master (D-072). Primera etapa de la cadena (antes del Leslie).
//
//  tanh asimétrico (armónicos pares e impares) con sobremuestreo 2× (Butterworth de 4.º
//  orden antes y después, para que los agudos no se plieguen), paso bajo que cierra con el
//  Drive y compensación de nivel: un acorde típico (≈ 0,12 RMS) suena igual de fuerte con
//  Drive 0 y con Drive 100 %, así que el mando da carácter, no volumen.
//  Con Drive = 0 no procesa y no cuesta nada. Sin memoria dinámica.
// =====================================================================================
class Drive
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        designButterworth4 (0.45 * fs, 2.0 * fs);
        smooth = 1.0f - std::exp (-1.0f / (0.02f * (float) fs));      // ≈ 20 ms
        dcCoef = 1.0f - 2.0f * 3.14159265f * 15.0f / (float) fs;
        setAmount (0.0f);
        reset();
    }

    void reset()
    {
        for (auto& c : ch)
        {
            for (auto& q : c.up) q.z1 = q.z2 = 0.0f;
            for (auto& q : c.down) q.z1 = q.z2 = 0.0f;
            c.lp = c.dcX = c.dcY = 0.0f;
        }
        smoothed = target;
        updateDerived();
    }

    void setAmount (float d) noexcept
    {
        d = d < 0.0f ? 0.0f : (d > 1.0f ? 1.0f : d);
        target = d;
    }

    void process (float* left, float* right, int numSamples) noexcept
    {
        if (target <= 0.0f && smoothed <= 0.0005f) { smoothed = 0.0f; return; }

        for (int i = 0; i < numSamples; ++i)
        {
            smoothed += (target - smoothed) * smooth;
            if ((i & 31) == 0) updateDerived();           // las constantes se recalculan cada 32 muestras

            left[i] = processSample (ch[0], left[i]);
            if (right != nullptr)
                right[i] = processSample (ch[1], right[i]);
        }
    }

private:
    struct Biquad
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        float z1 = 0, z2 = 0;
        float run (float x) noexcept
        {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    struct Channel
    {
        Biquad up[2], down[2];
        float lp = 0.0f, dcX = 0.0f, dcY = 0.0f;
    };

    void updateDerived() noexcept
    {
        const float d = smoothed;
        gain = 1.0f + 24.0f * d * d;
        bias = 0.18f * d;
        biasTanh = std::tanh (bias);
        lpCoef = 0.55f + 0.40f * d;                       // 1 polo: ≈ 14 kHz → 4,5 kHz
        wetMix = d >= 0.02f ? 1.0f : d * 50.0f;

        // Compensación: un seno de 0,12 RMS (acorde típico) sale con 0,12 RMS.
        constexpr float amp = 0.17f;                      // 0,12 · √2
        float acc = 0.0f;
        for (int k = 0; k < 32; ++k)
        {
            const float s = std::sin ((k + 0.5f) * (6.2831853f / 32.0f));
            const float y = std::tanh (gain * amp * s + bias) - biasTanh;
            acc += y * y;
        }
        const float c = 0.12f / (std::sqrt (acc / 32.0f) + 1.0e-9f);
        comp = c > 1.0f ? 1.0f : c;
    }

    float processSample (Channel& c, float x) noexcept
    {
        float y0 = 0.0f;
        for (int k = 0; k < 2; ++k)                       // 2×: la muestra y un cero (×2 conserva el nivel)
        {
            float u = k == 0 ? 2.0f * x : 0.0f;
            u = c.up[1].run (c.up[0].run (u));
            float s = std::tanh (gain * u + bias) - biasTanh;
            s = c.down[1].run (c.down[0].run (s));
            if (k == 0) y0 = s;                           // decimar: nos quedamos con la primera
        }
        float w = y0 * comp;
        c.lp += (1.0f - lpCoef) * (w - c.lp);
        w = c.lp;
        const float out = w - c.dcX + dcCoef * c.dcY;     // bloqueo de continua
        c.dcX = w;
        c.dcY = out;
        return x + (out - x) * wetMix;
    }

    void designButterworth4 (double fc, double fsOver)
    {
        const double w0 = 2.0 * 3.14159265358979 * fc / fsOver;
        const double qs[2] = { 0.5411961, 1.3065630 };
        for (int s = 0; s < 2; ++s)
        {
            const double alpha = std::sin (w0) / (2.0 * qs[s]);
            const double cw = std::cos (w0);
            const double a0 = 1.0 + alpha;
            Biquad b;
            b.b0 = (float) (((1.0 - cw) * 0.5) / a0);
            b.b1 = (float) ((1.0 - cw) / a0);
            b.b2 = b.b0;
            b.a1 = (float) (-2.0 * cw / a0);
            b.a2 = (float) ((1.0 - alpha) / a0);
            for (auto& chn : ch) { chn.up[s] = b; chn.down[s] = b; }
        }
    }

    double fs = 48000.0;
    float target = 0.0f, smoothed = 0.0f, smooth = 0.001f, dcCoef = 0.999f;
    float gain = 1.0f, bias = 0.0f, biasTanh = 0.0f, lpCoef = 0.55f, wetMix = 0.0f, comp = 1.0f;
    Channel ch[2];
};
}
