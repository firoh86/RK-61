// =====================================================================================
//  Auditoría técnica automática (documentacion/AUDITORIA.md, D-050) — `rk61_render --audit`
//  Se incluye desde Main.cpp (usa sus ayudas: Render, renderScenario, Checker, on/off/cc…).
//
//  Cubre: D1 reservas en el hilo de audio · D3 colas y denormales · D4 peor caso de CPU ·
//         E1 frecuencias de muestreo · E2 tamaños de bloque · E3 barrido de parámetros ·
//         E4 MIDI aleatorio · E6 cambio de motor/preset sonando · F2 IDs congelados ·
//         F3 presets de todas las fases · F5 PARAMETROS.md cuadra con el layout.
// =====================================================================================

// ---- Contador de reservas de memoria (D1) -------------------------------------------------
// Sustituye new/delete en el binario de pruebas; solo cuenta mientras auditAllocCounting está
// activo, es decir, dentro de processBlock.
#include <atomic>
#include <cstdlib>
#include <new>
#include <tuple>
#if defined (_WIN32)
 #include <malloc.h>
#endif

// El binario de pruebas sustituye new/delete a propósito (malloc/free): GCC avisa de la mezcla.
#if defined (__GNUC__) && ! defined (__clang__)
 #pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif

namespace rk61audit
{
    inline std::atomic<bool> counting { false };
    inline std::atomic<long> allocations { 0 };
}

void* operator new (std::size_t n)
{
    if (rk61audit::counting.load (std::memory_order_relaxed)) rk61audit::allocations.fetch_add (1, std::memory_order_relaxed);
    if (void* p = std::malloc (n > 0 ? n : 1)) return p;
    throw std::bad_alloc();
}
void* operator new[] (std::size_t n) { return ::operator new (n); }
void* operator new (std::size_t n, const std::nothrow_t&) noexcept
{
    if (rk61audit::counting.load (std::memory_order_relaxed)) rk61audit::allocations.fetch_add (1, std::memory_order_relaxed);
    return std::malloc (n > 0 ? n : 1);
}
void* operator new[] (std::size_t n, const std::nothrow_t& t) noexcept { return ::operator new (n, t); }
void* operator new (std::size_t n, std::align_val_t a)
{
    if (rk61audit::counting.load (std::memory_order_relaxed)) rk61audit::allocations.fetch_add (1, std::memory_order_relaxed);
    const std::size_t al = std::max ((std::size_t) a, sizeof (void*));
   #if defined (_WIN32)
    if (void* p = _aligned_malloc (n > 0 ? n : 1, al)) return p;          // MSVC no tiene aligned_alloc
   #else
    if (void* p = std::aligned_alloc (al, (n + al - 1) / al * al)) return p;
   #endif
    throw std::bad_alloc();
}
void* operator new[] (std::size_t n, std::align_val_t a) { return ::operator new (n, a); }
void operator delete (void* p) noexcept                              { std::free (p); }
void operator delete[] (void* p) noexcept                            { std::free (p); }
void operator delete (void* p, std::size_t) noexcept                 { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept               { std::free (p); }
#if defined (_WIN32)
 #define RK61_ALIGNED_FREE(p) _aligned_free (p)
#else
 #define RK61_ALIGNED_FREE(p) std::free (p)
#endif
void operator delete (void* p, std::align_val_t) noexcept            { RK61_ALIGNED_FREE (p); }
void operator delete[] (void* p, std::align_val_t) noexcept          { RK61_ALIGNED_FREE (p); }
void operator delete (void* p, std::size_t, std::align_val_t) noexcept   { RK61_ALIGNED_FREE (p); }
void operator delete[] (void* p, std::size_t, std::align_val_t) noexcept { RK61_ALIGNED_FREE (p); }

namespace
{
// ---- Motor de render de la auditoría ------------------------------------------------------
struct AuditStats
{
    long allocations = 0;
    bool nan = false;
    float peak = 0.0f, maxLimiterDb = 0.0f;
    double cpuSeconds = 0.0;
    int voicesAtEnd = 0;
    juce::AudioBuffer<float> audio;
};

// Procesa 'total' muestras. blockSizeFor(pos) da el tamaño de cada bloque; perBlock(proc, pos, n, midi)
// puede tocar parámetros y añadir MIDI antes de cada bloque (fuera del conteo de reservas).
AuditStats auditRun (PluginProcessor& proc, double sr, int total, std::function<int (int)> blockSizeFor,
                     std::function<void (PluginProcessor&, int, int, juce::MidiBuffer&)> perBlock, bool keepAudio = false)
{
    AuditStats st;
    const int maxBlock = 4096;
    proc.setPlayConfigDetails (0, 2, sr, maxBlock);
    proc.prepareToPlay (sr, maxBlock);
    juce::AudioBuffer<float> block (2, maxBlock);
    juce::MidiBuffer midi;
    midi.ensureSize (8192);
    if (keepAudio) { st.audio.setSize (2, total); st.audio.clear(); }

    const auto start = std::chrono::steady_clock::now();
    for (int pos = 0; pos < total;)
    {
        const int n = juce::jlimit (1, juce::jmin (maxBlock, total - pos), blockSizeFor (pos));
        block.setSize (2, n, false, false, true);
        midi.clear();
        if (perBlock) perBlock (proc, pos, n, midi);

        rk61audit::counting = true;
        proc.processBlock (block, midi);
        rk61audit::counting = false;

        for (int ch = 0; ch < 2; ++ch)
        {
            const float* x = block.getReadPointer (ch);
            for (int i = 0; i < n; ++i)
            {
                if (! std::isfinite (x[i])) st.nan = true;
                st.peak = juce::jmax (st.peak, std::abs (x[i]));
            }
            if (keepAudio) st.audio.copyFrom (ch, pos, block, ch, 0, n);
        }
        st.maxLimiterDb = juce::jmax (st.maxLimiterDb, proc.takeLimiterReductionDb());
        pos += n;
    }
    st.cpuSeconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    st.allocations = rk61audit::allocations.exchange (0);
    st.voicesAtEnd = proc.getActiveVoiceCount();
    proc.releaseResources();
    return st;
}

void setParamValue (PluginProcessor& proc, const juce::String& id, float value)
{
    if (auto* p = proc.getState().getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (value));
}

void setParamNorm (PluginProcessor& proc, const juce::String& id, float norm)
{
    if (auto* p = proc.getState().getParameter (id))
        p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, norm));
}

