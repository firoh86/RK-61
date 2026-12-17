#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "../DSP/Oscillators.h"

namespace rk61::dsp
{
// Parámetros del modelo de piano (los fija el parcial en cada nota).
struct PianoParams
{
    float hardness = 0.5f;      // 0..1  dureza del martillo → brillo
    float decayScale = 1.0f;    // 0.25..3  multiplica los tiempos de caída
    float detuneCents = 1.2f;   // 0..6  desafinación entre cuerdas (batidos)
    float inharmonicity = 1.0f; // 0..2  multiplica la inarmonicidad real
    float thump = 0.4f;         // 0..1  ruido de martillo y golpe grave
    float body = 0.4f;          // 0..1  cuerpo: más grave cálido y menos agudo
    float width = 0.4f;         // 0..1  anchura estéreo del aftersound
    // Fase 12 (D-061): Reverse = la nota sonando al revés (crece hasta el ataque y se corta al soltar).
    float reverseMix = 0.0f;    // 0..1  0 = normal, 1 = solo al revés
    float reverseLength = 1.5f; // s     cuánto tarda en crecer (0,3–3,5)
};

// =====================================================================================
//  PianoModel — piano modal-aditivo (Fase 5).
//
//  Cada parcial armónico n de la cuerda es un par de resonadores (rotación compleja con
//  caída exponencial, un producto complejo por muestra):
//    · "prompt":     caída rápida, a la frecuencia exacta.
//    · "aftersound": caída lenta, desafinado unos cents (batido entre cuerdas).
//  Esa doble caída es la firma del piano: ataque brillante y cola que se apaga más despacio.
//
//  Física incluida:
//    · Inarmonicidad f_n = n·f0·√(1 + B·n²), con B dependiente de la nota.
//    · Punto de golpeo (1/8 de la cuerda): anula/atenúa algunos parciales.
//    · Martillo: paso bajo cuya frecuencia sube con la velocidad y la dureza.
//    · T60 del fundamental que baja con la altura de la nota; los agudos caen antes.
//    · Ruido de martillo (clic de fieltro) y golpe grave.
//    · Cuerpo: inclinación espectral fija (más graves, menos agudos).
//
//  Fase 12b (D-063) — más cerca de un piano de verdad:
//    · Tabla armónica: el parcial n pasa por la respuesta de una tabla (paso alto por debajo de
//      ~70 Hz y un puñado de resonancias y valles). En el grave el fundamental queda débil y mandan
//      los armónicos 2–6, como en un piano real; cada nota tiene su timbre según dónde caen sus parciales.
//      El tamaño del instrumento sale de "Inharm" (cuerdas más cortas ↔ más inarmonicidad ↔ vertical):
//      con Inharm ≥ 1,6 la tabla es la de un vertical (más caja, bajo más corto, agudos más apagados).
//    · Afinación estirada: graves algo bajos y agudos algo altos (curva cúbica, ±28 cents en los extremos),
//      proporcional a Inharm. En La4 no cambia nada.
//    · Doble caída más marcada (el prompt cae antes) y panorama por tecla (graves a la izquierda).
//
//  Reverse (Fase 12, D-061): una segunda copia de los mismos modos con la caída invertida
//  en el tiempo. Cada modo arranca casi en silencio y crece con su propia constante (|rot| > 1),
//  así que los agudos, que caen antes, aparecen al final: el sonido se abre al crecer, como una
//  grabación al revés. En "Length" llega al punto del ataque; si la tecla sigue pulsada, a partir
//  de ahí vuelve a caer de forma natural. Al soltar, la envolvente del parcial lo corta.
//  Además entra desde el silencio (curva cuadrática hasta "Length"): en el grave, que cae muy
//  despacio, la caída invertida sola apenas crecería.
//
//  Sin asignaciones en el hilo de audio: todo son arrays de tamaño fijo.
// =====================================================================================
class PianoModel
{
public:
    static constexpr int maxModes = 64;
    static constexpr int blockMax = 16;

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        reset();
    }

    void reset() noexcept
    {
        numModes = 0;
        alive = false;
        elapsed = 0;
        clickEnv = thumpEnv = 0.0f;
        reverseMix = 0.0f;
        reversePeaked = false;
    }

