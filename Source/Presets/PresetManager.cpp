#include "PresetManager.h"
#include "RecipeExport.h"
#include "RecipeTable.h"
#include "../Parameters/ParameterIDs.h"

#include <FactoryPresets.h>

namespace rk61
{
PresetManager::PresetManager (juce::AudioProcessorValueTreeState& state)
    : apvts (state)
{
    rescan();
}

juce::File PresetManager::getUserPresetFolder()
{
    // En la carpeta de datos de aplicación (Windows: %APPDATA%\Rubikeys\RK-61\Presets), no en Documentos:
    // Windows protege Documentos ("Acceso controlado a carpetas") y no deja escribir a programas nuevos
    // como el RK-61, sin avisar (D-060). La aplicación no la necesita ver: se guarda y borra desde dentro.
    auto folder = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                      .getChildFile ("Rubikeys").getChildFile ("RK-61").getChildFile ("Presets");

    if (! folder.isDirectory())
        folder.createDirectory();

    return folder;
}

std::unique_ptr<juce::XmlElement> PresetManager::createStateXml() const
{
    auto root = std::make_unique<juce::XmlElement> (rootTag);
    root->setAttribute ("formatVersion", presetFormatVersion);
    root->setAttribute ("product", "RK-61");
    root->setAttribute ("name", currentName);
    if (currentIndex >= 0 && currentIndex < bank.size())
        root->setAttribute ("category", bank[currentIndex].category);

    if (auto params = apvts.copyState().createXml())
        root->addChildElement (params.release());

    return root;
}

bool PresetManager::applyStateXml (const juce::XmlElement& xml)
{
    if (! xml.hasTagName (rootTag))
        return false;

    const int version = xml.getIntAttribute ("formatVersion", 0);
    if (version <= 0 || version > presetFormatVersion)
        return false;   // preset de una versión futura: no se carga a ciegas

    // Aquí irán las migraciones cuando presetFormatVersion suba (version < actual).

    auto* params = xml.getChildByName (apvts.state.getType());
    if (params == nullptr)
        return false;

    auto tree = juce::ValueTree::fromXml (*params);

    // Un preset antiguo puede no incluir parámetros añadidos después: se completan
    // con su valor por defecto para que no hereden el valor del preset anterior.
    for (auto* p : apvts.processor.getParameters())
    {
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            const auto id = ranged->getParameterID();

            if (! tree.getChildWithProperty ("id", id).isValid())
            {
                juce::ValueTree child ("PARAM");
                child.setProperty ("id", id, nullptr);
                child.setProperty ("value", ranged->convertFrom0to1 (ranged->getDefaultValue()), nullptr);
                tree.appendChild (child, nullptr);
            }
        }
    }

    apvts.replaceState (tree);

    currentName = xml.getStringAttribute ("name", "Sin nombre");

    // Estado del DAW: volver a señalar el preset en el banco (mismo nombre y categoría).
    currentIndex = -1;
    const auto category = xml.getStringAttribute ("category");
    for (int i = 0; i < bank.size() && category.isNotEmpty(); ++i)
        if (bank[i].name == currentName && bank[i].category == category)
            currentIndex = i;
    return true;
}

bool PresetManager::savePreset (const juce::File& file)
{
    const auto target = file.withFileExtension (fileExtension);
    const auto previousName = currentName;
    const int previousIndex = currentIndex;
    currentName = target.getFileNameWithoutExtension();
    currentIndex = -1;   // lo guardado es un preset del usuario, aunque partiera de uno de fábrica

    if (auto xml = createStateXml(); xml != nullptr && xml->writeTo (target))
    {
        currentFile = target;
        rescan();   // el preset nuevo aparece en el banco (si está en la carpeta del usuario)
        return true;
    }

    currentName = previousName;
    currentIndex = previousIndex;
    return false;
}

bool PresetManager::loadXml (const juce::XmlElement& xml, const juce::String& name, int bankIndex)
{
    if (! applyStateXml (xml))
        return false;
    currentName = name;
    currentIndex = bankIndex;
    return true;
}

bool PresetManager::loadPreset (const juce::File& file)
{
    if (auto xml = juce::XmlDocument::parse (file))
    {
        int index = -1;
        for (int i = 0; i < bank.size(); ++i)
            if (! bank[i].factory && bank[i].file == file)
                index = i;

        if (loadXml (*xml, file.getFileNameWithoutExtension(), index))
        {
            currentFile = file;
            return true;
        }
    }

    return false;
}