constexpr int numEngines = 7;

const char* engineName (int m)
{
    static const char* names[] = { "Analog", "Piano", "FM", "E.Piano", "String", "Modal", "Organ" };
    return names[juce::jlimit (0, numEngines - 1, m)];
}

// Configura los 4 parciales con motores distintos (capa "todo a la vez").
void setupAllEngines (PluginProcessor& proc, bool fx)
{
    namespace P = ParamIDs::P;
    const int modes[] = { 1, 2, 4, 0 };   // Piano, FM, String, Analog
    for (int i = 0; i < 4; ++i)
    {
        setParamValue (proc, ParamIDs::partial (i, P::active), 1.0f);
        setParamValue (proc, ParamIDs::partial (i, P::mode), (float) modes[i]);
        setParamValue (proc, ParamIDs::partial (i, P::level), -9.0f);
    }
    setParamValue (proc, ParamIDs::partial (3, P::unison), 7.0f);
    setParamValue (proc, ParamIDs::partial (1, P::fmOp (1, P::FM::level)), 0.6f);
    if (fx)
        for (auto id : { ParamIDs::leslieOn, ParamIDs::chorusOn, ParamIDs::delayOn, ParamIDs::reverbOn })
            setParamValue (proc, id, 1.0f);
}

} // namespace

