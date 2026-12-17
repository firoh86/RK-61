#pragma once

#include "../PluginProcessor.h"
#include "StealthControls.h"

namespace rk61
{
// =====================================================================================
//  MasterFxComponent — efectos master en cuadrícula 2 × 2 (D-013):
//     CHORUS [ON] [modo]  / Mix (Rate Fdbk)  | DELAY [ON] / Time Fdbk Mix
//     (el modo elige Chorus I / II / I+II, Phaser o Flanger; Rate y Fdbk solo se ven en Phaser y Flanger, D-067)
//    
//     REVERB [ON] / Size Decay Tone Mix   | EQ / Low Mid High
// =====================================================================================
class MasterFxComponent : public juce::Component
{
public:
    explicit MasterFxComponent (PluginProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    StealthKnob& knob (const char* id, const juce::String& label);

    PluginProcessor& processor;
    std::vector<std::unique_ptr<juce::Component>> owned;

    StealthToggle chorusOn, delayOn, reverbOn;
    StealthCombo chorusMode;
    std::vector<StealthKnob*> chorusKnobs, delayKnobs, reverbKnobs, eqKnobs;
    juce::Rectangle<int> eqTitle;
    std::unique_ptr<juce::ParameterAttachment> modeWatcher;   // cambia el rótulo del botón y muestra/oculta Rate y Fdbk
};
}
