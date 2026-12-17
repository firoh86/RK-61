#pragma once

#include "../PluginProcessor.h"
#include "StealthControls.h"

namespace rk61
{
// =====================================================================================
//  ModMatrixComponent — matriz de modulación de 4 ranuras (D-014):
//      N | Fuente ▾ | → | Destino ▾ | Cantidad (barra bipolar)
//  La ranura se ilumina (LED rojo) cuando tiene fuente y cantidad distinta de 0.
// =====================================================================================
class ModMatrixComponent : public juce::Component, private juce::Timer
{
public:
    explicit ModMatrixComponent (PluginProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override { repaint(); }

    struct Row
    {
        std::unique_ptr<StealthCombo> source, destination;
        std::unique_ptr<StealthBar> amount;
        juce::Rectangle<int> numberArea, arrowArea;
    };

    PluginProcessor& processor;
    std::array<Row, numModSlots> rows;
    juce::Rectangle<int> header;
};

// =====================================================================================
//  PerformComponent — MACROS (2 perillas, fuentes de la matriz) + PLAY (modo de voz,
//  glide y rango de pitch bend).
// =====================================================================================
class PerformComponent : public juce::Component
{
public:
    explicit PerformComponent (PluginProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    StealthKnob macro1, macro2, glideTime, bendRange;
    StealthCombo voiceMode, glideMode;
    // Leslie (Fase 11b): efecto global, aquí porque se maneja tocando (velocidad con la rueda).
    StealthToggle leslieOn;
    StealthCombo leslieSpeed;
    StealthKnob leslieDrive, leslieMix;
    juce::Rectangle<int> voiceLabel, glideLabel, leslieSpeedLabel;
};
}
