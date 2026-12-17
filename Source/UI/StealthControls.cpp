#include "StealthControls.h"
#include "../PluginProcessor.h"
#include "StealthLookAndFeel.h"
#include "ThemeColors.h"

namespace rk61
{
// -------------------------------------------------------------------------------------
//  MidiLearnable
// -------------------------------------------------------------------------------------
PluginProcessor* MidiLearnable::findProcessor() const
{
    if (auto* editor = findParentComponentOfClass<juce::AudioProcessorEditor>())
        return dynamic_cast<PluginProcessor*> (editor->getAudioProcessor());
    return nullptr;
}

void MidiLearnable::showMidiMenu (juce::RangedAudioParameter& param)
{
    auto* processor = findProcessor();
    if (processor == nullptr)
        return;
    const int index = processor->getMapIndex (param.getParameterID());
    if (index < 0)
        return;

    auto& map = processor->getMidiMap();
    int channel = 0, cc = 0;
    const bool mapped = map.findBinding (index, channel, cc);

    juce::PopupMenu menu;
    if (mapped)
        menu.addSectionHeader ("CC " + juce::String (cc) + "  ·  channel " + juce::String (channel));
    menu.addItem (1, map.isLearning (index) ? "Cancel MIDI Learn" : "MIDI Learn");
    menu.addItem (2, "Clear MIDI mapping", mapped);
    menu.addSeparator();
    menu.addItem (3, "Clear all MIDI mappings");

    juce::Component::SafePointer<MidiLearnable> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options(), [safe, index] (int result)
    {
        if (safe == nullptr || result == 0)
            return;
        auto* p = safe->findProcessor();
        if (p == nullptr)
            return;
        auto& m = p->getMidiMap();
        switch (result)
        {
            case 1:
                if (m.isLearning (index))
                    m.cancelLearn();
                else
                {
                    m.startLearn (index);
                    safe->beginLearnWatch (index);
                }
                break;
            case 2:  m.clear (index);  break;
            case 3:  m.clearAll();     break;
            default: break;
        }
    });
}

void MidiLearnable::beginLearnWatch (int paramIndex)
{
    learnIndex = paramIndex;
    learning = true;
    startTimerHz (15);
    repaint();
}

void MidiLearnable::timerCallback()
{
    auto* processor = findProcessor();
    const bool now = processor != nullptr && processor->getMidiMap().isLearning (learnIndex);
    if (now != learning)
    {
        learning = now;
        repaint();
    }
    if (! now)
        stopTimer();
}

void MidiLearnable::paintOverChildren (juce::Graphics& g)
{
    if (! learning)
        return;
    g.setColour (Theme::accentPrimary);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 5.0f, 1.5f);
}

// -------------------------------------------------------------------------------------
//  ParameterControl
// -------------------------------------------------------------------------------------
ParameterControl::ParameterControl (juce::RangedAudioParameter& p, juce::String labelText)
    : param (p), label (std::move (labelText)),
      attachment (p, [this] (float denormalised)
      {
          normalised = param.convertTo0to1 (denormalised);
          repaint();
      })
{
    attachment.sendInitialUpdate();
    setRepaintsOnMouseActivity (false);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

juce::String ParameterControl::getValueText() const
{
    return param.getText (normalised, 16);
}

bool ParameterControl::isBipolar() const
{
    const auto& range = param.getNormalisableRange();
    return range.start < 0.0f && range.end > 0.0f;
}

void ParameterControl::setNormalised (float v, bool asGesture)
{
    v = juce::jlimit (0.0f, 1.0f, v);
    const float denormalised = param.convertFrom0to1 (v);
    if (asGesture)
        attachment.setValueAsPartOfGesture (denormalised);
    else
        attachment.setValueAsCompleteGesture (denormalised);
}

void ParameterControl::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        showMidiMenu (param);   // MIDI Learn
        return;
    }
    if (! e.mods.isLeftButtonDown())
        return;
    dragging = true;
    lastDragPos = e.position;
    dragValue = normalised;
    attachment.beginGesture();
    repaint();
    notify();
}

