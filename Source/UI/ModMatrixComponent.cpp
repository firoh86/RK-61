#include "ModMatrixComponent.h"
#include "ThemeColors.h"

namespace rk61
{
namespace M = ParamIDs::M;

ModMatrixComponent::ModMatrixComponent (PluginProcessor& p) : processor (p)
{
    auto& state = p.getState();
    for (int i = 0; i < numModSlots; ++i)
    {
        auto& row = rows[(size_t) i];
        row.source      = std::make_unique<StealthCombo> (*state.getParameter (ParamIDs::modSlot (i, M::source)));
        row.destination = std::make_unique<StealthCombo> (*state.getParameter (ParamIDs::modSlot (i, M::destination)));
        row.amount      = std::make_unique<StealthBar> (*state.getParameter (ParamIDs::modSlot (i, M::amount)), "Amount", true);
        addAndMakeVisible (*row.source);
        addAndMakeVisible (*row.destination);
        addAndMakeVisible (*row.amount);
    }
    startTimerHz (10);   // LEDs de ranura activa
}

void ModMatrixComponent::paint (juce::Graphics& g)
{
    using namespace Theme;
    drawPanel (g, getLocalBounds(), "Mod Matrix");

    g.setFont (labelFont());
    g.setColour (textMuted);
    auto h = header;
    h.removeFromLeft (rows[0].numberArea.getWidth() + 6);
    g.drawText ("SOURCE", h.removeFromLeft (rows[0].source->getWidth() + rows[0].arrowArea.getWidth()), juce::Justification::centredLeft);
    g.drawText ("DESTINATION", h.removeFromLeft (rows[0].destination->getWidth() + 8), juce::Justification::centredLeft);
    g.drawText ("AMOUNT", h, juce::Justification::centredLeft);

    auto& state = processor.getState();
    for (int i = 0; i < numModSlots; ++i)
    {
        const auto& row = rows[(size_t) i];
        const bool live = state.getRawParameterValue (ParamIDs::modSlot (i, M::source))->load() > 0.5f
                       && std::abs (state.getRawParameterValue (ParamIDs::modSlot (i, M::amount))->load()) > 0.001f;

        auto num = row.numberArea;
        drawLed (g, num.removeFromLeft (10).withSizeKeepingCentre (8, 8).toFloat(), live);
        g.setFont (valueFont());
        g.setColour (live ? textPrimary : textSecondary);
        g.drawText (juce::String (i + 1), num.withTrimmedLeft (4), juce::Justification::centredLeft);

        g.setColour (textMuted);
        g.drawText (juce::CharPointer_UTF8 ("\xe2\x86\x92"), row.arrowArea, juce::Justification::centred);   // →
    }
}

void ModMatrixComponent::resized()
{
    auto r = getLocalBounds().reduced (Theme::padding).withTrimmedTop (20);
    header = r.removeFromTop (12);
    r.removeFromTop (4);

    const int rowH = (r.getHeight() - 3 * 5) / numModSlots;
    for (auto& row : rows)
    {
        auto line = r.removeFromTop (rowH);
        r.removeFromTop (5);
        row.numberArea = line.removeFromLeft (26);
        line.removeFromLeft (6);
        row.source->setBounds (line.removeFromLeft (112).withSizeKeepingCentre (112, 26));   // misma altura que todos (UI-01)
        row.arrowArea = line.removeFromLeft (22);
        row.destination->setBounds (line.removeFromLeft (92).withSizeKeepingCentre (92, 26));
        line.removeFromLeft (8);
        row.amount->setBounds (line.withSizeKeepingCentre (line.getWidth(), 26));
    }
}

// -------------------------------------------------------------------------------------
PerformComponent::PerformComponent (PluginProcessor& p)
    : macro1 (*p.getState().getParameter (ParamIDs::macro1), "Macro 1"),
      macro2 (*p.getState().getParameter (ParamIDs::macro2), "Macro 2"),
      glideTime (*p.getState().getParameter (ParamIDs::glideTime), "Glide"),
      bendRange (*p.getState().getParameter (ParamIDs::pitchBendRange), "Bend Rng"),
      voiceMode (*p.getState().getParameter (ParamIDs::voiceMode)),
      glideMode (*p.getState().getParameter (ParamIDs::glideMode)),
      leslieOn (*p.getState().getParameter (ParamIDs::leslieOn), "Leslie"),
      leslieSpeed (*p.getState().getParameter (ParamIDs::leslieSpeed)),
      leslieDrive (*p.getState().getParameter (ParamIDs::leslieDrive), "Drive", StealthKnob::Size::Inline),
      leslieMix (*p.getState().getParameter (ParamIDs::leslieMix), "Mix", StealthKnob::Size::Inline)
{
    for (auto* c : std::initializer_list<juce::Component*> { &macro1, &macro2, &glideTime, &bendRange, &voiceMode, &glideMode,
                                                            &leslieOn, &leslieSpeed, &leslieDrive, &leslieMix })
        addAndMakeVisible (c);
}

void PerformComponent::paint (juce::Graphics& g)
{
    using namespace Theme;
    drawPanel (g, getLocalBounds(), "Macros / Play");
    g.setFont (labelFont());
    g.setColour (textMuted);
    g.drawText ("VOICE", voiceLabel, juce::Justification::centredLeft);
    g.drawText ("GLIDE MODE", glideLabel, juce::Justification::centredLeft);
    g.drawText ("SPEED", leslieSpeedLabel, juce::Justification::centredLeft);
}

void PerformComponent::resized()
{
    auto r = getLocalBounds().reduced (Theme::padding).withTrimmedTop (20);
    auto knobs = r.removeFromTop (StealthKnob::heightFor (StealthKnob::Size::Small));
    const int kw = StealthKnob::widthFor (StealthKnob::Size::Small);
    const int spacing = (knobs.getWidth() - 4 * kw) / 3;
    int x = knobs.getX();
    for (auto* k : { &macro1, &macro2, &glideTime, &bendRange })
    {
        k->setBounds (x, knobs.getY(), kw, knobs.getHeight());
        x += kw + spacing;
    }

    r.removeFromTop (6);
    auto labels = r.removeFromTop (12);
    voiceLabel = labels.removeFromLeft (labels.getWidth() / 2);
    glideLabel = labels.withTrimmedLeft (4);
    auto combos = r.removeFromTop (26);
    voiceMode.setBounds (combos.removeFromLeft (combos.getWidth() / 2 - 4));
    combos.removeFromLeft (8);
    glideMode.setBounds (combos);

    // Leslie: [LESLIE] [Speed]   Drive   Mix
    r.removeFromTop (10);
    auto lesLabels = r.removeFromTop (12);
    auto les = r.removeFromTop (26);
    leslieOn.setBounds (les.removeFromLeft (86));
    les.removeFromLeft (8);
    leslieSpeedLabel = lesLabels.withX (les.getX()).withWidth (80);
    leslieSpeed.setBounds (les.removeFromLeft (80));
    les.removeFromLeft (6);
    auto knobsRow = r.removeFromTop (StealthKnob::heightFor (StealthKnob::Size::Inline) + 4).withTrimmedTop (4);
    leslieDrive.setBounds (knobsRow.removeFromLeft (knobsRow.getWidth() / 2));
    leslieMix.setBounds (knobsRow);
}
}
