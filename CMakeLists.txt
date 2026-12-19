# =====================================================================================
#  Rubikeys RK-61 — sintetizador standalone + VST3 (C++20 / JUCE)
#
#  Compilar en Windows (VS Code): abrir la carpeta, elegir el preset
#  "Windows x64 (MSVC + Ninja)" y pulsar Build. Ver documentacion/GUIA_COMPILACION.md.
#
#  JUCE se descarga automáticamente la primera vez (necesita Git e Internet).
#  Para usar una copia local:  -DFETCHCONTENT_SOURCE_DIR_JUCE=C:/ruta/a/JUCE
# =====================================================================================
cmake_minimum_required(VERSION 3.22)

project(RubikeysRK61 VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(RK61_BUILD_TOOLS "Compilar las herramientas de prueba (rk61_render)" ON)

# --- JUCE (versión fijada: cambiarla es una decisión documentada) ---------------------
include(FetchContent)
set(FETCHCONTENT_QUIET OFF)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        9.0.7
    GIT_SHALLOW    TRUE
    GIT_PROGRESS   TRUE)
FetchContent_MakeAvailable(JUCE)

# --- Código compartido por el plugin y las herramientas -------------------------------
set(RK61_CORE_SOURCES
    Source/PluginProcessor.cpp
    Source/Parameters/ParameterLayout.cpp
    Source/Presets/PresetManager.cpp
    Source/Presets/RecipeExport.cpp
    Source/SynthEngine/Partial.cpp
    Source/SynthEngine/SynthVoice.cpp
    Source/SynthEngine/VoiceManager.cpp)

set(RK61_COMMON_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

function(rk61_apply_compiler_options target)
    if(MSVC)
        # /utf-8: el código tiene comentarios en español. /Zc:__cplusplus: valor real de C++.
        target_compile_options(${target} PRIVATE /utf-8 /Zc:__cplusplus /permissive-)
    endif()
endfunction()

# --- Plugin: Standalone + VST3 --------------------------------------------------------
#  Los códigos de fabricante y plugin son PERMANENTES (D-017): si cambian, los DAW
#  tratan el plugin como otro distinto y se pierden las sesiones guardadas.
juce_add_plugin(RK61
    COMPANY_NAME                 "Rubikeys"
    COMPANY_WEBSITE              ""
    PRODUCT_NAME                 "RK-61"
    VERSION                      ${PROJECT_VERSION}
    BUNDLE_ID                    com.rubikeys.rk61
    PLUGIN_MANUFACTURER_CODE     Rbky
    PLUGIN_CODE                  Rk61
    FORMATS                      Standalone VST3
    IS_SYNTH                     TRUE
    NEEDS_MIDI_INPUT             TRUE
    NEEDS_MIDI_OUTPUT            FALSE
    IS_MIDI_EFFECT               FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS  FALSE
    COPY_PLUGIN_AFTER_BUILD      FALSE
    # Icono del programa (D-092): lo genera Tools/Icon/draw_icon.py. El de 32 px está dibujado píxel a píxel.
    ICON_BIG                     "${CMAKE_CURRENT_SOURCE_DIR}/Resources/Icons/rk61_icon_256.png"
    ICON_SMALL                   "${CMAKE_CURRENT_SOURCE_DIR}/Resources/Icons/rk61_icon_32.png"
    VST3_CATEGORIES              Instrument Synth)

set(RK61_UI_SOURCES
    Source/PluginEditor.cpp
    Source/UI/StealthLookAndFeel.cpp
    Source/UI/StealthControls.cpp
    Source/UI/TopBarComponent.cpp
    Source/UI/KeyboardPanelComponent.cpp
    Source/UI/PartialSelectorComponent.cpp
    Source/UI/PartialEditorComponent.cpp
    Source/UI/ModMatrixComponent.cpp
    Source/UI/MasterFxComponent.cpp
    Source/UI/StatusBarComponent.cpp
    Source/UI/Visualizers.cpp)

target_sources(RK61 PRIVATE ${RK61_CORE_SOURCES} ${RK61_UI_SOURCES})

# Recursos incrustados (logo de Rubikeys, UI-03): BinaryData::rubikeys_logo_png
juce_add_binary_data(RK61Assets SOURCES Resources/rubikeys_logo.png)

# Banco de fábrica (D-057): la librería de Presets/Libreria va dentro del plugin, de solo lectura.
# Al regenerarla con `rk61_render --make-library`, la siguiente compilación la vuelve a incrustar.
file(GLOB_RECURSE RK61_FACTORY_PRESETS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Presets/Libreria/*.zpreset")
juce_add_binary_data(RK61Factory HEADER_NAME FactoryPresets.h NAMESPACE FactoryPresets SOURCES ${RK61_FACTORY_PRESETS})
target_include_directories(RK61 PRIVATE Source)
target_compile_definitions(RK61 PUBLIC ${RK61_COMMON_DEFINITIONS} JUCE_VST3_CAN_REPLACE_VST2=0 RK61_HEADLESS=0)

# ASIO en Windows (D-022): JUCE 9 incluye las cabeceras del ASIO SDK de Steinberg (GPLv3).
# Permite usar el driver ASIO de la interfaz (p. ej. Behringer UMC202HD) con baja latencia.
if(WIN32)
    target_compile_definitions(RK61 PUBLIC JUCE_ASIO=1)
endif()
target_link_libraries(RK61
    PRIVATE
        RK61Assets
        RK61Factory
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
rk61_apply_compiler_options(RK61)

# --- Herramienta: render offline y pruebas automáticas --------------------------------
if(RK61_BUILD_TOOLS)
    juce_add_console_app(rk61_render PRODUCT_NAME "rk61_render")
    target_sources(rk61_render PRIVATE Tools/OfflineRender/Main.cpp ${RK61_CORE_SOURCES})
    target_include_directories(rk61_render PRIVATE Source)
    target_compile_definitions(rk61_render PRIVATE ${RK61_COMMON_DEFINITIONS} RK61_HEADLESS=1)
    target_link_libraries(rk61_render
        PRIVATE
            RK61Factory
            juce::juce_audio_processors
            juce::juce_audio_formats
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    rk61_apply_compiler_options(rk61_render)
endif()
