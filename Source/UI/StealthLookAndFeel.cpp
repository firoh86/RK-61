#include "StealthLookAndFeel.h"
#include "ThemeColors.h"

namespace rk61
{
namespace
{
    constexpr float startAngle = juce::MathConstants<float>::pi * 1.25f;   // -135°
    constexpr float endAngle   = juce::MathConstants<float>::pi * 2.75f;   // +135°
}

StealthLookAndFeel::StealthLookAndFeel()
{
    using namespace Theme;
    setColour (juce::ResizableWindow::backgroundColourId, bgCanvas);
    setColour (juce::PopupMenu::backgroundColourId, bgSlot);
    setColour (juce::PopupMenu::textColourId, textSecondary);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, bgElevatedOn);
    setColour (juce::PopupMenu::highlightedTextColourId, textPrimary);
    setColour (juce::ComboBox::textColourId, textPrimary);
    setColour (juce::ComboBox::backgroundColourId, bgElevated);
    setColour (juce::ComboBox::outlineColourId, borderSubtle);
    setColour (juce::ComboBox::arrowColourId, textSecondary);
    setColour (juce::TextButton::buttonColourId, bgElevated);
    setColour (juce::TextButton::buttonOnColourId, bgElevatedOn);
    setColour (juce::TextButton::textColourOffId, textSecondary);
    setColour (juce::TextButton::textColourOnId, textPrimary);
    setColour (juce::Label::textColourId, textSecondary);
    setColour (juce::TooltipWindow::backgroundColourId, bgElevated);
    setColour (juce::TooltipWindow::textColourId, textPrimary);
    setColour (juce::AlertWindow::backgroundColourId, bgPanel);
    setColour (juce::AlertWindow::textColourId, textPrimary);
    setColour (juce::AlertWindow::outlineColourId, borderHighlight);
    setColour (juce::TextEditor::backgroundColourId, bgSlot);
    setColour (juce::TextEditor::textColourId, textPrimary);
    setColour (juce::TextEditor::outlineColourId, borderSubtle);
    setColour (juce::TextEditor::focusedOutlineColourId, accentPrimary.withAlpha (0.6f));
    setColour (juce::TextEditor::highlightColourId, accentPrimary.withAlpha (0.35f));
    setColour (juce::CaretComponent::caretColourId, accentPrimary);
    setColour (juce::ScrollBar::thumbColourId, borderHighlight);
}

void StealthLookAndFeel::drawKnob (juce::Graphics& g, juce::Rectangle<float> bounds, float proportion,
                                   bool bipolar, bool active, bool enabled)
{
    using namespace Theme;
    const float size = juce::jmin (bounds.getWidth(), bounds.getHeight());
    auto r = bounds.withSizeKeepingCentre (size, size);
    const auto centre = r.getCentre();
    const float radius = size * 0.5f;
    const float arcRadius = radius - 2.2f;
    const float angle = startAngle + juce::jlimit (0.0f, 1.0f, proportion) * (endAngle - startAngle);

    // 1. Anillo exterior base (gris medio mate visible cuando está apagado)
    juce::Path track;
    track.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, endAngle, true);
    g.setColour (juce::Colour (0xff383a3f));
    g.strokePath (track, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // 2. Arco de valor cian iluminado
    const float from = bipolar ? juce::MathConstants<float>::twoPi : startAngle;
    if (std::abs (angle - from) > 0.01f)
    {
        juce::Path arc;
        arc.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
        if (enabled)
        {
            g.setColour (accentPrimary.withAlpha (active ? 0.45f : 0.20f));   // halo exterior
            g.strokePath (arc, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (! enabled ? textMuted : (active ? accentPrimary.brighter (0.25f) : accentPrimary));
        g.strokePath (arc, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // 3. Hueco oscuro entre el anillo y el cuerpo (profundidad)
    const float wellRadius = radius - 4.5f;
    g.setColour (juce::Colour (0xff070708));
    g.fillEllipse (juce::Rectangle<float> (wellRadius * 2.0f, wellRadius * 2.0f).withCentre (centre));

    // 4. Cuerpo negro mate con degradado vertical y bisel
    const float bodyRadius = radius - 6.5f;
    const auto body = juce::Rectangle<float> (bodyRadius * 2.0f, bodyRadius * 2.0f).withCentre (centre);
    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.fillEllipse (body.translated (0.0f, 1.5f));
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff26272b), centre.x, body.getY(),
                                             juce::Colour (0xff101012), centre.x, body.getBottom(), false));
    g.fillEllipse (body);
    g.setColour (juce::Colour (0xff3a3c42));
    g.drawEllipse (body.reduced (0.5f), 1.0f);

    // 5. Marca indicadora
    const float inner = bodyRadius * 0.35f, outer = bodyRadius - 2.2f;
    const auto dir = juce::Point<float> (std::sin (angle), -std::cos (angle));
    g.setColour (enabled ? textPrimary.withAlpha (0.95f) : textMuted);
    g.drawLine ({ centre + dir * inner, centre + dir * outer }, 1.8f);
}

void StealthLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                                           float, float, juce::Slider& s)
{
    drawKnob (g, juce::Rectangle<int> (x, y, width, height).toFloat().reduced (2.0f), pos,
              s.getMinimum() < 0.0 && s.getMaximum() > 0.0, s.isMouseButtonDown() || s.isMouseOver(), s.isEnabled());
}

void StealthLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                                           float, float, juce::Slider::SliderStyle style, juce::Slider& s)
{
    using namespace Theme;
    const bool vertical = style == juce::Slider::LinearVertical;
    auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
    auto lane = vertical ? bounds.withSizeKeepingCentre (7.0f, bounds.getHeight())
                         : bounds.withSizeKeepingCentre (bounds.getWidth(), 7.0f);

    g.setColour (bgSlot);
    g.fillRoundedRectangle (lane, 3.0f);
    g.setColour (borderSubtle);
    g.drawRoundedRectangle (lane, 3.0f, 1.0f);

    auto fill = vertical ? lane.withTop (sliderPos) : lane.withRight (sliderPos);
    g.setColour (accentPrimary.withMultipliedBrightness (s.isMouseButtonDown() ? 1.1f : 0.85f));
    g.fillRoundedRectangle (fill.reduced (1.5f), 2.0f);

    // Tirador rectangular biselado 18 × 8
    const auto thumb = vertical ? juce::Rectangle<float> (18.0f, 8.0f).withCentre ({ lane.getCentreX(), sliderPos })
                                : juce::Rectangle<float> (8.0f, 18.0f).withCentre ({ sliderPos, lane.getCentreY() });
    g.setColour (bgElevatedOn);
    g.fillRoundedRectangle (thumb, 2.0f);
    g.setColour (borderHighlight);
    g.drawRoundedRectangle (thumb.reduced (0.5f), 2.0f, 1.0f);
}

namespace
{
    // Botones del marco de la ventana Standalone ("Options"): solo texto, sin tecla (UI-02).
    bool isWindowFrameButton (const juce::Button& b)
    {
        return dynamic_cast<const juce::DocumentWindow*> (b.getParentComponent()) != nullptr;
    }

    // Botón – / × del marco: trazo en el color del texto; al pasar el ratón, fondo apenas más claro.
    class FrameButton final : public juce::Button
    {
    public:
        FrameButton (const juce::String& name, juce::Path s) : juce::Button (name), shape (std::move (s)) {}

        void paintButton (juce::Graphics& g, bool highlighted, bool down) override
        {
            auto background = juce::Colours::grey;
            if (auto* rw = findParentComponentOfClass<juce::ResizableWindow>())
                if (auto* lf = dynamic_cast<juce::LookAndFeel_V4*> (&rw->getLookAndFeel()))
                    background = lf->getCurrentColourScheme().getUIColour (juce::LookAndFeel_V4::ColourScheme::widgetBackground);
            g.fillAll (highlighted ? background.brighter (0.12f) : background);

            const auto area = getLocalBounds().toFloat().withSizeKeepingCentre ((float) getHeight(), (float) getHeight()).reduced ((float) getHeight() * 0.3f);
            auto p = shape;
            p.applyTransform (p.getTransformToScaleToFit (area, true));
            g.setColour (Theme::textPrimary.withAlpha (down ? 0.6f : (highlighted ? 1.0f : 0.85f)));
            g.fillPath (p);
        }

    private:
        juce::Path shape;
    };
}

