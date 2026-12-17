#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include "FX/Chorus.h"
#include "FX/Drive.h"
#include "FX/Eq3.h"
#include "FX/Leslie.h"
#include "FX/Reverb.h"
#include "FX/StereoDelay.h"

namespace rk61
{
// Valores de los efectos master, copiados del APVTS por el procesador en cada bloque.
struct MasterFxParams
{
    bool  chorusOn = false;
    fx::Chorus::Mode chorusMode = fx::Chorus::Mode::I;
    float chorusMix = 0.5f;
    float modRateHz = 0.4f, modFeedback = 0.5f;     // Phaser / Flanger

    bool  delayOn = false;
    float delayTimeMs = 375.0f, delayFeedback = 0.35f, delayMix = 0.25f;

    bool  reverbOn = false;
    float reverbSize = 0.5f, reverbDecay = 2.0f, reverbTone = 0.6f, reverbMix = 0.2f;

    float eqLowDb = 0.0f, eqMidDb = 0.0f, eqHighDb = 0.0f;

    bool  leslieOn = false, leslieFast = false;     // Fase 11b
    float leslieDrive = 0.2f, leslieMix = 1.0f;

    float drive = 0.0f;                             // D-072: saturación antes del Leslie
};

// =====================================================================================
//  MasterFX — cadena de efectos global (Fase 3):
//      Drive → Leslie → Chorus → Delay → Reverb → EQ 3 bandas   (Leslie: Fase 11b)
//  (después, en el procesador: Master Gain → limitador → medidor).
//
//  Chorus, Delay y Reverb tienen ON/OFF (D-013). El EQ está siempre activo.
//  Toda la memoria se reserva en prepare(); process() es apto para el hilo de audio.
// =====================================================================================
class MasterFX
{
public:
    void prepare (double sampleRate)
    {
        drive.prepare (sampleRate);
        leslie.prepare (sampleRate);
        chorus.prepare (sampleRate);
        delay.prepare (sampleRate);
        reverb.prepare (sampleRate);
        eq.prepare (sampleRate);
    }

    void reset()
    {
        drive.reset();
        leslie.reset();
        chorus.reset();
        delay.reset();
        reverb.reset();
        eq.reset();
    }

    void setParameters (const MasterFxParams& p) noexcept
    {
        drive.setAmount (p.drive);
        leslie.setParameters (p.leslieOn, p.leslieFast, p.leslieDrive, p.leslieMix);
        chorus.setParameters (p.chorusOn, p.chorusMode, p.chorusMix, p.modRateHz, p.modFeedback);
        delay.setParameters (p.delayOn, p.delayTimeMs, p.delayFeedback, p.delayMix);
        reverb.setParameters (p.reverbOn, p.reverbSize, p.reverbDecay, p.reverbTone, p.reverbMix);
        eq.setGains (p.eqLowDb, p.eqMidDb, p.eqHighDb);
    }

    void process (juce::AudioBuffer<float>& buffer, int numSamples) noexcept
    {
        float* l = buffer.getWritePointer (0);
        float* r = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;

        drive.process (l, r, numSamples);
        leslie.process (l, r, numSamples);
        chorus.process (l, r, numSamples);
        delay.process (l, r, numSamples);
        reverb.process (l, r, numSamples);
        eq.process (l, r, numSamples);
    }

private:
    fx::Drive drive;
    fx::Leslie leslie;
    fx::Chorus chorus;
    fx::StereoDelay delay;
    fx::Reverb reverb;
    fx::Eq3 eq;
};
}
