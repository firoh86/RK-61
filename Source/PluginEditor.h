#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"
#include "UI/KeyboardPanelComponent.h"
#include "UI/MasterFxComponent.h"
#include "UI/ModMatrixComponent.h"
#include "UI/PartialEditorComponent.h"
#include "UI/PartialSelectorComponent.h"
#include "UI/StatusBarComponent.h"
#include "UI/StealthLookAndFeel.h"
#include "UI/TopBarComponent.h"

namespace rk61
{
// =====================================================================================
//  PluginEditor — interfaz "Stealth Monolith" (Fase 4).
//
//  Toda la interfaz se diseña a 1316 × 740 px (16:9; UI_DESIGN_SPEC §4) dentro de 'content' y
//  se ESCALA proporcionalmente al tamaño de la ventana (1070 × 602 … 1800 × 1013): todo se
//  dibuja en vectorial, así que se ve nítido a cualquier escala y DPI (D-005).
//
//    Top Bar (48) · Selector de parciales (44) · Editor del parcial (~330)
//    · Mod Matrix | Macros/Play | Master FX (226) · Barra de estado (22)
// =====================================================================================
class PluginEditor : public juce::AudioProcessorEditor,
                     private juce::Timer
{
public:
    explicit PluginEditor (PluginProcessor&);
    ~PluginEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override;
    void styleStandaloneWindow();
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;   // teclado del ordenador → notas
    void focusLost (FocusChangeType) override;

private:
    juce::Component* styledWindow = nullptr;   // ventana Standalone a la que se aplica el aspecto (UI-02)
    void timerCallback() override;
    void showAudioMidiSettings();
    void setKeyboardVisible (bool);           // teclado en pantalla: cambia la altura de la ventana
    void applySizeLimits();
    void layoutContent();                     // tamaño lógico del contenido (ancho hasta 16:9 en pantalla completa) + escala
    int baseH() const noexcept { return Theme::baseHeight + (keyboardShown ? KeyboardPanelComponent::height + Theme::gap : 0); }
    bool keyboardShown = true;
    void toggleFullScreen();                 // solo Standalone: F11, Alt+Intro o botón Full; Esc sale
    void setFullScreen (bool);

    juce::Rectangle<int> windowedBounds;     // tamaño y posición de la ventana antes de ir a pantalla completa
    bool fullScreen = false;

    class Content : public juce::Component
    {
    public:
        explicit Content (PluginEditor&);
        void paint (juce::Graphics&) override;
        void resized() override;

        TopBarComponent topBar;
        PartialEditorComponent partialEditor;
        PartialSelectorComponent partialSelector;
        ModMatrixComponent modMatrix;
        PerformComponent perform;
        MasterFxComponent masterFx;
        StatusBarComponent statusBar;
        KeyboardPanelComponent keyboard;
    };

    PluginProcessor& processor;
    StealthLookAndFeel lookAndFeel;
    std::unique_ptr<Content> content;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginEditor)
};
}
