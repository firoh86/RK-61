#include "MasterFxComponent.h"
#include "ThemeColors.h"

namespace rk61
{
using namespace ParamIDs;

MasterFxComponent::MasterFxComponent (PluginProcessor& p)
    : processor (p),
      chorusOn (*p.getState().getParameter (ParamIDs::chorusOn), "Chorus"),
      delayOn (*p.getState().getParameter (ParamIDs::delayOn), "Delay"),
      reverbOn (*p.getState().getParameter (ParamIDs::reverbOn), "Reverb"),
      chorusMode (*p.getState().getParameter (ParamIDs::chorusMode))
{
    for (auto* c : std::initializer_list<juce::Component*> { &chorusOn, &delayOn, &reverbOn, &chorusMode })
        addAndMakeVisible (c);

    chorusKnobs = { &knob (chorusMix, "Mix"), &knob (modRate, "Rate"), &knob (modFeedback, "Fdbk") };
    delayKnobs  = { &knob (delayTime, "Time"), &knob (delayFeedback, "Fdbk"), &knob (delayMix, "Mix") };
    reverbKnobs = { &knob (reverbSize, "Size"), &knob (reverbDecay, "Decay"), &knob (reverbTone, "Tone"), &knob (reverbMix, "Mix") };
    eqKnobs     = { &knob (eqLow, "Low"), &knob (eqMid, "Mid"), &knob (eqHigh, "High"), &knob (ParamIDs::drive, "Drive") };

    // El modo (Chorus I / II / I+II / Phaser / Flanger) rotula el botón y decide si se ven Rate y Fdbk.
    modeWatcher = std::make_unique<juce::ParameterAttachment> (*p.getState().getParameter (ParamIDs::chorusMode),
        [this] (float v)
        {
            const int mode = juce::roundToInt (v);
            chorusOn.setLabel (mode == 3 ? "Phaser" : mode == 4 ? "Flanger" : "Chorus");
            const bool swept = mode >= 3;
            chorusKnobs[1]->setVisible (swept);
            chorusKnobs[2]->setVisible (swept);
        });
    modeWatcher->sendInitialUpdate();
}

StealthKnob& MasterFxComponent::knob (const char* id, const juce::String& label)
{
    auto k = std::make_unique<StealthKnob> (*processor.getState().getParameter (id), label, StealthKnob::Size::Tiny);
    auto& ref = *k;
    addAndMakeVisible (ref);
    owned.push_back (std::move (k));
    return ref;
}

void MasterFxComponent::paint (juce::Graphics& g)
{
    using namespace Theme;
    drawPanel (g, getLocalBounds(), "Master FX");
    g.setFont (sans (10.5f, true, 0.8f));
    g.setColour (textSecondary);
    g.drawText (juce::String ("EQ  /  DRIVE"), eqTitle, juce::Justification::centredLeft);
}

void MasterFxComponent::resized()
{
    // Cuadrícula 2 × 2 (como los paneles de efectos de los sintes de referencia):
    //    CHORUS (Mode, Mix)           | DELAY (Time, Fdbk, Mix)
    //    REVERB (Size, Decay, Tone, Mix) | EQ (Low, Mid, High)
    // Cada grupo: botón ON arriba y sus perillas debajo.
    auto r = getLocalBounds().reduced (Theme::padding).withTrimmedTop (20);
    const int kw = StealthKnob::widthFor (StealthKnob::Size::Tiny), kh = StealthKnob::heightFor (StealthKnob::Size::Tiny);
    const int step = kw + 4, toggleH = 24;
    const int leftW = 4 * step;                       // la columna izquierda cabe la reverb (4 perillas)

    auto placeKnobs = [kw, kh, step] (juce::Rectangle<int> area, const std::vector<StealthKnob*>& knobs)
    {
        for (size_t i = 0; i < knobs.size(); ++i)
            knobs[i]->setBounds (area.getX() + (int) i * step, area.getY(), kw, kh);
    };

    const int rowH = (r.getHeight() - 10) / 2;
    auto row1 = r.removeFromTop (rowH);
    r.removeFromTop (10);
    auto row2 = r;

    auto leftCell  = [leftW] (juce::Rectangle<int> row) { return row.removeFromLeft (leftW); };
    // Columna derecha (Delay, EQ): pegada al borde derecho del panel; su botón queda alineado a la izquierda
    // de la columna. Así el selector de modo del Chorus queda centrado entre el botón y el Delay.
    const int rightW = 4 * step;                      // Delay (3 perillas) y EQ + Drive (4)
    auto rightCell = [rightW] (juce::Rectangle<int> row) { return row.withTrimmedLeft (juce::jmax (0, row.getWidth() - rightW)); };

    // CHORUS / PHASER / FLANGER: ON + modo en la fila de arriba; debajo Mix (y Rate, Fdbk en Phaser y Flanger)
    {
        auto cell = leftCell (row1);
        auto top = cell.removeFromTop (toggleH);
        chorusOn.setBounds (top.removeFromLeft (2 * step - 4));
        top.removeFromLeft (4);
        // Centrado en el hueco entre el botón y la columna del Delay
        const int toggleEnd = cell.getX() + 2 * step - 4;
        const int gap = rightCell (row1).getX() - toggleEnd;
        const int w = juce::jlimit (96, 130, gap - 24);
        chorusMode.setBounds (toggleEnd + (gap - w) / 2, top.getY(), w, top.getHeight());
        cell.removeFromTop (8);
        placeKnobs (cell, chorusKnobs);
    }
    // DELAY
    {
        auto cell = rightCell (row1);
        delayOn.setBounds (cell.removeFromTop (toggleH).withWidth (2 * step - 4));
        cell.removeFromTop (8);
        placeKnobs (cell, delayKnobs);
    }
    // REVERB
    {
        auto cell = leftCell (row2);
        reverbOn.setBounds (cell.removeFromTop (toggleH).withWidth (2 * step - 4));
        cell.removeFromTop (8);
        placeKnobs (cell, reverbKnobs);
    }
    // EQ (siempre activo: título en lugar de botón)
    {
        auto cell = rightCell (row2);
        eqTitle = cell.removeFromTop (toggleH).withTrimmedLeft (4);
        cell.removeFromTop (8);
        placeKnobs (cell, eqKnobs);
    }
}
}
