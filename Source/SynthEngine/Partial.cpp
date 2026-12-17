#include "Partial.h"

#include <algorithm>
#include <cmath>
#include <functional>

namespace rk61
{
namespace
{
    constexpr double halfPi = 1.5707963267948966;
    constexpr float  sqrt2 = 1.41421356f;

    // Panorama de potencia constante con el centro a ganancia 1 (sin bajar 3 dB).
    void panGains (float pan, float& l, float& r) noexcept
    {
        const double angle = (std::clamp (pan, -1.0f, 1.0f) + 1.0) * 0.5 * halfPi;
        l = (float) std::cos (angle) * sqrt2;
        r = (float) std::sin (angle) * sqrt2;
    }

    float randomPhase (std::uint32_t& s) noexcept
    {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return (float) ((double) s / 4294967296.0);
    }
}

void Partial::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    ampEnv.setSampleRate (sampleRate);
    filterEnv.setSampleRate (sampleRate);
    filter.prepare (sampleRate);
    lfo.prepare (sampleRate);
    piano.prepare (sampleRate);
    fm.prepare (sampleRate);
    epiano.prepare (sampleRate);
    string.prepare (sampleRate);
    modal.prepare (sampleRate);
    tiltCoef = (float) (1.0 - std::exp (-6.283185307179586 * 1500.0 / sampleRate));
    organ.prepare (sampleRate);
    reset();
}

void Partial::reset()
{
    ampEnv.reset();
    filterEnv.reset();
    filter.reset();
    phases.fill (0.0);
    cachedUnison = -1;
    piano.reset();
    pianoNote = false;
    fm.reset();
    fmNote = false;
    epiano.reset();
    epNote = false;
    string.reset();
    strNote = false;
    modal.reset();
    mdNote = false;
    organ.reset();
    ogNote = false;
    tiltLpL = tiltLpR = 0.0f;
}

void Partial::noteOn (int midiNote, float curvedVelocity, std::uint32_t seed, bool hardStart, const PartialParams& p)
{
    note = midiNote;
    velocity = curvedVelocity;
    velocityGain = std::pow (10.0f, -30.0f * p.velToLevel * (1.0f - curvedVelocity) / 20.0f);

    if (hardStart || ! ampEnv.isActive())
    {
        // Con un solo oscilador la fase empieza en 0 (ataque idéntico en cada nota);
        // con unison las fases son aleatorias, como en los sintes de los 80.
        std::uint32_t s = seed | 1u;
        for (int k = 0; k < maxUnison; ++k)
            phases[(size_t) k] = p.unison > 1 ? randomPhase (s) : 0.0;
        syncPhases = phases;
        syncPending.fill (0.0f);

        filter.reset();
        ampEnv.reset();
        filterEnv.reset();
        noise.seed (seed * 2654435761u + 1u);
    }

    pianoNote = p.mode == PartialMode::Piano;
    epNote = p.mode == PartialMode::EPiano;
    strNote = p.mode == PartialMode::String;
    mdNote = p.mode == PartialMode::Modal;
    ogNote = p.mode == PartialMode::Organ;
    if (pianoNote || epNote || strNote || mdNote || ogNote)
        pianoRefSemis = (float) midiNote + p.tuneSemis;
    if (pianoNote)
        piano.noteOn (midiNote, curvedVelocity, seed, p.piano);
    if (epNote)
        epiano.noteOn (midiNote, curvedVelocity, seed, p.ep);
    if (strNote)
        string.noteOn (midiNote, curvedVelocity, seed, p.str, std::clamp (p.velToLevel / 0.3f, 0.0f, 1.0f));
    if (mdNote)
        modal.noteOn (midiNote, curvedVelocity, seed, p.md);
    if (ogNote)
    {
        ogClick = p.organ.click;
        ogSeed = seed;
        organ.noteOn (midiNote, curvedVelocity, seed, p.organ, ogPercArmed);
    }

    // Voice drift: solo en capas Analog; dos números en [-1, 1] sacados de la semilla de la nota.
    {
        auto unit = [] (std::uint32_t x)
        {
            x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
            return (float) ((double) x / 2147483647.5 - 1.0);
        };
        const float amount = p.mode == PartialMode::Analog ? voiceDriftAmount.load (std::memory_order_relaxed) : 0.0f;
        driftSemis = amount * 0.03f * unit (seed * 2246822519u + 101u);
        driftCutoffOct = amount * 0.07f * unit (seed * 3266489917u + 977u);
    }

    fmNote = p.mode == PartialMode::FM;
    if (fmNote)
        fm.noteOn (midiNote, curvedVelocity, p.fm);

    lfo.noteOn (seed ^ 0x9e3779b9u);
    ampEnv.noteOn();
    filterEnv.noteOn();
}