int PresetManager::categoryRank (const juce::String& category)
{
    static const char* order[] = { "Piano", "E.Piano", "Organ", "Keys", "Pad", "Strings", "Brass", "Hits",
                                   "Poly", "Lead", "Pluck", "Bass", "Mallet" };
    for (int i = 0; i < (int) std::size (order); ++i)
        if (category == order[i])
            return i;
    return (int) std::size (order);
}

void PresetManager::rescan()
{
    // Recordar qué preset está cargado para volver a encontrarlo en el banco nuevo.
    Entry current;
    if (currentIndex >= 0 && currentIndex < bank.size())
        current = bank[currentIndex];

    bank.clearQuick();

    juce::Array<Entry> factory;
    for (int i = 0; i < FactoryPresets::namedResourceListSize; ++i)
    {
        int size = 0;
        const char* data = FactoryPresets::getNamedResource (FactoryPresets::namedResourceList[i], size);
        if (data == nullptr || size <= 0)
            continue;
        if (auto xml = juce::XmlDocument::parse (juce::String::fromUTF8 (data, size)); xml != nullptr && xml->hasTagName (rootTag))
        {
            Entry e;
            e.factory = true;
            e.resource = i;
            e.name = xml->getStringAttribute ("name", FactoryPresets::originalFilenames[i]);
            e.category = xml->getStringAttribute ("category", "Other");
            factory.add (e);
        }
    }
    std::sort (factory.begin(), factory.end(), [] (const Entry& a, const Entry& b)
    {
        const int ra = categoryRank (a.category), rb = categoryRank (b.category);
        if (ra != rb) return ra < rb;
        if (a.category != b.category) return a.category.compareNatural (b.category) < 0;
        return a.name.compareNatural (b.name) < 0;
    });
    bank.addArray (factory);

    auto files = getUserPresetFolder().findChildFiles (juce::File::findFiles, true, juce::String ("*") + fileExtension);
    files.sort();
    for (auto& f : files)
    {
        Entry e;
        e.category = userCategory;
        e.name = f.getFileNameWithoutExtension();
        e.file = f;
        bank.add (e);
    }

    currentIndex = -1;
    for (int i = 0; i < bank.size(); ++i)
    {
        const auto& e = bank.getReference (i);
        if (current.factory ? (e.factory && e.category == current.category && e.name == current.name)
                            : (! e.factory && e.file == currentFile && currentFile != juce::File()))
            currentIndex = i;
    }
}

bool PresetManager::loadEntry (int index)
{
    if (index < 0 || index >= bank.size())
        return false;

    const auto e = bank[index];
    if (e.factory)
    {
        int size = 0;
        const char* data = FactoryPresets::getNamedResource (FactoryPresets::namedResourceList[e.resource], size);
        if (data == nullptr)
            return false;
        if (auto xml = juce::XmlDocument::parse (juce::String::fromUTF8 (data, size)))
        {
            if (loadXml (*xml, e.name, index))
            {
                currentFile = juce::File();   // de fábrica: no hay archivo que sobrescribir
                return true;
            }
        }
        return false;
    }

    if (auto xml = juce::XmlDocument::parse (e.file))
    {
        if (loadXml (*xml, e.name, index))
        {
            currentFile = e.file;
            return true;
        }
    }
    return false;
}

juce::File PresetManager::getBrowseFolder() const
{
    return currentFile.existsAsFile() ? currentFile.getParentDirectory() : getUserPresetFolder();
}

juce::File PresetManager::userFileFor (const juce::String& name) const
{
    return getUserPresetFolder().getChildFile (juce::File::createLegalFileName (name.trim()) + fileExtension);
}

int PresetManager::getUserPresetCount() const
{
    int n = 0;
    for (const auto& e : bank)
        if (! e.factory)
            ++n;
    return n;
}

bool PresetManager::saveUserPreset (const juce::String& name)
{
    if (juce::File::createLegalFileName (name.trim()).isEmpty())
        return false;
    if (! userFileFor (name).existsAsFile() && isUserFull())   // sustituir uno propio sí se puede
        return false;
    return savePreset (userFileFor (name));
}

bool PresetManager::deleteCurrentUserPreset()
{
    if (! isCurrentUser())
        return false;
    const auto file = bank[currentIndex].file;
    if (! file.moveToTrash() && ! file.deleteFile())
        return false;
    currentIndex = -1;
    currentFile = juce::File();
    rescan();
    return true;
}

