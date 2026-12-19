#include "TopBarComponent.h"
#include "ThemeColors.h"

#include <BinaryData.h>

namespace rk61
{
TopBarComponent::TopBarComponent (PluginProcessor& p, std::function<void()> showAudioSettings)
    : processor (p), onAudioSettings (std::move (showAudioSettings)),
      velocityCurve (*p.getState().getParameter (ParamIDs::velCurve)),
      master (*p.getState().getParameter (ParamIDs::masterGain), "Master", StealthKnob::Size::Inline)
{
    auto& presets = processor.getPresetManager();

    prevButton.onClick  = [this, &presets] { presets.loadAdjacent (-1); refresh(); };
    nextButton.onClick  = [this, &presets] { presets.loadAdjacent (+1); refresh(); };
    saveButton.onClick  = [this] { savePreset(); };
    deleteButton.onClick = [this] { deletePreset(); };
    moreButton.onClick  = [this] { showPresetMenu(); };
    moreButton.setTooltip ("Rename the preset / export its recipe");
    loadButton.onClick  = [this] { loadPresetFromDisk(); };
    initButton.onClick  = [this, &presets] { presets.initPreset(); refresh(); };
    panicButton.onClick = [this] { processor.requestPanic(); };
    audioButton.onClick = [this] { if (onAudioSettings) onAudioSettings(); };
    fullButton.onClick  = [this] { if (onFullScreen) onFullScreen(); };
    keysButton.setClickingTogglesState (true);
    keysButton.setToggleState (processor.isKeyboardVisible(), juce::dontSendNotification);
    keysButton.onClick  = [this] { if (onKeyboardToggle) onKeyboardToggle (keysButton.getToggleState()); };
    keysButton.setTooltip ("Show / hide the on-screen keyboard");
    fullButton.setTooltip ("Full screen (F11, Esc to exit)");

    presetBox.setTextWhenNothingSelected ("Init");
    presetBox.getProperties().set ("lcd", true);   // visor tipo LCD (D-044)
    // Texto negro sobre el cian: el ComboBox reaplica este color a su etiqueta (si no, saldría el blanco general).
    presetBox.setColour (juce::ComboBox::textColourId, Theme::lcdText);
    presetBox.onChange = [this, &presets]
    {
        const int index = presetBox.getSelectedId() - 1;
        if (index >= 0 && index < presets.getBank().size() && index != presets.getCurrentIndex())
        {
            presets.loadEntry (index);
            refresh();
        }
    };

    audioButton.setVisible (juce::JUCEApplicationBase::isStandaloneApp());
    fullButton.setVisible (juce::JUCEApplicationBase::isStandaloneApp());

    for (auto* c : std::initializer_list<juce::Component*> { &prevButton, &nextButton, &presetBox, &saveButton, &deleteButton, &moreButton, &loadButton,
                                                            &initButton, &panicButton, &audioButton, &fullButton, &keysButton, &velocityCurve, &master })
        addChildComponent (c);
    for (auto* c : std::initializer_list<juce::Component*> { &prevButton, &nextButton, &presetBox, &saveButton, &deleteButton, &moreButton, &loadButton,
                                                            &initButton, &panicButton, &keysButton, &velocityCurve, &master })
        c->setVisible (true);

    rebuildPresetList();
}

void TopBarComponent::rebuildPresetList()
{
    // Menú del banco (D-057): FÁBRICA con un submenú por categoría y, debajo, USUARIO.
    auto& presets = processor.getPresetManager();
    const auto& bank = presets.getBank();

    presetBox.clear (juce::dontSendNotification);
    auto* root = presetBox.getRootMenu();
    root->addSectionHeader ("FACTORY");

    int i = 0;
    while (i < bank.size() && bank[i].factory)
    {
        const auto category = bank[i].category;
        juce::PopupMenu sub;
        int number = 0;   // posición dentro de la categoría: «01-Nombre» (D-086)
        for (; i < bank.size() && bank[i].factory && bank[i].category == category; ++i)
            sub.addItem (i + 1, juce::String (++number).paddedLeft ('0', 2) + "-" + bank[i].name, true, i == presets.getCurrentIndex());
        root->addSubMenu (category, sub, true, nullptr, presets.getCurrentIndex() >= 0 && bank[presets.getCurrentIndex()].factory
                                                             && bank[presets.getCurrentIndex()].category == category);
    }

    root->addSeparator();
    root->addSectionHeader ("USER  " + juce::String (presets.getUserPresetCount()) + "/" + juce::String (PresetManager::maxUserPresets));
    if (i >= bank.size())
        root->addItem (100000, "(Save a preset to see it here)", false);
    for (; i < bank.size(); ++i)
        root->addItem (i + 1, bank[i].name);

    if (presets.getCurrentIndex() >= 0)
    {
        // El visor muestra «Categoría · 01-Nombre» (D-090); el menú conserva solo «01-Nombre» dentro de su categoría.
        const int cur = presets.getCurrentIndex();
        int number = 0;
        for (int k = 0; k <= cur; ++k)
            if (bank[k].factory && bank[k].category == bank[cur].category)
                ++number;
        const auto label = bank[cur].factory ? juce::String (number).paddedLeft ('0', 2) + "-" + bank[cur].name : bank[cur].name;
        presetBox.setSelectedId (cur + 1, juce::dontSendNotification);
        presetBox.setText (bank[cur].category + " " + juce::String::charToString ((juce::juce_wchar) 0x00b7) + " " + label, juce::dontSendNotification);
    }
    else
        presetBox.setText (presets.getCurrentPresetName(), juce::dontSendNotification);

    shownName = presets.getCurrentPresetName();
    shownIndex = presets.getCurrentIndex();
    deleteButton.setEnabled (presets.isCurrentUser());   // solo se borran los presets propios
    shownBankSize = bank.size();
}

void TopBarComponent::refresh()
{
    auto& presets = processor.getPresetManager();
    if (presets.getCurrentPresetName() != shownName || presets.getCurrentIndex() != shownIndex
        || presets.getBank().size() != shownBankSize)
        rebuildPresetList();

    // Vúmetro: caída de ~24 dB/s
    auto& meter = processor.getOutputMeter();
    meterL = juce::jmax (dsp::LoudnessMeter::gainToDb (meter.takePeakLeft()), meterL - 0.8f);
    meterR = juce::jmax (dsp::LoudnessMeter::gainToDb (meter.takePeakRight()), meterR - 0.8f);
    repaint (meterArea);
}

void TopBarComponent::showDialog (std::unique_ptr<juce::AlertWindow> w, std::function<void (int, juce::AlertWindow&)> onResult)
{
    // La ventana es de este componente (no se borra sola): si se cierra el editor con ella abierta, se va con él.
    dialog = std::move (w);
    dialog->setLookAndFeel (&getLookAndFeel());
    juce::Component::SafePointer<TopBarComponent> safe (this);
    dialog->enterModalState (true, juce::ModalCallbackFunction::create ([safe, onResult] (int result)
    {
        if (safe == nullptr || safe->dialog == nullptr)
            return;
        onResult (result, *safe->dialog);
        juce::MessageManager::callAsync ([safe]
        {
            if (safe != nullptr && safe->dialog != nullptr && ! safe->dialog->isCurrentlyModal())
                safe->dialog.reset();
        });
    }), false);
}

void TopBarComponent::savePreset()
{
    // Guardar dentro de la aplicación (D-060): solo se pide el nombre; va a la sección USER.
    auto& presets = processor.getPresetManager();
    juce::String suggested = presets.getCurrentPresetName();
    if (presets.isCurrentFactory() || suggested == "Init")
        suggested << " (mine)";

    auto w = std::make_unique<juce::AlertWindow> ("Save preset", "Name of your preset (it goes to USER):", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", suggested.substring (0, maxNameLength));
    // Nombre corto: así cabe en el visor y en el menú sin descolocar nada.
    if (auto* editor = w->getTextEditor ("name"))
        editor->setInputRestrictions (maxNameLength);
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    showDialog (std::move (w), [this] (int result, juce::AlertWindow& win)
    {
        if (result != 1)
            return;
        const auto name = win.getTextEditorContents ("name").trim();
        auto& pm = processor.getPresetManager();
        if (juce::File::createLegalFileName (name).isEmpty())
            return;

        if (! pm.userFileFor (name).existsAsFile() && pm.isUserFull())
        {
            juce::MessageManager::callAsync ([]
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "RK-61",
                    "USER is full (" + juce::String (PresetManager::maxUserPresets) + " presets). Delete one first, or save over an existing name.");
            });
            return;
        }

        auto doSave = [this, name]
        {
            if (processor.getPresetManager().saveUserPreset (name))
                rebuildPresetList();
            else
            {
                const auto folder = processor.getPresetManager().userFileFor (name).getParentDirectory();
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "RK-61",
                    "Could not save the preset in:\n" + folder.getFullPathName()
                    + (folder.isDirectory() ? (folder.hasWriteAccess() ? juce::String() : juce::String ("\n(No write permission)"))
                                            : juce::String ("\n(The folder could not be created)")));
            }
        };

        if (! pm.userFileFor (name).existsAsFile())
        {
            doSave();
            return;
        }
        // Ya existe uno propio con ese nombre: confirmar antes de sustituirlo.
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<TopBarComponent> (this), name, doSave]
        {
            if (safe == nullptr)
                return;
            auto c = std::make_unique<juce::AlertWindow> ("Replace preset", "\"" + name + "\" already exists in USER. Replace it?", juce::MessageBoxIconType::NoIcon);
            c->addButton ("Replace", 1, juce::KeyPress (juce::KeyPress::returnKey));
            c->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            safe->showDialog (std::move (c), [doSave] (int r, juce::AlertWindow&) { if (r == 1) doSave(); });
        });
    });
}