    // Prepara una nota. baseSemis = nota MIDI (con afinación) a la que se calculan las frecuencias.
    void noteOn (int midiNote, float velocity, std::uint32_t seed, const PianoParams& p) noexcept
    {
        noise.seed (seed * 2246822519u + 7u);
        std::uint32_t s = seed | 1u;

        // Afinación estirada (cents) y tamaño del instrumento (0 = cola, 1 = vertical).
        const double stretchCents = std::clamp (0.00033 * std::pow ((double) midiNote - 64.0, 3.0), -28.0, 28.0)
                                    * std::clamp ((double) p.inharmonicity, 0.0, 1.2);
        const double boxy = std::clamp (((double) p.inharmonicity - 1.0) / 0.6, 0.0, 1.0);

        const double f0 = 440.0 * std::exp2 ((midiNote - 69) / 12.0 + stretchCents / 1200.0);
        const double nyquistLimit = std::min (17000.0, sampleRate * 0.45);

        // Inarmonicidad B(nota): grave (cuerdas enrolladas) y agudo (cuerdas cortas) más inarmónicos.
        const double B = p.inharmonicity * (1.0e-4 * std::exp (0.058 * (midiNote - 60))
                                            + 1.5e-4 * std::exp (-0.09 * (midiNote - 21)));

        // En el grave hay una sola cuerda (o dos): menos batido.
        const double region = std::clamp ((midiNote - 30) / 24.0, 0.15, 1.0);
        const double detune = p.detuneCents * region;

        // T60 del fundamental (s): a más agudo, más corto.
        const double t60Fund = 40.0 * std::pow (f0 / 27.5, -0.5) * (double) p.decayScale;

        // Martillo: frecuencia de corte del paso bajo (Hz) según dureza y velocidad.
        const double fcBase = 700.0 * std::exp2 (3.0 * (double) p.hardness);
        const double fc = fcBase * (0.35 + 1.3 * std::pow ((double) velocity, 1.2));
        const double strike = 0.125;   // punto de golpeo: 1/8 de la cuerda

        // Cuerpo: inclinación en dB entre 100 Hz (+) y 4 kHz (−), proporcional a "body".
        const double bodyDb = 9.0 * (double) p.body;
        const double lnSpan = std::log (4000.0 / 100.0);

        double energy = 0.0;
        int count = 0;

        for (int n = 1; n <= maxModes; ++n)
        {
            const double fn = n * f0 * std::sqrt (1.0 + B * n * n);
            if (fn > nyquistLimit)
                break;

            // Amplitud: golpeo × martillo × pendiente suave × cuerpo.
            const double comb = std::abs (std::sin (3.141592653589793 * n * strike));
            const double hammer = 1.0 / (1.0 + (fn / fc) * (fn / fc));
            const double slope = 1.0 / std::sqrt ((double) n);
            const double x = std::clamp (std::log (std::max (fn, 1.0) / 100.0) / lnSpan, 0.0, 1.0);
            const double tilt = std::pow (10.0, bodyDb * (0.5 - x) / 20.0);
            const double a = comb * hammer * hammer * slope * tilt * boardGain (fn, boxy);

            // Decaimiento: los agudos caen antes.
            const double t60 = t60Fund / (1.0 + 1.0 * std::pow (fn / 1800.0, 1.6));
            const double t60Fast = std::max (0.12, t60 * 0.45);

            const double wBase = 2.0 * 3.141592653589793 * fn / sampleRate;
            const double jitter = 1.0 + 0.4 * (randomUnit (s) - 0.5);
            const double sign = randomUnit (s) < 0.5 ? -1.0 : 1.0;
            const double wBeat = wBase * std::exp2 (sign * detune * jitter / 1200.0);

            const auto i = (size_t) count;
            omega[0][i] = wBase;
            omega[1][i] = wBeat;
            decay[0][i] = std::exp (-6.907755 / (t60Fast * sampleRate));
            decay[1][i] = std::exp (-6.907755 / (t60 * sampleRate));
            weight[i] = (float) a;

            // Cada modo tiene su posición estéreo (reparto uniforme 0..1 por sección áurea): el aftersound
            // se abre con "width" y el prompt, con la mitad.
            // + panorama por tecla: los graves se oyen algo a la izquierda y los agudos a la derecha.
            const double keyPos = std::clamp ((midiNote - 64.0) / 40.0, -1.0, 1.0);
            const double pos = 2.0 * std::fmod (n * 0.6180339887 + 0.37, 1.0) - 1.0 + 0.3 * keyPos;
            for (size_t g = 0; g < 2; ++g)
            {
                const double amount = (g == 0 ? 0.45 : 0.9) * (double) p.width;
                panL[g][i] = (float) std::max (0.05, 1.0 - amount * pos);
                panR[g][i] = (float) std::max (0.05, 1.0 + amount * pos);
            }
            deadAfter[i] = (std::int64_t) (t60 * sampleRate * 1.3);   // -90 dB sobre la amplitud inicial

            // Energía media de los primeros 250 ms (no la inicial): así una nota aguda, que se apaga antes,
            // no suena más baja que una grave a igual velocidad.
            double envSum = 0.0;
            for (int q = 0; q < 5; ++q)
            {
                const double tq = 0.025 + 0.05 * q;
                const double e = 0.62 * std::exp (-6.907755 * tq / t60Fast) + 0.38 * std::exp (-6.907755 * tq / t60);
                envSum += e * e;
            }
            energy += a * a * std::max (envSum / 5.0, 0.3);   // tope: a lo sumo ≈ +5 dB de compensación
            ++count;
        }

        numModes = count;

        // ---- Reverse ----
        reverseMix = std::clamp (p.reverseMix, 0.0f, 1.0f);
        reverseSamples = (std::int64_t) (std::clamp ((double) p.reverseLength, 0.3, 3.5) * sampleRate);
        reversePeaked = false;

        // Normalización: mismo nivel en los primeros 250 ms en todas las notas y velocidades (la dinámica la da "Vel > Level").
        // En el grave los picos son más altos (muchos modos suman a la vez): se recorta hasta 3,5 dB por debajo del Fa#3.
        const double bassTrim = std::pow (10.0, -std::min (3.5, std::max (0.0, (54 - midiNote) * 0.15)) / 20.0);
        const double norm = energy > 1.0e-12 ? 0.42 * bassTrim / std::sqrt (energy) : 0.0;

        for (int i = 0; i < numModes; ++i)
        {
            const auto k = (size_t) i;
            const float amp = (float) (weight[k] * norm);
            // Prompt 0.62 / aftersound 0.38; fase seno (arranca en 0: sin clic).
            zr[0][k] = amp * 0.62f;  zi[0][k] = 0.0f;
            zr[1][k] = amp * 0.38f;  zi[1][k] = 0.0f;
            deadAfter[k] = std::max<std::int64_t> (deadAfter[k], 4800);

            if (reverseMix > 0.0f)
            {
                // Empieza donde estaría el modo tras 'Length' segundos y crece hasta su valor de ataque.
                // Los modos que caen muy rápido se limitan a −240 dB de recorrido (si no, su crecimiento
                // no cabe en coma flotante): llegan al final igual, con una subida algo más suave.
                for (size_t g = 0; g < 2; ++g)
                {
                    revDecay[g][k] = std::max (decay[g][k], std::pow (1.0e-12, 1.0 / (double) std::max<std::int64_t> (1, reverseSamples)));
                    const double start = std::pow (revDecay[g][k], (double) reverseSamples);
                    rzr[g][k] = (float) ((g == 0 ? 0.62 : 0.38) * amp * start);
                    rzi[g][k] = 0.0f;
                }
                deadAfter[k] += reverseSamples;
            }
        }

        ratioApplied = 1.0;
        setRotation (1.0);

        // Ruido de martillo (clic) y golpe grave (al revés no hay golpe al principio).
        const float v2 = velocity * velocity;
        clickAmp = 0.10f * p.thump * v2 * (1.0f - reverseMix);
        thumpAmp = 0.16f * p.thump * velocity * (note2Thump (midiNote)) * (1.0f - reverseMix);
        clickCut = (float) std::clamp (2.0 * 3.141592653589793 * (1500.0 + 6000.0 * p.hardness * velocity) / sampleRate, 0.01, 0.9);
        thumpCut = (float) (2.0 * 3.141592653589793 * 220.0 / sampleRate);
        clickDecay = (float) std::exp (-1.0 / (0.006 * sampleRate));
        thumpDecay = (float) std::exp (-1.0 / (0.030 * sampleRate));
        clickEnv = 1.0f;
        thumpEnv = 1.0f;
        clickLp = thumpLp = 0.0f;

        elapsed = 0;
        alive = numModes > 0;
    }

