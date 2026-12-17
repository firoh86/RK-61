#include "KeyboardPanelComponent.h"

namespace rk61
{
// -------------------------------------------------------------------------------------
//  Rueda de pitch bend
// -------------------------------------------------------------------------------------
juce::Rectangle<float> KeyboardPanelComponent::PitchWheel::track() const
{
    return getLocalBounds().toFloat().withSizeKeepingCentre (28.0f, (float) getHeight());
}

void KeyboardPanelComponent::PitchWheel::update (const juce::MouseEvent& e)
{
    const auto t = track().reduced (0.0f, 12.0f);
    float v = juce::jlimit (-1.0f, 1.0f, 1.0f - 2.0f * (e.position.y - t.getY()) / t.getHeight());
    if (std::abs (v) < 0.04f)
        v = 0.0f;                       // zona muerta en el centro
    value = v;
    if (onChange)
        onChange (juce::jlimit (0, 16383, juce::roundToInt (8192.0f + v * 8191.0f)));
    repaint();
}

void KeyboardPanelComponent::PitchWheel::mouseUp (const juce::MouseEvent&)
{
    dragging = false;
    value = 0.0f;                       // vuelve al centro, como la rueda del teclado
    if (onChange)
        onChange (8192);
    repaint();
}

void KeyboardPanelComponent::PitchWheel::paint (juce::Graphics& g)
{
    using namespace Theme;
    const auto t = track();

    // Ranura negra
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (t.translated (0.0f, 1.0f), 6.0f);
    g.setColour (bgSlot);
    g.fillRoundedRectangle (t, 6.0f);

    // Rueda: surcos horizontales
    const auto inner = t.reduced (4.0f, 5.0f);
    g.setColour (borderHighlight.withAlpha (0.55f));
    for (float y = inner.getY(); y < inner.getBottom(); y += 5.0f)
        g.drawHorizontalLine ((int) y, inner.getX(), inner.getRight());

    // Marca del centro
    const float cy = t.getCentreY();
    g.setColour (textMuted);
    g.drawHorizontalLine ((int) cy, t.getX() - 3.0f, t.getX() + 3.0f);
    g.drawHorizontalLine ((int) cy, t.getRight() - 3.0f, t.getRight() + 3.0f);

    // Pomo
    const auto tr = t.reduced (0.0f, 12.0f);
    const float ky = tr.getCentreY() - value * 0.5f * tr.getHeight();
    const auto knob = juce::Rectangle<float> (t.getX() - 3.0f, ky - 11.0f, t.getWidth() + 6.0f, 22.0f);
    const bool active = dragging || value != 0.0f;
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (knob.translated (0.0f, 2.0f), 4.0f);
    g.setGradientFill (juce::ColourGradient (bgElevatedOn.brighter (0.1f), knob.getX(), knob.getY(),
                                             bgElevated.darker (0.2f), knob.getX(), knob.getBottom(), false));
    g.fillRoundedRectangle (knob, 4.0f);
    g.setColour (active ? accentPrimary.withAlpha (0.8f) : juce::Colours::black.withAlpha (0.8f));
    g.drawRoundedRectangle (knob.reduced (0.5f), 4.0f, 1.0f);
    g.setColour (active ? accentPrimary : borderHighlight.brighter (0.3f));
    g.fillRoundedRectangle (knob.getX() + 6.0f, knob.getCentreY() - 1.0f, knob.getWidth() - 12.0f, 2.0f, 1.0f);
}

// -------------------------------------------------------------------------------------
//  Teclado (colores invertidos: naturales oscuras, sostenidos claros)
// -------------------------------------------------------------------------------------
bool KeyboardPanelComponent::Keys::isBlack (int note) noexcept
{
    switch (note % 12)
    {
        case 1: case 3: case 6: case 8: case 10: return true;
        default: return false;
    }
}

int KeyboardPanelComponent::Keys::whitesBefore (int note) noexcept
{
    int count = 0;
    for (int n = firstNote; n < note; ++n)
        if (! isBlack (n))
            ++count;
    return count;
}

juce::Rectangle<float> KeyboardPanelComponent::Keys::keyBounds (int note) const
{
    const int numWhite = whitesBefore (lastNote) + 1;
    const float ww = (float) getWidth() / (float) numWhite;
    const float h = (float) getHeight();
    const float x = (float) whitesBefore (note) * ww;

    if (isBlack (note))
    {
        const float bw = ww * 0.62f;
        return { x - bw * 0.5f, 0.0f, bw, h * 0.62f };
    }
    return { x, 0.0f, ww, h };
}

int KeyboardPanelComponent::Keys::noteAt (juce::Point<float> p, int& velocity) const
{
    int found = -1;
    for (int pass = 0; pass < 2 && found < 0; ++pass)          // primero los sostenidos (están encima)
        for (int n = firstNote; n <= lastNote; ++n)
            if (isBlack (n) == (pass == 0) && keyBounds (n).contains (p))
            {
                found = n;
                break;
            }

    if (found >= 0)
    {
        const float h = keyBounds (found).getHeight();
        velocity = juce::jlimit (30, 127, juce::roundToInt (30.0f + 97.0f * (p.y / h)));   // más abajo, más fuerte
    }
    return found;
}

void KeyboardPanelComponent::Keys::press (const juce::MouseEvent& e)
{
    int velocity = 100;
    const int note = noteAt (e.position, velocity);
    const int s = slot (e);

    if (note == slotNote[(size_t) s])
        return;

    release (s);
    if (note < 0)
        return;

    slotNote[(size_t) s] = note;
    if (pressCount[(size_t) note]++ == 0 && onNoteOn)
        onNoteOn (note, velocity);
    repaint();
}

void KeyboardPanelComponent::Keys::release (int slotIndex)
{
    const int note = slotNote[(size_t) slotIndex];
    if (note < 0)
        return;

    slotNote[(size_t) slotIndex] = -1;
    if (--pressCount[(size_t) note] <= 0)
    {
        pressCount[(size_t) note] = 0;
        if (onNoteOff)
            onNoteOff (note);
    }
    repaint();
}

void KeyboardPanelComponent::Keys::releaseAll()
{
    for (int s = 0; s < (int) slotNote.size(); ++s)
        release (s);
}

void KeyboardPanelComponent::Keys::paint (juce::Graphics& g)
{
    using namespace Theme;
    const auto all = getLocalBounds().toFloat();

    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (all, 3.0f);

    juce::Graphics::ScopedSaveState save (g);
    juce::Path clip;
    clip.addRoundedRectangle (all, 3.0f);
    g.reduceClipRegion (clip);

    // Naturales: grafito oscuro
    for (int n = firstNote; n <= lastNote; ++n)
    {
        if (isBlack (n))
            continue;
        const auto k = keyBounds (n);
        const bool down = isDown (n);
        // Bordes en píxeles enteros: con el ancho fraccionario, el borde antialiasado de la tecla iluminada
        // y la línea de separación (entera) caían a veces dentro de la cara y dibujaban una raya a la derecha.
        const float left = (float) juce::roundToInt (k.getX()), right = (float) juce::roundToInt (k.getRight());
        const auto face = juce::Rectangle<float> (left, k.getY(), right - left - 1.0f, k.getHeight())
                              .withTrimmedBottom (down ? 1.0f : 3.0f);

        const auto top = down ? accentPrimaryDim : bgElevated.brighter (0.08f);
        const auto bottom = down ? accentPrimary.withMultipliedBrightness (0.8f) : bgElevated.darker (0.1f);
        g.setGradientFill (juce::ColourGradient (top, face.getX(), face.getY(), bottom, face.getX(), face.getBottom(), false));
        g.fillRect (face);
        g.setColour (juce::Colours::black.withAlpha (0.85f));
        g.drawVerticalLine ((int) right - 1, k.getY(), k.getBottom());
        if (! down)
        {
            g.setColour (borderHighlight.withAlpha (0.6f));
            g.fillRect (face.getX() + 1.0f, face.getBottom() - 1.0f, face.getWidth() - 2.0f, 1.0f);   // filo del faldón
        }

        if (n % 12 == 0)
        {
            g.setFont (mono (8.5f));
            g.setColour (down ? textPrimary : textSecondary.withAlpha (0.8f));
            g.drawText ("C" + juce::String (n / 12 - 1), face.withTrimmedBottom (4.0f), juce::Justification::centredBottom);
        }
    }

    // Sostenidos: claros
    for (int n = firstNote; n <= lastNote; ++n)
    {
        if (! isBlack (n))
            continue;
        const auto k = keyBounds (n);
        const bool down = isDown (n);

        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (k.translated (1.5f, 1.5f), 2.0f);

        const auto top = down ? accentPrimary.brighter (0.25f) : juce::Colour (0xfff4f5f7);
        const auto bottom = down ? accentPrimary : juce::Colour (0xffb9bcc4);
        g.setGradientFill (juce::ColourGradient (top, k.getX(), k.getY(), bottom, k.getX(), k.getBottom(), false));
        g.fillRoundedRectangle (k, 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.drawRoundedRectangle (k.reduced (0.5f), 2.0f, 1.0f);
        // Faldón inferior más oscuro
        g.setColour (juce::Colours::black.withAlpha (down ? 0.15f : 0.22f));
        g.fillRoundedRectangle (k.getX() + 1.0f, k.getBottom() - (down ? 3.0f : 6.0f), k.getWidth() - 2.0f, down ? 2.0f : 5.0f, 1.5f);
    }
}

// -------------------------------------------------------------------------------------
//  Panel
// -------------------------------------------------------------------------------------
KeyboardPanelComponent::KeyboardPanelComponent (PluginProcessor& p)
    : processor (p)
{
    wheel.onChange   = [this] (int value)         { processor.uiPitchBend (value); };
    keys.onNoteOn    = [this] (int note, int vel) { processor.uiNoteOn (note, vel); };
    keys.onNoteOff   = [this] (int note)          { processor.uiNoteOff (note); };

    octDownButton.onClick = [this] { processor.setTransposeOctaves (processor.getTransposeOctaves() - 1); refresh(); };
    octUpButton.onClick   = [this] { processor.setTransposeOctaves (processor.getTransposeOctaves() + 1); refresh(); };
    resetButton.onClick   = [this] { processor.setTransposeOctaves (0); refresh(); };

    for (auto* c : std::initializer_list<juce::Component*> { &wheel, &keys, &octDownButton, &octUpButton, &resetButton })
        addAndMakeVisible (c);

    refresh();
}

KeyboardPanelComponent::~KeyboardPanelComponent()
{
    releaseAllNotes();
}

void KeyboardPanelComponent::releaseAllNotes()
{
    keys.releaseAll();
    releaseComputerKeys();
}

// ---- Teclado del ordenador ---------------------------------------------------------------
namespace
{
    struct ComputerKey { int keyCode; int note; };
    const ComputerKey computerKeys[] =
    {
        // Fila inferior desde C3 (48)
        { 'Z', 48 }, { 'S', 49 }, { 'X', 50 }, { 'D', 51 }, { 'C', 52 }, { 'V', 53 }, { 'G', 54 },
        { 'B', 55 }, { 'H', 56 }, { 'N', 57 }, { 'J', 58 }, { 'M', 59 }, { ',', 60 }, { 'L', 61 }, { '.', 62 },
        // Fila superior desde C4 (60)
        { 'Q', 60 }, { '2', 61 }, { 'W', 62 }, { '3', 63 }, { 'E', 64 }, { 'R', 65 }, { '5', 66 }, { 'T', 67 },
        { '6', 68 }, { 'Y', 69 }, { '7', 70 }, { 'U', 71 }, { 'I', 72 }, { '9', 73 }, { 'O', 74 }, { '0', 75 }, { 'P', 76 }
    };
    constexpr int numComputerKeys = (int) (sizeof (computerKeys) / sizeof (computerKeys[0]));
    static_assert (numComputerKeys <= 64, "computerDown tiene 64 posiciones");
}

// Se llama cuando cambia el estado de cualquier tecla: compara con lo que ya suena y emite notas.
// Con Ctrl / Alt / Mayús / Cmd pulsados no toca (son atajos), y suelta lo que estuviera sonando.
bool KeyboardPanelComponent::handleComputerKeys (bool enabled)
{
    const bool blocked = ! enabled || juce::ModifierKeys::currentModifiers.isAnyModifierKeyDown();
    bool anyDown = false;

    for (int i = 0; i < numComputerKeys; ++i)
    {
        const bool down = ! blocked && juce::KeyPress::isKeyCurrentlyDown (computerKeys[i].keyCode);
        anyDown = anyDown || down;

        if (down != computerDown[(size_t) i])
        {
            computerDown[(size_t) i] = down;
            if (down)  processor.uiNoteOn (computerKeys[i].note, 100);
            else       processor.uiNoteOff (computerKeys[i].note);
        }
    }
    return anyDown;
}

void KeyboardPanelComponent::releaseComputerKeys()
{
    for (int i = 0; i < numComputerKeys; ++i)
        if (computerDown[(size_t) i])
        {
            computerDown[(size_t) i] = false;
            processor.uiNoteOff (computerKeys[i].note);
        }
}

void KeyboardPanelComponent::refresh()
{
    // Rueda de pitch bend: sigue al teclado MIDI (el GO:KEYS 3 manda Pitch Bend) y al ratón.
    wheel.setExternal (processor.getMidiMonitor().pitchBend.load());

    // Teclas iluminadas por lo que se toca (teclado MIDI real, teclado del ordenador y ratón)
    juce::uint64 lo = 0, hi = 0;
    processor.getHeldNotes (lo, hi);
    if (lo != shownHeldLo || hi != shownHeldHi)
    {
        shownHeldLo = lo;
        shownHeldHi = hi;
        keys.setExternalHeld (lo, hi);
    }

    const int t = processor.getTransposeOctaves();
    if (t == shownOctaves)
        return;

    shownOctaves = t;
    octDownButton.setEnabled (t > -PluginProcessor::maxTransposeOctaves);
    octUpButton.setEnabled (t < PluginProcessor::maxTransposeOctaves);
    resetButton.setEnabled (t != 0);
    repaint (readoutArea);
}

void KeyboardPanelComponent::resized()
{
    auto r = getLocalBounds().reduced (Theme::padding);

    wheel.setBounds (r.removeFromLeft (40));
    r.removeFromLeft (12);
    auto controls = r.removeFromLeft (112);
    r.removeFromLeft (16);
    keys.setBounds (r);

    auto block = controls.withSizeKeepingCentre (112, 78);
    readoutArea = block.removeFromTop (20);
    block.removeFromTop (4);
    auto row = block.removeFromTop (26);
    octDownButton.setBounds (row.removeFromLeft (54));
    octUpButton.setBounds (row.removeFromRight (54));
    block.removeFromTop (4);
    resetButton.setBounds (block.removeFromTop (26));
}

void KeyboardPanelComponent::paint (juce::Graphics& g)
{
    Theme::drawPanel (g, getLocalBounds());

    // Visor con la octava actual
    const auto screen = readoutArea.toFloat();
    Theme::drawScreen (g, screen, 1, 1);
    const int t = processor.getTransposeOctaves();
    g.setFont (Theme::mono (11.0f));
    g.setColour (t == 0 ? Theme::textSecondary : Theme::accentPrimary);
    g.drawText ("OCT " + juce::String (t > 0 ? "+" : "") + juce::String (t), readoutArea, juce::Justification::centred);
}
}