void TopBarComponent::deletePreset()
{
    auto& presets = processor.getPresetManager();
    if (! presets.isCurrentUser())
        return;   // los de fábrica no se borran

    const auto name = presets.getCurrentPresetName();
    auto w = std::make_unique<juce::AlertWindow> ("Delete preset", "Delete \"" + name + "\" from USER?\nIt goes to the recycle bin.", juce::MessageBoxIconType::NoIcon);
    w->addButton ("Delete", 1);
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    showDialog (std::move (w), [this] (int result, juce::AlertWindow&)
    {
        if (result == 1 && processor.getPresetManager().deleteCurrentUserPreset())
            rebuildPresetList();
    });
}

void TopBarComponent::showPresetMenu()
{
    auto& presets = processor.getPresetManager();
    juce::PopupMenu menu;
    menu.addItem (1, "Rename...", presets.isCurrentUser());   // solo los presets propios
    menu.addItem (2, "Export recipe (.json + .zpreset)...");
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&moreButton),
                        [safe = juce::Component::SafePointer<TopBarComponent> (this)] (int result)
                        {
                            if (safe == nullptr)
                                return;
                            if (result == 1)
                                safe->renamePreset();
                            else if (result == 2)
                                safe->exportRecipe();
                        });
}

void TopBarComponent::renamePreset()
{
    auto& presets = processor.getPresetManager();
    if (! presets.isCurrentUser())
        return;

    const auto oldName = presets.getCurrentPresetName();
    auto w = std::make_unique<juce::AlertWindow> ("Rename preset", "New name for \"" + oldName + "\":", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", oldName.substring (0, maxNameLength));
    if (auto* editor = w->getTextEditor ("name"))
        editor->setInputRestrictions (maxNameLength);
    w->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    showDialog (std::move (w), [this] (int result, juce::AlertWindow& win)
    {
        if (result != 1)
            return;
        const auto name = win.getTextEditorContents ("name").trim();
        using R = PresetManager::RenameResult;
        const auto r = processor.getPresetManager().renameCurrentUserPreset (name);
        if (r == R::ok)
        {
            rebuildPresetList();
            return;
        }
        if (r == R::invalidName || r == R::notUser)
            return;
        const auto message = r == R::nameTaken ? "\"" + juce::File::createLegalFileName (name) + "\" already exists in USER. Choose another name."
                                               : juce::String ("Could not rename the preset. Is the file open in another program?");
        juce::MessageManager::callAsync ([message]
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "RK-61", message);
        });
    });
}

