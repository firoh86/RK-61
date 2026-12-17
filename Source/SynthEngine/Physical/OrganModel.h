#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "../FM/FmModel.h"   // fmSineTable: seno de tabla compartido

namespace rk61::dsp
{
// Parámetros del órgano (los fija el parcial en cada bloque).
struct OrganParams
{
    std::array<float, 9> drawbars { 8, 8, 8, 0, 0, 0, 0, 0, 0 };   // 0..8 (16′ 5⅓′ 8′ 4′ 2⅔′ 2′ 1⅗′ 1⅓′ 1′)
    int   percussion = 0;        // 0 = Off, 1 = 2.ª (4′), 2 = 3.ª (2⅔′)
    bool  percFast = true;       // caída rápida (≈ 0,2 s) o lenta (≈ 1 s)
    float click = 0.4f;          // 0..1  clic de los contactos de la tecla
    int   vibrato = 0;           // 0 = Off, 1..3 = V1..V3, 4..6 = C1..C3 (vibrato/chorus de escáner)
    double scannerPhase = 0.0;   // fase global del escáner (0..1), la pone el procesador
};

// =====================================================================================
//  OrganModel — órgano de ruedas fónicas (Fase 11b, D-054), sin muestras.
//
//  · 9 drawbars = 9 senos en las razones 0,5 · 1,5 · 1 · 2 · 3 · 4 · 5 · 6 · 8 de la nota.
//    Cada paso del drawbar vale −3 dB (8 = 0 dB, 0 = apagado).
//  · Foldback: las ruedas no pasan de ≈ 5,9 kHz; lo que quedaría por encima baja una octava.
//  · Percusión: 2.ª o 3.ª armónica con caída rápida o lenta, al pulsar (multidisparo).
//  · Clic de tecla: ráfaga muy corta de ruido filtrado al pulsar y al soltar. (D-064) Banda ≈ 350–1800 Hz con
//    pasa bajo de 2 polos (más 'thump' de contactos que 'siseo'), entrada suave de 0,5 ms (sin borde digital), la mitad de nivel
//    que antes y el clic de soltar al 40 % del de pulsar.
//  · Escáner de vibrato/chorus (V1–V3 / C1–C3): retardo modulado a 6,9 Hz con fase global;
//    el chorus mezcla la señal con vibrato y la seca.
//  El volumen sube al sacar drawbars, como en el instrumento real.
// =====================================================================================
class OrganModel
{
public:
    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        reset();
    }

    void reset() noexcept
    {
        phases.fill (0.0);
        percPhase = 0.0;
        percEnv = 0.0f;
        clickEnv = clickLp = clickLp2 = clickHp = 0.0f;
    }

    // percArmed: falso si ya había teclas pulsadas (percusión de disparo único, como en el B-3).
    void noteOn (int note, float /*velocity*/, std::uint32_t seed, const OrganParams& p, bool percArmed = true) noexcept
    {
        f0 = 440.0 * std::exp2 ((note - 69) / 12.0);
        pitchRatio = 1.0;
        // Las ruedas giran siempre: cada nota entra con su fase "en marcha" (no desde 0).
        std::uint32_t s = seed | 1u;
        for (auto& ph : phases)
        {
            s ^= s << 13; s ^= s >> 17; s ^= s << 5;
            ph = (double) s / 4294967296.0;
        }
        percPhase = 0.0;
        percEnv = (p.percussion > 0 && percArmed) ? 1.0f : 0.0f;
        triggerClick (p.click, seed);
        scannerPhase = p.scannerPhase;
    }

    void noteOff (float click, std::uint32_t seed) noexcept { triggerClick (click * 0.4f, seed ^ 0xabcdu); }

    void setPitchRatio (double ratio) noexcept { pitchRatio = ratio; }