void Partial::noteOff() noexcept
{
    if (ogNote)
        organ.noteOff (ogClick, ogSeed);
    if (fmNote)
        fm.noteOff();
    ampEnv.noteOff();
    filterEnv.noteOff();
}

void Partial::reattack() noexcept
{
    if (fmNote)
        fm.reattack();

    if (ampEnv.isActive())
    {
        ampEnv.noteOn();
        filterEnv.noteOn();
    }
}

void Partial::setReleaseScale (float scale) noexcept
{
    if (fmNote)
        fm.setReleaseScale (scale);
    ampEnv.setReleaseScale (scale);
    filterEnv.setReleaseScale (scale);
}

void Partial::updateUnisonTables (const PartialParams& p) noexcept
{
    const int n = std::clamp (p.unison, 1, maxUnison);
    const std::equal_to<float> same;
    if (n == cachedUnison && same (p.detuneCents, cachedDetune) && same (p.spread, cachedSpread))
        return;

    // Si se añaden osciladores con la nota sonando (al girar Unison), arrancan con
    // fase aleatoria: así no suenan en fase con los demás ni cambia el volumen.
    if (cachedUnison > 0 && n > cachedUnison)
        for (int k = cachedUnison; k < n; ++k)
            phases[(size_t) k] = 0.5 * (noise.next() + 1.0f);

    cachedUnison = n;
    cachedDetune = p.detuneCents;
    cachedSpread = p.spread;

    const float norm = 1.0f / std::sqrt ((float) n);

    for (int k = 0; k < n; ++k)
    {
        // Posición -1..1 repartida por igual; los extremos se desafinan más.
        const float position = n == 1 ? 0.0f : 2.0f * (float) k / (float) (n - 1) - 1.0f;
        detuneRatio[(size_t) k] = std::exp2 (position * p.detuneCents / 1200.0);

        float l, r;
        panGains (position * p.spread, l, r);
        gainLeft[(size_t) k]  = l * norm;
        gainRight[(size_t) k] = r * norm;
    }
}