void TopBarComponent::exportRecipe()
{
    // Exporta lo que suena ahora (aunque no esté guardado). Por defecto al Escritorio: Documentos puede estar
    // protegido por Windows ("Acceso controlado a carpetas", D-060).
    auto& presets = processor.getPresetManager();
    const auto suggested = juce::File::getSpecialLocation (juce::File::userDesktopDirectory)
                               .getChildFile (juce::File::createLegalFileName (presets.getCurrentPresetName()) + ".json");
    chooser = std::make_unique<juce::FileChooser> ("Export recipe", suggested, "*.json");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto file = fc.getResult();
                              if (file == juce::File())
                                  return;   // cancelado
                              juce::String error;
                              if (processor.getPresetManager().exportRecipe (file, error))
                                  juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "RK-61",
                                      "Exported:\n" + file.withFileExtension (".json").getFileName() + "\n"
                                      + file.withFileExtension (PresetManager::fileExtension).getFileName()
                                      + "\n\nin " + file.getParentDirectory().getFullPathName());
                              else
                                  juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "RK-61",
                                      error + "\n\nIf Windows is protecting that folder, try the Desktop or another folder.");
                          });
}

void TopBarComponent::loadPresetFromDisk()
{
    chooser = std::make_unique<juce::FileChooser> ("Load preset", processor.getPresetManager().getBrowseFolder(), "*.zpreset");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto file = fc.getResult();
                              if (! file.existsAsFile())
                                  return;
                              if (processor.getPresetManager().loadPreset (file))
                                  rebuildPresetList();
                              else
                                  juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "RK-61",
                                      juce::String ("Could not load preset:\n") + file.getFullPathName());
                          });
}