juce::Button* StealthLookAndFeel::createDocumentWindowButton (int buttonType)
{
    juce::Path shape;
    const float thickness = 0.12f;
    if (buttonType == juce::DocumentWindow::closeButton)
    {
        shape.addLineSegment ({ 0.0f, 0.0f, 1.0f, 1.0f }, thickness);
        shape.addLineSegment ({ 1.0f, 0.0f, 0.0f, 1.0f }, thickness);
        return new FrameButton ("close", shape);
    }
    if (buttonType == juce::DocumentWindow::minimiseButton)
    {
        shape.addLineSegment ({ 0.0f, 0.5f, 1.0f, 0.5f }, thickness);
        return new FrameButton ("minimise", shape);
    }
    if (buttonType == juce::DocumentWindow::maximiseButton)
    {
        shape.addLineSegment ({ 0.5f, 0.0f, 0.5f, 1.0f }, thickness);
        shape.addLineSegment ({ 0.0f, 0.5f, 1.0f, 0.5f }, thickness);
        return new FrameButton ("maximise", shape);
    }
    return LookAndFeel_V4::createDocumentWindowButton (buttonType);
}

void StealthLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                               bool highlighted, bool down)
{
    if (isWindowFrameButton (b))
        return;                                                   // "Options": solo texto
    Theme::drawKeycap (g, b.getLocalBounds().toFloat().reduced (0.5f), b.getToggleState(), highlighted, down);
}

void StealthLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool down)
{
    if (isWindowFrameButton (b))
    {
        g.setFont (Theme::sans (11.5f, false, 0.4f));
        g.setColour (Theme::textPrimary.withAlpha (b.isMouseOver() || down ? 1.0f : 0.7f));
        g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centredLeft);
        return;
    }

    g.setFont (Theme::sans (11.0f, true, 0.8f));
    g.setColour (b.isEnabled() ? (b.getToggleState() || b.isMouseOver() ? Theme::textPrimary : Theme::textSecondary)
                               : Theme::textMuted);
    auto r = b.getLocalBounds().withTrimmedBottom (3);
    if (down)
        r = r.translated (0, 1);
    g.drawText (b.getButtonText(), r, juce::Justification::centred);
}

void StealthLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool,
                                       int, int, int, int, juce::ComboBox& box)
{
    using namespace Theme;
    const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f);

    if (box.getProperties()["lcd"])
    {
        // Visor del preset tipo LCD (UI-04): cian puro y plano, sin capas encima; solo un marco fino.
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (lcdBack);
        g.fillRoundedRectangle (r.reduced (1.5f), 3.0f);

        const float cx = (float) width - 13.0f, cy = (float) height * 0.5f;
        juce::Path arrow;
        arrow.startNewSubPath (cx - 4.0f, cy - 2.0f);
        arrow.lineTo (cx, cy + 2.0f);
        arrow.lineTo (cx + 4.0f, cy - 2.0f);
        g.setColour (lcdText.withAlpha (0.7f));
        g.strokePath (arrow, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        return;
    }
    // Desplegable hundido casi negro (ranura encastrada)
    const auto slotColor = box.isPopupActive() ? juce::Colour (0xff141416) : bgSlot;
    g.setColour (slotColor);
    g.fillRoundedRectangle (r, 4.0f);

    // Sombra interior superior (sensación de hundimiento)
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.65f), r.getX(), r.getY(),
                                             juce::Colours::transparentBlack, r.getX(), r.getY() + 5.0f, false));
    g.fillRoundedRectangle (r, 4.0f);

    // Borde oscuro muy sutil (o cian tenue si está desplegado)
    g.setColour (box.isPopupActive() ? accentPrimary.withAlpha (0.5f) : juce::Colour (0xff1f1f22));
    g.drawRoundedRectangle (r, 4.0f, 1.0f);

    // Filo inferior: bisel donde encaja el selector
    g.setColour (borderHighlight.withAlpha (0.25f));
    g.drawHorizontalLine ((int) r.getBottom(), r.getX() + 3.0f, r.getRight() - 3.0f);

    // Flecha minimalista
    const float cx = (float) width - 11.0f, cy = (float) height * 0.5f;
    juce::Path arrow;
    arrow.startNewSubPath (cx - 3.5f, cy - 1.5f);
    arrow.lineTo (cx, cy + 2.0f);
    arrow.lineTo (cx + 3.5f, cy - 1.5f);
    g.setColour (box.isPopupActive() ? accentPrimary : textSecondary.withAlpha (0.75f));
    g.strokePath (arrow, juce::PathStrokeType (1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::Font StealthLookAndFeel::getComboBoxFont (juce::ComboBox&)
{
    return Theme::sans (11.5f, false, 0.3f);
}

juce::PopupMenu::Options StealthLookAndFeel::getOptionsForComboBoxPopupMenu (juce::ComboBox& box, juce::Label& label)
{
    // Por defecto JUCE sube el menú para dejar visible el elemento elegido, y con uno del final de la lista
    // se abría hacia arriba. Aquí se abre hacia abajo, y solo se invierte si no cabe: se mide la lista
    // (elementos, separadores y cabeceras) contra el espacio libre bajo y sobre el selector, dentro de la ventana.
    const int itemH = label.getHeight();
    float menuH = 12.0f;
    if (auto* root = box.getRootMenu())
    {
        juce::PopupMenu::MenuItemIterator it (*root, false);
        while (it.next())
        {
            const auto& item = it.getItem();
            menuH += item.isSeparator ? 0.4f * (float) itemH : (float) itemH;
        }
    }

    auto direction = juce::PopupMenu::Options::PopupDirection::downwards;
    if (auto* top = box.getTopLevelComponent())
    {
        const auto topLeft = top->getLocalPoint (&box, juce::Point<int>());
        const float below = (float) (top->getHeight() - (topLeft.y + box.getHeight()));
        const float above = (float) topLeft.y;
        if (menuH > below && above > below)
            direction = juce::PopupMenu::Options::PopupDirection::upwards;
    }

    return juce::PopupMenu::Options().withTargetComponent (&box)
                                     .withPreferredPopupDirection (direction)
                                     .withMinimumWidth (box.getWidth())
                                     .withMaximumNumColumns (1)
                                     .withStandardItemHeight (itemH);
}

void StealthLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    if (box.getProperties()["lcd"])
    {
        label.setBounds (10, 0, box.getWidth() - 30, box.getHeight());
        label.setFont (Theme::mono (16.0f));
        label.setColour (juce::Label::textColourId, Theme::lcdText);
        return;
    }
    label.setBounds (6, 0, box.getWidth() - 24, box.getHeight());
    label.setFont (getComboBoxFont (box));
    label.setColour (juce::Label::textColourId, Theme::textPrimary);
}

void StealthLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    // Mismo color que el selector cerrado (UI-05), con borde sutil.
    g.fillAll (Theme::bgSlot);
    g.setColour (juce::Colour (0xff2a2a2e));
    g.drawRect (0, 0, width, height, 1);
}

void StealthLookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator,
                                            bool isActive, bool isHighlighted, bool isTicked, bool hasSubMenu,
                                            const juce::String& text, const juce::String& shortcutKeyText,
                                            const juce::Drawable*, const juce::Colour*)
{
    using namespace Theme;
    if (isSeparator)
    {
        g.setColour (borderSubtle);
        g.fillRect (area.reduced (8, 0).withSizeKeepingCentre (area.getWidth() - 16, 1));
        return;
    }

    auto r = area.reduced (2, 1);
    if (isHighlighted && isActive)
    {
        g.setColour (bgElevatedOn);
        g.fillRoundedRectangle (r.toFloat(), 3.0f);
    }

    if (isTicked)
    {
        g.setColour (accentPrimary);
        g.fillRoundedRectangle (r.removeFromLeft (3).withSizeKeepingCentre (3, r.getHeight() - 8).toFloat(), 1.5f);
    }
    else
    {
        r.removeFromLeft (3);
    }

    r.removeFromLeft (8);
    g.setFont (getPopupMenuFont());
    g.setColour (! isActive ? textMuted : (isHighlighted || isTicked ? textPrimary : textSecondary));
    g.drawFittedText (text, r, juce::Justification::centredLeft, 1);

    if (shortcutKeyText.isNotEmpty())
        g.drawText (shortcutKeyText, r.reduced (6, 0), juce::Justification::centredRight);
    if (hasSubMenu)
        g.drawText (">", r.reduced (6, 0), juce::Justification::centredRight);
}

void StealthLookAndFeel::drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& sectionName)
{
    // Encabezado de sección del menú (banco de presets: FACTORY / USER): pequeño, espaciado y en cian.
    g.setFont (Theme::labelFont());
    g.setColour (Theme::accentPrimary.withAlpha (0.8f));
    g.drawFittedText (sectionName.toUpperCase(), area.reduced (13, 0).withTrimmedTop (4), juce::Justification::centredLeft, 1);
}

juce::Font StealthLookAndFeel::getPopupMenuFont()
{
    return Theme::sans (12.0f, false, 0.3f);
}

void StealthLookAndFeel::drawLabel (juce::Graphics& g, juce::Label& label)
{
    if (label.isBeingEdited())
        return;
    g.setFont (label.getFont());
    g.setColour (label.findColour (juce::Label::textColourId).withMultipliedAlpha (label.isEnabled() ? 1.0f : 0.5f));
    g.drawFittedText (label.getText(), label.getLocalBounds(), label.getJustificationType(), 1, 0.9f);
}
}
