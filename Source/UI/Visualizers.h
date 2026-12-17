#pragma once

#include "../PluginProcessor.h"

namespace rk61
{
// =====================================================================================
//  Visores del editor de parcial (D-044). Solo leen parámetros (y la salida, el osciloscopio);
//  el editor llama a refresh() a 30 Hz y cada visor repinta únicamente si algo ha cambiado.
// =====================================================================================

// Lectura cómoda de parámetros pN_* del parcial mostrado.
class PartialParamReader
{
public:
    explicit PartialParamReader (PluginProcessor& p) : processor (p) {}
    void setPartial (int index) noexcept { partial = index; }
    float get (const juce::String& suffix) const
    {
        if (auto* v = processor.getState().getRawParameterValue (ParamIDs::partial (partial, suffix)))
            return v->load();
        return 0.0f;
    }

protected:
    PluginProcessor& processor;
    int partial = 0;
};

// Curva de respuesta del filtro (tipo, cutoff y resonancia), eje logarítmico 20 Hz – 20 kHz.
class FilterCurveView : public juce::Component, public PartialParamReader
{
public:
    explicit FilterCurveView (PluginProcessor& p) : PartialParamReader (p) { setInterceptsMouseClicks (false, false); }
    void refresh();
    void paint (juce::Graphics&) override;

private:
    float type = -1.0f, cutoff = -1.0f, resonance = -1.0f;
};

// Envolventes AMP (traza llena) y FILTER (traza tenue) superpuestas.
class EnvelopeView : public juce::Component, public PartialParamReader
{
public:
    explicit EnvelopeView (PluginProcessor& p) : PartialParamReader (p) { setInterceptsMouseClicks (false, false); }
    void refresh();
    void paint (juce::Graphics&) override;

private:
    std::array<float, 10> cache {};
};

// Forma de onda: en Analog, la onda configurada (con PW y unison); en los demás motores,
// osciloscopio de la salida en tiempo real (sincronizado al cruce por cero).
class WaveView : public juce::Component, public PartialParamReader
{
public:
    explicit WaveView (PluginProcessor& p) : PartialParamReader (p) { setInterceptsMouseClicks (false, false); }
    void refresh();
    void paint (juce::Graphics&) override;

private:
    std::array<float, 5> cache {};
    bool live = false;
    std::array<float, 2048> scope {};
    float scopeGain = 1.0f;
};
}
