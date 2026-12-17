#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace rk61
{
class PluginProcessor;

// =====================================================================================
//  Controles "Stealth" enlazados a un parámetro del APVTS mediante ParameterAttachment
//  (el DAW recibe inicio/fin de gesto para grabar automatización correctamente).
//
//  Interacción común (UI_DESIGN_SPEC §5.1):
//   · arrastrar en vertical (perilla) u horizontal (barra) — arriba/derecha sube;
//   · Shift + arrastrar = ajuste fino (5× más preciso);
//   · doble clic = valor por defecto;
//   · rueda del ratón = pasos pequeños (Shift: más finos);
//   · al pasar el ratón o al girar se muestra el valor.
// =====================================================================================

// MIDI Learn (D-076): clic derecho en el control abre «MIDI Learn / Clear MIDI mapping». Mientras espera
// un CC, el control se perfila con el color de acento. Lo usan las perillas, barras, drawbars y botones.
class MidiLearnable : public juce::Component, private juce::Timer
{
protected:
    void showMidiMenu (juce::RangedAudioParameter&);
    void paintOverChildren (juce::Graphics&) override;

private:
    PluginProcessor* findProcessor() const;
    void beginLearnWatch (int paramIndex);
    void timerCallback() override;

    bool learning = false;
    int learnIndex = -1;
};

// Base común: valor normalizado 0..1, gestos y arrastre relativo (sin saltos con Shift).
class ParameterControl : public MidiLearnable
{
public:
    ParameterControl (juce::RangedAudioParameter& parameter, juce::String labelText);

    juce::RangedAudioParameter& getParameter() noexcept { return param; }
    juce::String getValueText() const;
    bool isEngaged() const { return isActive(); }   // ratón encima o arrastrando
    std::function<void()> onInteraction;           // avisa al contenedor (p. ej. para dibujar el valor fuera)

protected:
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseEnter (const juce::MouseEvent&) override  { repaint(); notify(); }
    void mouseExit (const juce::MouseEvent&) override   { repaint(); notify(); }
    void notify() { if (onInteraction) onInteraction(); }

    // Desplazamiento del ratón que cuenta como "subir" (vertical u horizontal).
    virtual float dragDelta (juce::Point<float> delta) const = 0;
    virtual float pixelsForFullRange() const = 0;

    bool isActive() const { return dragging || isMouseOverOrDragging(); }
    bool isBipolar() const;

    juce::RangedAudioParameter& param;
    juce::String label;
    float normalised = 0.0f;
    bool dragging = false;

private:
    void setNormalised (float v, bool asGesture);

    juce::ParameterAttachment attachment;
    juce::Point<float> lastDragPos;
    float dragValue = 0.0f;
};

// Perilla rotatoria con etiqueta debajo (el valor sustituye a la etiqueta al editar).
class StealthKnob : public ParameterControl
{
public:
    enum class Size { Large, Small, Tiny, Inline };   // Inline: perilla pequeña con texto a la derecha

    StealthKnob (juce::RangedAudioParameter& p, juce::String labelText, Size s = Size::Small);

    void paint (juce::Graphics&) override;
    int  getDiameter() const;

    // Medidas recomendadas del componente (perilla + etiqueta)
    static int widthFor (Size s)   { return s == Size::Large ? 64 : (s == Size::Small ? 56 : (s == Size::Tiny ? 44 : 104)); }
    static int heightFor (Size s)  { return s == Size::Large ? 74 : (s == Size::Small ? 60 : (s == Size::Tiny ? 48 : 30)); }

private:
    float dragDelta (juce::Point<float> d) const override  { return -d.y; }
    float pixelsForFullRange() const override              { return 220.0f; }

    Size size;
};

// Barra horizontal compacta (nivel de parcial, cantidad de la matriz).
class StealthBar : public ParameterControl
{
public:
    enum class Style { Bar, Fader };   // Fader: carril con tirador (nivel de parcial)

    StealthBar (juce::RangedAudioParameter& p, juce::String labelText, bool alwaysShowValue = false, Style s = Style::Bar);
    void paint (juce::Graphics&) override;
    bool drawsValue = true;   // Fader: false = el contenedor dibuja el valor al lado (no tapa el carril)

private:
    float dragDelta (juce::Point<float> d) const override  { return d.x; }
    float pixelsForFullRange() const override              { return (float) juce::jmax (80, getWidth()) * 1.5f; }

    bool showValue;
    Style style;
};

// Drawbar de órgano (Fase 11b): barra vertical que se "saca" hacia abajo (0..8), con pomo del
// color del registro (marrón: subarmónicos, claro: octavas, oscuro: quintas y terceras).
class StealthDrawbar : public ParameterControl
{
public:
    enum class Tone { Brown, White, Black };
    StealthDrawbar (juce::RangedAudioParameter& p, juce::String footage, Tone t);
    void paint (juce::Graphics&) override;

private:
    float dragDelta (juce::Point<float> d) const override  { return d.y; }   // abajo = más
    float pixelsForFullRange() const override              { return 160.0f; }
    Tone tone;
};

// Botón ON/OFF con LED cian (parámetro booleano).
class StealthToggle : public MidiLearnable
{
public:
    StealthToggle (juce::RangedAudioParameter& p, juce::String labelText);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override  { repaint(); }
    void mouseExit (const juce::MouseEvent&) override   { repaint(); }
    bool isOn() const noexcept { return on; }
    void setLabel (const juce::String& t) { if (label != t) { label = t; repaint(); } }

private:
    juce::RangedAudioParameter& param;
    juce::String label;
    bool on = false;
    juce::ParameterAttachment attachment;
};

// Desplegable enlazado a un parámetro de elección.
class StealthCombo : public juce::ComboBox
{
public:
    explicit StealthCombo (juce::RangedAudioParameter& p);

private:
    std::unique_ptr<juce::ComboBoxParameterAttachment> attachment;
};
}
