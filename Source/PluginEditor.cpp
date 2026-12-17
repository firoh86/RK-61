#include "PluginEditor.h"
#include "UI/ThemeColors.h"

#if JucePlugin_Build_Standalone
 #include <juce_audio_devices/juce_audio_devices.h>
 #include <juce_audio_utils/juce_audio_utils.h>
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

namespace rk61
{
// -------------------------------------------------------------------------------------
//  Contenido a tamaño base 1316 × 740 (16:9)
// -------------------------------------------------------------------------------------
PluginEditor::Content::Content (PluginEditor& editor)
    : topBar (editor.processor, [&editor] { editor.showAudioMidiSettings(); }),
      partialEditor (editor.processor),
      partialSelector (editor.processor, [this] (int index) { partialEditor.setPartial (index); }),
      modMatrix (editor.processor),
      perform (editor.processor),
      masterFx (editor.processor),
      statusBar (editor.processor),
      keyboard (editor.processor)
{
    topBar.onKeyboardToggle = [&editor] (bool shown) { editor.setKeyboardVisible (shown); };

    topBar.onFullScreen = [&editor] { editor.toggleFullScreen(); };

    for (auto* c : std::initializer_list<juce::Component*> { &topBar, &partialSelector, &partialEditor,
                                                            &modMatrix, &perform, &masterFx, &statusBar, &keyboard })
        addAndMakeVisible (c);
    keyboard.setVisible (editor.keyboardShown);
}

void PluginEditor::Content::paint (juce::Graphics& g)
{
    // Chasis carmesí con grano de grafito (D-044). Siempre se calcula con el teclado en pantalla
    // desplegado: sin él, la ventana es más baja y solo enseña la parte de arriba del mismo fondo,
    // así que el degradado no cambia al desplegar o recoger el teclado.
    const int fullHeight = Theme::baseHeight + KeyboardPanelComponent::height + Theme::gap;
    Theme::drawChassis (g, { 0, 0, getWidth(), fullHeight });

    // Ranura bajo la barra superior: sombra + brillo (bajorrelieve)
    const auto y = topBar.getBottom() + 4;
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.drawHorizontalLine (y, (float) Theme::margin, (float) (getWidth() - Theme::margin));
    g.setColour (Theme::chassis.withAlpha (0.25f));
    g.drawHorizontalLine (y + 1, (float) Theme::margin, (float) (getWidth() - Theme::margin));
}

void PluginEditor::Content::resized()
{
    using namespace Theme;
    auto r = getLocalBounds().reduced (margin);

    topBar.setBounds (r.removeFromTop (48));
    r.removeFromTop (gap);
    partialSelector.setBounds (r.removeFromTop (44));
    r.removeFromTop (gap);

    statusBar.setBounds (r.removeFromBottom (22));
    r.removeFromBottom (8);

    if (keyboard.isVisible())   // teclado en pantalla (desplegable) entre los módulos y la barra de estado
    {
        keyboard.setBounds (r.removeFromBottom (KeyboardPanelComponent::height));
        r.removeFromBottom (gap);
    }

    auto bottom = r.removeFromBottom (226);
    r.removeFromBottom (gap);
    partialEditor.setBounds (r);

    modMatrix.setBounds (bottom.removeFromLeft (404));
    bottom.removeFromLeft (gap);
    masterFx.setBounds (bottom.removeFromRight (420));
    bottom.removeFromRight (gap);
    perform.setBounds (bottom);
}

// -------------------------------------------------------------------------------------
//  Editor
// -------------------------------------------------------------------------------------
PluginEditor::PluginEditor (PluginProcessor& p)
    : AudioProcessorEditor (p), processor (p)
{
    setLookAndFeel (&lookAndFeel);   // lo heredan todos los componentes hijos y sus menús

    keyboardShown = processor.isKeyboardVisible();
    content = std::make_unique<Content> (*this);
    content->setBounds (0, 0, Theme::baseWidth, baseH());
    addAndMakeVisible (*content);

    // Escalado proporcional (D-005): 960 × 620 … 1600 × 1000 con la proporción del diseño.
    setResizable (true, true);
    applySizeLimits();
    setSize (Theme::baseWidth, baseH());

    setWantsKeyboardFocus (true);   // F11 / Esc: las teclas que no usa un mando suben hasta aquí

    startTimerHz (30);
}

PluginEditor::~PluginEditor()
{
    stopTimer();
    if (auto* rk = dynamic_cast<PluginProcessor*> (getAudioProcessor()))
        rk->getMidiMap().cancelLearn();   // un MIDI Learn pendiente no sobrevive al editor
    if (fullScreen)
        juce::Desktop::getInstance().setKioskModeComponent (nullptr);
    if (styledWindow != nullptr && &styledWindow->getLookAndFeel() == &lookAndFeel)
        styledWindow->setLookAndFeel (nullptr);
    content.reset();             // los hijos se destruyen antes que el LookAndFeel
    setLookAndFeel (nullptr);
}

// En la versión Standalone, el marco de la ventana (Options, – ×) usa también nuestro aspecto.
// En un DAW la ventana es del anfitrión y no se toca.
// Se hace en el primer tic del temporizador (no al añadirse a la ventana): con la ventana aún
// sin tamaño, cambiar su aspecto la encogía al mínimo.
void PluginEditor::parentHierarchyChanged()
{
}

void PluginEditor::styleStandaloneWindow()
{
   #if JucePlugin_Build_Standalone
    if (juce::JUCEApplicationBase::isStandaloneApp())
        if (auto* window = dynamic_cast<juce::DocumentWindow*> (getTopLevelComponent()))
            if (window != styledWindow && window->isShowing())
            {
                styledWindow = window;
                window->setLookAndFeel (&lookAndFeel);
                window->repaint();
                grabKeyboardFocus();   // el teclado del ordenador funciona desde el arranque
            }
   #endif
}

void PluginEditor::paint (juce::Graphics& g)
{
    // Lo que sobra alrededor del contenido (pantallas más anchas que 16:9): negro, como el marco de un monitor.
    g.fillAll (juce::Colours::black);
}

void PluginEditor::resized()
{
    layoutContent();
}

// Tamaño lógico del contenido y escala. En ventana, siempre 1316 × alto (16:9 con el teclado recogido).
// En pantalla completa el contenido se ensancha según la pantalla, hasta 16:9, y el resto (pantallas más
// anchas, p. ej. 21:9) se rellena de negro (paint); los módulos flexibles aprovechan el ancho extra.
void PluginEditor::layoutContent()
{
    if (content == nullptr || getWidth() <= 0 || getHeight() <= 0)
        return;

    const int h = baseH();
    int w = Theme::baseWidth;
    if (fullScreen)
    {
        const int wide = juce::roundToInt ((double) h * (double) getWidth() / (double) getHeight());
        w = juce::jlimit (Theme::baseWidth, juce::jmax (Theme::baseWidth, juce::roundToInt ((double) h * Theme::maxAspect)), wide);
    }
    if (content->getWidth() != w || content->getHeight() != h)
        content->setBounds (0, 0, w, h);

    const float scale = juce::jmin ((float) getWidth() / (float) w, (float) getHeight() / (float) h);
    const float offsetX = 0.5f * ((float) getWidth()  - scale * (float) w);
    const float offsetY = 0.5f * ((float) getHeight() - scale * (float) h);
    content->setTransform (juce::AffineTransform::scale (scale).translated (offsetX, offsetY));
}

void PluginEditor::timerCallback()
{
    if (styledWindow == nullptr)
        styleStandaloneWindow();

    content->topBar.refresh();
    content->statusBar.refresh();
    content->keyboard.refresh();
    content->partialEditor.refreshVisuals();
}

bool PluginEditor::keyPressed (const juce::KeyPress& key)
{
   #if JucePlugin_Build_Standalone
    if (juce::JUCEApplicationBase::isStandaloneApp())
    {
        if (key == juce::KeyPress (juce::KeyPress::F11Key)
            || key == juce::KeyPress (juce::KeyPress::returnKey, juce::ModifierKeys::altModifier, 0))
        {
            toggleFullScreen();
            return true;
        }
        if (fullScreen && key == juce::KeyPress (juce::KeyPress::escapeKey))
        {
            setFullScreen (false);
            return true;
        }
    }
   #else
    juce::ignoreUnused (key);
   #endif
    return false;
}

// Teclado del ordenador: solo con el teclado en pantalla desplegado.
bool PluginEditor::keyStateChanged (bool)
{
    return content != nullptr && content->keyboard.handleComputerKeys (keyboardShown);
}

void PluginEditor::focusLost (FocusChangeType)
{
    if (content != nullptr)
        content->keyboard.releaseComputerKeys();    // sin el foco no llegaría el "soltar": evita notas colgadas
}

void PluginEditor::toggleFullScreen()
{
    setFullScreen (! fullScreen);
}

// Solo en la ventana Standalone; en un DAW la ventana es del anfitrión.
void PluginEditor::setFullScreen (bool shouldBeFullScreen)
{
   #if JucePlugin_Build_Standalone
    if (! juce::JUCEApplicationBase::isStandaloneApp() || shouldBeFullScreen == fullScreen)
        return;

    auto* window = dynamic_cast<juce::DocumentWindow*> (getTopLevelComponent());
    if (window == nullptr)
        return;

    const int minW = 1070;
    const int minH = juce::roundToInt ((double) minW * baseH() / Theme::baseWidth);
    auto* limits = getConstrainer();

    if (shouldBeFullScreen)
    {
        windowedBounds = window->getBounds();
        // Sin tope de tamaño ni proporción fija: ocupa toda la pantalla y el contenido se centra (resized).
        setResizeLimits (minW, minH, 16384, 16384);
        if (limits != nullptr)
            limits->setFixedAspectRatio (0.0);
        juce::Desktop::getInstance().setKioskModeComponent (window, false);
        fullScreen = true;
    }
    else
    {
        juce::Desktop::getInstance().setKioskModeComponent (nullptr);
        fullScreen = false;
        applySizeLimits();
        if (! windowedBounds.isEmpty())
            window->setBounds (windowedBounds);
    }
    layoutContent();
    content->topBar.setFullScreenState (fullScreen);

    grabKeyboardFocus();
   #else
    juce::ignoreUnused (shouldBeFullScreen);
   #endif
}

// Límites de tamaño con la proporción actual (cambia al desplegar o recoger el teclado).
void PluginEditor::applySizeLimits()
{
    const double ratio = (double) baseH() / Theme::baseWidth;
    setResizeLimits (1070, juce::roundToInt (1070.0 * ratio), 1800, juce::roundToInt (1800.0 * ratio));
    if (auto* sizeLimits = getConstrainer())
        sizeLimits->setFixedAspectRatio (1.0 / ratio);
}

// Desplegar o recoger el teclado: la ventana crece o se encoge en vertical, con el mismo ancho.
void PluginEditor::setKeyboardVisible (bool shouldShow)
{
    if (shouldShow == keyboardShown)
        return;

    const int width = getWidth();
    keyboardShown = shouldShow;
    processor.setKeyboardVisible (shouldShow);
    if (! shouldShow)
        content->keyboard.releaseAllNotes();   // ratón y teclado del ordenador

    content->keyboard.setVisible (shouldShow);

    if (fullScreen)
    {
        layoutContent();                             // la ventana no cambia: solo se recoloca el contenido
    }
    else
    {
        applySizeLimits();
        setSize (width, juce::roundToInt ((double) width * baseH() / Theme::baseWidth));
    }
}

void PluginEditor::showAudioMidiSettings()
{
   #if JucePlugin_Build_Standalone
    if (auto* holder = juce::StandalonePluginHolder::getInstance())
        holder->showAudioSettingsDialog();
   #endif
}
}
