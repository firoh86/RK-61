#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace rk61
{
// =====================================================================================
//  PresetManager — guardar y cargar presets (.zpreset) y el estado del DAW.
//
//  Formato: XML con raíz <RK61Preset formatVersion="N" name="..." product="RK-61">
//  que contiene el árbol de parámetros del APVTS. El DAW guarda exactamente lo mismo,
//  así que un preset y una sesión se leen con el mismo código.
//
//  Hilos: todas las funciones se llaman desde el hilo de mensajes (UI) o desde
//  get/setStateInformation. Nunca desde processBlock.
// =====================================================================================
class PresetManager
{
public:
    static constexpr const char* fileExtension = ".zpreset";
    static constexpr const char* rootTag = "RK61Preset";

    explicit PresetManager (juce::AudioProcessorValueTreeState& state);

    // Carpeta de presets del usuario: %APPDATA%\Rubikeys\RK-61\Presets (se crea si no existe).
    static juce::File getUserPresetFolder();

    std::unique_ptr<juce::XmlElement> createStateXml() const;
    bool applyStateXml (const juce::XmlElement& xml);

    bool savePreset (const juce::File& file);
    bool loadPreset (const juce::File& file);
    void initPreset();                         // todos los parámetros a su valor por defecto

    juce::String getCurrentPresetName() const  { return currentName; }
    juce::File   getCurrentFile() const        { return currentFile; }

    // ---- Banco de presets (D-057) ----
    // Fábrica: la librería va incrustada en el plugin, de solo lectura y por categorías.
    // Usuario: los .zpreset de la carpeta del usuario (y sus subcarpetas).
    struct Entry
    {
        juce::String category, name;
        bool factory = false;
        int resource = -1;     // índice en FactoryPresets (fábrica)
        juce::File file;       // archivo (usuario)
    };
    static constexpr const char* userCategory = "User";
    static constexpr int maxUserPresets = 30;             // tope de presets propios (D-075)

    void rescan();                                        // vuelve a leer el banco (tras guardar, por ejemplo)
    const juce::Array<Entry>& getBank() const   { return bank; }
    int  getCurrentIndex() const                { return currentIndex; }   // -1 = no está en el banco
    bool loadEntry (int index);
    bool loadAdjacent (int delta);                        // -1 = anterior, +1 = siguiente (circular, en el orden del banco)
    bool loadFirstOfCategory (const juce::String& category);   // primer preset de fábrica de esa categoría
    bool isCurrentFactory() const               { return currentIndex >= 0 && bank[currentIndex].factory; }
    bool isCurrentUser() const                  { return currentIndex >= 0 && ! bank[currentIndex].factory; }

    // Presets del usuario dentro de la aplicación (D-060): guardar por nombre en su carpeta y borrar
    // solo los suyos (a la papelera, se pueden recuperar). Los de fábrica no se tocan nunca.
    juce::File userFileFor (const juce::String& name) const;
    int  getUserPresetCount() const;                       // presets propios en el banco
    bool isUserFull() const                     { return getUserPresetCount() >= maxUserPresets; }
    bool saveUserPreset (const juce::String& name);        // false si es nuevo y USER está lleno
    bool deleteCurrentUserPreset();

    // Renombrar el preset propio cargado (D-091): cambia el nombre del archivo y su atributo "name".
    // No guarda los mandos actuales: el preset queda como estaba guardado. Sigue en su carpeta.
    enum class RenameResult { ok, notUser, invalidName, nameTaken, failed };
    RenameResult renameCurrentUserPreset (const juce::String& newName);

    // Exportar la receta de lo que suena ahora (D-091), aunque no esté guardado: escribe <nombre>.json
    // (el JSON legible de RubiConversor) y, al lado, <nombre>.zpreset. El nombre sale del archivo elegido.
    bool exportRecipe (const juce::File& chosenFile, juce::String& error);

    // Carpeta para Save/Load: la del preset de usuario actual, o la carpeta del usuario.
    juce::File getBrowseFolder() const;

    // Orden fijo de las categorías de fábrica (las desconocidas van después, por orden alfabético).
    static int categoryRank (const juce::String& category);

private:
    juce::AudioProcessorValueTreeState& apvts;
    juce::String currentName { "Init" };
    juce::File currentFile;
    juce::Array<Entry> bank;
    int currentIndex = -1;

    bool loadXml (const juce::XmlElement& xml, const juce::String& name, int bankIndex);
};
}
