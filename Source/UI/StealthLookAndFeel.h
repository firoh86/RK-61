#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace rk61
{
// =====================================================================================
//  StealthLookAndFeel — aspecto "Stealth Monolith" para los controles estándar de JUCE
//  (desplegables, menús, botones, etiquetas y sliders).
//  Las perillas propias (StealthKnob) usan drawKnob(), la misma rutina que drawRotarySlider.
// =====================================================================================
class StealthLookAndFeel : public juce::LookAndFeel_V4
{
public:
    StealthLookAndFeel();

    // Rutina común de perilla: anillo, arco de valor (bipolar desde el centro), cuerpo y marca.
    static void drawKnob (juce::Graphics& g, juce::Rectangle<float> bounds, float proportion,
                          bool bipolar, bool active, bool enabled = true);

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPosProportional,
                           float rotaryStartAngle, float rotaryEndAngle, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float minSliderPos, float maxSliderPos, juce::Slider::SliderStyle, juce::Slider&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::PopupMenu::Options getOptionsForComboBoxPopupMenu (juce::ComboBox&, juce::Label&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                            bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                            const juce::String& shortcutKeyText, const juce::Drawable* icon, const juce::Colour* textColour) override;
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuSectionHeader (juce::Graphics&, const juce::Rectangle<int>& area, const juce::String& sectionName) override;

    void drawLabel (juce::Graphics&, juce::Label&) override;

    // Marco de la ventana Standalone (UI-02): botones – × en el color del texto, sin colores de sistema.
    juce::Button* createDocumentWindowButton (int buttonType) override;
};
}