void TopBarComponent::paint (juce::Graphics& g)
{
    using namespace Theme;

    // Marca grabada en bajorrelieve (D-009): sombra arriba, brillo abajo, cuerpo tono sobre tono.
    auto drawEngraved = [&g, this] (const juce::String& text, const juce::Font& font, juce::Rectangle<int> area)
    {
        g.setFont (font);
        g.setColour (juce::Colours::black.withAlpha (0.65f));
        g.drawText (text, area.translated (0, -1), juce::Justification::centred);
        g.setColour (borderHighlight);
        g.drawText (text, area.translated (0, 1), juce::Justification::centred);
        g.setColour (brandHover ? brandEngraved.brighter (0.55f) : brandEngraved);   // al pasar el ratón la marca se aviva un poco: es un enlace
        g.drawText (text, area, juce::Justification::centred);
    };

    // El logo manuscrito de Rubikeys ya no va aquí: pasó al panel LFO (más sitio para el visor del preset).
    auto brand = brandArea;
    drawEngraved ("RK-61", sans (20.0f, true, 1.0f), brand);

    g.setFont (labelFont());
    g.setColour (textSecondary);
    g.drawText ("VEL", velLabelArea, juce::Justification::centredRight);

    // Vúmetro estéreo fino (-48 … 0 dBFS), rojo por encima de -1 dB
    auto m = meterArea.toFloat();
    for (int ch = 0; ch < 2; ++ch)
    {
        auto bar = m.removeFromLeft (5.0f);
        m.removeFromLeft (3.0f);
        g.setColour (bgSlot);
        g.fillRoundedRectangle (bar, 2.0f);
        const float levelDb = ch == 0 ? meterL : meterR;
        const float h = bar.getHeight() * juce::jlimit (0.0f, 1.0f, (levelDb + 48.0f) / 48.0f);
        g.setColour (levelDb > -1.0f ? chassis.brighter (0.3f) : accentPrimary.withMultipliedBrightness (0.85f));
        g.fillRoundedRectangle (bar.withTop (bar.getBottom() - h), 2.0f);
    }
}

