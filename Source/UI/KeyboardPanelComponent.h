#pragma once

#include "../PluginProcessor.h"
#include "ThemeColors.h"

namespace rk61
{
// =====================================================================================
//  KeyboardPanelComponent — teclado en pantalla para probar el RK-61 sin teclado MIDI.
//
//   Izquierda: rueda de Pitch Bend (vuelve sola al centro al soltar).
//   Centro-izquierda: Oct − / Oct + (de −3 a +3 octavas) y Transpose (vuelve a 0).
//   Derecha: teclado de 61 teclas (C2–C7, como el GO:KEYS 3) con los colores invertidos:
//            las teclas "blancas" son grafito oscuro y las "negras" son claras.
//
//  Todo lo que genera llega al hilo de audio por el procesador (uiNoteOn / uiNoteOff /
//  uiPitchBend), sin bloqueos. La transposición se aplica en el procesador, así que
//  también afecta al teclado MIDI real.
// =====================================================================================
class KeyboardPanelComponent : public juce::Component
{
public:
    static constexpr int height = 120;

    explicit KeyboardPanelComponent (PluginProcessor&);
    ~KeyboardPanelComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    void refresh();             // el editor lo llama a 30 Hz
    void releaseAllNotes();     // ratón y teclado del ordenador

    // Teclado del ordenador (el editor le pasa los cambios de estado de las teclas).
    //   Fila inferior: Z S X D C V G B H N J M , L .   → do … re (desde C3)
    //   Fila superior: Q 2 W 3 E R 5 T 6 Y 7 U I 9 O 0 P → do … mi (desde C4)
    bool handleComputerKeys (bool enabled);
    void releaseComputerKeys();

private:
    // ---- Rueda de pitch bend ----------------------------------------------------------
    class PitchWheel : public juce::Component
    {
    public:
        std::function<void (int)> onChange;   // valor MIDI de 14 bits (0 … 16383, centro 8192)

        // La rueda del teclado MIDI real (u otra fuente) mueve también esta: se anima con el valor que llega al motor.
        void setExternal (float v)
        {
            if (dragging)
                return;
            if (std::abs (v) < 0.002f)
                v = 0.0f;
            if (std::abs (v - value) > 0.001f)
            {
                value = v;
                repaint();
            }
        }

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent& e) override    { dragging = true; update (e); }
        void mouseDrag (const juce::MouseEvent& e) override    { update (e); }
        void mouseUp (const juce::MouseEvent&) override;

    private:
        void update (const juce::MouseEvent&);
        juce::Rectangle<float> track() const;

        float value = 0.0f;   // −1 … +1
        bool dragging = false;
    };

    // ---- Teclas -------------------------------------------------------------------------
    class Keys : public juce::Component
    {
    public:
        static constexpr int firstNote = 36;   // C2
        static constexpr int lastNote  = 96;   // C7

        Keys() { slotNote.fill (-1); }
        ~Keys() override { releaseAll(); }

        std::function<void (int note, int velocity)> onNoteOn;
        std::function<void (int note)> onNoteOff;

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent& e) override    { press (e); }
        void mouseDrag (const juce::MouseEvent& e) override    { press (e); }
        void mouseUp (const juce::MouseEvent& e) override      { release (slot (e)); }
        void visibilityChanged() override                      { if (! isVisible()) releaseAll(); }

        void releaseAll();
        void setExternalHeld (juce::uint64 lo, juce::uint64 hi) noexcept   { externalLo = lo; externalHi = hi; repaint(); }

    private:
        bool isDown (int note) const noexcept
        {
            const juce::uint64 word = note < 64 ? externalLo : externalHi;
            return pressCount[(size_t) note] > 0 || ((word >> (note & 63)) & 1u) != 0;
        }
        juce::uint64 externalLo = 0, externalHi = 0;   // notas pulsadas desde fuera (teclado MIDI real, teclado del ordenador)

        static bool isBlack (int note) noexcept;
        static int slot (const juce::MouseEvent& e) noexcept   { return juce::jlimit (0, 15, e.source.getIndex()); }
        static int whitesBefore (int note) noexcept;

        juce::Rectangle<float> keyBounds (int note) const;
        int noteAt (juce::Point<float> p, int& velocity) const;
        void press (const juce::MouseEvent&);
        void release (int slotIndex);

        std::array<int, 16> slotNote {};       // nota que sujeta cada puntero (−1 = ninguna)
        std::array<int, 128> pressCount {};    // punteros que sujetan cada nota
    };

    PluginProcessor& processor;
    PitchWheel wheel;
    Keys keys;
    juce::TextButton octDownButton { "Oct -" }, octUpButton { "Oct +" }, resetButton { "Transpose" };
    juce::Rectangle<int> readoutArea;
    int shownOctaves = -99;
    juce::uint64 shownHeldLo = 0, shownHeldHi = 0;
    std::array<bool, 64> computerDown {};   // índice = posición en la tabla de teclas del ordenador

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KeyboardPanelComponent)
};
}
