#pragma once

#include <cmath>
#include <cstdint>

namespace rk61::dsp
{
// =====================================================================================
//  Osciladores con antialiasing PolyBLEP (Fase 2).
//
//  · phase en [0, 1), inc = frecuencia / frecuencia de muestreo.
//  · PolyBLEP suaviza los saltos de las ondas Saw y Square: sin él los agudos
//    producen "aliasing" (tonos metálicos que no pertenecen a la nota).
//  · Triangle sin corrección: sus armónicos caen 12 dB/oct y el aliasing es mínimo.
// =====================================================================================
enum class Waveform { Saw = 0, Square = 1, Triangle = 2, Sine = 3, Noise = 4, PdSaw = 5, PdPulse = 6, PdReso = 7 };

inline float polyBlep (double t, double dt) noexcept
{
    if (t < dt)
    {
        t /= dt;
        return (float) (t + t - t * t - 1.0);
    }
    if (t > 1.0 - dt)
    {
        t = (t - 1.0) / dt;
        return (float) (t * t + t + t + 1.0);
    }
    return 0.0f;
}

// Saw descendente→ascendente en [-1, 1] con corrección PolyBLEP.
inline float sawBlep (double phase, double inc) noexcept
{
    return (float) (2.0 * phase - 1.0) - polyBlep (phase, inc);
}

// Pulso con ancho variable (0.05–0.95) y corrección en ambos flancos.
inline float pulseBlep (double phase, double inc, double width) noexcept
{
    float v = phase < width ? 1.0f : -1.0f;
    v += polyBlep (phase, inc);
    double t2 = phase - width;
    if (t2 < 0.0) t2 += 1.0;
    v -= polyBlep (t2, inc);
    // Sin continua: un pulso estrecho tiene media (2·ancho − 1). Como en los sintes analógicos
    // (salida acoplada en alterna), se resta; si no, en un acorde la continua de todas las voces
    // se suma y se come el margen hasta el limitador sin sonar.
    return v - (float) (2.0 * width - 1.0);
}

inline float triangle (double phase) noexcept
{
    return (float) (phase < 0.5 ? 4.0 * phase - 1.0 : 3.0 - 4.0 * phase);
}

inline float sine (double phase) noexcept
{
    return (float) std::sin (6.283185307179586 * phase);
}

// -------------------------------------------------------------------------------------
//  Distorsión de fase (D-073), al estilo de los Casio CZ: un coseno cuya fase se deforma.
//  `amount` 0..1 es el mando Pulse W (y el destino PWM de la matriz y del LFO): 0 = seno, 1 = muy
//  brillante. Las tres ondas son continuas (sin saltos), así que no necesitan PolyBLEP; para que no
//  haya aliasing, la deformación se limita según la altura de la nota (`inc`): las notas agudas
//  se abren menos, como si llevaran seguimiento de teclado.
//    PdSaw   — la mitad rápida del ciclo se estrecha (tipo diente de sierra).
//    PdPulse — ráfaga de un ciclo seguida de reposo (tipo pulso; sin continua).
//    PdReso  — seno de frecuencia k·f0 con ventana de diente de sierra: pico de resonancia que se barre.
// -------------------------------------------------------------------------------------
inline float pdWave (Waveform wave, double ph, double amount, double inc) noexcept
{
    constexpr double twoPi = 6.283185307179586;
    const double a = amount < 0.0 ? 0.0 : (amount > 1.0 ? 1.0 : amount);
    const double mLimit = 5.0 * inc < 0.5 ? 5.0 * inc : 0.5;           // la parte rápida no pasa de ≈ fs/10

    switch (wave)
    {
        case Waveform::PdSaw:
        {
            double m = 0.5 - 0.47 * a;
            if (m < mLimit) m = mLimit;
            const double p = ph < m ? 0.5 * ph / m : 0.5 + 0.5 * (ph - m) / (1.0 - m);
            return (float) std::cos (twoPi * p);
        }
        case Waveform::PdPulse:
        {
            double m = 1.0 - 0.95 * a;
            const double lim = 5.0 * inc < 0.95 ? 5.0 * inc : 0.95;
            if (m < lim) m = lim;
            const double p = ph < m ? ph / m : 1.0;
            return (float) ((std::cos (twoPi * p) - (1.0 - m)) / (2.0 - m));
        }
        case Waveform::PdReso:
        {
            double k = 1.0 + 15.0 * a;
            const double kMax = 0.2 / (inc > 1.0e-6 ? inc : 1.0e-6);
            if (k > kMax) k = kMax < 1.0 ? 1.0 : kMax;
            const double b = twoPi * k;
            const double dc = 1.0 / b - std::sin (b) / (b * b);        // media de sin(b·ph)(1 − ph)
            return (float) (std::sin (b * ph) * (1.0 - ph) - dc);
        }
        case Waveform::Saw: case Waveform::Square: case Waveform::Triangle:
        case Waveform::Sine: case Waveform::Noise: break;
    }
    return 0.0f;
}

// -------------------------------------------------------------------------------------
//  Sincronización dura (hard sync, D-068): el oscilador "esclavo" reinicia su fase cada vez que el
//  "maestro" completa un ciclo. La altura que se oye es la del maestro; el esclavo (más agudo, por
//  ratio) pone el timbre, que se barre moviendo el ratio (el sonido clásico de lead del Prophet).
//
//  Antialiasing: ondas ingenuas + corrección PolyBLEP de 2 muestras en cada salto (el reinicio, y
//  el salto natural del esclavo en Saw/Square), con el instante exacto del salto dentro de la muestra.
// -------------------------------------------------------------------------------------
inline float naiveWave (Waveform wave, double ph, double width) noexcept
{
    switch (wave)
    {
        case Waveform::PdSaw:
        case Waveform::PdPulse:
        case Waveform::PdReso:   return pdWave (wave, ph, (width - 0.05) / 0.9, 0.0);
        case Waveform::Saw:      return (float) (2.0 * ph - 1.0);
        case Waveform::Square:   return (ph < width ? 1.0f : -1.0f) - (float) (2.0 * width - 1.0);
        case Waveform::Triangle: return triangle (ph);
        case Waveform::Sine:     return sine (ph);
        case Waveform::Noise:    break;
    }
    return 0.0f;
}

// Devuelve la muestra del esclavo y avanza las dos fases. `pending` guarda la corrección que cae en la muestra siguiente.
inline float syncSlaveStep (Waveform wave, double& masterPhase, double& slavePhase, float& pending,
                            double masterInc, double slaveInc, double width) noexcept
{
    float v = naiveWave (wave, slavePhase, width) + pending;
    pending = 0.0f;

    // Un salto de tamaño delta que ocurre a la fracción t (0..1) de esta muestra.
    auto event = [&v, &pending] (double t, float delta) noexcept
    {
        const float before = (float) ((1.0 - t) * (1.0 - t)), after = (float) (t * t);
        v += 0.5f * delta * before;
        pending -= 0.5f * delta * after;
    };

    double masterNext = masterPhase + masterInc;
    double tEnd = 1.0;
    bool reset = false;
    if (masterNext >= 1.0)
    {
        reset = true;
        tEnd = (1.0 - masterPhase) / masterInc;
        masterNext -= 1.0;
    }

    // Saltos propios del esclavo antes del final del tramo (borde de bajada del pulso y salto de ciclo).
    const double endPhase = slavePhase + slaveInc * tEnd;
    if (wave == Waveform::Square && slavePhase < width && endPhase >= width)
        event ((width - slavePhase) / slaveInc, -2.0f);
    double wrappedEnd = endPhase;
    if (endPhase >= 1.0)
    {
        if (wave == Waveform::Saw)    event ((1.0 - slavePhase) / slaveInc, -2.0f);
        if (wave == Waveform::Square) event ((1.0 - slavePhase) / slaveInc, 2.0f);
        wrappedEnd -= 1.0;
    }

    if (reset)
    {
        // Reinicio: el esclavo salta de donde estuviera a la fase 0.
        event (tEnd, naiveWave (wave, 0.0, width) - naiveWave (wave, wrappedEnd, width));
        slavePhase = slaveInc * (1.0 - tEnd);
    }
    else
    {
        slavePhase = wrappedEnd;
    }
    masterPhase = masterNext;
    return v;
}

// Ruido blanco rápido (xorshift32) en [-1, 1].
class NoiseSource
{
public:
    void seed (std::uint32_t s) noexcept    { state = s != 0 ? s : 0x9e3779b9u; }

    float next() noexcept
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return (float) ((double) state / 2147483647.5 - 1.0);
    }

private:
    std::uint32_t state = 0x12345678u;
};
}
