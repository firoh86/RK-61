#pragma once

#include <algorithm>
#include <cmath>

namespace rk61::dsp
{
// =====================================================================================
//  Filtro de estado variable TPT (topología de Zavalishin), estéreo.
//
//  · Estable con modulación rápida del cutoff (envolventes, LFO) sin "zipper".
//  · Modos: LP24 (dos etapas en serie), LP12, HP (12 dB/oct), BP (paso banda 12 dB, ganancia 1 en el centro)
//    y Notch (rechaza la banda alrededor del cutoff; la resonancia lo hace más estrecho).
//  · Vowel (D-069): tres pasos banda en paralelo en los formantes de una vocal. El cutoff elige la vocal
//    (200 Hz = U · 420 = O · 890 = A · 1,9 kHz = E · 4 kHz = I, con paso suave entre ellas) y la resonancia
//    estrecha los formantes. Barriendo el cutoff con LFO, envolvente o rueda se obtiene el efecto "voz" (aah-ooh).
//  · Resonancia 0..1: a 1 roza la auto-oscilación sin llegar a dispararse.
//  · setCutoff() calcula tan() → llamarlo a ritmo de control (cada sub-bloque),
//    no en cada muestra.
// =====================================================================================
enum class FilterType { LP24 = 0, LP12 = 1, HP = 2, BP = 3, Notch = 4, Vowel = 5 };   // nuevos tipos siempre al final

class SvfFilter
{
public:
    void prepare (double sampleRate) noexcept
    {
        fs = sampleRate;
        reset();
    }

    void reset() noexcept
    {
        for (auto& s : stages)
            s = {};
    }

    void setType (FilterType t) noexcept       { type = t; }

    // Formantes (F1, F2, F3 en Hz) para una posición de vocal 0..1 (U, O, A, E, I). Pública para la gráfica del filtro.
    static void vowelFormants (float cutoffHz, double (&f)[3]) noexcept
    {
        // Voz masculina media; el orden U-O-A-E-I hace que F1 y F2 cambien con suavidad.
        static constexpr double table[5][3] = { { 300.0, 870.0, 2240.0 }, { 570.0, 840.0, 2410.0 }, { 730.0, 1090.0, 2440.0 },
                                                { 530.0, 1840.0, 2480.0 }, { 270.0, 2290.0, 3010.0 } };
        const double pos = std::clamp (std::log2 ((double) std::max (cutoffHz, 1.0f) / 200.0) / std::log2 (20.0), 0.0, 1.0) * 4.0;
        const int i0 = std::min (3, (int) pos);
        const double t = pos - i0;
        for (int n = 0; n < 3; ++n)
            f[n] = std::exp (std::log (table[i0][n]) * (1.0 - t) + std::log (table[i0 + 1][n]) * t);
    }
    static constexpr double vowelQ[3] = { 8.0, 10.0, 16.0 };       // Q de cada formante con resonancia media
    static constexpr double vowelGain[3] = { 3.0, 2.0, 1.2 };      // F2 y F3 más flojos que F1; ×3 en total para compensar lo que quitan los tres pasos banda estrechos

    void setCutoffAndResonance (float cutoffHz, float resonance) noexcept
    {
        if (type == FilterType::Vowel)
        {
            double f[3];
            vowelFormants (cutoffHz, f);
            const double res = std::clamp ((double) resonance, 0.0, 1.0);
            for (int n = 0; n < 3; ++n)
            {
                gv[n] = std::tan (3.141592653589793 * std::min (f[n], fs * 0.45) / fs);
                kv[n] = (1.0 / vowelQ[n]) * (1.5 - 1.1 * res);
                av[n] = 1.0 / (1.0 + gv[n] * (gv[n] + kv[n]));
            }
            return;
        }

        const double fc = std::clamp ((double) cutoffHz, 16.0, fs * 0.45);
        g = std::tan (3.141592653589793 * fc / fs);

        // k = 1/Q. Etapa principal: de Q≈0,5 (k=2) a Q≈25 (k=0,04).
        const double res = std::clamp ((double) resonance, 0.0, 1.0);
        k1 = 2.0 - 1.96 * res;
        // En LP24 la segunda etapa lleva un Q fijo (≈ Butterworth) para no
        // duplicar el pico resonante.
        k2 = 1.3;

        a1 = 1.0 / (1.0 + g * (g + k1));
        a2 = 1.0 / (1.0 + g * (g + k2));
    }

    void process (float& left, float& right) noexcept
    {
        switch (type)
        {
            case FilterType::LP24:
                left  = (float) stages[2].lp (stages[0].lp (left,  g, k1, a1), g, k2, a2);
                right = (float) stages[3].lp (stages[1].lp (right, g, k1, a1), g, k2, a2);
                break;
            case FilterType::LP12:
                left  = (float) stages[0].lp (left,  g, k1, a1);
                right = (float) stages[1].lp (right, g, k1, a1);
                break;
            case FilterType::HP:
                left  = (float) stages[0].hp (left,  g, k1, a1);
                right = (float) stages[1].hp (right, g, k1, a1);
                break;
            case FilterType::BP:
                // La salida de paso banda del TPT vale 1/k en el centro: se multiplica por k para dejarla en 1
                // (así el nivel no se dispara con la resonancia alta).
                left  = (float) (stages[0].bp (left,  g, k1, a1) * k1);
                right = (float) (stages[1].bp (right, g, k1, a1) * k1);
                break;
            case FilterType::Notch:
                left  = (float) stages[0].notch (left,  g, k1, a1);
                right = (float) stages[1].notch (right, g, k1, a1);
                break;
            case FilterType::Vowel:
            {
                double sl = 0.0, sr = 0.0;
                for (int n = 0; n < 3; ++n)
                {
                    sl += vowelGain[n] * kv[n] * stages[(size_t) n].bp (left, gv[n], kv[n], av[n]);
                    sr += vowelGain[n] * kv[n] * stages[(size_t) (3 + n)].bp (right, gv[n], kv[n], av[n]);
                }
                left = (float) sl;
                right = (float) sr;
                break;
            }
        }
    }

private:
    struct Stage
    {
        double ic1 = 0.0, ic2 = 0.0;

        // Devuelve las tres salidas internas; lp()/hp() eligen.
        inline void tick (double x, double g, double k, double a, double& hp, double& bp, double& lpOut) noexcept
        {
            hp = (x - (k + g) * ic1 - ic2) * a;
            const double v1 = g * hp;
            bp = v1 + ic1;
            ic1 = bp + v1;
            const double v2 = g * bp;
            lpOut = v2 + ic2;
            ic2 = lpOut + v2;
        }

        double lp (double x, double g, double k, double a) noexcept
        {
            double h, b, l;
            tick (x, g, k, a, h, b, l);
            return l;
        }

        double hp (double x, double g, double k, double a) noexcept
        {
            double h, b, l;
            tick (x, g, k, a, h, b, l);
            return h;
        }

        double bp (double x, double g, double k, double a) noexcept
        {
            double h, b, l;
            tick (x, g, k, a, h, b, l);
            return b;
        }

        double notch (double x, double g, double k, double a) noexcept
        {
            double h, b, l;
            tick (x, g, k, a, h, b, l);
            return h + l;     // = x - k·bp
        }
    };

    double fs = 48000.0;
    double g = 0.5, k1 = 2.0, k2 = 1.3, a1 = 0.5, a2 = 0.5;
    FilterType type = FilterType::LP24;
    double gv[3] { 0.1, 0.1, 0.1 }, kv[3] { 0.1, 0.1, 0.1 }, av[3] { 0.5, 0.5, 0.5 };
    Stage stages[6];
};
}
