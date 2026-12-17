# Rubikeys RK-61

Sintetizador **standalone + VST3** para **Windows x64**, hecho en C++20 con **JUCE 9.0.7**. Todo es síntesis, sin muestras. Pensado para tocar en directo con un **Roland GO:KEYS 3**, y funciona con cualquier teclado MIDI.

- **4 parciales** por sonido, cada uno con uno de los **7 motores**: Analog, Piano, FM, E.Piano, String, Modal y Organ.
- Filtros LP24, LP12, HP, BP, Notch y Vowel; dos LFO, matriz de modulación, 2 macros y MIDI Learn.
- Efectos de master: Drive, Leslie, Chorus/Phaser/Flanger, Delay, Reverb y EQ, más un limitador de seguridad.
- **157 presets de fábrica** nivelados a −18 LUFS, teclado en pantalla y pantalla completa.

**Guía de uso (web):** https://firoh86.github.io/#/sonido/rk-61/guia

## Descarga
En la sección **Releases** del repositorio hay un instalador (`RK-61-…-setup.exe`) que instala el Standalone y el VST3 (en `C:\Program Files\Common Files\VST3\`).

> **Aviso de Windows:** el programa no está firmado digitalmente (es gratuito y de libre distribución), así que SmartScreen mostrará «Windows protegió su PC». Pulsa *Más información* y después *Ejecutar de todos modos*.

## Compilar (VS Code)
1. Instala Visual Studio Build Tools (MSVC), CMake, Ninja y Git.
2. Abre esta carpeta en VS Code (extensiones *C/C++* y *CMake Tools*).
3. Elige el preset **Windows x64 (MSVC + Ninja)** y pulsa **Build**. La primera vez descarga JUCE y tarda unos minutos.
4. Standalone: `build\windows-x64\RK61_artefacts\Release\Standalone\RK-61.exe`. VST3: `build\windows-x64\RK61_artefacts\Release\VST3\RK-61.vst3`.

Detalle paso a paso: [`documentacion/GUIA_COMPILACION.md`](documentacion/GUIA_COMPILACION.md).

## Carpetas
| Carpeta | Contenido |
| :--- | :--- |
| `Source/` | Código del sintetizador |
| `Tools/OfflineRender/` | `rk61_render`: render sin tarjeta de sonido, pruebas, `--make-library`, `--loudness` y `--audit` |
| `Presets/Libreria/` | Banco de fábrica por categorías (se incrusta al compilar) |
| `Tools/Installer/` | Script de Inno Setup (`RK61.iss`) para generar el instalador de Windows |
| `Resources/` | Logotipo |
| `documentacion/` | Guía de uso, plan, decisiones, bitácora, arquitectura, parámetros, auditoría y controladores MIDI |

## Documentación
Empieza por [`GUIA_DE_USO.md`](documentacion/GUIA_DE_USO.md). Para entender el porqué de cada cosa, [`DECISIONES.md`](documentacion/DECISIONES.md); la arquitectura está en [`ARQUITECTURA.md`](documentacion/ARQUITECTURA.md).

## Licencia
Rubikeys RK-61 se distribuye bajo la **GNU Affero General Public License v3.0** (AGPLv3). Consulta [`LICENSE`](LICENSE).

Está construido con [JUCE](https://juce.com) (AGPLv3) y, en Windows, usa las cabeceras del ASIO SDK de Steinberg que incluye JUCE (GPLv3). *ASIO es una marca registrada de Steinberg Media Technologies GmbH.* *VST es una marca registrada de Steinberg Media Technologies GmbH.*