    // timbreOctaves: destino Timbre (±3): sube o baja los drawbars por encima de 8′.
    // Sobrescribe out con n muestras (mono).
    void render (float* out, int n, const OrganParams& p, float timbreOctaves) noexcept
    {
        static constexpr double ratios[9] = { 0.5, 1.5, 1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 8.0 };
        // Timbre "saca" los drawbars agudos (4′ en adelante): +100 % (3 oct) = todos a 8; −100 % = todos dentro.
        const float upperSteps = std::clamp (timbreOctaves, -3.0f, 3.0f) * (8.0f / 3.0f);

        // Ganancia y frecuencia de cada rueda (por bloque).
        std::array<float, 9> gain {};
        std::array<double, 9> inc {};
        for (int k = 0; k < 9; ++k)
        {
            const float db = std::clamp (p.drawbars[(size_t) k] + (k > 2 ? upperSteps : 0.0f), 0.0f, 8.0f);
            // −3 dB por paso; entre 0 y 1 sube en línea recta para que Timbre no dé saltos.
            gain[(size_t) k] = db >= 1.0f ? std::pow (10.0f, -3.0f * (8.0f - db) / 20.0f) : db * 0.0891251f;
            double f = f0 * pitchRatio * ratios[k];
            while (f > 5900.0) f *= 0.5;                       // foldback de las ruedas más agudas
            inc[(size_t) k] = f / sampleRate;
        }

        const bool percOn = p.percussion > 0;
        const double percInc = f0 * pitchRatio * (p.percussion == 2 ? 3.0 : 2.0) / sampleRate;
        const float percDecay = (float) std::exp (-1.0 / ((p.percFast ? 0.2 : 1.0) * sampleRate / 4.6));   // −40 dB en 0,2 / 1 s

        // Escáner: retardo modulado (vibrato) en segundos; chorus = mezcla con la señal seca.
        const int v = std::clamp (p.vibrato, 0, 6);
        static constexpr double depthsMs[4] = { 0.0, 0.10, 0.18, 0.30 };
        const double depth = depthsMs[v > 3 ? v - 3 : v] * 0.001;
        const bool chorus = v > 3;
        const double scanInc = 6.86 / sampleRate;

        for (int i = 0; i < n; ++i)
        {
            // Desplazamiento de fase por el escáner: φ(t − τ(t)) → −f·τ(t) ciclos.
            const double tau = depth > 0.0 ? depth * std::sin (6.283185307179586 * scannerPhase) : 0.0;
            scannerPhase += scanInc;
            scannerPhase -= std::floor (scannerPhase);

            float wet = 0.0f, dry = 0.0f;
            for (int k = 0; k < 9; ++k)
            {
                if (gain[(size_t) k] <= 0.0f) { phases[(size_t) k] += inc[(size_t) k]; continue; }
                auto& ph = phases[(size_t) k];
                ph += inc[(size_t) k];
                ph -= std::floor (ph);
                const double shift = tau * inc[(size_t) k] * sampleRate;   // f·τ
                const float sv = sineAt (ph - shift) * gain[(size_t) k];
                wet += sv;
                if (chorus)
                    dry += sineAt (ph) * gain[(size_t) k];
            }
            float x = chorus ? 0.5f * (wet + dry) : wet;

            if (percOn && percEnv > 1.0e-5f)
            {
                percPhase += percInc;
                percPhase -= std::floor (percPhase);
                x += sineAt (percPhase) * percEnv * 0.9f;
                percEnv *= percDecay;
            }

            if (clickEnv > 1.0e-5f)
            {
                rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
                const float w = (float) ((double) rng / 4294967296.0) * 2.0f - 1.0f;
                clickLp += clickLpCoef * (w - clickLp);           // dos polos pasa bajo (12 dB/oct): menos siseo
                clickLp2 += clickLpCoef * (clickLp - clickLp2);
                clickHp += clickHpCoef * (clickLp2 - clickHp);
                x += (clickLp2 - clickHp) * clickEnv * clickRise;
                clickRise = std::min (1.0f, clickRise + clickRiseInc);   // entrada suave
                clickEnv *= clickDecay;
            }

            out[i] = x * outputScale;
        }
    }

private:
    // Seno de tabla con interpolación lineal; la fase puede venir sin envolver.
    static float sineAt (double phase) noexcept
    {
        phase -= std::floor (phase);
        const double pos = phase * FmSineTable::size;
        const int i = (int) pos;
        const float frac = (float) (pos - i);
        const auto& v = fmSineTable.v;
        return v[(size_t) i] + frac * (v[(size_t) i + 1] - v[(size_t) i]);
    }

    void triggerClick (float amount, std::uint32_t seed) noexcept
    {
        clickEnv = 1.6f * std::clamp (amount, 0.0f, 1.0f);
        clickDecay = (float) std::exp (-1.0 / (0.004 * sampleRate));
        clickLpCoef = (float) (1.0 - std::exp (-6.283185307179586 * std::min (1800.0, 0.45 * sampleRate) / sampleRate));
        clickHpCoef = (float) (1.0 - std::exp (-6.283185307179586 * 350.0 / sampleRate));
        clickRise = 0.0f;
        clickRiseInc = (float) (1.0 / (0.0005 * sampleRate));
        rng = seed * 2654435761u + 0x51ed27u;
    }

    static constexpr float outputScale = 0.16f;

    double sampleRate = 48000.0, f0 = 261.63, pitchRatio = 1.0, scannerPhase = 0.0;
    std::array<double, 9> phases {};
    double percPhase = 0.0;
    float  percEnv = 0.0f;
    float  clickEnv = 0.0f, clickDecay = 0.99f, clickLp = 0.0f, clickLp2 = 0.0f, clickHp = 0.0f, clickLpCoef = 0.3f, clickHpCoef = 0.1f, clickRise = 1.0f, clickRiseInc = 0.05f;
    std::uint32_t rng = 1u;
};
}
