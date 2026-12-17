#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>

namespace rk61::dsp
{
// =====================================================================================
//  LoudnessMeter — medidor de salida: pico (dBFS) y sonoridad LUFS según ITU-R BS.1770.
//
//  · Ponderación K: filtro de estantería alta + paso alto (coeficientes calculados para
//    cualquier frecuencia de muestreo, como en libebur128).
//  · Bloques de 100 ms: LUFS momentáneo = últimos 400 ms, a corto plazo = últimos 3 s.
//  · process() es apto para el hilo de audio (memoria reservada en prepare()).
//  · La UI lee los valores con las funciones get…() (atómicos), y el pico con
//    takePeak(), que lo devuelve y lo pone a cero (pico desde la última lectura).
// =====================================================================================
class LoudnessMeter
{
public:
    static constexpr float silenceDb = -100.0f;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        designKWeighting();
        blockLength = std::max (1, (int) std::lround (0.1 * fs));
        blocks.assign (30, 0.0);   // 30 × 100 ms = 3 s
        reset();
    }

    void reset()
    {
        for (auto& f : filters)
            f = {};
        std::fill (blocks.begin(), blocks.end(), 0.0);
        blockSum = 0.0;
        blockFill = 0;
        blockIndex = 0;
        blocksWritten = 0;
        momentaryLufs = silenceDb;
        shortTermLufs = silenceDb;
        peak = 0.0f;
        peakL = 0.0f;
        peakR = 0.0f;
    }

    void process (const float* left, const float* right, int numSamples) noexcept
    {
        float blockPeak = 0.0f, blockPeakL = 0.0f, blockPeakR = 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            const float l = left[i];
            const float r = right != nullptr ? right[i] : l;
            blockPeakL = std::max (blockPeakL, std::abs (l));
            blockPeakR = std::max (blockPeakR, std::abs (r));
            blockPeak = std::max (blockPeakL, blockPeakR);

            const double kl = filters[0].process (l, coeffs);
            const double kr = filters[1].process (r, coeffs);
            blockSum += kl * kl + kr * kr;   // suma de canales L + R (peso 1,0)

            if (++blockFill == blockLength)
                finishBlock();
        }

        // Picos máximos desde la última lectura de la UI.
        storeMax (peak, blockPeak);
        storeMax (peakL, blockPeakL);
        storeMax (peakR, blockPeakR);
    }

    // Picos por canal desde la última lectura (para el vúmetro estéreo).
    float takePeakLeft() noexcept             { return peakL.exchange (0.0f, std::memory_order_relaxed); }
    float takePeakRight() noexcept            { return peakR.exchange (0.0f, std::memory_order_relaxed); }

    float getMomentaryLufs() const noexcept   { return momentaryLufs.load (std::memory_order_relaxed); }
    float getShortTermLufs() const noexcept   { return shortTermLufs.load (std::memory_order_relaxed); }
    float takePeak() noexcept                 { return peak.exchange (0.0f, std::memory_order_relaxed); }

    static float gainToDb (float g) noexcept  { return g > 1.0e-5f ? 20.0f * std::log10 (g) : silenceDb; }

private:
    struct Coeffs { double b0[2], b1[2], b2[2], a1[2], a2[2]; };

    struct KFilter
    {
        double z1[2] {}, z2[2] {};

        double process (double x, const Coeffs& c) noexcept
        {
            for (int s = 0; s < 2; ++s)   // dos etapas en serie (forma directa II transpuesta)
            {
                const double y = c.b0[s] * x + z1[s];
                z1[s] = c.b1[s] * x - c.a1[s] * y + z2[s];
                z2[s] = c.b2[s] * x - c.a2[s] * y;
                x = y;
            }
            return x;
        }
    };

    void designKWeighting()
    {
        constexpr double pi = 3.14159265358979323846;

        // Etapa 1: estantería alta (efecto acústico de la cabeza)
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (pi * f0 / fs);
            const double Vh = std::pow (10.0, G / 20.0);
            const double Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            coeffs.b0[0] = (Vh + Vb * K / Q + K * K) / a0;
            coeffs.b1[0] = 2.0 * (K * K - Vh) / a0;
            coeffs.b2[0] = (Vh - Vb * K / Q + K * K) / a0;
            coeffs.a1[0] = 2.0 * (K * K - 1.0) / a0;
            coeffs.a2[0] = (1.0 - K / Q + K * K) / a0;
        }
        // Etapa 2: paso alto (curva RLB)
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (pi * f0 / fs);
            const double a0 = 1.0 + K / Q + K * K;
            coeffs.b0[1] = 1.0;
            coeffs.b1[1] = -2.0;
            coeffs.b2[1] = 1.0;
            coeffs.a1[1] = 2.0 * (K * K - 1.0) / a0;
            coeffs.a2[1] = (1.0 - K / Q + K * K) / a0;
        }
    }

    static void storeMax (std::atomic<float>& target, float value) noexcept
    {
        float current = target.load (std::memory_order_relaxed);
        while (value > current && ! target.compare_exchange_weak (current, value, std::memory_order_relaxed)) {}
    }

    static float toLufs (double meanSquare) noexcept
    {
        return meanSquare > 1.0e-10 ? (float) (-0.691 + 10.0 * std::log10 (meanSquare)) : silenceDb;
    }

    void finishBlock() noexcept
    {
        blocks[(size_t) blockIndex] = blockSum / (double) blockLength;
        blockIndex = (blockIndex + 1) % (int) blocks.size();
        blocksWritten = std::min (blocksWritten + 1, (int) blocks.size());
        blockSum = 0.0;
        blockFill = 0;

        const int n = (int) blocks.size();
        auto average = [&] (int count)
        {
            count = std::min (count, blocksWritten);
            double sum = 0.0;
            for (int k = 1; k <= count; ++k)
                sum += blocks[(size_t) ((blockIndex - k + n) % n)];
            return count > 0 ? sum / count : 0.0;
        };

        momentaryLufs.store (toLufs (average (4)), std::memory_order_relaxed);
        shortTermLufs.store (toLufs (average (30)), std::memory_order_relaxed);
    }

    double fs = 48000.0;
    Coeffs coeffs {};
    KFilter filters[2];

    std::vector<double> blocks;
    double blockSum = 0.0;
    int blockLength = 4800, blockFill = 0, blockIndex = 0, blocksWritten = 0;

    std::atomic<float> momentaryLufs { silenceDb };
    std::atomic<float> shortTermLufs { silenceDb };
    std::atomic<float> peak { 0.0f }, peakL { 0.0f }, peakR { 0.0f };
};
}
