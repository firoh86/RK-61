#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace rk61::dsp
{
// =====================================================================================
//  PianoSpace — lo que hace "grande" a un piano de cola (Fase 12, D-061). Sin muestras.
//
//  Va una sola vez para todo el sintetizador (no por voz): las notas en modo Piano le
//  mandan su señal por dos envíos (Resonance y Room del parcial).
//
//  1) Resonancia por simpatía y del pedal: 48 "cuerdas" (Do2–Si5) hechas con un filtro
//     peine afinado cada una (retardo = un periodo, realimentación con paso bajo: los
//     armónicos altos se apagan antes, como en una cuerda real). Solo vibran las cuerdas
//     libres:
//       · pedal pisado → todas (el piano "se abre" y las notas se funden);
//       · pedal arriba → solo las de las teclas pulsadas; el resto tiene el apagador puesto.
//     Una cuerda con apagador no recibe señal y lo que tuviera se apaga en ~0,1 s.
//  2) Sala (cerca ↔ lejos): reflexiones tempranas estéreo (paredes, tapa) con un paso bajo
//     suave, para que el piano suene en un espacio y no solo "seco + reverb".
//
//  Sin reservas en el audio: las líneas se dimensionan en prepare().
// =====================================================================================
class PianoSpace
{
public:
    static constexpr int firstNote = 36, numStrings = 48;   // Do2 … Si5

    void prepare (double sr, int maxBlock)
    {
        sampleRate = sr;
        for (int s = 0; s < numStrings; ++s)
        {
            auto& st = strings[(size_t) s];
            const double f0 = 440.0 * std::exp2 ((firstNote + s - 69) / 12.0);
            st.delay = sr / f0;
            st.line.assign ((size_t) std::ceil (st.delay) + 4, 0.0f);
            // Paso bajo del lazo: más apagado en el grave (cuerdas entorchadas) que en el agudo.
            st.lpCoef = (float) std::clamp (0.35 + 0.25 * (s / (double) numStrings), 0.2, 0.7);
            // Reparto estéreo desde el sitio del pianista: graves a la izquierda, agudos a la derecha.
            const float pos = -0.7f + 1.4f * (float) s / (float) (numStrings - 1);
            st.gainL = std::sqrt (0.5f * (1.0f - pos));
            st.gainR = std::sqrt (0.5f * (1.0f + pos));
        }
        const int maxEr = (int) std::ceil (0.05 * sr) + 4;
        erLine.assign ((size_t) maxEr, 0.0f);
        scratch.assign ((size_t) std::max (1, maxBlock), 0.0f);
        reset();
    }

    void reset() noexcept
    {
        for (auto& st : strings)
        {
            std::fill (st.line.begin(), st.line.end(), 0.0f);
            st.write = 0;
            st.lp = 0.0f;
            st.free = 0.0f;
        }
        std::fill (erLine.begin(), erLine.end(), 0.0f);
        erWrite = 0;
        erLpL = erLpR = 0.0f;
        quiet = true;
    }

    // pedal 0..1 (con medio pedal), keyHeld(note) dice si la tecla está pulsada.
    template <typename KeyHeldFn>
    void process (const float* sendReso, const float* sendRoom, float* left, float* right, int n,
                  float pedal, KeyHeldFn keyHeld) noexcept
    {
        if (strings[0].line.empty())
            return;

        // ¿Hay algo que hacer? (entrada nula y todo apagado → nada)
        bool input = false;
        for (int i = 0; i < n && ! input; ++i)
            input = sendReso[i] != 0.0f || sendRoom[i] != 0.0f;
        if (! input && quiet)
            return;

        // ---- 1) Cuerdas por simpatía ----
        const double t60Free = 7.0, t60Damped = 0.1;
        const float smooth = 1.0f - std::exp (-(float) n / (0.01f * (float) sampleRate));   // 10 ms
        float energy = 0.0f;

        for (int s = 0; s < numStrings; ++s)
        {
            auto& st = strings[(size_t) s];
            const float target = std::max (std::clamp ((pedal - 0.1f) / 0.8f, 0.0f, 1.0f), keyHeld (firstNote + s) ? 1.0f : 0.0f);
            st.free += (target - st.free) * smooth;

            // T60 de la cuerda libre: algo más corto en el agudo; con apagador, ~0,1 s.
            const double t60 = t60Damped + (t60Free * std::pow (2.0, -(s / 24.0)) - t60Damped) * st.free;
            const float g = (float) std::pow (10.0, -3.0 * st.delay / (t60 * sampleRate));
            // Entrada solo si la cuerda está libre; (1 − g) iguala la ganancia en resonancia.
            const float inject = (1.0f - g) * st.free * 6.0f;

            const int size = (int) st.line.size();
            const float d = (float) st.delay;
            for (int i = 0; i < n; ++i)
            {
                float readPos = (float) st.write - d;
                if (readPos < 0.0f) readPos += (float) size;
                const int i0 = (int) readPos;
                const float frac = readPos - (float) i0;
                const int i1 = i0 + 1 >= size ? 0 : i0 + 1;
                const float delayed = st.line[(size_t) i0] + frac * (st.line[(size_t) i1] - st.line[(size_t) i0]);

                st.lp += st.lpCoef * (delayed - st.lp);          // pérdidas: los armónicos altos caen antes
                const float y = st.lp * g + sendReso[i] * inject;
                st.line[(size_t) st.write] = y;
                if (++st.write >= size) st.write = 0;

                left[i]  += delayed * st.gainL * outGain;
                right[i] += delayed * st.gainR * outGain;
                energy += std::abs (delayed);
            }
        }

        // ---- 2) Sala: reflexiones tempranas ----
        static constexpr std::array<float, 6> tapsMsL { 7.1f, 13.3f, 19.7f, 27.9f, 34.3f, 43.1f };
        static constexpr std::array<float, 6> tapsMsR { 8.9f, 11.7f, 22.3f, 25.1f, 38.9f, 46.3f };
        static constexpr std::array<float, 6> tapGain { 0.62f, 0.5f, 0.42f, 0.34f, 0.27f, 0.21f };
        const int erSize = (int) erLine.size();
        const float erLpCoef = (float) (1.0 - std::exp (-2.0 * 3.141592653589793 * 5500.0 / sampleRate));
        for (int i = 0; i < n; ++i)
        {
            erLine[(size_t) erWrite] = sendRoom[i];
            float l = 0.0f, r = 0.0f;
            for (size_t t = 0; t < tapsMsL.size(); ++t)
            {
                int a = erWrite - (int) (tapsMsL[t] * 0.001f * (float) sampleRate);
                int b = erWrite - (int) (tapsMsR[t] * 0.001f * (float) sampleRate);
                if (a < 0) a += erSize;
                if (b < 0) b += erSize;
                l += erLine[(size_t) a] * tapGain[t];
                r += erLine[(size_t) b] * tapGain[t];
            }
            if (++erWrite >= erSize) erWrite = 0;
            erLpL += erLpCoef * (l - erLpL);
            erLpR += erLpCoef * (r - erLpR);
            left[i]  += erLpL * roomGain;
            right[i] += erLpR * roomGain;
            energy += std::abs (sendRoom[i]) + std::abs (erLpL);
        }

        quiet = energy < 1.0e-6f;
    }

private:
    struct String
    {
        std::vector<float> line;
        double delay = 100.0;
        int write = 0;
        float lp = 0.0f, lpCoef = 0.4f, free = 0.0f, gainL = 0.7f, gainR = 0.7f;
    };

    static constexpr float outGain = 0.3f;    // calibrado con las pruebas (resonancia audible, sin tapar la nota)
    static constexpr float roomGain = 0.9f;

    double sampleRate = 48000.0;
    std::array<String, numStrings> strings {};
    std::vector<float> erLine, scratch;
    int erWrite = 0;
    float erLpL = 0.0f, erLpR = 0.0f;
    bool quiet = true;
};
}
