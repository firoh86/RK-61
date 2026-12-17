#pragma once

#include <cmath>
#include <functional>
#include <limits>

namespace rk61::dsp
{
// =====================================================================================
//  Envelope — ADSR con curvas exponenciales tipo analógico (método de N. Redmon).
//
//  · Sin reservas de memoria, apto para el hilo de audio.
//  · noteOn() arranca el ataque DESDE EL NIVEL ACTUAL (sin saltos al redisparar).
//  · setReleaseScale() alarga o congela el Release: lo usa el medio pedal.
//      scale = 1        → release normal
//      scale > 1        → release más lento (apagadores a medio levantar)
//      scale = infinito → nivel congelado (pedal pisado del todo durante el release)
// =====================================================================================
class Envelope
{
public:
    enum class Stage { Idle, Attack, Decay, Sustain, Release };

    void setSampleRate (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
        recalculate();
    }

    void setParameters (float attackMs, float decayMs, float sustainLevel, float releaseMs) noexcept
    {
        const std::equal_to<float> same;
        if (same (attackMs, aMs) && same (decayMs, dMs) && same (sustainLevel, sLevel) && same (releaseMs, rMs))
            return;

        aMs = attackMs; dMs = decayMs; sLevel = sustainLevel; rMs = releaseMs;
        recalculate();
    }

    void setReleaseScale (float scale) noexcept
    {
        if (std::equal_to<float>() (scale, releaseScale))
            return;

        releaseScale = scale;
        recalculateRelease();
    }

    void noteOn() noexcept
    {
        releaseScale = 1.0f;
        recalculateRelease();
        stage = Stage::Attack;
    }

    void noteOff() noexcept
    {
        if (stage != Stage::Idle)
            stage = Stage::Release;
    }

    void reset() noexcept
    {
        stage = Stage::Idle;
        level = 0.0f;
        releaseScale = 1.0f;
        recalculateRelease();
    }

    float process() noexcept
    {
        switch (stage)
        {
            case Stage::Idle:
                break;

            case Stage::Attack:
                level = attackBase + level * attackCoef;
                if (level >= 1.0f || attackCoef <= 0.0f)
                {
                    level = 1.0f;
                    stage = Stage::Decay;
                }
                break;

            case Stage::Decay:
                level = decayBase + level * decayCoef;
                if (level <= sLevel || decayCoef <= 0.0f)
                {
                    level = sLevel;
                    stage = Stage::Sustain;
                }
                break;

            case Stage::Sustain:
                level = sLevel;
                break;

            case Stage::Release:
                level = releaseBase + level * releaseCoef;
                if (level <= silenceThreshold)
                {
                    level = 0.0f;
                    stage = Stage::Idle;
                }
                break;
        }

        return level;
    }

    bool  isActive() const noexcept   { return stage != Stage::Idle; }
    Stage getStage() const noexcept   { return stage; }
    float getLevel() const noexcept   { return level; }

private:
    // Relaciones de curvatura: ataque algo curvado (sensación analógica),
    // caída y release casi exponenciales puros.
    static constexpr float attackRatio = 0.3f;
    static constexpr float decayReleaseRatio = 0.0001f;
    static constexpr float silenceThreshold = 1.0e-5f; // ≈ -100 dB

    static float coefficient (double samples, float ratio) noexcept
    {
        if (samples <= 1.0)
            return 0.0f;

        return (float) std::exp (-std::log ((1.0 + ratio) / ratio) / samples);
    }

    void recalculate() noexcept
    {
        attackCoef = coefficient (aMs * 0.001 * sampleRate, attackRatio);
        attackBase = (1.0f + attackRatio) * (1.0f - attackCoef);

        decayCoef = coefficient (dMs * 0.001 * sampleRate, decayReleaseRatio);
        decayBase = (sLevel - decayReleaseRatio) * (1.0f - decayCoef);

        recalculateRelease();
    }

    void recalculateRelease() noexcept
    {
        if (! std::isfinite (releaseScale))
        {
            releaseCoef = 1.0f;   // nivel congelado
            releaseBase = 0.0f;
            return;
        }

        releaseCoef = coefficient (rMs * 0.001 * sampleRate * releaseScale, decayReleaseRatio);
        releaseBase = -decayReleaseRatio * (1.0f - releaseCoef);
    }

    double sampleRate = 44100.0;
    float aMs = 2.0f, dMs = 800.0f, sLevel = 0.6f, rMs = 350.0f;
    float releaseScale = 1.0f;

    float attackCoef = 0.0f, attackBase = 0.0f;
    float decayCoef = 0.0f,  decayBase = 0.0f;
    float releaseCoef = 0.0f, releaseBase = 0.0f;

    Stage stage = Stage::Idle;
    float level = 0.0f;
};
}
