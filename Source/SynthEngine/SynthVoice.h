#pragma once

#include <array>
#include <cstdint>

#include "Partial.h"

namespace rk61
{
// Parámetros que la voz lee en cada bloque (copiados desde el APVTS por el procesador).
struct VoiceParams
{
    std::array<PartialParams, maxPartials> partials;
    ModulationParams mod;    // matriz, macros y rueda (la rueda la suaviza el VoiceManager)
};

// =====================================================================================
//  SynthVoice — una voz polifónica con hasta 4 parciales en paralelo.
//
//  La voz se encarga de lo que es común a todos los parciales:
//   · nota, velocidad, glide y pitch bend;
//   · robo de voz limpio: steal() funde la voz en ~4 ms y luego arranca la nota nueva;
//   · medio pedal: applyPedal() decide si la nota se mantiene, se apaga despacio
//     o se apaga normal, según la posición continua del pedal (0..1).
//  Cada parcial tiene sus propias envolventes, filtro y LFO (Partial.h).
// =====================================================================================
class SynthVoice
{
public:
    void prepare (double sampleRate);
    void reset();

    // Arranca una nota. startPitch = tono de partida para el glide (semitonos MIDI);
    // si glideSamples == 0 se ignora. Si la voz ya sonaba, el ataque parte del nivel actual.
    void start (int midiNote, float curvedVelocity, float startPitch, int glideSamples, std::uint64_t age);

    // Cambia de nota sin redisparar las envolventes (legato en modo Mono).
    void legatoTo (int midiNote, int glideSamples);

    // Funde rápidamente y, al terminar, arranca la nota indicada (robo de voz).
    void steal (int midiNote, float curvedVelocity, float startPitch, int glideSamples, std::uint64_t age);

    // Funde rápidamente y se queda en silencio (All Sound Off / Panic).
    void kill();

    // Tecla soltada / estado del pedal (0 = arriba, 1 = a fondo).
    // noteReleased() solo actúa si la voz toca (o va a tocar) esa nota.
    void noteReleased (int midiNote, float pedal);
    void keyUp (float pedal);
    void applyPedal (float pedal);

    // Suma la salida de la voz en L/R. bendSemis: pitch bend por muestra (semitonos).
    void render (float* left, float* right, int numSamples, const float* bendSemis, const VoiceParams& params,
                 float* sendReso = nullptr, float* sendRoom = nullptr);

    // Parámetros vigentes: se usan al arrancar notas (unison, sensibilidad a velocidad…).
    void setCurrentParams (const VoiceParams* p) noexcept { currentParams = p; }

    bool  isActive() const noexcept           { return active; }
    bool  isKeyDown() const noexcept          { return keyDown; }
    // Percusión del órgano de disparo único: solo suena si no había ninguna tecla pulsada (Fase 11b).
    void  setOrganPercussionArmed (bool armed) noexcept { organPercArmed = armed; }
    bool  isFadingOut() const noexcept        { return fadeRemaining > 0; }
    bool  isReleasing() const noexcept;       // tecla arriba y sin pedal que la mantenga
    bool  isHeldByPedal() const noexcept      { return active && ! keyDown && ! isReleasing(); }
    int   getNote() const noexcept            { return hasPending ? pendingNote : note; }
    float getCurrentPitch() const noexcept    { return pitch; }
    std::uint64_t getAge() const noexcept     { return hasPending ? pendingAge : age; }

    // Umbral a partir del cual el pedal se considera pisado a fondo.
    static constexpr float pedalFullThreshold = 0.95f;

private:
    void beginNote (int midiNote, float curvedVelocity, float startPitch, int glideSamples, std::uint64_t newAge);
    void beginFade();
    void releaseEnvelopes (float releaseScale);

    double sampleRate = 44100.0;
    std::array<Partial, maxPartials> partials;
    const VoiceParams* currentParams = nullptr;

    bool  active = false;
    bool  keyDown = false;
    bool  organPercArmed = true;
    bool  envelopesReleased = false;
    int   note = 60;
    std::uint64_t age = 0;

    // Tono y glide (en semitonos MIDI)
    float pitch = 60.0f;
    float targetPitch = 60.0f;
    float glideStep = 0.0f;
    int   glideRemaining = 0;

    // Fundido rápido (robo / kill)
    int   fadeLength = 192;
    int   fadeRemaining = 0;
    bool  hasPending = false;
    int   pendingNote = 60;
    float pendingVelocity = 1.0f;
    float pendingStartPitch = 60.0f;
    int   pendingGlide = 0;
    std::uint64_t pendingAge = 0;
    bool  pendingReleased = false;   // la tecla de la nota pendiente ya se soltó

    float lastPedal = 0.0f;

    // Mezcla de los parciales de un sub-bloque (memoria fija, sin reservas en audio)
    std::array<float, Partial::maxBlock> mixLeft {}, mixRight {}, mixReso {}, mixRoom {};
};
}