int runAudit (const juce::File& projectRoot, double sr)
{
    namespace P = ParamIDs::P;
    Checker checker;
    juce::String md;
    juce::Array<juce::String> findings;
    auto section = [&md] (const juce::String& t) { std::cout << "\n== " << t << "\n"; md << "\n## " << t << "\n\n"; };
    auto line = [&md] (bool ok, const juce::String& text)
    {
        md << "- " << (ok ? "✅ " : "❌ ") << text << "\n";
    };
    auto expect = [&] (bool ok, const juce::String& text, const juce::String& severity = "Alta")
    {
        checker.expect (ok, text);
        line (ok, text);
        if (! ok) findings.add (severity + " | " + text);
    };
    auto info = [&md] (const juce::String& text) { std::cout << "   [info] " << text << "\n"; md << "- " << text << "\n"; };

    md << "# Resultados de la auditoría automática\n\n"
       << "Generado por `rk61_render --audit` el " << juce::Time::getCurrentTime().toString (true, true) << ". Procedimiento: `AUDITORIA.md`.\n";

    // Referencia de parámetros
    PluginProcessor ref;
    juce::StringArray ids;
    for (auto* p : ref.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
            ids.add (r->getParameterID());

    // ---------------- D1 + E3: barrido de parámetros por motor ----------------
    section (juce::String::fromUTF8 ("E3 + D1 · Barrido de todos los parámetros con un acorde sonando (y reservas en el audio)"));
    {
        long totalAllocs = 0;
        int swept = 0, nanCases = 0, hungCases = 0;
        juce::StringArray nanList, allocList;
        float worstLim = 0.0f;
        juce::String worstLimId;

        auto sweepOne = [&] (int mode, const juce::String& id)
        {
            PluginProcessor proc;
            setParamValue (proc, ParamIDs::partial (0, P::mode), (float) mode);
            auto* prm = proc.getState().getParameter (id);
            const float def = prm->getValue();
            const int total = (int) (0.9 * sr);
            const auto stats = auditRun (proc, sr, total, [] (int) { return 256; },
                [&] (PluginProcessor& pr, int pos, int, juce::MidiBuffer& midi)
                {
                    if (pos == 0)
                        for (int n : { 48, 52, 55, 60 }) midi.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 100), 0);
                    const float t = (float) pos / (float) total;
                    // 0–0,6: de mínimo a máximo; 0,6–0,7: vuelta al defecto; 0,7: notas fuera.
                    if (t < 0.6f) setParamNorm (pr, id, t / 0.6f);
                    else setParamNorm (pr, id, def);
                    if (pos <= (int) (0.7 * total) && pos + 256 > (int) (0.7 * total))
                        for (int n : { 48, 52, 55, 60 }) midi.addEvent (juce::MidiMessage::noteOff (1, n), 0);
                });
            ++swept;
            totalAllocs += stats.allocations;
            if (stats.allocations > 0) allocList.add (juce::String (engineName (mode)) + ":" + id + " (" + juce::String (stats.allocations) + ")");
            if (stats.nan) { ++nanCases; nanList.add (juce::String (engineName (mode)) + ":" + id); }
            if (stats.maxLimiterDb > worstLim) { worstLim = stats.maxLimiterDb; worstLimId = juce::String (engineName (mode)) + ":" + id; }
            return stats;
        };

        const auto p0 = ParamIDs::partial (0, "");
        for (int mode = 0; mode < numEngines; ++mode)
            for (auto& id : ids)
                if (id.startsWith (p0) && id != ParamIDs::partial (0, P::mode))
                    sweepOne (mode, id);
        for (auto& id : ids)
            if (! id.startsWith ("p"))   // globales, efectos, macros y matriz
                if (sweepOne (0, id).voicesAtEnd > 0 && id != ParamIDs::voiceMode) ++hungCases;

        info (juce::String (swept) + " barridos (" + juce::String (numEngines) + juce::String::fromUTF8 (" motores × parámetros del parcial + globales, efectos y matriz)"));
        expect (nanCases == 0, juce::String::fromUTF8 ("Sin NaN/Inf en ningún barrido") + (nanList.isEmpty() ? juce::String() : " — " + nanList.joinIntoString (", ")), "Bloqueante");
        expect (totalAllocs == 0, juce::String::fromUTF8 ("Cero reservas de memoria dentro de processBlock (contadas: ") + juce::String (totalAllocs) + ")"
                + (allocList.isEmpty() ? juce::String() : " — " + allocList.joinIntoString (", ")));
        info (juce::String::fromUTF8 ("Mayor actuación del limitador en un barrido: ") + juce::String (worstLim, 1) + " dB (" + worstLimId
              + juce::String::fromUTF8 ("). Es el caso extremo de un parámetro a tope; el limitador protege la salida."));
    }

    // ---------------- E4: MIDI aleatorio ----------------
    section (juce::String::fromUTF8 ("E4 · MIDI aleatorio con los 4 parciales en motores distintos (60 s)"));
    {
        PluginProcessor proc;
        setupAllEngines (proc, true);
        juce::Random rnd (0x5eed);
        const int total = (int) (66.0 * sr);
        bool panicDone = false, finalSent = false;
        const auto stats = auditRun (proc, sr, total, [&rnd] (int) { return 1 + rnd.nextInt (512); },
            [&] (PluginProcessor& pr, int pos, int n, juce::MidiBuffer& midi)
            {
                if (pos < (int) (60.0 * sr))
                {
                    const int events = rnd.nextInt (4);
                    for (int e = 0; e < events; ++e)
                    {
                        const int at = rnd.nextInt (n);
                        const int kind = rnd.nextInt (100);
                        const int key = 24 + rnd.nextInt (85);
                        if (kind < 45)      midi.addEvent (juce::MidiMessage::noteOn (1, key, (juce::uint8) (1 + rnd.nextInt (127))), at);
                        else if (kind < 85) midi.addEvent (juce::MidiMessage::noteOff (1, key), at);           // a veces sin note-on previo
                        else if (kind < 90) midi.addEvent (juce::MidiMessage::controllerEvent (1, 64, rnd.nextBool() ? 127 : (rnd.nextBool() ? 0 : 64)), at);
                        else if (kind < 95) midi.addEvent (juce::MidiMessage::pitchWheel (1, rnd.nextInt (16384)), at);
                        else if (kind < 98) midi.addEvent (juce::MidiMessage::controllerEvent (1, 1, rnd.nextInt (128)), at);
                        else                midi.addEvent (juce::MidiMessage::allNotesOff (1), at);
                    }
                    if (! panicDone && pos > (int) (30.0 * sr)) { pr.requestPanic(); panicDone = true; }
                }
                if (pos >= (int) (60.0 * sr) && ! finalSent)
                {
                    finalSent = true;
                    midi.addEvent (juce::MidiMessage::controllerEvent (1, 64, 0), 0);
                    midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
                    midi.addEvent (juce::MidiMessage::pitchWheel (1, 8192), 0);
                }
            });
        expect (! stats.nan, "Sin NaN/Inf", "Bloqueante");
        expect (stats.allocations == 0, juce::String::fromUTF8 ("Cero reservas en el audio (") + juce::String (stats.allocations) + ")");
        expect (stats.voicesAtEnd == 0, juce::String::fromUTF8 ("Sin notas colgadas 6 s después de All Notes Off y pedal arriba (voces: ") + juce::String (stats.voicesAtEnd) + ")");
        info ("Pico " + juce::String (db (stats.peak), 1) + " dBFS; limitador hasta " + juce::String (stats.maxLimiterDb, 1)
              + juce::String::fromUTF8 (" dB (ráfagas a v127 de hasta 32 voces × 4 motores: esperado)"));
    }

    // ---------------- E6: cambio de motor y de preset sonando ----------------
    section (juce::String::fromUTF8 ("E6 · Cambio de motor y de preset con notas sonando"));
    {
        PluginProcessor proc;
        juce::Array<juce::File> presets;
        for (auto& f : projectRoot.getChildFile ("Presets").findChildFiles (juce::File::findFiles, true, "*.zpreset"))
            presets.add (f);
        int presetIndex = 0;
        const int total = (int) (17.0 * sr);    // 10 s de cambios + 7 s para que acaben los release largos (pads)
        const auto stats = auditRun (proc, sr, total, [] (int) { return 256; },
            [&] (PluginProcessor& pr, int pos, int, juce::MidiBuffer& midi)
            {
                const int step = (int) (0.25 * sr);
                if (pos < (int) (10.0 * sr) && pos % step < 256)
                {
                    const int k = pos / step;
                    midi.addEvent (juce::MidiMessage::noteOn (1, 48 + (k * 7) % 24, (juce::uint8) 100), 0);
                    if (k % 2 == 0) setParamValue (pr, ParamIDs::partial (0, P::mode), (float) ((k / 2) % numEngines));
                    else if (! presets.isEmpty()) pr.getPresetManager().loadPreset (presets[presetIndex++ % presets.size()]);
                    if (k > 2) midi.addEvent (juce::MidiMessage::noteOff (1, 48 + ((k - 3) * 7) % 24), 0);
                }
                if (pos >= (int) (10.0 * sr) && pos < (int) (10.0 * sr) + 256)
                    midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
            }, true);
        // Salto brusco: diferencia entre muestras consecutivas comparada con el nivel de la señal.
        float worstJump = 0.0f;
        const auto* x = stats.audio.getReadPointer (0);
        for (int i = 1; i < stats.audio.getNumSamples(); ++i)
            worstJump = juce::jmax (worstJump, std::abs (x[i] - x[i - 1]));
        expect (! stats.nan, "Sin NaN/Inf", "Bloqueante");
        expect (stats.voicesAtEnd == 0, juce::String::fromUTF8 ("Sin notas colgadas tras 48 cambios de motor/preset (voces: ") + juce::String (stats.voicesAtEnd) + ")");
        expect (worstJump < 0.6f, juce::String::fromUTF8 ("Sin saltos bruscos (máximo salto entre muestras: ") + juce::String (worstJump, 3) + ")", "Media");
        info (juce::String (presets.size()) + juce::String::fromUTF8 (" presets recorridos al vuelo. Las reservas al cargar un preset ocurren fuera de processBlock (hilo de mensajes)."));
    }

    // ---------------- E1: frecuencias de muestreo ----------------
    section (juce::String::fromUTF8 ("E1 · Frecuencias de muestreo (La4, cada motor)"));
    {
        float refLevel[numEngines] {};
        for (double rate : { 48000.0, 44100.0, 88200.0, 96000.0, 192000.0 })
        {
            juce::String row = juce::String (rate / 1000.0, 1) + " kHz: ";
            bool ok = true;
            for (int mode = 0; mode < numEngines; ++mode)
            {
                ParamMap pm { { ParamIDs::partial (0, P::mode), (float) mode }, { ParamIDs::partial (0, P::oscWave), 3.0f },
                              { ParamIDs::partial (0, P::fltCutoff), 20000.0f } };
                const auto r = renderScenario ({ { 0.02, on (69, 90) }, { 1.0, off (69) } }, 1.2, pm, {}, rate, 256);
                const double f = r.spectrumPeak (0.15, 0.85, 420.0, 460.0);
                const float level = db (r.rms (0.1, 0.4));
                if (std::abs (rate - 48000.0) < 1.0) refLevel[mode] = level;
                const bool fOk = std::abs (1200.0 * std::log2 (f / 440.0)) < 2.0, lOk = std::abs (level - refLevel[mode]) < 1.5f, nOk = ! r.hasNaN();
                ok = ok && fOk && lOk && nOk;
                row << engineName (mode) << " " << juce::String (f, 2) << " Hz/" << juce::String (level - refLevel[mode], 1) << " dB" << (fOk && lOk && nOk ? "" : " ⚠") << " · ";
            }
            info (row);
            expect (ok, juce::String (rate / 1000.0, 1) + juce::String::fromUTF8 (" kHz: afinación (±2 cents) y nivel (±1,5 dB) iguales que a 48 kHz"), "Media");
        }
    }

    // ---------------- E2: tamaños de bloque ----------------
    section (juce::String::fromUTF8 ("E2 · Tamaños de bloque (todos los motores en capa, con efectos)"));
    {
        auto renderWith = [&] (std::function<int (int)> bs)
        {
            PluginProcessor proc;
            setupAllEngines (proc, true);
            return auditRun (proc, sr, (int) (3.0 * sr), bs, [&] (PluginProcessor&, int pos, int n, juce::MidiBuffer& midi)
            {
                for (auto [t, key, onOff] : { std::tuple<double, int, bool> { 0.01, 48, true }, { 0.01, 55, true }, { 0.6, 64, true },
                                               { 1.5, 48, false }, { 1.8, 55, false }, { 2.0, 64, false } })
                {
                    const int s = (int) (t * sr);
                    if (s >= pos && s < pos + n)
                        midi.addEvent (onOff ? juce::MidiMessage::noteOn (1, key, (juce::uint8) 100) : juce::MidiMessage::noteOff (1, key), s - pos);
                }
            }, true);
        };
        const auto base = renderWith ([] (int) { return 256; });
        auto compare = [&] (const juce::String& name, std::function<int (int)> bs)
        {
            const auto other = renderWith (bs);
            juce::AudioBuffer<float> diff (base.audio);
            diff.addFrom (0, 0, other.audio, 0, 0, diff.getNumSamples(), -1.0f);
            const float rel = db (diff.getRMSLevel (0, 0, diff.getNumSamples()) / juce::jmax (1e-9f, base.audio.getRMSLevel (0, 0, diff.getNumSamples())));
            const float levelDiff = db (other.audio.getRMSLevel (0, 0, diff.getNumSamples())) - db (base.audio.getRMSLevel (0, 0, diff.getNumSamples()));
            info (name + juce::String::fromUTF8 (": diferencia con bloques de 256 = ") + juce::String (rel, 1) + " dB, nivel " + juce::String (levelDiff, 2)
                  + juce::String::fromUTF8 (" dB, reservas ") + juce::String (other.allocations));
            expect (! other.nan && std::abs (levelDiff) < 0.5f && other.allocations == 0,
                    name + juce::String::fromUTF8 (": mismo nivel (±0,5 dB), sin NaN ni reservas"), "Media");
        };
        compare ("Bloque 1", [] (int) { return 1; });
        compare ("Bloque 17", [] (int) { return 17; });
        compare ("Bloque 64", [] (int) { return 64; });
        compare ("Bloque 333", [] (int) { return 333; });
        compare ("Bloque 2048", [] (int) { return 2048; });
        juce::Random rnd (99);
        compare (juce::String::fromUTF8 ("Bloques variables 1–1024"), [&rnd] (int) { return 1 + rnd.nextInt (1024); });
    }

    // ---------------- D4: peor caso de CPU ----------------
    section (juce::String::fromUTF8 ("D4 · Peor caso de CPU: 32 voces × 4 motores (Piano, FM, String, Analog unison 7) con todos los efectos"));
    {
        PluginProcessor proc;
        setupAllEngines (proc, true);
        const auto stats = auditRun (proc, sr, (int) (5.0 * sr), [] (int) { return 256; },
            [&] (PluginProcessor&, int pos, int, juce::MidiBuffer& midi)
            {
                if (pos == 0)
                {
                    midi.addEvent (juce::MidiMessage::controllerEvent (1, 64, 127), 0);
                    for (int k = 0; k < 32; ++k) midi.addEvent (juce::MidiMessage::noteOn (1, 30 + k * 2, (juce::uint8) 100), k);
                }
            });
        const double load = 100.0 * stats.cpuSeconds / 5.0;
        info (juce::String::fromUTF8 ("Uso ≈ ") + juce::String (load, 1) + juce::String::fromUTF8 (" % de un núcleo (máquina de pruebas, compilación ")
#if JUCE_DEBUG
              + "Debug)");
#else
              + "Release)");