    // Cambia la altura respecto a la nota original (glide, bend, vibrato): ratio de frecuencia.
    void setPitchRatio (double ratio) noexcept
    {
        if (std::abs (ratio - ratioApplied) > 1.0e-6)
            setRotation (ratio);
    }

    bool isAlive() const noexcept { return alive; }

    // Sobrescribe left/right con numSamples (≤ blockMax) muestras.
    void render (float* left, float* right, int numSamples) noexcept
    {
        float sumL[blockMax] = {}, sumR[blockMax] = {};

        // Al llegar al punto del ataque, los modos invertidos pasan a caer con normalidad.
        if (reverseMix > 0.0f && ! reversePeaked && elapsed >= reverseSamples)
        {
            reversePeaked = true;
            setRotation (ratioApplied);
        }

        const float fwdGain = 1.0f - reverseMix;
        for (int i = 0; i < numModes && fwdGain > 0.0f; ++i)
        {
            const auto k = (size_t) i;
            float ar = zr[0][k], ai = zi[0][k];
            const float rar = rotR[0][k], rai = rotI[0][k];
            float br = zr[1][k], bi = zi[1][k];
            const float rbr = rotR[1][k], rbi = rotI[1][k];
            const float alL = panL[0][k], alR = panR[0][k], blL = panL[1][k] * 0.8f, blR = panR[1][k] * 0.8f;

            for (int s = 0; s < numSamples; ++s)
            {
                const float nar = ar * rar - ai * rai;
                ai = ar * rai + ai * rar;
                ar = nar;
                const float nbr = br * rbr - bi * rbi;
                bi = br * rbi + bi * rbr;
                br = nbr;
                sumL[s] += (ai * alL + bi * blL) * fwdGain;
                sumR[s] += (ai * alR + bi * blR) * fwdGain;
            }

            zr[0][k] = ar; zi[0][k] = ai;
            zr[1][k] = br; zi[1][k] = bi;
        }

        // Entrada desde el silencio (curva cuadrática hasta 'Length'): sin ella, una nota grave, que cae
        // muy despacio, apenas "crecería" unos dB. Por muestra: sin escalones.
        float revSum[blockMax] = {}, revSumR[blockMax] = {};
        for (int i = 0; i < numModes && reverseMix > 0.0f; ++i)
        {
            const auto k = (size_t) i;
            float ar = rzr[0][k], ai = rzi[0][k];
            const float rar = rrotR[0][k], rai = rrotI[0][k];
            float br = rzr[1][k], bi = rzi[1][k];
            const float rbr = rrotR[1][k], rbi = rrotI[1][k];
            const float alL = panL[0][k] * reverseMix, alR = panR[0][k] * reverseMix;
            const float blL = panL[1][k] * 0.8f * reverseMix, blR = panR[1][k] * 0.8f * reverseMix;

            for (int s = 0; s < numSamples; ++s)
            {
                const float nar = ar * rar - ai * rai;
                ai = ar * rai + ai * rar;
                ar = nar;
                const float nbr = br * rbr - bi * rbi;
                bi = br * rbi + bi * rbr;
                br = nbr;
                revSum[s] += ai * alL + bi * blL;
                revSumR[s] += ai * alR + bi * blR;
            }

            rzr[0][k] = ar; rzi[0][k] = ai;
            rzr[1][k] = br; rzi[1][k] = bi;
        }
        if (reverseMix > 0.0f)
            for (int s = 0; s < numSamples; ++s)
            {
                const double x = std::min (1.0, (double) (elapsed + s) / (double) std::max<std::int64_t> (1, reverseSamples));
                const float fade = (float) (x * x);
                sumL[s] += revSum[s] * fade;
                sumR[s] += revSumR[s] * fade;
            }

        for (int s = 0; s < numSamples; ++s)
        {
            float extra = 0.0f;
            if (thumpEnv > 1.0e-4f)
            {
                clickLp += clickCut * (noise.next() - clickLp);
                thumpLp += thumpCut * (noise.next() - thumpLp);
                extra = clickLp * clickAmp * clickEnv + thumpLp * thumpAmp * thumpEnv * 3.0f;
                clickEnv *= clickDecay;
                thumpEnv *= thumpDecay;
            }

            left[s]  = sumL[s] + extra;
            right[s] = sumR[s] + extra;
        }

        elapsed += numSamples;
        while (numModes > 0 && elapsed > deadAfter[(size_t) (numModes - 1)])
            --numModes;

        if (numModes == 0 && thumpEnv <= 1.0e-4f)
            alive = false;
    }

private:
    // Respuesta de la tabla armónica (ganancia lineal) a la frecuencia f. boxy: 0 = cola, 1 = vertical.
    static double boardGain (double f, double boxy) noexcept
    {
        // Paso alto de 2.º orden: la tabla irradia poco por debajo de ~70 Hz (más arriba en el vertical).
        const double fc = 70.0 + 28.0 * boxy;
        const double hp = 1.0 / std::sqrt (1.0 + std::pow (fc / f, 4.0));

        // Resonancias (+) y valles (−): campana lorentziana en dB. Cola y vertical se mezclan con boxy.
        struct Peak { double fGrand, fUpright, gGrand, gUpright, q; };
        static constexpr Peak peaks[] = {
            {  110.0,  150.0,  2.0,  2.5, 1.4 },
            {  230.0,  290.0,  1.5,  4.0, 1.6 },
            {  410.0,  520.0,  1.5,  2.0, 1.8 },
            {  620.0,  700.0, -2.0, -2.5, 3.0 },
            {  880.0,  880.0,  2.0,  3.5, 2.2 },
            { 1450.0, 1250.0, -2.0, -3.0, 3.5 },
            { 2300.0, 1900.0,  2.5,  1.0, 2.5 },
            { 3500.0, 2800.0,  1.5, -1.5, 2.0 },
        };

        double db = 0.0;
        for (const auto& pk : peaks)
        {
            const double fp = pk.fGrand + (pk.fUpright - pk.fGrand) * boxy;
            const double gp = pk.gGrand + (pk.gUpright - pk.gGrand) * boxy;
            const double x = pk.q * (f / fp - fp / f);
            db += gp / (1.0 + x * x);
        }
        // La caja de madera del vertical apaga los agudos: hasta −4 dB hacia 8 kHz.
        db -= 4.0 * boxy * std::clamp (std::log2 (std::max (f, 1.0) / 2000.0) / 2.0, 0.0, 1.0);

        return hp * std::pow (10.0, db / 20.0);
    }