void ParameterControl::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging)
        return;

    // Arrastre RELATIVO: cambiar a Shift a mitad de gesto no produce saltos.
    const float fine = e.mods.isShiftDown() ? 0.2f : 1.0f;
    dragValue = juce::jlimit (0.0f, 1.0f, dragValue + dragDelta (e.position - lastDragPos) * fine / pixelsForFullRange());
    lastDragPos = e.position;
    setNormalised (dragValue, true);
    notify();
}

void ParameterControl::mouseUp (const juce::MouseEvent&)
{
    if (dragging)
    {
        dragging = false;
        attachment.endGesture();
        repaint();
        notify();
    }
}

void ParameterControl::mouseDoubleClick (const juce::MouseEvent&)
{
    setNormalised (param.getDefaultValue(), false);
}

void ParameterControl::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const float step = (e.mods.isShiftDown() ? 0.002f : 0.01f) * (w.deltaY >= 0.0f ? 1.0f : -1.0f) * (w.isReversed ? -1.0f : 1.0f);
    setNormalised (normalised + step, false);
}

// -------------------------------------------------------------------------------------
//  StealthKnob
// -------------------------------------------------------------------------------------
StealthKnob::StealthKnob (juce::RangedAudioParameter& p, juce::String labelText, Size s)
    : ParameterControl (p, std::move (labelText)), size (s)
{
    setSize (widthFor (s), heightFor (s));
}

int StealthKnob::getDiameter() const
{
    return size == Size::Large ? 50 : (size == Size::Small ? 38 : (size == Size::Tiny ? 30 : 28));
}

void StealthKnob::paint (juce::Graphics& g)
{
    using namespace Theme;
    auto r = getLocalBounds();
    const int d = getDiameter();

    if (size == Size::Inline)
    {
        // Perilla a la izquierda; etiqueta arriba y valor abajo, a la derecha.
        StealthLookAndFeel::drawKnob (g, r.removeFromLeft (d + 2).withSizeKeepingCentre (d, d).toFloat(), normalised,
                                      isBipolar(), isActive(), isEnabled());
        r.removeFromLeft (6);
        g.setFont (labelFont());
        g.setColour (textSecondary);
        g.drawFittedText (label.toUpperCase(), r.removeFromTop (r.getHeight() / 2), juce::Justification::bottomLeft, 1, 0.8f);
        g.setFont (valueFont());
        g.setColour (isActive() ? textPrimary : textSecondary);
        g.drawFittedText (getValueText(), r, juce::Justification::topLeft, 1, 0.8f);
        return;
    }

    auto knobArea = r.removeFromTop (d + 2).withSizeKeepingCentre (d, d).toFloat();

    StealthLookAndFeel::drawKnob (g, knobArea, normalised, isBipolar(), isActive(), isEnabled());

    // Etiqueta (o valor mientras se edita / al pasar el ratón)
    r.removeFromTop (2);
    if (isActive())
    {
        g.setFont (valueFont());
        g.setColour (textPrimary);
        g.drawFittedText (getValueText(), r, juce::Justification::centredTop, 1, 0.8f);
    }
    else
    {
        g.setFont (labelFont());
        g.setColour (isEnabled() ? textSecondary : textMuted);
        g.drawFittedText (label.toUpperCase(), r, juce::Justification::centredTop, 1, 0.8f);
    }
}

// -------------------------------------------------------------------------------------
//  StealthBar
// -------------------------------------------------------------------------------------
StealthBar::StealthBar (juce::RangedAudioParameter& p, juce::String labelText, bool alwaysShowValue, Style s)
    : ParameterControl (p, std::move (labelText)), showValue (alwaysShowValue), style (s)
{
    setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
}

