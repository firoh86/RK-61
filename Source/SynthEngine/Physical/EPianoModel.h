#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace rk61::dsp
{
// Parámetros del piano eléctrico (los fija el parcial en cada bloque).
struct EPianoParams
{
    int   type = 0;             // 0 = Tine (tipo Rhodes), 1 = Reed (tipo Wurlitzer)
    float bell = 0.4f;          // 0..1  "ding" del ataque (modos altos de la púa/lengüeta) y golpe de martillo
    float bark = 0.35f;         // 0..1  no linealidad de la pastilla: cuánto muerde al tocar fuerte
    float tone = 0.5f;          // 0..1  voicing de la pastilla: más brillante hacia arriba
    float decayScale = 1.0f;    // 0.25..3  multiplica los tiempos de caída
    float tremRateHz = 4.5f;    // 1..10
    float tremDepth = 0.0f;     // 0..1  Tine: trémolo estéreo (paneo) · Reed: trémolo de amplitud
    double tremPhase = 0.0;     // fase global del trémolo al inicio del bloque (0..1), la pone el procesador
};

// =====================================================================================
//  EPianoModel — pianos eléctricos modelados (Fase 7), sin muestras.
//
//  1. Vibración: la púa (Tine) o la lengüeta (Reed) es una viga en voladizo. Se modela con
//     resonadores de rotación compleja: el fundamental (caída larga, según el registro) y
//     dos modos inarmónicos de viga (×6,27 y ×17,55) que dan el "ding" del ataque y se
//     apagan enseguida. Al golpear, el desplazamiento empieza en 0 (sin clic).
//  2. Pastilla no lineal: es lo que da el carácter.
//       · Tine (electromagnética): tanh con desplazamiento de la púa respecto a la pastilla
//         (Tone = voicing: más asimetría = más armónicos pares, más brillo y "bark").
//       · Reed (electrostática, tipo Wurlitzer): la señal crece al acercarse la lengüeta (asimétrica,
//         armónicos pares ya a velocidad media), luego preamplificador y caja de altavoz pequeño;
//         Bark = mordida y Tone = color de la caja (más oscuro ↔ más brillante).
//     La amplitud crece con la velocidad, así que tocar fuerte satura más (el gruñido).
//  3. Bloqueo de continua por voz (la no linealidad asimétrica genera DC).
//  4. Trémolo con fase global (todas las voces en sincronía): paneo estéreo en Tine,
//     amplitud en Reed.
// =====================================================================================
class EPianoModel
{
public:
    static constexpr int numModes = 4;

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        reset();
    }

    void reset() noexcept
    {
        alive = false;
        for (auto& m : modes) m = {};
        dcX = dcY = 0.0f;
        lp = 0.0f;
        noiseEnv = noiseLp = 0.0f;
    }

    void noteOn (int note, float velocity, std::uint32_t seed, const EPianoParams& p) noexcept
    {
        type = std::clamp (p.type, 0, 1);
        f0 = 440.0 * std::exp2 ((note - 69) / 12.0);
        const double rel = f0 / 261.63;
        const float v = std::clamp (velocity, 0.0f, 1.0f);

        // Amplitud física de la vibración: de ella depende cuánto satura la pastilla.
        // La lengüeta no se queda tan limpia al tocar flojo como la púa (la pastilla electrostática es asimétrica).
        amplitude = type == 0 ? 0.06f + 0.94f * std::pow (v, 1.6f)
                              : 0.09f + 0.91f * std::pow (v, 1.5f);

        // T60 del fundamental: largo en graves, corto en agudos. La lengüeta dura menos que la púa.
        const double t60 = type == 0 ? std::clamp (7.0 * std::pow (rel, -0.7) * p.decayScale, 0.5, 25.0)
                                     : std::clamp (3.6 * std::pow (rel, -0.55) * p.decayScale, 0.35, 12.0);

        // Modos de la viga en voladizo: fundamental + dos modos altos inarmónicos (el "ding").
        // En la lengüeta el plomo de afinación de la punta sube un poco los modos altos, y la lengüeta
        // tiene una segunda vibración casi igual al fundamental que lo hace "respirar" (batido lento).
        const bool reed = type == 1;
        reedBeatHz = 0.45 + 0.9 * (double) ((seed * 2246822519u >> 8) & 0xffff) / 65535.0;
        const double ratios[numModes]  = { 1.0, reed ? 6.95 : 6.267, reed ? 19.2 : 17.547, 1.0 + reedBeatHz / f0 };
        const float  bellVel = std::pow (v, 1.3f);
        const float  amps[numModes]    = { 1.0f,
                                           (reed ? 0.34f : 0.55f) * p.bell * bellVel,
                                           (reed ? 0.16f : 0.22f) * p.bell * bellVel * v,
                                           reed ? 0.30f : 0.0f };
        const double t60s[numModes]    = { t60,
                                           std::clamp (0.35 * std::pow (rel, -0.5), 0.04, 0.6),
                                           std::clamp (0.10 * std::pow (rel, -0.5), 0.015, 0.2),
                                           t60 * 0.7 };

        for (int i = 0; i < numModes; ++i)
        {
            auto& m = modes[(size_t) i];
            m.ratio = ratios[i];
            m.on = f0 * ratios[i] < 0.45 * sampleRate && amps[i] > 1.0e-4f;
            m.re = 0.0;
            m.im = 0.0;
            if (! m.on) continue;
            // Golpe: velocidad inicial, desplazamiento 0 → x = A·sin(ωt) (empieza en cero, sin clic).
            m.im = amps[i];
            m.decay = std::exp (-6.907755 / (t60s[i] * sampleRate));   // −60 dB en t60
        }
        sagNow = 0.0;
        pitchRatio = 1.0;
        updateRotations();

        // Golpe de martillo: ruido breve filtrado (fieltro), según Bell y velocidad.
        noiseEnv = 0.05f * p.bell * v;
        noiseDecay = (float) std::exp (-1.0 / (0.004 * sampleRate));
        noiseLpCoef = (float) (1.0 - std::exp (-2.0 * 3.14159265358979 * (type == 1 ? 1600.0 : 2500.0) / sampleRate));
        rng = seed * 2654435761u + 0x6d2b79f5u;

        // Bloqueo de continua (≈ 18 Hz).
        dcCoef = (float) std::exp (-2.0 * 3.14159265358979 * 18.0 / sampleRate);
        dcX = dcY = 0.0f;
        lp = 0.0f;
        for (auto& b : cab) b.z1 = b.z2 = 0.0f;
        cabTone = -1.0f;

        // Nivel: compensa la caída de energía en los agudos y el realce de graves de la saturación.
        levelTrim = type == 0 ? (float) std::clamp (std::pow (rel, 0.12), 0.8, 1.25)
                              : (float) std::clamp (std::pow (rel, -0.30), 0.6, 3.0);   // la caja come graves: se compensan

        tremPhase = p.tremPhase;
        onsetLen = std::max (1, (int) (0.002 * sampleRate));   // contacto del martillo ≈ 2 ms
        onsetPos = 0;
        alive = true;
    }

    // Altura en vivo (bend, glide, vibrato), relativa a la nota original.
    void setPitchRatio (double ratio) noexcept
    {
        if (std::abs (ratio - pitchRatio) < 1.0e-7)
            return;
        pitchRatio = ratio;
        updateRotations();
    }

    bool isAlive() const noexcept { return alive; }

    // Sobrescribe left/right con n muestras (n ≤ 16).
    void render (float* left, float* right, int n, const EPianoParams& p) noexcept
    {
        if (! alive)
        {
            std::fill (left, left + n, 0.0f);
            std::fill (right, right + n, 0.0f);
            return;
        }

        // ---- Pastilla (constantes por bloque) ----
        const float tone = std::clamp (p.tone, 0.0f, 1.0f), bark = std::clamp (p.bark, 0.0f, 1.0f);
        float drive = 1.0f, offset = 0.0f, offsetTanh = 0.0f, smallGain = 1.0f;
        if (type == 0)
        {
            drive = 0.6f + 3.4f * bark;
            offset = 1.1f * tone;
            offsetTanh = fastTanh (offset);
            smallGain = drive * (1.0f - offsetTanh * offsetTanh);    // ganancia en señal pequeña
            smallGain = 1.0f / std::sqrt (smallGain * drive);        // compensa parte de la saturación
        }
        else
        {
            // Pastilla electrostática: la lengüeta es una placa del condensador, y la señal crece asimétrica
            // al acercarse (y se encoge al alejarse). Bark = cuánto se acerca y cuánto aprieta el preamplificador.
            reedK = 0.30f + 0.95f * bark;
            preGain = 1.0f + 4.5f * bark;
            // Caja: altavoz pequeño de lengüeta. Corta graves (~90 Hz), resalta el medio (1,6–2,8 kHz según Tone)
            // y se apaga arriba (3,5–8 kHz). Es gran parte del carácter "Wurlitzer".
            if (std::abs (tone - cabTone) > 1.0e-4f)
            {
                cabTone = tone;
                const double sr = sampleRate;
                cab[0].setHighpass (62.0, 0.707, sr);
                cab[1].setPeak (1200.0 + 2100.0 * tone, 0.9, 1.0 + 11.0 * tone, sr);
                cab[2].setLowpass (1700.0 + 7300.0 * tone, 0.707, sr);
                cab[3].setLowpass (1700.0 + 7300.0 * tone, 0.707, sr);
            }
        }

        // ---- Trémolo (fase global; ganancias al principio y al final del bloque, interpoladas) ----
        const double inc = std::clamp ((double) p.tremRateHz, 0.1, 20.0) / sampleRate;
        const float depth = std::clamp (p.tremDepth, 0.0f, 1.0f);
        auto tremGains = [this, depth] (double ph, float& gl, float& gr)
        {
            const float s = (float) std::sin (6.283185307179586 * ph);
            if (type == 0)       // paneo estéreo (potencia constante)
            {
                gl = std::sqrt (std::max (0.0f, 1.0f - depth * s));
                gr = std::sqrt (std::max (0.0f, 1.0f + depth * s));
            }
            else                 // amplitud
                gl = gr = 1.0f - 0.7f * depth * 0.5f * (1.0f + s);
        };
        float gl0, gr0, gl1, gr1;
        tremGains (tremPhase, gl0, gr0);
        tremPhase += inc * n;
        tremPhase -= std::floor (tremPhase);
        tremGains (tremPhase, gl1, gr1);

        const float a = amplitude;
        float peakMode = 0.0f;
        const float invN = 1.0f / (float) n;

        // Caída de afinación al golpear fuerte (lengüeta): unos cents por debajo y vuelve al reposo al apagarse.
        if (type == 1)
        {
            const double env = std::sqrt (modes[0].re * modes[0].re + modes[0].im * modes[0].im);
            const double sag = -sagCents * (double) amplitude * (double) amplitude * std::min (1.0, env * env);
            if (std::abs (sag - sagNow) > 0.05)
            {
                sagNow = sag;
                updateRotations();
            }
        }

        for (int i = 0; i < n; ++i)
        {
            // Desplazamiento de la púa/lengüeta: suma de modos.
            float x = 0.0f;
            for (auto& m : modes)
            {
                if (! m.on) continue;
                const double re = m.re * m.c - m.im * m.s;
                const double im = m.re * m.s + m.im * m.c;
                m.re = re * m.decay;
                m.im = im * m.decay;
                x += (float) m.im;
            }

            float u = a * x;
            if (onsetPos < onsetLen)    // el martillo no es instantáneo: sin esquina al arrancar
            {
                u *= 0.5f - 0.5f * std::cos (3.14159265f * (float) onsetPos / (float) onsetLen);
                ++onsetPos;
            }
            float y;
            if (type == 0)
                y = (fastTanh (drive * u + offset) - offsetTanh) * smallGain;
            else
                y = u + reedK * u * u / (1.0f + 0.6f * std::abs (u));

            // Golpe de martillo (después de la pastilla, muy corto).
            if (noiseEnv > 1.0e-6f)
            {
                rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
                const float w = (float) ((double) rng / 4294967296.0) * 2.0f - 1.0f;
                noiseLp += noiseLpCoef * (w - noiseLp);
                y += noiseLp * noiseEnv;
                noiseEnv *= noiseDecay;
            }

            // Bloqueo de continua.
            const float yb = y - dcX + dcCoef * dcY;
            dcX = y;
            dcY = yb;
            float out = yb;

            if (type == 1)
            {
                out = fastTanh (preGain * out) / preGain;      // preamplificador: aprieta y muerde al tocar fuerte
                for (auto& b : cab) out = b.process (out);
            }

            out *= levelTrim * (type == 0 ? tineScale : reedScale);
            const float t = ((float) i + 1.0f) * invN;
            left[i]  = out * (gl0 + (gl1 - gl0) * t);
            right[i] = out * (gr0 + (gr1 - gr0) * t);
        }

        // La voz se libera sola cuando el fundamental cae por debajo de −90 dB.
        const auto& m0 = modes[0];
        peakMode = (float) std::sqrt (m0.re * m0.re + m0.im * m0.im);
        if (peakMode < 3.0e-5f && noiseEnv < 1.0e-6f)
            alive = false;
    }

private:
    struct Mode
    {
        bool   on = false;
        double ratio = 1.0;
        double re = 0.0, im = 0.0;      // estado (im = desplazamiento)
        double c = 1.0, s = 0.0;        // rotación por muestra
        double decay = 1.0;
    };

    struct Biquad
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        float process (float x) noexcept
        {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
        void set (double B0, double B1, double B2, double A0, double A1, double A2) noexcept
        {
            b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0);
            a1 = (float) (A1 / A0); a2 = (float) (A2 / A0);
        }
        void setHighpass (double f, double q, double sr) noexcept
        {
            const double w = 6.283185307179586 * f / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
            set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
        }
        void setLowpass (double f, double q, double sr) noexcept
        {
            f = std::min (f, 0.45 * sr);
            const double w = 6.283185307179586 * f / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
            set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
        }
        void setPeak (double f, double q, double gainDb, double sr) noexcept
        {
            const double A = std::pow (10.0, gainDb / 40.0), w = 6.283185307179586 * f / sr;
            const double c = std::cos (w), al = std::sin (w) / (2.0 * q);
            set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
        }
    };

    static float fastTanh (float x) noexcept
    {
        if (x > 3.0f)  return 1.0f;
        if (x < -3.0f) return -1.0f;
        const float x2 = x * x;
        return x * (27.0f + x2) / (27.0f + 9.0f * x2);
    }

    void updateRotations() noexcept
    {
        for (auto& m : modes)
        {
            const double w = 6.283185307179586 * f0 * m.ratio * pitchRatio * std::exp2 (sagNow / 1200.0) / sampleRate;
            m.c = std::cos (w);
            m.s = std::sin (w);
        }
    }

    static constexpr float tineScale = 0.70f, reedScale = 1.25f;   // calibrado: acorde Do-Mi-Sol ≈ −18 LUFS

    double sampleRate = 48000.0;
    double f0 = 261.63, pitchRatio = 1.0;
    int    type = 0;
    bool   alive = false;
    float  amplitude = 1.0f, levelTrim = 1.0f;
    std::array<Mode, numModes> modes {};

    float  dcCoef = 0.997f, dcX = 0.0f, dcY = 0.0f;
    float  lp = 0.0f;
    float  reedK = 0.6f, preGain = 1.0f, cabTone = -1.0f;
    std::array<Biquad, 4> cab {};          // caja: graves, medio, dos pasos de agudos
    double reedBeatHz = 0.8, sagNow = 0.0;
    static constexpr double sagCents = 9.0;
    float  noiseEnv = 0.0f, noiseDecay = 0.99f, noiseLp = 0.0f, noiseLpCoef = 0.3f;
    std::uint32_t rng = 1u;
    double tremPhase = 0.0;
    int    onsetPos = 0, onsetLen = 96;
};
}
