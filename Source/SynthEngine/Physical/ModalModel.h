#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace rk61::dsp
{
// Parámetros del motor de percusión afinada (los fija el parcial en cada bloque).
struct ModalParams
{
    int   type = 0;               // 0 = Vibraphone, 1 = Marimba, 2 = Bell
    float hardness = 0.5f;        // 0..1  baqueta: blanda (lana) ↔ dura (plástico/metal)
    float decayScale = 1.0f;      // 0.25..3  multiplica el tiempo de caída
    float damping = 0.3f;         // 0..1  los modos altos se apagan antes
    float position = 0.3f;        // 0..1  punto de golpe: centro de la lámina ↔ borde
    float motorRateHz = 5.0f;     // 1..10  motor del vibráfono (trémolo)
    float motorDepth = 0.0f;      // 0..1
    double motorPhase = 0.0;      // fase global del motor (0..1), la pone el procesador
};

// =====================================================================================
//  ModalModel — percusión afinada por síntesis modal (Fase 11), sin muestras.
//
//  Cada instrumento es un banco de hasta 8 resonadores (rotación compleja con caída
//  exponencial) con las razones de frecuencia de su cuerpo vibrante:
//    · Vibraphone: lámina de aluminio afinada 1 : 4 : 10, caída larga.
//    · Marimba:    lámina de palisandro afinada 1 : 4 : 9,2 (+ resonador), caída corta.
//    · Bell:       campana (hum, prime, tercera menor, quinta, nominal…), muy larga e inarmónica.
//  La baqueta es un paso bajo sobre los modos que se abre con la dureza y la velocidad;
//  el punto de golpe reparte la energía entre modos; un clic breve marca el golpe.
//  Motor (trémolo) con fase global: todas las notas laten juntas, como un vibráfono real.
//  Sin asignaciones en el hilo de audio: arrays de tamaño fijo.
// =====================================================================================
class ModalModel
{
public:
    static constexpr int maxModes = 8;

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        reset();
    }

    void reset() noexcept
    {
        alive = false;
        numModes = 0;
        for (auto& m : modes) m = {};
        clickEnv = clickLp = 0.0f;
    }

    void noteOn (int note, float velocity, std::uint32_t seed, const ModalParams& p) noexcept
    {
        type = std::clamp (p.type, 0, 2);
        f0 = 440.0 * std::exp2 ((note - 69) / 12.0);
        pitchRatio = 1.0;
        const float v = std::clamp (velocity, 0.0f, 1.0f);
        const double rel = f0 / 261.63;

        // ---- Razones, amplitudes de partida y caída relativa de cada modo ----
        struct Spec { double ratio; float amp; double t60Factor; bool upper; };
        static constexpr Spec vibes[] = { { 1.0, 1.0f, 1.0, false }, { 4.0, 0.45f, 0.35, true }, { 10.0, 0.25f, 0.12, true },
                                          { 1.0015, 0.12f, 0.95, false } };   // pequeño batido del resonador
        static constexpr Spec marimba[] = { { 1.0, 1.0f, 1.0, false }, { 4.0, 0.35f, 0.3, true }, { 9.2, 0.18f, 0.1, true } };
        static constexpr Spec bell[] = { { 0.5, 0.55f, 1.6, false }, { 1.0, 0.8f, 1.0, false }, { 1.183, 0.6f, 0.8, false },
                                         { 1.506, 0.35f, 0.6, true }, { 2.0, 0.7f, 0.55, true }, { 2.514, 0.3f, 0.4, true },
                                         { 2.662, 0.25f, 0.35, true }, { 3.011, 0.2f, 0.3, true } };
        const Spec* spec = type == 0 ? vibes : (type == 1 ? marimba : bell);
        numModes = type == 0 ? 4 : (type == 1 ? 3 : 8);

        // T60 del modo principal según el registro y el instrumento.
        double t60 = 0.0;
        if (type == 0)      t60 = std::clamp (7.0 * std::pow (rel, -0.5) * p.decayScale, 0.4, 25.0);
        else if (type == 1) t60 = std::clamp (1.3 * std::pow (rel, -0.6) * p.decayScale, 0.12, 6.0);
        else                t60 = std::clamp (9.0 * std::pow (rel, -0.5) * p.decayScale, 0.8, 30.0);

        // Baqueta: paso bajo de segundo orden en frecuencia; la dureza y la velocidad lo abren.
        const double hard = std::clamp ((double) p.hardness * 0.75 + (double) v * 0.25, 0.0, 1.0);
        const double fcMallet = f0 * (1.5 + 14.0 * hard * hard);
        const double pos = std::clamp ((double) p.position, 0.0, 1.0);

        double energy = 0.0;
        for (int i = 0; i < numModes; ++i)
        {
            const auto& s = spec[i];
            auto& m = modes[(size_t) i];
            m.ratio = s.ratio;
            m.upper = s.upper;
            const double f = f0 * s.ratio;
            m.on = f < 0.45 * sampleRate;
            m.re = m.im = 0.0;
            if (! m.on) continue;

            const double mallet = 1.0 / (1.0 + std::pow (f / fcMallet, 2.0));
            // Punto de golpe: en el centro domina el modo principal; hacia el borde suben los altos.
            const double shape = s.upper ? (0.35 + 0.65 * pos) : (1.0 - 0.25 * pos);
            const double a = (double) s.amp * mallet * shape;
            const double damp = 1.0 + (double) p.damping * 3.0 * std::max (0.0, s.ratio - 1.0);
            const double t = std::max (0.02, t60 * s.t60Factor / damp);
            m.decay = m.baseDecay = std::exp (-6.907755 / (t * sampleRate));
            m.im = a;                                   // golpe: desplazamiento inicial 0, velocidad a
            m.amp = a;
            energy += a * a;
        }

        // Normalización: misma energía inicial en todo el registro; la velocidad da la dinámica.
        const double norm = 1.0 / std::sqrt (std::max (1.0e-9, energy));
        const double gain = norm * (0.3 + 0.7 * v) * levelFor (type);
        for (int i = 0; i < numModes; ++i)
            modes[(size_t) i].im *= gain;
        updateRotations();

        // Clic de la baqueta.
        clickEnv = (float) (0.12 * hard * v * levelFor (type));
        clickDecay = (float) std::exp (-1.0 / ((0.0015 + 0.004 * (1.0 - hard)) * sampleRate));
        clickLpCoef = (float) (1.0 - std::exp (-6.283185307179586 * std::min (0.45 * sampleRate, 1500.0 + 9000.0 * hard) / sampleRate));
        clickLp = 0.0f;
        rng = seed * 2654435761u + 0x7f4a7c15u;

        cachedTimbre = 0.0f;
        motorPhase = p.motorPhase;
        silentBlocks = 0;
        alive = true;
    }

    void setPitchRatio (double ratio) noexcept
    {
        if (std::abs (ratio - pitchRatio) < 1.0e-7)
            return;
        pitchRatio = ratio;
        updateRotations();
    }

    bool isAlive() const noexcept { return alive; }

    // timbreOctaves: destino Timbre (±3): sube o baja los modos altos (más o menos metal).
    // Sobrescribe out con n muestras (mono).
    void render (float* out, int n, const ModalParams& p, float timbreOctaves) noexcept
    {
        if (! alive)
        {
            std::fill (out, out + n, 0.0f);
            return;
        }

        const float tOct = std::clamp (timbreOctaves, -3.0f, 3.0f);
        const float upperGain = std::exp2 (tOct / 2.0f);
        // Timbre también alarga (o acorta) la vida de los modos altos: el brillo se nota en la cola.
        if (std::abs (tOct - cachedTimbre) > 1.0e-3f)
        {
            cachedTimbre = tOct;
            const double k = std::exp2 (-(double) tOct / 1.5);
            for (int m = 0; m < numModes; ++m)
                if (modes[(size_t) m].upper)
                    modes[(size_t) m].decay = std::pow (modes[(size_t) m].baseDecay, k);
        }

        // Motor: trémolo de amplitud con fase global, interpolado en el bloque.
        const float depth = std::clamp (p.motorDepth, 0.0f, 1.0f);
        const double inc = std::clamp ((double) p.motorRateHz, 0.1, 20.0) / sampleRate;
        auto motorGain = [depth] (double ph) { return 1.0f - depth * 0.45f * (1.0f + (float) std::sin (6.283185307179586 * ph)); };
        const float g0 = motorGain (motorPhase);
        motorPhase += inc * n;
        motorPhase -= std::floor (motorPhase);
        const float g1 = motorGain (motorPhase);

        float peak = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            float x = 0.0f;
            for (int k = 0; k < numModes; ++k)
            {
                auto& m = modes[(size_t) k];
                if (! m.on) continue;
                const double re = m.re * m.c - m.im * m.s;
                const double im = m.re * m.s + m.im * m.c;
                m.re = re * m.decay;
                m.im = im * m.decay;
                x += (float) m.im * (m.upper ? upperGain : 1.0f);
            }

            if (clickEnv > 1.0e-6f)
            {
                rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
                const float w = (float) ((double) rng / 4294967296.0) * 2.0f - 1.0f;
                clickLp += clickLpCoef * (w - clickLp);
                x += clickLp * clickEnv;
                clickEnv *= clickDecay;
            }

            const float t = ((float) i + 1.0f) / (float) n;
            out[i] = x * (g0 + (g1 - g0) * t);
            peak = std::max (peak, std::abs (x));
        }

        if (peak < 3.0e-5f && clickEnv < 1.0e-6f)
        {
            if (++silentBlocks > 8)
                alive = false;
        }
        else
            silentBlocks = 0;
    }

private:
    struct Mode
    {
        bool   on = false, upper = false;
        double ratio = 1.0, amp = 0.0;
        double re = 0.0, im = 0.0;
        double c = 1.0, s = 0.0, decay = 1.0, baseDecay = 1.0;
    };

    static double levelFor (int t) noexcept { return t == 0 ? 0.30 : (t == 1 ? 0.36 : 0.22); }   // calibrado por instrumento

    void updateRotations() noexcept
    {
        for (int k = 0; k < numModes; ++k)
        {
            auto& m = modes[(size_t) k];
            const double w = 6.283185307179586 * f0 * m.ratio * pitchRatio / sampleRate;
            m.c = std::cos (w);
            m.s = std::sin (w);
        }
    }

    double sampleRate = 48000.0, f0 = 261.63, pitchRatio = 1.0, motorPhase = 0.0;
    int type = 0, numModes = 0, silentBlocks = 0;
    bool alive = false;
    std::array<Mode, maxModes> modes {};
    float clickEnv = 0.0f, clickDecay = 0.99f, clickLp = 0.0f, clickLpCoef = 0.2f, cachedTimbre = 0.0f;
    std::uint32_t rng = 1u;
};
}
