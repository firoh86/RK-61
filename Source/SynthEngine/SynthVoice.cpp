#include "SynthVoice.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace rk61
{
namespace
{
    constexpr float fadeTimeMs = 4.0f;            // fundido de robo de voz / kill
    constexpr float voiceOutputScale = 0.7f;      // una nota Saw v100 ≈ -11 dBFS con Master 0 dB
    constexpr float pedalUpThreshold = 0.02f;     // por debajo: pedal arriba

    // Medio pedal → cuánto se alarga el release (1 = normal).
    float pedalToReleaseScale (float pedal) noexcept
    {
        const float x = pedal / SynthVoice::pedalFullThreshold;   // 0..1
        const float open = 1.0f - x;
        return std::fmin (1.0f / (open * open), 200.0f);
    }

    const VoiceParams& defaultParams()
    {
        static const VoiceParams params = []
        {
            VoiceParams p;
            p.partials[0].active = true;
            return p;
        }();
        return params;
    }
}

void SynthVoice::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    for (auto& p : partials)
        p.prepare (sampleRate);
    fadeLength = std::max (1, (int) std::lround (fadeTimeMs * 0.001 * sampleRate));
    reset();
}

void SynthVoice::reset()
{
    active = false;
    keyDown = false;
    envelopesReleased = false;
    hasPending = false;
    pendingReleased = false;
    fadeRemaining = 0;
    glideRemaining = 0;
    lastPedal = 0.0f;
    for (auto& p : partials)
        p.reset();
}

void SynthVoice::start (int midiNote, float curvedVelocity, float startPitch, int glideSamples, std::uint64_t newAge)
{
    if (fadeRemaining > 0)
    {
        // La voz está fundiéndose: la nota nueva espera al final del fundido.
        hasPending = true;
        pendingNote = midiNote;
        pendingVelocity = curvedVelocity;
        pendingStartPitch = startPitch;
        pendingGlide = glideSamples;
        pendingAge = newAge;
        pendingReleased = false;
        return;
    }

    beginNote (midiNote, curvedVelocity, startPitch, glideSamples, newAge);
}

void SynthVoice::legatoTo (int midiNote, int glideSamples)
{
    if (! active || fadeRemaining > 0)
        return;

    note = midiNote;
    keyDown = true;
    targetPitch = (float) midiNote;

    if (glideSamples > 0)
    {
        glideStep = (targetPitch - pitch) / (float) glideSamples;
        glideRemaining = glideSamples;
    }
    else
    {
        pitch = targetPitch;
        glideRemaining = 0;
    }

    // Si las envolventes ya estaban en release (pedal a medias), vuelven a sostener.
    if (envelopesReleased)
    {
        for (auto& p : partials)
            p.reattack();
        envelopesReleased = false;
    }
}

void SynthVoice::steal (int midiNote, float curvedVelocity, float startPitch, int glideSamples, std::uint64_t newAge)
{
    hasPending = true;
    pendingNote = midiNote;
    pendingVelocity = curvedVelocity;
    pendingStartPitch = startPitch;
    pendingGlide = glideSamples;
    pendingAge = newAge;
    pendingReleased = false;

    if (active)
        beginFade();
    else
    {
        hasPending = false;
        beginNote (midiNote, curvedVelocity, startPitch, glideSamples, newAge);
    }
}

void SynthVoice::kill()
{
    hasPending = false;

    if (active && fadeRemaining == 0)
        beginFade();
}

void SynthVoice::noteReleased (int midiNote, float pedal)
{
    if (hasPending)
    {
        if (pendingNote == midiNote)
            pendingReleased = true;
        return;
    }

    if (active && keyDown && note == midiNote)
        keyUp (pedal);
}

void SynthVoice::keyUp (float pedal)
{
    if (hasPending)
    {
        pendingReleased = true;
        return;
    }

    keyDown = false;
    applyPedal (pedal);
}

void SynthVoice::releaseEnvelopes (float releaseScale)
{
    for (auto& p : partials)
    {
        if (! envelopesReleased)
            p.noteOff();
        p.setReleaseScale (releaseScale);
    }
    envelopesReleased = true;
}

void SynthVoice::applyPedal (float pedal)
{
    lastPedal = pedal;

    if (keyDown || ! active || fadeRemaining > 0)
        return;

    if (pedal >= pedalFullThreshold)
    {
        // Pedal a fondo: la nota sigue su curva normal; si ya se estaba apagando,
        // se congela en el nivel actual (apagadores levantados).
        if (envelopesReleased)
            for (auto& p : partials)
                p.setReleaseScale (std::numeric_limits<float>::infinity());
    }
    else
    {
        releaseEnvelopes (pedal > pedalUpThreshold ? pedalToReleaseScale (pedal) : 1.0f);
    }
}

