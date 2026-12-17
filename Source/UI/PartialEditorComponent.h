#pragma once

#include "../PluginProcessor.h"
#include "StealthControls.h"
#include "Visualizers.h"

namespace rk61
{
// =====================================================================================
//  PartialEditorComponent (~380 px) — UI_DESIGN_SPEC §4.3, para el parcial seleccionado:
//    OSCILLATOR | FILTER | ENVELOPES (AMP + FILTER) | LFO
//  El motor del parcial (Engine: Analog | Piano | FM | E.Piano) cambia el contenido de la primera columna:
//  oscilador y unison, controles del piano (Fase 5) o, en FM (Fase 6), un panel ancho de 4 operadores
//  que ocupa las columnas 1 y 2; el filtro con su envolvente pasa a la columna 3 y la envolvente de
//  amplitud se oculta (cada operador lleva la suya). En E.Piano (Fase 7) la primera columna
//  muestra el tipo (Tine / Reed) y sus 6 controles; en String (Fase 9), los 6 de la cuerda.
//  Al cambiar de parcial, los controles se reconstruyen enlazados a sus parámetros pN_*.
// =====================================================================================
class PartialEditorComponent : public juce::Component
{
public:
    explicit PartialEditorComponent (PluginProcessor&);

    void setPartial (int index);
    void refreshVisuals();     // a 30 Hz desde el editor: curva de filtro, envolventes y forma de onda
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::RangedAudioParameter& param (const juce::String& suffix) const;
    StealthKnob& knob (const juce::String& suffix, const juce::String& label, StealthKnob::Size size = StealthKnob::Size::Small);
    StealthCombo& combo (const juce::String& suffix);
    bool isWidePanelMode() const noexcept;   // FM y Organ usan el panel ancho de dos columnas

    void updateEnablement();   // atenúa los controles que no afectan con la configuración actual

    PluginProcessor& processor;
    int partial = 0;

    // Escuchan la onda y el unison para atenuar Pulse W / Detune / Spread cuando no actúan.
    std::unique_ptr<juce::ParameterAttachment> waveWatch, unisonWatch, modeWatch;
    int currentWave = 0, currentUnison = 1, currentMode = 0;

    std::vector<std::unique_ptr<juce::Component>> owned;

    // Controles por columna (punteros a 'owned')
    StealthCombo* engine = nullptr;
    StealthCombo* wave = nullptr;
    std::vector<StealthKnob*> oscKnobs;
    std::vector<StealthKnob*> pianoKnobs;     // Hardness, Decay, Body, Strings, Inharm, Hammer, Width
    StealthCombo* epType = nullptr;           // E.Piano (Fase 7): Tine / Reed
    std::vector<StealthKnob*> epKnobs;        // Bell, Bark, Tone, Decay, Trem Rate, Trem Depth
    std::vector<StealthKnob*> strKnobs;       // String (Fase 9): Pick, Position, Damping, Decay, Stiff, Noise
    StealthCombo* mdType = nullptr;           // Modal (Fase 11): Vibraphone / Marimba / Bell
    std::vector<StealthKnob*> mdKnobs;        // Hardness, Decay, Damping, Position, Motor Rate, Motor Depth
    std::vector<StealthDrawbar*> ogDrawbars;  // Organ (Fase 11b): 9 drawbars
    StealthCombo* ogPerc = nullptr;
    StealthCombo* ogVib = nullptr;
    StealthToggle* ogPercFast = nullptr;
    StealthKnob* ogClick = nullptr;
    juce::Rectangle<int> ogPercLabel, ogVibLabel;
    StealthCombo* fmAlgorithm = nullptr;
    std::vector<StealthKnob*> fmGlobal;                   // Feedback, Key Scale
    std::array<std::vector<StealthKnob*>, 4> fmOps;       // por operador: Ratio, Level, Vel, A, D, S, R
    StealthCombo* filterType = nullptr;
    StealthKnob* cutoff = nullptr;
    StealthKnob* resonance = nullptr;
    std::vector<StealthKnob*> filterKnobs;
    std::vector<StealthKnob*> ampEnv, filterEnv;
    StealthCombo* lfoWave = nullptr;
    StealthCombo* lfoDest = nullptr;
    std::vector<StealthKnob*> lfoKnobs;

    std::array<juce::Rectangle<int>, 4> columns;
    juce::Rectangle<int> ampTitle, filterEnvTitle, lfoWaveLabel, lfoDestLabel, lfoLogoArea;
    std::array<juce::Rectangle<int>, 4> fmOpLabels;

    FilterCurveView filterCurve;
    EnvelopeView envView;
    WaveView waveView;
};
}
