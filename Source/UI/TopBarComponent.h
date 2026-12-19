#pragma once

#include "../PluginProcessor.h"
#include "StealthControls.h"

namespace rk61
{
// =====================================================================================
//  TopBarComponent (48 px) — UI_DESIGN_SPEC §4.1
//   Izquierda: marca grabada "RUBIKEYS RK-61".
//   Centro: < > y desplegable del banco (fábrica por categorías + usuario, D-057), Save, Load, Init.
//   Derecha: curva de velocidad, Master, vúmetro estéreo fino, Panic y Audio/MIDI.
// =====================================================================================
class TopBarComponent : public juce::Component, public juce::TooltipClient
{
public:
    TopBarComponent (PluginProcessor&, std::function<void()> showAudioSettings);
    ~TopBarComponent() override { if (dialog != nullptr) dialog->setLookAndFeel (nullptr); }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    juce::String getTooltip() override;

    // Guía de uso en la web: se abre al pulsar el "RK-61" de la marca.
    static inline const juce::String guideUrl { "https://firoh86.github.io/#/sonido/rk-61/guia" };

    std::function<void()> onFullScreen;   // pantalla completa (solo Standalone)
    std::function<void (bool)> onKeyboardToggle;   // desplegar / recoger el teclado en pantalla

    // Llamado por el editor a 30 Hz: nombre del preset y vúmetro.
    void refresh();
    void setFullScreenState (bool on) { fullButton.setToggleState (on, juce::dontSendNotification); }   // el botón Full queda encendido como Keys

private:
    void rebuildPresetList();
    void savePreset();
    void deletePreset();
    void showPresetMenu();       // botón "...": Rename / Export recipe (D-091)
    void renamePreset();
    void exportRecipe();
    void showDialog (std::unique_ptr<juce::AlertWindow> w, std::function<void (int, juce::AlertWindow&)> onResult);
    void loadPresetFromDisk();

    PluginProcessor& processor;
    std::function<void()> onAudioSettings;

    juce::TextButton prevButton { "<" }, nextButton { ">" };
    juce::ComboBox presetBox;
    juce::TextButton saveButton { "Save" }, deleteButton { "Delete" }, moreButton { "..." }, loadButton { "Load" }, initButton { "Init" };
    juce::TextButton panicButton { "Panic" }, audioButton { "Audio / MIDI" }, fullButton { "Full" }, keysButton { "Keys" };
    StealthCombo velocityCurve;
    StealthKnob master;

    juce::String shownName;
    int shownIndex = -2, shownBankSize = -1;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<juce::AlertWindow> dialog;   // Guardar / Borrar dentro de la aplicación (D-060)
    static constexpr int maxNameLength = 24;     // nombres de preset: caben en el visor y en el menú

    float meterL = -100.0f, meterR = -100.0f;
    juce::Rectangle<int> meterArea, brandArea, velLabelArea;
    bool brandHover = false;
};
}