void StealthBar::paint (juce::Graphics& g)
{
    using namespace Theme;

    if (style == Style::Fader)
    {
        // Carril hundido, relleno cian hasta el tirador y tirador biselado con línea central blanca.
        auto b = getLocalBounds().toFloat();
        const float thumbW = 10.0f;
        auto lane = b.reduced (thumbW * 0.5f, 0.0f).withSizeKeepingCentre (b.getWidth() - thumbW, 6.0f);
        g.setColour (bgSlot);
        g.fillRoundedRectangle (lane, 3.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawRoundedRectangle (lane, 3.0f, 1.0f);
        g.setColour (borderHighlight.withAlpha (0.5f));
        g.drawHorizontalLine ((int) lane.getBottom(), lane.getX() + 2.0f, lane.getRight() - 2.0f);

        const float x = lane.getX() + lane.getWidth() * normalised;
        auto fill = lane.withRight (x).reduced (1.0f);
        g.setColour (accentPrimary.withAlpha (isActive() ? 0.35f : 0.18f));
        g.fillRoundedRectangle (fill.expanded (0.0f, 2.0f), 3.0f);
        g.setColour (accentPrimary.withMultipliedBrightness (isActive() ? 1.1f : 0.85f));
        g.fillRoundedRectangle (fill, 2.0f);

        const auto thumb = juce::Rectangle<float> (thumbW, juce::jmin (18.0f, b.getHeight())).withCentre ({ x, b.getCentreY() });
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (thumb.translated (0.0f, 1.0f), 2.0f);
        g.setGradientFill (juce::ColourGradient (bgElevatedOn.brighter (0.25f), thumb.getX(), thumb.getY(),
                                                 bgElevated.darker (0.2f), thumb.getX(), thumb.getBottom(), false));
        g.fillRoundedRectangle (thumb, 2.0f);
        g.setColour (borderHighlight);
        g.drawRoundedRectangle (thumb.reduced (0.5f), 2.0f, 1.0f);
        g.setColour (textPrimary);
        g.fillRect (thumb.getCentreX() - 0.75f, thumb.getY() + 3.0f, 1.5f, thumb.getHeight() - 6.0f);

        if (isActive() && drawsValue)
        {
            // Valor sobre el carril, al lado contrario del tirador.
            g.setFont (valueFont());
            const auto text = getValueText();
            const float tw = juce::GlyphArrangement::getStringWidth (valueFont(), text) + 8.0f;
            auto box = normalised > 0.5f ? b.withWidth (tw) : b.withLeft (b.getRight() - tw);
            box = box.withSizeKeepingCentre (tw, 14.0f);
            g.setColour (bgSlot.withAlpha (0.9f));
            g.fillRoundedRectangle (box, 2.0f);
            g.setColour (textPrimary);
            g.drawText (text, box, juce::Justification::centred);
        }
        return;
    }

    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (bgSlot);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (isActive() ? borderHighlight : borderSubtle);
    g.drawRoundedRectangle (r, 3.0f, 1.0f);

    auto inner = r.reduced (2.0f);
    juce::Rectangle<float> fill;
    if (isBipolar())
    {
        const float mid = inner.getCentreX(), x = inner.getX() + inner.getWidth() * normalised;
        fill = juce::Rectangle<float>::leftTopRightBottom (juce::jmin (mid, x), inner.getY(), juce::jmax (mid, x), inner.getBottom());
        g.setColour (textMuted);
        g.fillRect (mid - 0.5f, inner.getY(), 1.0f, inner.getHeight());
    }
    else
    {
        fill = inner.withWidth (inner.getWidth() * normalised);
    }

    g.setColour (accentPrimary.withAlpha (isActive() ? 0.85f : 0.45f));
    g.fillRoundedRectangle (fill, 2.0f);

    const bool valueMode = showValue || isActive();
    g.setFont (valueMode ? valueFont() : labelFont());
    g.setColour (valueMode ? textPrimary : textSecondary);
    g.drawFittedText (valueMode ? getValueText() : label.toUpperCase(), getLocalBounds().reduced (4, 0),
                      juce::Justification::centred, 1, 0.8f);
}

// -------------------------------------------------------------------------------------
//  StealthDrawbar
// -------------------------------------------------------------------------------------
StealthDrawbar::StealthDrawbar (juce::RangedAudioParameter& p, juce::String footage, Tone t)
    : ParameterControl (p, std::move (footage)), tone (t)
{
}

void StealthDrawbar::paint (juce::Graphics& g)
{
    using namespace Theme;
    auto r = getLocalBounds().toFloat();
    auto labelArea = r.removeFromBottom (14.0f);
    auto valueArea = r.removeFromTop (14.0f);
    r.removeFromTop (2.0f);

    // Ranura.
    const auto slot = r.withSizeKeepingCentre (12.0f, r.getHeight());
    g.setColour (bgSlot);
    g.fillRoundedRectangle (slot, 3.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (slot, 3.0f, 1.0f);

    // Barra sacada: de arriba hasta el pomo, con marcas de 1 a 8.
    const float steps = normalised * 8.0f;
    const float knobH = 16.0f;
    const float travel = slot.getHeight() - knobH;
    const float yKnob = slot.getY() + travel * normalised;
    auto bar = juce::Rectangle<float> (slot.getX() + 2.0f, slot.getY(), slot.getWidth() - 4.0f, yKnob - slot.getY() + 2.0f);
    g.setColour (accentPrimary.withAlpha (0.18f));
    g.fillRect (bar);
    g.setColour (textMuted);
    for (int s = 1; s <= juce::roundToInt (steps); ++s)
    {
        const float y = slot.getY() + travel * (float) s / 8.0f;
        g.fillRect (bar.getX() + 1.0f, y - 0.5f, bar.getWidth() - 2.0f, 1.0f);
    }

    // Pomo del color del registro.
    const juce::Colour body = tone == Tone::Brown ? juce::Colour (0xff6b3a2a) : (tone == Tone::White ? juce::Colour (0xffd8d6d2) : juce::Colour (0xff222224));
    const auto knob = juce::Rectangle<float> (slot.getX() - 5.0f, yKnob, slot.getWidth() + 10.0f, knobH);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (knob.translated (0.0f, 1.5f), 3.0f);
    g.setGradientFill (juce::ColourGradient (body.brighter (0.15f), knob.getX(), knob.getY(), body.darker (0.25f), knob.getX(), knob.getBottom(), false));
    g.fillRoundedRectangle (knob, 3.0f);
    g.setColour (isActive() ? accentPrimary : juce::Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (knob.reduced (0.5f), 3.0f, 1.0f);

    // Valor arriba (cian si suena) y pie abajo.
    g.setFont (valueFont());
    g.setColour (steps > 0.5f ? accentPrimary : textMuted);
    g.drawText (juce::String (juce::roundToInt (steps)), valueArea, juce::Justification::centred);
    g.setFont (labelFont());
    g.setColour (textSecondary);
    g.drawFittedText (label, labelArea.toNearestInt(), juce::Justification::centred, 1, 0.7f);
}

// -------------------------------------------------------------------------------------
//  StealthToggle
// -------------------------------------------------------------------------------------
StealthToggle::StealthToggle (juce::RangedAudioParameter& p, juce::String labelText)
    : param (p), label (std::move (labelText)),
      attachment (p, [this] (float v) { on = v > 0.5f; repaint(); })
{
    attachment.sendInitialUpdate();
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void StealthToggle::paint (juce::Graphics& g)
{
    using namespace Theme;
    auto r = getLocalBounds().toFloat();
    drawKeycap (g, r.reduced (0.5f), false, isMouseOver(), isMouseButtonDown());
    // Sin tinte carmesí: acabado negro mate uniforme; el estado lo da el LED cian.

    auto face = getLocalBounds().withTrimmedBottom (3).reduced (6, 0);
    drawLed (g, face.removeFromLeft (10).withSizeKeepingCentre (8, 8).toFloat(), on);
    face.removeFromLeft (5);
    g.setFont (sans (10.5f, true, 0.8f));
    g.setColour (on ? textPrimary : textSecondary);
    g.drawFittedText (label.toUpperCase(), face, juce::Justification::centredLeft, 1, 0.8f);
}

void StealthToggle::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        showMidiMenu (param);   // MIDI Learn
}

void StealthToggle::mouseUp (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        return;
    if (getLocalBounds().contains (e.getPosition()))
        attachment.setValueAsCompleteGesture (on ? 0.0f : 1.0f);
}

// -------------------------------------------------------------------------------------
//  StealthCombo
// -------------------------------------------------------------------------------------
StealthCombo::StealthCombo (juce::RangedAudioParameter& p)
{
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (&p))
        addItemList (choice->choices, 1);
    attachment = std::make_unique<juce::ComboBoxParameterAttachment> (p, *this);
}
}
