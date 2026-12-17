// =====================================================================================
//  rk61_render — renderizado offline y pruebas automáticas del motor RK-61.
//
//  Uso:
//    rk61_render [--out archivo.wav] [--preset archivo.zpreset] [--sr 48000] [--block 256]
//
//  Ejecuta una batería de escenarios MIDI (pedal, medio pedal, robo de voces, pánico,
//  pitch bend, glide...) sobre el procesador real, comprueba resultados medibles y
//  escribe todo el audio en un único WAV (con silencios entre escenarios) para escucharlo.
//  Código de salida: 0 si todas las comprobaciones pasan, 1 si alguna falla.
// =====================================================================================

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include "../../Source/PluginProcessor.h"

#include <chrono>
#include <cmath>
#include <functional>
#include <iostream>

using namespace rk61;

namespace
{
struct Event
{
    double time;
    juce::MidiMessage message;
    juce::String paramId {};      // si no está vacío: cambio de parámetro en vez de MIDI
    float paramValue = 0.0f;
};

struct Render
{
    double sampleRate = 48000.0;
    int blockSize = 256;
    juce::AudioBuffer<float> audio;
    std::vector<int> voicesPerBlock;
    double cpuSeconds = 0.0;
    float maxLimiterDb = 0.0f;   // mayor reducción del limitador durante el render

    int voicesAt (double t) const
    {
        const auto i = (size_t) juce::jlimit (0, (int) voicesPerBlock.size() - 1, (int) (t * sampleRate / blockSize));
        return voicesPerBlock[i];
    }

    int maxVoices() const
    {
        int m = 0;
        for (auto v : voicesPerBlock) m = juce::jmax (m, v);
        return m;
    }

    float rms (double t0, double t1) const
    {
        const int a = (int) (t0 * sampleRate), b = juce::jmin (audio.getNumSamples(), (int) (t1 * sampleRate));
        return b > a ? audio.getRMSLevel (0, a, b - a) : 0.0f;
    }

    float rmsCh (double t0, double t1, int ch) const
    {
        const int a = (int) (t0 * sampleRate), b = juce::jmin (audio.getNumSamples(), (int) (t1 * sampleRate));
        return b > a ? audio.getRMSLevel (ch, a, b - a) : 0.0f;
    }

    float mean (double t0, double t1) const
    {
        const int a = (int) (t0 * sampleRate), b = juce::jmin (audio.getNumSamples(), (int) (t1 * sampleRate));
        double s = 0;
        for (int i = a; i < b; ++i) s += audio.getSample (0, i);
        return b > a ? (float) (s / (b - a)) : 0.0f;
    }

    float peak() const { return audio.getMagnitude (0, audio.getNumSamples()); }

    bool hasNaN() const
    {
        for (int ch = 0; ch < audio.getNumChannels(); ++ch)
            for (int i = 0; i < audio.getNumSamples(); ++i)
                if (! std::isfinite (audio.getSample (ch, i)))
                    return true;
        return false;
    }

    // Frecuencia por cruces ascendentes por cero (interpolados) entre t0 y t1.
    double frequency (double t0, double t1, int channel = 0) const
    {
        const auto* x = audio.getReadPointer (channel);
        const int a = (int) (t0 * sampleRate), b = juce::jmin (audio.getNumSamples(), (int) (t1 * sampleRate));
        double first = -1.0, last = -1.0;
        int crossings = 0;

        for (int i = a + 1; i < b; ++i)
        {
            if (x[i - 1] <= 0.0f && x[i] > 0.0f)
            {
                const double frac = x[i - 1] / (double) (x[i - 1] - x[i]);
                const double t = (i - 1) + frac;
                if (first < 0.0) first = t; else ++crossings;
                last = t;
            }
        }

        return crossings > 0 ? crossings * sampleRate / (last - first) : 0.0;
    }

    // RMS de la parte aguda (paso alto de 4.º orden en 'hz') entre t0 y t1.
    float highRms (double t0, double t1, double hz) const
    {
        const double w0 = 2.0 * juce::MathConstants<double>::pi * hz / sampleRate;
        const double alpha = std::sin (w0) / (2.0 * 0.7071), cw = std::cos (w0), a0 = 1.0 + alpha;
        const double b0 = (1.0 + cw) / 2.0 / a0, b1 = -(1.0 + cw) / a0, b2 = b0, a1 = -2.0 * cw / a0, a2 = (1.0 - alpha) / a0;

        const auto* x = audio.getReadPointer (0);
        const int a = (int) (t0 * sampleRate), b = juce::jmin (audio.getNumSamples(), (int) (t1 * sampleRate));
        const int start = juce::jmax (0, a - (int) (0.05 * sampleRate));   // 50 ms para asentar el filtro
        // Dos etapas en serie = 24 dB/oct, para que la fundamental no se cuele en la medida.
        double s1[4] {}, s2[4] {}, sum = 0;
        auto stage = [&] (double in, double* st)
        {
            const double y = b0 * in + b1 * st[0] + b2 * st[1] - a1 * st[2] - a2 * st[3];
            st[1] = st[0]; st[0] = in; st[3] = st[2]; st[2] = y;
            return y;
        };
        for (int i = start; i < b; ++i)
        {
            const double y = stage (stage (x[i], s1), s2);
            if (i >= a) sum += y * y;
        }
        return b > a ? (float) std::sqrt (sum / (b - a)) : 0.0f;
    }

    // Frecuencia del pico espectral entre fLo y fHi (ventana Hann sobre [t0, t1], Goertzel cada 0,1 Hz
    // con interpolación parabólica). Sirve para medir parciales sueltos de un sonido complejo.
    double spectrumPeak (double t0, double t1, double fLo, double fHi, double* magnitude = nullptr) const
    {
        const auto* x = audio.getReadPointer (0);
        const int a = (int) (t0 * sampleRate), b = juce::jmin (audio.getNumSamples(), (int) (t1 * sampleRate));
        const int n = b - a;
        if (n < 64)
            return 0.0;

        std::vector<double> w ((size_t) n);
        for (int i = 0; i < n; ++i)
            w[(size_t) i] = x[a + i] * (0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * i / (n - 1)));

        auto mag = [&] (double f)
        {
            const double coeff = 2.0 * std::cos (2.0 * juce::MathConstants<double>::pi * f / sampleRate);
            double s1 = 0, s2 = 0;
            for (int i = 0; i < n; ++i) { const double s0 = w[(size_t) i] + coeff * s1 - s2; s2 = s1; s1 = s0; }
            return std::sqrt (juce::jmax (0.0, s1 * s1 + s2 * s2 - coeff * s1 * s2));
        };

        const double step = 0.1;
        double best = 0, bestF = fLo;
        for (double f = fLo; f <= fHi; f += step)
        {
            const double m = mag (f);
            if (m > best) { best = m; bestF = f; }
        }
        const double ml = mag (bestF - step), mr = mag (bestF + step);
        const double den = ml - 2.0 * best + mr;
        if (magnitude != nullptr) *magnitude = best;
        return den < 0.0 ? bestF + 0.5 * step * (ml - mr) / den : bestF;
    }

    // Correlación L/R (1 = mono idéntico; menos = más apertura estéreo).
    double correlation (double t0, double t1) const
    {
        const auto* l = audio.getReadPointer (0);
        const auto* r = audio.getReadPointer (1);
        const int a = (int) (t0 * sampleRate), b = juce::jmin (audio.getNumSamples(), (int) (t1 * sampleRate));
        double sl = 0, sr = 0, slr = 0;
        for (int i = a; i < b; ++i) { sl += l[i] * l[i]; sr += r[i] * r[i]; slr += l[i] * r[i]; }
        return sl > 0 && sr > 0 ? slr / std::sqrt (sl * sr) : 1.0;
    }

    // Variación de frecuencia: máx/mín de la frecuencia medida en ventanas de 'win' s.
    double frequencyRatio (double t0, double t1, double win = 0.02) const
    {
        double lo = 1e9, hi = 0;
        for (double t = t0; t + win <= t1; t += win)
        {
            const double f = frequency (t, t + win);
            if (f > 0) { lo = juce::jmin (lo, f); hi = juce::jmax (hi, f); }
        }
        return hi > 0 ? hi / lo : 0.0;
    }

    // Variación de nivel: mín/máx del RMS en ventanas de 'win' s.
    float levelRatio (double t0, double t1, double win = 0.02) const
    {
        float lo = 1e9f, hi = 0;
        for (double t = t0; t + win <= t1; t += win)
        {
            const float v = rms (t, t + win);
            lo = juce::jmin (lo, v); hi = juce::jmax (hi, v);
        }
        return hi > 0 ? lo / hi : 1.0f;
    }

    // Detector de clics: máximo de la segunda diferencia |x[n] - 2x[n-1] + x[n-2]|.
    float maxSecondDifference() const
    {
        const auto* x = audio.getReadPointer (0);
        float m = 0.0f;
        for (int i = 2; i < audio.getNumSamples(); ++i)
            m = juce::jmax (m, std::abs (x[i] - 2.0f * x[i - 1] + x[i - 2]));
        return m;
    }
};

using ParamMap = std::vector<std::pair<juce::String, float>>;

Render renderScenario (const std::vector<Event>& events, double duration, const ParamMap& params,
                       const juce::File& presetFile, double sampleRate, int blockSize)
{
    PluginProcessor proc;

    if (presetFile.existsAsFile())
        proc.getPresetManager().loadPreset (presetFile);

    auto setParam = [&proc] (const juce::String& id, float value)
    {
        auto* p = proc.getState().getParameter (id);
        jassert (p != nullptr);
        if (p != nullptr)
            p->setValueNotifyingHost (p->convertTo0to1 (value));
    };

    for (auto& [id, value] : params)
        setParam (id, value);

    proc.setPlayConfigDetails (0, 2, sampleRate, blockSize);
    proc.prepareToPlay (sampleRate, blockSize);

    Render r;
    r.sampleRate = sampleRate;
    r.blockSize = blockSize;

    const int total = (int) std::ceil (duration * sampleRate);
    r.audio.setSize (2, total);
    r.audio.clear();

    juce::AudioBuffer<float> block (2, blockSize);
    juce::MidiBuffer midi;

    const auto start = std::chrono::steady_clock::now();

    for (int pos = 0; pos < total; pos += blockSize)
    {
        const int n = juce::jmin (blockSize, total - pos);
        block.setSize (2, n, false, false, true);
        midi.clear();

        for (const auto& e : events)
        {
            const int s = (int) std::lround (e.time * sampleRate);
            if (s >= pos && s < pos + n)
            {
                if (e.paramId.isNotEmpty())
                    setParam (e.paramId, e.paramValue);     // al principio del bloque
                else
                    midi.addEvent (e.message, s - pos);
            }
        }

        proc.processBlock (block, midi);

        for (int ch = 0; ch < 2; ++ch)
            r.audio.copyFrom (ch, pos, block, ch, 0, n);

        r.voicesPerBlock.push_back (proc.getActiveVoiceCount());
        r.maxLimiterDb = juce::jmax (r.maxLimiterDb, proc.takeLimiterReductionDb());
    }

    r.cpuSeconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    proc.releaseResources();
    return r;
}

// --- Ayudas para escribir escenarios ---------------------------------------------------
juce::MidiMessage on (int note, int vel = 100) { return juce::MidiMessage::noteOn (1, note, (juce::uint8) vel); }
juce::MidiMessage off (int note)                { return juce::MidiMessage::noteOff (1, note); }
juce::MidiMessage cc (int num, int value)       { return juce::MidiMessage::controllerEvent (1, num, value); }
juce::MidiMessage bend (int value)              { return juce::MidiMessage::pitchWheel (1, value); }
double noteHz (double note)                     { return 440.0 * std::pow (2.0, (note - 69.0) / 12.0); }

struct Checker
{
    int failures = 0;

    void expect (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "   [OK]    " : "   [FALLO] ") << what << "\n";
        if (! ok) ++failures;
    }

    void expectNear (double value, double target, double tolerancePct, const juce::String& what)
    {
        const bool ok = std::abs (value - target) <= std::abs (target) * tolerancePct / 100.0;
        expect (ok, what + " = " + juce::String (value, 2) + " (esperado " + juce::String (target, 2)
                    + juce::String::fromUTF8 (" ±") + juce::String (tolerancePct, 1) + "%)");
    }
};

struct Scenario
{
    juce::String name;
    juce::String description;
    double duration;
    std::vector<Event> events;
    ParamMap params;
    std::function<void (const Render&, Checker&)> check;
};

// Guardado y carga: estado del DAW, archivo .zpreset y rechazo de versiones futuras.
// Voice drift (D-071): ocho notas iguales seguidas (voces/semillas distintas) no suenan idénticas, pero la desviación es de unos
// pocos cents; con el drift apagado son idénticas y la altura es exacta.
void checkVoiceDrift (Checker& c, double sr, int block)
{
    std::vector<Event> ev;
    for (int i = 0; i < 8; ++i)
    {
        ev.push_back ({ 0.1 + i * 0.5, on (57) });
        ev.push_back ({ 0.4 + i * 0.5, off (57) });
    }
    const ParamMap sine { { ParamIDs::partial (0, ParamIDs::P::oscWave), 3.0f }, { ParamIDs::partial (0, ParamIDs::P::fltCutoff), 20000.0f },
                          { ParamIDs::partial (0, ParamIDs::P::fltKey), 0.0f } };
    auto cents = [&] (float amount)
    {
        voiceDriftAmount = amount;
        const auto r = renderScenario (ev, 4.3, sine, {}, sr, block);
        float lo = 1e9f, hi = -1e9f;
        for (int i = 0; i < 8; ++i)
        {
            const double f = r.frequency (0.15 + i * 0.5, 0.38 + i * 0.5);
            const float ct = (float) (1200.0 * std::log2 (f / 220.0));
            lo = juce::jmin (lo, ct); hi = juce::jmax (hi, ct);
        }
        voiceDriftAmount = 0.0f;
        return std::pair<float, float> { lo, hi };
    };
    const auto off = cents (0.0f), on = cents (1.0f);
    c.expect (off.second - off.first < 0.5f && std::abs (off.first) < 0.5f, juce::String::fromUTF8 ("drift apagado: las 8 notas iguales, ")
                 + juce::String (off.first, 2) + " … " + juce::String (off.second, 2) + " cents");
    c.expect (on.second - on.first > 0.8f && on.first > -3.6f && on.second < 3.6f, juce::String::fromUTF8 ("drift activo: ocho notas entre ")
                 + juce::String (on.first, 2) + " y " + juce::String (on.second, 2) + juce::String::fromUTF8 (" cents (variación 0,8 … ±3,6)"));
}

void checkStateRoundTrip (Checker& c)
{
    std::cout << "== estado_presets — " << juce::String::fromUTF8 ("guardar y cargar estado y presets") << "\n";

    auto setParam = [] (PluginProcessor& p, const juce::String& id, float v)
    {
        auto* param = p.getState().getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (v));
    };
    auto getParam = [] (PluginProcessor& p, const juce::String& id)
    {
        return p.getState().getRawParameterValue (id)->load();
    };

    PluginProcessor a;
    setParam (a, ParamIDs::masterGain, -12.5f);
    setParam (a, ParamIDs::voiceMode, 1.0f);
    setParam (a, ParamIDs::partial (0, ParamIDs::P::ampRelease), 1234.0f);

    juce::MemoryBlock state;
    a.getStateInformation (state);

    PluginProcessor b;
    b.setStateInformation (state.getData(), (int) state.getSize());
    c.expect (std::abs (getParam (b, ParamIDs::masterGain) + 12.5f) < 0.06f
              && juce::roundToInt (getParam (b, ParamIDs::voiceMode)) == 1
              && std::abs (getParam (b, ParamIDs::partial (0, ParamIDs::P::ampRelease)) - 1234.0f) < 1.0f,
              juce::String::fromUTF8 ("el estado del DAW recupera los valores"));

    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rk61_test.zpreset");
    c.expect (a.getPresetManager().savePreset (file), "guardar .zpreset");

    PluginProcessor d;
    c.expect (d.getPresetManager().loadPreset (file)
              && std::abs (getParam (d, ParamIDs::partial (0, ParamIDs::P::ampRelease)) - 1234.0f) < 1.0f
              && d.getPresetManager().getCurrentPresetName() == "rk61_test",
              "cargar .zpreset (valores y nombre)");

    auto xml = a.getPresetManager().createStateXml();
    xml->setAttribute ("formatVersion", presetFormatVersion + 1);
    c.expect (! d.getPresetManager().applyStateXml (*xml), juce::String::fromUTF8 ("rechaza presets de una versión futura"));

    file.deleteFile();
}

// Calibración del medidor LUFS con las referencias de ITU-R BS.1770.
void checkLoudnessMeter (Checker& c, double sampleRate)
{
    std::cout << "== medidor_lufs — " << juce::String::fromUTF8 ("calibración con señales de referencia") << "\n";

    auto measure = [sampleRate] (float ampL, float ampR, double hz)
    {
        dsp::LoudnessMeter m;
        m.prepare (sampleRate);
        const int n = (int) (3.0 * sampleRate);
        std::vector<float> l ((size_t) n), r ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const float s = (float) std::sin (2.0 * juce::MathConstants<double>::pi * hz * i / sampleRate);
            l[(size_t) i] = ampL * s;
            r[(size_t) i] = ampR * s;
        }
        m.process (l.data(), r.data(), n);
        return std::make_tuple (m.getMomentaryLufs(), m.getShortTermLufs(), dsp::LoudnessMeter::gainToDb (m.takePeak()));
    };

    // Norma: un seno de 1 kHz a 0 dBFS en un solo canal mide -3,01 LUFS.
    auto [m1, s1, p1] = measure (1.0f, 0.0f, 1000.0);
    c.expect (std::abs (m1 + 3.01f) < 0.1f, juce::String::fromUTF8 ("seno 1 kHz 0 dBFS en un canal = ") + juce::String (m1, 2) + " LUFS (norma: -3,01)");

    // Seno de 1 kHz a -20 dBFS en ambos canales ≈ -20 LUFS (±0,1).
    auto [m2, s2, p2] = measure (0.1f, 0.1f, 1000.0);
    c.expect (std::abs (m2 + 20.0f) < 0.15f && std::abs (s2 + 20.0f) < 0.15f,
              juce::String::fromUTF8 ("seno 1 kHz -20 dBFS estéreo: M ") + juce::String (m2, 2) + " / S " + juce::String (s2, 2) + " LUFS (esperado -20)");
    c.expect (std::abs (p2 + 20.0f) < 0.05f, "pico = " + juce::String (p2, 2) + " dBFS (esperado -20)");

    // Ponderación K: a 30 Hz el paso alto atenúa (debe medir bastante menos que a 1 kHz).
    auto [m3, s3, p3] = measure (0.1f, 0.1f, 30.0);
    c.expect (m3 < m2 - 1.0f, juce::String::fromUTF8 ("ponderación K atenúa graves (30 Hz: ") + juce::String (m3, 2) + " LUFS)");
}

// --- Fase 2: motor Analog ---------------------------------------------------------------
juce::String pid (int partial, const char* suffix) { return ParamIDs::partial (partial, suffix); }
juce::String pid (int partial, const juce::String& suffix) { return ParamIDs::partial (partial, suffix); }
Event param (double t, const juce::String& id, float v) { return { t, juce::MidiMessage(), id, v }; }
float db (float g) { return juce::Decibels::gainToDecibels (g, -150.0f); }

void addFase2Scenarios (std::vector<Scenario>& s)
{
    namespace P = ParamIDs::P;

    // Afinación correcta de cada forma de onda (La3 = 220 Hz, filtro abierto).
    const char* waveNames[] = { "Saw", "Square", "Triangle", "Sine" };
    for (int w = 0; w < 4; ++w)
    {
        s.push_back ({ juce::String ("onda_") + waveNames[w], juce::String::fromUTF8 ("Afinación de la onda ") + waveNames[w], 1.0,
            { { 0.05, on (57) }, { 0.9, off (57) } },
            { { pid (0, P::oscWave), (float) w }, { pid (0, P::fltCutoff), 20000.0f } },
            [] (const Render& r, Checker& c) { c.expectNear (r.frequency (0.3, 0.8), 220.0, 0.5, juce::String::fromUTF8 ("frecuencia La3")); } });
    }

    // D-073: ondas de distorsión de fase. Cada una mantiene la altura (La3), sin continua ni NaN, y se vuelve más
    // brillante al subir Pulse W (la cantidad). Brillo = RMS de la segunda diferencia / RMS.
    const char* pdNames[] = { "PD_Saw", "PD_Pulse", "PD_Reso" };
    for (int w = 0; w < 3; ++w)
        s.push_back ({ juce::String ("onda_") + pdNames[w], juce::String::fromUTF8 ("Onda de distorsión de fase ") + pdNames[w] + juce::String::fromUTF8 (": altura, continua y brillo según Pulse W"), 3.2,
            { { 0.05, on (57) }, param (1.1, pid (0, P::pulseWidth), 0.5f), param (2.1, pid (0, P::pulseWidth), 0.95f), { 3.1, off (57) } },
            { { pid (0, P::oscWave), (float) (5 + w) }, { pid (0, P::fltCutoff), 20000.0f }, { pid (0, P::pulseWidth), 0.05f }, { pid (0, P::ampSustain), 1.0f } },
            [w] (const Render& r, Checker& c)
            {
                auto bright = [&r] (double t0, double t1)
                {
                    const auto* x = r.audio.getReadPointer (0);
                    const int a = (int) (t0 * r.sampleRate), b = (int) (t1 * r.sampleRate);
                    double e2 = 0, e0 = 0;
                    for (int i = a + 2; i < b; ++i) { const double d = x[i] - 2.0 * x[i - 1] + x[i - 2]; e2 += d * d; e0 += (double) x[i] * x[i]; }
                    return std::sqrt (e2 / juce::jmax (1e-12, e0));
                };
                c.expectNear (r.frequency (0.3, 0.9), 220.0, 0.6, juce::String::fromUTF8 ("frecuencia La3 con la cantidad al mínimo"));
                // PD Reso con la cantidad al máximo: el pico dominante es la resonancia (k = 16 → 3520 Hz).
                c.expectNear (r.frequency (2.4, 3.0), w == 2 ? 3520.0 : 220.0, 0.6, juce::String::fromUTF8 (w == 2 ? "pico de resonancia a 16 × f0" : "frecuencia La3 con la cantidad al máximo"));
                const double b0 = bright (0.3, 0.9), b1 = bright (1.4, 2.0), b2 = bright (2.4, 3.0);
                c.expect (b1 > b0 * 1.05 && b2 > b1 * 1.05, juce::String::fromUTF8 ("más brillo al subir Pulse W (") + juce::String (b0, 3) + " < " + juce::String (b1, 3) + " < " + juce::String (b2, 3) + ")");
                const auto* x = r.audio.getReadPointer (0);
                double dc = 0; const int a = (int) (2.4 * r.sampleRate), b = (int) (3.0 * r.sampleRate);
                for (int i = a; i < b; ++i) dc += x[i];
                dc /= (b - a);
                c.expect (std::abs (dc) < 0.02 * r.rms (2.4, 3.0) + 1e-4, juce::String::fromUTF8 ("sin continua (") + juce::String (dc, 5) + ")");
                c.expect (r.peak() > 0.02f && r.peak() < 1.2f, juce::String::fromUTF8 ("nivel razonable, pico ") + juce::String (r.peak(), 3));
            } });

    s.push_back ({ "filtro_modos", juce::String::fromUTF8 ("Saw Do3: abierto → LP24 400 Hz → LP12 400 Hz → HP 3 kHz"), 4.0,
        { { 0.05, on (48) }, param (1.0, pid (0, P::fltCutoff), 400.0f),
          param (2.0, pid (0, P::fltType), 1.0f), param (3.0, pid (0, P::fltType), 2.0f), param (3.0, pid (0, P::fltCutoff), 3000.0f),
          { 3.9, off (48) } },
        { { pid (0, P::ampSustain), 1.0f }, { pid (0, P::oscWave), 0.0f }, { pid (0, P::fltCutoff), 18000.0f }, { pid (0, P::fltRes), 0.0f }, { pid (0, P::fltKey), 0.0f } },
        [] (const Render& r, Checker& c)
        {
            const float open = r.highRms (0.4, 0.9, 3000), lp24 = r.highRms (1.4, 1.9, 3000), lp12 = r.highRms (2.4, 2.9, 3000);
            c.expect (db (open) - db (lp24) > 35.0f, juce::String::fromUTF8 ("LP24 a 400 Hz quita agudos (")
                         + juce::String (db (open) - db (lp24), 1) + " dB > 35)");
            c.expect (lp12 > lp24 * 2.0f && lp12 < open, juce::String::fromUTF8 ("LP12 es más suave que LP24 (")
                         + juce::String (db (lp12) - db (lp24), 1) + juce::String::fromUTF8 (" dB más de agudos)"));
            const float hpTotal = r.rms (3.4, 3.9), openTotal = r.rms (0.4, 0.9);
            c.expect (hpTotal < openTotal * 0.5f && r.highRms (3.4, 3.9, 3000) > open * 0.3f,
                      juce::String::fromUTF8 ("HP 3 kHz quita graves y conserva agudos"));
        } });

    s.push_back ({ "envolvente_filtro", "Saw con cutoff 300 Hz y Filter Env +80 % (decay 300 ms)", 1.4,
        { { 0.05, on (48) }, { 1.3, off (48) } },
        { { pid (0, P::oscWave), 0.0f }, { pid (0, P::fltCutoff), 300.0f }, { pid (0, P::fltEnv), 0.8f },
          { pid (0, P::fltDecay), 300.0f }, { pid (0, P::fltSustain), 0.0f }, { pid (0, P::fltKey), 0.0f } },
        [] (const Render& r, Checker& c)
        {
            const float early = r.highRms (0.07, 0.15, 2000), late = r.highRms (0.9, 1.2, 2000);
            c.expect (db (early) - db (late) > 20.0f, juce::String::fromUTF8 ("brillo al atacar y se cierra después (")
                         + juce::String (db (early) - db (late), 1) + " dB > 20)");
        } });

    s.push_back ({ "velocidad_filtro", juce::String::fromUTF8 ("Velocity > Cutoff 100 %: v127 es más brillante que v30"), 2.0,
        { { 0.05, on (48, 30) }, { 0.8, off (48) }, { 1.05, on (48, 127) }, { 1.8, off (48) } },
        { { pid (0, P::ampSustain), 1.0f }, { pid (0, P::oscWave), 0.0f }, { pid (0, P::fltCutoff), 300.0f }, { pid (0, P::fltVel), 1.0f },
          { pid (0, P::ampVel), 0.0f }, { pid (0, P::fltKey), 0.0f } },
        [] (const Render& r, Checker& c)
        {
            const float soft = r.highRms (0.3, 0.7, 2000), hard = r.highRms (1.3, 1.7, 2000);
            c.expect (db (hard) - db (soft) > 12.0f, juce::String::fromUTF8 ("v127 más brillante (")
                         + juce::String (db (hard) - db (soft), 1) + " dB de agudos)");
        } });

    s.push_back ({ "unison_estereo", juce::String::fromUTF8 ("Unison 7 × 20 ct: apertura estéreo con Spread 100 % y mono con 0 %"), 2.2,
        { { 0.05, on (48) }, param (1.0, pid (0, P::spread), 0.0f), { 2.1, off (48) } },
        { { pid (0, P::ampSustain), 1.0f }, { pid (0, P::oscWave), 0.0f }, { pid (0, P::unison), 7.0f }, { pid (0, P::detune), 20.0f },
          { pid (0, P::spread), 1.0f }, { pid (0, P::fltCutoff), 12000.0f } },
        [] (const Render& r, Checker& c)
        {
            const double wide = r.correlation (0.3, 0.9), mono = r.correlation (1.3, 1.9);
            c.expect (wide < 0.7, juce::String::fromUTF8 ("Spread 100 %: correlación L/R ") + juce::String (wide, 2) + " (< 0.7)");
            c.expect (mono > 0.999, juce::String::fromUTF8 ("Spread 0 %: mono (correlación ") + juce::String (mono, 4) + ")");
        } });

    s.push_back ({ "unison_nivel", "Unison 1 frente a 7: volumen parecido (normalizado)", 2.6,
        { { 0.05, on (48) }, { 0.95, off (48) }, param (1.2, pid (0, P::unison), 7.0f), { 1.3, on (48) }, { 2.2, off (48) } },
        { { pid (0, P::ampSustain), 1.0f }, { pid (0, P::oscWave), 0.0f }, { pid (0, P::detune), 20.0f }, { pid (0, P::spread), 0.0f } },
        [] (const Render& r, Checker& c)
        {
            const float d = db (r.rms (1.5, 2.1)) - db (r.rms (0.3, 0.9));
            c.expect (std::abs (d) < 4.0f, juce::String::fromUTF8 ("diferencia de nivel ") + juce::String (d, 1) + juce::String::fromUTF8 (" dB (< ±4)"));
        } });


    s.push_back ({ "unison_en_directo", juce::String::fromUTF8 ("Subir Unison 1 → 7 con la nota sonando no hunde el volumen"), 2.2,
        { { 0.05, on (48) }, param (1.0, pid (0, P::unison), 7.0f), { 2.1, off (48) } },
        { { pid (0, P::ampSustain), 1.0f }, { pid (0, P::oscWave), 0.0f }, { pid (0, P::detune), 20.0f }, { pid (0, P::spread), 0.0f } },
        [] (const Render& r, Checker& c)
        {
            const float d = db (r.rms (1.3, 2.0)) - db (r.rms (0.3, 0.9));
            c.expect (std::abs (d) < 3.0f, juce::String::fromUTF8 ("diferencia de nivel ") + juce::String (d, 1) + juce::String::fromUTF8 (" dB (< ±3)"));
        } });
    s.push_back ({ "vibrato_retardo", juce::String::fromUTF8 ("LFO Pitch 30 % a 5 Hz con retardo de 1 s (0,5 s sin vibrato y luego entra en rampa)"), 2.6,
        { { 0.05, on (69) }, { 2.5, off (69) } },
        { { pid (0, P::lfoDepth), 0.3f }, { pid (0, P::lfoRate), 5.0f }, { pid (0, P::lfoDelay), 1000.0f } },
        [] (const Render& r, Checker& c)
        {
            const double early = r.frequencyRatio (0.1, 0.5), late = r.frequencyRatio (1.4, 2.4);
            c.expect (early < 1.02, juce::String::fromUTF8 ("al principio casi sin vibrato (máx/mín ") + juce::String (early, 3) + ")");
            c.expect (late > 1.08, juce::String::fromUTF8 ("después vibrato completo, ±1 st aprox. (máx/mín ") + juce::String (late, 3) + ")");
        } });

    s.push_back ({ "rueda_modulacion", juce::String::fromUTF8 ("Wheel > LFO 30 %: sin vibrato con la rueda abajo, vibrato al subirla, CC121 la resetea"), 3.6,
        { { 0.05, on (69) }, { 1.0, cc (1, 127) }, { 2.3, cc (121, 0) }, { 3.5, off (69) } },
        { { pid (0, P::lfoDepth), 0.0f }, { pid (0, P::lfoWheel), 0.3f }, { pid (0, P::lfoRate), 5.0f } },
        [] (const Render& r, Checker& c)
        {
            const double before = r.frequencyRatio (0.2, 0.9), wheel = r.frequencyRatio (1.3, 2.2), after = r.frequencyRatio (2.6, 3.4);
            c.expect (before < 1.005, juce::String::fromUTF8 ("rueda abajo: sin vibrato (máx/mín ") + juce::String (before, 3) + ")");
            c.expect (wheel > 1.08, juce::String::fromUTF8 ("rueda arriba: vibrato ≈ ±1 st (máx/mín ") + juce::String (wheel, 3) + ")");
            c.expect (after < 1.005, juce::String::fromUTF8 ("CC121 devuelve la rueda a 0 (máx/mín ") + juce::String (after, 3) + ")");
        } });

    s.push_back ({ "tremolo", juce::String::fromUTF8 ("LFO Amp 100 % a 4 Hz (trémolo)"), 1.6,
        { { 0.05, on (60) }, { 1.5, off (60) } },
        { { pid (0, P::lfoDepth), 1.0f }, { pid (0, P::lfoRate), 4.0f }, { pid (0, P::lfoDest), 4.0f } },
        [] (const Render& r, Checker& c)
        {
            const float ratio = r.levelRatio (0.3, 1.3);
            c.expect (ratio < 0.3f, juce::String::fromUTF8 ("el nivel oscila (mín/máx ") + juce::String (ratio, 2) + " < 0.3)");
        } });

    s.push_back ({ "capas_panorama", juce::String::fromUTF8 ("P1 a la izquierda + P2 a la derecha una octava arriba"), 1.2,
        { { 0.05, on (57) }, { 1.1, off (57) } },
        { { pid (0, P::pan), -1.0f }, { pid (1, P::active), 1.0f }, { pid (1, P::oscWave), 3.0f },
          { pid (1, P::pan), 1.0f }, { pid (1, P::tune), 12.0f } },
        [] (const Render& r, Checker& c)
        {
            c.expectNear (r.frequency (0.3, 0.9, 0), 220.0, 0.5, juce::String::fromUTF8 ("izquierda: P1 La3"));
            c.expectNear (r.frequency (0.3, 0.9, 1), 440.0, 0.5, juce::String::fromUTF8 ("derecha: P2 una octava arriba"));
        } });

    s.push_back ({ "ruido", "Onda Noise: suena, sin NaN y se apaga", 1.2,
        { { 0.05, on (60) }, { 0.6, off (60) } },
        { { pid (0, P::oscWave), 4.0f } },
        [] (const Render& r, Checker& c)
        {
            c.expect (r.rms (0.2, 0.5) > 0.01f && ! r.hasNaN(), "ruido audible y estable");
            c.expect (r.voicesAt (1.15) == 0, "se apaga tras el release");
        } });

    {
        Scenario st { "cpu_peor_caso", juce::String::fromUTF8 ("32 voces × 4 parciales × unison 7 (Saw, LP24) + todos los efectos"), 3.0, {}, {}, {} };
        for (int k = 0; k < 4; ++k)
        {
            st.params.push_back ({ pid (k, P::active), 1.0f });
            st.params.push_back ({ pid (k, P::oscWave), 0.0f });
            st.params.push_back ({ pid (k, P::unison), 7.0f });
            st.params.push_back ({ pid (k, P::tune), (float) (k * 7 - 12) });
            st.params.push_back ({ pid (k, P::fltEnv), 0.4f });
        }
        st.params.push_back ({ ParamIDs::masterGain, -18.0f });
        for (const char* fxOn : { ParamIDs::chorusOn, ParamIDs::delayOn, ParamIDs::reverbOn })
            st.params.push_back ({ fxOn, 1.0f });
        st.params.push_back ({ ParamIDs::eqHigh, 3.0f });
        for (int i = 0; i < 32; ++i)
            st.events.push_back ({ 0.05 + i * 0.01, on (36 + i, 100) });
        st.check = [] (const Render& r, Checker& c)
        {
            const double factor = 3.0 / juce::jmax (1e-9, r.cpuSeconds);
            c.expect (r.maxVoices() == 32 && ! r.hasNaN(), "32 voces sin NaN");
            c.expect (factor > 1.0, juce::String::fromUTF8 ("tiempo real en este equipo de pruebas (")
                         + juce::String (factor, 2) + juce::String::fromUTF8 ("x; uso de CPU ≈ ") + juce::String (juce::roundToInt (100.0 / factor)) + juce::String::fromUTF8 (" % de un núcleo)"));
        };
        s.push_back (st);
    }
}

// --- Fase 3: efectos master ---------------------------------------------------------------
// "Golpe" corto: Sine con envolvente muy rápida, para medir ecos y colas.
ParamMap blipPatch()
{
    namespace P = ParamIDs::P;
    return { { pid (0, P::oscWave), 3.0f }, { pid (0, P::ampAttack), 0.5f }, { pid (0, P::ampDecay), 25.0f },
             { pid (0, P::ampSustain), 0.0f }, { pid (0, P::ampRelease), 5.0f } };
}

ParamMap with (ParamMap base, const ParamMap& extra)
{
    base.insert (base.end(), extra.begin(), extra.end());
    return base;
}

void addFase3Scenarios (std::vector<Scenario>& s)
{
    namespace P = ParamIDs::P;
    using namespace ParamIDs;

    s.push_back ({ "chorus_estereo", juce::String::fromUTF8 ("Chorus I 50 %: abre el estéreo, mismo volumen, ON/OFF sin clics"), 3.4,
        { { 0.05, on (60) }, param (1.0, chorusOn, 1.0f), param (2.2, chorusOn, 0.0f), { 3.3, off (60) } },
        { { pid (0, P::ampSustain), 1.0f }, { chorusMode, 0.0f }, { chorusMix, 0.5f } },
        [] (const Render& r, Checker& c)
        {
            const double dry = r.correlation (0.3, 0.9), wet = r.correlation (1.3, 2.1), back = r.correlation (2.5, 3.2);
            c.expect (dry > 0.999 && wet < 0.95 && back > 0.999,
                      juce::String::fromUTF8 ("correlación L/R: seco ") + juce::String (dry, 3) + ", con chorus " + juce::String (wet, 3)
                        + ", apagado otra vez " + juce::String (back, 3));
            const float d = db (r.rms (1.3, 2.1)) - db (r.rms (0.3, 0.9));
            c.expect (std::abs (d) < 2.0f, juce::String::fromUTF8 ("volumen parecido con y sin chorus (") + juce::String (d, 1) + " dB)");
            const float d2 = r.maxSecondDifference();
            c.expect (d2 < 0.02f, juce::String::fromUTF8 ("encender/apagar sin clics (2.ª diferencia ") + juce::String (d2, 4) + ")");
        } });

    // D-072: Drive del master. Seno de La3 (220 Hz): con Drive 0 es limpio; con Drive 100 % aparece el 3.er armónico,
    // el nivel se mantiene (compensación) y el cambio del mando no hace clic.
    s.push_back ({ "fx_drive", juce::String::fromUTF8 ("Drive del master: añade armónicos, mantiene el volumen y se apaga sin coste"), 3.4,
        { { 0.05, on (57, 100) }, param (1.2, drive, 0.5f), param (2.2, drive, 1.0f), { 3.3, off (57) } },
        { { pid (0, P::oscWave), 3.0f }, { pid (0, P::ampSustain), 1.0f }, { pid (0, P::level), -10.0f } },
        [] (const Render& r, Checker& c)
        {
            auto mag = [&r] (double f, double t0, double t1)
            {
                const auto* x = r.audio.getReadPointer (0);
                const int a = (int) (t0 * r.sampleRate), n = (int) ((t1 - t0) * r.sampleRate);
                const double coeff = 2.0 * std::cos (2.0 * juce::MathConstants<double>::pi * f / r.sampleRate);
                double s1 = 0, s2 = 0;
                for (int i = 0; i < n; ++i) { const double s0 = x[a + i] + coeff * s1 - s2; s2 = s1; s1 = s0; }
                return std::sqrt (juce::jmax (1e-30, s1 * s1 + s2 * s2 - coeff * s1 * s2));
            };
            const double h3Clean = 20.0 * std::log10 (mag (660.0, 0.4, 1.0) / mag (220.0, 0.4, 1.0));
            const double h3Full  = 20.0 * std::log10 (mag (660.0, 2.6, 3.2) / mag (220.0, 2.6, 3.2));
            c.expect (h3Clean < -50.0, juce::String::fromUTF8 ("Drive 0: seno limpio (3.er armónico ") + juce::String (h3Clean, 1) + " dB)");
            c.expect (h3Full > -20.0, juce::String::fromUTF8 ("Drive 100 %: 3.er armónico ") + juce::String (h3Full, 1) + " dB (> -20)");
            const float l0 = db (r.rms (0.4, 1.0)), l1 = db (r.rms (2.6, 3.2));
            c.expect (std::abs (l1 - l0) < 4.0f, juce::String::fromUTF8 ("nivel parecido con Drive 0 y 100 % (") + juce::String (l1 - l0, 1) + " dB)");
            const float d2 = r.maxSecondDifference();
            c.expect (d2 < 0.2f, juce::String::fromUTF8 ("sin clics al mover el Drive (2.ª diferencia ") + juce::String (d2, 4) + ")");
        } });

    s.push_back ({ "chorus_modos", juce::String::fromUTF8 ("Chorus I frente a I+II (vibrato rápido y poco profundo)"), 2.4,
        { { 0.05, on (60) }, param (1.2, chorusMode, 2.0f), { 2.3, off (60) } },
        { { pid (0, P::ampSustain), 1.0f }, { chorusOn, 1.0f }, { chorusMode, 0.0f }, { chorusMix, 0.5f } },
        [] (const Render& r, Checker& c)
        {
            const double modeI = r.correlation (0.3, 1.1), modeBoth = r.correlation (1.4, 2.2);
            c.expect (modeBoth > modeI, juce::String::fromUTF8 ("I+II es más sutil en estéreo que I (") + juce::String (modeBoth, 3)
                                             + " > " + juce::String (modeI, 3) + ")");
        } });

    s.push_back ({ "delay_ecos", juce::String::fromUTF8 ("Delay 300 ms, feedback 50 %: ecos a su tiempo y cada vez más bajos"), 1.6,
        { { 0.1, on (69, 127) } },
        with (blipPatch(), { { delayOn, 1.0f }, { delayTime, 300.0f }, { delayFeedback, 0.5f }, { delayMix, 1.0f } }),
        [] (const Render& r, Checker& c)
        {
            const float e1 = r.rms (0.395, 0.45), e2 = r.rms (0.695, 0.75), gap = r.rms (0.52, 0.62);
            c.expect (e1 > gap * 30.0f, juce::String::fromUTF8 ("1.er eco a los 300 ms (") + juce::String (db (e1) - db (gap), 1) + " dB sobre el hueco)");
            const float ratio = e2 / juce::jmax (1e-9f, e1);
            c.expect (ratio > 0.2f && ratio < 0.7f, juce::String::fromUTF8 ("2.º eco más bajo, según el feedback (") + juce::String (db (ratio), 1) + " dB)");
        } });

    s.push_back ({ "delay_cola_al_apagar", "Delay: al apagarlo los ecos siguen; las notas nuevas ya no tienen eco", 2.0,
        { { 0.1, on (69, 127) }, param (0.25, delayOn, 0.0f), { 1.0, on (69, 127) } },
        // Feedback 0: un solo eco por nota, para distinguir la cola vieja de un eco nuevo.
        with (blipPatch(), { { delayOn, 1.0f }, { delayTime, 300.0f }, { delayFeedback, 0.0f }, { delayMix, 1.0f } }),
        [] (const Render& r, Checker& c)
        {
            c.expect (r.rms (0.395, 0.45) > r.rms (0.52, 0.62) * 30.0f, "la cola sigue sonando tras apagar");
            c.expect (r.rms (1.295, 1.35) < r.rms (1.0, 1.05) * 0.01f, "la nota nueva no genera eco");
        } });

    for (float decay : { 2.0f, 5.0f })
    {
        s.push_back ({ "reverb_decay_" + juce::String (decay, 0) + "s",
                       juce::String::fromUTF8 ("Reverb con Decay ") + juce::String (decay, 0) + juce::String::fromUTF8 (" s: tiempo de caída real"), 3.0,
            { { 0.1, on (69, 127) } },
            with (blipPatch(), { { reverbOn, 1.0f }, { reverbDecay, decay }, { reverbMix, 1.0f }, { reverbSize, 0.5f } }),
            [decay] (const Render& r, Checker& c)
            {
                // 60 dB en 'decay' segundos → caída esperada en 1 s = 60 / decay dB.
                const float drop = db (r.rms (0.7, 0.9)) - db (r.rms (1.7, 1.9));
                const float expected = 60.0f / decay;
                c.expect (std::abs (drop - expected) < 0.3f * expected + 3.0f,
                          juce::String::fromUTF8 ("caída en 1 s: ") + juce::String (drop, 1) + " dB (esperado " + juce::String (expected, 1) + " dB)");
            } });
    }

    s.push_back ({ "reverb_estable", juce::String::fromUTF8 ("Reverb al máximo (10 s, Size y Tone 100 %): estable y acaba apagándose"), 16.0,
        { { 0.1, on (48) }, { 0.1, on (55) }, { 0.1, on (64) }, { 2.0, off (48) }, { 2.0, off (55) }, { 2.0, off (64) } },
        { { pid (0, P::oscWave), 0.0f }, { reverbOn, 1.0f }, { reverbDecay, 10.0f }, { reverbSize, 1.0f }, { reverbTone, 1.0f }, { reverbMix, 1.0f } },
        [] (const Render& r, Checker& c)
        {
            c.expect (! r.hasNaN(), "sin NaN/Inf");
            const float drop = db (r.rms (1.5, 2.0)) - db (r.rms (15.0, 15.9));
            c.expect (drop > 30.0f, juce::String::fromUTF8 ("la cola cae ") + juce::String (drop, 1) + " dB en 13 s (> 30)");
        } });

    s.push_back ({ "reverb_cola_al_apagar", "Reverb: al apagarla la cola se extingue sola (sin corte)", 2.0,
        { { 0.1, on (69, 127) }, param (0.3, reverbOn, 0.0f), { 1.2, on (69, 127) } },
        with (blipPatch(), { { reverbOn, 1.0f }, { reverbDecay, 3.0f }, { reverbMix, 1.0f } }),
        [] (const Render& r, Checker& c)
        {
            const float tail = r.rms (0.6, 0.8);
            c.expect (tail > 1.0e-3f, juce::String::fromUTF8 ("la cola sigue tras apagar (") + juce::String (db (tail), 1) + " dBFS)");
            c.expect (r.rms (1.5, 1.9) < tail * 0.5f, "la nota nueva no alimenta la reverb");
        } });

    // EQ: cada banda en su zona (tonos puros con el filtro abierto)
    struct Band { const char* id; int note; float gain; const char* text; };
    const Band bands[] = { { eqLow, 31, 12.0f, "Low +12 dB a 49 Hz" }, { eqMid, 84, -12.0f, "Mid -12 dB a 1 kHz" },
                           { eqHigh, 125, 12.0f, "High +12 dB a 11 kHz" } };
    for (const auto& b : bands)
    {
        const float gain = b.gain;
        s.push_back ({ juce::String ("eq_") + b.id, juce::String ("EQ ") + b.text, 2.0,
            { { 0.05, on (b.note) }, param (1.0, b.id, b.gain), { 1.9, off (b.note) } },
            { { pid (0, P::ampSustain), 1.0f }, { pid (0, P::fltCutoff), 20000.0f }, { pid (0, P::fltKey), 0.0f } },
            [gain] (const Render& r, Checker& c)
            {
                const float d = db (r.rms (1.2, 1.8)) - db (r.rms (0.3, 0.9));
                const bool ok = gain > 0 ? d > 8.0f && d < 12.5f : d < -8.0f && d > -12.5f;
                c.expect (ok, juce::String::fromUTF8 ("cambio medido ") + juce::String (d, 1) + " dB (objetivo " + juce::String (gain, 0) + " dB)");
            } });
    }
}

// --- Fase 4: matriz de modulación y macros ---------------------------------------------
void addFase4Scenarios (std::vector<Scenario>& s)
{
    namespace P = ParamIDs::P;
    using namespace ParamIDs;
    auto slot = [] (int i, const char* suffix) { return modSlot (i, suffix); };

    s.push_back ({ "mod_macro_cutoff", juce::String::fromUTF8 ("Matriz: Macro 1 → Cutoff 100 % abre el filtro (300 Hz → +4 oct)"), 2.2,
        { { 0.05, on (48) }, param (1.0, macro1, 1.0f), { 2.1, off (48) } },
        { { pid (0, P::oscWave), 0.0f }, { pid (0, P::ampSustain), 1.0f }, { pid (0, P::fltCutoff), 300.0f }, { pid (0, P::fltKey), 0.0f },
          { slot (0, M::source), 5.0f }, { slot (0, M::destination), 0.0f }, { slot (0, M::amount), 1.0f } },
        [] (const Render& r, Checker& c)
        {
            const float d = db (r.highRms (1.3, 2.0, 2000)) - db (r.highRms (0.3, 0.9, 2000));
            c.expect (d > 20.0f, juce::String::fromUTF8 ("la macro abre el filtro (+") + juce::String (d, 1) + " dB de agudos)");
        } });

    s.push_back ({ "mod_rueda_pitch", juce::String::fromUTF8 ("Matriz: Mod Wheel → Pitch 1/12 = +1 semitono con la rueda arriba"), 2.2,
        { { 0.05, on (69) }, { 1.0, cc (1, 127) }, { 2.1, off (69) } },
        { { slot (0, M::source), 7.0f }, { slot (0, M::destination), 1.0f }, { slot (0, M::amount), 1.0f / 12.0f } },
        [] (const Render& r, Checker& c)
        {
            c.expectNear (r.frequency (0.3, 0.9), 440.0, 0.3, "rueda abajo");
            c.expectNear (r.frequency (1.3, 2.0), noteHz (70), 0.3, "rueda arriba: +1 st");
        } });

    s.push_back ({ "mod_key_pan", juce::String::fromUTF8 ("Matriz: Key → Pan 100 %: agudos a la derecha, graves a la izquierda"), 2.0,
        { { 0.05, on (96) }, { 0.9, off (96) }, { 1.05, on (24) }, { 1.9, off (24) } },
        { { pid (0, P::ampSustain), 1.0f }, { slot (0, M::source), 2.0f }, { slot (0, M::destination), 3.0f }, { slot (0, M::amount), 1.0f } },
        [] (const Render& r, Checker& c)
        {
            auto chRms = [&r] (int ch, double t0, double t1)
            {
                const int a = (int) (t0 * r.sampleRate), b = (int) (t1 * r.sampleRate);
                return r.audio.getRMSLevel (ch, a, b - a);
            };
            c.expect (chRms (1, 0.3, 0.8) > chRms (0, 0.3, 0.8) * 2.0f, juce::String::fromUTF8 ("nota aguda: suena más a la derecha"));
            c.expect (chRms (0, 1.3, 1.8) > chRms (1, 1.3, 1.8) * 2.0f, juce::String::fromUTF8 ("nota grave: suena más a la izquierda"));
        } });

    s.push_back ({ "mod_velocidad_nivel", juce::String::fromUTF8 ("Matriz: Velocity → Level −50 % (más fuerte = más suave, −12 dB a v127)"), 2.0,
        { { 0.05, on (60, 1) }, { 0.9, off (60) }, { 1.05, on (60, 127) }, { 1.9, off (60) } },
        { { pid (0, P::ampSustain), 1.0f }, { pid (0, P::ampVel), 0.0f },
          { slot (0, M::source), 1.0f }, { slot (0, M::destination), 2.0f }, { slot (0, M::amount), -0.5f } },
        [] (const Render& r, Checker& c)
        {
            const float d = db (r.rms (1.3, 1.8)) - db (r.rms (0.3, 0.8));
            c.expect (std::abs (d + 12.0f) < 1.0f, juce::String::fromUTF8 ("diferencia ") + juce::String (d, 1) + " dB (esperado -12)");
        } });
}

// --- Presets de prueba (recetas de RECETAS_FASE2.md + efectos de la Fase 3) ----------------------------------
// ---- Fase 5: piano --------------------------------------------------------------------
void addFase5Scenarios (std::vector<Scenario>& s)
{
    using namespace ParamIDs;
    // Base de piano: modo Piano, filtro abierto, sin seguimiento de teclado.
    const ParamMap piano { { pid (0, P::mode), 1.0f }, { pid (0, P::fltCutoff), 20000.0f }, { pid (0, P::fltKey), 0.0f },
                           { pid (0, P::fltRes), 0.0f }, { pid (0, P::ampRelease), 250.0f } };

    s.push_back ({ "piano_afinacion", juce::String::fromUTF8 ("Piano: La4 = 440 Hz y parciales inarmónicos (el 10.º de La2 por encima de 1100 Hz)"), 3.0,
        { { 0.05, on (69) }, { 1.4, off (69) }, { 1.5, on (45) }, { 2.9, off (45) } }, piano,
        [] (const Render& r, Checker& c)
        {
            c.expectNear (r.spectrumPeak (0.1, 0.6, 420.0, 460.0), 440.0, 0.6, "fundamental de La4");
            // (El 8.º parcial queda anulado por el punto de golpeo a 1/8 de la cuerda: se mide el 10.º.)
            const double f10 = r.spectrumPeak (1.6, 2.2, 1095.0, 1112.0);
            // Con la afinación estirada (D-063) el La2 queda ~1,6 cents bajo: el 10.º parcial sigue por encima de 1100 Hz, pero más cerca.
            c.expect (f10 > 1100.8 && f10 < 1106.0, juce::String::fromUTF8 ("10.º parcial de La2 inarmónico: ") + juce::String (f10, 1) + juce::String::fromUTF8 (" Hz (armónico = 1100,0)"));
            c.expectNear (r.spectrumPeak (1.6, 2.2, 100.0, 120.0), 110.0, 0.8, "fundamental de La2");
        } });

    s.push_back ({ "piano_doble_caida", juce::String::fromUTF8 ("Piano: doble caída (el inicio cae más rápido que la cola)"), 6.0,
        { { 0.05, on (57) }, { 5.9, off (57) } }, piano,
        [] (const Render& r, Checker& c)
        {
            const float early = (db (r.rms (0.15, 0.35)) - db (r.rms (0.85, 1.05))) / 0.7f;
            const float late  = (db (r.rms (2.0, 2.2)) - db (r.rms (4.0, 4.2))) / 2.0f;
            c.expect (early > late * 1.5f && late > 0.5f,
                      juce::String::fromUTF8 ("caída inicial ") + juce::String (early, 1) + " dB/s > cola " + juce::String (late, 1) + " dB/s");
            c.expect (r.voicesAt (5.0) == 1, "suena con la tecla pulsada");
        } });

    s.push_back ({ "piano_velocidad", juce::String::fromUTF8 ("Piano: más fuerte = más brillante y más sonoro"), 3.0,
        { { 0.05, on (60, 35) }, { 1.3, off (60) }, { 1.5, on (60, 120) }, { 2.8, off (60) } }, piano,
        [] (const Render& r, Checker& c)
        {
            const float bright = db (r.highRms (1.55, 1.85, 2000) / r.rms (1.55, 1.85)) - db (r.highRms (0.1, 0.4, 2000) / r.rms (0.1, 0.4));
            const float louder = db (r.rms (1.55, 1.85)) - db (r.rms (0.1, 0.4));
            c.expect (bright > 4.0f, juce::String::fromUTF8 ("brillo v120 vs v35: +") + juce::String (bright, 1) + " dB de agudos relativos");
            c.expect (louder > 10.0f, juce::String::fromUTF8 ("sonoridad v120 vs v35: +") + juce::String (louder, 1) + " dB");
        } });

    s.push_back ({ "piano_apagador", juce::String::fromUTF8 ("Piano: al soltar la tecla el apagador corta el sonido"), 3.0,
        { { 0.05, on (60) }, { 1.0, off (60) } }, piano,
        [] (const Render& r, Checker& c)
        {
            const float drop = db (r.rms (0.85, 0.95)) - db (r.rms (1.9, 2.0));
            c.expect (drop > 35.0f, juce::String::fromUTF8 ("caída tras soltar: ") + juce::String (drop, 1) + " dB en 1 s");
            c.expect (r.voicesAt (2.5) == 0, "la voz se libera");
        } });

    s.push_back ({ "piano_pedal", juce::String::fromUTF8 ("Piano: con el pedal la nota sigue sonando al soltar la tecla"), 4.0,
        { { 0.02, cc (64, 127) }, { 0.05, on (60) }, { 0.5, off (60) } }, piano,
        [] (const Render& r, Checker& c)
        {
            c.expect (r.voicesAt (1.5) == 1, "sigue sonando con el pedal");
            c.expect (r.rms (1.5, 1.7) > 0.001f, "nivel audible");
        } });

    s.push_back ({ "piano_libera_voz", juce::String::fromUTF8 ("Piano: una nota aguda con caída corta libera la voz sola aunque la tecla siga pulsada"), 4.0,
        { { 0.05, on (108) } }, with (piano, { { pid (0, P::pnDecay), 0.25f } }),
        [] (const Render& r, Checker& c)
        {
            c.expect (r.voicesAt (0.3) == 1, "suena al principio");
            c.expect (r.voicesAt (3.5) == 0, juce::String::fromUTF8 ("la voz se libera sola (silencio del modelo)"));
        } });

    s.push_back ({ "piano_bend", juce::String::fromUTF8 ("Piano: el pitch bend sube la nota (+2 semitonos)"), 2.5,
        { { 0.05, on (57) }, { 1.0, bend (16383) }, { 2.4, off (57) } }, piano,
        [] (const Render& r, Checker& c)
        {
            c.expectNear (r.spectrumPeak (0.2, 0.7, 210.0, 230.0), 220.0, 0.6, "sin bend");
            c.expectNear (r.spectrumPeak (1.6, 2.1, 235.0, 260.0), 246.94, 1.2, "bend +2 st");
        } });

    s.push_back ({ "piano_estereo", juce::String::fromUTF8 ("Piano: el aftersound se abre en estéreo con Width"), 3.0,
        { { 0.05, on (60) }, { 2.9, off (60) } }, piano,
        [] (const Render& r, Checker& c)
        {
            const double corr = r.correlation (1.5, 2.5);
            c.expect (corr < 0.995 && corr > 0.4, juce::String::fromUTF8 ("correlación L/R en la cola: ") + juce::String (corr, 2));
        } });

    s.push_back ({ "piano_sin_clics", "Piano: sin clics en el ataque (todo el registro)", 5.0,
        { { 0.05, on (24, 127) }, { 0.9, off (24) }, { 1.05, on (60, 127) }, { 1.9, off (60) }, { 2.05, on (96, 127) }, { 2.9, off (96) },
          { 3.05, on (60, 20) }, { 3.9, off (60) } }, piano,
        [] (const Render& r, Checker& c)
        {
            const float ratio = r.maxSecondDifference() / r.peak();
            c.expect (ratio < 0.5f, juce::String::fromUTF8 ("segunda diferencia / pico = ") + juce::String (ratio, 3));
            c.expect (! r.hasNaN(), "sin NaN/Inf");
        } });

    s.push_back ({ "piano_cpu", juce::String::fromUTF8 ("Piano: 24 notas con pedal (graves incluidos) en tiempo real"), 4.0,
        { { 0.01, cc (64, 127) },
          { 0.05, on (36) }, { 0.06, on (40) }, { 0.07, on (43) }, { 0.08, on (47) }, { 0.09, on (48) }, { 0.10, on (52) },
          { 0.11, on (55) }, { 0.12, on (59) }, { 0.13, on (60) }, { 0.14, on (64) }, { 0.15, on (67) }, { 0.16, on (71) },
          { 0.17, on (72) }, { 0.18, on (76) }, { 0.19, on (79) }, { 0.20, on (83) }, { 0.21, on (84) }, { 0.22, on (88) },
          { 0.23, on (91) }, { 0.24, on (95) }, { 0.25, on (28) }, { 0.26, on (31) }, { 0.27, on (35) }, { 0.28, on (24) } }, piano,
        [] (const Render& r, Checker& c)
        {
            c.expect (r.maxVoices() >= 24, juce::String::fromUTF8 ("24 voces simultáneas (") + juce::String (r.maxVoices()) + ")");
            c.expect (! r.hasNaN(), "sin NaN/Inf");
            const double speed = 4.0 / r.cpuSeconds;
            #if JUCE_DEBUG
            const double minSpeed = 1.5;     // Debug: sin optimizar, solo se comprueba que no se dispara
#else
            const double minSpeed = 8.0;
#endif
            c.expect (speed > minSpeed, juce::String::fromUTF8 ("tiempo real: ") + juce::String (speed, 1) + juce::String::fromUTF8 ("x (uso ≈ ") + juce::String (100.0 / speed, 1) + juce::String::fromUTF8 (" % de un núcleo)"));
        } });

    {
        // Una nota cada 1,5 s por todo el registro, v100: el nivel inicial no debe variar demasiado.
        std::vector<Event> ev;
        const int notes[] = { 24, 31, 36, 43, 48, 55, 60, 67, 72, 79, 84, 91, 96, 103 };
        double t = 0.05;
        for (int n : notes) { ev.push_back ({ t, on (n, 100) }); ev.push_back ({ t + 1.0, off (n) }); t += 1.5; }
        s.push_back ({ "piano_registro", juce::String::fromUTF8 ("Piano: equilibrio de nivel por todo el registro (v100)"), t + 0.5, ev, piano,
            [notes] (const Render& r, Checker& c)
            {
                float lo = 1e9f, hi = -1e9f;
                juce::String info;
                double t0 = 0.05;
                for (int n : notes)
                {
                    // Potencia media de los dos canales (el panorama por tecla de D-063 mueve nivel entre L y R).
                    const float l = r.rmsCh (t0 + 0.02, t0 + 0.3, 0), rr = r.rmsCh (t0 + 0.02, t0 + 0.3, 1);
                    const float d = db (std::sqrt (0.5f * (l * l + rr * rr)));
                    info << n << ":" << juce::String (d, 1) << " ";
                    lo = juce::jmin (lo, d); hi = juce::jmax (hi, d);
                    t0 += 1.5;
                }
                std::cout << "   [info] RMS inicial por nota -> " << info << "\n";
                c.expect (hi - lo < 8.0f, juce::String::fromUTF8 ("diferencia entre notas: ") + juce::String (hi - lo, 1) + juce::String::fromUTF8 (" dB (máx 8)"));
            } });
    }

    {
        // Fortissimo (v127) por todo el registro: ninguna nota suelta debe llegar al limitador.
        std::vector<Event> ev;
        const int notes[] = { 21, 24, 31, 36, 48, 60, 72, 84, 96, 108 };
        double t = 0.05;
        for (int n : notes) { ev.push_back ({ t, on (n, 127) }); ev.push_back ({ t + 1.0, off (n) }); t += 1.5; }
        s.push_back ({ "piano_picos", juce::String::fromUTF8 ("Piano: picos a v127 por todo el registro (sin llegar al limitador)"), t + 0.5, ev, piano,
            [notes] (const Render& r, Checker& c)
            {
                float worst = -200.0f;
                juce::String info;
                double t0 = 0.05;
                for (int n : notes)
                {
                    const int a = (int) (t0 * r.sampleRate), len = (int) (1.2 * r.sampleRate);
                    const float d = db (r.audio.getMagnitude (0, a, juce::jmin (len, r.audio.getNumSamples() - a)));
                    info << n << ":" << juce::String (d, 1) << " ";
                    worst = juce::jmax (worst, d);
                    t0 += 1.5;
                }
                std::cout << "   [info] pico por nota (v127) -> " << info << "\n";
                c.expect (worst < -1.5f, juce::String::fromUTF8 ("pico máximo de una nota: ") + juce::String (worst, 1) + " dBFS");
            } });
    }

    s.push_back ({ "piano_nivel", juce::String::fromUTF8 ("Piano: nivel de referencia (v100, medio)"), 3.0,
        { { 0.05, on (60, 100) }, { 0.55, on (64, 100) }, { 1.0, on (67, 100) }, { 2.5, off (60) }, { 2.5, off (64) }, { 2.5, off (67) } }, piano,
        [] (const Render& r, Checker& c)
        {
            const float level = db (r.rms (1.1, 1.6));
            std::cout << "   [info] rms 0.05-2.5 s = " << db (r.rms (0.05, 2.5)) << " dBFS, rms 0.05-0.3 s = " << db (r.rms (0.05, 0.3)) << ", pico = " << db (r.peak()) << "\n";
            c.expect (level > -30.0f && level < -8.0f, juce::String::fromUTF8 ("RMS del acorde Do-Mi-Sol = ") + juce::String (level, 1) + " dBFS");
        } });
}

// ---- Fase 6: FM -----------------------------------------------------------------------
void addFase6Scenarios (std::vector<Scenario>& s)
{
    using namespace ParamIDs;
    namespace FM = ParamIDs::P::FM;
    auto op = [] (int n, const char* suffix) { return pid (0, P::fmOp (n, suffix)); };

    // Base: motor FM, filtro abierto, una portadora (op 1) como seno puro y constante.
    auto fmBase = [&] (int algorithm)
    {
        ParamMap m { { pid (0, P::mode), 2.0f }, { pid (0, P::fltCutoff), 20000.0f }, { pid (0, P::fltKey), 0.0f }, { pid (0, P::fltRes), 0.0f },
                     { pid (0, P::fmAlg), (float) algorithm } };
        for (int i = 0; i < 4; ++i)
        {
            m.push_back ({ op (i, FM::ratio), 1.0f });
            m.push_back ({ op (i, FM::level), i == 0 ? 1.0f : 0.0f });
            m.push_back ({ op (i, FM::vel), 0.0f });
            m.push_back ({ op (i, FM::attack), 1.0f });
            m.push_back ({ op (i, FM::decay), 1.0f });
            m.push_back ({ op (i, FM::sustain), 1.0f });
            m.push_back ({ op (i, FM::release), 200.0f });
        }
        return m;
    };

    s.push_back ({ "fm_afinacion", juce::String::fromUTF8 ("FM: La4 = 440 Hz y Ratio 2 = 880 Hz, Ratio 0,5 = 220 Hz"), 3.2,
        { { 0.05, on (69) }, { 0.9, off (69) },
          param (1.0, op (0, FM::ratio), 2.0f), { 1.05, on (69) }, { 1.9, off (69) },
          param (2.0, op (0, FM::ratio), 0.5f), { 2.05, on (69) }, { 2.9, off (69) } }, fmBase (1),
        [] (const Render& r, Checker& c)
        {
            c.expectNear (r.spectrumPeak (0.2, 0.8, 420.0, 460.0), 440.0, 0.3, "Ratio 1");
            c.expectNear (r.spectrumPeak (1.2, 1.8, 860.0, 900.0), 880.0, 0.3, "Ratio 2");
            c.expectNear (r.spectrumPeak (2.2, 2.8, 210.0, 230.0), 220.0, 0.3, "Ratio 0,5");
        } });

    // D-071: el feedback del operador 4 se realimenta con su salida CON envolvente (como el DX7): con la envolvente baja
    // el operador queda casi senoidal y suena menos brillante que con la envolvente a tope.
    s.push_back ({ "fm_feedback_envolvente", juce::String::fromUTF8 ("FM: feedback 1,0 en el operador 4; con su envolvente al 25 % suena menos agudo que al 100 %"), 2.6,
        { { 0.05, on (57) }, { 1.0, off (57) }, param (1.2, op (3, FM::sustain), 0.25f), { 1.3, on (57) }, { 2.4, off (57) } },
        [&] { auto m = fmBase (3); m.push_back ({ pid (0, P::fmFb), 1.0f });
              m.push_back ({ op (3, FM::level), 0.6f }); m.push_back ({ op (3, FM::sustain), 1.0f }); return m; }(),
        [] (const Render& r, Checker& c)
        {
            auto hf = [&r] (double t0, double t1) { return db (r.highRms (t0, t1, 1500.0) / juce::jmax (1.0e-6f, r.rms (t0, t1))); };
            const float full = hf (0.3, 0.9), low = hf (1.6, 2.3);
            c.expect (! r.hasNaN(), "sin NaN/Inf");
            c.expect (low < full - 6.0f, juce::String::fromUTF8 ("agudos (>1,5 kHz) con la envolvente del op. 4 al 100 %: ") + juce::String (full, 1)
                         + " dB; al 25 %: " + juce::String (low, 1) + " dB (debe bajar > 6 dB)");
        } });

    s.push_back ({ "fm_bandas", juce::String::fromUTF8 ("FM: el modulador crea bandas laterales (2.º armónico sube > 30 dB)"), 2.2,
        { { 0.05, on (69) }, { 0.9, off (69) }, param (1.0, op (1, FM::level), 0.5f), { 1.05, on (69) }, { 1.9, off (69) } }, fmBase (1),
        [] (const Render& r, Checker& c)
        {
            double m0 = 0, m1 = 0;
            r.spectrumPeak (0.2, 0.8, 870.0, 890.0, &m0);
            r.spectrumPeak (1.2, 1.8, 870.0, 890.0, &m1);
            const float d = db ((float) (m1 / juce::jmax (1e-9, m0)));
            c.expect (d > 30.0f, juce::String::fromUTF8 ("banda a 880 Hz: +") + juce::String (d, 1) + " dB");
        } });

    s.push_back ({ "fm_vel_indice", juce::String::fromUTF8 ("FM: con sensibilidad a velocidad, más fuerte = más brillante"), 2.4,
        { { 0.05, on (60, 30) }, { 1.0, off (60) }, { 1.2, on (60, 120) }, { 2.2, off (60) } },
        with (fmBase (0), { { op (1, FM::level), 0.55f }, { op (1, FM::vel), 1.0f } }),
        [] (const Render& r, Checker& c)
        {
            auto brightness = [&r] (double t0, double t1) { return db (r.highRms (t0, t1, 1500) / r.rms (t0, t1)); };
            const float d = brightness (1.4, 1.9) - brightness (0.2, 0.7);
            c.expect (d > 4.0f, juce::String::fromUTF8 ("brillo v120 vs v30: +") + juce::String (d, 1) + " dB");
        } });

    s.push_back ({ "fm_decay", juce::String::fromUTF8 ("FM: la portadora con sustain 0 cae y la voz se libera sola con la tecla pulsada"), 4.0,
        { { 0.05, on (60) } },
        with (fmBase (1), { { op (0, FM::decay), 300.0f }, { op (0, FM::sustain), 0.0f } }),
        [] (const Render& r, Checker& c)
        {
            const float drop = db (r.rms (0.1, 0.2)) - db (r.rms (1.9, 2.0));
            c.expect (drop > 40.0f, juce::String::fromUTF8 ("caída ") + juce::String (drop, 1) + " dB en 1,8 s");
            c.expect (r.voicesAt (0.3) == 1, "suena al principio");
            c.expect (r.voicesAt (3.5) == 0, "la voz se libera sola");
        } });

    s.push_back ({ "fm_release", juce::String::fromUTF8 ("FM: el Release del operador manda sobre la cola"), 3.4,
        { { 0.05, on (60) }, { 0.8, off (60) }, param (1.0, op (0, FM::release), 1500.0f), { 1.05, on (60) }, { 1.8, off (60) } },
        with (fmBase (1), { { op (0, FM::release), 100.0f } }),
        [] (const Render& r, Checker& c)
        {
            const float shortTail = db (r.rms (0.97, 1.0));     // 0,17 s tras soltar con release 100 ms
            const float longTail = db (r.rms (1.97, 2.0));      // 0,17 s tras soltar con release 1500 ms
            c.expect (longTail - shortTail > 20.0f, juce::String::fromUTF8 ("cola larga ") + juce::String (longTail - shortTail, 1) + " dB sobre la corta");
        } });

    s.push_back ({ "fm_algoritmos", juce::String::fromUTF8 ("FM: los 5 algoritmos suenan y no se desbordan"), 5.0,
        { { 0.05, on (60) }, { 0.8, off (60) },
          param (1.0, pid (0, P::fmAlg), 1.0f), { 1.05, on (60) }, { 1.8, off (60) },
          param (2.0, pid (0, P::fmAlg), 2.0f), { 2.05, on (60) }, { 2.8, off (60) },
          param (3.0, pid (0, P::fmAlg), 3.0f), { 3.05, on (60) }, { 3.8, off (60) },
          param (4.0, pid (0, P::fmAlg), 4.0f), { 4.05, on (60) }, { 4.8, off (60) } },
        with (fmBase (0), { { op (0, FM::level), 0.7f }, { op (1, FM::level), 0.45f }, { op (2, FM::level), 0.45f }, { op (3, FM::level), 0.4f },
                            { op (1, FM::ratio), 2.0f }, { op (2, FM::ratio), 3.0f }, { op (3, FM::ratio), 1.0f } }),
        [] (const Render& r, Checker& c)
        {
            for (int a = 0; a < 5; ++a)
                c.expect (r.rms (a + 0.2, a + 0.7) > 0.01f, juce::String::fromUTF8 ("algoritmo ") + juce::String (a + 1) + juce::String::fromUTF8 (": RMS ") + juce::String (db (r.rms (a + 0.2, a + 0.7)), 1) + " dBFS");
            c.expect (! r.hasNaN(), "sin NaN/Inf");
        } });

    s.push_back ({ "fm_feedback", juce::String::fromUTF8 ("FM: el feedback del operador 4 enriquece el timbre"), 2.2,
        { { 0.05, on (60) }, { 0.9, off (60) }, param (1.0, pid (0, P::fmFb), 1.0f), { 1.05, on (60) }, { 1.9, off (60) } },
        with (fmBase (0), { { op (0, FM::level), 0.8f }, { op (1, FM::level), 0.4f }, { op (2, FM::level), 0.4f }, { op (3, FM::level), 0.5f } }),
        [] (const Render& r, Checker& c)
        {
            auto brightness = [&r] (double t0, double t1) { return db (r.highRms (t0, t1, 1500) / r.rms (t0, t1)); };
            const float d = brightness (1.2, 1.8) - brightness (0.2, 0.8);
            c.expect (std::abs (d) > 2.0f, juce::String::fromUTF8 ("cambio de brillo con feedback: ") + juce::String (d, 1) + " dB");
        } });

    s.push_back ({ "fm_bend", juce::String::fromUTF8 ("FM: el pitch bend sube la nota (+2 semitonos)"), 2.4,
        { { 0.05, on (57) }, { 1.0, bend (16383) }, { 2.3, off (57) } }, fmBase (1),
        [] (const Render& r, Checker& c)
        {
            c.expectNear (r.spectrumPeak (0.2, 0.7, 210.0, 230.0), 220.0, 0.4, "sin bend");
            c.expectNear (r.spectrumPeak (1.5, 2.0, 235.0, 260.0), 246.94, 0.6, "bend +2 st");
        } });

    s.push_back ({ "fm_matriz_indice", juce::String::fromUTF8 ("FM: la matriz controla el índice (Macro 1 → FM Index, ×8 al máximo)"), 2.2,
        { { 0.05, on (60) }, { 0.9, off (60) }, param (1.0, macro1, 1.0f), { 1.05, on (60) }, { 1.9, off (60) } },
        with (fmBase (1), { { op (1, FM::level), 0.3f }, { modSlot (0, M::source), 5.0f }, { modSlot (0, M::destination), 5.0f }, { modSlot (0, M::amount), 1.0f } }),
        [] (const Render& r, Checker& c)
        {
            const float d = db (r.highRms (1.2, 1.8, 1500) / r.rms (1.2, 1.8)) - db (r.highRms (0.2, 0.8, 1500) / r.rms (0.2, 0.8));
            c.expect (d > 8.0f, juce::String::fromUTF8 ("brillo con el índice ×8: +") + juce::String (d, 1) + " dB");
        } });

    s.push_back ({ "fm_escala_tecla", juce::String::fromUTF8 ("FM: Key Scale baja el índice en las notas agudas"), 2.4,
        { { 0.05, on (84) }, { 0.9, off (84) }, param (1.0, pid (0, P::fmKey), 1.0f), { 1.05, on (84) }, { 1.9, off (84) } },
        with (fmBase (1), { { op (1, FM::level), 0.4f } }),
        [] (const Render& r, Checker& c)
        {
            auto ratio2 = [&r] (double t0, double t1)
            {
                double h1 = 0, h2 = 0;
                r.spectrumPeak (t0, t1, 1040.0, 1053.0, &h1);
                r.spectrumPeak (t0, t1, 2086.0, 2100.0, &h2);
                return db ((float) (h2 / juce::jmax (1e-9, h1)));
            };
            const float d = ratio2 (1.2, 1.7) - ratio2 (0.2, 0.7);
            c.expect (d < -3.0f, juce::String::fromUTF8 ("2.º armónico con Key Scale 100 %: ") + juce::String (d, 1) + " dB");
        } });

    s.push_back ({ "fm_pedal", "FM: con el pedal la nota sigue al soltar la tecla", 3.0,
        { { 0.02, cc (64, 127) }, { 0.05, on (60) }, { 0.5, off (60) } }, fmBase (1),
        [] (const Render& r, Checker& c)
        {
            c.expect (r.voicesAt (1.5) == 1, "sigue sonando con el pedal");
            c.expect (r.rms (1.5, 1.7) > 0.01f, "nivel audible");
        } });

    s.push_back ({ "fm_sin_clics", juce::String::fromUTF8 ("FM: sin clics en el ataque (todo el registro, modulación fuerte)"), 4.0,
        { { 0.05, on (24, 127) }, { 0.9, off (24) }, { 1.05, on (60, 127) }, { 1.9, off (60) }, { 2.05, on (96, 127) }, { 2.9, off (96) } },
        with (fmBase (0), { { op (0, FM::level), 0.8f }, { op (1, FM::level), 0.6f }, { op (2, FM::level), 0.5f }, { op (3, FM::level), 0.5f },
                            { op (1, FM::ratio), 2.0f }, { op (2, FM::ratio), 3.0f }, { op (0, FM::attack), 2.0f } }),
        [] (const Render& r, Checker& c)
        {
            c.expect (! r.hasNaN(), "sin NaN/Inf");
            c.expect (r.peak() < 0.95f, juce::String::fromUTF8 ("pico ") + juce::String (db (r.peak()), 1) + " dBFS");
        } });

    {
        std::vector<Event> ev { { 0.01, cc (64, 127) } };
        const int notes[] = { 36, 40, 43, 47, 48, 52, 55, 59, 60, 64, 67, 71, 72, 76, 79, 83, 84, 88, 91, 95, 28, 31, 35, 24 };
        double t = 0.05;
        for (int n : notes) { ev.push_back ({ t, on (n) }); t += 0.01; }
        s.push_back ({ "fm_cpu", juce::String::fromUTF8 ("FM: 24 notas con pedal y los 4 operadores activos en tiempo real"), 4.0, ev,
            with (fmBase (0), { { op (0, FM::level), 0.8f }, { op (1, FM::level), 0.5f }, { op (2, FM::level), 0.4f }, { op (3, FM::level), 0.4f } }),
            [] (const Render& r, Checker& c)
            {
                c.expect (r.maxVoices() >= 24, juce::String::fromUTF8 ("24 voces simultáneas (") + juce::String (r.maxVoices()) + ")");
                c.expect (! r.hasNaN(), "sin NaN/Inf");
                const double speed = 4.0 / r.cpuSeconds;
#if JUCE_DEBUG
                const double minSpeed = 1.5;
#else
                const double minSpeed = 8.0;
#endif
                c.expect (speed > minSpeed, juce::String::fromUTF8 ("tiempo real: ") + juce::String (speed, 1) + juce::String::fromUTF8 ("x (uso ≈ ") + juce::String (100.0 / speed, 1) + juce::String::fromUTF8 (" % de un núcleo)"));
            } });
    }
}

// ---- Fase 7: pianos eléctricos ----------------------------------------------------------
void addFase7Scenarios (std::vector<Scenario>& s)
{
    using namespace ParamIDs;
    auto ep = [] (int type, ParamMap extra = {})
    {
        ParamMap m { { pid (0, P::mode), 3.0f }, { pid (0, P::epType), (float) type }, { pid (0, P::fltCutoff), 20000.0f },
                     { pid (0, P::fltKey), 0.0f }, { pid (0, P::fltRes), 0.0f }, { pid (0, P::ampVel), 1.0f },
                     { pid (0, P::ampAttack), 1.0f }, { pid (0, P::ampRelease), 150.0f } };
        m.insert (m.end(), extra.begin(), extra.end());
        return m;
    };
    auto harm = [] (const Render& r, double t0, double t1, double f, double* mag)
    {
        return r.spectrumPeak (t0, t1, f * 0.985, f * 1.015, mag);
    };
    auto hRatio = [harm] (const Render& r, double t0, double t1, double f0, int k)
    {
        double m1 = 0, mk = 0;
        harm (r, t0, t1, f0, &m1);
        harm (r, t0, t1, f0 * k, &mk);
        return db ((float) (mk / juce::jmax (1e-12, m1)));
    };

    for (int type = 0; type < 2; ++type)
    {
        const juce::String tn = type == 0 ? "Tine" : "Reed";
        s.push_back ({ "ep_afinacion_" + tn.toLowerCase(), "E.Piano " + tn + ": La4 = 440 Hz y La2 = 110 Hz", 2.2,
            { { 0.05, on (69, 50) }, { 0.9, off (69) }, { 1.05, on (45, 50) }, { 1.9, off (45) } }, ep (type),
            [] (const Render& r, Checker& c)
            {
                c.expectNear (r.spectrumPeak (0.15, 0.85, 425.0, 455.0), 440.0, 0.3, "La4");
                c.expectNear (r.spectrumPeak (1.15, 1.85, 105.0, 115.0), 110.0, 0.2, "La2");
            } });

        s.push_back ({ "ep_bark_" + tn.toLowerCase(), juce::String::fromUTF8 ("E.Piano ") + tn + juce::String::fromUTF8 (": tocar fuerte satura la pastilla (más armónicos)"), 2.2,
            { { 0.05, on (57, 25) }, { 0.9, off (57) }, { 1.05, on (57, 127) }, { 1.9, off (57) } }, ep (type, { { pid (0, P::epBark), 0.7f }, { pid (0, P::epBell), 0.0f } }),
            [hRatio] (const Render& r, Checker& c)
            {
                const double f0 = 220.0;
                const float soft = juce::jmax (hRatio (r, 0.2, 0.8, f0, 2), hRatio (r, 0.2, 0.8, f0, 3));
                const float hard = juce::jmax (hRatio (r, 1.2, 1.8, f0, 2), hRatio (r, 1.2, 1.8, f0, 3));
                c.expect (hard - soft > 10.0f, juce::String::fromUTF8 ("armónicos v127 frente a v25: +") + juce::String (hard - soft, 1) + " dB");
            } });

        s.push_back ({ "ep_bell_" + tn.toLowerCase(), "E.Piano " + tn + juce::String::fromUTF8 (": Bell da el ding del ataque y se apaga enseguida"), 2.2,
            { { 0.05, on (60, 100) }, { 0.9, off (60) }, param (1.0, pid (0, P::epBell), 1.0f), { 1.05, on (60, 100) }, { 1.9, off (60) } },
            ep (type, { { pid (0, P::epBell), 0.0f }, { pid (0, P::epBark), 0.1f } }),
            [] (const Render& r, Checker& c)
            {
                const float atk = db (r.highRms (1.05, 1.10, 1300) / r.rms (1.05, 1.10)) - db (r.highRms (0.05, 0.10, 1300) / r.rms (0.05, 0.10));
                const float later = db (r.highRms (1.6, 1.8, 1300) / r.rms (1.6, 1.8)) - db (r.highRms (0.6, 0.8, 1300) / r.rms (0.6, 0.8));
                c.expect (atk > 6.0f, juce::String::fromUTF8 ("ataque más brillante con Bell: +") + juce::String (atk, 1) + " dB");
                c.expect (later < 3.0f, juce::String::fromUTF8 ("a los 0,6 s el ding ya se ha ido: ") + juce::String (later, 1) + " dB");
            } });

        s.push_back ({ "ep_dc_" + tn.toLowerCase(), "E.Piano " + tn + juce::String::fromUTF8 (": sin continua (pastilla asimétrica a tope)"), 1.5,
            { { 0.05, on (40, 127) }, { 1.3, off (40) } }, ep (type, { { pid (0, P::epBark), 1.0f }, { pid (0, P::epTone), 1.0f } }),
            [] (const Render& r, Checker& c)
            {
                const float m = std::abs (r.mean (0.4, 1.2)), rr = r.rms (0.4, 1.2);
                c.expect (m < 0.02f * rr, juce::String::fromUTF8 ("media ") + juce::String (db (m) - db (rr), 1) + " dB respecto al RMS");
            } });
    }

    s.push_back ({ "ep_tone_tine", juce::String::fromUTF8 ("E.Piano Tine: Tone (voicing) sube el 2.º armónico"), 2.2,
        { { 0.05, on (57, 100) }, { 0.9, off (57) }, param (1.0, pid (0, P::epTone), 1.0f), { 1.05, on (57, 100) }, { 1.9, off (57) } },
        ep (0, { { pid (0, P::epTone), 0.0f }, { pid (0, P::epBell), 0.0f } }),
        [hRatio] (const Render& r, Checker& c)
        {
            const float d = hRatio (r, 1.2, 1.8, 220.0, 2) - hRatio (r, 0.2, 0.8, 220.0, 2);
            c.expect (d > 10.0f, juce::String::fromUTF8 ("2.º armónico con Tone 100 %: +") + juce::String (d, 1) + " dB");
        } });

    s.push_back ({ "ep_tone_reed", juce::String::fromUTF8 ("E.Piano Reed: Tone abre el brillo"), 2.2,
        { { 0.05, on (57, 100) }, { 0.9, off (57) }, param (1.0, pid (0, P::epTone), 1.0f), { 1.05, on (57, 100) }, { 1.9, off (57) } },
        ep (1, { { pid (0, P::epTone), 0.0f }, { pid (0, P::epBell), 0.0f }, { pid (0, P::epBark), 0.8f } }),
        [] (const Render& r, Checker& c)
        {
            const float d = db (r.highRms (1.2, 1.8, 2000) / r.rms (1.2, 1.8)) - db (r.highRms (0.2, 0.8, 2000) / r.rms (0.2, 0.8));
            c.expect (d > 6.0f, juce::String::fromUTF8 ("brillo con Tone 100 %: +") + juce::String (d, 1) + " dB");
        } });

    // Reed tipo Wurlitzer (Fase 12): ya a velocidad media tiene armónicos, y al tocar fuerte muerde más.
    s.push_back ({ "ep_reed_armonicos", juce::String::fromUTF8 ("E.Piano Reed: armónicos a velocidad media y más mordida al apretar"), 2.2,
        { { 0.05, on (57, 70) }, { 0.9, off (57) }, { 1.05, on (57, 127) }, { 1.9, off (57) } },
        ep (1, { { pid (0, P::epBark), 0.6f }, { pid (0, P::epBell), 0.0f } }),
        [hRatio] (const Render& r, Checker& c)
        {
            const float mid = hRatio (r, 0.15, 0.7, 220.0, 2), hard = hRatio (r, 1.15, 1.7, 220.0, 2);
            c.expect (mid > -30.0f, juce::String::fromUTF8 ("2.º armónico a velocidad media: ") + juce::String (mid, 1) + " dB");
            c.expect (hard > mid + 3.0f, juce::String::fromUTF8 ("fuerte muerde más: ") + juce::String (hard - mid, 1) + " dB más");
        } });

    s.push_back ({ "ep_sustain", juce::String::fromUTF8 ("E.Piano: la púa sostiene más que la lengüeta; agudo libera la voz solo"), 9.0,
        { { 0.05, on (48, 90) }, param (4.4, pid (0, P::epType), 1.0f), { 4.5, off (48) }, { 4.55, on (48, 90) }, { 8.9, off (48) },
          { 0.05, on (96, 90) } },
        ep (0),
        [] (const Render& r, Checker& c)
        {
            // Do3 mantenido 2 s: caída de Tine frente a Reed (el Do7 ya se ha liberado a esas alturas).
            const float tine = db (r.rms (0.3, 0.4)) - db (r.rms (2.3, 2.4));
            const float reed = db (r.rms (4.8, 4.9)) - db (r.rms (6.8, 6.9));
            std::cout << "   [info] caída en 2 s: Tine " << tine << " dB, Reed " << reed << " dB\n";
            c.expect (tine > 4.0f && tine < 25.0f, juce::String::fromUTF8 ("Tine cae ") + juce::String (tine, 1) + " dB en 2 s");
            c.expect (reed > tine + 3.0f, juce::String::fromUTF8 ("Reed cae antes: ") + juce::String (reed, 1) + " dB en 2 s");
            c.expect (r.voicesAt (4.2) == 1, juce::String::fromUTF8 ("Do7 mantenido se libera solo (voces a 4,2 s: ") + juce::String (r.voicesAt (4.2)) + ")");
        } });

    s.push_back ({ "ep_apagador", juce::String::fromUTF8 ("E.Piano: al soltar la tecla el apagador corta (> 50 dB en 0,6 s)"), 1.6,
        { { 0.05, on (48, 100) }, { 0.8, off (48) } }, ep (0),
        [] (const Render& r, Checker& c)
        {
            const float drop = db (r.rms (0.7, 0.8)) - db (r.rms (1.35, 1.45));
            c.expect (drop > 50.0f, juce::String::fromUTF8 ("caída ") + juce::String (drop, 1) + " dB");
            c.expect (r.voicesAt (1.5) == 0, "voz liberada");
        } });

    s.push_back ({ "ep_tremolo_tine", juce::String::fromUTF8 ("E.Piano Tine: trémolo estéreo (paneo de un lado a otro)"), 2.0,
        { { 0.05, on (60, 90) }, { 1.9, off (60) } }, ep (0, { { pid (0, P::epTremDepth), 1.0f }, { pid (0, P::epTremRate), 4.0f } }),
        [] (const Render& r, Checker& c)
        {
            float maxDiff = -100.0f, minDiff = 100.0f;
            for (double t = 0.3; t < 1.3; t += 0.025)
            {
                const float d = db (r.rmsCh (t, t + 0.025, 0)) - db (r.rmsCh (t, t + 0.025, 1));
                maxDiff = juce::jmax (maxDiff, d); minDiff = juce::jmin (minDiff, d);
            }
            c.expect (maxDiff > 6.0f && minDiff < -6.0f, juce::String::fromUTF8 ("balance L−R entre ") + juce::String (minDiff, 1) + " y +" + juce::String (maxDiff, 1) + " dB");
        } });

    s.push_back ({ "ep_tremolo_reed", juce::String::fromUTF8 ("E.Piano Reed: trémolo de amplitud"), 2.0,
        { { 0.05, on (60, 90) }, { 1.9, off (60) } }, ep (1, { { pid (0, P::epTremDepth), 1.0f }, { pid (0, P::epTremRate), 5.0f }, { pid (0, P::epDecay), 3.0f } }),
        [] (const Render& r, Checker& c)
        {
            float hi = -200.0f, lo = 200.0f;
            for (double t = 0.3; t < 0.7; t += 0.02)
            {
                const float d = db (r.rmsCh (t, t + 0.02, 0));
                hi = juce::jmax (hi, d); lo = juce::jmin (lo, d);
            }
            c.expect (hi - lo > 6.0f, juce::String::fromUTF8 ("vaivén de nivel: ") + juce::String (hi - lo, 1) + " dB");
            c.expect (std::abs (db (r.rmsCh (0.3, 0.7, 0)) - db (r.rmsCh (0.3, 0.7, 1))) < 0.5f, "igual en los dos canales");
        } });

    s.push_back ({ "ep_tremolo_sincronia", juce::String::fromUTF8 ("E.Piano: el trémolo de dos notas tocadas en momentos distintos va en fase"), 2.0,
        { { 0.05, on (60, 90) }, { 0.33, on (67, 90) }, { 1.9, off (60) }, { 1.9, off (67) } },
        ep (0, { { pid (0, P::epTremDepth), 1.0f }, { pid (0, P::epTremRate), 4.0f }, { pid (0, P::epDecay), 3.0f } }),
        [] (const Render& r, Checker& c)
        {
            // Si las dos notas van en fase, el balance sigue oscilando a tope con las dos sonando.
            float maxDiff = -100.0f, minDiff = 100.0f;
            for (double t = 0.6; t < 1.6; t += 0.025)
            {
                const float d = db (r.rmsCh (t, t + 0.025, 0)) - db (r.rmsCh (t, t + 0.025, 1));
                maxDiff = juce::jmax (maxDiff, d); minDiff = juce::jmin (minDiff, d);
            }
            c.expect (maxDiff > 6.0f && minDiff < -6.0f, juce::String::fromUTF8 ("balance con dos notas entre ") + juce::String (minDiff, 1) + " y +" + juce::String (maxDiff, 1) + " dB");
        } });

    s.push_back ({ "ep_bend", juce::String::fromUTF8 ("E.Piano: el pitch bend sube la nota (+2 semitonos)"), 2.4,
        { { 0.05, on (57, 60) }, { 1.0, bend (16383) }, { 2.3, off (57) } }, ep (0, { { pid (0, P::epDecay), 3.0f } }),
        [] (const Render& r, Checker& c)
        {
            c.expectNear (r.spectrumPeak (0.2, 0.7, 210.0, 230.0), 220.0, 0.4, "sin bend");
            c.expectNear (r.spectrumPeak (1.5, 2.0, 235.0, 260.0), 246.94, 0.6, "bend +2 st");
        } });

    s.push_back ({ "ep_pedal", "E.Piano: con el pedal la nota sigue al soltar la tecla", 2.5,
        { { 0.02, cc (64, 127) }, { 0.05, on (60, 90) }, { 0.5, off (60) } }, ep (0),
        [] (const Render& r, Checker& c)
        {
            c.expect (r.voicesAt (1.5) == 1, "sigue sonando con el pedal");
            c.expect (r.rms (1.5, 1.7) > 0.005f, "nivel audible");
        } });

    for (int type = 0; type < 2; ++type)
    {
        const juce::String tn = type == 0 ? "Tine" : "Reed";
        std::vector<Event> ev;
        const int notes[] = { 28, 36, 48, 60, 72, 84, 96 };
        double t = 0.05;
        for (int n : notes) { ev.push_back ({ t, on (n, 100) }); ev.push_back ({ t + 0.8, off (n) }); t += 1.0; }
        s.push_back ({ "ep_registro_" + tn.toLowerCase(), "E.Piano " + tn + ": equilibrio de nivel por el registro (v100)", t + 0.3, ev, ep (type),
            [notes] (const Render& r, Checker& c)
            {
                float lo = 1e9f, hi = -1e9f;
                juce::String info;
                double t0 = 0.05;
                for (int n : notes)
                {
                    const float d = db (r.rms (t0 + 0.02, t0 + 0.3));
                    info << n << ":" << juce::String (d, 1) << " ";
                    lo = juce::jmin (lo, d); hi = juce::jmax (hi, d);
                    t0 += 1.0;
                }
                std::cout << "   [info] RMS por nota -> " << info << "\n";
                c.expect (hi - lo < 8.0f, juce::String::fromUTF8 ("diferencia entre notas: ") + juce::String (hi - lo, 1) + juce::String::fromUTF8 (" dB (máx 8)"));
            } });

        std::vector<Event> ev2;
        t = 0.05;
        for (int n : notes) { ev2.push_back ({ t, on (n, 127) }); ev2.push_back ({ t + 0.5, off (n) }); t += 0.7; }
        s.push_back ({ "ep_picos_" + tn.toLowerCase(), "E.Piano " + tn + juce::String::fromUTF8 (": v127 a tope de Bark, Bell y Tone sin llegar al limitador"), t + 0.3, ev2,
            ep (type, { { pid (0, P::epBark), 1.0f }, { pid (0, P::epBell), 1.0f }, { pid (0, P::epTone), 1.0f } }),
            [] (const Render& r, Checker& c)
            {
                c.expect (! r.hasNaN(), "sin NaN/Inf");
                c.expect (r.peak() < 0.89f, juce::String::fromUTF8 ("pico ") + juce::String (db (r.peak()), 1) + juce::String::fromUTF8 (" dBFS (< −1)"));
            } });

        // Clics: el arranque de cada nota no debe ser más abrupto que la nota ya asentada (Bell a 0 para no medir el ding).
        std::vector<Event> ev3;
        std::vector<double> starts;
        t = 0.05;
        for (int n : notes) { ev3.push_back ({ t, on (n, 127) }); ev3.push_back ({ t + 0.3, off (n) }); starts.push_back (t); t += 0.5; }
        s.push_back ({ "ep_sin_clics_" + tn.toLowerCase(), "E.Piano " + tn + ": sin clics al empezar ni al soltar", t + 0.3, ev3,
            ep (type, { { pid (0, P::epBark), 0.6f }, { pid (0, P::epBell), 0.0f } }),
            [starts] (const Render& r, Checker& c)
            {
                auto maxD2 = [&r] (double t0, double t1)
                {
                    const auto* x = r.audio.getReadPointer (0);
                    const int a = juce::jmax (1, (int) (t0 * r.sampleRate)), b = juce::jmin (r.audio.getNumSamples() - 1, (int) (t1 * r.sampleRate));
                    float m = 0.0f;
                    for (int i = a; i < b; ++i) m = juce::jmax (m, std::abs (x[i + 1] - 2.0f * x[i] + x[i - 1]));
                    return m;
                };
                float worst = 0.0f;
                for (double st : starts)
                {
                    // Referencia: la nota asentada, con un mínimo de 0,05 × su pico (equivale a un
                    // componente de ≈ 1,7 kHz a plena amplitud; un clic real lo supera de largo).
                    const auto* x = r.audio.getReadPointer (0);
                    float pk = 0.0f;
                    for (int i = (int) ((st + 0.05) * r.sampleRate); i < (int) ((st + 0.15) * r.sampleRate); ++i) pk = juce::jmax (pk, std::abs (x[i]));
                    const float steady = juce::jmax (1.0e-6f, maxD2 (st + 0.05, st + 0.15), 0.05f * pk);
                    worst = juce::jmax (worst, maxD2 (st - 0.001, st + 0.004) / steady);
                    worst = juce::jmax (worst, maxD2 (st + 0.299, st + 0.32) / steady);
                }
                c.expect (worst < 2.0f, juce::String::fromUTF8 ("arranque/suelta frente a nota asentada: ×") + juce::String (worst, 2));
            } });
    }

    {
        std::vector<Event> ev { { 0.01, cc (64, 127) } };
        const int notes[] = { 36, 40, 43, 47, 48, 52, 55, 59, 60, 64, 67, 71, 72, 76, 79, 83, 84, 88, 91, 95, 28, 31, 35, 24 };
        double t = 0.05;
        for (int n : notes) { ev.push_back ({ t, on (n, 100) }); t += 0.01; }
        s.push_back ({ "ep_cpu", juce::String::fromUTF8 ("E.Piano: 24 notas con pedal y trémolo en tiempo real"), 4.0, ev,
            ep (0, { { pid (0, P::epTremDepth), 0.5f } }),
            [] (const Render& r, Checker& c)
            {
                c.expect (r.maxVoices() >= 24, juce::String::fromUTF8 ("24 voces simultáneas (") + juce::String (r.maxVoices()) + ")");
                c.expect (! r.hasNaN(), "sin NaN/Inf");
                const double speed = 4.0 / r.cpuSeconds;
#if JUCE_DEBUG
                const double minSpeed = 1.5;
#else
                const double minSpeed = 8.0;
#endif
                c.expect (speed > minSpeed, juce::String::fromUTF8 ("tiempo real: ") + juce::String (speed, 1) + juce::String::fromUTF8 ("x (uso ≈ ") + juce::String (100.0 / speed, 1) + juce::String::fromUTF8 (" % de un núcleo)"));
            } });
    }
}

// ---- Fase 9: cuerda pulsada ------------------------------------------------------------
static std::vector<double> starts9;   // inicios de nota del escenario de clics (se rellena al construirlo)

void addFase9Scenarios (std::vector<Scenario>& s)
{
    using namespace ParamIDs;
    auto st = [] (ParamMap extra = {})
    {
        ParamMap m { { pid (0, P::mode), 4.0f }, { pid (0, P::fltCutoff), 20000.0f }, { pid (0, P::fltKey), 0.0f },
                     { pid (0, P::fltRes), 0.0f }, { pid (0, P::ampVel), 1.0f }, { pid (0, P::ampAttack), 1.0f },
                     { pid (0, P::ampRelease), 150.0f } };
        m.insert (m.end(), extra.begin(), extra.end());
        return m;
    };
    auto hRatio = [] (const Render& r, double t0, double t1, double f0, int k)
    {
        double m1 = 0, mk = 0;
        r.spectrumPeak (t0, t1, f0 * 0.985, f0 * 1.015, &m1);
        r.spectrumPeak (t0, t1, f0 * k * 0.985, f0 * k * 1.015, &mk);
        return db ((float) (mk / juce::jmax (1e-12, m1)));
    };
    auto brightness = [] (const Render& r, double t0, double t1, double hz = 1500.0) { return db (r.highRms (t0, t1, hz) / juce::jmax (1e-9f, r.rms (t0, t1))); };

    s.push_back ({ "st_afinacion", juce::String::fromUTF8 ("String: La1 = 55 Hz y La4 = 440 Hz, también con mucha pérdida y rigidez"), 3.2,
        { { 0.05, on (33, 90) }, { 0.95, off (33) }, { 1.05, on (69, 90) }, { 1.95, off (69) },
          param (2.0, pid (0, P::stDamp), 0.9f), param (2.0, pid (0, P::stStiff), 1.0f), { 2.05, on (57, 90) }, { 3.0, off (57) } }, st(),
        [] (const Render& r, Checker& c)
        {
            c.expectNear (r.spectrumPeak (0.15, 0.9, 52.0, 58.0), 55.0, 0.06, "La1");
            c.expectNear (r.spectrumPeak (1.1, 1.9, 425.0, 455.0), 440.0, 0.3, "La4");
            c.expectNear (r.spectrumPeak (2.1, 2.9, 212.0, 228.0), 220.0, 0.2, "La3 con Damping 90 % y Stiff 100 %");
        } });

    s.push_back ({ "st_afinacion_agudos", juce::String::fromUTF8 ("String: agudos afinados (Do6, Do7 y Sol7) con pérdida y rigidez por defecto"), 3.2,
        { { 0.05, on (84, 90) }, { 0.95, off (84) }, { 1.05, on (96, 90) }, { 1.95, off (96) }, { 2.05, on (103, 90) }, { 2.95, off (103) } }, st(),
        [] (const Render& r, Checker& c)
        {
            auto cents = [] (double f, double ref) { return 1200.0 * std::log2 (f / ref); };
            const double f84 = r.spectrumPeak (0.1, 0.6, 1000.0, 1093.0), f96 = r.spectrumPeak (1.1, 1.6, 2000.0, 2186.0), f103 = r.spectrumPeak (2.1, 2.6, 3000.0, 3270.0);
            c.expect (std::abs (cents (f84, 1046.50)) < 2.0, "Do6 " + juce::String (f84, 2) + " Hz (" + juce::String (cents (f84, 1046.50), 1) + " cents)");
            c.expect (std::abs (cents (f96, 2093.00)) < 2.0, "Do7 " + juce::String (f96, 2) + " Hz (" + juce::String (cents (f96, 2093.00), 1) + " cents)");
            c.expect (std::abs (cents (f103, 3135.96)) < 3.0, "Sol7 " + juce::String (f103, 2) + " Hz (" + juce::String (cents (f103, 3135.96), 1) + " cents)");
        } });

    s.push_back ({ "st_caida", juce::String::fromUTF8 ("String: los graves sostienen más que los agudos"), 4.4,
        { { 0.05, on (36, 100) }, { 2.0, off (36) }, { 2.2, on (72, 100) }, { 4.2, off (72) } }, st(),
        [] (const Render& r, Checker& c)
        {
            const float lo = db (r.rms (0.15, 0.25)) - db (r.rms (0.85, 0.95));
            const float hi = db (r.rms (2.3, 2.4)) - db (r.rms (3.0, 3.1));
            std::cout << "   [info] caída en 0,7 s: Do2 " << lo << " dB, Do5 " << hi << " dB\n";
            c.expect (hi > lo + 6.0f, juce::String::fromUTF8 ("el agudo cae antes (") + juce::String (hi, 1) + " frente a " + juce::String (lo, 1) + " dB)");
            c.expect (lo > 3.0f, juce::String::fromUTF8 ("el grave también cae"));
        } });

    s.push_back ({ "st_damping", juce::String::fromUTF8 ("String: Damping apaga los agudos con el tiempo"), 2.4,
        { { 0.05, on (45, 100) }, { 1.0, off (45) }, param (1.1, pid (0, P::stDamp), 0.85f), { 1.25, on (45, 100) }, { 2.2, off (45) } },
        st ({ { pid (0, P::stDamp), 0.05f }, { pid (0, P::stDecay), 3.0f } }),
        [brightness] (const Render& r, Checker& c)
        {
            const float low = brightness (r, 0.6, 0.9, 800) - brightness (r, 0.08, 0.2, 800);
            const float high = brightness (r, 1.8, 2.1, 800) - brightness (r, 1.28, 1.4, 800);
            c.expect (high < low - 6.0f, juce::String::fromUTF8 ("pérdida de brillo en 0,6 s: ") + juce::String (high, 1) + " dB con Damping 85 % frente a " + juce::String (low, 1));
        } });

    s.push_back ({ "st_posicion", juce::String::fromUTF8 ("String: pulsar en el centro atenúa los armónicos pares"), 2.2,
        { { 0.05, on (45, 90) }, { 0.95, off (45) }, param (1.0, pid (0, P::stPos), 1.0f), { 1.05, on (45, 90) }, { 1.95, off (45) } },
        st ({ { pid (0, P::stPos), 0.1f }, { pid (0, P::stDamp), 0.1f }, { pid (0, P::stStiff), 0.0f }, { pid (0, P::stNoise), 0.0f } }),
        [hRatio] (const Render& r, Checker& c)
        {
            const float d = hRatio (r, 1.1, 1.6, 110.0, 2) - hRatio (r, 0.1, 0.6, 110.0, 2);
            c.expect (d < -12.0f, juce::String::fromUTF8 ("2.º armónico al pulsar en el centro: ") + juce::String (d, 1) + " dB");
        } });

    s.push_back ({ "st_rigidez", juce::String::fromUTF8 ("String: Stiff estira los armónicos agudos (cuerda gruesa)"), 2.2,
        { { 0.05, on (33, 110) }, { 0.95, off (33) }, param (1.0, pid (0, P::stStiff), 1.0f), { 1.05, on (33, 110) }, { 1.95, off (33) } },
        st ({ { pid (0, P::stStiff), 0.0f }, { pid (0, P::stDamp), 0.05f }, { pid (0, P::stPick), 1.0f }, { pid (0, P::stPos), 0.05f }, { pid (0, P::stNoise), 0.0f } }),
        [] (const Render& r, Checker& c)
        {
            const double f8a = r.spectrumPeak (0.1, 0.9, 420.0, 470.0), f8b = r.spectrumPeak (1.1, 1.9, 420.0, 470.0);
            const double cents = 1200.0 * std::log2 (f8b / f8a);
            c.expectNear (f8a, 440.0, 1.0, juce::String::fromUTF8 ("8.º armónico sin rigidez"));
            c.expect (cents > 8.0, juce::String::fromUTF8 ("8.º armónico con Stiff 100 %: +") + juce::String (cents, 1) + " cents");
        } });

    s.push_back ({ "st_pick", juce::String::fromUTF8 ("String: púa (Pick alto) más brillante que el dedo"), 2.2,
        { { 0.05, on (40, 100) }, { 0.95, off (40) }, param (1.0, pid (0, P::stPick), 1.0f), { 1.05, on (40, 100) }, { 1.95, off (40) } },
        st ({ { pid (0, P::stPick), 0.0f }, { pid (0, P::stNoise), 0.0f } }),
        [brightness] (const Render& r, Checker& c)
        {
            const float d = brightness (r, 1.07, 1.3) - brightness (r, 0.07, 0.3);
            c.expect (d > 6.0f, juce::String::fromUTF8 ("ataque con púa: +") + juce::String (d, 1) + " dB de brillo");
        } });

    s.push_back ({ "st_libera_voz", juce::String::fromUTF8 ("String: una nota aguda mantenida se apaga y libera la voz"), 4.0,
        { { 0.05, on (84, 100) } }, st(),
        [] (const Render& r, Checker& c)
        {
            c.expect (r.voicesAt (0.3) == 1, "suena");
            c.expect (r.voicesAt (3.8) == 0, juce::String::fromUTF8 ("liberada a los 3,8 s"));
        } });

    s.push_back ({ "st_apagador", juce::String::fromUTF8 ("String: al soltar, la cuerda se apaga (> 50 dB en 0,6 s)"), 1.6,
        { { 0.05, on (40, 100) }, { 0.8, off (40) } }, st(),
        [] (const Render& r, Checker& c)
        {
            const float drop = db (r.rms (0.7, 0.8)) - db (r.rms (1.35, 1.45));
            c.expect (drop > 50.0f, juce::String::fromUTF8 ("caída ") + juce::String (drop, 1) + " dB");
        } });

    s.push_back ({ "st_bend", juce::String::fromUTF8 ("String: el pitch bend sube la nota (+2 semitonos) sin romper la cuerda"), 2.4,
        { { 0.05, on (45, 100) }, { 1.0, bend (16383) }, { 2.3, off (45) } }, st ({ { pid (0, P::stDecay), 3.0f } }),
        [] (const Render& r, Checker& c)
        {
            c.expectNear (r.spectrumPeak (0.2, 0.9, 105.0, 115.0), 110.0, 0.2, "sin bend");
            c.expectNear (r.spectrumPeak (1.4, 2.2, 118.0, 128.0), 123.47, 0.3, "bend +2 st");
            c.expect (! r.hasNaN(), "sin NaN/Inf");
        } });

    s.push_back ({ "st_pedal", "String: con el pedal la nota sigue al soltar la tecla", 2.0,
        { { 0.02, cc (64, 127) }, { 0.05, on (40, 100) }, { 0.4, off (40) } }, st(),
        [] (const Render& r, Checker& c)
        {
            c.expect (r.voicesAt (1.2) == 1, "sigue sonando con el pedal");
            c.expect (r.rms (1.2, 1.4) > 0.003f, "nivel audible");
        } });

    s.push_back ({ "st_timbre", juce::String::fromUTF8 ("String: el destino Timbre de la matriz abre el brillo (Macro 1 → Timbre)"), 2.2,
        { { 0.05, on (40, 100) }, { 0.95, off (40) }, param (1.0, macro1, 1.0f), { 1.05, on (40, 100) }, { 1.95, off (40) } },
        st ({ { pid (0, P::stDamp), 0.7f }, { modSlot (0, M::source), 5.0f }, { modSlot (0, M::destination), 5.0f }, { modSlot (0, M::amount), 1.0f } }),
        [brightness] (const Render& r, Checker& c)
        {
            const float d = brightness (r, 1.4, 1.9) - brightness (r, 0.4, 0.9);
            c.expect (d > 4.0f, juce::String::fromUTF8 ("brillo en la cola con Timbre +100 %: +") + juce::String (d, 1) + " dB");
        } });

    {
        std::vector<Event> ev;
        const int notes[] = { 28, 36, 48, 60, 72, 84, 96 };
        double t = 0.05;
        for (int n : notes) { ev.push_back ({ t, on (n, 100) }); ev.push_back ({ t + 0.8, off (n) }); t += 1.0; }
        s.push_back ({ "st_registro", "String: equilibrio de nivel por el registro (v100)", t + 0.3, ev, st(),
            [notes] (const Render& r, Checker& c)
            {
                float lo = 1e9f, hi = -1e9f;
                juce::String info;
                double t0 = 0.05;
                for (int n : notes)
                {
                    const float d = db (r.rms (t0 + 0.02, t0 + 0.3));
                    info << n << ":" << juce::String (d, 1) << " ";
                    lo = juce::jmin (lo, d); hi = juce::jmax (hi, d);
                    t0 += 1.0;
                }
                std::cout << "   [info] RMS por nota -> " << info << "\n";
                c.expect (hi - lo < 8.0f, juce::String::fromUTF8 ("diferencia entre notas: ") + juce::String (hi - lo, 1) + juce::String::fromUTF8 (" dB (máx 8)"));
            } });

        std::vector<Event> ev2;
        t = 0.05;
        for (int n : notes) { ev2.push_back ({ t, on (n, 127) }); ev2.push_back ({ t + 0.3, off (n) }); starts9.push_back (t); t += 0.5; }
        s.push_back ({ "st_picos_clics", juce::String::fromUTF8 ("String: v127 a tope sin limitador ni clics al pulsar o soltar"), t + 0.3, ev2,
            st ({ { pid (0, P::stPick), 1.0f }, { pid (0, P::stNoise), 0.0f }, { pid (0, P::stDamp), 0.0f } }),
            [] (const Render& r, Checker& c)
            {
                c.expect (! r.hasNaN(), "sin NaN/Inf");
                c.expect (r.maxLimiterDb < 1.0f, juce::String::fromUTF8 ("pico ") + juce::String (db (r.peak()), 1) + juce::String::fromUTF8 (" dBFS, limitador ") + juce::String (r.maxLimiterDb, 1) + " dB (< 1)");
                // Al soltar: la segunda diferencia no supera la de la nota sonando.
                const auto* x = r.audio.getReadPointer (0);
                auto maxD2 = [&] (double t0, double t1)
                {
                    float m = 0.0f;
                    for (int i = juce::jmax (1, (int) (t0 * r.sampleRate)); i < juce::jmin (r.audio.getNumSamples() - 1, (int) (t1 * r.sampleRate)); ++i)
                        m = juce::jmax (m, std::abs (x[i + 1] - 2.0f * x[i] + x[i - 1]));
                    return m;
                };
                float worst = 0.0f;
                for (double st0 : starts9)
                    worst = juce::jmax (worst, maxD2 (st0 + 0.299, st0 + 0.32) / juce::jmax (1.0e-6f, maxD2 (st0 + 0.1, st0 + 0.25)));
                c.expect (worst < 2.0f, juce::String::fromUTF8 ("suelta frente a nota sonando: ×") + juce::String (worst, 2));
            } });
    }

    {
        std::vector<Event> ev { { 0.01, cc (64, 127) } };
        const int notes[] = { 28, 31, 33, 35, 36, 38, 40, 43, 45, 47, 48, 50, 52, 55, 57, 59, 60, 62, 64, 67, 69, 72, 76, 79 };
        double t = 0.05;
        for (int n : notes) { ev.push_back ({ t, on (n, 100) }); t += 0.01; }
        s.push_back ({ "st_cpu", juce::String::fromUTF8 ("String: 24 cuerdas con pedal en tiempo real"), 4.0, ev, st ({ { pid (0, P::stDecay), 3.0f } }),
            [] (const Render& r, Checker& c)
            {
                c.expect (r.maxVoices() >= 24, juce::String::fromUTF8 ("24 voces simultáneas (") + juce::String (r.maxVoices()) + ")");
                c.expect (! r.hasNaN(), "sin NaN/Inf");
                const double speed = 4.0 / r.cpuSeconds;
#if JUCE_DEBUG
                const double minSpeed = 1.5;
#else
                const double minSpeed = 8.0;
#endif
                c.expect (speed > minSpeed, juce::String::fromUTF8 ("tiempo real: ") + juce::String (speed, 1) + juce::String::fromUTF8 ("x (uso ≈ ") + juce::String (100.0 / speed, 1) + juce::String::fromUTF8 (" % de un núcleo)"));
            } });
    }
}

// ---- Fase 11: percusión afinada (Modal) -------------------------------------------------
static std::vector<double> starts11;

void addFase11Scenarios (std::vector<Scenario>& s)
{
    using namespace ParamIDs;
    auto md = [] (int type, ParamMap extra = {})
    {
        ParamMap m { { pid (0, P::mode), 5.0f }, { pid (0, P::mdType), (float) type }, { pid (0, P::fltCutoff), 20000.0f },
                     { pid (0, P::fltKey), 0.0f }, { pid (0, P::fltRes), 0.0f }, { pid (0, P::ampVel), 0.6f },
                     { pid (0, P::ampAttack), 1.0f }, { pid (0, P::ampRelease), 150.0f } };
        m.insert (m.end(), extra.begin(), extra.end());
        return m;
    };
    auto brightness = [] (const Render& r, double t0, double t1, double hz = 1500.0) { return db (r.highRms (t0, t1, hz) / juce::jmax (1e-9f, r.rms (t0, t1))); };
    const char* names[] = { "Vibraphone", "Marimba", "Bell" };

    for (int type = 0; type < 3; ++type)
    {
        const juce::String tn (names[type]);
        s.push_back ({ "md_afinacion_" + tn.toLowerCase(), "Modal " + tn + ": La4 = 440 Hz y La3 = 220 Hz", 2.2,
            { { 0.05, on (69, 90) }, { 0.95, off (69) }, { 1.05, on (57, 90) }, { 1.95, off (57) } }, md (type),
            [] (const Render& r, Checker& c)
            {
                c.expectNear (r.spectrumPeak (0.1, 0.8, 425.0, 455.0), 440.0, 0.3, "La4");
                c.expectNear (r.spectrumPeak (1.1, 1.8, 212.0, 228.0), 220.0, 0.2, "La3");
            } });

        std::vector<Event> ev;
        const int notes[] = { 36, 48, 60, 72, 84, 96 };
        double t = 0.05;
        for (int n : notes) { ev.push_back ({ t, on (n, 100) }); ev.push_back ({ t + 0.8, off (n) }); t += 1.0; }
        s.push_back ({ "md_registro_" + tn.toLowerCase(), "Modal " + tn + ": equilibrio de nivel por el registro (v100)", t + 0.3, ev, md (type, { { pid (0, P::ampRelease), 400.0f } }),
            [notes] (const Render& r, Checker& c)
            {
                float lo = 1e9f, hi = -1e9f;
                juce::String info;
                double t0 = 0.05;
                for (int n : notes)
                {
                    float best = 0.0f;
                    for (double u = 0.0; u < 0.6; u += 0.05) best = juce::jmax (best, r.rms (t0 + u, t0 + u + 0.1));
                    const float d = db (best);
                    info << n << ":" << juce::String (d, 1) << " ";
                    lo = juce::jmin (lo, d); hi = juce::jmax (hi, d);
                    t0 += 1.0;
                }
                std::cout << "   [info] nivel por nota -> " << info << "\n";
                c.expect (hi - lo < 8.0f, juce::String::fromUTF8 ("diferencia entre notas: ") + juce::String (hi - lo, 1) + juce::String::fromUTF8 (" dB (máx 8)"));
            } });

        std::vector<Event> ev2;
        t = 0.05;
        for (int n : notes) { ev2.push_back ({ t, on (n, 127) }); ev2.push_back ({ t + 0.3, off (n) }); if (type == 0) starts11.push_back (t); t += 0.5; }
        s.push_back ({ "md_picos_" + tn.toLowerCase(), "Modal " + tn + juce::String::fromUTF8 (": v127 con baqueta dura sin limitador"), t + 0.3, ev2,
            md (type, { { pid (0, P::mdHard), 1.0f }, { pid (0, P::mdPos), 1.0f }, { pid (0, P::ampVel), 1.0f } }),
            [] (const Render& r, Checker& c)
            {
                c.expect (! r.hasNaN(), "sin NaN/Inf");
                c.expect (r.maxLimiterDb < 1.0f, juce::String::fromUTF8 ("pico ") + juce::String (db (r.peak()), 1) + " dBFS, limitador " + juce::String (r.maxLimiterDb, 1) + " dB (< 1)");
            } });
    }

    s.push_back ({ "md_razones", juce::String::fromUTF8 ("Modal: modos propios de cada cuerpo (lámina 1:4, campana con tercera menor)"), 2.2,
        { { 0.05, on (57, 110) }, { 0.95, off (57) }, param (1.0, pid (0, P::mdType), 2.0f), { 1.05, on (57, 110) }, { 1.95, off (57) } },
        md (0, { { pid (0, P::mdHard), 1.0f }, { pid (0, P::mdPos), 1.0f }, { pid (0, P::mdDamp), 0.0f } }),
        [] (const Render& r, Checker& c)
        {
            double m1 = 0, m4 = 0, mGap = 0;
            r.spectrumPeak (0.08, 0.4, 215.0, 225.0, &m1);
            const double f4 = r.spectrumPeak (0.08, 0.4, 860.0, 900.0, &m4);
            r.spectrumPeak (0.08, 0.4, 640.0, 680.0, &mGap);    // 3.er armónico: no existe en la lámina
            c.expectNear (f4, 880.0, 1.0, juce::String::fromUTF8 ("vibráfono: modo afinado a 2 octavas"));
            c.expect (db ((float) (m4 / mGap)) > 20.0f, juce::String::fromUTF8 ("vibráfono sin 3.er armónico (modo 1:4 frente a 3:1: +") + juce::String (db ((float) (m4 / mGap)), 1) + " dB)");
            const double tierce = r.spectrumPeak (1.1, 1.6, 255.0, 266.0);
            c.expectNear (tierce, 220.0 * 1.183, 0.5, juce::String::fromUTF8 ("campana: tercera menor (1,183)"));
        } });

    s.push_back ({ "md_caida", juce::String::fromUTF8 ("Modal: el vibráfono sostiene mucho más que la marimba"), 4.4,
        { { 0.05, on (60, 100) }, param (2.0, pid (0, P::mdType), 1.0f), { 2.05, on (60, 100) } }, md (0, { { pid (0, P::ampRelease), 400.0f } }),
        [] (const Render& r, Checker& c)
        {
            const float vib = db (r.rms (0.1, 0.2)) - db (r.rms (1.0, 1.1));
            const float mar = db (r.rms (2.1, 2.2)) - db (r.rms (3.0, 3.1));
            std::cout << "   [info] caída en 0,9 s: vibráfono " << vib << " dB, marimba " << mar << " dB\n";
            c.expect (vib < 12.0f && mar > vib + 15.0f, juce::String::fromUTF8 ("vibráfono ") + juce::String (vib, 1) + juce::String::fromUTF8 (" dB, marimba ") + juce::String (mar, 1) + " dB");
        } });

    s.push_back ({ "md_baqueta", juce::String::fromUTF8 ("Modal: baqueta dura más brillante que la blanda"), 2.2,
        { { 0.05, on (60, 100) }, { 0.95, off (60) }, param (1.0, pid (0, P::mdHard), 1.0f), { 1.05, on (60, 100) }, { 1.95, off (60) } },
        md (0, { { pid (0, P::mdHard), 0.0f } }),
        [brightness] (const Render& r, Checker& c)
        {
            const float d = brightness (r, 1.06, 1.25, 900) - brightness (r, 0.06, 0.25, 900);
            c.expect (d > 6.0f, juce::String::fromUTF8 ("ataque con baqueta dura: +") + juce::String (d, 1) + " dB");
        } });

    s.push_back ({ "md_motor", juce::String::fromUTF8 ("Modal: motor del vibráfono (trémolo) en fase entre notas tocadas a destiempo"), 2.2,
        { { 0.05, on (60, 100) }, { 0.37, on (67, 100) } }, md (0, { { pid (0, P::mdMotDepth), 1.0f }, { pid (0, P::mdMotRate), 4.0f } }),
        [] (const Render& r, Checker& c)
        {
            float hi = -200.0f, lo = 200.0f;
            for (double t = 0.6; t < 1.4; t += 0.02)
            {
                const float d = db (r.rms (t, t + 0.02));
                hi = juce::jmax (hi, d); lo = juce::jmin (lo, d);
            }
            c.expect (hi - lo > 8.0f, juce::String::fromUTF8 ("vaivén con dos notas: ") + juce::String (hi - lo, 1) + " dB");
        } });

    s.push_back ({ "md_timbre", juce::String::fromUTF8 ("Modal: Timbre (Macro 1 → Timbre) sube los modos altos"), 2.2,
        { { 0.05, on (60, 100) }, { 0.95, off (60) }, param (1.0, macro1, 1.0f), { 1.05, on (60, 100) }, { 1.95, off (60) } },
        md (2, { { modSlot (0, M::source), 5.0f }, { modSlot (0, M::destination), 5.0f }, { modSlot (0, M::amount), 1.0f } }),
        [brightness] (const Render& r, Checker& c)
        {
            const float d = brightness (r, 1.2, 1.8, 600) - brightness (r, 0.2, 0.8, 600);
            c.expect (d > 3.0f, juce::String::fromUTF8 ("brillo con Timbre +100 %: +") + juce::String (d, 1) + " dB");
        } });

    s.push_back ({ "md_libera_apagador", juce::String::fromUTF8 ("Modal: marimba mantenida se libera sola; al soltar, el apagador corta"), 3.4,
        { { 0.05, on (84, 100) }, { 2.0, on (48, 100) }, { 2.5, off (48) } }, md (1),
        [] (const Render& r, Checker& c)
        {
            c.expect (r.voicesAt (1.9) == 0, juce::String::fromUTF8 ("Do6 de marimba liberado solo"));
            const float drop = db (r.rms (2.4, 2.5)) - db (r.rms (3.1, 3.2));
            c.expect (drop > 40.0f, juce::String::fromUTF8 ("apagador: ") + juce::String (drop, 1) + " dB");
        } });

    s.push_back ({ "md_bend_pedal", "Modal: bend +2 st y pedal", 2.6,
        { { 0.02, cc (64, 127) }, { 0.05, on (57, 100) }, { 0.3, off (57) }, { 1.0, bend (16383) } }, md (0),
        [] (const Render& r, Checker& c)
        {
            c.expectNear (r.spectrumPeak (0.2, 0.9, 212.0, 228.0), 220.0, 0.3, "sin bend");
            c.expectNear (r.spectrumPeak (1.6, 2.4, 238.0, 256.0), 246.94, 0.5, "bend +2 st (sostenido con el pedal)");
        } });

    {
        std::vector<Event> ev { { 0.01, cc (64, 127) } };
        const int notes[] = { 36, 40, 43, 47, 48, 52, 55, 59, 60, 64, 67, 71, 72, 76, 79, 83, 84, 88, 91, 95, 28, 31, 35, 24 };
        double t = 0.05;
        for (int n : notes) { ev.push_back ({ t, on (n, 100) }); t += 0.01; }
        s.push_back ({ "md_cpu", juce::String::fromUTF8 ("Modal: 24 campanas con pedal en tiempo real"), 4.0, ev, md (2),
            [] (const Render& r, Checker& c)
            {
                c.expect (! r.hasNaN(), "sin NaN/Inf");
                const double speed = 4.0 / r.cpuSeconds;
#if JUCE_DEBUG
                const double minSpeed = 1.5;
#else
                const double minSpeed = 8.0;
#endif
                c.expect (speed > minSpeed, juce::String::fromUTF8 ("tiempo real: ") + juce::String (speed, 1) + juce::String::fromUTF8 ("x (uso ≈ ") + juce::String (100.0 / speed, 1) + juce::String::fromUTF8 (" % de un núcleo)"));
            } });
    }
}

struct TestPreset
{
    juce::String name;
    ParamMap params;
};

std::vector<TestPreset> buildTestPresets()
{
    namespace P = ParamIDs::P;
    auto p1 = [] (const char* s) { return ParamIDs::partial (0, s); };
    auto p2 = [] (const char* s) { return ParamIDs::partial (1, s); };

    return {
        { "Prueba F3 - Brass 80s", {
            { p1 (P::level), -2.0f }, { p1 (P::oscWave), 0 }, { p1 (P::unison), 3 }, { p1 (P::detune), 10 }, { p1 (P::spread), 0.4f },
            { p1 (P::fltCutoff), 600 }, { p1 (P::fltRes), 0.1f }, { p1 (P::fltEnv), 0.55f }, { p1 (P::fltVel), 0.3f },
            { p1 (P::fltAttack), 40 }, { p1 (P::fltDecay), 350 }, { p1 (P::fltSustain), 0.35f }, { p1 (P::fltRelease), 300 },
            { p1 (P::ampAttack), 15 }, { p1 (P::ampDecay), 300 }, { p1 (P::ampSustain), 0.85f }, { p1 (P::ampRelease), 250 },
            { p1 (P::lfoDepth), 0.08f }, { p1 (P::lfoRate), 5.5f }, { p1 (P::lfoDelay), 600 }, { p1 (P::lfoWheel), 0.2f },
            { ParamIDs::chorusOn, 1 }, { ParamIDs::chorusMode, 0 }, { ParamIDs::chorusMix, 0.5f },
            { ParamIDs::reverbOn, 1 }, { ParamIDs::reverbSize, 0.5f }, { ParamIDs::reverbDecay, 1.8f }, { ParamIDs::reverbMix, 0.18f } } },

        { "Prueba F3 - Pad 80s", {
            { p1 (P::level), -7.2f }, { p1 (P::oscWave), 0 }, { p1 (P::unison), 5 }, { p1 (P::detune), 18 }, { p1 (P::spread), 0.8f },
            { p1 (P::fltCutoff), 1500 }, { p1 (P::fltRes), 0.1f }, { p1 (P::fltKey), 0.3f }, { p1 (P::fltEnv), 0.2f },
            { p1 (P::fltAttack), 1500 }, { p1 (P::fltDecay), 2000 }, { p1 (P::fltSustain), 0.6f }, { p1 (P::fltRelease), 2000 },
            { p1 (P::ampAttack), 900 }, { p1 (P::ampDecay), 1500 }, { p1 (P::ampSustain), 0.9f }, { p1 (P::ampRelease), 2500 },
            { p1 (P::ampVel), 0.4f }, { p1 (P::lfoDest), 1 }, { p1 (P::lfoDepth), 0.15f }, { p1 (P::lfoRate), 0.3f },
            { p1 (P::lfoWheel), 0.3f },
            { p2 (P::active), 1 }, { p2 (P::oscWave), 2 }, { p2 (P::tune), 12 }, { p2 (P::level), -14.7f },
            { p2 (P::ampAttack), 1200 }, { p2 (P::ampRelease), 2500 }, { p2 (P::ampVel), 0.4f },
            { ParamIDs::chorusOn, 1 }, { ParamIDs::chorusMode, 1 }, { ParamIDs::chorusMix, 0.6f },
            { ParamIDs::reverbOn, 1 }, { ParamIDs::reverbSize, 0.8f }, { ParamIDs::reverbDecay, 3.5f },
            { ParamIDs::reverbTone, 0.5f }, { ParamIDs::reverbMix, 0.3f } } },

        { "Prueba F3 - Lead 80s", {
            { ParamIDs::voiceMode, 1 }, { ParamIDs::glideTime, 80 }, { ParamIDs::glideMode, 1 },
            { p1 (P::level), -0.6f }, { p1 (P::oscWave), 0 }, { p1 (P::unison), 2 }, { p1 (P::detune), 8 },
            { p1 (P::fltCutoff), 3000 }, { p1 (P::fltRes), 0.25f }, { p1 (P::fltEnv), 0.3f },
            { p1 (P::fltDecay), 400 }, { p1 (P::fltSustain), 0.5f },
            { p1 (P::ampAttack), 5 }, { p1 (P::ampDecay), 200 }, { p1 (P::ampSustain), 0.9f }, { p1 (P::ampRelease), 150 },
            { p1 (P::lfoDepth), 0.12f }, { p1 (P::lfoRate), 5.5f }, { p1 (P::lfoDelay), 500 }, { p1 (P::lfoWheel), 0.2f },
            { ParamIDs::delayOn, 1 }, { ParamIDs::delayTime, 375 }, { ParamIDs::delayFeedback, 0.3f }, { ParamIDs::delayMix, 0.2f },
            { ParamIDs::reverbOn, 1 }, { ParamIDs::reverbSize, 0.5f }, { ParamIDs::reverbDecay, 2.0f }, { ParamIDs::reverbMix, 0.15f } } },

        { "Prueba F3 - Bass 80s", {
            { ParamIDs::voiceMode, 1 },
            { p1 (P::level), 1.6f }, { p1 (P::oscWave), 0 }, { p1 (P::fltCutoff), 250 }, { p1 (P::fltRes), 0.3f }, { p1 (P::fltKey), 0 },
            { p1 (P::fltEnv), 0.6f }, { p1 (P::fltDecay), 220 }, { p1 (P::fltSustain), 0.1f }, { p1 (P::fltVel), 0.3f },
            { p1 (P::ampAttack), 1 }, { p1 (P::ampDecay), 400 }, { p1 (P::ampSustain), 0.7f }, { p1 (P::ampRelease), 80 },
            { p2 (P::active), 1 }, { p2 (P::oscWave), 1 }, { p2 (P::tune), -12 }, { p2 (P::level), -2.4f },
            { p2 (P::fltCutoff), 400 }, { p2 (P::ampDecay), 400 }, { p2 (P::ampSustain), 0.7f }, { p2 (P::ampRelease), 80 },
            { ParamIDs::chorusOn, 1 }, { ParamIDs::chorusMode, 0 }, { ParamIDs::chorusMix, 0.3f } } },
    };
}

// Presets de piano de la Fase 5 (modo Piano en el parcial 1).
std::vector<TestPreset> buildPianoPresets()
{
    namespace P = ParamIDs::P;
    auto p1 = [] (const char* s) { return ParamIDs::partial (0, s); };

    // Base común: motor Piano, filtro abierto y sin seguimiento, respuesta completa a la velocidad.
    ParamMap base {
        { p1 (P::mode), 1 }, { p1 (P::fltCutoff), 20000 }, { p1 (P::fltKey), 0 }, { p1 (P::fltRes), 0 },
        { p1 (P::ampVel), 1.0f }, { p1 (P::ampAttack), 1 } };

    auto make = [&base] (const juce::String& name, const ParamMap& extra)
    {
        TestPreset tp { name, base };
        tp.params.insert (tp.params.end(), extra.begin(), extra.end());
        return tp;
    };

    return {
        make ("Piano F5 - Grand", {
            { p1 (P::pnHard), 0.55f }, { p1 (P::pnDecay), 1.0f }, { p1 (P::pnDetune), 1.3f }, { p1 (P::pnInharm), 1.0f },
            { p1 (P::pnThump), 0.35f }, { p1 (P::pnBody), 0.45f }, { p1 (P::pnWidth), 0.45f }, { p1 (P::ampRelease), 280 },
            { ParamIDs::reverbOn, 1 }, { ParamIDs::reverbSize, 0.6f }, { ParamIDs::reverbDecay, 2.2f },
            { ParamIDs::reverbTone, 0.55f }, { ParamIDs::reverbMix, 0.16f } }),

        make ("Piano F5 - Felt", {
            { p1 (P::pnHard), 0.12f }, { p1 (P::pnDecay), 0.6f }, { p1 (P::pnDetune), 2.0f }, { p1 (P::pnInharm), 0.8f },
            { p1 (P::pnThump), 0.8f }, { p1 (P::pnBody), 0.7f }, { p1 (P::pnWidth), 0.3f }, { p1 (P::ampRelease), 200 },
            { p1 (P::fltType), 1 }, { p1 (P::fltCutoff), 5000 },
            { ParamIDs::reverbOn, 1 }, { ParamIDs::reverbSize, 0.7f }, { ParamIDs::reverbDecay, 2.8f },
            { ParamIDs::reverbTone, 0.35f }, { ParamIDs::reverbMix, 0.22f } }),

        make ("Piano F5 - Upright", {
            { p1 (P::pnHard), 0.65f }, { p1 (P::pnDecay), 0.65f }, { p1 (P::pnDetune), 2.8f }, { p1 (P::pnInharm), 1.6f },
            { p1 (P::pnThump), 0.55f }, { p1 (P::pnBody), 0.6f }, { p1 (P::pnWidth), 0.25f }, { p1 (P::ampRelease), 160 },
            { ParamIDs::reverbOn, 1 }, { ParamIDs::reverbSize, 0.3f }, { ParamIDs::reverbDecay, 1.1f },
            { ParamIDs::reverbTone, 0.5f }, { ParamIDs::reverbMix, 0.10f } }),
    };
}

std::vector<TestPreset> buildFmPresets()
{
    namespace P = ParamIDs::P;
    namespace FM = ParamIDs::P::FM;
    auto p1 = [] (const juce::String& s) { return ParamIDs::partial (0, s); };

    ParamMap base { { p1 (P::mode), 2 }, { p1 (P::fltCutoff), 20000 }, { p1 (P::fltKey), 0 }, { p1 (P::fltRes), 0 } };

    // Un operador: ratio, nivel, sensibilidad a velocidad, A, D, S, R.
    auto op = [&p1] (int n, float ratio, float level, float vel, float a, float d, float s, float r)
    {
        return ParamMap { { p1 (P::fmOp (n, FM::ratio)), ratio }, { p1 (P::fmOp (n, FM::level)), level }, { p1 (P::fmOp (n, FM::vel)), vel },
                          { p1 (P::fmOp (n, FM::attack)), a }, { p1 (P::fmOp (n, FM::decay)), d }, { p1 (P::fmOp (n, FM::sustain)), s },
                          { p1 (P::fmOp (n, FM::release)), r } };
    };
    auto make = [&base] (const juce::String& name, std::initializer_list<ParamMap> groups)
    {
        TestPreset tp { name, base };
        for (const auto& g : groups)
            tp.params.insert (tp.params.end(), g.begin(), g.end());
        return tp;
    };

    return {
        // Piano eléctrico FM de los 80: cuerpo (1:1) + "tine" brillante (14:1) que se apaga enseguida.
        make ("FM F6 - 80s E.Piano", {
            ParamMap { { p1 (P::fmAlg), 1 }, { p1 (P::fmKey), 0.35f }, { p1 (P::fmFb), 0 } },
            op (0, 1.0f, 0.95f, 0.3f, 1, 1800, 0.0f, 250), op (1, 1.0f, 0.42f, 0.8f, 1, 1200, 0.0f, 250),
            op (2, 1.0f, 0.80f, 0.2f, 1, 1400, 0.0f, 250), op (3, 14.0f, 0.34f, 0.9f, 1, 160, 0.0f, 120),
            ParamMap { { ParamIDs::chorusOn, 1 }, { ParamIDs::chorusMix, 0.35f },
                       { ParamIDs::reverbOn, 1 }, { ParamIDs::reverbSize, 0.5f }, { ParamIDs::reverbDecay, 1.8f }, { ParamIDs::reverbMix, 0.14f } } }),

        // Campana / cristal: ratios inarmónicos, larga cola.
        make ("FM F6 - Bell Crystal", {
            ParamMap { { p1 (P::fmAlg), 1 }, { p1 (P::fmKey), 0.25f }, { p1 (P::fmFb), 0 } },
            op (0, 1.0f, 0.95f, 0.3f, 1, 3500, 0.0f, 900), op (1, 3.5f, 0.38f, 0.6f, 1, 2200, 0.0f, 900),
            op (2, 2.0f, 0.70f, 0.3f, 1, 2600, 0.0f, 900), op (3, 5.25f, 0.30f, 0.7f, 1, 700, 0.0f, 400),
            ParamMap { { ParamIDs::reverbOn, 1 }, { ParamIDs::reverbSize, 0.7f }, { ParamIDs::reverbDecay, 3.2f }, { ParamIDs::reverbMix, 0.22f } } }),

        // Bajo FM seco: modulador corto y grave con un toque de feedback.
        make ("FM F6 - Bass", {
            ParamMap { { p1 (P::fmAlg), 1 }, { p1 (P::fmKey), 0.5f }, { p1 (P::fmFb), 0.25f } },
            op (0, 1.0f, 0.85f, 0.3f, 1, 600, 0.55f, 120), op (1, 1.0f, 0.5f, 0.8f, 1, 260, 0.15f, 120),
            op (2, 0.5f, 0.0f, 0.0f, 1, 800, 0.5f, 120), op (3, 1.0f, 0.0f, 0.0f, 1, 800, 0.5f, 120),
            ParamMap { { ParamIDs::reverbOn, 0 } } }),
    };
}

std::vector<TestPreset> buildEPianoPresets()
{
    namespace P = ParamIDs::P;
    auto p1 = [] (const char* s) { return ParamIDs::partial (0, s); };

    // Base común: motor E.Piano, filtro abierto, respuesta completa a la velocidad.
    ParamMap base {
        { p1 (P::mode), 3 }, { p1 (P::fltCutoff), 20000 }, { p1 (P::fltKey), 0 }, { p1 (P::fltRes), 0 },
        { p1 (P::ampVel), 1.0f }, { p1 (P::ampAttack), 1 } };

    auto make = [&base] (const juce::String& name, const ParamMap& extra)
    {
        TestPreset tp { name, base };
        tp.params.insert (tp.params.end(), extra.begin(), extra.end());
        return tp;
    };

    return {
        // Púa clásica: limpio flojo, "bark" al apretar. Sin trémolo.
        make ("EP F7 - Tine", {
            { p1 (P::epType), 0 }, { p1 (P::epBell), 0.45f }, { p1 (P::epBark), 0.4f }, { p1 (P::epTone), 0.45f },
            { p1 (P::epDecay), 1.0f }, { p1 (P::epTremDepth), 0.0f }, { p1 (P::ampRelease), 180 },
            { ParamIDs::reverbOn, 1 }, { ParamIDs::reverbSize, 0.45f }, { ParamIDs::reverbDecay, 1.6f },
            { ParamIDs::reverbTone, 0.5f }, { ParamIDs::reverbMix, 0.12f } }),

        // Púa con trémolo estéreo de maleta y algo más de mordida.
        make ("EP F7 - Tine Suitcase", {
            { p1 (P::epType), 0 }, { p1 (P::epBell), 0.35f }, { p1 (P::epBark), 0.55f }, { p1 (P::epTone), 0.6f },
            { p1 (P::epDecay), 1.1f }, { p1 (P::epTremRate), 4.2f }, { p1 (P::epTremDepth), 0.55f }, { p1 (P::ampRelease), 200 },
            { ParamIDs::reverbOn, 1 }, { ParamIDs::reverbSize, 0.5f }, { ParamIDs::reverbDecay, 1.8f },
            { ParamIDs::reverbTone, 0.5f }, { ParamIDs::reverbMix, 0.14f } }),

        // Lengüeta: nasal, gruñe al tocar fuerte, trémolo de amplitud suave.
        make ("EP F7 - Reed", {
            { p1 (P::epType), 1 }, { p1 (P::epBell), 0.3f }, { p1 (P::epBark), 0.45f }, { p1 (P::epTone), 0.5f },
            { p1 (P::epDecay), 1.0f }, { p1 (P::epTremRate), 5.5f }, { p1 (P::epTremDepth), 0.25f }, { p1 (P::ampRelease), 120 },
            { ParamIDs::reverbOn, 1 }, { ParamIDs::reverbSize, 0.35f }, { ParamIDs::reverbDecay, 1.2f },
            { ParamIDs::reverbTone, 0.5f }, { ParamIDs::reverbMix, 0.10f } }),
    };
}

// Escribe los presets en 'folder' y comprueba que cada uno carga y suena.
int makeTestPresets (const juce::File& folder, double sampleRate, int blockSize, const std::vector<TestPreset>& presets)
{
    folder.createDirectory();
    Checker checker;

    for (const auto& tp : presets)
    {
        const auto file = folder.getChildFile (tp.name + ".zpreset");
        {
            PluginProcessor proc;
            for (auto& [id, value] : tp.params)
            {
                auto* prm = proc.getState().getParameter (id);
                jassert (prm != nullptr);
                prm->setValueNotifyingHost (prm->convertTo0to1 (value));
            }
            checker.expect (proc.getPresetManager().savePreset (file), "guardado: " + file.getFileName());
        }

        // Verificación: cargar el archivo y tocar un acorde (Do3-Mi3-Sol3) y una nota grave.
        const auto r = renderScenario ({ { 0.05, on (48) }, { 0.05, on (52) }, { 0.05, on (55) }, { 1.6, off (48) },
                                         { 1.6, off (52) }, { 1.6, off (55) }, { 2.0, on (36) }, { 2.8, off (36) } },
                                       4.5, {}, file, sampleRate, blockSize);
        dsp::LoudnessMeter meter;
        meter.prepare (sampleRate);
        meter.process (r.audio.getReadPointer (0), r.audio.getReadPointer (1), (int) (1.6 * sampleRate));
        const float peak = db (r.peak());
        checker.expect (r.rms (0.3, 1.5) > 0.002f && ! r.hasNaN() && peak <= -0.25f,
                        "  suena bien: pico " + juce::String (peak, 1) + " dBFS, acorde " + juce::String (meter.getShortTermLufs(), 1) + " LUFS");
    }

    std::cout << "Presets escritos en: " << folder.getFullPathName() << "\n";
    return checker.failures == 0 ? 0 : 1;
}


// --- Fase 11b: órgano de ruedas fónicas + Leslie ----------------------------------------
void addFase11bScenarios (std::vector<Scenario>& s)
{
    using namespace ParamIDs;
    // Registro: cadena "888000000" → drawbars.
    auto og = [] (const char* reg, ParamMap extra = {})
    {
        ParamMap m { { pid (0, P::mode), 6.0f }, { pid (0, P::fltCutoff), 20000.0f }, { pid (0, P::fltKey), 0.0f },
                     { pid (0, P::fltRes), 0.0f }, { pid (0, P::ampVel), 0.0f }, { pid (0, P::ampAttack), 2.0f },
                     { pid (0, P::ampDecay), 10.0f }, { pid (0, P::ampSustain), 1.0f }, { pid (0, P::ampRelease), 60.0f },
                     { pid (0, P::ogClick), 0.0f }, { pid (0, P::ogPerc), 0.0f } };
        for (int d = 0; d < 9; ++d)
            m.push_back ({ pid (0, P::ogDrawbar (d)), (float) (reg[d] - '0') });
        m.insert (m.end(), extra.begin(), extra.end());
        return m;
    };
    auto swing = [] (const Render& r, double t0, double t1, int ch)
    {
        float hi = -200.0f, lo = 200.0f;
        for (double t = t0; t < t1; t += 0.01)
        {
            const float d = db (r.rmsCh (t, t + 0.01, ch));
            hi = juce::jmax (hi, d); lo = juce::jmin (lo, d);
        }
        return hi - lo;
    };

    s.push_back ({ "og_afinacion", juce::String::fromUTF8 ("Organ: 8′ da La4 = 440 Hz y 16′ la octava baja"), 2.2,
        { { 0.05, on (69, 100) }, { 0.9, off (69) }, param (1.0, pid (0, P::ogDrawbar (2)), 0.0f), param (1.0, pid (0, P::ogDrawbar (0)), 8.0f),
          { 1.05, on (69, 100) }, { 1.9, off (69) } }, og ("008000000"),
        [] (const Render& r, Checker& c)
        {
            c.expectNear (r.spectrumPeak (0.2, 0.8, 425.0, 455.0), 440.0, 0.3, juce::String::fromUTF8 ("8′"));
            c.expectNear (r.spectrumPeak (1.2, 1.8, 212.0, 228.0), 220.0, 0.2, juce::String::fromUTF8 ("16′"));
        } });

    s.push_back ({ "og_drawbars", juce::String::fromUTF8 ("Organ: 888 suma 16′ + 5⅓′ + 8′ a igual nivel; 3 pasos = −9 dB"), 2.2,
        { { 0.05, on (69, 100) }, { 0.9, off (69) }, param (1.0, pid (0, P::ogDrawbar (1)), 5.0f), { 1.05, on (69, 100) }, { 1.9, off (69) } }, og ("888000000"),
        [] (const Render& r, Checker& c)
        {
            double a = 0, b = 0, d = 0, b2 = 0;
            r.spectrumPeak (0.2, 0.8, 212.0, 228.0, &a);
            r.spectrumPeak (0.2, 0.8, 640.0, 680.0, &b);
            r.spectrumPeak (0.2, 0.8, 425.0, 455.0, &d);
            r.spectrumPeak (1.2, 1.8, 640.0, 680.0, &b2);
            const float spread = juce::jmax (std::abs (db ((float) (a / d))), std::abs (db ((float) (b / d))));
            c.expect (spread < 1.0f, juce::String::fromUTF8 ("16′ / 5⅓′ / 8′ a ±") + juce::String (spread, 2) + " dB");
            const float step = db ((float) (b2 / b));
            c.expect (std::abs (step + 9.0f) < 1.0f, juce::String::fromUTF8 ("5⅓′ de 8 a 5: ") + juce::String (step, 1) + " dB (esperado −9)");
        } });

    s.push_back ({ "og_sostiene", juce::String::fromUTF8 ("Organ: sostiene plano mientras se pulsa y corta al soltar"), 3.0,
        { { 0.05, on (60, 100) }, { 2.5, off (60) } }, og ("888888888"),
        [] (const Render& r, Checker& c)
        {
            const float drift = std::abs (db (r.rms (0.3, 0.5)) - db (r.rms (2.2, 2.4)));
            c.expect (drift < 0.3f, juce::String::fromUTF8 ("variación en 2 s: ") + juce::String (drift, 2) + " dB");
            const float cut = db (r.rms (2.2, 2.4)) - db (r.rms (2.85, 2.95));
            c.expect (cut > 50.0f, juce::String::fromUTF8 ("corte al soltar: ") + juce::String (cut, 1) + " dB");
        } });

    s.push_back ({ "og_percusion", juce::String::fromUTF8 ("Organ: percusión 3.ª rápida, de disparo único (no en legato)"), 3.2,
        { { 0.05, on (57, 100) }, { 1.0, on (60, 100) }, { 1.8, off (57) }, { 1.8, off (60) }, { 2.2, on (60, 100) } },
        og ("008000000", { { pid (0, P::ogPerc), 2.0f }, { pid (0, P::ogPercFast), 1.0f }, { pid (0, P::ampRelease), 20.0f } }),
        [] (const Render& r, Checker& c)
        {
            double early = 0, late = 0, fund = 0, legato = 0, again = 0, fund2 = 0;
            r.spectrumPeak (0.06, 0.12, 640.0, 680.0, &early);
            r.spectrumPeak (0.6, 0.9, 640.0, 680.0, &late);
            r.spectrumPeak (1.01, 1.07, 250.0, 272.0, &fund);
            r.spectrumPeak (1.01, 1.07, 770.0, 800.0, &legato);
            r.spectrumPeak (2.21, 2.27, 250.0, 272.0, &fund2);
            r.spectrumPeak (2.21, 2.27, 770.0, 800.0, &again);
            const float decay = db ((float) (early / juce::jmax (1e-12, late)));
            c.expect (decay > 25.0f, juce::String::fromUTF8 ("la 3.ª cae: ") + juce::String (decay, 1) + " dB en 0,6 s");
            const float leg = db ((float) (legato / fund)), re = db ((float) (again / fund2));
            c.expect (leg < -30.0f, juce::String::fromUTF8 ("nota en legato sin percusión: ") + juce::String (leg, 1) + " dB");
            c.expect (re > -12.0f, juce::String::fromUTF8 ("tras soltar todo vuelve a sonar: ") + juce::String (re, 1) + " dB");
        } });

    s.push_back ({ "og_click", juce::String::fromUTF8 ("Organ: clic de tecla en el ataque"), 2.2,
        { { 0.05, on (57, 100) }, { 0.9, off (57) }, param (1.0, pid (0, P::ogClick), 1.0f), { 1.05, on (57, 100) }, { 1.9, off (57) } }, og ("008000000"),
        [] (const Render& r, Checker& c)
        {
            const float d = db (r.highRms (1.05, 1.065, 1500.0)) - db (r.highRms (0.05, 0.065, 1500.0));
            c.expect (d > 8.0f, juce::String::fromUTF8 ("agudos del ataque con clic: +") + juce::String (d, 1) + " dB");
        } });

    s.push_back ({ "og_chorus", juce::String::fromUTF8 ("Organ: escáner C3 mueve el sonido; Off queda quieto"), 2.2,
        { { 0.05, on (69, 100) }, param (1.0, pid (0, P::ogVib), 6.0f) }, og ("008000000"),
        [swing] (const Render& r, Checker& c)
        {
            const float off = swing (r, 0.3, 0.9, 0), ch = swing (r, 1.3, 2.0, 0);
            c.expect (off < 0.2f && ch > 0.5f, juce::String::fromUTF8 ("vaivén: Off ") + juce::String (off, 2) + " dB, C3 " + juce::String (ch, 2) + " dB");
        } });

    s.push_back ({ "og_leslie", juce::String::fromUTF8 ("Leslie: estéreo en movimiento; rápido con la rueda (modo Wheel)"), 3.2,
        { { 0.02, cc (1, 0) }, { 0.05, on (69, 100) }, { 1.5, cc (1, 127) } },
        og ("008000000", { { leslieOn, 1.0f }, { leslieSpeed, 2.0f }, { leslieDrive, 0.0f } }),
        [swing] (const Render& r, Checker& c)
        {
            const float side = db (r.rmsCh (0.5, 1.4, 0)) - db (r.rmsCh (0.5, 1.4, 1));
            // La AM de la bocina (0,8 Hz lento / 6,7 Hz rápido) se ve en el vaivén de 10 ms.
            const float slow = swing (r, 0.5, 1.4, 0), fast = swing (r, 2.6, 3.1, 0);
            c.expect (std::abs (side) < 3.0f && slow > 2.0f, juce::String::fromUTF8 ("lento: vaivén ") + juce::String (slow, 1) + " dB");
            // Frecuencia dominante de la envolvente (ventanas de 10 ms, DFT 0,3–12 Hz).
            auto rate = [&r] (double t0, double t1)
            {
                std::vector<float> env;
                for (double t = t0; t < t1; t += 0.01) env.push_back (db (r.rmsCh (t, t + 0.01, 0)));
                float mean = 0; for (auto v : env) mean += v; mean /= (float) env.size();
                double best = 0, bestF = 0;
                for (double f = 0.3; f <= 12.0; f += 0.05)
                {
                    double re = 0, im = 0;
                    for (size_t i = 0; i < env.size(); ++i)
                    {
                        const double ph = 2.0 * juce::MathConstants<double>::pi * f * 0.01 * (double) i;
                        re += (env[i] - mean) * std::cos (ph); im += (env[i] - mean) * std::sin (ph);
                    }
                    if (re * re + im * im > best) { best = re * re + im * im; bestF = f; }
                }
                return bestF;
            };
            const double fSlow = rate (0.3, 1.5), fFast = rate (2.6, 3.2);
            c.expect (fSlow < 1.5 && fFast > 4.0 && fast > 1.0f, juce::String::fromUTF8 ("rotación: rueda abajo ") + juce::String (fSlow, 2) + " Hz, rueda arriba " + juce::String (fFast, 2) + " Hz");
        } });

    s.push_back ({ "og_leslie_nivel", juce::String::fromUTF8 ("Leslie: encenderlo (con drive 65 %) no sube el volumen"), 4.4,
        { { 0.05, on (48, 100) }, { 0.05, on (55, 100) }, { 0.05, on (60, 100) }, { 0.05, on (64, 100) }, param (2.2, leslieOn, 1.0f) },
        og ("888800000", { { leslieOn, 0.0f }, { leslieSpeed, 1.0f }, { leslieDrive, 0.65f }, { pid (0, P::level), -9.0f } }),   // nivel típico de preset
        [] (const Render& r, Checker& c)
        {
            const float offDb = db (0.5f * (r.rmsCh (0.4, 2.1, 0) + r.rmsCh (0.4, 2.1, 1)));
            const float onDb  = db (0.5f * (r.rmsCh (2.6, 4.3, 0) + r.rmsCh (2.6, 4.3, 1)));
            c.expect (std::abs (onDb - offDb) < 1.5f, juce::String::fromUTF8 ("con Leslie ") + juce::String (onDb - offDb, 1) + juce::String::fromUTF8 (" dB respecto a sin él (±1,5)"));
        } });

    s.push_back ({ "og_leslie_drive", juce::String::fromUTF8 ("Leslie: el previo con drive añade armónicos"), 2.2,
        { { 0.05, on (57, 110) }, { 0.9, off (57) }, param (1.0, leslieDrive, 1.0f), { 1.05, on (57, 110) }, { 1.9, off (57) } },
        og ("008000000", { { leslieOn, 1.0f }, { leslieSpeed, 0.0f }, { leslieDrive, 0.0f } }),
        [] (const Render& r, Checker& c)
        {
            double f1 = 0, h1 = 0, f2 = 0, h2 = 0;
            r.spectrumPeak (0.3, 0.8, 212.0, 228.0, &f1);  r.spectrumPeak (0.3, 0.8, 640.0, 680.0, &h1);
            r.spectrumPeak (1.3, 1.8, 212.0, 228.0, &f2);  r.spectrumPeak (1.3, 1.8, 640.0, 680.0, &h2);
            const float d = db ((float) (h2 / f2)) - db ((float) (h1 / f1));
            c.expect (d > 12.0f, juce::String::fromUTF8 ("3.er armónico con drive: +") + juce::String (d, 1) + " dB");
        } });

    s.push_back ({ "og_timbre", juce::String::fromUTF8 ("Organ: Timbre (Macro 1) saca los drawbars agudos aunque estén dentro (888000000)"), 2.2,
        { { 0.05, on (57, 100) }, { 0.9, off (57) }, param (1.0, macro1, 1.0f), { 1.05, on (57, 100) }, { 1.9, off (57) } },
        og ("888000000", { { modSlot (0, M::source), 5.0f }, { modSlot (0, M::destination), 5.0f }, { modSlot (0, M::amount), 1.0f } }),
        [] (const Render& r, Checker& c)
        {
            const float d = (db (r.highRms (1.3, 1.8, 800)) - db (r.rms (1.3, 1.8))) - (db (r.highRms (0.3, 0.8, 800)) - db (r.rms (0.3, 0.8)));
            c.expect (d > 3.0f, juce::String::fromUTF8 ("brillo con Timbre +100 %: +") + juce::String (d, 1) + " dB");
        } });

    s.push_back ({ "og_lleno", juce::String::fromUTF8 ("Organ: todos los drawbars, acorde de 8 notas, sin NaN y sin alias por encima de 18 kHz"), 1.6,
        { { 0.05, on (48, 100) }, { 0.05, on (55, 100) }, { 0.05, on (60, 100) }, { 0.05, on (64, 100) }, { 0.05, on (67, 100) },
          { 0.05, on (72, 100) }, { 0.05, on (84, 100) }, { 0.05, on (96, 100) } }, og ("888888888"),
        [] (const Render& r, Checker& c)
        {
            c.expect (! r.hasNaN(), "sin NaN/Inf");
            const float hiBand = db (r.highRms (0.4, 1.4, 18000.0)) - db (r.rms (0.4, 1.4));
            c.expect (hiBand < -40.0f, juce::String::fromUTF8 ("energía > 18 kHz: ") + juce::String (hiBand, 1) + " dB");
            std::cout << "   [info] limitador " << r.maxLimiterDb << " dB, pico " << db (r.peak()) << " dBFS\n";
        } });
}


// --- Fase 12: piano de cola (espacio del piano y Reverse, D-061) ---------------------------
void addFase12Scenarios (std::vector<Scenario>& s)
{
    using namespace ParamIDs;
    auto pn = [] (ParamMap extra = {})
    {
        ParamMap m { { pid (0, P::mode), 1.0f }, { pid (0, P::fltCutoff), 20000.0f }, { pid (0, P::fltKey), 0.0f },
                     { pid (0, P::fltRes), 0.0f }, { pid (0, P::ampVel), 0.6f }, { pid (0, P::ampAttack), 1.0f },
                     { pid (0, P::ampRelease), 120.0f }, { pid (0, P::pnThump), 0.0f } };
        m.insert (m.end(), extra.begin(), extra.end());
        return m;
    };
    auto bright = [] (const Render& r, double t0, double t1) { return db (r.highRms (t0, t1, 1500.0) / juce::jmax (1e-9f, r.rms (t0, t1))); };

    s.push_back ({ "pn_reverse", juce::String::fromUTF8 ("Piano Reverse: crece hasta el ataque (1,5 s), se abre al crecer y se corta al soltar"), 3.0,
        { { 0.05, on (60, 100) }, { 2.2, off (60) } }, pn ({ { pid (0, P::pnRevMix), 1.0f }, { pid (0, P::pnRevLen), 1.5f } }),
        [bright] (const Render& r, Checker& c)
        {
            const float early = db (r.rms (0.10, 0.20)), peak = db (r.rms (1.40, 1.55));
            c.expect (peak - early > 20.0f, juce::String::fromUTF8 ("crece: ") + juce::String (peak - early, 1) + juce::String::fromUTF8 (" dB entre 0,1 s y 1,5 s"));
            float best = -200.0f; double bestT = 0.0;
            for (double t = 0.2; t < 2.1; t += 0.05) { const float d = db (r.rms (t, t + 0.05)); if (d > best) { best = d; bestT = t; } }
            c.expect (bestT > 1.3 && bestT < 1.7, juce::String::fromUTF8 ("máximo a los ") + juce::String (bestT - 0.05, 2) + " s (esperado ~1,5)");
            const float open = bright (r, 1.35, 1.55) - bright (r, 0.5, 0.7);
            c.expect (open > 4.0f, juce::String::fromUTF8 ("se abre al crecer: +") + juce::String (open, 1) + juce::String::fromUTF8 (" dB de agudos"));
            const float cut = db (r.rms (2.0, 2.15)) - db (r.rms (2.7, 2.9));
            c.expect (cut > 40.0f, juce::String::fromUTF8 ("corte al soltar: ") + juce::String (cut, 1) + " dB");
        } });

    s.push_back ({ "pn_reverse_corto", juce::String::fromUTF8 ("Piano Reverse con 0,5 s: llega antes al máximo"), 1.6,
        { { 0.05, on (60, 100) } }, pn ({ { pid (0, P::pnRevMix), 1.0f }, { pid (0, P::pnRevLen), 0.5f } }),
        [] (const Render& r, Checker& c)
        {
            float best = -200.0f; double bestT = 0.0;
            for (double t = 0.1; t < 1.5; t += 0.025) { const float d = db (r.rms (t, t + 0.025)); if (d > best) { best = d; bestT = t; } }
            c.expect (bestT > 0.4 && bestT < 0.65, juce::String::fromUTF8 ("máximo a los ") + juce::String (bestT - 0.05, 2) + " s (esperado ~0,5)");
        } });

    s.push_back ({ "pn_reverse_mezcla", juce::String::fromUTF8 ("Piano Reverse al 50 %: ataque normal y capa que crece debajo"), 2.0,
        { { 0.05, on (60, 100) } }, pn ({ { pid (0, P::pnRevMix), 0.5f }, { pid (0, P::pnRevLen), 1.5f } }),
        [] (const Render& r, Checker& c)
        {
            const float attack = db (r.rms (0.05, 0.15)), late = db (r.rms (1.4, 1.55));
            c.expect (attack > -40.0f && late > attack - 3.0f, juce::String::fromUTF8 ("ataque ") + juce::String (attack, 1) + " dB, a los 1,5 s " + juce::String (late, 1) + " dB");
        } });

    // Resonancia del pedal: acorde corto con el pedal pisado; la cola gana cuerpo con Resonance.
    const std::vector<Event> pedalChord { { 0.01, cc (64, 127) }, { 0.05, on (60, 100) }, { 0.05, on (64, 100) }, { 0.05, on (67, 100) },
                                          { 0.3, off (60) }, { 0.3, off (64) }, { 0.3, off (67) },
                                          param (3.0, pid (0, P::pnReso), 1.0f), { 3.01, cc (64, 0) }, { 3.05, cc (64, 127) },
                                          { 3.1, on (60, 100) }, { 3.1, on (64, 100) }, { 3.1, on (67, 100) },
                                          { 3.35, off (60) }, { 3.35, off (64) }, { 3.35, off (67) } };
    s.push_back ({ "pn_resonancia_pedal", juce::String::fromUTF8 ("Piano: con el pedal pisado, Resonance da más cola (cuerdas por simpatía)"), 6.0,
        pedalChord, pn ({ { pid (0, P::ampRelease), 300.0f } }),
        [] (const Render& r, Checker& c)
        {
            const float off = db (r.rms (1.8, 2.8)), on = db (r.rms (4.85, 5.85));
            c.expect (on - off > 1.5f, juce::String::fromUTF8 ("cola con resonancia: +") + juce::String (on - off, 1) + " dB");
            c.expect (on - off < 9.0f, juce::String::fromUTF8 ("sin tapar la nota (< 9 dB)"));
            c.expect (! r.hasNaN(), "sin NaN/Inf");
        } });

    s.push_back ({ "pn_resonancia_apagadores", juce::String::fromUTF8 ("Piano: sin pedal, los apagadores cortan también la resonancia"), 3.2,
        { { 0.05, on (60, 100) }, { 0.3, off (60) }, param (1.4, pid (0, P::pnReso), 1.0f), { 1.5, on (60, 100) }, { 1.75, off (60) } },
        pn ({ { pid (0, P::ampRelease), 150.0f } }),
        [] (const Render& r, Checker& c)
        {
            const float a = db (r.rms (0.75, 1.0)), b = db (r.rms (2.2, 2.45));
            c.expect (b - a < 3.0f, juce::String::fromUTF8 ("tras soltar, con Resonance: ") + juce::String (b - a, 1) + juce::String::fromUTF8 (" dB respecto a sin ella (< 3)"));
        } });

    s.push_back ({ "pn_sala", juce::String::fromUTF8 ("Piano Room: abre el estéreo con reflexiones (lejos)"), 3.2,
        { { 0.05, on (48, 100) }, { 0.05, on (60, 100) }, { 1.2, off (48) }, { 1.2, off (60) },
          param (1.5, pid (0, P::pnRoom), 1.0f), { 1.6, on (48, 100) }, { 1.6, on (60, 100) }, { 2.75, off (48) }, { 2.75, off (60) } },
        pn ({ { pid (0, P::pnWidth), 0.0f } }),
        [] (const Render& r, Checker& c)
        {
            auto side = [&r] (double t0, double t1)
            {
                const int a = (int) (t0 * r.sampleRate), b = (int) (t1 * r.sampleRate);
                double sm = 0, mm = 0;
                for (int i = a; i < b; ++i)
                {
                    const float l = r.audio.getSample (0, i), rr = r.audio.getSample (1, i);
                    sm += (l - rr) * (l - rr); mm += (l + rr) * (l + rr);
                }
                return db ((float) std::sqrt (sm / juce::jmax (1e-12, mm)));
            };
            const float dry = side (0.2, 1.1), room = side (1.75, 2.65);
            c.expect (room - dry > 6.0f, juce::String::fromUTF8 ("lado/centro: ") + juce::String (dry, 1) + " → " + juce::String (room, 1) + " dB");
            c.expect (! r.hasNaN(), "sin NaN/Inf");
        } });

    // Filtro Vowel (D-069): con el cutoff en la vocal I (4 kHz) hay más energía alrededor de F2 = 2,3 kHz que alrededor de 870 Hz; con la U (200 Hz), al revés.
    s.push_back ({ "filtro_vowel", juce::String::fromUTF8 ("Ruido con filtro Vowel: I (4 kHz) → U (200 Hz); el pico se mueve de F2 2,3 kHz a F2 870 Hz"), 2.2,
        { { 0.05, on (60) }, param (1.2, pid (0, P::fltCutoff), 200.0f), { 2.1, off (60) } },
        { { pid (0, P::oscWave), 4.0f }, { pid (0, P::fltType), 5.0f }, { pid (0, P::fltCutoff), 4000.0f }, { pid (0, P::fltRes), 0.3f },
          { pid (0, P::fltKey), 0.0f }, { pid (0, P::ampSustain), 1.0f } },
        [] (const Render& r, Checker& c)
        {
            double magHi1 = 0, magLo1 = 0, magHi2 = 0, magLo2 = 0;
            r.spectrumPeak (0.3, 1.0, 2100.0, 2500.0, &magHi1);  r.spectrumPeak (0.3, 1.0, 780.0, 960.0, &magLo1);
            r.spectrumPeak (1.4, 2.0, 2100.0, 2500.0, &magHi2);  r.spectrumPeak (1.4, 2.0, 780.0, 960.0, &magLo2);
            c.expect (! r.hasNaN(), "sin NaN/Inf");
            c.expect (magHi1 > magLo1, juce::String::fromUTF8 ("vocal I: más energía en F2 (2,3 kHz) que en 870 Hz"));
            c.expect (magLo2 > magHi2, juce::String::fromUTF8 ("vocal U: más energía en 870 Hz que en 2,3 kHz"));
        } });

    // Hard sync (D-068): la altura sigue siendo la del maestro; con Sync 17 st (ratio 2,67) el timbre cambia pero el nivel no se dispara.
    s.push_back ({ "osc_sync", juce::String::fromUTF8 ("Saw La3 con Sync +17 st → sin sync: misma altura, sin NaN, nivel comparable"), 2.2,
        { { 0.05, on (57) }, param (1.2, pid (0, P::sync), 0.0f), { 2.1, off (57) } },
        { { pid (0, P::oscWave), 0.0f }, { pid (0, P::fltCutoff), 20000.0f }, { pid (0, P::fltKey), 0.0f }, { pid (0, P::ampSustain), 1.0f },
          { pid (0, P::sync), 17.0f } },
        [] (const Render& r, Checker& c)
        {
            c.expect (! r.hasNaN(), "sin NaN/Inf");
            // Con sync hay varios cruces por cero por periodo (r.frequency contaría armónicos): la altura se mide con la
            // autocorrelación en el periodo del maestro (La3 = 220 Hz), que debe ser casi 1 aunque el timbre cambie.
            {
                const auto* x = r.audio.getReadPointer (0);
                const int a0 = (int) (0.3 * r.sampleRate), n = (int) (0.5 * r.sampleRate), lag0 = (int) std::lround (r.sampleRate / 220.0);
                auto corr = [&] (int lag)
                {
                    double xy = 0.0, xx = 0.0, yy = 0.0;
                    for (int i = 0; i < n; ++i) { const double u = x[a0 + i], v = x[a0 + i + lag]; xy += u * v; xx += u * u; yy += v * v; }
                    return xy / std::sqrt (xx * yy + 1.0e-30);
                };
                double best = 0.0;
                for (int lag = lag0 - 2; lag <= lag0 + 2; ++lag)
                    best = juce::jmax (best, corr (lag));
                c.expect (best > 0.98, juce::String::fromUTF8 ("altura del maestro con sync: autocorrelación en 220 Hz = ") + juce::String (best, 3) + " (mín 0,98)");
            }
            c.expectNear (r.frequency (1.4, 2.0), 220.0, 0.6, "altura sin sync");
            const float withSync = db (r.rms (0.3, 0.9)), without = db (r.rms (1.4, 2.0));
            c.expect (std::abs (withSync - without) < 9.0f, juce::String::fromUTF8 ("nivel con sync ") + juce::String (withSync, 1) + " dB, sin sync " + juce::String (without, 1) + " dB (dif. < 9)");
        } });
}

std::vector<Scenario> buildScenarios()
{
    std::vector<Scenario> s;

    s.push_back ({ "nota_simple", "Una nota (Do4, v100), suelta y se apaga", 2.0,
        { { 0.1, on (60) }, { 1.1, off (60) } }, {},
        [] (const Render& r, Checker& c)
        {
            c.expect (r.voicesAt (0.5) == 1, "1 voz sonando con la tecla pulsada");
            c.expect (r.voicesAt (1.9) == 0, "0 voces tras el release");
            c.expectNear (r.frequency (0.4, 0.9), noteHz (60), 0.5, "frecuencia Do4");
        } });

    s.push_back ({ "velocidad_cero", juce::String::fromUTF8 ("Note On con velocidad 0 actúa como Note Off"), 1.5,
        { { 0.1, on (64) }, { 0.6, on (64, 0) } }, {},
        [] (const Render& r, Checker& c)
        {
            c.expect (r.voicesAt (0.4) == 1, "suena tras Note On");
            c.expect (r.voicesAt (1.4) == 0, "se apaga con Note On v0");
        } });

    s.push_back ({ "dinamica", "pp (v20) frente a ff (v127)", 2.4,
        { { 0.1, on (60, 20) }, { 0.9, off (60) }, { 1.3, on (60, 127) }, { 2.1, off (60) } }, {},
        [] (const Render& r, Checker& c)
        {
            const float pp = r.rms (0.5, 0.8), ff = r.rms (1.7, 2.0);
            const float diffDb = juce::Decibels::gainToDecibels (ff) - juce::Decibels::gainToDecibels (pp);
            c.expect (diffDb > 18.0f && diffDb < 30.0f, "ff suena " + juce::String (diffDb, 1) + juce::String::fromUTF8 (" dB más que pp (rango 18–30 dB)"));
        } });

    s.push_back ({ "pedal_acorde", "Acorde con pedal: se mantiene sin teclas y se apaga al soltar", 2.4,
        { { 0.05, cc (64, 127) }, { 0.1, on (60) }, { 0.1, on (64) }, { 0.1, on (67) }, { 0.1, on (71) },
          { 0.4, off (60) }, { 0.4, off (64) }, { 0.4, off (67) }, { 0.4, off (71) }, { 1.2, cc (64, 0) } }, {},
        [] (const Render& r, Checker& c)
        {
            c.expect (r.voicesAt (1.0) == 4, "4 voces sostenidas por el pedal sin teclas pulsadas");
            c.expect (r.voicesAt (2.3) == 0, "0 voces tras levantar el pedal");
        } });

    s.push_back ({ "medio_pedal", "Sin pedal vs medio pedal (64) vs pedal a fondo durante el release", 5.0,
        { { 0.1, on (60) }, { 0.6, off (60) },                                   // sin pedal
          { 1.5, cc (64, 64) }, { 1.6, on (60) }, { 2.1, off (60) },             // medio pedal
          { 2.5, cc (64, 127) },                                                 // a fondo: congela
          { 3.2, cc (64, 0) } }, {},
        [] (const Render& r, Checker& c)
        {
            const float sinPedal = r.rms (0.75, 0.85), medio = r.rms (2.25, 2.35);
            c.expect (medio > sinPedal * 2.0f, juce::String::fromUTF8 ("con medio pedal la nota se apaga más despacio (")
                         + juce::String (juce::Decibels::gainToDecibels (medio / juce::jmax (1e-9f, sinPedal)), 1) + juce::String::fromUTF8 (" dB más)"));
            const float a = r.rms (2.6, 2.8), b = r.rms (2.9, 3.1);
            c.expect (b > a * 0.9f, "pedal a fondo durante el release congela el nivel");
            c.expect (r.voicesAt (4.9) == 0, "se apaga al levantar el pedal");
        } });

    {
        Scenario st { "robo_40", "40 notas sin soltar (32 voces): robo con fundido + CC123", 3.2, {}, {}, {} };
        for (int i = 0; i < 40; ++i)
            st.events.push_back ({ 0.1 + i * 0.03, on (36 + i, 90) });
        st.events.push_back ({ 2.0, cc (123, 0) });
        st.check = [] (const Render& r, Checker& c)
        {
            c.expect (r.maxVoices() == 32, juce::String::fromUTF8 ("máximo 32 voces (") + juce::String (r.maxVoices()) + ")");
            c.expect (! r.hasNaN(), "sin NaN/Inf");
            const float d2 = r.maxSecondDifference();
            c.expect (d2 < 0.02f, juce::String::fromUTF8 ("sin clics al robar voces (2.ª diferencia máx. ") + juce::String (d2, 4) + " < 0.02)");
            c.expect (r.voicesAt (3.1) == 0, "CC123 (All Notes Off) apaga todo");
        };
        s.push_back (st);
    }

    s.push_back ({ "all_sound_off", "CC120 silencia en menos de 10 ms", 1.0,
        { { 0.1, on (60) }, { 0.1, on (64) }, { 0.1, on (67) }, { 0.5, cc (120, 0) } }, {},
        [] (const Render& r, Checker& c)
        {
            c.expect (r.voicesAt (0.4) == 3, "3 voces antes de CC120");
            c.expect (r.voicesAt (0.515) == 0, juce::String::fromUTF8 ("0 voces 15 ms después de CC120"));
            c.expect (r.rms (0.52, 0.9) < 1e-6f, "silencio total");
        } });

    s.push_back ({ "reset_controladores", "CC121 suelta el pedal (no quedan notas colgadas)", 2.0,
        { { 0.05, cc (64, 127) }, { 0.1, on (60) }, { 0.3, off (60) }, { 0.8, cc (121, 0) } }, {},
        [] (const Render& r, Checker& c)
        {
            c.expect (r.voicesAt (0.7) == 1, "sostenida por el pedal");
            c.expect (r.voicesAt (1.9) == 0, "CC121 libera el pedal");
        } });

    s.push_back ({ "redisparo", "Repetir la misma tecla con pedal reutiliza la voz", 1.5,
        { { 0.05, cc (64, 127) }, { 0.1, on (60) }, { 0.15, off (60) }, { 0.2, on (60) }, { 0.25, off (60) },
          { 0.3, on (60) }, { 0.35, off (60) }, { 0.4, on (60) }, { 0.45, off (60) }, { 1.0, cc (64, 0) } }, {},
        [] (const Render& r, Checker& c)
        {
            c.expect (r.maxVoices() == 1, "una sola voz para la misma tecla (" + juce::String (r.maxVoices()) + ")");
        } });

    s.push_back ({ "pitch_bend", "La4 con bend +2 st y vuelta al centro", 2.0,
        { { 0.1, on (69) }, { 0.5, bend (16383) }, { 1.2, bend (8192) }, { 1.9, off (69) } }, {},
        [] (const Render& r, Checker& c)
        {
            c.expectNear (r.frequency (0.2, 0.45), 440.0, 0.3, "sin bend");
            c.expectNear (r.frequency (0.7, 1.1), noteHz (71), 0.3, "bend +2 st");
            c.expectNear (r.frequency (1.4, 1.8), 440.0, 0.3, "bend centrado");
        } });

    s.push_back ({ "mono_legato_glide", juce::String::fromUTF8 ("Mono + glide 100 ms (Legato): Do4 → Do5 ligado y vuelta"), 2.8,
        { { 0.1, on (60) }, { 0.6, on (72) }, { 1.2, off (72) }, { 2.0, off (60) } },
        { { ParamIDs::voiceMode, 1.0f }, { ParamIDs::glideTime, 100.0f }, { ParamIDs::glideMode, 1.0f } },
        [] (const Render& r, Checker& c)
        {
            c.expect (r.maxVoices() == 1, "modo Mono usa una sola voz");
            const double mid = r.frequency (0.62, 0.68);
            c.expect (mid > noteHz (60) * 1.05 && mid < noteHz (72) * 0.97, juce::String::fromUTF8 ("a mitad del glide la frecuencia está entre ambas notas (")
                         + juce::String (mid, 1) + " Hz)");
            c.expectNear (r.frequency (0.85, 1.15), noteHz (72), 0.5, "llega a Do5");
            c.expectNear (r.frequency (1.5, 1.9), noteHz (60), 0.5, juce::String::fromUTF8 ("vuelve a Do4 al soltar (prioridad a la última)"));
            c.expect (r.voicesAt (2.7) == 0, juce::String::fromUTF8 ("se apaga al soltar la última tecla"));
        } });

    s.push_back ({ "mono_sin_ligar", "Mono + glide Legato sin ligar: no hay deslizamiento", 1.6,
        { { 0.1, on (60) }, { 0.5, off (60) }, { 0.7, on (64) }, { 1.4, off (64) } },
        { { ParamIDs::voiceMode, 1.0f }, { ParamIDs::glideTime, 300.0f }, { ParamIDs::glideMode, 1.0f } },
        [] (const Render& r, Checker& c)
        {
            c.expectNear (r.frequency (0.72, 0.82), noteHz (64), 0.5, "Mi4 directo, sin glide");
        } });

    addFase2Scenarios (s);
    addFase3Scenarios (s);
    addFase4Scenarios (s);
    addFase5Scenarios (s);
    addFase6Scenarios (s);
    addFase7Scenarios (s);
    addFase9Scenarios (s);
    addFase11Scenarios (s);
    addFase11bScenarios (s);
    addFase12Scenarios (s);
    return s;
}
}


// =====================================================================================
//  Fase 8: librería de fábrica (synths 80s) con control de calidad automático (PLAN §4).
//  Cada preset se escribe en <carpeta>/<Categoría>/<Nombre>.zpreset, con el volumen ajustado
//  a −18 LUFS (acorde Do-Mi-Sol, v100) y un informe CONTROL_CALIDAD.md.
//  Convención en toda la librería: Macro 1 = Brillo (Cutoff), Macro 2 = Color (PWM de la
//  capa cuadrada); la rueda añade vibrato (o más movimiento del LFO en los pads).
// =====================================================================================
struct LibraryPreset
{
    juce::String category, name, description;
    ParamMap params;
    float headroomCut = 0.0f;   // dB que se bajó por margen (pianos)
};

namespace lib
{
    namespace P = ParamIDs::P;
    struct Osc { int wave = 0; float pw = 0.5f; int unison = 1; float detune = 10.0f; float spread = 0.5f; int tune = 0; float fine = 0.0f; float level = 0.0f; float pan = 0.0f; };
    struct Flt { int type = 0; float cutoff = 8000.0f, res = 0.1f, env = 0.0f, key = 0.5f, vel = 0.0f, a = 5.0f, d = 600.0f, s = 0.0f, r = 400.0f; };
    struct Amp { float a = 2.0f, d = 800.0f, s = 0.8f, r = 350.0f, vel = 0.5f; };
    struct Lfo { int wave = 0; float rate = 5.0f, depth = 0.0f; int dest = 0; float delay = 0.0f, wheel = 0.3f; };

    void partial (ParamMap& m, int n, Osc o, Flt f, Amp a, Lfo l)
    {
        auto id = [n] (const char* s) { return ParamIDs::partial (n, s); };
        m.insert (m.end(), {
            { id (P::active), 1 }, { id (P::mode), 0 }, { id (P::level), o.level }, { id (P::pan), o.pan },
            { id (P::tune), (float) o.tune }, { id (P::fine), o.fine },
            { id (P::oscWave), (float) o.wave }, { id (P::pulseWidth), o.pw }, { id (P::unison), (float) o.unison },
            { id (P::detune), o.detune }, { id (P::spread), o.spread },
            { id (P::fltType), (float) f.type }, { id (P::fltCutoff), f.cutoff }, { id (P::fltRes), f.res }, { id (P::fltEnv), f.env },
            { id (P::fltKey), f.key }, { id (P::fltVel), f.vel },
            { id (P::fltAttack), f.a }, { id (P::fltDecay), f.d }, { id (P::fltSustain), f.s }, { id (P::fltRelease), f.r },
            { id (P::ampAttack), a.a }, { id (P::ampDecay), a.d }, { id (P::ampSustain), a.s }, { id (P::ampRelease), a.r }, { id (P::ampVel), a.vel },
            { id (P::lfoWave), (float) l.wave }, { id (P::lfoRate), l.rate }, { id (P::lfoDepth), l.depth }, { id (P::lfoDest), (float) l.dest },
            { id (P::lfoDelay), l.delay }, { id (P::lfoWheel), l.wheel } });
    }

    // Macros comunes: Macro 1 → Cutoff (+2 octavas), Macro 2 → Color (PWM, o Timbre en FM y String).
    void macros (ParamMap& m, ModDest colour = ModDest::PWM, float timbreAmount = 0.6f, bool malletMacros = false, float darkAmount = -0.5f)
    {
        namespace M = ParamIDs::M;
        if (malletMacros)
        {
            // Percusión afinada: el brillo es la baqueta/los modos altos (Timbre); el color, el filtro hacia oscuro.
            m.insert (m.end(), {
                { ParamIDs::modSlot (0, M::source), (float) ModSource::Macro1 }, { ParamIDs::modSlot (0, M::destination), (float) ModDest::Timbre },
                { ParamIDs::modSlot (0, M::amount), 1.0f },
                { ParamIDs::modSlot (1, M::source), (float) ModSource::Macro2 }, { ParamIDs::modSlot (1, M::destination), (float) ModDest::Cutoff },
                { ParamIDs::modSlot (1, M::amount), darkAmount } });
            return;
        }
        m.insert (m.end(), {
            { ParamIDs::modSlot (0, M::source), (float) ModSource::Macro1 }, { ParamIDs::modSlot (0, M::destination), (float) ModDest::Cutoff },
            { ParamIDs::modSlot (0, M::amount), 0.5f },
            { ParamIDs::modSlot (1, M::source), (float) ModSource::Macro2 }, { ParamIDs::modSlot (1, M::destination), (float) colour },
            { ParamIDs::modSlot (1, M::amount), colour == ModDest::PWM ? 0.8f : timbreAmount } });
    }

    struct Fx { bool chorus = false; int chorusMode = 0; float chorusMix = 0.4f;
                bool delay = false; float delayMs = 375.0f, delayFb = 0.3f, delayMix = 0.18f;
                bool reverb = true; float size = 0.5f, decay = 2.0f, tone = 0.55f, revMix = 0.15f; };
    void effects (ParamMap& m, Fx f)
    {
        m.insert (m.end(), {
            { ParamIDs::chorusOn, f.chorus ? 1.0f : 0.0f }, { ParamIDs::chorusMode, (float) f.chorusMode }, { ParamIDs::chorusMix, f.chorusMix },
            { ParamIDs::delayOn, f.delay ? 1.0f : 0.0f }, { ParamIDs::delayTime, f.delayMs }, { ParamIDs::delayFeedback, f.delayFb }, { ParamIDs::delayMix, f.delayMix },
            { ParamIDs::reverbOn, f.reverb ? 1.0f : 0.0f }, { ParamIDs::reverbSize, f.size }, { ParamIDs::reverbDecay, f.decay },
            { ParamIDs::reverbTone, f.tone }, { ParamIDs::reverbMix, f.revMix } });
    }

    // Leslie (Fase 11b). Speed: 0 Slow · 1 Fast · 2 Wheel.
    struct Les { bool on = false; int speed = 2; float drive = 0.2f, mix = 1.0f; };
    void leslie (ParamMap& m, Les l)
    {
        m.insert (m.end(), { { ParamIDs::leslieOn, l.on ? 1.0f : 0.0f }, { ParamIDs::leslieSpeed, (float) l.speed },
                             { ParamIDs::leslieDrive, l.drive }, { ParamIDs::leslieMix, l.mix } });
    }
}

std::vector<LibraryPreset> buildSynth80sLibrary()
{
    using namespace lib;
    std::vector<LibraryPreset> out;
    // style: 0 = convención normal (Macro 2 = PWM, o Timbre en FM/String);
    //        1 = FM: Macro 1 = Timbre (índice de modulación), Macro 2 = filtro hacia oscuro (como en los pianos FM);
    //        2 = sin capa de pulso (solo sierras): Macro 2 = filtro hacia oscuro, porque el PWM no tendría efecto.
    // macro1: cuánto abre el Cutoff el Macro 1 (los presets que ya salen muy abiertos necesitan más recorrido).
    auto add = [&out] (const char* cat, const char* name, const char* desc, ParamMap m, ModDest colour = ModDest::PWM, float timbreAmount = 0.6f,
                       int style = 0, float macro1 = 0.5f)
    {
        // Órgano: su energía está en graves y medios, así que Macro 2 cierra el filtro hasta 4 octavas.
        const bool organCat = juce::String (cat) == "Organ";
        macros (m, colour, timbreAmount, juce::String (cat) == "Mallet" || organCat, organCat ? -1.0f : -0.5f);
        auto setSlot = [&m] (int slot, const char* field, float v)
        {
            for (auto& [id, value] : m)
                if (id == ParamIDs::modSlot (slot, field)) value = v;
        };
        if (style == 1)
        {
            setSlot (0, ParamIDs::M::destination, (float) ModDest::Timbre);  setSlot (0, ParamIDs::M::amount, 0.5f);
            setSlot (1, ParamIDs::M::destination, (float) ModDest::Cutoff);  setSlot (1, ParamIDs::M::amount, -1.0f);
        }
        else if (style == 2)
        {
            setSlot (1, ParamIDs::M::destination, (float) ModDest::Cutoff);  setSlot (1, ParamIDs::M::amount, -0.5f);
        }
        if (style != 1 && macro1 != 0.5f)   // (Mallet y Organ conservan su Macro 1 de Timbre)
            setSlot (0, ParamIDs::M::amount, macro1);
        out.push_back ({ cat, name, juce::String::fromUTF8 (desc), std::move (m) });
    };

    // ---------------- BRASS ----------------
    {
        ParamMap m;
        partial (m, 0, { 0, 0.5f, 2, 9.0f, 0.6f, 0, 0.0f, 0.0f, -0.15f },
                       { 0, 750.0f, 0.12f, 0.5f, 0.6f, 0.35f, 70.0f, 650.0f, 0.42f, 300.0f },
                       { 25.0f, 450.0f, 0.85f, 280.0f, 0.55f }, { 0, 5.2f, 0.0f, 0, 0.0f, 0.3f });
        partial (m, 1, { 1, 0.38f, 1, 0.0f, 0.5f, 0, 7.0f, -4.0f, 0.15f },
                       { 0, 850.0f, 0.12f, 0.5f, 0.6f, 0.35f, 70.0f, 650.0f, 0.42f, 300.0f },
                       { 25.0f, 450.0f, 0.85f, 280.0f, 0.55f }, { 0, 5.2f, 0.0f, 0, 0.0f, 0.3f });
        effects (m, { true, 0, 0.22f, false, 375, 0.3f, 0.18f, true, 0.55f, 2.0f, 0.5f, 0.14f });
        add ("Brass", "Synth Brass", "Metales polifónicos: el filtro se abre con un ataque suave y más con la velocidad.", m);
    }
    {
        ParamMap m;
        partial (m, 0, { 0, 0.5f, 3, 13.0f, 0.7f, 0, 0.0f, 0.0f, 0.0f },
                       { 0, 480.0f, 0.18f, 0.65f, 0.5f, 0.45f, 4.0f, 300.0f, 0.22f, 220.0f },
                       { 2.0f, 500.0f, 0.55f, 200.0f, 0.6f }, { 0, 5.5f, 0.0f, 0, 0.0f, 0.3f });
        partial (m, 1, { 1, 0.4f, 1, 0.0f, 0.5f, -12, 0.0f, -13.0f, 0.0f },
                       { 0, 480.0f, 0.18f, 0.65f, 0.5f, 0.45f, 4.0f, 300.0f, 0.22f, 220.0f },
                       { 2.0f, 500.0f, 0.55f, 200.0f, 0.6f }, { 0, 5.5f, 0.0f, 0, 0.0f, 0.3f });
        effects (m, { false, 0, 0.3f, false, 375, 0.3f, 0.18f, true, 0.45f, 1.6f, 0.5f, 0.12f });
        add ("Brass", "Brass Stab", "Golpe de metales corto y brillante, con octava grave cuadrada.", m);
    }

    // ---------------- PAD ----------------
    {
        ParamMap m;
        partial (m, 0, { 0, 0.5f, 5, 17.0f, 0.9f, 0, 0.0f, 0.0f, 0.0f },
                       { 0, 1700.0f, 0.1f, 0.22f, 0.4f, 0.1f, 900.0f, 2500.0f, 0.7f, 2000.0f },
                       { 650.0f, 1500.0f, 0.92f, 2300.0f, 0.35f }, { 1, 0.25f, 0.22f, 1, 0.0f, 0.3f });
        partial (m, 1, { 1, 0.5f, 3, 9.0f, 0.8f, 12, 0.0f, -10.0f, 0.0f },
                       { 0, 2400.0f, 0.1f, 0.15f, 0.4f, 0.1f, 900.0f, 2500.0f, 0.7f, 2000.0f },
                       { 800.0f, 1500.0f, 0.9f, 2300.0f, 0.35f }, { 0, 0.7f, 0.45f, 2, 0.0f, 0.3f });
        effects (m, { true, 2, 0.5f, false, 375, 0.3f, 0.18f, true, 0.8f, 4.5f, 0.5f, 0.3f });
        add ("Pad", "Lush Pad", "Pad ancho de sierras desafinadas con una octava cuadrada que respira (PWM).", m);
    }
    {
        ParamMap m;
        partial (m, 0, { 1, 0.42f, 3, 9.0f, 0.75f, 0, 0.0f, 0.0f, 0.0f },
                       { 0, 2000.0f, 0.15f, 0.15f, 0.3f, 0.1f, 400.0f, 2000.0f, 0.6f, 1500.0f },
                       { 380.0f, 1000.0f, 0.9f, 1500.0f, 0.4f }, { 0, 0.8f, 0.35f, 2, 0.0f, 0.3f });
        partial (m, 1, { 0, 0.5f, 2, 7.0f, 0.6f, 0, 0.0f, -13.0f, 0.0f },
                       { 0, 1500.0f, 0.1f, 0.1f, 0.3f, 0.1f, 400.0f, 2000.0f, 0.6f, 1500.0f },
                       { 380.0f, 1000.0f, 0.9f, 1500.0f, 0.4f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.2f });
        effects (m, { true, 1, 0.45f, false, 375, 0.3f, 0.18f, true, 0.65f, 3.0f, 0.5f, 0.24f });
        add ("Pad", "Warm PWM Pad", "Pad cálido de pulso que se mueve solo, con sierra una octava abajo.", m);
    }

    // ---------------- LEAD ----------------
    {
        ParamMap m;
        partial (m, 0, { 0, 0.5f, 2, 6.0f, 0.3f, 0, 0.0f, 0.0f, 0.0f },
                       { 0, 1500.0f, 0.3f, 0.35f, 0.6f, 0.25f, 2.0f, 400.0f, 0.5f, 250.0f },
                       { 3.0f, 300.0f, 1.0f, 180.0f, 0.4f }, { 0, 5.6f, 0.1f, 0, 450.0f, 0.35f });
        partial (m, 1, { 1, 0.25f, 1, 0.0f, 0.5f, 12, 3.0f, -6.0f, 0.0f },
                       { 0, 1500.0f, 0.3f, 0.35f, 0.6f, 0.25f, 2.0f, 400.0f, 0.5f, 250.0f },
                       { 3.0f, 300.0f, 1.0f, 180.0f, 0.4f }, { 0, 5.6f, 0.1f, 0, 450.0f, 0.35f });
        m.insert (m.end(), { { ParamIDs::voiceMode, 1 }, { ParamIDs::glideTime, 60.0f }, { ParamIDs::glideMode, 1 } });
        effects (m, { false, 0, 0.3f, true, 375, 0.3f, 0.16f, true, 0.45f, 1.8f, 0.55f, 0.13f });
        add ("Lead", "Bright Lead", "Solista monofónico brillante con glide en legato, vibrato retardado y eco.", m);
    }

    // ---------------- POLY ----------------
    {
        ParamMap m;
        partial (m, 0, { 0, 0.5f, 2, 8.0f, 0.6f, 0, 0.0f, 0.0f, -0.1f },
                       { 0, 1150.0f, 0.2f, 0.45f, 0.6f, 0.4f, 2.0f, 700.0f, 0.35f, 350.0f },
                       { 2.0f, 900.0f, 0.7f, 350.0f, 0.55f }, { 0, 5.2f, 0.0f, 0, 0.0f, 0.3f });
        partial (m, 1, { 1, 0.45f, 1, 0.0f, 0.5f, 0, -6.0f, -4.0f, 0.1f },
                       { 0, 1150.0f, 0.2f, 0.45f, 0.6f, 0.4f, 2.0f, 700.0f, 0.35f, 350.0f },
                       { 2.0f, 900.0f, 0.7f, 350.0f, 0.55f }, { 0, 5.2f, 0.0f, 0, 0.0f, 0.3f });
        effects (m, { true, 0, 0.4f, false, 375, 0.3f, 0.18f, true, 0.5f, 1.8f, 0.55f, 0.14f });
        add ("Poly", "Poly Synth", "Polisintetizador clásico (sierra + pulso) con ataque de filtro según la fuerza.", m);
    }
    {
        ParamMap m;
        partial (m, 0, { 0, 0.5f, 3, 12.0f, 0.8f, 0, 0.0f, 0.0f, 0.0f },
                       { 0, 1800.0f, 0.1f, 0.35f, 0.5f, 0.25f, 2.0f, 300.0f, 0.6f, 300.0f },
                       { 2.0f, 600.0f, 0.9f, 300.0f, 0.5f }, { 0, 5.2f, 0.0f, 0, 0.0f, 0.3f });
        partial (m, 1, { 1, 0.5f, 1, 0.0f, 0.5f, 12, 0.0f, -10.0f, 0.0f },
                       { 0, 1800.0f, 0.1f, 0.35f, 0.5f, 0.25f, 2.0f, 300.0f, 0.6f, 300.0f },
                       { 2.0f, 600.0f, 0.9f, 300.0f, 0.5f }, { 0, 5.2f, 0.0f, 0, 0.0f, 0.3f });
        effects (m, { true, 2, 0.4f, false, 375, 0.3f, 0.18f, true, 0.45f, 1.5f, 0.6f, 0.12f });
        add ("Poly", "Bright Poly", "Acordes de sierra brillantes y abiertos, con chorus doble: para riffs.", m);
    }

    {
        // Acompañamiento analógico de acordes (estilo Prophet-5): sierra doble + pulso con PWM lento, filtro que entra y se cierra.
        ParamMap m;
        partial (m, 0, { 0, 0.5f, 2, 6.0f, 0.8f, 0, 0.0f, 0.0f, -0.1f },
                       { 0, 1300.0f, 0.2f, 0.5f, 0.6f, 0.4f, 2.0f, 450.0f, 0.3f, 250.0f },
                       { 2.0f, 700.0f, 0.6f, 250.0f, 0.55f }, { 2, 0.6f, 0.0f, 2, 0.0f, 0.3f });
        partial (m, 1, { 1, 0.5f, 1, 0.0f, 0.5f, 0, -5.0f, -3.0f, 0.1f },
                       { 0, 1300.0f, 0.2f, 0.5f, 0.6f, 0.4f, 2.0f, 450.0f, 0.3f, 250.0f },
                       { 2.0f, 700.0f, 0.6f, 250.0f, 0.55f }, { 0, 0.6f, 0.35f, 2, 0.0f, 0.3f });
        effects (m, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.4f, 1.4f, 0.55f, 0.18f });
        add ("Poly", "Synth Comp", "Acompañamiento analógico de acordes estilo Prophet-5: sierra doble y pulso con PWM lento, filtro que entra con la fuerza y se cierra; seco y con cuerpo.", m);
    }

    // ---------------- Estilo Moog y mezclas de motores (D-081) ----------------
    {
        auto mono = [] (ParamMap& m, float glideMs) { m.insert (m.end(), { { ParamIDs::voiceMode, 1 }, { ParamIDs::glideTime, glideMs }, { ParamIDs::glideMode, 1 } }); };
        const Lfo noLfo { 0, 5.0f, 0.0f, 0, 0.0f, 0.1f };
        const Fx dry { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, false, 0.5f, 2.0f, 0.5f, 0.15f };

        {   // Funk Bass: filtro que ladra, mucha fuerza = más apertura
            ParamMap m;
            const Flt f { 0, 420.0f, 0.42f, 0.8f, 0.45f, 0.6f, 1.0f, 170.0f, 0.12f, 90.0f };
            const Amp a { 1.0f, 380.0f, 0.8f, 70.0f, 0.55f };
            partial (m, 0, { 0, 0.5f, 1, 0.0f, 0.5f, 0, 0.0f, -5.0f, 0.0f }, f, a, noLfo);
            partial (m, 1, { 1, 0.5f, 1, 0.0f, 0.5f, -12, 0.0f, -5.0f, 0.0f }, f, a, noLfo);
            partial (m, 2, { 0, 0.5f, 1, 0.0f, 0.5f, 0, 6.0f, -10.0f, 0.0f }, f, a, noLfo);
            mono (m, 0.0f); effects (m, dry);
            add ("Bass", "Funk Bass", "Bajo monofónico de funk: sierra, cuadrada una octava abajo y sierra desafinada con filtro resonante que ladra al atacar; cuanto más fuerte, más abre.", m);
        }
        {   // Taurus Bass: graves de pedal, largos y cerrados
            ParamMap m;
            const Flt f { 0, 300.0f, 0.2f, 0.3f, 0.3f, 0.4f, 4.0f, 700.0f, 0.55f, 400.0f };
            const Amp a { 6.0f, 1400.0f, 0.9f, 700.0f, 0.4f };
            partial (m, 0, { 0, 0.5f, 1, 0.0f, 0.5f, -12, 0.0f, -4.0f, 0.0f }, f, a, noLfo);
            partial (m, 1, { 0, 0.5f, 1, 0.0f, 0.5f, 0, 6.0f, -9.0f, 0.0f }, f, a, noLfo);
            partial (m, 2, { 3, 0.5f, 1, 0.0f, 0.5f, -24, 0.0f, -6.0f, 0.0f }, f, a, noLfo);
            mono (m, 0.0f); effects (m, dry);
            add ("Bass", "Taurus Bass", "Bajo de pedal: sierra una octava abajo, sierra desafinada y un seno dos octavas abajo, con el filtro cerrado, ataque suave y release largo.", m, ModDest::PWM, 0.6f, 2);
        }
        {   // Moog Brass: metal con el filtro que se abre despacio
            ParamMap m;
            const Flt f { 0, 500.0f, 0.18f, 0.7f, 0.5f, 0.35f, 130.0f, 700.0f, 0.55f, 250.0f };
            const Amp a { 45.0f, 600.0f, 0.95f, 220.0f, 0.5f };
            const Lfo vib { 0, 5.2f, 0.0f, 0, 300.0f, 0.35f };
            partial (m, 0, { 0, 0.5f, 2, 8.0f, 0.5f, 0, 0.0f, -4.0f, 0.0f }, f, a, vib);
            partial (m, 1, { 0, 0.5f, 1, 0.0f, 0.5f, 0, -7.0f, -6.0f, 0.0f }, f, a, vib);
            partial (m, 2, { 1, 0.42f, 1, 0.0f, 0.5f, -12, 0.0f, -9.0f, 0.0f }, f, a, vib);
            effects (m, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.35f, 1.3f, 0.5f, 0.12f });
            add ("Poly", "Moog Brass", "Metal analógico polifónico: dos sierras y una cuadrada grave con el filtro que se abre despacio al atacar y se cierra; vibrato con la rueda.", m, ModDest::PWM, 0.6f, 0, 1.0f);
        }
        {   // Fat Solo Lead: tres osciladores, glide largo
            ParamMap m;
            const Flt f { 0, 1500.0f, 0.28f, 0.35f, 0.8f, 0.35f, 4.0f, 450.0f, 0.6f, 150.0f };
            const Amp a { 4.0f, 500.0f, 1.0f, 170.0f, 0.45f };
            const Lfo vib { 0, 5.2f, 0.0f, 0, 260.0f, 0.6f };
            partial (m, 0, { 0, 0.5f, 3, 10.0f, 0.7f, 0, 0.0f, -6.0f, 0.0f }, f, a, vib);
            partial (m, 1, { 1, 0.45f, 1, 0.0f, 0.5f, 0, 8.0f, -6.0f, 0.0f }, f, a, vib);
            partial (m, 2, { 0, 0.5f, 1, 0.0f, 0.5f, -12, 0.0f, -5.0f, 0.0f }, f, a, vib);
            mono (m, 90.0f);
            effects (m, { false, 0, 0.3f, true, 375.0f, 0.3f, 0.15f, true, 0.5f, 1.6f, 0.55f, 0.12f });
            add ("Lead", "Fat Solo Lead", "Solista gordo de tres osciladores (sierra triple, pulso y sierra grave) con glide largo en legato, eco y vibrato con la rueda.", m, ModDest::PWM, 0.6f, 0, 1.0f);
        }
        {   // Moog Pluck: golpe de filtro resonante, sin sostenido
            ParamMap m;
            const Flt f { 0, 320.0f, 0.3f, 0.8f, 0.6f, 0.5f, 1.0f, 380.0f, 0.1f, 160.0f };
            const Amp a { 1.0f, 700.0f, 0.12f, 180.0f, 0.6f };
            partial (m, 0, { 0, 0.5f, 1, 0.0f, 0.5f, 0, 0.0f, -4.0f, 0.0f }, f, a, noLfo);
            partial (m, 1, { 1, 0.4f, 1, 0.0f, 0.5f, 0, 6.0f, -5.0f, 0.0f }, f, a, noLfo);
            effects (m, { false, 0, 0.3f, true, 375.0f, 0.3f, 0.16f, true, 0.4f, 1.2f, 0.5f, 0.12f });
            add ("Pluck", "Moog Pluck", "Pluck de dos osciladores: el filtro resonante se abre de golpe y se cierra en medio segundo, con una cola breve; con eco.", m);
        }
        {   // Moog Flute: triangular con vibrato retardado
            ParamMap m;
            const Flt f { 1, 1500.0f, 0.08f, 0.25f, 0.6f, 0.2f, 60.0f, 300.0f, 0.6f, 180.0f };
            const Amp a { 70.0f, 300.0f, 0.9f, 180.0f, 0.4f };
            const Lfo vib { 0, 5.0f, 0.1f, 0, 500.0f, 0.4f };
            partial (m, 0, { 2, 0.5f, 1, 0.0f, 0.5f, 0, 0.0f, -3.0f, 0.0f }, f, a, vib);
            partial (m, 1, { 3, 0.5f, 1, 0.0f, 0.5f, 12, 0.0f, -14.0f, 0.0f }, f, a, vib);
            mono (m, 25.0f);
            effects (m, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.55f, 2.0f, 0.55f, 0.2f });
            add ("Lead", "Moog Flute", "Flauta analógica: triangular con un seno una octava arriba, ataque lento y vibrato que entra tarde; monofónica con glide corto.", m, ModDest::PWM, 0.6f, 2, 1.0f);
        }
        {   // Piano Bloom: martillo de piano que florece en un pad (se toca con la fuerza)
            ParamMap m;
            auto id = [] (int n, const char* x) { return ParamIDs::partial (n, x); };
            m.insert (m.end(), { { id (0, P::active), 1 }, { id (0, P::mode), 1 }, { id (0, P::level), -2.0f },
                                 { id (0, P::pnHard), 0.5f }, { id (0, P::pnDecay), 1.0f }, { id (0, P::pnDetune), 1.3f }, { id (0, P::pnInharm), 1.0f },
                                 { id (0, P::pnThump), 0.35f }, { id (0, P::pnBody), 0.45f }, { id (0, P::pnWidth), 0.45f },
                                 { id (0, P::fltType), 0 }, { id (0, P::fltCutoff), 20000.0f }, { id (0, P::fltRes), 0.0f }, { id (0, P::fltKey), 0.0f },
                                 { id (0, P::fltEnv), 0.0f }, { id (0, P::ampAttack), 1.0f }, { id (0, P::ampRelease), 300.0f }, { id (0, P::ampVel), 1.0f },
                                 { id (0, P::lfoDepth), 0.0f }, { id (0, P::lfoWheel), 0.0f } });
            partial (m, 1, { 0, 0.5f, 3, 14.0f, 0.85f, 0, 0.0f, -20.0f, 0.0f },
                           { 0, 1400.0f, 0.12f, 0.2f, 0.5f, 0.1f, 40.0f, 900.0f, 0.6f, 800.0f },
                           { 450.0f, 1500.0f, 0.85f, 1200.0f, 0.15f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.2f });
            m.insert (m.end(), { { id (2, P::active), 1 }, { id (2, P::mode), 5 }, { id (2, P::level), -16.0f },
                                 { id (2, P::mdType), 2 }, { id (2, P::mdHard), 0.8f }, { id (2, P::mdDecay), 0.6f }, { id (2, P::mdDamp), 0.4f },
                                 { id (2, P::mdPos), 0.4f }, { id (2, P::mdMotRate), 5.0f }, { id (2, P::mdMotDepth), 0.0f },
                                 { id (2, P::fltType), 1 }, { id (2, P::fltCutoff), 7000.0f }, { id (2, P::fltRes), 0.05f }, { id (2, P::fltKey), 0.5f },
                                 { id (2, P::fltEnv), 0.0f }, { id (2, P::ampAttack), 1.0f }, { id (2, P::ampRelease), 400.0f }, { id (2, P::ampVel), 0.9f },
                                 { id (2, P::lfoDepth), 0.0f }, { id (2, P::lfoWheel), 0.0f } });
            effects (m, { true, 1, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.65f, 2.6f, 0.5f, 0.2f });
            add ("Poly", "Piano Bloom", "Piano, pad y cristal en una nota: tocado suave se oye el colchón de sierras; tocado fuerte entra el martillo del piano y un destello de campana.", m, ModDest::PWM, 0.6f, 2);
        }
        {   // Wood Organ: órgano hueco con golpe de marimba al atacar
            ParamMap m;
            auto id = [] (int n, const char* x) { return ParamIDs::partial (n, x); };
            m.insert (m.end(), { { id (0, P::active), 1 }, { id (0, P::mode), 6 }, { id (0, P::level), 0.0f },
                                 { id (0, P::ogPerc), 0 }, { id (0, P::ogPercFast), 1.0f }, { id (0, P::ogClick), 0.3f }, { id (0, P::ogVib), 0 },
                                 { id (0, P::fltType), 1 }, { id (0, P::fltCutoff), 9000.0f }, { id (0, P::fltRes), 0.0f }, { id (0, P::fltKey), 0.0f },
                                 { id (0, P::fltEnv), 0.0f }, { id (0, P::ampAttack), 3.0f }, { id (0, P::ampDecay), 10.0f }, { id (0, P::ampSustain), 1.0f },
                                 { id (0, P::ampRelease), 60.0f }, { id (0, P::ampVel), 0.0f }, { id (0, P::lfoDepth), 0.0f }, { id (0, P::lfoWheel), 0.0f } });
            const char* reg = "008060400";
            for (int d = 0; d < 9; ++d)
                m.push_back ({ ParamIDs::partial (0, P::ogDrawbar (d)), (float) (reg[d] - '0') });
            m.insert (m.end(), { { id (1, P::active), 1 }, { id (1, P::mode), 5 }, { id (1, P::level), -8.0f },
                                 { id (1, P::mdType), 1 }, { id (1, P::mdHard), 0.65f }, { id (1, P::mdDecay), 0.35f }, { id (1, P::mdDamp), 0.5f },
                                 { id (1, P::mdPos), 0.4f }, { id (1, P::mdMotRate), 5.0f }, { id (1, P::mdMotDepth), 0.0f },
                                 { id (1, P::fltType), 1 }, { id (1, P::fltCutoff), 5000.0f }, { id (1, P::fltRes), 0.05f }, { id (1, P::fltKey), 0.5f },
                                 { id (1, P::fltEnv), 0.0f }, { id (1, P::ampAttack), 1.0f }, { id (1, P::ampRelease), 200.0f }, { id (1, P::ampVel), 0.5f },
                                 { id (1, P::lfoDepth), 0.0f }, { id (1, P::lfoWheel), 0.0f } });
            leslie (m, { false, 2, 0.2f, 1.0f });
            effects (m, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.4f, 1.3f, 0.5f, 0.12f });
            add ("Organ", "Wood Organ", "Órgano hueco con un golpe de marimba al atacar: cada nota arranca con un transitorio de madera y sigue como órgano, sin Leslie.", m, ModDest::Timbre, 1.0f);
        }
    }

    // ---------------- STRINGS ----------------
    {
        ParamMap m;
        partial (m, 0, { 0, 0.5f, 4, 14.0f, 0.9f, 0, 0.0f, 0.0f, 0.0f },
                       { 1, 3200.0f, 0.05f, 0.0f, 0.5f, 0.1f, 5.0f, 600.0f, 0.0f, 400.0f },
                       { 320.0f, 1000.0f, 0.9f, 900.0f, 0.3f }, { 0, 5.0f, 0.05f, 0, 600.0f, 0.25f });
        partial (m, 1, { 1, 0.3f, 2, 8.0f, 0.8f, 12, 0.0f, -11.0f, 0.0f },
                       { 1, 4500.0f, 0.05f, 0.0f, 0.5f, 0.1f, 5.0f, 600.0f, 0.0f, 400.0f },
                       { 350.0f, 1000.0f, 0.9f, 900.0f, 0.3f }, { 0, 5.0f, 0.05f, 0, 600.0f, 0.25f });
        effects (m, { true, 2, 0.6f, false, 375, 0.3f, 0.18f, true, 0.7f, 3.0f, 0.5f, 0.25f });
        add ("Strings", "80s Strings", "Cuerdas de sintetizador con ensemble (chorus doble) y octava brillante.", m);
    }

    // ---------------- BASS (Fase 9) ----------------
    {
        ParamMap m;
        partial (m, 0, { 0, 0.5f, 1, 0.0f, 0.5f, 0, 0.0f, 0.0f, 0.0f },
                       { 0, 280.0f, 0.35f, 0.55f, 0.5f, 0.4f, 1.0f, 260.0f, 0.12f, 150.0f },
                       { 1.0f, 700.0f, 0.8f, 120.0f, 0.6f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.15f });
        partial (m, 1, { 1, 0.5f, 1, 0.0f, 0.5f, -12, 0.0f, -6.0f, 0.0f },
                       { 0, 400.0f, 0.1f, 0.3f, 0.5f, 0.2f, 1.0f, 260.0f, 0.2f, 150.0f },
                       { 1.0f, 700.0f, 0.8f, 120.0f, 0.6f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.15f });
        effects (m, { false, 0, 0.3f, false, 375, 0.3f, 0.18f, false, 0.3f, 1.0f, 0.5f, 0.05f });
        add ("Bass", "80s Synth Bass", "Bajo analógico: sierra resonante con golpe de filtro y cuadrada una octava abajo.", m);
    }
    {
        // Bajo FM: portadora 1:1 + modulador corto (el "slap") con algo de feedback.
        ParamMap m;
        auto p1 = [] (const juce::String& s) { return ParamIDs::partial (0, s); };
        namespace FM = ParamIDs::P::FM;
        auto op = [&m, &p1] (int n, float ratio, float level, float vel, float a, float d, float s, float r)
        {
            m.insert (m.end(), { { p1 (P::fmOp (n, FM::ratio)), ratio }, { p1 (P::fmOp (n, FM::level)), level }, { p1 (P::fmOp (n, FM::vel)), vel },
                                 { p1 (P::fmOp (n, FM::attack)), a }, { p1 (P::fmOp (n, FM::decay)), d }, { p1 (P::fmOp (n, FM::sustain)), s },
                                 { p1 (P::fmOp (n, FM::release)), r } });
        };
        m.insert (m.end(), { { p1 (P::active), 1 }, { p1 (P::mode), 2 }, { p1 (P::level), 0.0f },
                             { p1 (P::fmAlg), 1 }, { p1 (P::fmFb), 0.3f }, { p1 (P::fmKey), 0.5f },
                             { p1 (P::fltType), 0 }, { p1 (P::fltCutoff), 800.0f }, { p1 (P::fltRes), 0.05f }, { p1 (P::fltKey), 0.6f },
                             { p1 (P::fltEnv), 0.0f }, { p1 (P::lfoWheel), 0.15f } });
        op (0, 1.0f, 0.9f, 0.2f, 1, 900, 0.6f, 110);
        op (1, 1.0f, 0.55f, 0.7f, 1, 230, 0.12f, 110);
        op (2, 0.5f, 0.6f, 0.2f, 1, 1200, 0.5f, 110);
        op (3, 1.0f, 0.25f, 0.6f, 1, 150, 0.0f, 110);
        effects (m, { false, 0, 0.3f, false, 375, 0.3f, 0.18f, false, 0.3f, 1.0f, 0.5f, 0.05f });
        add ("Bass", "FM Bass", "Bajo FM de los 80: ataque metálico que se cierra enseguida y cuerpo redondo.", m, ModDest::Timbre);
    }
    auto stringBass = [&add] (const char* name, const char* desc, float pick, float pos, float damp, float stiff, float noise, float cutoff, float release)
    {
        ParamMap m;
        auto p1 = [] (const char* s) { return ParamIDs::partial (0, s); };
        m.insert (m.end(), { { p1 (P::active), 1 }, { p1 (P::mode), 4 }, { p1 (P::level), 0.0f },
                             { p1 (P::stPick), pick }, { p1 (P::stPos), pos }, { p1 (P::stDamp), damp }, { p1 (P::stDecay), 1.0f },
                             { p1 (P::stStiff), stiff }, { p1 (P::stNoise), noise },
                             { p1 (P::fltType), 1 }, { p1 (P::fltCutoff), cutoff }, { p1 (P::fltRes), 0.05f }, { p1 (P::fltKey), 0.7f },
                             { p1 (P::fltEnv), 0.0f }, { p1 (P::ampAttack), 1.0f }, { p1 (P::ampRelease), release }, { p1 (P::ampVel), 0.7f },
                             { p1 (P::lfoWheel), 0.12f } });
        effects (m, { false, 0, 0.3f, false, 375, 0.3f, 0.18f, true, 0.25f, 0.8f, 0.45f, 0.05f });
        add ("Bass", name, desc, m, ModDest::Timbre);
    };
    stringBass ("Finger Bass", "Bajo eléctrico pulsado con el dedo: redondo, con el golpe justo.", 0.25f, 0.3f, 0.55f, 0.3f, 0.35f, 2200.0f, 90.0f);
    stringBass ("Pick Bass", "Bajo con púa: ataque definido y brillo de cuerda nueva.", 0.85f, 0.12f, 0.35f, 0.4f, 0.5f, 2400.0f, 80.0f);

    // ---------------- PLUCK (Fase 10) ----------------
    struct Str { float pick, pos, damp, decay, stiff, noise; int fltType; float cutoff, key, release; };
    auto stringPartial = [] (ParamMap& m, int n, Str s, float level)
    {
        auto id = [n] (const char* x) { return ParamIDs::partial (n, x); };
        m.insert (m.end(), { { id (P::active), 1 }, { id (P::mode), 4 }, { id (P::level), level },
                             { id (P::stPick), s.pick }, { id (P::stPos), s.pos }, { id (P::stDamp), s.damp }, { id (P::stDecay), s.decay },
                             { id (P::stStiff), s.stiff }, { id (P::stNoise), s.noise },
                             { id (P::fltType), (float) s.fltType }, { id (P::fltCutoff), s.cutoff }, { id (P::fltRes), 0.05f }, { id (P::fltKey), s.key },
                             { id (P::fltEnv), 0.0f }, { id (P::ampAttack), 1.0f }, { id (P::ampRelease), s.release }, { id (P::ampVel), 0.45f },
                             { id (P::lfoWave), 0 }, { id (P::lfoRate), 5.2f }, { id (P::lfoDepth), 0.0f }, { id (P::lfoDest), 0 }, { id (P::lfoWheel), 0.15f } });
    };
    {
        // Pluck de sinte: cuerda corta y brillante + capa de sierra con golpe de filtro; eco a corcheas con puntillo.
        ParamMap m;
        stringPartial (m, 0, { 0.55f, 0.2f, 0.6f, 0.85f, 0.1f, 0.15f, 0, 2000.0f, 0.6f, 160.0f }, 0.0f);
        partial (m, 1, { 0, 0.5f, 2, 10.0f, 0.7f, 0, 0.0f, -11.0f, 0.0f },
                       { 0, 500.0f, 0.25f, 0.4f, 0.6f, 0.15f, 3.0f, 220.0f, 0.0f, 150.0f },
                       { 1.0f, 500.0f, 0.12f, 160.0f, 0.45f }, { 0, 5.2f, 0.0f, 0, 0.0f, 0.15f });
        effects (m, { false, 0, 0.3f, true, 375.0f, 0.35f, 0.22f, true, 0.5f, 1.8f, 0.55f, 0.16f });
        add ("Pluck", "Pluck Synth", "Pluck de arpegios: cuerda corta y brillante con una capa de sierra que da el golpe, y eco.", m, ModDest::Timbre, 1.0f);
    }
    {
        ParamMap m;
        stringPartial (m, 0, { 0.2f, 1.0f, 0.35f, 2.2f, 0.05f, 0.1f, 1, 2400.0f, 0.5f, 1500.0f }, 0.0f);
        effects (m, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.75f, 3.0f, 0.5f, 0.25f });
        add ("Pluck", "Harp", "Arpa: pulsada en el centro (redonda, sin armónicos pares), larga y con sala amplia.", m, ModDest::Timbre, 1.0f);
    }
    {
        ParamMap m;
        stringPartial (m, 0, { 0.3f, 0.36f, 0.55f, 1.3f, 0.15f, 0.3f, 1, 1800.0f, 0.5f, 250.0f }, 0.0f);
        effects (m, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.35f, 1.2f, 0.5f, 0.14f });
        add ("Pluck", "Nylon Guitar", "Guitarra de nailon pulsada con el dedo: cálida, con el roce justo.", m, ModDest::Timbre, 1.0f);
    }
    {
        ParamMap m;
        stringPartial (m, 0, { 0.8f, 0.12f, 0.25f, 1.6f, 0.35f, 0.35f, 1, 3000.0f, 0.5f, 200.0f }, 0.0f);
        effects (m, { true, 0, 0.2f, false, 375.0f, 0.3f, 0.18f, true, 0.4f, 1.4f, 0.55f, 0.14f });
        add ("Pluck", "Steel Guitar", "Guitarra de acero con púa: brillante y metálica, con un chorus muy ligero.", m, ModDest::Timbre, 1.0f);
    }

    // ---------------- MALLET (Fase 11) ----------------
    struct Mal { int type; float hard, decay, damp, pos, motRate, motDepth; float cutoff, release; };
    auto mallet = [&add] (const char* name, const char* desc, Mal s, lib::Fx fx)
    {
        ParamMap m;
        auto id = [] (const char* x) { return ParamIDs::partial (0, x); };
        m.insert (m.end(), { { id (P::active), 1 }, { id (P::mode), 5 }, { id (P::level), 0.0f },
                             { id (P::mdType), (float) s.type }, { id (P::mdHard), s.hard }, { id (P::mdDecay), s.decay },
                             { id (P::mdDamp), s.damp }, { id (P::mdPos), s.pos }, { id (P::mdMotRate), s.motRate }, { id (P::mdMotDepth), s.motDepth },
                             { id (P::fltType), 1 }, { id (P::fltCutoff), s.cutoff }, { id (P::fltRes), 0.05f }, { id (P::fltKey), 0.5f },
                             { id (P::fltEnv), 0.0f }, { id (P::ampAttack), 1.0f }, { id (P::ampRelease), s.release }, { id (P::ampVel), 0.3f },
                             { id (P::lfoDepth), 0.0f }, { id (P::lfoWheel), 0.0f } });
        effects (m, fx);
        add ("Mallet", name, desc, m, ModDest::Timbre, 1.0f);
    };
    mallet ("Vibraphone", "Vibráfono con el motor a medio gas: láminas de aluminio, baqueta media y apagador al soltar.",
            { 0, 0.45f, 1.0f, 0.3f, 0.3f, 4.5f, 0.35f, 3500.0f, 250.0f },
            { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.55f, 2.2f, 0.55f, 0.2f });
    mallet ("Tubular Bell", "Campana tubular: inarmónica, muy larga y sin apagador, en sala grande.",
            { 2, 0.7f, 1.0f, 0.25f, 0.5f, 5.0f, 0.0f, 2800.0f, 4000.0f },
            { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.8f, 3.5f, 0.5f, 0.24f });
    mallet ("Marimba", "Marimba de palisandro: golpe de madera cálido y caída corta, sin apagador.",
            { 1, 0.4f, 1.0f, 0.35f, 0.3f, 5.0f, 0.0f, 2500.0f, 1500.0f },
            { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.45f, 1.4f, 0.5f, 0.14f });

    // ---------------- ORGAN (Fase 11b) ----------------
    // Rueda = velocidad del Leslie (modo Wheel); por eso la rueda no mete vibrato del LFO.
    struct Org { const char* reg; int perc; bool percFast; float click; int vib; float cutoff; };
    auto organ = [&add] (const char* name, const char* desc, Org o, Les les, lib::Fx fx)
    {
        ParamMap m;
        auto id = [] (const char* x) { return ParamIDs::partial (0, x); };
        m.insert (m.end(), { { id (P::active), 1 }, { id (P::mode), 6 }, { id (P::level), 0.0f },
                             { id (P::ogPerc), (float) o.perc }, { id (P::ogPercFast), o.percFast ? 1.0f : 0.0f },
                             { id (P::ogClick), o.click }, { id (P::ogVib), (float) o.vib },
                             { id (P::fltType), 1 }, { id (P::fltCutoff), o.cutoff }, { id (P::fltRes), 0.0f }, { id (P::fltKey), 0.0f },
                             { id (P::fltEnv), 0.0f }, { id (P::ampAttack), 3.0f }, { id (P::ampDecay), 10.0f }, { id (P::ampSustain), 1.0f },
                             { id (P::ampRelease), 45.0f }, { id (P::ampVel), 0.0f },
                             { id (P::lfoDepth), 0.0f }, { id (P::lfoWheel), 0.0f } });
        for (int d = 0; d < 9; ++d)
            m.push_back ({ ParamIDs::partial (0, P::ogDrawbar (d)), (float) (o.reg[d] - '0') });
        leslie (m, les);
        effects (m, fx);
        add ("Organ", name, desc, m, ModDest::Timbre, 1.0f);
    };
    organ ("Jazz Organ", "B-3 de jazz: 888 con percusión 3.ª rápida y chorus C3. Leslie lento; la rueda arriba lo acelera.",
           { "888000000", 2, true, 0.5f, 6, 12000.0f }, { true, 2, 0.15f, 1.0f },
           { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.35f, 1.2f, 0.5f, 0.1f });
    organ ("Rock Organ", "Órgano de rock: 888800000 con el previo apretado y chorus C3; rueda arriba para el Leslie rápido.",
           { "888800000", 0, true, 0.6f, 6, 9000.0f }, { true, 2, 0.65f, 1.0f },
           { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.4f, 1.4f, 0.5f, 0.12f });
    organ ("Gospel Organ", "Órgano de gospel: 888888000, lleno y redondo, con chorus C3 y algo de drive; Leslie con la rueda.",
           { "888888000", 0, true, 0.4f, 6, 12000.0f }, { true, 2, 0.35f, 1.0f },
           { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.55f, 1.8f, 0.55f, 0.16f });

    organ ("House Organ", "Órgano de stabs del house de los 90: hueco y nasal (8′ con 2⅔′ y 1⅗′), percusión corta, sin Leslie ni vibrato y release breve.",
           { "008460503", 2, true, 0.5f, 0, 8000.0f }, { false, 2, 0.2f, 1.0f },
           { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.3f, 0.9f, 0.5f, 0.1f });

    // ---------------- KEYS (Fase 11b): Clavinet y clave, con el motor String ----------------
    {
        // Clavinet: cuerda golpeada muy cerca del extremo (nasal), apagada por la lana al soltar.
        // Filtro LP12 resonante; la rueda abre el filtro como un wah.
        ParamMap m;
        stringPartial (m, 0, { 0.85f, 0.05f, 0.3f, 0.55f, 0.1f, 0.2f, 1, 2600.0f, 0.5f, 60.0f }, 0.0f);
        m.insert (m.end(), { { ParamIDs::partial (0, P::fltRes), 0.2f }, { ParamIDs::partial (0, P::ampVel), 0.35f },
                             { ParamIDs::partial (0, P::lfoWheel), 0.0f },
                             { ParamIDs::modSlot (2, ParamIDs::M::source), (float) ModSource::ModWheel },
                             { ParamIDs::modSlot (2, ParamIDs::M::destination), (float) ModDest::Cutoff },
                             { ParamIDs::modSlot (2, ParamIDs::M::amount), 0.4f } });
        effects (m, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.3f, 0.9f, 0.5f, 0.08f });
        add ("Keys", "Clavinet", "Clavinet: cuerda nasal y seca con el apagador de lana; la rueda abre el filtro resonante como un wah.", m, ModDest::Timbre, 1.0f);
    }
    {
        // Clave: plectro cerca del extremo, sin dinámica (todas las notas igual de fuertes),
        // con un segundo registro a la octava (4′) más bajo, como los registros 8′ + 4′.
        ParamMap m;
        stringPartial (m, 0, { 1.0f, 0.08f, 0.2f, 1.4f, 0.2f, 0.25f, 1, 4000.0f, 0.5f, 350.0f }, 0.0f);
        stringPartial (m, 1, { 1.0f, 0.1f, 0.25f, 1.2f, 0.2f, 0.2f, 1, 4000.0f, 0.5f, 300.0f }, -9.0f);
        m.insert (m.end(), { { ParamIDs::partial (0, P::ampVel), 0.0f }, { ParamIDs::partial (1, P::ampVel), 0.0f },
                             { ParamIDs::partial (1, P::tune), 12.0f },
                             { ParamIDs::partial (0, P::lfoWheel), 0.0f }, { ParamIDs::partial (1, P::lfoWheel), 0.0f } });
        effects (m, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.45f, 1.6f, 0.55f, 0.14f });
        add ("Keys", "Harpsichord", "Clave: plectro sin dinámica, registros 8′ + 4′ y sala barroca.", m, ModDest::Timbre, 1.0f);
    }

    // ---------------- SONIDOS CLÁSICOS DE LOS 80 (D-065) ----------------
    // Pads, acordes, bajos, metales y golpes de la época (Jupiter, CS-80, Minimoog/ARP, Synclavier, OB-Xa),
    // hechos con los motores del RK-61; no copian ninguna melodía. Generados con el mismo orden: Osc, Flt, Amp, Lfo.

    {
        ParamMap m;
        partial (m, 0, { 0, 0.5f, 3, 22.0f, 0.85f, 0, 0.0f, -13.0f, 0.0f },
                       { 0, 650.0f, 0.12f, 0.12f, 0.7f, 0.1f, 400.0f, 1800.0f, 0.7f, 1500.0f },
                       { 160.0f, 1200.0f, 0.95f, 1400.0f, 0.35f }, { 1, 0.2f, 0.1f, 1, 0.0f, 0.0f });
        partial (m, 1, { 0, 0.5f, 2, 16.0f, 0.7f, 0, 5.0f, -15.0f, 0.0f },
                       { 0, 620.0f, 0.12f, 0.12f, 0.7f, 0.1f, 400.0f, 1800.0f, 0.7f, 1500.0f },
                       { 200.0f, 1200.0f, 0.95f, 1400.0f, 0.35f }, { 0, 0.25f, 0.0f, 0, 0.0f, 0.0f });
        m.insert (m.end(), { { ParamIDs::modSlot (2, ParamIDs::M::source), (float) ModSource::ModWheel },
                             { ParamIDs::modSlot (2, ParamIDs::M::destination), (float) ModDest::Cutoff },
                             { ParamIDs::modSlot (2, ParamIDs::M::amount), 0.55f } });
        effects (m, { true, 1, 0.45f, false, 375.0f, 0.3f, 0.18f, true, 0.7f, 3.2f, 0.45f, 0.22f });
        add ("Pad", "Velvet Saw Pad", "Pad de dos sierras desafinadas con el filtro casi cerrado (≈650 Hz): terciopelo oscuro; la rueda abre el filtro como en un Jupiter.", m, ModDest::PWM, 0.6f, 2);
    }
    {
        ParamMap m;
        partial (m, 0, { 0, 0.5f, 2, 10.0f, 0.7f, 0, 0.0f, -12.0f, -0.15f },
                       { 0, 1000.0f, 0.22f, 0.4f, 0.55f, 0.35f, 60.0f, 750.0f, 0.5f, 350.0f },
                       { 35.0f, 900.0f, 0.8f, 320.0f, 0.55f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.3f });
        partial (m, 1, { 1, 0.42f, 1, 0.0f, 0.5f, 0, 7.0f, -14.0f, 0.15f },
                       { 0, 1000.0f, 0.22f, 0.4f, 0.55f, 0.35f, 60.0f, 750.0f, 0.5f, 350.0f },
                       { 35.0f, 900.0f, 0.8f, 320.0f, 0.55f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.3f });
        partial (m, 2, { 0, 0.5f, 1, 0.0f, 0.5f, 12, -6.0f, -19.0f, 0.0f },
                       { 0, 1600.0f, 0.15f, 0.3f, 0.55f, 0.35f, 60.0f, 750.0f, 0.5f, 350.0f },
                       { 45.0f, 900.0f, 0.75f, 320.0f, 0.5f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.3f });
        effects (m, { true, 0, 0.5f, false, 375.0f, 0.3f, 0.18f, true, 0.5f, 1.8f, 0.5f, 0.14f });
        add ("Poly", "Layered Chords", "Acordes de tres capas (sierra, pulso y octava) con ataque suave y filtro vivo: estilo gran polisintetizador de los 80.", m, ModDest::PWM, 0.6f, 0, 1.0f);
    }
    {
        ParamMap m;
        partial (m, 0, { 0, 0.5f, 2, 14.0f, 0.7f, 0, 0.0f, -12.0f, -0.15f },
                       { 1, 600.0f, 0.15f, 0.55f, 0.5f, 0.45f, 30.0f, 420.0f, 0.55f, 260.0f },
                       { 8.0f, 500.0f, 0.85f, 230.0f, 0.6f }, { 0, 5.3f, 0.0f, 0, 0.0f, 0.3f });
        partial (m, 1, { 0, 0.5f, 1, 0.0f, 0.5f, 0, 9.0f, -14.0f, 0.15f },
                       { 1, 600.0f, 0.15f, 0.55f, 0.5f, 0.45f, 30.0f, 420.0f, 0.55f, 260.0f },
                       { 8.0f, 500.0f, 0.85f, 230.0f, 0.6f }, { 0, 5.3f, 0.0f, 0, 0.0f, 0.3f });
        partial (m, 2, { 1, 0.4f, 1, 0.0f, 0.5f, -12, 0.0f, -21.0f, 0.0f },
                       { 1, 480.0f, 0.1f, 0.4f, 0.5f, 0.45f, 30.0f, 420.0f, 0.5f, 260.0f },
                       { 8.0f, 500.0f, 0.85f, 230.0f, 0.55f }, { 0, 5.3f, 0.0f, 0, 0.0f, 0.3f });
        effects (m, { true, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.45f, 1.5f, 0.5f, 0.12f });
        add ("Brass", "Jump Brass", "Metales de sintetizador de los 80 con filtro de 12 dB: ataque rápido con un soplido de filtro y brillo según la fuerza.", m, ModDest::PWM, 0.6f, 0, 1.0f);
    }
    {
        ParamMap m;
        partial (m, 0, { 0, 0.5f, 3, 16.0f, 0.8f, 0, 0.0f, -13.0f, 0.0f },
                       { 1, 2800.0f, 0.05f, 0.0f, 0.5f, 0.1f, 5.0f, 600.0f, 0.0f, 400.0f },
                       { 220.0f, 1000.0f, 0.9f, 700.0f, 0.3f }, { 0, 5.2f, 0.05f, 0, 500.0f, 0.3f });
        partial (m, 1, { 1, 0.3f, 2, 9.0f, 0.8f, 12, 0.0f, -17.0f, 0.0f },
                       { 1, 4000.0f, 0.05f, 0.0f, 0.5f, 0.1f, 5.0f, 600.0f, 0.0f, 400.0f },
                       { 260.0f, 1000.0f, 0.9f, 700.0f, 0.3f }, { 0, 5.2f, 0.05f, 0, 500.0f, 0.3f });
        m.insert (m.end(), { { ParamIDs::voiceMode, 1 }, { ParamIDs::glideTime, 95.0f }, { ParamIDs::glideMode, 1 } });
        effects (m, { true, 2, 0.55f, false, 375.0f, 0.3f, 0.18f, true, 0.7f, 3.0f, 0.5f, 0.24f });
        add ("Strings", "Glide Strings", "Cuerdas monofónicas con glide en legato: al ligar notas se deslizan entre ellas (el temblor de las notas agudas de una balada).", m);
    }
    {
        ParamMap m;
        partial (m, 0, { 0, 0.5f, 1, 0.0f, 0.5f, 0, 0.0f, -6.0f, 0.0f },
                       { 0, 230.0f, 0.35f, 0.5f, 0.3f, 0.3f, 1.0f, 260.0f, 0.22f, 140.0f },
                       { 1.0f, 600.0f, 0.85f, 110.0f, 0.5f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.12f });
        partial (m, 1, { 1, 0.5f, 1, 0.0f, 0.5f, -12, 0.0f, -5.0f, 0.0f },
                       { 0, 260.0f, 0.3f, 0.45f, 0.3f, 0.3f, 1.0f, 260.0f, 0.22f, 140.0f },
                       { 1.0f, 600.0f, 0.85f, 110.0f, 0.5f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.12f });
        partial (m, 2, { 0, 0.5f, 1, 0.0f, 0.5f, 0, 9.0f, -9.0f, 0.0f },
                       { 0, 230.0f, 0.3f, 0.5f, 0.3f, 0.3f, 1.0f, 260.0f, 0.22f, 140.0f },
                       { 1.0f, 600.0f, 0.85f, 110.0f, 0.5f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.12f });
        m.insert (m.end(), { { ParamIDs::voiceMode, 1 }, { ParamIDs::glideTime, 28.0f }, { ParamIDs::glideMode, 1 } });
        effects (m, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, false, 0.5f, 2.0f, 0.5f, 0.15f });
        add ("Bass", "Moog Bass", "Bajo monofónico de tres osciladores (sierra, cuadrada una octava abajo y sierra desafinada) con glide corto y filtro resonante.", m);
    }
    {
        // Bajo de tres osciladores: sierra, pulso con PWM lento (movimiento) y cuadrada una octava abajo; filtro LP24 con golpe corto.
        ParamMap m;
        partial (m, 0, { 0, 0.5f, 1, 0.0f, 0.5f, 0, 0.0f, -5.0f, 0.0f },
                       { 0, 520.0f, 0.25f, 0.55f, 0.4f, 0.3f, 1.0f, 220.0f, 0.25f, 100.0f },
                       { 1.0f, 500.0f, 0.9f, 90.0f, 0.5f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.1f });
        partial (m, 1, { 1, 0.38f, 1, 0.0f, 0.5f, 0, 7.0f, -6.0f, 0.0f },
                       { 0, 520.0f, 0.25f, 0.55f, 0.4f, 0.3f, 1.0f, 220.0f, 0.25f, 100.0f },
                       { 1.0f, 500.0f, 0.9f, 90.0f, 0.5f }, { 0, 0.5f, 0.3f, 2, 0.0f, 0.1f });
        partial (m, 2, { 1, 0.5f, 1, 0.0f, 0.5f, -12, 0.0f, -4.0f, 0.0f },
                       { 0, 520.0f, 0.25f, 0.55f, 0.4f, 0.3f, 1.0f, 220.0f, 0.25f, 100.0f },
                       { 1.0f, 500.0f, 0.9f, 90.0f, 0.5f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.1f });
        m.insert (m.end(), { { ParamIDs::voiceMode, 1 }, { ParamIDs::glideTime, 0.0f }, { ParamIDs::glideMode, 1 } });
        effects (m, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, false, 0.5f, 2.0f, 0.5f, 0.15f });
        add ("Bass", "3 VCO Bass", "Bajo analógico de tres osciladores (sierra, pulso con PWM lento y cuadrada una octava abajo): más abierto y con más movimiento que el Moog Bass, con golpe de filtro corto.", m);
    }
    {
        ParamMap m;
        partial (m, 0, { 1, 0.32f, 1, 0.0f, 0.5f, 0, 0.0f, -5.0f, 0.0f },
                       { 0, 420.0f, 0.3f, 0.55f, 0.4f, 0.4f, 1.0f, 170.0f, 0.18f, 90.0f },
                       { 1.0f, 500.0f, 0.7f, 80.0f, 0.55f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.1f });
        partial (m, 1, { 0, 0.5f, 1, 0.0f, 0.5f, -12, -6.0f, -6.0f, 0.0f },
                       { 0, 380.0f, 0.25f, 0.5f, 0.4f, 0.4f, 1.0f, 170.0f, 0.18f, 90.0f },
                       { 1.0f, 500.0f, 0.7f, 80.0f, 0.55f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.1f });
        m.insert (m.end(), { { ParamIDs::voiceMode, 1 }, { ParamIDs::glideTime, 0.0f }, { ParamIDs::glideMode, 1 } });
        effects (m, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, false, 0.5f, 2.0f, 0.5f, 0.15f });
        add ("Bass", "ARP Bass", "Bajo seco y con pegada (tipo ARP 2600): cuadrada + sierra, golpe de filtro corto y nada de cola; funciona doblado con un bajo eléctrico.", m);
    }
    {
        ParamMap m;
        partial (m, 0, { 0, 0.5f, 4, 22.0f, 0.9f, 0, 0.0f, -12.0f, -0.2f },
                       { 0, 1100.0f, 0.15f, 0.6f, 0.5f, 0.4f, 1.0f, 380.0f, 0.15f, 200.0f },
                       { 0.0f, 1000.0f, 0.0f, 260.0f, 0.6f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.0f });
        partial (m, 1, { 0, 0.5f, 3, 18.0f, 0.9f, -12, 0.0f, -13.0f, 0.2f },
                       { 0, 1000.0f, 0.15f, 0.6f, 0.5f, 0.4f, 1.0f, 380.0f, 0.15f, 200.0f },
                       { 0.0f, 1000.0f, 0.0f, 260.0f, 0.6f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.0f });
        partial (m, 2, { 0, 0.5f, 2, 14.0f, 0.8f, 7, 0.0f, -16.0f, -0.3f },
                       { 0, 1400.0f, 0.15f, 0.55f, 0.5f, 0.4f, 1.0f, 330.0f, 0.1f, 200.0f },
                       { 0.0f, 950.0f, 0.0f, 240.0f, 0.6f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.0f });
        partial (m, 3, { 1, 0.5f, 1, 0.0f, 0.5f, 12, 0.0f, -18.0f, 0.3f },
                       { 0, 2200.0f, 0.15f, 0.5f, 0.5f, 0.4f, 1.0f, 300.0f, 0.1f, 200.0f },
                       { 0.0f, 900.0f, 0.0f, 220.0f, 0.6f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.0f });
        effects (m, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.75f, 2.4f, 0.5f, 0.28f });
        add ("Hits", "Orchestral Hit", "Golpe de orquesta sintético: pila de sierras en octavas y quinta con un golpe de filtro; para dar énfasis, no para tocar acordes largos.", m, ModDest::PWM, 0.6f, 0, 1.0f);
    }
    {
        ParamMap m;
        partial (m, 0, { 0, 0.5f, 4, 20.0f, 0.9f, 0, 0.0f, -12.0f, -0.2f },
                       { 0, 500.0f, 0.2f, 0.25f, 0.4f, 0.2f, 12.0f, 500.0f, 0.5f, 400.0f },
                       { 6.0f, 500.0f, 0.95f, 500.0f, 0.3f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.0f });
        partial (m, 1, { 0, 0.5f, 3, 16.0f, 0.9f, -12, 0.0f, -13.0f, 0.2f },
                       { 0, 450.0f, 0.2f, 0.25f, 0.4f, 0.2f, 12.0f, 500.0f, 0.5f, 400.0f },
                       { 6.0f, 500.0f, 0.95f, 500.0f, 0.3f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.0f });
        m.insert (m.end(), { { ParamIDs::modSlot (2, ParamIDs::M::source), (float) ModSource::ModWheel },
                             { ParamIDs::modSlot (2, ParamIDs::M::destination), (float) ModDest::Cutoff },
                             { ParamIDs::modSlot (2, ParamIDs::M::amount), 0.9f } });
        effects (m, { true, 1, 0.35f, false, 375.0f, 0.3f, 0.18f, true, 0.7f, 2.8f, 0.5f, 0.2f });
        add ("Hits", "Wheel Blast", "Acorde de ataque abierto con las sierras cerradas por el filtro; la rueda lo abre de golpe (el 'bramido' de apertura de un tema).", m, ModDest::PWM, 0.6f, 2);
    }
    {
        ParamMap m;
        {
            auto p1 = [] (const juce::String& s) { return ParamIDs::partial (0, s); };
            namespace FM = ParamIDs::P::FM;
            auto op = [&m, &p1] (int n, float ratio, float level, float vel, float a, float d, float s, float r)
            {
                m.insert (m.end(), { { p1 (P::fmOp (n, FM::ratio)), ratio }, { p1 (P::fmOp (n, FM::level)), level }, { p1 (P::fmOp (n, FM::vel)), vel },
                                     { p1 (P::fmOp (n, FM::attack)), a }, { p1 (P::fmOp (n, FM::decay)), d }, { p1 (P::fmOp (n, FM::sustain)), s },
                                     { p1 (P::fmOp (n, FM::release)), r } });
            };
            m.insert (m.end(), { { p1 (P::active), 1 }, { p1 (P::mode), 2 }, { p1 (P::level), -6.0f },
                                 { p1 (P::fmAlg), 1 }, { p1 (P::fmFb), 0.15f }, { p1 (P::fmKey), 0.2f },
                                 { p1 (P::fltType), 0 }, { p1 (P::fltCutoff), 20000.0f }, { p1 (P::fltRes), 0.0f }, { p1 (P::fltKey), 0.0f }, { p1 (P::fltEnv), 0.0f },
                                 { p1 (P::ampAttack), 1.0f }, { p1 (P::ampDecay), 800.0f }, { p1 (P::ampSustain), 1.0f }, { p1 (P::ampRelease), 2500.0f }, { p1 (P::ampVel), 0.5f },
                                 { p1 (P::lfoWheel), 0.0f } });
            op (0, 1.0f, 0.95f, 0.2f, 1.0f, 6500.0f, 0.0f, 3500.0f);
            op (1, 1.4142f, 0.5f, 0.5f, 1.0f, 4500.0f, 0.0f, 2500.0f);
            op (2, 0.5f, 0.62f, 0.2f, 1.0f, 7000.0f, 0.0f, 3500.0f);
            op (3, 3.73f, 0.45f, 0.7f, 1.0f, 1800.0f, 0.0f, 1500.0f);
        }
        effects (m, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.8f, 4.5f, 0.5f, 0.28f });
        add ("Hits", "Digital Gong", "Gong digital FM: ratios inarmónicos y una cola muy larga; el golpe brillante cae enseguida (para marcar un final o un golpe de efecto).", m, ModDest::Timbre, 0.6f, 1);
    }
    // ---- FM estilo teclado digital de los 80 (D-065): metales, piano y órgano ----
    {
        ParamMap m;
        {
            auto p1 = [] (const juce::String& s) { return ParamIDs::partial (0, s); };
            namespace FM = ParamIDs::P::FM;
            auto op = [&m, &p1] (int n, float ratio, float level, float vel, float a, float d, float s, float r)
            {
                m.insert (m.end(), { { p1 (P::fmOp (n, FM::ratio)), ratio }, { p1 (P::fmOp (n, FM::level)), level }, { p1 (P::fmOp (n, FM::vel)), vel },
                                     { p1 (P::fmOp (n, FM::attack)), a }, { p1 (P::fmOp (n, FM::decay)), d }, { p1 (P::fmOp (n, FM::sustain)), s },
                                     { p1 (P::fmOp (n, FM::release)), r } });
            };
            m.insert (m.end(), { { p1 (P::active), 1 }, { p1 (P::mode), 2 }, { p1 (P::level), -6.0f },
                                 { p1 (P::fmAlg), 1 }, { p1 (P::fmFb), 0.3f }, { p1 (P::fmKey), 0.3f },
                                 { p1 (P::fltType), 0 }, { p1 (P::fltCutoff), 20000.0f }, { p1 (P::fltRes), 0.0f }, { p1 (P::fltKey), 0.0f }, { p1 (P::fltEnv), 0.0f },
                                 { p1 (P::ampAttack), 1.0f }, { p1 (P::ampDecay), 800.0f }, { p1 (P::ampSustain), 1.0f }, { p1 (P::ampRelease), 2500.0f }, { p1 (P::ampVel), 0.5f },
                                 { p1 (P::lfoWheel), 0.0f } });
            op (0, 1.0f, 0.9f, 0.3f, 8.0f, 500.0f, 0.8f, 200.0f);
            op (1, 1.0f, 0.62f, 0.85f, 40.0f, 450.0f, 0.45f, 200.0f);
            op (2, 1.0f, 0.6f, 0.3f, 12.0f, 500.0f, 0.75f, 200.0f);
            op (3, 1.0f, 0.48f, 0.85f, 30.0f, 400.0f, 0.4f, 200.0f);
        }
        effects (m, { true, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.45f, 1.6f, 0.5f, 0.14f });
        add ("Brass", "FM Brass", "Metales FM clásicos: el modulador abre con un soplido de unos 40 ms y se asienta; más fuerza, más brillo. Chorus ligero.", m, ModDest::Timbre, 0.6f, 1);
    }
    {
        ParamMap m;
        {
            auto p1 = [] (const juce::String& s) { return ParamIDs::partial (0, s); };
            namespace FM = ParamIDs::P::FM;
            auto op = [&m, &p1] (int n, float ratio, float level, float vel, float a, float d, float s, float r)
            {
                m.insert (m.end(), { { p1 (P::fmOp (n, FM::ratio)), ratio }, { p1 (P::fmOp (n, FM::level)), level }, { p1 (P::fmOp (n, FM::vel)), vel },
                                     { p1 (P::fmOp (n, FM::attack)), a }, { p1 (P::fmOp (n, FM::decay)), d }, { p1 (P::fmOp (n, FM::sustain)), s },
                                     { p1 (P::fmOp (n, FM::release)), r } });
            };
            m.insert (m.end(), { { p1 (P::active), 1 }, { p1 (P::mode), 2 }, { p1 (P::level), -6.0f },
                                 { p1 (P::fmAlg), 1 }, { p1 (P::fmFb), 0.1f }, { p1 (P::fmKey), 0.4f },
                                 { p1 (P::fltType), 0 }, { p1 (P::fltCutoff), 20000.0f }, { p1 (P::fltRes), 0.0f }, { p1 (P::fltKey), 0.0f }, { p1 (P::fltEnv), 0.0f },
                                 { p1 (P::ampAttack), 1.0f }, { p1 (P::ampDecay), 800.0f }, { p1 (P::ampSustain), 1.0f }, { p1 (P::ampRelease), 2500.0f }, { p1 (P::ampVel), 0.5f },
                                 { p1 (P::lfoWheel), 0.0f } });
            op (0, 1.0f, 0.92f, 0.4f, 1.0f, 3200.0f, 0.0f, 300.0f);
            op (1, 1.0f, 0.45f, 0.85f, 1.0f, 1100.0f, 0.0f, 300.0f);
            op (2, 1.0f, 0.55f, 0.3f, 1.0f, 2400.0f, 0.0f, 300.0f);
            op (3, 7.0f, 0.34f, 0.95f, 1.0f, 75.0f, 0.0f, 120.0f);
        }
        effects (m, { true, 0, 0.22f, false, 375.0f, 0.3f, 0.18f, true, 0.55f, 2.0f, 0.5f, 0.16f });
        add ("Piano", "FM Piano", "Piano digital FM: cuerpo 1:1 que se apaga despacio y un golpe de martillo (7:1) muy corto; más duro y cristalino que un piano real.", m, ModDest::Timbre, 0.6f, 1);
    }
    {
        ParamMap m;
        {
            auto p1 = [] (const juce::String& s) { return ParamIDs::partial (0, s); };
            namespace FM = ParamIDs::P::FM;
            auto op = [&m, &p1] (int n, float ratio, float level, float vel, float a, float d, float s, float r)
            {
                m.insert (m.end(), { { p1 (P::fmOp (n, FM::ratio)), ratio }, { p1 (P::fmOp (n, FM::level)), level }, { p1 (P::fmOp (n, FM::vel)), vel },
                                     { p1 (P::fmOp (n, FM::attack)), a }, { p1 (P::fmOp (n, FM::decay)), d }, { p1 (P::fmOp (n, FM::sustain)), s },
                                     { p1 (P::fmOp (n, FM::release)), r } });
            };
            m.insert (m.end(), { { p1 (P::active), 1 }, { p1 (P::mode), 2 }, { p1 (P::level), -6.0f },
                                 { p1 (P::fmAlg), 1 }, { p1 (P::fmFb), 0.0f }, { p1 (P::fmKey), 0.0f },
                                 { p1 (P::fltType), 0 }, { p1 (P::fltCutoff), 20000.0f }, { p1 (P::fltRes), 0.0f }, { p1 (P::fltKey), 0.0f }, { p1 (P::fltEnv), 0.0f },
                                 { p1 (P::ampAttack), 1.0f }, { p1 (P::ampDecay), 800.0f }, { p1 (P::ampSustain), 1.0f }, { p1 (P::ampRelease), 2500.0f }, { p1 (P::ampVel), 0.5f },
                                 { p1 (P::lfoWheel), 0.0f } });
            op (0, 1.0f, 0.9f, 0.0f, 1.0f, 600.0f, 1.0f, 60.0f);
            op (1, 1.0f, 0.22f, 0.3f, 1.0f, 600.0f, 1.0f, 60.0f);
            op (2, 2.0f, 0.5f, 0.0f, 1.0f, 600.0f, 1.0f, 60.0f);
            op (3, 3.0f, 0.15f, 0.3f, 1.0f, 600.0f, 1.0f, 60.0f);
        }
        effects (m, { true, 1, 0.35f, false, 375.0f, 0.3f, 0.18f, true, 0.35f, 1.2f, 0.5f, 0.1f });
        add ("Organ", "FM Organ", "Órgano FM de los 80: dos carriles (1× y 2×) con poca modulación, ataque inmediato y sin caída; sonido de teclado de casa.", m, ModDest::Timbre);
    }
    {
        ParamMap m;
        {
            auto p1 = [] (const juce::String& s) { return ParamIDs::partial (0, s); };
            namespace FM = ParamIDs::P::FM;
            auto op = [&m, &p1] (int n, float ratio, float level, float vel, float a, float d, float s, float r)
            {
                m.insert (m.end(), { { p1 (P::fmOp (n, FM::ratio)), ratio }, { p1 (P::fmOp (n, FM::level)), level }, { p1 (P::fmOp (n, FM::vel)), vel },
                                     { p1 (P::fmOp (n, FM::attack)), a }, { p1 (P::fmOp (n, FM::decay)), d }, { p1 (P::fmOp (n, FM::sustain)), s },
                                     { p1 (P::fmOp (n, FM::release)), r } });
            };
            m.insert (m.end(), { { p1 (P::active), 1 }, { p1 (P::mode), 2 }, { p1 (P::level), -6.0f },
                                 { p1 (P::fmAlg), 1 }, { p1 (P::fmFb), 0.0f }, { p1 (P::fmKey), 0.0f },
                                 { p1 (P::fltType), 0 }, { p1 (P::fltCutoff), 20000.0f }, { p1 (P::fltRes), 0.0f }, { p1 (P::fltKey), 0.0f }, { p1 (P::fltEnv), 0.0f },
                                 { p1 (P::ampAttack), 1.0f }, { p1 (P::ampDecay), 800.0f }, { p1 (P::ampSustain), 1.0f }, { p1 (P::ampRelease), 350.0f }, { p1 (P::ampVel), 0.5f },
                                 { p1 (P::lfoWave), 0 }, { p1 (P::lfoRate), 5.2f }, { p1 (P::lfoDepth), 0.14f }, { p1 (P::lfoDest), 0 },
                                 { p1 (P::lfoDelay), 550.0f }, { p1 (P::lfoWheel), 0.3f } });
            op (0, 1.0f, 0.92f, 0.3f, 45.0f, 600.0f, 1.0f, 350.0f);
            op (1, 1.0f, 0.1f, 0.5f, 70.0f, 600.0f, 0.9f, 350.0f);
            op (2, 2.0f, 0.2f, 0.3f, 60.0f, 600.0f, 1.0f, 350.0f);
            op (3, 3.0f, 0.07f, 0.4f, 90.0f, 600.0f, 0.9f, 350.0f);
        }
        m.insert (m.end(), { { ParamIDs::voiceMode, 1 }, { ParamIDs::glideTime, 45.0f }, { ParamIDs::glideMode, 1 } });
        effects (m, { false, 0, 0.3f, true, 420.0f, 0.3f, 0.14f, true, 0.75f, 3.4f, 0.5f, 0.28f });
        add ("Lead", "Syn Vox", "Voz sintética FM, casi senoidal con un toque vocal: monofónica, glide corto en legato y vibrato que entra poco a poco (el timbre silbante de una sintonía de misterio).", m, ModDest::Timbre, 0.6f, 1);
    }
    {
        // Lead con hard sync: la envolvente del filtro (como modulador, sin tocar el cutoff) barre el ratio del esclavo
        // al atacar y la rueda lo abre más. Mono con glide en legato.
        ParamMap m;
        partial (m, 0, { 0, 0.5f, 2, 6.0f, 0.5f, 0, 0.0f, -10.0f, 0.0f },
                       { 0, 6000.0f, 0.12f, 0.0f, 0.5f, 0.0f, 3.0f, 900.0f, 0.35f, 300.0f },
                       { 3.0f, 300.0f, 1.0f, 180.0f, 0.4f }, { 0, 5.4f, 0.12f, 0, 500.0f, 0.3f });
        m.insert (m.end(), { { ParamIDs::partial (0, P::sync), 4.0f },
                             { ParamIDs::modSlot (2, ParamIDs::M::source), (float) ModSource::FilterEnv },
                             { ParamIDs::modSlot (2, ParamIDs::M::destination), (float) ModDest::Sync },
                             { ParamIDs::modSlot (2, ParamIDs::M::amount), 0.55f },
                             { ParamIDs::modSlot (3, ParamIDs::M::source), (float) ModSource::ModWheel },
                             { ParamIDs::modSlot (3, ParamIDs::M::destination), (float) ModDest::Sync },
                             { ParamIDs::modSlot (3, ParamIDs::M::amount), 0.5f } });
        m.insert (m.end(), { { ParamIDs::voiceMode, 1 }, { ParamIDs::glideTime, 40.0f }, { ParamIDs::glideMode, 1 } });
        effects (m, { false, 0, 0.3f, true, 375.0f, 0.3f, 0.16f, true, 0.5f, 1.8f, 0.55f, 0.13f });
        add ("Lead", "Sync Lead", "Solista de sierra con sincronización dura: la envolvente del filtro barre el ratio del esclavo al atacar (el 'rayo' de los leads clásicos) y la rueda lo abre más. Mono con glide.", m, ModDest::PWM, 0.6f, 2);
    }
    {
        // Coro vocal: sierras por el filtro Vowel (el cutoff elige la vocal; 890 Hz = A) y el LFO lo pasea despacio.
        ParamMap m;
        partial (m, 0, { 0, 0.5f, 5, 14.0f, 0.9f, 0, 0.0f, -12.0f, 0.0f },
                       { 5, 620.0f, 0.3f, 0.0f, 0.8f, 0.0f, 5.0f, 600.0f, 0.0f, 400.0f },
                       { 520.0f, 1200.0f, 0.92f, 1900.0f, 0.35f }, { 0, 0.22f, 0.3f, 1, 0.0f, 0.3f });
        partial (m, 1, { 2, 0.5f, 2, 8.0f, 0.7f, 12, 0.0f, -15.0f, 0.0f },
                       { 1, 1000.0f, 0.1f, 0.0f, 1.0f, 0.0f, 5.0f, 600.0f, 0.0f, 400.0f },
                       { 650.0f, 1200.0f, 0.9f, 1900.0f, 0.35f }, { 0, 0.22f, 0.3f, 1, 0.0f, 0.3f });
        effects (m, { true, 2, 0.5f, false, 375.0f, 0.3f, 0.18f, true, 0.8f, 4.0f, 0.5f, 0.28f });
        add ("Pad", "Vowel Choir", "Coro vocal sintético: sierras desafinadas por el filtro Vowel; el LFO pasea la vocal despacio (U-O-A-E) y Macro 1 la mueve a mano. Ensemble amplio.", m, ModDest::PWM, 0.6f, 2, 1.0f);
    }
    {
        // Poly con phaser (modo 3 del efecto de la celda del chorus): Rate y Fdbk son parámetros del efecto.
        ParamMap m;
        partial (m, 0, { 0, 0.5f, 2, 8.0f, 0.6f, 0, 0.0f, -12.0f, -0.1f },
                       { 0, 1500.0f, 0.2f, 0.35f, 0.6f, 0.4f, 2.0f, 700.0f, 0.35f, 350.0f },
                       { 2.0f, 900.0f, 0.75f, 350.0f, 0.55f }, { 0, 5.2f, 0.0f, 0, 0.0f, 0.3f });
        partial (m, 1, { 1, 0.45f, 1, 0.0f, 0.5f, 0, -6.0f, -14.0f, 0.1f },
                       { 0, 1500.0f, 0.2f, 0.35f, 0.6f, 0.4f, 2.0f, 700.0f, 0.35f, 350.0f },
                       { 2.0f, 900.0f, 0.75f, 350.0f, 0.55f }, { 0, 5.2f, 0.0f, 0, 0.0f, 0.3f });
        effects (m, { true, 3, 1.0f, false, 375.0f, 0.3f, 0.18f, true, 0.5f, 1.8f, 0.55f, 0.14f });
        m.insert (m.end(), { { ParamIDs::modRate, 0.35f }, { ParamIDs::modFeedback, 0.55f } });
        add ("Poly", "Phaser Poly", "Polisintetizador de sierra y pulso con phaser lento y realimentado: el barrido que mueve los acordes de balada. Rate y Fdbk en el panel de efectos.", m);
    }

    // ---- Ataque + cuerpo (D-071): una capa de transitorio corto (Modal, String, FM o ruido) sobre un cuerpo sostenido de Analog,
    //      como en los sintes de síntesis lineal (D-50, JD-800). Mismos motores, ningún mando nuevo. ----
    {
        // Ayudantes: capa Modal (percusión afinada) y capa FM con un solo trío de operadores.
        auto modalLayer = [] (ParamMap& m, int n, int type, float hard, float decay, float damp, float cutoff, float release, float level)
        {
            auto id = [n] (const char* x) { return ParamIDs::partial (n, x); };
            m.insert (m.end(), { { id (P::active), 1 }, { id (P::mode), 5 }, { id (P::level), level },
                                 { id (P::mdType), (float) type }, { id (P::mdHard), hard }, { id (P::mdDecay), decay },
                                 { id (P::mdDamp), damp }, { id (P::mdPos), 0.4f }, { id (P::mdMotRate), 5.0f }, { id (P::mdMotDepth), 0.0f },
                                 { id (P::fltType), 1 }, { id (P::fltCutoff), cutoff }, { id (P::fltRes), 0.05f }, { id (P::fltKey), 0.5f },
                                 { id (P::fltEnv), 0.0f }, { id (P::ampAttack), 1.0f }, { id (P::ampRelease), release }, { id (P::ampVel), 0.4f },
                                 { id (P::lfoDepth), 0.0f }, { id (P::lfoWheel), 0.0f } });
        };
        auto fmLayer = [] (ParamMap& m, int n, float level, float fb, std::array<std::array<float, 7>, 4> ops)
        {
            namespace FM = ParamIDs::P::FM;
            auto id = [n] (const juce::String& x) { return ParamIDs::partial (n, x); };
            m.insert (m.end(), { { id (P::active), 1 }, { id (P::mode), 2 }, { id (P::level), level },
                                 { id (P::fmAlg), 1 }, { id (P::fmFb), fb }, { id (P::fmKey), 0.3f },
                                 { id (P::fltType), 0 }, { id (P::fltCutoff), 20000.0f }, { id (P::fltRes), 0.0f }, { id (P::fltKey), 0.0f }, { id (P::fltEnv), 0.0f },
                                 { id (P::ampAttack), 1.0f }, { id (P::ampDecay), 800.0f }, { id (P::ampSustain), 1.0f }, { id (P::ampRelease), 250.0f }, { id (P::ampVel), 0.5f },
                                 { id (P::lfoWheel), 0.0f } });
            for (int k = 0; k < 4; ++k)
            {
                const auto& o = ops[(size_t) k];     // ratio, level, vel, attack, decay, sustain, release
                m.insert (m.end(), { { id (P::fmOp (k, FM::ratio)), o[0] }, { id (P::fmOp (k, FM::level)), o[1] }, { id (P::fmOp (k, FM::vel)), o[2] },
                                     { id (P::fmOp (k, FM::attack)), o[3] }, { id (P::fmOp (k, FM::decay)), o[4] }, { id (P::fmOp (k, FM::sustain)), o[5] },
                                     { id (P::fmOp (k, FM::release)), o[6] } });
            }
        };

        {   // Pad: golpe de campana (Modal) sobre un cuerpo de sierras lentas
            ParamMap m;
            modalLayer (m, 0, 2, 0.75f, 0.5f, 0.45f, 6000.0f, 500.0f, -6.0f);
            partial (m, 1, { 0, 0.5f, 3, 18.0f, 0.85f, 0, 0.0f, -12.0f, 0.0f },
                           { 0, 1500.0f, 0.12f, 0.2f, 0.5f, 0.1f, 40.0f, 900.0f, 0.5f, 800.0f },
                           { 420.0f, 1000.0f, 0.9f, 1500.0f, 0.4f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.2f });
            partial (m, 2, { 2, 0.5f, 1, 0.0f, 0.5f, 12, 0.0f, -17.0f, 0.0f },
                           { 1, 3500.0f, 0.1f, 0.0f, 0.8f, 0.0f, 5.0f, 600.0f, 0.0f, 400.0f },
                           { 520.0f, 1000.0f, 0.9f, 1500.0f, 0.3f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.2f });
            effects (m, { true, 2, 0.4f, false, 375.0f, 0.3f, 0.18f, true, 0.8f, 3.4f, 0.55f, 0.26f });
            add ("Pad", "Bell Attack Pad", "Golpe de campana de cristal sobre un cuerpo de sierras lentas: el ataque cae enseguida y queda el pad (capas de transitorio y cuerpo, como un D-50).", m, ModDest::PWM, 0.6f, 2);
        }
        {   // Pad: cuerda pulsada (String) sobre un cuerpo vocal (filtro Vowel)
            ParamMap m;
            stringPartial (m, 2, { 0.5f, 0.25f, 0.5f, 0.9f, 0.1f, 0.15f, 1, 3000.0f, 0.6f, 300.0f }, -12.0f);
            partial (m, 0, { 0, 0.5f, 5, 14.0f, 0.9f, 0, 0.0f, -12.0f, 0.0f },
                           { 5, 620.0f, 0.3f, 0.0f, 0.8f, 0.0f, 5.0f, 600.0f, 0.0f, 400.0f },
                           { 520.0f, 1200.0f, 0.92f, 1900.0f, 0.35f }, { 0, 0.22f, 0.3f, 1, 0.0f, 0.3f });
            partial (m, 1, { 2, 0.5f, 2, 8.0f, 0.7f, 12, 0.0f, -13.5f, 0.0f },
                           { 1, 1000.0f, 0.1f, 0.0f, 1.0f, 0.0f, 5.0f, 600.0f, 0.0f, 400.0f },
                           { 650.0f, 1200.0f, 0.9f, 1900.0f, 0.35f }, { 0, 0.22f, 0.3f, 1, 0.0f, 0.3f });
            effects (m, { true, 2, 0.45f, false, 375.0f, 0.3f, 0.18f, true, 0.75f, 3.6f, 0.5f, 0.26f });
            add ("Pad", "Pluck Choir", "Un punteo de cuerda abre cada nota sobre un coro vocal (filtro Vowel que sigue el teclado y un LFO lento): ataque definido y cuerpo de voces.", m, ModDest::PWM, 0.6f, 2);
        }
        {   // Lead: flauta de pan = cuerpo senoidal con vibrato tardío + soplido de ruido (Analog) al atacar
            ParamMap m;
            partial (m, 0, { 3, 0.5f, 1, 0.0f, 0.5f, 0, 0.0f, -10.0f, 0.0f },
                           { 1, 3500.0f, 0.1f, 0.15f, 0.6f, 0.2f, 5.0f, 250.0f, 0.2f, 200.0f },
                           { 55.0f, 400.0f, 0.9f, 220.0f, 0.5f }, { 0, 5.3f, 0.12f, 0, 350.0f, 0.35f });
            partial (m, 1, { 4, 0.5f, 1, 0.0f, 0.5f, 0, 0.0f, -22.0f, 0.0f },
                           { 3, 3200.0f, 0.35f, 0.0f, 1.0f, 0.0f, 5.0f, 600.0f, 0.0f, 400.0f },
                           { 1.0f, 140.0f, 0.0f, 80.0f, 0.5f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.0f });
            partial (m, 2, { 2, 0.5f, 1, 0.0f, 0.5f, 12, 0.0f, -23.0f, 0.0f },
                           { 1, 5000.0f, 0.1f, 0.0f, 0.8f, 0.0f, 5.0f, 600.0f, 0.0f, 400.0f },
                           { 70.0f, 400.0f, 0.85f, 200.0f, 0.5f }, { 0, 5.3f, 0.12f, 0, 350.0f, 0.35f });
            m.insert (m.end(), { { ParamIDs::voiceMode, 1 }, { ParamIDs::glideTime, 25.0f }, { ParamIDs::glideMode, 1 } });
            effects (m, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.6f, 2.0f, 0.55f, 0.2f });
            add ("Lead", "Pan Chiff", "Flauta de pan: cuerpo senoidal con vibrato que entra tarde y un soplido de ruido filtrado al atacar. Monofónica con glide corto.", m, ModDest::PWM, 0.6f, 2);
        }
        {   // Cuerdas: golpe de marimba (Modal) sobre un cuerpo de sierras
            ParamMap m;
            modalLayer (m, 0, 1, 0.7f, 0.35f, 0.5f, 5000.0f, 300.0f, -7.0f);
            partial (m, 1, { 0, 0.5f, 3, 16.0f, 0.9f, 0, 0.0f, -12.0f, 0.0f },
                           { 1, 2400.0f, 0.1f, 0.15f, 0.6f, 0.15f, 60.0f, 1000.0f, 0.5f, 700.0f },
                           { 250.0f, 1400.0f, 0.9f, 900.0f, 0.4f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.2f });
            partial (m, 2, { 0, 0.5f, 2, 12.0f, 0.8f, -12, 0.0f, -16.0f, 0.0f },
                           { 1, 1800.0f, 0.1f, 0.1f, 0.6f, 0.1f, 60.0f, 1000.0f, 0.5f, 700.0f },
                           { 300.0f, 1400.0f, 0.9f, 900.0f, 0.4f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.2f });
            effects (m, { true, 1, 0.45f, false, 375.0f, 0.3f, 0.18f, true, 0.7f, 2.6f, 0.5f, 0.2f });
            add ("Strings", "Struck Strings", "Cuerdas con un golpe de madera (marimba) al atacar: la nota arranca con un transitorio percusivo y se abre en un cuerpo de cuerdas con chorus.", m, ModDest::PWM, 0.6f, 2);
        }
        {   // Poly: transitorio de piano eléctrico FM sobre un colchón suave de sierras
            ParamMap m;
            fmLayer (m, 0, -6.0f, 0.0f, { { { 1.0f, 0.9f, 0.3f, 1.0f, 1400.0f, 0.0f, 250.0f }, { 1.0f, 0.42f, 0.8f, 1.0f, 900.0f, 0.0f, 250.0f },
                                            { 1.0f, 0.8f, 0.2f, 1.0f, 1200.0f, 0.0f, 250.0f }, { 14.0f, 0.34f, 0.9f, 1.0f, 140.0f, 0.0f, 120.0f } } });
            partial (m, 1, { 0, 0.5f, 3, 16.0f, 0.8f, 0, 0.0f, -14.0f, 0.0f },
                           { 0, 1000.0f, 0.1f, 0.15f, 0.6f, 0.1f, 40.0f, 900.0f, 0.6f, 900.0f },
                           { 500.0f, 1500.0f, 0.8f, 1500.0f, 0.4f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.2f });
            partial (m, 2, { 2, 0.5f, 1, 0.0f, 0.5f, 12, 0.0f, -19.0f, 0.0f },
                           { 1, 3000.0f, 0.1f, 0.0f, 0.8f, 0.0f, 5.0f, 600.0f, 0.0f, 400.0f },
                           { 550.0f, 1500.0f, 0.8f, 1500.0f, 0.3f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.2f });
            effects (m, { true, 0, 0.4f, false, 375.0f, 0.3f, 0.18f, true, 0.65f, 2.6f, 0.5f, 0.22f });
            add ("Poly", "Piano Pad", "Piano eléctrico FM que ataca y cae sobre un colchón de sierras suaves: la combinación de piano y cuerdas de los teclados de los 80.", m, ModDest::PWM, 0.6f, 2);
        }
    }

    // ---------------- DISTORSIÓN DE FASE (D-073) y DRIVE (D-072) ----------------
    {
        // Lead CZ: la onda "Reso" (pico de resonancia) cuya cantidad (Pulse W) barre la envolvente: la nota ataca con la
        // resonancia muy alta y se cierra hacia el seno. Mono con glide; Macro 2 abre la cantidad (PWM).
        ParamMap m;
        partial (m, 0, { 7, 0.08f, 2, 6.0f, 0.5f, 0, 0.0f, 0.0f, 0.0f },
                       { 0, 1100.0f, 0.05f, 0.0f, 0.9f, 0.3f, 3.0f, 450.0f, 0.5f, 200.0f },
                       { 4.0f, 350.0f, 0.9f, 220.0f, 0.45f }, { 0, 5.3f, 0.1f, 0, 500.0f, 0.3f });
        m.insert (m.end(), { { ParamIDs::modSlot (2, ParamIDs::M::source), (float) ModSource::FilterEnv },
                             { ParamIDs::modSlot (2, ParamIDs::M::destination), (float) ModDest::PWM },
                             { ParamIDs::modSlot (2, ParamIDs::M::amount), 1.0f },
                             { ParamIDs::modSlot (3, ParamIDs::M::source), (float) ModSource::Velocity },
                             { ParamIDs::modSlot (3, ParamIDs::M::destination), (float) ModDest::PWM },
                             { ParamIDs::modSlot (3, ParamIDs::M::amount), 0.35f } });
        m.insert (m.end(), { { ParamIDs::voiceMode, 1 }, { ParamIDs::glideTime, 35.0f }, { ParamIDs::glideMode, 1 } });
        effects (m, { true, 0, 0.3f, true, 360.0f, 0.3f, 0.15f, true, 0.5f, 1.8f, 0.55f, 0.14f });
        add ("Lead", "PD Reso Lead", "Lead de distorsión de fase (estilo Casio CZ): el pico de resonancia nace alto y se cierra con la envolvente, y la velocidad lo abre. Pulse W es la cantidad.", m, ModDest::PWM, 0.6f, 0, 1.0f);
    }
    {
        // Bajo CZ: onda PD Saw con la cantidad cayendo en cada nota (el "mordisco") y seno una octava abajo.
        ParamMap m;
        partial (m, 0, { 5, 0.1f, 1, 0.0f, 0.5f, 0, 0.0f, -4.0f, 0.0f },
                       { 1, 1800.0f, 0.1f, 0.0f, 0.5f, 0.2f, 1.0f, 250.0f, 0.2f, 100.0f },
                       { 1.0f, 380.0f, 0.65f, 90.0f, 0.5f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.2f });
        partial (m, 1, { 3, 0.5f, 1, 0.0f, 0.5f, -12, 0.0f, -8.0f, 0.0f },
                       { 1, 20000.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 250.0f, 0.2f, 100.0f },
                       { 1.0f, 380.0f, 0.65f, 90.0f, 0.5f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.2f });
        m.insert (m.end(), { { ParamIDs::modSlot (2, ParamIDs::M::source), (float) ModSource::FilterEnv },
                             { ParamIDs::modSlot (2, ParamIDs::M::destination), (float) ModDest::PWM },
                             { ParamIDs::modSlot (2, ParamIDs::M::amount), 0.9f } });
        m.insert (m.end(), { { ParamIDs::voiceMode, 1 } });
        effects (m, { true, 0, 0.25f, false, 375.0f, 0.3f, 0.15f, false, 0.4f, 1.2f, 0.5f, 0.1f });
        add ("Bass", "PD Bass", "Bajo de distorsión de fase: la onda se abre al atacar y se cierra hacia el seno, con un seno una octava abajo. Mono.", m, ModDest::PWM, 0.6f, 0);
    }
    {
        // Pluck CZ: onda de pulso PD que empieza abierta y se cierra en el decaimiento: el pluck de teclado digital de los 80.
        ParamMap m;
        partial (m, 0, { 6, 0.1f, 2, 7.0f, 0.6f, 0, 0.0f, -4.0f, 0.0f },
                       { 0, 2200.0f, 0.05f, 0.0f, 0.6f, 0.4f, 1.0f, 700.0f, 0.0f, 250.0f },
                       { 1.0f, 900.0f, 0.0f, 260.0f, 0.6f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.2f });
        m.insert (m.end(), { { ParamIDs::modSlot (2, ParamIDs::M::source), (float) ModSource::FilterEnv },
                             { ParamIDs::modSlot (2, ParamIDs::M::destination), (float) ModDest::PWM },
                             { ParamIDs::modSlot (2, ParamIDs::M::amount), 1.0f } });
        effects (m, { true, 1, 0.4f, false, 375.0f, 0.3f, 0.15f, true, 0.6f, 2.4f, 0.55f, 0.2f });
        add ("Pluck", "PD Pluck", "Pluck de teclado digital: onda de pulso de distorsión de fase que empieza brillante y se redondea al caer.", m, ModDest::PWM, 0.6f, 0, 1.0f);
    }
    {
        // Lead sucio: sierras en unison con el Drive del master al 55 %.
        ParamMap m;
        partial (m, 0, { 0, 0.5f, 3, 12.0f, 0.5f, 0, 0.0f, -6.0f, 0.0f },
                       { 0, 800.0f, 0.2f, 0.5f, 0.9f, 0.3f, 3.0f, 500.0f, 0.5f, 250.0f },
                       { 4.0f, 300.0f, 0.9f, 180.0f, 0.5f }, { 0, 5.4f, 0.1f, 0, 450.0f, 0.3f });
        m.insert (m.end(), { { ParamIDs::voiceMode, 1 }, { ParamIDs::glideTime, 30.0f }, { ParamIDs::glideMode, 1 }, { ParamIDs::drive, 0.55f } });
        effects (m, { false, 0, 0.3f, true, 375.0f, 0.3f, 0.16f, true, 0.5f, 1.6f, 0.5f, 0.12f });
        add ("Lead", "Drive Lead", "Lead de sierras con el Drive del master al 55 %: saturado pero con el filtro vivo. Mono con glide.", m, ModDest::PWM, 0.6f, 2, 1.0f);
    }
    {
        // Bajo con mordida: sierra + cuadrada grave y Drive al 50 %.
        ParamMap m;
        partial (m, 0, { 0, 0.5f, 2, 6.0f, 0.3f, 0, 0.0f, -5.0f, 0.0f },
                       { 0, 500.0f, 0.35f, 0.5f, 0.4f, 0.3f, 1.0f, 300.0f, 0.2f, 100.0f },
                       { 1.0f, 350.0f, 0.7f, 90.0f, 0.5f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.2f });
        partial (m, 1, { 1, 0.5f, 1, 0.0f, 0.5f, -12, 0.0f, -6.0f, 0.0f },
                       { 0, 400.0f, 0.2f, 0.3f, 0.4f, 0.2f, 1.0f, 250.0f, 0.2f, 100.0f },
                       { 1.0f, 350.0f, 0.7f, 90.0f, 0.5f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.2f });
        m.insert (m.end(), { { ParamIDs::voiceMode, 1 }, { ParamIDs::drive, 0.5f } });
        effects (m, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.15f, false, 0.4f, 1.2f, 0.5f, 0.1f });
        add ("Bass", "Drive Bass", "Bajo de sierra y cuadrada con el Drive del master al 50 %: más armónicos sin perder pegada. Mono.", m, ModDest::PWM, 0.6f, 2);
    }

    // ======================= D-074: más presets (mallets, pulsadas, órganos, clásicos, leads y bajos) =======================
    auto extra = [&out] (const char* extraId, float v) { out.back().params.push_back ({ extraId, v }); };
    auto extraP = [&out] (int n, const char* id, float v) { out.back().params.push_back ({ ParamIDs::partial (n, id), v }); };
    auto modalLayer2 = [] (ParamMap& m, int n, int type, float hard, float decay, float damp, float cutoff, float release, float level)
    {
        auto id = [n] (const char* x) { return ParamIDs::partial (n, x); };
        m.insert (m.end(), { { id (P::active), 1 }, { id (P::mode), 5 }, { id (P::level), level },
                             { id (P::mdType), (float) type }, { id (P::mdHard), hard }, { id (P::mdDecay), decay },
                             { id (P::mdDamp), damp }, { id (P::mdPos), 0.4f }, { id (P::mdMotRate), 5.0f }, { id (P::mdMotDepth), 0.0f },
                             { id (P::fltType), 1 }, { id (P::fltCutoff), cutoff }, { id (P::fltRes), 0.05f }, { id (P::fltKey), 0.5f },
                             { id (P::fltEnv), 0.0f }, { id (P::ampAttack), 1.0f }, { id (P::ampRelease), release }, { id (P::ampVel), 0.4f },
                             { id (P::lfoDepth), 0.0f }, { id (P::lfoWheel), 0.0f } });
    };
    auto fmLayer2 = [] (ParamMap& m, int n, float level, float fb, std::array<std::array<float, 7>, 4> ops)
    {
        namespace FM = ParamIDs::P::FM;
        auto id = [n] (const juce::String& x) { return ParamIDs::partial (n, x); };
        m.insert (m.end(), { { id (P::active), 1 }, { id (P::mode), 2 }, { id (P::level), level },
                             { id (P::fmAlg), 1 }, { id (P::fmFb), fb }, { id (P::fmKey), 0.3f },
                             { id (P::fltType), 0 }, { id (P::fltCutoff), 20000.0f }, { id (P::fltRes), 0.0f }, { id (P::fltKey), 0.0f }, { id (P::fltEnv), 0.0f },
                             { id (P::ampAttack), 1.0f }, { id (P::ampDecay), 800.0f }, { id (P::ampSustain), 1.0f }, { id (P::ampRelease), 250.0f }, { id (P::ampVel), 0.5f },
                             { id (P::lfoWheel), 0.0f } });
        for (int k = 0; k < 4; ++k)
        {
            const auto& o = ops[(size_t) k];
            m.insert (m.end(), { { id (P::fmOp (k, FM::ratio)), o[0] }, { id (P::fmOp (k, FM::level)), o[1] }, { id (P::fmOp (k, FM::vel)), o[2] },
                                 { id (P::fmOp (k, FM::attack)), o[3] }, { id (P::fmOp (k, FM::decay)), o[4] }, { id (P::fmOp (k, FM::sustain)), o[5] },
                                 { id (P::fmOp (k, FM::release)), o[6] } });
        }
    };
    // Macros de percusión afinada para los que no son de la categoría Mallet: Macro 1 = Timbre (baqueta / modos altos),
    // Macro 2 = filtro hacia oscuro hasta 4 octavas.
    auto malletMacros = [&out] ()
    {
        namespace M = ParamIDs::M;
        out.back().params.insert (out.back().params.end(), {
            { ParamIDs::modSlot (0, M::source), (float) ModSource::Macro1 }, { ParamIDs::modSlot (0, M::destination), (float) ModDest::Timbre },
            { ParamIDs::modSlot (0, M::amount), 1.0f },
            { ParamIDs::modSlot (1, M::source), (float) ModSource::Macro2 }, { ParamIDs::modSlot (1, M::destination), (float) ModDest::Cutoff },
            { ParamIDs::modSlot (1, M::amount), -1.0f } });
    };
    const lib::Fx dry { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, false, 0.3f, 1.0f, 0.5f, 0.05f };

    // ---- Mallet / percusión afinada ----
    mallet ("Glockenspiel", "Glockenspiel: láminas de acero muy agudas, baqueta dura y caída media.",
            { 2, 0.9f, 0.45f, 0.5f, 0.35f, 5.0f, 0.0f, 6000.0f, 900.0f }, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.6f, 2.2f, 0.6f, 0.18f });
    extraP (0, P::tune, 24);
    malletMacros();
    mallet ("Music Box", "Caja de música: peine metálico pequeño, seco y corto, afinado (modos armónicos, sin tercera menor de campana), con una sala suave.",
            { 0, 0.7f, 0.25f, 0.7f, 0.3f, 5.0f, 0.0f, 5000.0f, 500.0f }, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.45f, 1.8f, 0.55f, 0.14f });
    extraP (0, P::tune, 12);
    malletMacros();
    mallet ("Kalimba", "Kalimba: láminas de metal sobre caja de madera; seca, dulce y corta.",
            { 1, 0.35f, 0.4f, 0.55f, 0.3f, 5.0f, 0.0f, 4000.0f, 400.0f }, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.4f, 1.5f, 0.5f, 0.13f });
    extraP (0, P::tune, 12);
    mallet ("Steel Drum", "Steel drum: láminas metálicas con cuerpo, baqueta blanda y cola corta con sala de playa.",
            { 0, 0.75f, 0.5f, 0.45f, 0.55f, 5.0f, 0.0f, 4000.0f, 500.0f }, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.55f, 1.8f, 0.55f, 0.17f });
    malletMacros();
    mallet ("Xylophone", "Xilófono: madera dura, golpe seco y brillante, y caída muy corta.",
            { 1, 0.9f, 0.8f, 0.5f, 0.25f, 5.0f, 0.0f, 6000.0f, 300.0f }, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.35f, 1.2f, 0.5f, 0.1f });
    extraP (0, P::tune, 12);
    malletMacros();

    // ---- Pulsadas ----
    {
        ParamMap m;   // Mandolina: dos cuerdas por orden, ligeramente desafinadas
        stringPartial (m, 0, { 0.9f, 0.15f, 0.3f, 0.55f, 0.3f, 0.3f, 1, 5000.0f, 0.6f, 160.0f }, 0.0f);
        stringPartial (m, 1, { 0.9f, 0.17f, 0.3f, 0.55f, 0.3f, 0.3f, 1, 5000.0f, 0.6f, 160.0f }, -2.0f);
        m.push_back ({ ParamIDs::partial (1, P::fine), 8.0f });
        effects (m, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.4f, 1.4f, 0.55f, 0.14f });
        add ("Pluck", "Mandolin", "Mandolina: cuerdas dobles ligeramente desafinadas, púa seca y brillante.", m, ModDest::Timbre, 1.0f);
    }
    {
        ParamMap m;
        stringPartial (m, 0, { 0.45f, 0.2f, 0.7f, 0.4f, 0.15f, 0.2f, 1, 1500.0f, 0.9f, 70.0f }, 0.0f);
        effects (m, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.3f, 1.0f, 0.5f, 0.1f });
        add ("Pluck", "Muted Guitar", "Guitarra apagada con la palma: seca, grave y con muy poca cola (funk y reggae).", m, ModDest::Timbre, 1.0f);
    }
    {
        ParamMap m;
        stringPartial (m, 0, { 0.95f, 0.1f, 0.2f, 1.0f, 0.45f, 0.4f, 1, 4500.0f, 0.5f, 400.0f }, 0.0f);
        effects (m, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.55f, 2.2f, 0.55f, 0.2f });
        add ("Pluck", "Koto", "Koto: cuerda tensa pulsada con plectro, brillante y con algo de rigidez metálica.", m, ModDest::Timbre, 1.0f);
    }
    {
        ParamMap m;
        stringPartial (m, 0, { 0.9f, 0.1f, 0.25f, 0.5f, 0.5f, 0.5f, 1, 3500.0f, 0.5f, 120.0f }, 0.0f);
        effects (m, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.3f, 1.0f, 0.55f, 0.1f });
        add ("Pluck", "Banjo", "Banjo: cuerda de acero con parche, muy brillante, golpe nasal y caída rápida.", m, ModDest::Timbre, 1.0f);
    }
    {
        ParamMap m;   // Pizzicato de cuerdas: cuerda corta + octava, con ensemble
        stringPartial (m, 0, { 0.6f, 0.35f, 0.5f, 0.5f, 0.1f, 0.2f, 1, 3000.0f, 0.6f, 120.0f }, 0.0f);
        stringPartial (m, 1, { 0.6f, 0.35f, 0.5f, 0.45f, 0.1f, 0.2f, 1, 4500.0f, 0.6f, 100.0f }, -8.0f);
        m.push_back ({ ParamIDs::partial (1, P::tune), 12.0f });
        effects (m, { true, 2, 0.45f, false, 375.0f, 0.3f, 0.18f, true, 0.6f, 2.0f, 0.5f, 0.2f });
        add ("Strings", "Pizzicato Strings", "Cuerdas en pizzicato: nota corta con una octava más aguda y ensemble.", m, ModDest::Timbre, 1.0f);
    }

    // ---- Keys y órganos ----
    {
        ParamMap m;
        modalLayer2 (m, 0, 2, 0.6f, 0.5f, 0.6f, 6000.0f, 700.0f, 0.0f);
        m.push_back ({ ParamIDs::partial (0, P::tune), 12.0f });
        effects (m, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.55f, 2.2f, 0.6f, 0.18f });
        add ("Keys", "Celesta", "Celesta: láminas de acero suaves, dulces y con cola de sala.", m, ModDest::Timbre, 1.0f, 2);
        malletMacros();
    }
    {
        ParamMap m;
        modalLayer2 (m, 0, 2, 0.95f, 0.6f, 0.5f, 5000.0f, 350.0f, 0.0f);
        m.push_back ({ ParamIDs::partial (0, P::tune), 12.0f });
        m.push_back ({ ParamIDs::partial (0, P::fine), 18.0f });
        effects (m, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.3f, 1.0f, 0.55f, 0.1f });
        add ("Keys", "Toy Piano", "Piano de juguete: láminas pequeñas, algo desafinadas y duras, con un toque de lata.", m, ModDest::Timbre, 1.0f, 2);
        malletMacros();
    }
    {
        // Wah Clav: clavinet con filtro paso banda resonante; la rueda abre el wah y la velocidad también.
        ParamMap m;
        stringPartial (m, 0, { 0.85f, 0.05f, 0.3f, 0.55f, 0.1f, 0.2f, 1, 2600.0f, 0.5f, 60.0f }, 0.0f);
        m.insert (m.end(), { { ParamIDs::partial (0, P::fltRes), 0.2f }, { ParamIDs::partial (0, P::ampVel), 0.35f }, { ParamIDs::partial (0, P::lfoWheel), 0.0f },
                             { ParamIDs::modSlot (2, ParamIDs::M::source), (float) ModSource::ModWheel },
                             { ParamIDs::modSlot (2, ParamIDs::M::destination), (float) ModDest::Cutoff },
                             { ParamIDs::modSlot (2, ParamIDs::M::amount), 0.8f } });
        effects (m, { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.3f, 0.9f, 0.5f, 0.08f });
        add ("Keys", "Wah Clav", "Clavinet con wah: filtro paso bajo resonante que abre la rueda como un pedal de wah (prueba también con el Drive del master).", m, ModDest::Timbre, 1.0f);
    }
    organ ("Drive Organ", "Órgano de rock con el Drive del master al 50 % y el Leslie: saturado y con cuerpo; rueda arriba para el Leslie rápido.",
           { "888800000", 0, true, 0.5f, 6, 9000.0f }, { true, 2, 0.35f, 1.0f },
           { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.4f, 1.4f, 0.5f, 0.12f });
    extra (ParamIDs::drive, 0.5f);
    organ ("Pipe Organ", "Órgano de tubos de iglesia: registros altos de plenum, sin percusión ni Leslie y con una gran sala.",
           { "628735421", 0, false, 0.25f, 0, 9500.0f }, { false, 2, 0.2f, 1.0f },
           { false, 0, 0.3f, false, 375.0f, 0.3f, 0.18f, true, 0.9f, 4.5f, 0.45f, 0.3f });
    {
        ParamMap m;   // Combo organ: cuadrada con vibrato y octava aguda (Farfisa / Vox)
        partial (m, 0, { 1, 0.5f, 1, 0.0f, 0.5f, 0, 0.0f, 0.0f, 0.0f },
                       { 1, 1800.0f, 0.1f, 0.0f, 0.4f, 0.0f, 3.0f, 200.0f, 1.0f, 100.0f },
                       { 3.0f, 100.0f, 1.0f, 60.0f, 0.0f }, { 0, 6.0f, 0.12f, 0, 0.0f, 0.2f });
        partial (m, 1, { 0, 0.5f, 1, 0.0f, 0.5f, 12, 0.0f, -9.0f, 0.0f },
                       { 1, 1800.0f, 0.1f, 0.0f, 0.4f, 0.0f, 3.0f, 200.0f, 1.0f, 100.0f },
                       { 3.0f, 100.0f, 1.0f, 60.0f, 0.0f }, { 0, 6.0f, 0.12f, 0, 0.0f, 0.2f });
        effects (m, { true, 1, 0.4f, false, 375.0f, 0.3f, 0.18f, true, 0.4f, 1.4f, 0.5f, 0.12f });
        add ("Organ", "Combo Organ", "Órgano de combo de los 60: cuadrada con vibrato y octava aguda, seco y vivo (Farfisa / Vox).", m, ModDest::PWM, 0.6f, 2, 1.0f);
        // (la categoría Organ usa Macros de drawbars; este órgano es analógico: Macro 1 abre el filtro y Macro 2 lo cierra)
        out.back().params.insert (out.back().params.end(), {
            { ParamIDs::modSlot (0, ParamIDs::M::source), (float) ModSource::Macro1 }, { ParamIDs::modSlot (0, ParamIDs::M::destination), (float) ModDest::Cutoff },
            { ParamIDs::modSlot (0, ParamIDs::M::amount), 1.0f },
            { ParamIDs::modSlot (1, ParamIDs::M::source), (float) ModSource::Macro2 }, { ParamIDs::modSlot (1, ParamIDs::M::destination), (float) ModDest::Cutoff },
            { ParamIDs::modSlot (1, ParamIDs::M::amount), -0.5f } });
    }

    // ---- Clásicos 80-90 ----
    {
        ParamMap m;   // Juno Pad
        partial (m, 0, { 0, 0.5f, 5, 14.0f, 0.9f, 0, 0.0f, 0.0f, 0.0f },
                       { 0, 1800.0f, 0.1f, 0.2f, 0.85f, 0.15f, 300.0f, 900.0f, 0.5f, 700.0f },
                       { 350.0f, 900.0f, 0.9f, 700.0f, 0.4f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.3f });
        partial (m, 1, { 1, 0.5f, 1, 0.0f, 0.5f, 0, 0.0f, -7.0f, 0.0f },
                       { 0, 1800.0f, 0.1f, 0.2f, 1.0f, 0.15f, 300.0f, 900.0f, 0.5f, 700.0f },
                       { 350.0f, 900.0f, 0.9f, 700.0f, 0.4f }, { 0, 0.6f, 0.3f, 2, 0.0f, 0.3f });
        effects (m, { true, 2, 0.7f, false, 375.0f, 0.3f, 0.18f, true, 0.6f, 2.4f, 0.55f, 0.2f });
        add ("Pad", "Juno Pad", "Pad de sierra y pulso con el chorus ancho de los polisintes japoneses.", m);
    }
    {
        ParamMap m;   // Ensemble de cuerdas tipo Solina
        partial (m, 0, { 0, 0.5f, 5, 18.0f, 1.0f, 0, 0.0f, 0.0f, 0.0f },
                       { 1, 4200.0f, 0.05f, 0.0f, 0.5f, 0.1f, 5.0f, 600.0f, 0.0f, 400.0f },
                       { 450.0f, 1000.0f, 0.9f, 900.0f, 0.3f }, { 0, 5.2f, 0.06f, 0, 700.0f, 0.25f });
        effects (m, { true, 2, 0.85f, false, 375.0f, 0.3f, 0.18f, true, 0.65f, 2.6f, 0.45f, 0.22f });
        add ("Strings", "Ensemble Strings", "Cuerdas de ensemble tipo Solina: sierras desafinadas con el chorus doble muy abierto.", m, ModDest::PWM, 0.6f, 2);
    }
    {
        ParamMap m;   // Brass suave y pausado
        partial (m, 0, { 0, 0.5f, 3, 8.0f, 0.6f, 0, 0.0f, 0.0f, 0.0f },
                       { 0, 900.0f, 0.1f, 0.5f, 0.6f, 0.3f, 220.0f, 500.0f, 0.5f, 350.0f },
                       { 120.0f, 700.0f, 0.9f, 400.0f, 0.45f }, { 0, 5.2f, 0.06f, 0, 500.0f, 0.3f });
        effects (m, { true, 0, 0.35f, false, 375.0f, 0.3f, 0.18f, true, 0.55f, 2.0f, 0.5f, 0.15f });
        add ("Brass", "Soft Brass Pad", "Metales suaves de ataque lento: un colchón cálido que se abre con la fuerza.", m, ModDest::PWM, 0.6f, 2, 1.0f);
    }
    {
        ParamMap m;   // Sweep Pad: el LFO barre el filtro, con Phaser
        partial (m, 0, { 0, 0.5f, 4, 16.0f, 0.9f, 0, 0.0f, 0.0f, 0.0f },
                       { 0, 1000.0f, 0.3f, 0.0f, 0.6f, 0.1f, 5.0f, 600.0f, 0.5f, 500.0f },
                       { 500.0f, 1000.0f, 0.9f, 1200.0f, 0.4f }, { 0, 0.18f, 0.6f, 1, 0.0f, 0.3f });
        effects (m, { true, 3, 0.6f, false, 375.0f, 0.3f, 0.18f, true, 0.7f, 3.0f, 0.5f, 0.22f });
        m.insert (m.end(), { { ParamIDs::modRate, 0.15f }, { ParamIDs::modFeedback, 0.6f } });
        add ("Pad", "Sweep Pad", "Pad de sierras con el filtro barrido por un LFO lento y un Phaser: el movimiento eterno.", m, ModDest::PWM, 0.6f, 2, 1.0f);
    }
    {
        ParamMap m;   // Glass Pad: ataque de campana Modal + cuerpo FM etéreo
        modalLayer2 (m, 0, 2, 0.8f, 0.7f, 0.4f, 9000.0f, 1200.0f, -4.0f);
        fmLayer2 (m, 1, -6.0f, 0.1f, { { { 1.0f, 0.9f, 0.1f, 400.0f, 1200.0f, 1.0f, 900.0f },
                                          { 3.0f, 0.18f, 0.2f, 300.0f, 1500.0f, 0.5f, 900.0f },
                                          { 1.0f, 0.5f, 0.1f, 400.0f, 1200.0f, 1.0f, 900.0f },
                                          { 2.0f, 0.12f, 0.2f, 350.0f, 1500.0f, 0.4f, 900.0f } } });
        effects (m, { true, 2, 0.5f, false, 375.0f, 0.3f, 0.18f, true, 0.85f, 4.0f, 0.55f, 0.28f });
        add ("Pad", "Glass Pad", "Pad de cristal: golpe de campana sobre un cuerpo FM suave y brillante, con cola larga.", m, ModDest::PWM, 0.6f, 1);
    }
    {
        ParamMap m;   // Evolving PD Pad: la onda PD cambia sola con el LFO sobre Pulse W
        partial (m, 0, { 5, 0.3f, 3, 12.0f, 0.8f, 0, 0.0f, 0.0f, 0.0f },
                       { 0, 1500.0f, 0.1f, 0.0f, 0.6f, 0.1f, 5.0f, 600.0f, 0.5f, 600.0f },
                       { 700.0f, 1000.0f, 0.9f, 1600.0f, 0.4f }, { 0, 0.22f, 0.7f, 2, 0.0f, 0.3f });
        effects (m, { true, 2, 0.55f, false, 375.0f, 0.3f, 0.18f, true, 0.75f, 3.4f, 0.5f, 0.24f });
        add ("Pad", "Evolving PD Pad", "Pad de distorsión de fase que respira solo: el LFO mueve la cantidad (Pulse W) sin parar.", m, ModDest::PWM, 0.6f, 0);
    }

    // ---- Leads ----
    {
        ParamMap m;
        partial (m, 0, { 0, 0.5f, 2, 6.0f, 0.4f, 0, 0.0f, -3.0f, 0.0f },
                       { 0, 1400.0f, 0.3f, 0.45f, 0.6f, 0.3f, 3.0f, 450.0f, 0.4f, 200.0f },
                       { 3.0f, 300.0f, 0.95f, 160.0f, 0.4f }, { 0, 5.4f, 0.08f, 0, 450.0f, 0.3f });
        partial (m, 1, { 1, 0.5f, 1, 0.0f, 0.5f, -12, 0.0f, -6.0f, 0.0f },
                       { 0, 1100.0f, 0.3f, 0.45f, 0.6f, 0.3f, 3.0f, 450.0f, 0.4f, 200.0f },
                       { 3.0f, 300.0f, 0.95f, 160.0f, 0.4f }, { 0, 5.4f, 0.08f, 0, 450.0f, 0.3f });
        m.insert (m.end(), { { ParamIDs::voiceMode, 1 }, { ParamIDs::glideTime, 80.0f }, { ParamIDs::glideMode, 1 } });
        effects (m, { false, 0, 0.3f, true, 375.0f, 0.3f, 0.16f, true, 0.45f, 1.6f, 0.5f, 0.12f });
        add ("Lead", "Moog Lead", "Lead monofónico gordo: dos osciladores y una cuadrada grave por un filtro resonante. Glide largo.", m, ModDest::PWM, 0.6f, 0, 1.0f);
    }
    {
        ParamMap m;
        partial (m, 0, { 1, 0.5f, 2, 5.0f, 0.4f, 0, 0.0f, 0.0f, 0.0f },
                       { 1, 2000.0f, 0.15f, 0.2f, 0.7f, 0.3f, 3.0f, 400.0f, 0.5f, 200.0f },
                       { 3.0f, 250.0f, 0.95f, 140.0f, 0.4f }, { 0, 5.6f, 0.1f, 0, 400.0f, 0.3f });
        m.insert (m.end(), { { ParamIDs::voiceMode, 1 }, { ParamIDs::glideTime, 40.0f }, { ParamIDs::glideMode, 1 },
                             { ParamIDs::modSlot (2, ParamIDs::M::source), (float) ModSource::FilterEnv },
                             { ParamIDs::modSlot (2, ParamIDs::M::destination), (float) ModDest::PWM },
                             { ParamIDs::modSlot (2, ParamIDs::M::amount), -0.6f } });
        effects (m, { false, 0, 0.3f, true, 375.0f, 0.3f, 0.16f, true, 0.4f, 1.4f, 0.55f, 0.1f });
        add ("Lead", "Square Lead", "Lead de cuadrada con el ancho de pulso que se cierra en cada nota, vibrato y glide corto.", m, ModDest::PWM, 0.6f, 0, 1.0f);
    }
    {
        ParamMap m;
        partial (m, 0, { 2, 0.5f, 1, 0.0f, 0.5f, 0, 0.0f, 0.0f, 0.0f },
                       { 1, 1500.0f, 0.05f, 0.0f, 0.8f, 0.0f, 3.0f, 300.0f, 1.0f, 200.0f },
                       { 45.0f, 300.0f, 1.0f, 200.0f, 0.5f }, { 0, 5.0f, 0.1f, 0, 700.0f, 0.4f });
        m.insert (m.end(), { { ParamIDs::voiceMode, 1 }, { ParamIDs::glideTime, 60.0f }, { ParamIDs::glideMode, 1 } });
        effects (m, { false, 0, 0.3f, true, 420.0f, 0.3f, 0.14f, true, 0.6f, 2.4f, 0.5f, 0.2f });
        add ("Lead", "Sine Whistle", "Silbido de seno: un tono puro con vibrato que entra tarde, glide en legato y eco.", m, ModDest::PWM, 0.6f, 2, 1.0f);
    }
    {
        ParamMap m;   // X Files Whistle: silbido etéreo con eco largo (solo el sonido, sin melodía)
        partial (m, 0, { 2, 0.5f, 1, 0.0f, 0.5f, 0, 0.0f, -3.0f, 0.0f },
                       { 1, 1800.0f, 0.05f, 0.0f, 0.6f, 0.0f, 3.0f, 160.0f, 0.0f, 200.0f },
                       { 70.0f, 300.0f, 1.0f, 700.0f, 0.5f }, { 0, 5.3f, 0.14f, 0, 650.0f, 0.5f });
        partial (m, 1, { 3, 0.5f, 1, 0.0f, 0.5f, 12, 0.0f, -16.0f, 0.0f },
                       { 1, 4200.0f, 0.05f, 0.0f, 0.6f, 0.0f, 3.0f, 160.0f, 0.0f, 200.0f },
                       { 90.0f, 300.0f, 1.0f, 700.0f, 0.5f }, { 0, 5.3f, 0.14f, 0, 650.0f, 0.5f });
        partial (m, 2, { 4, 0.5f, 1, 0.0f, 0.5f, 0, 0.0f, -32.0f, 0.0f },
                       { 3, 3200.0f, 0.4f, 0.0f, 0.6f, 0.0f, 3.0f, 160.0f, 0.0f, 200.0f },
                       { 140.0f, 300.0f, 1.0f, 500.0f, 0.3f }, { 0, 5.3f, 0.0f, 0, 650.0f, 0.0f });
        m.insert (m.end(), { { ParamIDs::voiceMode, 1 }, { ParamIDs::glideTime, 90.0f }, { ParamIDs::glideMode, 1 },
                             { ParamIDs::modSlot (2, ParamIDs::M::source), (float) ModSource::FilterEnv },
                             { ParamIDs::modSlot (2, ParamIDs::M::destination), (float) ModDest::Pitch },
                             { ParamIDs::modSlot (2, ParamIDs::M::amount), -0.1f } });   // sube a la nota en ~150 ms
        effects (m, { true, 0, 0.16f, true, 450.0f, 0.5f, 0.32f, true, 0.8f, 4.5f, 0.45f, 0.32f });
        add ("Lead", "X Files Whistle", "Silbido etéreo: triangular con un seno agudo y un soplo, vibrato que entra tarde, glide en legato, eco y reverb largos.", m, ModDest::PWM, 0.6f, 2, 1.0f);
    }

    // ---- Bajos ----
    stringBass ("Slap Bass", "Bajo slap: cuerda golpeada con mucho ruido de ataque y rigidez, brillante y seco.", 0.95f, 0.08f, 0.3f, 0.5f, 0.65f, 4500.0f, 70.0f);
    {
        ParamMap m;   // Acid Bass
        partial (m, 0, { 0, 0.5f, 1, 0.0f, 0.5f, 0, 0.0f, 0.0f, 0.0f },
                       { 0, 380.0f, 0.75f, 0.8f, 0.3f, 0.4f, 1.0f, 190.0f, 0.0f, 80.0f },
                       { 1.0f, 400.0f, 0.75f, 70.0f, 0.5f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.2f });
        m.insert (m.end(), { { ParamIDs::voiceMode, 1 }, { ParamIDs::glideTime, 45.0f }, { ParamIDs::glideMode, 1 } });
        effects (m, { false, 0, 0.3f, true, 280.0f, 0.4f, 0.16f, false, 0.3f, 1.0f, 0.5f, 0.05f });
        add ("Bass", "Acid Bass", "Bajo ácido: sierra con filtro muy resonante y envolvente rápida; en legato desliza. Mono.", m, ModDest::PWM, 0.6f, 2, 1.0f);
    }
    {
        ParamMap m;   // Rubber Bass
        partial (m, 0, { 2, 0.5f, 1, 0.0f, 0.5f, 0, 0.0f, 0.0f, 0.0f },
                       { 0, 600.0f, 0.45f, 0.7f, 0.5f, 0.4f, 1.0f, 130.0f, 0.0f, 70.0f },
                       { 1.0f, 380.0f, 0.5f, 90.0f, 0.5f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.2f });
        partial (m, 1, { 1, 0.5f, 1, 0.0f, 0.5f, -12, 0.0f, -6.0f, 0.0f },
                       { 0, 400.0f, 0.3f, 0.5f, 0.5f, 0.3f, 1.0f, 130.0f, 0.0f, 70.0f },
                       { 1.0f, 380.0f, 0.5f, 90.0f, 0.5f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.2f });
        m.push_back ({ ParamIDs::voiceMode, 1 });
        effects (m, dry);
        add ("Bass", "Rubber Bass", "Bajo de goma: triangular con un golpe de filtro elástico y cuadrada una octava abajo. Mono.", m, ModDest::PWM, 0.6f, 0, 1.0f);
    }
    {
        ParamMap m;   // Sub Bass
        partial (m, 0, { 3, 0.5f, 1, 0.0f, 0.5f, 0, 0.0f, 0.0f, 0.0f },
                       { 1, 500.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 100.0f, 1.0f, 100.0f },
                       { 6.0f, 800.0f, 0.9f, 140.0f, 0.4f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.15f });
        partial (m, 1, { 0, 0.5f, 1, 0.0f, 0.5f, 0, 0.0f, -14.0f, 0.0f },
                       { 1, 500.0f, 0.0f, 0.0f, 0.8f, 0.0f, 1.0f, 100.0f, 1.0f, 100.0f },
                       { 6.0f, 600.0f, 0.8f, 120.0f, 0.4f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.15f });
        m.insert (m.end(), { { ParamIDs::voiceMode, 1 },
                             { ParamIDs::modSlot (2, ParamIDs::M::source), (float) ModSource::Key },
                             { ParamIDs::modSlot (2, ParamIDs::M::destination), (float) ModDest::Level },
                             { ParamIDs::modSlot (2, ParamIDs::M::amount), 0.8f } });
        effects (m, dry);
        add ("Bass", "Sub Bass", "Sub bajo de seno puro con un armónico suave una octava arriba: peso sin aristas. Mono.", m, ModDest::PWM, 0.6f, 2, 1.0f);
    }
    for (int g = 0; g < 2; ++g)
    {
        ParamMap m;   // 808 Bass: seno con una caída rápida de tono (envolvente del filtro → Pitch) y cola larga
        partial (m, 0, { 3, 0.5f, 1, 0.0f, 0.5f, 0, 0.0f, 0.0f, 0.0f },
                       { 1, 400.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 55.0f, 0.0f, 50.0f },
                       { 1.0f, 1800.0f, 0.15f, 160.0f, 0.3f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.1f });
        partial (m, 1, { 0, 0.5f, 1, 0.0f, 0.5f, 0, 0.0f, -16.0f, 0.0f },
                       { 1, 500.0f, 0.0f, 0.0f, 0.8f, 0.0f, 1.0f, 55.0f, 0.0f, 50.0f },
                       { 1.0f, 1800.0f, 0.15f, 160.0f, 0.3f }, { 0, 5.0f, 0.0f, 0, 0.0f, 0.1f });
        m.insert (m.end(), { { ParamIDs::modSlot (2, ParamIDs::M::source), (float) ModSource::FilterEnv },
                             { ParamIDs::modSlot (2, ParamIDs::M::destination), (float) ModDest::Pitch },
                             { ParamIDs::modSlot (2, ParamIDs::M::amount), 0.55f },
                             { ParamIDs::voiceMode, 1 }, { ParamIDs::glideTime, 70.0f }, { ParamIDs::glideMode, 1 },
                             { ParamIDs::drive, g == 0 ? 0.3f : 0.8f } });
        effects (m, dry);
        add ("Bass", g == 0 ? "808 Bass" : "808 Grit", g == 0 ? "Bajo 808: seno con caída rápida de tono al atacar y cola larga; en legato desliza. Drive suave para que se oiga en altavoces pequeños. Mono."
                                                      : "808 con el Drive al 80 %: el mismo bajo sucio y agresivo, listo para trap. Mono.", m, ModDest::PWM, 0.6f, 2, 1.0f);
    }

    return out;
}

// Volumen del acorde de referencia (Do3-Mi3-Sol3, v100) en LUFS a corto plazo.
float chordLufs (const ParamMap& params, const juce::File& file, double sr, int block)
{
    const auto r = renderScenario ({ { 0.05, on (48, 100) }, { 0.05, on (52, 100) }, { 0.05, on (55, 100) },
                                     { 3.0, off (48) }, { 3.0, off (52) }, { 3.0, off (55) } }, 3.2, params, file, sr, block);
    // Sonoridad percibida: el máximo de la sonoridad momentánea (400 ms) durante el acorde.
    // Vale igual para sonidos sostenidos y para los que caen (cuerdas, pianos).
    dsp::LoudnessMeter meter;
    meter.prepare (sr);
    float best = -100.0f;
    const int hop = (int) (0.1 * sr);
    for (int pos = 0; pos + hop <= (int) (3.0 * sr); pos += hop)
    {
        meter.process (r.audio.getReadPointer (0, pos), r.audio.getReadPointer (1, pos), hop);
        if (pos >= (int) (0.4 * sr))
            best = juce::jmax (best, meter.getMomentaryLufs());
    }
    return best;
}

// Pianos, pianos eléctricos y campana FM (Fases 5–7) como presets de fábrica.
// Mismos ajustes que los presets de prueba que el usuario validó; se añaden el nivel
// (para el ajuste de volumen) y las macros: Macro 1 abre el filtro, Macro 2 lo cierra.
std::vector<LibraryPreset> buildKeysLibrary()
{
    namespace P = ParamIDs::P;
    namespace M = ParamIDs::M;
    std::vector<LibraryPreset> out;
    // Macro 1 = Brillo por Timbre (agudos del piano / índice FM), Macro 2 = Color: el filtro hacia oscuro, hasta 4 octavas (D-056).
    auto add = [&out] (const char* cat, const char* name, const char* desc, ParamMap m, float ampVel = -1.0f)
    {
        const auto p1 = [] (const char* s) { return ParamIDs::partial (0, s); };
        m.push_back ({ p1 (P::active), 1.0f });
        m.push_back ({ p1 (P::level), 0.0f });
        if (ampVel >= 0.0f)
            m.push_back ({ p1 (P::ampVel), ampVel });
        m.insert (m.end(), {
            { ParamIDs::modSlot (0, M::source), (float) ModSource::Macro1 }, { ParamIDs::modSlot (0, M::destination), (float) ModDest::Timbre },
            { ParamIDs::modSlot (0, M::amount), 0.5f },
            { ParamIDs::modSlot (1, M::source), (float) ModSource::Macro2 }, { ParamIDs::modSlot (1, M::destination), (float) ModDest::Cutoff },
            { ParamIDs::modSlot (1, M::amount), -1.0f } });
        out.push_back ({ cat, name, juce::String::fromUTF8 (desc), std::move (m) });
    };
    const auto pianos = buildPianoPresets();
    const auto eps = buildEPianoPresets();
    const auto fms = buildFmPresets();
    // Fase 12 (D-061, referencia: un Steinway B de estudio): resonancia por simpatía y del pedal,
    // sala propia, más anchura y casi sin golpe de martillo (el usuario quiere el sonido, no la mecánica).
    auto withSpace = [] (ParamMap m, ParamMap extra) { m.insert (m.end(), extra.begin(), extra.end()); return m; };
    namespace PP = ParamIDs::P;
    const auto p0 = [] (const char* x) { return ParamIDs::partial (0, x); };
    const auto grand = withSpace (pianos[0].params, {
        { p0 (PP::pnDecay), 1.2f }, { p0 (PP::pnDetune), 1.5f }, { p0 (PP::pnThump), 0.12f }, { p0 (PP::pnBody), 0.55f },
        { p0 (PP::pnWidth), 0.65f }, { p0 (PP::pnReso), 0.6f }, { p0 (PP::pnRoom), 0.5f }, { p0 (PP::ampRelease), 320.0f },
        { ParamIDs::reverbOn, 1.0f }, { ParamIDs::reverbSize, 0.7f }, { ParamIDs::reverbDecay, 2.4f },
        { ParamIDs::reverbTone, 0.55f }, { ParamIDs::reverbMix, 0.17f } });
    add ("Piano", "Grand Piano", "Piano de cola grande: cuerdas que resuenan con el pedal, sala propia y cola amplia.", grand);
    add ("Piano", "Felt Piano", "Piano con fieltro: suave, cálido e íntimo, con algo de resonancia.",
         withSpace (pianos[1].params, { { p0 (PP::pnThump), 0.45f }, { p0 (PP::pnReso), 0.45f }, { p0 (PP::pnRoom), 0.35f } }));
    add ("Piano", "Upright Piano", "Piano vertical: más directo, con su desafinación de pared y una sala pequeña.",
         withSpace (pianos[2].params, { { p0 (PP::pnThump), 0.3f }, { p0 (PP::pnReso), 0.35f }, { p0 (PP::pnRoom), 0.3f } }));
    // Piano al revés (idea del usuario a partir del Ravel): cada nota crece hasta el ataque y se corta al soltar.
    add ("Piano", "Reverse Piano", "Piano al revés: mezcla del 80 % con el piano normal; la nota y su cola crecen en 0,8 s y se cortan al soltar; sala grande.",
         withSpace (grand, { { p0 (PP::pnRevMix), 0.8f }, { p0 (PP::pnRevLen), 0.8f }, { p0 (PP::ampRelease), 90.0f },
                             { ParamIDs::reverbSize, 0.85f }, { ParamIDs::reverbDecay, 3.5f }, { ParamIDs::reverbMix, 0.3f } }));
    // Los pianos eléctricos ya cambian mucho de color con la velocidad: Amp > Velocity al 70 % deja pp→ff < 30 dB.
    {
        // Más pegada (pedido por el usuario): algo más de "ding" de ataque y de mordida, y menos
        // diferencia entre tocar flojo y fuerte, para que a velocidad media no se quede corto.
        auto tine = eps[0].params;
        tine.insert (tine.end(), { { ParamIDs::partial (0, P::epBell), 0.6f }, { ParamIDs::partial (0, P::epBark), 0.55f },
                                   { ParamIDs::partial (0, P::epTone), 0.55f } });
        add ("E.Piano", "Tine EP", "Piano eléctrico de púa con pegada: ataque claro y muerde al apretar.", tine, 0.5f);
    }
    add ("E.Piano", "Suitcase EP", "Púa con trémolo estéreo de maleta.", eps[1].params, 0.65f);
    {
        // Reed rehecho (Fase 12): pastilla electrostática, preamplificador y caja de altavoz pequeño.
        // Más mordida (Bark) y trémolo de amplitud como el de un 200A; la caja ya da el color nasal.
        auto reed = eps[2].params;
        reed.insert (reed.end(), { { ParamIDs::partial (0, P::epBell), 0.4f }, { ParamIDs::partial (0, P::epBark), 0.6f },
                                   { ParamIDs::partial (0, P::epTone), 0.5f }, { ParamIDs::partial (0, P::epTremRate), 5.4f },
                                   { ParamIDs::partial (0, P::epTremDepth), 0.3f } });
        add ("E.Piano", "Reed EP", "Piano de lengüeta tipo Wurlitzer: nasal, con caja de altavoz, gruñe al apretar y respira con el trémolo.", reed, 0.7f);
    }
    // ---- D-074: más pianos y pianos eléctricos (Drive, Phaser y Chorus del master) ----
    {
        auto reedBase = eps[2].params;
        reedBase.insert (reedBase.end(), { { ParamIDs::partial (0, P::epBell), 0.4f }, { ParamIDs::partial (0, P::epBark), 0.75f },
                                           { ParamIDs::partial (0, P::epTone), 0.5f }, { ParamIDs::partial (0, P::epTremRate), 5.4f },
                                           { ParamIDs::partial (0, P::epTremDepth), 0.35f }, { ParamIDs::drive, 0.45f } });
        add ("E.Piano", "Overdriven Wurly", "Piano de lengüeta con el Drive del master al 45 %: el Wurlitzer saturado de los directos.", reedBase, 0.7f);

        auto phaseRhodes = eps[0].params;
        phaseRhodes.insert (phaseRhodes.end(), { { ParamIDs::partial (0, P::epBell), 0.5f }, { ParamIDs::partial (0, P::epBark), 0.35f },
                                                 { ParamIDs::partial (0, P::epTone), 0.5f },
                                                 { ParamIDs::chorusOn, 1.0f }, { ParamIDs::chorusMode, 3.0f }, { ParamIDs::chorusMix, 0.55f },
                                                 { ParamIDs::modRate, 0.45f }, { ParamIDs::modFeedback, 0.5f },
                                                 { ParamIDs::reverbOn, 1.0f }, { ParamIDs::reverbSize, 0.5f }, { ParamIDs::reverbDecay, 1.8f },
                                                 { ParamIDs::reverbTone, 0.5f }, { ParamIDs::reverbMix, 0.14f } });
        add ("E.Piano", "Phaser Rhodes", "Piano de púa con Phaser lento: el Rhodes de balada setentera.", phaseRhodes, 0.55f);

        auto dyno = eps[0].params;
        dyno.insert (dyno.end(), { { ParamIDs::partial (0, P::epBell), 0.85f }, { ParamIDs::partial (0, P::epBark), 0.3f },
                                   { ParamIDs::partial (0, P::epTone), 0.7f },
                                   { ParamIDs::chorusOn, 1.0f }, { ParamIDs::chorusMode, 0.0f }, { ParamIDs::chorusMix, 0.5f },
                                   { ParamIDs::reverbOn, 1.0f }, { ParamIDs::reverbSize, 0.55f }, { ParamIDs::reverbDecay, 2.0f },
                                   { ParamIDs::reverbTone, 0.6f }, { ParamIDs::reverbMix, 0.16f } });
        add ("E.Piano", "Dyno Tines", "Piano de púa brillante, con el campanilleo de las púas y chorus: el sonido limpio de los 80.", dyno, 0.5f);

        // Pianos con otro carácter
        auto honky = withSpace (pianos[2].params, { { p0 (PP::pnDetune), 9.0f }, { p0 (PP::pnThump), 0.5f }, { p0 (PP::pnReso), 0.1f },
                                                    { p0 (PP::pnRoom), 0.1f }, { p0 (PP::pnBody), 0.25f },
                                                    { ParamIDs::reverbOn, 0.0f } });
        add ("Piano", "Honky-tonk", "Piano de taberna: cuerdas muy desafinadas entre sí, directo y casi sin sala.", honky);
        auto dark = withSpace (grand, { { p0 (PP::pnRevMix), 0.35f }, { p0 (PP::pnRevLen), 1.2f }, { p0 (PP::pnThump), 0.05f },
                                        { p0 (PP::pnBody), 0.8f }, { p0 (PP::pnReso), 0.8f }, { p0 (PP::pnRoom), 0.75f },
                                        { ParamIDs::reverbSize, 0.9f }, { ParamIDs::reverbDecay, 4.2f }, { ParamIDs::reverbTone, 0.35f },
                                        { ParamIDs::reverbMix, 0.32f } });
        add ("Piano", "Dark Cinematic Piano", "Piano oscuro y grande para bandas sonoras: algo de reverse mezclado y una cola larga.", dark);
    }
    add ("E.Piano", "FM E.Piano", "Piano eléctrico FM de los 80, con chorus.", fms[0].params, 0.6f);
    add ("Mallet", "Crystal Bell", "Campana de cristal FM: inarmónica y larga.", fms[1].params);
    return out;
}

// --loudness carpeta: volumen al tocar de verdad (un acorde en cada mano, a ff) frente al acorde de referencia, con Master a 0 dB.
static float lastShort = 0.0f, lastM1s = 0.0f;
float playLoudness (const juce::File& file, int vel, double sr, int block, float* limiterDb = nullptr, float* peakDb = nullptr)
{
    std::vector<Event> ev;
    for (int n : { 36, 43, 48, 64, 67, 72 }) ev.push_back ({ 0.05, on (n, vel) });
    for (int n : { 36, 43, 48, 64, 67, 72 }) ev.push_back ({ 3.0, off (n) });
    const auto r = renderScenario (ev, 3.2, {}, file, sr, block);
    dsp::LoudnessMeter meter;
    meter.prepare (sr);
    float best = -100.0f;
    const int hop = (int) (0.1 * sr);
    for (int pos = 0; pos + hop <= (int) (3.0 * sr); pos += hop)
    {
        meter.process (r.audio.getReadPointer (0, pos), r.audio.getReadPointer (1, pos), hop);
        if (pos >= (int) (0.4 * sr))
            best = juce::jmax (best, meter.getMomentaryLufs());
        if (pos + hop >= (int) (1.0 * sr) && pos < (int) (1.0 * sr)) lastM1s = meter.getMomentaryLufs();
    }
    lastShort = meter.getShortTermLufs();   // lo que marca la «S» de la barra de estado tras 3 s de acorde sostenido
    if (limiterDb != nullptr) *limiterDb = r.maxLimiterDb;
    if (peakDb != nullptr) *peakDb = db (r.peak());
    return best;
}

int measureLoudness (const juce::File& root, double sr, int block)
{
    if (const auto only = juce::SystemStats::getEnvironmentVariable ("RK61_VELS", {}); only.isNotEmpty())
    {
        // RK61_VELS="60,80,100,127" con RK61_ONLY="Nombre1,Nombre2": pico, limitador y M máximo de un acorde por mano a cada velocidad.
        const auto names = "," + juce::SystemStats::getEnvironmentVariable ("RK61_ONLY", {}) + ",";
        for (const auto& f : root.findChildFiles (juce::File::findFiles, true, "*.zpreset"))
        {
            if (names.length() > 2 && ! names.contains ("," + f.getFileNameWithoutExtension() + ","))
                continue;
            for (const auto& vs : juce::StringArray::fromTokens (only, ",", ""))
            {
                float lim = 0, pk = 0;
                const float m = playLoudness (f, vs.getIntValue(), sr, block, &lim, &pk);
                std::cout << f.getFileNameWithoutExtension() << " | v" << vs << " | pico " << juce::String (pk, 1) << " dBFS | limitador " << juce::String (lim, 1)
                          << " dB | M max " << juce::String (m, 1) << " | M@1s " << juce::String (lastM1s, 1) << "\n";
            }
        }
        return 0;
    }
    std::cout << "categoria/preset | referencia (3 notas v100) | 2 manos v100 | 2 manos v120 (ff) | limitador ff | pico ff\n";
    for (const auto& f : root.findChildFiles (juce::File::findFiles, true, "*.zpreset"))
    {
        float lim = 0, pk = 0, lim100 = 0;
        const float ref = chordLufs ({}, f, sr, block);
        const float p100 = playLoudness (f, 100, sr, block, &lim100);
        const float p120 = playLoudness (f, 120, sr, block, &lim, &pk);
        std::cout << f.getParentDirectory().getFileName() << "/" << f.getFileNameWithoutExtension() << " | " << juce::String (ref, 1) << " | "
                  << juce::String (p100, 1) << " | " << juce::String (p120, 1) << " | " << juce::String (lim, 1) << " | " << juce::String (pk, 1) << " | " << juce::String (lastM1s, 1) << " | " << juce::String (lastShort, 1) << "\n";
    }
    return 0;
}

int makeLibrary (const juce::File& root, double sr, int block, const juce::File& levelIn = {})
{
    constexpr float targetLufs = -18.0f;
    // Margen del limitador en el caso extremo (8 notas a ff con pedal). Antes 5 dB: los pianos y los golpes de orquesta quedaban hasta 6 dB
    // por debajo de -18 LUFS. Ahora el volumen manda (D-078): como mucho 11 dB en ese caso, que casi nunca se da al tocar.
    constexpr float limiterMargin = 11.0f;
    constexpr float playLimiterMax = 1.0f;   // limitador máximo tocando un acorde por mano a v90 (un ff real en el GO:KEYS 3)
    const juce::String partialLevelIds[] = { ParamIDs::partial (0, ParamIDs::P::level), ParamIDs::partial (1, ParamIDs::P::level),
                                             ParamIDs::partial (2, ParamIDs::P::level), ParamIDs::partial (3, ParamIDs::P::level) };
    Checker checker;
    juce::String report;
    report << juce::String::fromUTF8 ("# Control de calidad — librería de fábrica\n\n")
           << "Generado por `rk61_render --make-library`. Objetivo de volumen: " << targetLufs << juce::String::fromUTF8 (" LUFS, máximo de la sonoridad momentánea del acorde Do3-Mi3-Sol3 (v100).\n\n")
           << juce::String::fromUTF8 ("| Categoría | Preset | LUFS | Registro (dB) | pp→ff (dB) | 8 notas ff + pedal | CPU | Macro 1 | Macro 2 |\n")
           << "| :--- | :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |\n";

    auto library = buildKeysLibrary();
    for (auto& lp : buildSynth80sLibrary())
        library.push_back (lp);
    // Presets hechos a mano o venidos del conversor JSON (no salen del generador): cualquier .zpreset de la carpeta de destino que el
    // generador no produzca se lee y se nivela igual que los demás, así una regeneración no los pierde ni los saca del informe.
    {
        std::set<juce::String> generated;
        for (const auto& lp : library) generated.insert (lp.category + "/" + lp.name);
        auto handFiles = root.findChildFiles (juce::File::findFiles, true, "*.zpreset");
        std::sort (handFiles.begin(), handFiles.end(), [] (const juce::File& x, const juce::File& y) { return x.getFullPathName() < y.getFullPathName(); });
        for (const auto& f : handFiles)
            if (auto xml = juce::XmlDocument::parse (f))
                if (auto* state = xml->getChildByName ("RK61_STATE"))
                {
                    LibraryPreset lp;
                    lp.category = xml->getStringAttribute ("category");
                    lp.name = xml->getStringAttribute ("name", f.getFileNameWithoutExtension());
                    if (lp.category.isEmpty() || generated.count (lp.category + "/" + lp.name) > 0)
                        continue;
                    for (auto* e : state->getChildIterator())
                        if (e->hasAttribute ("id") && e->hasAttribute ("value"))
                            lp.params.push_back ({ e->getStringAttribute ("id"), (float) e->getDoubleAttribute ("value") });
                    library.push_back (lp);
                }
    }
    // --level <entrada> <salida>: nivela los .zpreset de otra carpeta (p. ej. los que salen del conversor JSON) con las mismas reglas
    // y los guarda en <salida>/<categoría>/. No toca la librería ni CONTROL_CALIDAD.md.
    if (levelIn.isDirectory())
    {
        library.clear();
        for (const auto& f : levelIn.findChildFiles (juce::File::findFiles, true, "*.zpreset"))
            if (auto xml = juce::XmlDocument::parse (f))
                if (auto* state = xml->getChildByName ("RK61_STATE"))
                {
                    LibraryPreset lp;
                    lp.category = xml->getStringAttribute ("category", "User");
                    lp.name = xml->getStringAttribute ("name", f.getFileNameWithoutExtension());
                    for (auto* e : state->getChildIterator())
                        if (e->hasAttribute ("id") && e->hasAttribute ("value"))
                            lp.params.push_back ({ e->getStringAttribute ("id"), (float) e->getDoubleAttribute ("value") });
                    library.push_back (lp);
                }
    }
    // RK61_ONLY="Nombre 1,Nombre 2": solo procesa esos presets (para afinar unos pocos sin esperar a toda la librería;
    // en ese caso no se reescribe CONTROL_CALIDAD.md).
    const auto onlyNames = "," + juce::SystemStats::getEnvironmentVariable ("RK61_ONLY", {}) + ",";
    const bool filtered = onlyNames.length() > 2 || levelIn.isDirectory();
    for (auto lp : library)
    {
        if (onlyNames.length() > 2 && ! onlyNames.contains ("," + lp.name + ","))
            continue;
        std::vector<std::pair<juce::String, float>> inactiveLevels;   // --level: las capas apagadas conservan su nivel
        if (levelIn.isDirectory())
            for (int n = 0; n < 4; ++n)
            {
                bool active = true; float lv = 0.0f;
                for (auto& [id, v] : lp.params) { if (id == ParamIDs::partial (n, ParamIDs::P::active)) active = v > 0.5f; if (id == partialLevelIds[n]) lv = v; }
                if (! active) inactiveLevels.push_back ({ partialLevelIds[n], lv });
            }
        // 1. Ajuste automático de volumen: mueve el nivel de todas las capas activas.
        for (int pass = 0; pass < 8; ++pass)
        {
            const float delta = targetLufs - chordLufs (lp.params, {}, sr, block);
            if (std::abs (delta) < 0.1f) break;
            for (auto& [id, v] : lp.params)
                if (std::any_of (std::begin (partialLevelIds), std::end (partialLevelIds), [&id] (const juce::String& l) { return l == id; }))
                    v = juce::jlimit (-60.0f, 6.0f, v + delta);
        }

        // 1b. Margen para tocar fuerte: si el caso extremo (acorde denso a ff con pedal) haría trabajar
        //     al limitador más de 5 dB, se baja el nivel lo justo (los pianos tienen mucha dinámica).
        //     Antes eran 2,5 dB: los pianos quedaban hasta 8 dB más bajos que el resto (D-056, revisado).
        {
            const bool fewNotes = lp.category == "Bass" || lp.category == "Mallet";
            const std::vector<int> dn = fewNotes ? std::vector<int> { 36, 43, 48, 55 } : std::vector<int> { 36, 43, 48, 52, 55, 60, 64, 67 };
            for (int pass = 0; pass < 4; ++pass)
            {
                std::vector<Event> dense { { 0.01, cc (64, 127) } };
                for (int n : dn) dense.push_back ({ 0.05, on (n, 127) });
                const float gr = renderScenario (dense, 3.0, lp.params, {}, sr, block).maxLimiterDb;
                const float limMax = limiterMargin;
                if (gr <= limMax) break;
                for (auto& [id, v] : lp.params)
                    if (std::any_of (std::begin (partialLevelIds), std::end (partialLevelIds), [&id] (const juce::String& l) { return l == id; }))
                        v = juce::jlimit (-60.0f, 6.0f, v - (gr - (limMax - 0.5f)));
                lp.headroomCut += gr - (limMax - 0.5f);
            }
        }

        // 1c. Tocando de verdad (un acorde en cada mano a v90) el limitador no debe pasar de 1 dB: si pasa, se baja el nivel lo justo (D-078).
        {
            const std::vector<int> hands { 36, 43, 48, 64, 67, 72 };
            for (int pass = 0; pass < 4; ++pass)
            {
                std::vector<Event> play;
                for (int n : hands) play.push_back ({ 0.05, on (n, 90) });
                const float gr = renderScenario (play, 3.0, lp.params, {}, sr, block).maxLimiterDb;
                if (gr <= playLimiterMax) break;
                for (auto& [id, v] : lp.params)
                    if (std::any_of (std::begin (partialLevelIds), std::end (partialLevelIds), [&id] (const juce::String& l) { return l == id; }))
                        v = juce::jlimit (-60.0f, 6.0f, v - (gr - (playLimiterMax - 0.3f)));
                lp.headroomCut += gr - (playLimiterMax - 0.3f);
            }
        }

        for (auto& [lid, lv] : inactiveLevels)
            for (auto& [id, v] : lp.params) if (id == lid) v = lv;
        // 2. Guardar.
        const auto folder = root.getChildFile (lp.category);
        folder.createDirectory();
        const auto file = folder.getChildFile (lp.name + ".zpreset");
        {
            PluginProcessor proc;
            for (auto& [id, value] : lp.params)
            {
                auto* prm = proc.getState().getParameter (id);
                if (prm == nullptr) continue;   // id desconocido: se ignora, como al cargar un preset
                prm->setValueNotifyingHost (prm->convertTo0to1 (value));
            }
            checker.expect (proc.getPresetManager().savePreset (file), lp.category + "/" + lp.name);
        }
        // Categoría dentro del archivo: el banco de fábrica la lee para el menú por categorías.
        if (auto xml = juce::XmlDocument::parse (file))
        {
            xml->setAttribute ("category", lp.category);
            xml->writeTo (file);
        }

        // 3. Control de calidad desde el archivo guardado.
        const float lufs = chordLufs ({}, file, sr, block);

        // Registro: Do2 … Do7 (las 61 teclas del GO:KEYS 3), v100.
        const int notes[] = { 36, 48, 60, 72, 84, 96 };
        // Piano al revés: cada nota se mantiene hasta pasar su máximo (Length + 0,3 s).
        float revLen = 0.0f, revMix = 0.0f;
        for (auto& [pidName, v] : lp.params)
        {
            if (pidName == ParamIDs::partial (0, ParamIDs::P::pnRevLen)) revLen = v;
            if (pidName == ParamIDs::partial (0, ParamIDs::P::pnRevMix)) revMix = v;
        }
        const double hold = revMix > 0.5f ? juce::jmax (1.5, (double) revLen + 0.4) : 1.5, step = hold + 0.3;
        std::vector<Event> ev;
        for (int i = 0; i < 6; ++i) { ev.push_back ({ 0.05 + i * step, on (notes[i], 100) }); ev.push_back ({ 0.05 + hold + i * step, off (notes[i]) }); }
        const auto reg = renderScenario (ev, 6.0 * step + 0.5, {}, file, sr, block);
        float lo = 1e9f, hi = -1e9f;
        for (int i = 0; i < 6; ++i)
        {
            // Nivel de la nota: el máximo RMS en ventanas de 100 ms (vale para pads lentos y cuerdas que caen).
            float best = 0.0f;
            for (double t = 0.0; t < hold - 0.1; t += 0.1)
                best = juce::jmax (best, reg.rms (0.05 + i * step + t, 0.05 + i * step + t + 0.1));
            const float d = db (best);
            std::cout << "      [info] " << notes[i] << ": " << juce::String (d, 1) << " dB\n";
            lo = juce::jmin (lo, d); hi = juce::jmax (hi, d);
        }

        // Dinámica: Do4 a v30 frente a v120.
        const auto dyn = renderScenario ({ { 0.05, on (60, 30) }, { 1.3, off (60) }, { 2.05, on (60, 120) }, { 3.3, off (60) } }, 4.0, {}, file, sr, block);
        const float dynRange = db (dyn.rms (2.7, 3.25)) - db (dyn.rms (0.7, 1.25));

        // Acorde denso a ff con pedal (8 notas): picos y CPU.
        // Bajos: un bajo no toca acordes de 8 notas; su caso extremo es octava + quinta (4 notas).
        // Láminas: como mucho 4 baquetas a la vez (técnica de 4 baquetas).
        const bool isBass = lp.category == "Bass" || lp.category == "Mallet";
        std::vector<Event> dense { { 0.01, cc (64, 127) } };
        const std::vector<int> denseNotes = isBass ? std::vector<int> { 36, 43, 48, 55 } : std::vector<int> { 36, 43, 48, 52, 55, 60, 64, 67 };
        for (int n : denseNotes) dense.push_back ({ 0.05, on (n, 127) });
        const auto ff = renderScenario (dense, 3.0, {}, file, sr, block);
        const float peak = db (ff.peak()), limGr = ff.maxLimiterDb;
        const double speed = 3.0 / ff.cpuSeconds;

        // Macros: cuánto cambian el brillo del acorde.
        auto brightness = [] (const Render& r) { return db (r.highRms (0.15, 2.0, 2000) / juce::jmax (1e-6f, r.rms (0.15, 2.0))); };
        const std::vector<Event> chord { { 0.05, on (48, 100) }, { 0.05, on (52, 100) }, { 0.05, on (55, 100) } };
        const auto base = renderScenario (chord, 2.2, {}, file, sr, block);
        const auto withM1 = renderScenario (chord, 2.2, { { ParamIDs::macro1, 1.0f } }, file, sr, block);
        const auto withM2 = renderScenario (chord, 2.2, { { ParamIDs::macro2, 1.0f } }, file, sr, block);
        const float m1 = brightness (withM1) - brightness (base);
        // Cuánto cambia la señal con Macro 2 (diferencia / original, en dB): el render es determinista.
        auto change = [&base] (const Render& other)
        {
            juce::AudioBuffer<float> diff (base.audio);
            diff.addFrom (0, 0, other.audio, 0, 0, diff.getNumSamples(), -1.0f);
            const int a = (int) (0.8 * base.sampleRate), n = (int) (1.2 * base.sampleRate);
            return db (diff.getRMSLevel (0, a, n) / juce::jmax (1e-6f, base.audio.getRMSLevel (0, a, n)));
        };
        const float m2 = change (withM2);

        const auto tag = "  " + lp.name + ": ";
        if (lp.headroomCut > 0.0f)
            checker.expect (lufs < targetLufs + 1.0f && lufs > targetLufs - 8.0f, tag + "volumen " + juce::String (lufs, 1)
                            + juce::String::fromUTF8 (" LUFS (bajado ") + juce::String (lp.headroomCut, 1) + juce::String::fromUTF8 (" dB para tener margen al tocar fuerte; máx 8)"));
        else
            checker.expect (std::abs (lufs - targetLufs) < 1.0f, tag + "volumen " + juce::String (lufs, 1) + " LUFS");
        checker.expect (hi - lo < 9.0f, tag + juce::String::fromUTF8 ("registro Do2–Do7: ") + juce::String (hi - lo, 1) + juce::String::fromUTF8 (" dB (máx 9)"));
        // Instrumentos sin dinámica (órgano, clave: Amp > Velocity = 0): la velocidad no debe cambiar el nivel.
        bool fixedVelocity = false;
        for (auto& [pidName, v] : lp.params)
            if (pidName == ParamIDs::partial (0, ParamIDs::P::ampVel)) fixedVelocity = v < 0.05f;
        // (Margen de 3 dB: el Leslie lento hace que dos notas medidas en momentos distintos varíen algo.)
        if (fixedVelocity)
            checker.expect (std::abs (dynRange) < 3.0f, tag + juce::String::fromUTF8 ("sin dinámica (como el real): pp→ff ") + juce::String (dynRange, 1) + " dB");
        else
            checker.expect (dynRange > 4.0f && dynRange < 30.0f, tag + juce::String::fromUTF8 ("pp→ff ") + juce::String (dynRange, 1) + " dB");
        // Caso extremo (8 notas a v127 con pedal): el limitador de seguridad puede actuar, pero poco.
        checker.expect (limGr < limiterMargin + 0.5f && ! ff.hasNaN(), tag + juce::String::fromUTF8 (isBass ? "4 notas ff a la vez con pedal: limitador " : "acorde ff de 8 notas con pedal: limitador ") + juce::String (limGr, 1) + juce::String::fromUTF8 (" dB (máx ") + juce::String (limiterMargin + 0.5f, 1) + ")");
#if JUCE_DEBUG
        const double minSpeed = 1.0;
#else
        const double minSpeed = 6.0;
#endif
        checker.expect (speed > minSpeed, tag + "CPU " + juce::String (speed, 1) + "x tiempo real");
        checker.expect (m1 > 2.0f, tag + "Macro 1 (brillo) +" + juce::String (m1, 1) + " dB");
        checker.expect (m2 > -12.0f, tag + juce::String::fromUTF8 ("Macro 2 (color): cambio de la señal ") + juce::String (m2, 1) + juce::String::fromUTF8 (" dB (mín −12)"));

        report << "| " << lp.category << " | " << lp.name << " | " << juce::String (lufs, 1) << " | " << juce::String (hi - lo, 1)
               << " | " << juce::String (dynRange, 1) << " | " << juce::String (peak, 1) << " dBFS / lim " << juce::String (limGr, 1) << " dB | " << juce::String (100.0 / speed, 1)
               << " % | +" << juce::String (m1, 1) << " dB brillo | " << juce::String (m2, 1) << " dB cambio |\n";
    }

    report << juce::String::fromUTF8 ("\n**Pendiente:** punto 7 del control de calidad — lo aprueba el usuario tocándolo.\n\n")
           << juce::String::fromUTF8 ("Convención: Macro 1 = Brillo (Cutoff; en Mallet y Organ, Timbre: modos altos / drawbars agudos), Macro 2 = Color (PWM de la capa de pulso; Timbre en FM y String; en Mallet y Organ, filtro hacia oscuro), rueda = vibrato o más movimiento del LFO; en Organ, velocidad del Leslie; en Clavinet, wah.\n");
    if (! filtered)
        root.getChildFile ("CONTROL_CALIDAD.md").replaceWithText (report);
    else if (const auto reportPath = juce::SystemStats::getEnvironmentVariable ("RK61_REPORT", {}); reportPath.isNotEmpty())
        juce::File (reportPath).replaceWithText (report);   // con RK61_ONLY: las filas de esos presets, para pasarlas a CONTROL_CALIDAD.md
    std::cout << "Librería escrita en: " << root.getFullPathName() << "\n";
    return checker.failures == 0 ? 0 : 1;
}

#include "Audit.inc"

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    PluginProcessor::persistMidiMap = false;   // las pruebas no leen ni escriben el midi_map.xml del usuario
    voiceDriftAmount = 0.0f;   // las pruebas miden alturas al cent: sin voice drift (checkVoiceDrift lo enciende a propósito)

    juce::File outFile = juce::File::getCurrentWorkingDirectory().getChildFile ("rk61_render.wav");
    juce::File presetFile;
    double sampleRate = 48000.0;
    int blockSize = 256;

    for (int i = 1; i < argc; ++i)
    {
        const juce::String a (argv[i]);
        const bool hasNext = i + 1 < argc;
        if (a == "--out" && hasNext)         outFile = juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]);
        else if (a == "--preset" && hasNext) presetFile = juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]);
        else if (a == "--sr" && hasNext)     sampleRate = juce::String (argv[++i]).getDoubleValue();
        else if (a == "--block" && hasNext)  blockSize = juce::String (argv[++i]).getIntValue();
        else if (a == "--make-test-presets" && hasNext)
            return makeTestPresets (juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]), sampleRate, blockSize, buildTestPresets());
        else if (a == "--audit")
            return runAudit (hasNext ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]) : juce::File::getCurrentWorkingDirectory(), sampleRate);
        else if (a == "--loudness" && hasNext)
            return measureLoudness (juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]), sampleRate, blockSize);
        else if (a == "--level" && i + 2 < argc)
        {
            const auto in = juce::File::getCurrentWorkingDirectory().getChildFile (argv[i + 1]);
            const auto out = juce::File::getCurrentWorkingDirectory().getChildFile (argv[i + 2]);
            if (! in.isDirectory()) { std::cerr << "--level: la entrada debe ser una carpeta con archivos .zpreset: " << in.getFullPathName() << "\n"; return 2; }
            return makeLibrary (out, sampleRate, blockSize, in);
        }
        else if (a == "--make-library" && hasNext)
            return makeLibrary (juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]), sampleRate, blockSize);
        else if (a == "--make-ep-presets" && hasNext)
            return makeTestPresets (juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]), sampleRate, blockSize, buildEPianoPresets());
        else if (a == "--make-fm-presets" && hasNext)
            return makeTestPresets (juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]), sampleRate, blockSize, buildFmPresets());
        else if (a == "--make-piano-presets" && hasNext)
            return makeTestPresets (juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]), sampleRate, blockSize, buildPianoPresets());
        else
        {
            std::cout << "Uso: rk61_render [--out archivo.wav] [--preset archivo.zpreset] [--sr 48000] [--block 256]\n"
                         "      rk61_render --make-test-presets carpeta\n"
                         "      rk61_render --make-piano-presets carpeta\n"
                         "      rk61_render --make-fm-presets carpeta\n"
                         "      rk61_render --make-ep-presets carpeta\n"
                         "      rk61_render --make-library carpeta\n"
                         "      rk61_render --audit [carpeta del proyecto]\n";
            return 2;
        }
    }

    std::cout << "Rubikeys RK-61 — render offline y pruebas del motor\n"
              << "Frecuencia: " << sampleRate << juce::String::fromUTF8 (" Hz · bloque: ") << blockSize << " muestras\n\n";

    Checker checker;
    juce::AudioBuffer<float> all (2, 0);
    double audioSeconds = 0.0, cpuSeconds = 0.0;
    const int gap = (int) (0.5 * sampleRate);

    for (auto& sc : buildScenarios())
    {
        std::cout << "== " << sc.name << " — " << sc.description << "\n";
        // Base: onda Sine (las escenas de la Fase 1 miden afinación y clics con un tono puro).
        ParamMap params { { ParamIDs::partial (0, ParamIDs::P::oscWave), 3.0f } };
        params.insert (params.end(), sc.params.begin(), sc.params.end());

        const auto r = renderScenario (sc.events, sc.duration, params, presetFile, sampleRate, blockSize);
        sc.check (r, checker);
        checker.expect (r.peak() <= 0.97f, juce::String::fromUTF8 ("sin saturar, techo del limitador -0,3 dBFS (pico ") + juce::String (juce::Decibels::gainToDecibels (r.peak()), 1) + " dBFS)");

        const int start = all.getNumSamples();
        all.setSize (2, start + r.audio.getNumSamples() + gap, true, true);
        for (int ch = 0; ch < 2; ++ch)
            all.copyFrom (ch, start, r.audio, ch, 0, r.audio.getNumSamples());

        audioSeconds += sc.duration;
        cpuSeconds += r.cpuSeconds;
    }

    checkStateRoundTrip (checker);
    checkLoudnessMeter (checker, sampleRate);
    std::cout << "== voice_drift — desviación aleatoria por nota (D-071)\n";
    checkVoiceDrift (checker, sampleRate, blockSize);

    if (outFile.existsAsFile())
        outFile.deleteFile();

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream (outFile.createOutputStream());
    const auto options = juce::AudioFormatWriterOptions().withSampleRate (sampleRate)
                                                         .withNumChannels (2)
                                                         .withBitsPerSample (24);

    if (auto writer = wav.createWriterFor (stream, options))
        writer->writeFromAudioSampleBuffer (all, 0, all.getNumSamples());

    std::cout << "\nAudio escrito en: " << outFile.getFullPathName() << "\n"
              << "Velocidad: " << juce::String (audioSeconds / juce::jmax (1e-9, cpuSeconds), 1)
              << "x tiempo real\n"
              << (checker.failures == 0 ? std::string ("RESULTADO: todas las comprobaciones OK\n")
                                        : "RESULTADO: " + std::to_string (checker.failures) + " comprobación(es) FALLIDAS\n");

    return checker.failures == 0 ? 0 : 1;
}