    static float note2Thump (int note) noexcept
    {
        // El golpe grave pesa más en las notas bajas.
        return std::clamp ((84.0f - (float) note) / 48.0f, 0.15f, 1.0f);
    }

    static double randomUnit (std::uint32_t& s) noexcept
    {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return (double) s / 4294967296.0;
    }

    void setRotation (double ratio) noexcept
    {
        ratioApplied = ratio;
        for (size_t g = 0; g < 2; ++g)
            for (int i = 0; i < numModes; ++i)
            {
                const auto k = (size_t) i;
                const double w = omega[g][k] * ratio;
                rotR[g][k] = (float) (decay[g][k] * std::cos (w));
                rotI[g][k] = (float) (decay[g][k] * std::sin (w));
                // Reverse: antes del ataque crece (1/caída); después cae como la nota normal.
                const double m = reversePeaked ? decay[g][k] : 1.0 / revDecay[g][k];
                rrotR[g][k] = (float) (m * std::cos (w));
                rrotI[g][k] = (float) (m * std::sin (w));
            }
    }

    double sampleRate = 48000.0;
    int numModes = 0;
    bool alive = false;
    std::int64_t elapsed = 0;
    double ratioApplied = 1.0;

    // Índice 0 = prompt, 1 = aftersound.
    std::array<std::array<double, maxModes>, 2> omega {}, decay {}, revDecay {};
    std::array<std::array<float, maxModes>, 2> zr {}, zi {}, rotR {}, rotI {};
    std::array<std::array<float, maxModes>, 2> panL {}, panR {};   // reparto estéreo por modo
    std::array<std::array<float, maxModes>, 2> rzr {}, rzi {}, rrotR {}, rrotI {};   // Reverse
    float reverseMix = 0.0f;
    std::int64_t reverseSamples = 0;
    bool reversePeaked = false;
    std::array<float, maxModes> weight {};
    std::array<std::int64_t, maxModes> deadAfter {};

    NoiseSource noise;
    float clickAmp = 0, thumpAmp = 0, clickCut = 0.1f, thumpCut = 0.03f;
    float clickDecay = 0.99f, thumpDecay = 0.999f, clickEnv = 0, thumpEnv = 0, clickLp = 0, thumpLp = 0;
};
}