bool SynthVoice::isReleasing() const noexcept
{
    return active && ! keyDown && lastPedal <= pedalUpThreshold;
}

void SynthVoice::beginNote (int midiNote, float curvedVelocity, float startPitch, int glideSamples, std::uint64_t newAge)
{
    const bool hardStart = ! active;

    note = midiNote;
    keyDown = true;
    envelopesReleased = false;
    age = newAge;

    targetPitch = (float) midiNote;

    if (glideSamples > 0 && std::abs (startPitch - targetPitch) > 1.0e-4f)
    {
        pitch = startPitch;
        glideStep = (targetPitch - startPitch) / (float) glideSamples;
        glideRemaining = glideSamples;
    }
    else
    {
        pitch = targetPitch;
        glideRemaining = 0;
    }

    const auto& params = currentParams != nullptr ? *currentParams : defaultParams();
    const auto seedBase = (std::uint32_t) (newAge * 2654435761ull) ^ (std::uint32_t) (midiNote * 40503);

    for (int k = 0; k < maxPartials; ++k)
        partials[(size_t) k].setOrganPercussionArmed (organPercArmed);
    organPercArmed = true;

    for (int k = 0; k < maxPartials; ++k)
        partials[(size_t) k].noteOn (midiNote, curvedVelocity, seedBase + (std::uint32_t) k * 97u, hardStart,
                                     params.partials[(size_t) k]);

    active = true;
}

void SynthVoice::beginFade()
{
    fadeRemaining = fadeLength;
}

void SynthVoice::render (float* left, float* right, int numSamples, const float* bendSemis, const VoiceParams& params,
                         float* sendReso, float* sendRoom)
{
    int i = 0;

    while (active && i < numSamples)
    {
        const int n = std::min (Partial::maxBlock, numSamples - i);

        // Tono del sub-bloque: glide (lineal en semitonos) + pitch bend.
        const float semis = pitch + bendSemis[i];
        if (glideRemaining > 0)
        {
            const int steps = std::min (n, glideRemaining);
            pitch += glideStep * (float) steps;
            glideRemaining -= steps;
            if (glideRemaining == 0)
                pitch = targetPitch;
        }

        std::fill (mixLeft.begin(), mixLeft.begin() + n, 0.0f);
        std::fill (mixRight.begin(), mixRight.begin() + n, 0.0f);
        const bool sends = sendReso != nullptr && sendRoom != nullptr;
        if (sends)
        {
            std::fill (mixReso.begin(), mixReso.begin() + n, 0.0f);
            std::fill (mixRoom.begin(), mixRoom.begin() + n, 0.0f);
        }

        bool anySounding = false;
        for (int k = 0; k < maxPartials; ++k)
        {
            const auto& pp = params.partials[(size_t) k];
            auto& partial = partials[(size_t) k];

            if (pp.active && partial.isActive())
            {
                partial.render (mixLeft.data(), mixRight.data(), n, semis, pp, params.mod,
                                sends ? mixReso.data() : nullptr, sends ? mixRoom.data() : nullptr);
                anySounding = true;
            }
        }

        // Mezcla con el fundido de robo/kill (muestra a muestra).
        int consumed = n;
        bool fadeFinished = false;

        for (int j = 0; j < n; ++j)
        {
            float fadeGain = 1.0f;

            if (fadeRemaining > 0)
            {
                fadeGain = (float) fadeRemaining / (float) fadeLength;
                if (--fadeRemaining == 0)
                {
                    fadeFinished = true;
                    consumed = j + 1;
                }
            }

            left[i + j]  += mixLeft[(size_t) j]  * voiceOutputScale * fadeGain;
            right[i + j] += mixRight[(size_t) j] * voiceOutputScale * fadeGain;
            if (sends)
            {
                sendReso[i + j] += mixReso[(size_t) j] * voiceOutputScale * fadeGain;
                sendRoom[i + j] += mixRoom[(size_t) j] * voiceOutputScale * fadeGain;
            }

            if (fadeFinished)
                break;
        }

        i += consumed;

        if (fadeFinished)
        {
            // Fin del fundido: silencio total y, si hay nota pendiente, arrancarla.
            for (auto& p : partials)
                p.reset();
            active = false;

            if (hasPending)
            {
                hasPending = false;
                beginNote (pendingNote, pendingVelocity, pendingStartPitch, pendingGlide, pendingAge);
                if (pendingReleased)
                    keyUp (lastPedal);
            }
            continue;
        }

        if (! anySounding && fadeRemaining == 0)
        {
            active = false;
            return;
        }
    }
}
}
