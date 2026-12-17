#include "PartialSelectorComponent.h"
#include "ThemeColors.h"

namespace rk61
{
// -------------------------------------------------------------------------------------
//  Una tecla de parcial
// -------------------------------------------------------------------------------------
class PartialSelectorComponent::PartialKey : public juce::Component
{
public:
    PartialKey (PartialSelectorComponent& o, PluginProcessor& p, int i)
        : owner (o), index (i),
          activeParam (*p.getState().getParameter (ParamIDs::partial (i, ParamIDs::P::active))),
          level (*p.getState().getParameter (ParamIDs::partial (i, ParamIDs::P::level)), "Level", false, StealthBar::Style::Fader),
          activeAttachment (activeParam, [this] (float v) { active = v > 0.5f; repaint(); }),
          modeAttachment (*p.getState().getParameter (ParamIDs::partial (i, ParamIDs::P::mode)),
                          [this] (float v) { engineName = juce::roundToInt (v) == (int) PartialMode::Piano ? "PIANO" : (juce::roundToInt (v) == (int) PartialMode::FM ? "FM" : (juce::roundToInt (v) == (int) PartialMode::EPiano ? "E.PIANO" : (juce::roundToInt (v) == (int) PartialMode::String ? "STRING" : (juce::roundToInt (v) == (int) PartialMode::Modal ? "MODAL" : (juce::roundToInt (v) == (int) PartialMode::Organ ? "ORGAN" : "ANALOG"))))); repaint(); })
    {
        activeAttachment.sendInitialUpdate();
        modeAttachment.sendInitialUpdate();
        addAndMakeVisible (level);
        // El valor del nivel se dibuja al lado del fader, no encima (no tapa el carril al moverlo).
        level.drawsValue = false;
        level.onInteraction = [this] { repaint(); };
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void setSelected (bool s) { selected = s; repaint(); }

    void paint (juce::Graphics& g) override
    {
        using namespace Theme;
        drawKeycap (g, getLocalBounds().toFloat().reduced (0.5f), selected, isMouseOver (true), false, false);

        drawLed (g, ledArea.toFloat(), active);

        auto text = textArea;
        g.setFont (sans (11.0f, true, 1.2f));
        g.setColour (active ? (selected ? textPrimary : textSecondary) : textMuted);
        g.drawText ("PARTIAL " + juce::String (index + 1), text.removeFromTop (text.getHeight() / 2 + 2),
                    juce::Justification::bottomLeft);
        g.setFont (sans (9.5f, false, 1.0f));
        g.setColour (active ? textSecondary : textMuted);
        g.drawText (engineName, text, juce::Justification::topLeft);   // FM y otros motores, en fases 6–7

        if (level.isEngaged())
        {
            g.setFont (valueFont());
            g.setColour (textPrimary);
            g.drawText (level.getValueText(), valueArea, juce::Justification::centredRight);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().withTrimmedBottom (3).reduced (10, 6);
        ledArea = r.removeFromLeft (12).withSizeKeepingCentre (10, 10);
        r.removeFromLeft (8);
        const int faderW = juce::jmin (104, r.getWidth() / 2);
        level.setBounds (r.removeFromRight (faderW).withSizeKeepingCentre (faderW, 20));
        r.removeFromRight (6);
        valueArea = r.removeFromRight (54);
        textArea = r;
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            owner.showContextMenu (index);
            return;
        }
        if (ledArea.expanded (6).contains (e.getPosition()))
            activeAttachment.setValueAsCompleteGesture (active ? 0.0f : 1.0f);
        else
            owner.setSelected (index);
    }

    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }

private:
    PartialSelectorComponent& owner;
    const int index;
    juce::RangedAudioParameter& activeParam;
    StealthBar level;
    juce::ParameterAttachment activeAttachment, modeAttachment;
    juce::String engineName { "ANALOG" };
    bool active = false, selected = false;
    juce::Rectangle<int> ledArea, textArea, valueArea;
};

// -------------------------------------------------------------------------------------
PartialSelectorComponent::PartialSelectorComponent (PluginProcessor& p, std::function<void (int)> onSelect)
    : processor (p), onSelectPartial (std::move (onSelect))
{
    for (int i = 0; i < maxPartials; ++i)
    {
        keys.push_back (std::make_unique<PartialKey> (*this, p, i));
        addAndMakeVisible (*keys.back());
    }
    setSelected (0);
}

PartialSelectorComponent::~PartialSelectorComponent() = default;

void PartialSelectorComponent::setSelected (int index)
{
    selected = juce::jlimit (0, maxPartials - 1, index);
    for (int i = 0; i < maxPartials; ++i)
        keys[(size_t) i]->setSelected (i == selected);
    if (onSelectPartial)
        onSelectPartial (selected);
}

void PartialSelectorComponent::resized()
{
    auto r = getLocalBounds();
    const int w = (r.getWidth() - Theme::gap * (maxPartials - 1)) / maxPartials;
    for (int i = 0; i < maxPartials; ++i)
    {
        keys[(size_t) i]->setBounds (r.removeFromLeft (w));
        r.removeFromLeft (Theme::gap);
    }
}

std::vector<std::pair<juce::String, float>>& PartialSelectorComponent::clipboard()
{
    static std::vector<std::pair<juce::String, float>> data;
    return data;
}

void PartialSelectorComponent::showContextMenu (int index)
{
    juce::PopupMenu menu;
    const auto n = juce::String (index + 1);
    menu.addSectionHeader ("Partial " + n);
    menu.addItem (1, "Copy partial " + n);
    menu.addItem (2, "Paste to partial " + n, ! clipboard().empty());
    menu.addSeparator();
    menu.addItem (3, "Init partial " + n);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (keys[(size_t) index].get()),
                        [this, index] (int result)
                        {
                            if (result == 1) copyPartial (index);
                            if (result == 2) pastePartial (index);
                            if (result == 3) initPartial (index);
                        });
}

void PartialSelectorComponent::copyPartial (int index)
{
    auto& data = clipboard();
    data.clear();
    const auto prefix = ParamIDs::partial (index, "");

    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (ranged->getParameterID().startsWith (prefix))
                data.emplace_back (ranged->getParameterID().substring (prefix.length()), ranged->getValue());
}

void PartialSelectorComponent::pastePartial (int index)
{
    for (const auto& [suffix, value] : clipboard())
        if (auto* p = processor.getState().getParameter (ParamIDs::partial (index, suffix.toRawUTF8())))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (value);
            p->endChangeGesture();
        }
}

void PartialSelectorComponent::initPartial (int index)
{
    const auto prefix = ParamIDs::partial (index, "");
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (ranged->getParameterID().startsWith (prefix))
            {
                ranged->beginChangeGesture();
                ranged->setValueNotifyingHost (ranged->getDefaultValue());
                ranged->endChangeGesture();
            }
}
}
