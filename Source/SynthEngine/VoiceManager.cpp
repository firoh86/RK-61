#include "VoiceManager.h"

#include <cmath>

namespace rk61
{
namespace
{
    constexpr float bendSmoothingMs = 4.0f;
}

void VoiceManager::prepare (double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate;

    for (auto& v : voices)
    {
        v.prepare (sampleRate);
        v.setCurrentParams (&voiceParams);
    }

    bendBuffer.assign ((size_t) juce::jmax (1, maxBlockSize), 0.0f);
    bendSmoothingCoef = 1.0f - (float) std::exp (-1.0 / (bendSmoothingMs * 0.001 * sampleRate));

    reset();
}

void VoiceManager::reset()
{
    for (auto& v : voices)
        v.reset();

    pedal = 0.0f;
    bendTarget = bendCurrent = bendNormalised = 0.0f;
    modWheelTarget = voiceParams.mod.wheel = 0.0f;
    monoStackCount = 0;
    hasLastPlayedPitch = false;

    monitor.activeVoices = 0;
    monitor.pedal = 0.0f;
    monitor.pitchBend = 0.0f;
}

void VoiceManager::setGlobalSettings (const GlobalSettings& newSettings)
{
    const bool modeChanged = newSettings.voiceMode != settings.voiceMode;
    settings = newSettings;

    // Al cambiar Poly/Mono se silencia todo para no dejar notas colgadas.
    if (modeChanged)
        allSoundOff();

    bendTarget = bendNormalised * (float) settings.pitchBendRange;
}

// -------------------------------------------------------------------------------------
//  MIDI
// -------------------------------------------------------------------------------------
void VoiceManager::handleMidiMessage (const juce::MidiMessage& m)
{
    monitor.eventCounter.fetch_add (1, std::memory_order_relaxed);
    if (m.isNoteOnOrOff())
        monitor.lastNoteChannel = m.getChannel();

    if (m.isNoteOn())                       // isNoteOn() ya excluye velocidad 0
    {
        noteOn (m.getNoteNumber(), m.getVelocity());
    }
    else if (m.isNoteOff (true))            // incluye Note On con velocidad 0
    {
        noteOff (m.getNoteNumber());
    }
    else if (m.isPitchWheel())
    {
        bendNormalised = juce::jlimit (-1.0f, 1.0f, (float) (m.getPitchWheelValue() - 8192) / 8192.0f);
        bendTarget = bendNormalised * (float) settings.pitchBendRange;
        monitor.pitchBend = bendNormalised;
    }
    else if (m.isController() && m.getControllerNumber() == 1)    // rueda de modulación
    {
        // Confirmado: el GO:KEYS 3 la envía (rueda en BEND&MOD). Añade profundidad al LFO
        // de cada parcial según "Wheel > LFO" (D-027).
        monitor.modWheel = m.getControllerValue();
        modWheelTarget = (float) m.getControllerValue() / 127.0f;
    }
    else if (m.isController() && m.getControllerNumber() == 32)   // banco (LSB)
    {
        bankLsb = m.getControllerValue();
    }
    else if (m.isController() && m.getControllerNumber() == 0)    // banco (MSB)
    {
        bankMsb = m.getControllerValue();
    }
    else if (m.isProgramChange())
    {
        // Diagnóstico: 2 · canal · LSB del banco · programa
        monitor.lastOther = (2 << 24) | (m.getChannel() << 16) | (bankLsb << 8) | m.getProgramChangeNumber();
        // La UI no carga nada aquí (hilo de audio): el procesador lo recoge en el hilo de mensajes.
        const int value = bankLsb * 128 + m.getProgramChangeNumber();
        constexpr int range = 128 * 128;
        int delta = lastProgram >= 0 ? value - lastProgram : 0;
        if (delta > range / 2) delta -= range;
        if (delta < -range / 2) delta += range;
        // Los botones de categoría mandan siempre el primer sonido de su categoría. Si el número no es
        // uno de esos, es la rueda: al girarla deprisa los mensajes pueden llegar agrupados (±2, ±3…)
        // y eso no puede tomarse por un botón, porque saltaría de categoría (D-085).
        constexpr int b96 = 96 * 128, b97 = 97 * 128;
        const bool isStart = value == b96 || value == b96 + 21 || value == b96 + 39 || value == b96 + 53 || value == b97 + 69;
        if (lastProgram >= 0 && (std::abs (delta) == 1 || (! isStart && delta != 0 && std::abs (delta) <= 4)))
            monitor.dialSteps.fetch_add (delta, std::memory_order_relaxed);   // dial o flechas
        else if (lastProgram >= 0 && delta == 0 && ! isStart)
        {
            // Mismo número que el anterior y no es un botón: nada que hacer.
        }
        else
        {
            monitor.buttonValue = value;                                       // botón (o el primero: la UI decide)
            monitor.buttonCounter.fetch_add (1, std::memory_order_release);
        }
        lastProgram = value;
        monitor.program = value;
        monitor.programCounter.fetch_add (1, std::memory_order_release);
    }
    else if (m.isController() && m.getControllerNumber() == 64)   // pedal continuo
    {
        setPedal ((float) m.getControllerValue() / 127.0f);
    }
    else if (m.isAllSoundOff())             // CC120
    {
        allSoundOff();
    }
    else if (m.isAllNotesOff())             // CC123
    {
        allNotesOff();
    }
    else if (m.isResetAllControllers())     // CC121
    {
        setPedal (0.0f);
        bendNormalised = bendTarget = 0.0f;
        monitor.pitchBend = 0.0f;
        modWheelTarget = 0.0f;                    // la norma MIDI también resetea la modulación
        monitor.modWheel = 0;
    }
    else if (m.isController() && m.getControllerNumber() >= 124)
    {
        // CC124–127 (cambios Omni/Mono/Poly) implican All Notes Off según la norma MIDI.
        allNotesOff();
    }
    else if (m.isController() && learnMap != nullptr
             && learnMap->handleController (m.getChannel(), m.getControllerNumber(), m.getControllerValue()))
    {
        // CC aprendido o asignado con MIDI Learn (D-076): el valor lo aplica la interfaz en el hilo de mensajes.
        monitor.lastOther = (1 << 24) | (m.getChannel() << 16) | (m.getControllerNumber() << 8) | m.getControllerValue();
    }
    else if (m.isController() && (m.getControllerNumber() == 74 || m.getControllerNumber() == 71))
    {
        // Knobs de brillo y resonancia (los envían, entre otros, Arturia MiniLab 3 y KeyLab Essential mk3):
        // pasan a la Macro 1 y a la Macro 2. La UI los recoge en el hilo de mensajes (como el Program Change).
        (m.getControllerNumber() == 74 ? monitor.cc74 : monitor.cc71) = m.getControllerValue();
        monitor.lastOther = (1 << 24) | (m.getChannel() << 16) | (m.getControllerNumber() << 8) | m.getControllerValue();
    }
    else if (m.isController())
    {
        // CC que el RK-61 aún no usa: se muestra en la barra de estado (1 · canal · número · valor).
        monitor.lastOther = (1 << 24) | (m.getChannel() << 16) | (m.getControllerNumber() << 8) | m.getControllerValue();
    }
}

void VoiceManager::noteOn (int note, int velocity)
{
    monitor.lastNote = note;
    monitor.lastVelocity = velocity;

    const float curved = curveVelocity (velocity);

    if (settings.voiceMode == VoiceMode::Mono)
        monoNoteOn (note, curved);
    else
        polyNoteOn (note, curved);
}

void VoiceManager::noteOff (int note)
{
    if (settings.voiceMode == VoiceMode::Mono)
    {
        monoNoteOff (note);
        return;
    }

    for (auto& v : voices)
        v.noteReleased (note, pedal);
}

void VoiceManager::polyNoteOn (int note, float curvedVelocity)
{
    const bool keysHeld = anyKeyHeld();
    const int glide = glideSamplesFor (keysHeld);
    const float startPitch = lastPlayedPitch;
    for (auto& v : voices)
        v.setOrganPercussionArmed (! keysHeld);

    lastPlayedPitch = (float) note;
    hasLastPlayedPitch = true;
    ++ageCounter;

    // 1) Re-pulsar una tecla que ya suena: se reutiliza su voz (sin acumular copias).
    for (auto& v : voices)
    {
        if (v.isActive() && v.getNote() == note)
        {
            v.start (note, curvedVelocity, startPitch, glide, ageCounter);
            return;
        }
    }

    // 2) Voz libre.
    for (auto& v : voices)
    {
        if (! v.isActive())
        {
            v.start (note, curvedVelocity, startPitch, glide, ageCounter);
            return;
        }
    }

    // 3) Robo con fundido.
    findVoiceToSteal().steal (note, curvedVelocity, startPitch, glide, ageCounter);
}

SynthVoice& VoiceManager::findVoiceToSteal()
{
    // Prioridad: 0 = en release, 1 = sostenida por pedal, 2 = tecla pulsada.
    // Dentro de la misma prioridad, la más antigua. Las voces que ya se están
    // fundiendo se evitan salvo que no quede otra.
    SynthVoice* best = nullptr;
    int bestRank = 1000;
    std::uint64_t bestAge = 0;

    for (auto& v : voices)
    {
        int rank = v.isReleasing() ? 0 : (v.isHeldByPedal() ? 1 : 2);
        if (v.isFadingOut())
            rank += 10;

        if (best == nullptr || rank < bestRank || (rank == bestRank && v.getAge() < bestAge))
        {
            best = &v;
            bestRank = rank;
            bestAge = v.getAge();
        }
    }

    return *best;
}

void VoiceManager::monoNoteOn (int note, float curvedVelocity)
{
    const bool wasHeld = monoStackCount > 0;

    // Quitar la nota si ya estaba en la pila y apilarla arriba.
    int w = 0;
    for (int r = 0; r < monoStackCount; ++r)
        if (monoStack[(size_t) r] != note)
            monoStack[(size_t) w++] = monoStack[(size_t) r];
    monoStackCount = w;

    if (monoStackCount == monoStackSize)
    {
        for (int i = 1; i < monoStackSize; ++i)
            monoStack[(size_t) i - 1] = monoStack[(size_t) i];
        --monoStackCount;
    }

    monoStack[(size_t) monoStackCount++] = note;

    auto& v = voices[0];
    const int glide = glideSamplesFor (wasHeld);
    const float startPitch = v.isActive() ? v.getCurrentPitch() : lastPlayedPitch;

    if (wasHeld && v.isActive() && ! v.isFadingOut())
        v.legatoTo (note, glide);                       // legato: sin redisparar
    else
    {
        v.setOrganPercussionArmed (! wasHeld);
        v.start (note, curvedVelocity, startPitch, glide, ++ageCounter);
    }

    lastPlayedPitch = (float) note;
    hasLastPlayedPitch = true;
}

void VoiceManager::monoNoteOff (int note)
{
    int w = 0;
    for (int r = 0; r < monoStackCount; ++r)
        if (monoStack[(size_t) r] != note)
            monoStack[(size_t) w++] = monoStack[(size_t) r];
    monoStackCount = w;

    auto& v = voices[0];

    if (monoStackCount > 0)
    {
        // Volver a la nota que sigue pulsada (prioridad a la última).
        if (v.isActive() && v.getNote() == note)
        {
            const int previous = monoStack[(size_t) monoStackCount - 1];
            v.legatoTo (previous, glideSamplesFor (true));
            lastPlayedPitch = (float) previous;
        }
        return;
    }

    v.noteReleased (note, pedal);
}

void VoiceManager::setPedal (float value)
{
    pedal = juce::jlimit (0.0f, 1.0f, value);
    monitor.pedal = pedal;

    for (auto& v : voices)
        v.applyPedal (pedal);
}

void VoiceManager::allNotesOff()
{
    monoStackCount = 0;

    for (auto& v : voices)
        if (v.isActive())
            v.keyUp (pedal);
}

void VoiceManager::allSoundOff()
{
    monoStackCount = 0;

    for (auto& v : voices)
        v.kill();
}

void VoiceManager::panic()
{
    allSoundOff();
    setPedal (0.0f);
    bendNormalised = bendTarget = bendCurrent = 0.0f;
    monitor.pitchBend = 0.0f;
    modWheelTarget = voiceParams.mod.wheel = 0.0f;
}

// -------------------------------------------------------------------------------------
//  Audio
// -------------------------------------------------------------------------------------
bool VoiceManager::isKeyHeld (int note) const noexcept
{
    for (const auto& v : voices)
        if (v.isActive() && v.isKeyDown() && v.getNote() == note)
            return true;
    return false;
}

void VoiceManager::renderNextBlock (juce::AudioBuffer<float>& buffer, int startSample, int numSamples,
                                    float* sendReso, float* sendRoom)
{
    const int numChannels = buffer.getNumChannels();
    if (numChannels == 0)
        return;

    const int chunkMax = (int) bendBuffer.size();

    while (numSamples > 0)
    {
        const int n = juce::jmin (numSamples, chunkMax);

        // Rueda de modulación suavizada (≈ 10 ms) para que el LFO no dé saltos.
        voiceParams.mod.wheel += (modWheelTarget - voiceParams.mod.wheel)
                                * juce::jmin (1.0f, (float) n / (0.01f * (float) sampleRate));

        // Pitch bend suavizado muestra a muestra (evita escalones audibles).
        for (int i = 0; i < n; ++i)
        {
            bendCurrent += (bendTarget - bendCurrent) * bendSmoothingCoef;
            bendBuffer[(size_t) i] = bendCurrent;
        }

        float* left  = buffer.getWritePointer (0, startSample);
        float* right = numChannels > 1 ? buffer.getWritePointer (1, startSample) : nullptr;

        for (auto& v : voices)
        {
            if (! v.isActive())
                continue;

            if (right != nullptr)
            {
                v.render (left, right, n, bendBuffer.data(), voiceParams,
                          sendReso != nullptr ? sendReso + startSample : nullptr,
                          sendRoom != nullptr ? sendRoom + startSample : nullptr);
            }
            else
            {
                // Salida mono: L y R caen en el mismo canal; se compensa a la mitad abajo.
                v.render (left, left, n, bendBuffer.data(), voiceParams);
            }
        }

        if (right == nullptr)
            juce::FloatVectorOperations::multiply (left, 0.5f, n);

        startSample += n;
        numSamples  -= n;
    }
}

// -------------------------------------------------------------------------------------
//  Utilidades
// -------------------------------------------------------------------------------------
int VoiceManager::getActiveVoiceCount() const noexcept
{
    int count = 0;
    for (const auto& v : voices)
        if (v.isActive())
            ++count;
    return count;
}

float VoiceManager::curveVelocity (int velocity) const noexcept
{
    const float x = juce::jlimit (0.0f, 1.0f, (float) velocity / 127.0f);

    switch (settings.velocityCurve)
    {
        case VelocityCurve::Soft:   return std::pow (x, 0.6f);   // menos fuerza para sonar fuerte
        case VelocityCurve::Hard:   return std::pow (x, 1.7f);   // hace falta más fuerza
        case VelocityCurve::Normal: break;
    }
    return x;
}

int VoiceManager::glideSamplesFor (bool anotherKeyHeld) const noexcept
{
    if (settings.glideTimeMs <= 0.0f || ! hasLastPlayedPitch)
        return 0;

    if (settings.glideMode == GlideMode::Legato && ! anotherKeyHeld)
        return 0;

    return juce::jmax (1, (int) std::lround (settings.glideTimeMs * 0.001 * sampleRate));
}

bool VoiceManager::anyKeyHeld() const noexcept
{
    for (const auto& v : voices)
        if (v.isActive() && v.isKeyDown())
            return true;
    return false;
}
}