PresetManager::RenameResult PresetManager::renameCurrentUserPreset (const juce::String& newName)
{
    if (! isCurrentUser())
        return RenameResult::notUser;   // los de fábrica no se tocan

    const auto legal = juce::File::createLegalFileName (newName.trim());
    if (legal.isEmpty())
        return RenameResult::invalidName;

    const auto oldFile = bank[currentIndex].file;
    const auto newFile = oldFile.getSiblingFile (legal + fileExtension);
    if (newFile.getFullPathName() == oldFile.getFullPathName())
        return RenameResult::ok;   // mismo nombre: nada que hacer

    // En Windows File compara sin distinguir mayúsculas: cambiar solo mayúsculas ("pad" -> "Pad") se permite.
    if (newFile.existsAsFile() && newFile != oldFile)
        return RenameResult::nameTaken;

    auto xml = juce::XmlDocument::parse (oldFile);
    if (! oldFile.moveFileTo (newFile))
        return RenameResult::failed;

    // El nombre del archivo es el que manda al cargar; el atributo se actualiza para que no quede el viejo dentro.
    if (xml != nullptr && xml->hasTagName (rootTag))
    {
        xml->setAttribute ("name", legal);
        xml->writeTo (newFile);
    }

    currentName = legal;
    currentFile = newFile;
    rescan();   // vuelve a encontrar el preset por su archivo nuevo
    return RenameResult::ok;
}

bool PresetManager::exportRecipe (const juce::File& chosenFile, juce::String& error)
{
    const auto jsonFile = chosenFile.withFileExtension (".json");
    const auto presetFile = chosenFile.withFileExtension (fileExtension);
    const auto name = jsonFile.getFileNameWithoutExtension();

    // La tabla de RubiConversor tiene que describir exactamente los parámetros del plugin.
    int missing = 0;
    for (const auto& p : recipe::params)
        if (apvts.getRawParameterValue (p.id) == nullptr)
            ++missing;
    int ranged = 0;
    for (auto* p : apvts.processor.getParameters())
        if (dynamic_cast<juce::RangedAudioParameter*> (p) != nullptr)
            ++ranged;
    if (missing > 0 || ranged != recipe::numParams || recipe::formatVersion != presetFormatVersion)
    {
        error = "The recipe table is out of date (RecipeTable.h): regenerate it with "
                "rk61_preset.py cpp-table and rebuild.";
        jassertfalse;
        return false;
    }

    // Categoría: la del banco de fábrica; los presets propios y los sonidos sin guardar van sin categoría.
    juce::String category;
    if (currentIndex >= 0 && currentIndex < bank.size() && bank[currentIndex].factory)
        category = bank[currentIndex].category;

    const auto text = recipe::toJson (name.toStdString(), category.toStdString(), [this] (const char* id)
    {
        return apvts.getRawParameterValue (id)->load();
    });

    if (! jsonFile.replaceWithText (juce::String::fromUTF8 (text.c_str(), (int) text.size()), false, false, "\n"))
    {
        error = "Could not write:\n" + jsonFile.getFullPathName();
        return false;
    }

    auto xml = createStateXml();
    if (xml == nullptr)
    {
        error = "Could not create the preset.";
        return false;
    }
    xml->setAttribute ("name", name);
    if (category.isNotEmpty())
        xml->setAttribute ("category", category);
    else
        xml->removeAttribute ("category");
    if (! xml->writeTo (presetFile))
    {
        error = "Could not write:\n" + presetFile.getFullPathName();
        return false;
    }
    return true;
}

bool PresetManager::loadFirstOfCategory (const juce::String& category)
{
    for (int i = 0; i < bank.size(); ++i)
        if (bank[i].factory && bank[i].category == category)
            return loadEntry (i);
    return false;
}

bool PresetManager::loadAdjacent (int delta)
{
    if (bank.isEmpty())
        return false;

    const int n = bank.size();
    const int index = currentIndex < 0 ? (delta > 0 ? 0 : n - 1) : (((currentIndex + delta) % n) + n) % n;
    return loadEntry (index);
}

void PresetManager::initPreset()
{
    for (auto* p : apvts.processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
            ranged->setValueNotifyingHost (ranged->getDefaultValue());

    currentName = "Init";
    currentFile = juce::File();
    currentIndex = -1;
}
}