void Partial::render (float* left, float* right, int numSamples, float pitchSemis, const PartialParams& p,
                      const ModulationParams& mod, float* sendReso, float* sendRoom) noexcept
{
    // En modo Piano, E.Piano, String y Modal la caída la pone el modelo: la envolvente solo sostiene y suelta (apagador).
    if (pianoNote || epNote || strNote || mdNote)
        ampEnv.setParameters (p.ampAttackMs, 1.0f, 1.0f, p.ampReleaseMs);
    else if (fmNote)    // en FM cada operador lleva su ADSR: la de amplitud solo hace de puerta
        ampEnv.setParameters (1.0f, 1.0f, 1.0f, dsp::FmModel::maxCarrierReleaseMs (p.fm) + 20.0f);
    else
        ampEnv.setParameters (p.ampAttackMs, p.ampDecayMs, p.ampSustain, p.ampReleaseMs);
    filterEnv.setParameters (p.fltAttackMs, p.fltDecayMs, p.fltSustain, p.fltReleaseMs);
    updateUnisonTables (p);

    // ---------- Ritmo de control (una vez por sub-bloque) ----------
    const float lfoRaw = lfo.advance (numSamples, p.lfoWave, p.lfoRateHz, p.lfoDelayMs);
    // Profundidad = la del LFO + lo que añade la rueda de modulación (como en los sintes de los 80).
    const float d = std::min (1.0f, p.lfoDepth + p.lfoWheel * mod.wheel);

    float pitchOffset = 0.0f, cutoffOctaves = 0.0f, pwOffset = 0.0f, panOffset = 0.0f, ampMod = 1.0f;
    switch (p.lfoDest)
    {
        case LfoDest::Pitch:  pitchOffset   = lfoRaw * d * d * 12.0f;          break;  // curva fina para vibrato
        case LfoDest::Cutoff: cutoffOctaves = lfoRaw * d * 4.0f;               break;
        case LfoDest::PWM:    pwOffset      = lfoRaw * d * 0.45f;              break;
        case LfoDest::Pan:    panOffset     = lfoRaw * d;                      break;
        case LfoDest::Amp:    ampMod        = 1.0f - d * 0.5f * (1.0f - lfoRaw); break;  // trémolo
    }

    // ---------- Matriz de modulación (4 ranuras) ----------
    // Escala con cantidad ±100 %: Cutoff ±4 oct · Pitch ±12 st · Level ±24 dB · Pan ±100 % · PWM ±45 %.
    float modLevelDb = 0.0f, fmIndexOctaves = 0.0f, syncModSemis = 0.0f;
    for (const auto& slot : mod.slots)
    {
        if (slot.source == ModSource::Off || std::abs (slot.amount) < 1.0e-5f)
            continue;

        float v = 0.0f;
        switch (slot.source)
        {
            case ModSource::Off:       break;
            case ModSource::Velocity:  v = velocity;                         break;  // 0..1
            case ModSource::Key:       v = (float) (note - 60) / 60.0f;      break;  // -1..1 (Do4 = 0)
            case ModSource::Lfo:       v = lfoRaw;                           break;  // -1..1, el LFO de este parcial
            case ModSource::FilterEnv: v = filterEnv.getLevel();             break;  // 0..1
            case ModSource::Macro1:    v = mod.macro1;                       break;
            case ModSource::Macro2:    v = mod.macro2;                       break;
            case ModSource::ModWheel:  v = mod.wheel;                        break;
        }

        const float x = v * slot.amount;
        switch (slot.destination)
        {
            case ModDest::Cutoff: cutoffOctaves += x * 4.0f;  break;
            case ModDest::Pitch:  pitchOffset   += x * 12.0f; break;
            case ModDest::Level:  modLevelDb    += x * 24.0f; break;
            case ModDest::Pan:    panOffset     += x;         break;
            case ModDest::PWM:    pwOffset      += x * 0.45f; break;
            case ModDest::Sync:   syncModSemis  += x * 24.0f;  break;   // ±100 %: ±24 st de ratio del esclavo
            case ModDest::Timbre: fmIndexOctaves += x * 3.0f;  break;   // ±100 %: índice FM ×8 / ÷8, brillo de la cuerda, agudos del piano
        }
    }
    if (std::abs (modLevelDb) > 1.0e-3f)
        ampMod *= std::pow (10.0f, std::clamp (modLevelDb, -60.0f, 24.0f) / 20.0f);

    pitchOffset += driftSemis;
    cutoffOctaves += driftCutoffOct;

    const double baseInc = 440.0 * std::exp2 ((pitchSemis + p.tuneSemis + pitchOffset - 69.0) / 12.0) / sampleRate;
    const double width = std::clamp ((double) (p.pulseWidth + pwOffset), 0.05, 0.95);
    const double pdAmount = (width - 0.05) / 0.9;        // D-073: en las ondas PD, Pulse W es la cantidad de distorsión
    const float syncSemis = std::clamp (p.syncSemis + syncModSemis, 0.0f, 48.0f);
    const bool syncOn = syncSemis > 0.01f;
    const double slaveRatio = std::exp2 ((double) syncSemis / 12.0);

    const float octaves = p.keyTrack * (float) (note - 60) / 12.0f
                        + p.filterEnvAmount * 7.0f * filterEnv.getLevel()
                        + p.velToCutoff * 4.0f * velocity
                        + cutoffOctaves;
    filter.setType (p.filterType);
    filter.setCutoffAndResonance (p.cutoffHz * std::exp2 (octaves), p.resonance);

    float panL, panR;
    panGains (p.pan + panOffset, panL, panR);
    const float gain = p.levelGain * velocityGain * ampMod;

    const int n = cachedUnison;

    if (pianoNote)
    {
        piano.setPitchRatio (std::exp2 (((double) pitchSemis + p.tuneSemis + pitchOffset - pianoRefSemis) / 12.0));
        piano.render (pianoLeft.data(), pianoRight.data(), numSamples);
    }

    if (epNote)
    {
        epiano.setPitchRatio (std::exp2 (((double) pitchSemis + p.tuneSemis + pitchOffset - pianoRefSemis) / 12.0));
        epiano.render (pianoLeft.data(), pianoRight.data(), numSamples, p.ep);
    }

    // Timbre en los pianos: estantería de agudos por encima de ~1,5 kHz (con Timbre 0 no toca nada).
    if ((pianoNote || epNote) && std::abs (fmIndexOctaves) > 1.0e-3f)
    {
        const float shelf = std::pow (10.0f, std::clamp (fmIndexOctaves, -3.0f, 3.0f) * 4.0f / 20.0f) - 1.0f;
        for (int i = 0; i < numSamples; ++i)
        {
            tiltLpL += tiltCoef * (pianoLeft[(size_t) i] - tiltLpL);
            tiltLpR += tiltCoef * (pianoRight[(size_t) i] - tiltLpR);
            pianoLeft[(size_t) i] += shelf * (pianoLeft[(size_t) i] - tiltLpL);
            pianoRight[(size_t) i] += shelf * (pianoRight[(size_t) i] - tiltLpR);
        }
    }
    else if (pianoNote || epNote)
    {
        // Mantener el estado del filtro siguiendo la señal, para que activar Timbre no dé un salto.
        tiltLpL = pianoLeft[(size_t) numSamples - 1];
        tiltLpR = pianoRight[(size_t) numSamples - 1];
    }

    if (strNote)
    {
        string.setPitchRatio (std::exp2 (((double) pitchSemis + p.tuneSemis + pitchOffset - pianoRefSemis) / 12.0));
        string.render (fmOut.data(), numSamples, p.str, fmIndexOctaves);
    }

    if (ogNote)
    {
        organ.setPitchRatio (std::exp2 (((double) pitchSemis + p.tuneSemis + pitchOffset - pianoRefSemis) / 12.0));
        organ.render (fmOut.data(), numSamples, p.organ, fmIndexOctaves);
    }

    if (mdNote)
    {
        modal.setPitchRatio (std::exp2 (((double) pitchSemis + p.tuneSemis + pitchOffset - pianoRefSemis) / 12.0));
        modal.render (fmOut.data(), numSamples, p.md, fmIndexOctaves);
    }

    if (fmNote)
        fm.render (fmOut.data(), numSamples,
                   440.0 * std::exp2 (((double) pitchSemis + p.tuneSemis + pitchOffset - 69.0) / 12.0),
                   std::exp2 (fmIndexOctaves), p.fm);

    // ---------- Ritmo de audio ----------
    for (int i = 0; i < numSamples; ++i)
    {
        float l = 0.0f, r = 0.0f;

        if (fmNote || strNote || mdNote || ogNote)
        {
            l = r = fmOut[(size_t) i];
        }
        else if (pianoNote || epNote)
        {
            l = pianoLeft[(size_t) i];
            r = pianoRight[(size_t) i];
        }
        else if (p.wave == dsp::Waveform::Noise)
        {
            l = r = noise.next() * 0.7f;
        }
        else
        {
            for (int k = 0; k < n; ++k)
            {
                const double inc = baseInc * detuneRatio[(size_t) k];
                double& ph = phases[(size_t) k];

                if (syncOn)
                {
                    // Hard sync (D-068): el maestro (ph) manda la altura; el esclavo reinicia su fase con él.
                    const float vs = dsp::syncSlaveStep (p.wave, ph, syncPhases[(size_t) k], syncPending[(size_t) k], inc, inc * slaveRatio, width);
                    l += vs * gainLeft[(size_t) k];
                    r += vs * gainRight[(size_t) k];
                    continue;
                }

                float v;
                switch (p.wave)
                {
                    case dsp::Waveform::Saw:      v = dsp::sawBlep (ph, inc);            break;
                    case dsp::Waveform::Square:   v = dsp::pulseBlep (ph, inc, width);   break;
                    case dsp::Waveform::Triangle: v = dsp::triangle (ph);                break;
                    case dsp::Waveform::Sine:     v = dsp::sine (ph);                    break;
                    case dsp::Waveform::Noise:    v = 0.0f;                              break;
                    case dsp::Waveform::PdSaw:
                    case dsp::Waveform::PdPulse:
                    case dsp::Waveform::PdReso:   v = dsp::pdWave (p.wave, ph, pdAmount, inc); break;
                }

                ph += inc;
                if (ph >= 1.0)
                    ph -= 1.0;
                syncPhases[(size_t) k] = ph;      // sin sync, el esclavo sigue al maestro: al activarlo no hay salto
                syncPending[(size_t) k] = 0.0f;

                l += v * gainLeft[(size_t) k];
                r += v * gainRight[(size_t) k];
            }
        }

        filter.process (l, r);
        filterEnv.process();

        const float g = ampEnv.process() * gain;
        left[i]  += l * g * panL;
        right[i] += r * g * panR;
        if (pianoNote && sendReso != nullptr)
        {
            const float mono = 0.5f * (l * panL + r * panR) * g;
            sendReso[i] += mono * p.pianoReso;
            sendRoom[i] += mono * p.pianoRoom;
        }
    }
}
}