void TopBarComponent::mouseMove (const juce::MouseEvent& e)
{
    const bool over = brandArea.contains (e.getPosition());
    if (over != brandHover)
    {
        brandHover = over;
        setMouseCursor (over ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint (brandArea);
    }
}

void TopBarComponent::mouseExit (const juce::MouseEvent&)
{
    if (brandHover)
    {
        brandHover = false;
        setMouseCursor (juce::MouseCursor::NormalCursor);
        repaint (brandArea);
    }
}

void TopBarComponent::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mouseWasClicked() || e.mods.isPopupMenu())
        return;
    if (brandArea.contains (e.getMouseDownPosition()) && brandArea.contains (e.getPosition()))
        juce::URL (guideUrl).launchInDefaultBrowser();
}

juce::String TopBarComponent::getTooltip()
{
    return brandArea.contains (getMouseXYRelative()) ? juce::String ("Open the RK-61 guide (web)") : juce::String();
}

void TopBarComponent::resized()
{
    auto r = getLocalBounds().reduced (0, 10);

    brandArea = r.removeFromLeft (96);   // solo "RK-61": el visor del preset gana el resto

    // Derecha (de derecha a izquierda)
    if (audioButton.isVisible())
    {
        audioButton.setBounds (r.removeFromRight (100));
        r.removeFromRight (8);
        fullButton.setBounds (r.removeFromRight (48));
        r.removeFromRight (8);
    }
    keysButton.setBounds (r.removeFromRight (46));
    r.removeFromRight (8);
    panicButton.setBounds (r.removeFromRight (64));
    r.removeFromRight (14);
    meterArea = r.removeFromRight (13).reduced (0, 1);
    r.removeFromRight (10);
    master.setBounds (r.removeFromRight (StealthKnob::widthFor (StealthKnob::Size::Inline)).withSizeKeepingCentre (
                          StealthKnob::widthFor (StealthKnob::Size::Inline), StealthKnob::heightFor (StealthKnob::Size::Inline)));
    r.removeFromRight (12);
    velocityCurve.setBounds (r.removeFromRight (82));
    r.removeFromRight (8);                      // aire entre la etiqueta VEL y su selector
    velLabelArea = r.removeFromRight (30);
    r.removeFromRight (6);

    // Centro: navegación de presets
    // El visor usa todo el hueco libre (D-089): antes el bloque se limitaba a 580 px y sobraba aire a los lados.
    auto centre = r.withSizeKeepingCentre (juce::jmax (juce::jmin (r.getWidth(), 580), r.getWidth() - 20), r.getHeight());
    prevButton.setBounds (centre.removeFromLeft (28));
    centre.removeFromLeft (4);
    nextButton.setBounds (centre.removeFromLeft (28));
    centre.removeFromLeft (8);
    initButton.setBounds (centre.removeFromRight (48));
    centre.removeFromRight (6);
    loadButton.setBounds (centre.removeFromRight (52));
    centre.removeFromRight (6);
    moreButton.setBounds (centre.removeFromRight (30));
    centre.removeFromRight (6);
    deleteButton.setBounds (centre.removeFromRight (58));
    centre.removeFromRight (6);
    saveButton.setBounds (centre.removeFromRight (52));
    centre.removeFromRight (8);
    presetBox.setBounds (centre);
}
}