#endif
#if ! JUCE_DEBUG
        expect (load < 70.0, juce::String::fromUTF8 ("El peor caso cabe en tiempo real con margen (< 70 % de un núcleo)"));
#endif
        expect (stats.allocations == 0 && ! stats.nan, "Sin reservas ni NaN en el peor caso");
    }

    // ---------------- D3: colas y denormales ----------------
    section (juce::String::fromUTF8 ("D3 · Colas largas (reverb 10 s, delay al 95 %) y denormales"));
    {
        auto tail = [&] (bool notes)
        {
            PluginProcessor proc;
            setupAllEngines (proc, true);
            setParamValue (proc, ParamIDs::reverbDecay, 10.0f);
            setParamValue (proc, ParamIDs::delayFeedback, 0.95f);
            return auditRun (proc, sr, (int) (40.0 * sr), [] (int) { return 256; },
                [&] (PluginProcessor&, int pos, int, juce::MidiBuffer& midi)
                {
                    if (notes && pos == 0) for (int nn : { 40, 52, 64, 76 }) midi.addEvent (juce::MidiMessage::noteOn (1, nn, (juce::uint8) 120), 0);
                    if (notes && pos <= (int) sr && pos + 256 > (int) sr) midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
                });
        };
        const auto withNotes = tail (true), silent = tail (false);
        const double ratio = withNotes.cpuSeconds / juce::jmax (1e-9, silent.cpuSeconds);
        info (juce::String::fromUTF8 ("Tiempo con cola / sin notas: ×") + juce::String (ratio, 2));
        expect (ratio < 2.0 && ! withNotes.nan, juce::String::fromUTF8 ("Las colas que se apagan no disparan la CPU (denormales controlados)"), "Media");
    }

    // ---------------- F2: IDs congelados ----------------
    section (juce::String::fromUTF8 ("F2 · IDs de parámetros congelados"));
    {
        const auto refFile = projectRoot.getChildFile ("Tools/OfflineRender/param_ids_reference.txt");
        if (! refFile.existsAsFile())
        {
            refFile.replaceWithText (ids.joinIntoString ("\n") + "\n");
            info (juce::String::fromUTF8 ("Creada la lista de referencia con ") + juce::String (ids.size()) + " IDs: " + refFile.getFileName());
        }
        juce::StringArray refIds;
        refIds.addLines (refFile.loadFileAsString());
        refIds.removeEmptyStrings();
        juce::StringArray missing, added;
        for (auto& r : refIds) if (! ids.contains (r)) missing.add (r);
        for (auto& r : ids) if (! refIds.contains (r)) added.add (r);
        expect (missing.isEmpty(), juce::String::fromUTF8 ("Ningún ID de la referencia ha desaparecido o cambiado")
                + (missing.isEmpty() ? juce::String() : ": " + missing.joinIntoString (", ")), "Bloqueante");
        info (juce::String (ids.size()) + juce::String::fromUTF8 (" parámetros; nuevos respecto a la referencia: ") + juce::String (added.size())
              + (added.isEmpty() ? juce::String() : juce::String::fromUTF8 (" (añadirlos a la referencia al cerrar la fase)")));
    }

    // ---------------- F5: PARAMETROS.md ----------------
    section (juce::String::fromUTF8 ("F5 · PARAMETROS.md cuadra con el layout"));
    {
        const auto doc = projectRoot.getChildFile ("documentacion/PARAMETROS.md").loadFileAsString();
        const bool countOk = doc.contains ("**" + juce::String (ids.size()) + juce::String::fromUTF8 (" parámetros**"));
        expect (countOk, juce::String::fromUTF8 ("El total documentado coincide (") + juce::String (ids.size()) + ")", "Baja");
        juce::StringArray undocumented;
        for (auto& id : ids)
        {
            juce::String suffix = id;
            if (id.startsWith ("p") && id.indexOfChar ('_') > 0 && id.substring (1, 2).containsOnly ("0123456789"))
                suffix = id.fromFirstOccurrenceOf ("_", false, false);
            suffix = suffix.replaceCharacters ("1234", "NNNN");   // fm1_ratio → fmN_ratio, mod_1_src → mod_N_src
            if (! doc.contains (suffix) && ! doc.contains (id))
                undocumented.addIfNotAlreadyThere (suffix);
        }
        expect (undocumented.isEmpty(), juce::String::fromUTF8 ("Todos los sufijos aparecen en PARAMETROS.md")
                + (undocumented.isEmpty() ? juce::String() : juce::String::fromUTF8 (" — faltan: ") + undocumented.joinIntoString (", ")), "Baja");
    }

    // ---------------- F3: presets de todas las fases ----------------
    section (juce::String::fromUTF8 ("F3 · Presets de todas las fases cargan y suenan"));
    {
        int ok = 0, total = 0;
        juce::StringArray bad;
        for (auto& f : projectRoot.getChildFile ("Presets").findChildFiles (juce::File::findFiles, true, "*.zpreset"))
        {
            ++total;
            const auto r = renderScenario ({ { 0.02, on (48, 100) }, { 0.02, on (55, 100) }, { 0.02, on (64, 100) }, { 1.2, off (48) }, { 1.2, off (55) }, { 1.2, off (64) } },
                                           1.6, {}, f, sr, 256);
            const bool good = ! r.hasNaN() && r.rms (0.05, 1.2) > 0.001f && r.maxLimiterDb < 6.0f;
            if (good) ++ok; else bad.add (f.getParentDirectory().getFileName() + "/" + f.getFileNameWithoutExtension());
        }
        expect (ok == total, juce::String (ok) + "/" + juce::String (total) + juce::String::fromUTF8 (" presets cargan, suenan y no saturan")
                + (bad.isEmpty() ? juce::String() : " — " + bad.joinIntoString (", ")), "Alta");
    }

    // ---------------- F4: banco de fábrica incrustado (D-057) ----------------
    section (juce::String::fromUTF8 ("F4 · Banco de fábrica: incrustado, completo, ordenado por categorías"));
    {
        PluginProcessor proc;
        auto& pm = proc.getPresetManager();
        const auto& bank = pm.getBank();
        const int onDisk = projectRoot.getChildFile ("Presets/Libreria").findChildFiles (juce::File::findFiles, true, "*.zpreset").size();
        int factory = 0, loaded = 0, lastRank = -1;
        bool ordered = true, userAfter = true, sawUser = false;
        juce::StringArray categories;
        for (int i = 0; i < bank.size(); ++i)
        {
            const auto& e = bank.getReference (i);
            if (e.factory)
            {
                ++factory;
                userAfter = userAfter && ! sawUser;
                const int rank = PresetManager::categoryRank (e.category);
                ordered = ordered && rank >= lastRank;
                lastRank = rank;
                categories.addIfNotAlreadyThere (e.category);
                if (pm.loadEntry (i) && pm.getCurrentIndex() == i && pm.getCurrentPresetName() == e.name && ! pm.getCurrentFile().exists())
                    ++loaded;
            }
            else
                sawUser = true;
        }
        info (juce::String (factory) + juce::String::fromUTF8 (" presets de fábrica en ") + juce::String (categories.size())
              + juce::String::fromUTF8 (" categorías: ") + categories.joinIntoString (", "));
        expect (factory == onDisk, juce::String::fromUTF8 ("Están todos los de Presets/Libreria (") + juce::String (factory) + "/" + juce::String (onDisk)
                + juce::String::fromUTF8 ("; si falta alguno, recompilar tras --make-library)"), "Alta");
        expect (loaded == factory, juce::String (loaded) + "/" + juce::String (factory) + juce::String::fromUTF8 (" cargan desde el banco, sin archivo que sobrescribir"), "Alta");
        expect (ordered && userAfter && ! categories.contains ("Other"), juce::String::fromUTF8 ("Orden por categorías y los del usuario detrás"), "Baja");
        // Program Change (D-058): solo cuenta el sentido; el primero sincroniza.
        {
            PluginProcessor pc;
            pc.setPlayConfigDetails (0, 2, sr, 256);
            pc.prepareToPlay (sr, 256);
            juce::AudioBuffer<float> buf (2, 256);
            auto send = [&] (std::initializer_list<juce::MidiMessage> msgs)
            {
                juce::MidiBuffer mb;
                for (auto& m : msgs) mb.addEvent (m, 0);
                pc.processBlock (buf, mb);
                pc.pollProgramChange();
                return pc.getPresetManager().getCurrentIndex();
            };
            pc.getPresetManager().loadEntry (5);
            const int a0 = send ({ juce::MidiMessage::controllerEvent (1, 32, 96), juce::MidiMessage::programChange (1, 71) });
            const int a1 = send ({ juce::MidiMessage::controllerEvent (1, 32, 96), juce::MidiMessage::programChange (1, 72) });
            const int a2 = send ({ juce::MidiMessage::controllerEvent (1, 32, 96), juce::MidiMessage::programChange (1, 73) });
            const int a3 = send ({ juce::MidiMessage::controllerEvent (1, 32, 96), juce::MidiMessage::programChange (1, 72) });
            // Cruce de banco con el dial: 96:128 → 97:1 es un paso (+1).
            send ({ juce::MidiMessage::controllerEvent (1, 32, 96), juce::MidiMessage::programChange (1, 127) });   // salto: cuenta como botón Synth
            pc.getPresetManager().loadEntry (6);
            const int a4 = send ({ juce::MidiMessage::controllerEvent (1, 32, 97), juce::MidiMessage::programChange (1, 0) });
            // Botones de categoría (D-059): Piano 96:1, E.Piano 96:22, Strings 96:40, Synth 96:54, Other 97:70.
            auto press = [&] (int lsb, int prog1)
            {
                return send ({ juce::MidiMessage::controllerEvent (1, 32, lsb), juce::MidiMessage::programChange (1, prog1 - 1) });
            };
            auto catOf = [&] (int idx) { return idx >= 0 ? pc.getPresetManager().getBank()[idx].category : juce::String ("-"); };
            const auto c1 = catOf (press (96, 1));     // Piano
            const auto c2 = catOf (press (96, 1));     // otra vez → Keys
            const auto c3 = catOf (press (96, 40));    // Strings → Pad
            const auto c4 = catOf (press (96, 40));    // otra vez → Strings
            const auto c5 = catOf (press (96, 22));    // E.Piano
            const float revBefore = pc.getState().getParameter (ParamIDs::reverbOn)->getValue();
            press (96, 54);                            // Synth → reverb on/off
            const float revAfter = pc.getState().getParameter (ParamIDs::reverbOn)->getValue();
            const float lesBefore = pc.getState().getParameter (ParamIDs::leslieOn)->getValue();
            press (97, 70);                            // Other → Leslie on/off
            const float lesAfter = pc.getState().getParameter (ParamIDs::leslieOn)->getValue();
            // Giro rápido: tres pasos del dial entre dos lecturas de la UI = tres presets, no un "botón".
            press (97, 1);                                   // situarse en 97:1 (es un salto: cuenta como botón)
            pc.getPresetManager().loadEntry (10);
            send ({ juce::MidiMessage::controllerEvent (1, 32, 97), juce::MidiMessage::programChange (1, 1),
                    juce::MidiMessage::controllerEvent (1, 32, 97), juce::MidiMessage::programChange (1, 2),
                    juce::MidiMessage::controllerEvent (1, 32, 97), juce::MidiMessage::programChange (1, 3) });
            const int fast = pc.getPresetManager().getCurrentIndex();
            expect (fast == 13, juce::String::fromUTF8 ("Giro rápido del dial: paso a paso (preset 10 → ") + juce::String (fast) + ")", "Media");

            expect (c1 == "Piano" && c2 == "Keys" && c3 == "Pad" && c4 == "Strings" && c5 == "E.Piano"
                        && revBefore != revAfter && lesBefore != lesAfter,
                    juce::String::fromUTF8 ("Botones del teclado: ") + c1 + ", " + c2 + ", " + c3 + ", " + c4 + ", " + c5
                    + juce::String::fromUTF8 (", Synth conmuta la reverb, Other el Leslie"), "Media");

            // CC74 y CC71 → Macro 1 y Macro 2 (D-075).
            const auto macroValue = [&] (const char* id) { return pc.getState().getParameter (id)->getValue(); };
            send ({ juce::MidiMessage::controllerEvent (1, 74, 127), juce::MidiMessage::controllerEvent (1, 71, 0) });
            const float m1hi = macroValue (ParamIDs::macro1), m2lo = macroValue (ParamIDs::macro2);
            send ({ juce::MidiMessage::controllerEvent (1, 74, 0), juce::MidiMessage::controllerEvent (1, 71, 127) });
            const float m1lo = macroValue (ParamIDs::macro1), m2hi = macroValue (ParamIDs::macro2);
            expect (m1hi > 0.99f && m1lo < 0.01f && m2hi > 0.99f && m2lo < 0.01f,
                    juce::String::fromUTF8 ("CC74 → Macro 1 y CC71 → Macro 2 (0 … 127 recorre todo el rango)"), "Media");

            // MIDI Learn (D-076): un CC con su canal mueve solo el parámetro asignado.
            {
                const int idx = pc.getMapIndex (ParamIDs::reverbMix);
                auto& map = pc.getMidiMap();
                auto reverb = [&] { return pc.getState().getParameter (ParamIDs::reverbMix)->getValue(); };
                map.clearAll();
                pc.getState().getParameter (ParamIDs::reverbMix)->setValueNotifyingHost (0.0f);
                map.startLearn (idx);
                send ({ juce::MidiMessage::controllerEvent (3, 64, 100) });                 // pedal: reservado, no se aprende
                const bool stillArmed = map.isLearning (idx);
                send ({ juce::MidiMessage::controllerEvent (3, 21, 5) });                   // aprende canal 3 · CC21 (no mueve nada)
                int learnedCh = 0, learnedCc = 0;
                const bool learned = ! map.isLearning (idx) && map.findBinding (idx, learnedCh, learnedCc)
                                     && learnedCh == 3 && learnedCc == 21 && std::abs (reverb()) < 0.001f;
                send ({ juce::MidiMessage::controllerEvent (3, 21, 127) });
                const float hi = reverb();
                send ({ juce::MidiMessage::controllerEvent (3, 21, 0) });
                const float lo = reverb();
                send ({ juce::MidiMessage::controllerEvent (1, 21, 127) });                 // otro canal: no hace nada
                const float otherChannel = reverb();
                // Guardado y recarga del mapa (en memoria, sin tocar el archivo del usuario)
                const auto saved = pc.createMidiMapXml();
                map.clearAll();
                send ({ juce::MidiMessage::controllerEvent (3, 21, 127) });
                const float cleared = reverb();
                pc.loadMidiMapXml (*saved);
                send ({ juce::MidiMessage::controllerEvent (3, 21, 127) });
                const float restored = reverb();
                map.clear (idx);
                send ({ juce::MidiMessage::controllerEvent (3, 21, 0) });
                const float afterClear = reverb();
                map.clearAll();
                map.takeDirty();
                expect (stillArmed && learned && hi > 0.99f && lo < 0.01f && otherChannel < 0.01f && cleared < 0.01f
                            && restored > 0.99f && afterClear > 0.99f,
                        juce::String::fromUTF8 ("MIDI Learn: aprende CC y canal (ignora el pedal), mueve solo ese parámetro, y se guarda y recarga"), "Alta");
            }

            expect (a0 == 5 && a1 == 6 && a2 == 7 && a3 == 6 && a4 == 7,
                    juce::String::fromUTF8 ("Program Change: sincroniza, +1, +1, −1, +1 entre bancos (preset ") + juce::String (a0) + " → " + juce::String (a1)
                    + " → " + juce::String (a2) + " → " + juce::String (a3) + " → " + juce::String (a4) + ")", "Media");
        }
    }

    // ---------------- Resumen ----------------
    md << "\n## Resumen\n\n" << (checker.failures == 0 ? juce::String::fromUTF8 ("Todas las comprobaciones automáticas OK.\n")
                                                       : juce::String (checker.failures) + juce::String::fromUTF8 (" comprobación(es) con hallazgos:\n\n"));
    for (auto& f : findings) md << "- " << f << "\n";
    projectRoot.getChildFile ("documentacion/AUDITORIA_RESULTADOS.md").replaceWithText (md);
    std::cout << "\nResultados en: documentacion/AUDITORIA_RESULTADOS.md\n"
              << (checker.failures == 0 ? std::string ("AUDITORIA: todas las comprobaciones OK\n")
                                        : "AUDITORIA: " + std::to_string (checker.failures) + " hallazgo(s)\n");
    return checker.failures == 0 ? 0 : 1;
}
