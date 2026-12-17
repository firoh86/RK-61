# Guía de compilación — Rubikeys RK-61 (Windows x64, VS Code)

> Estado: completa para la Fase 1 (2026-12-15).

## 1. Requisitos

| Requisito | Para qué |
| :--- | :--- |
| VS Code + extensiones **C/C++** (`ms-vscode.cpptools`) y **CMake Tools** (`ms-vscode.cmake-tools`) | Editar, compilar y depurar |
| **MSVC Build Tools** 2026 (o Visual Studio 2022/2026 con “Desarrollo para escritorio con C++”) | Compilador x64 + Windows SDK |
| **CMake** ≥ 3.22 | Generar el proyecto (mínimo que exige JUCE) |
| **Ninja** | Compilación rápida desde VS Code |
| **Git** | CMake lo usa para descargar JUCE automáticamente |
| Roland GO:KEYS 3 por USB-C | Class compliant: no necesita drivers |

### 1.1. Comprobar qué está instalado (PowerShell)

```powershell
code --version
git --version
cmake --version
ninja --version
& "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property displayName
```

- Las cuatro primeras líneas deben mostrar una versión. Si alguna dice “no se reconoce”, falta esa herramienta.
- La última debe mostrar un nombre (p. ej. *Visual Studio Build Tools 2026*). Si no sale nada, falta el compilador.

### 1.2. Instalar lo que falte (PowerShell **como administrador**)

```powershell
# Compilador C++ (solo si vswhere no mostró nada)
winget install --id Microsoft.VisualStudio.BuildTools --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"

winget install --id Kitware.CMake
winget install --id Ninja-build.Ninja
winget install --id Git.Git
winget install --id Microsoft.VisualStudioCode
```

Si el comando de las Build Tools falla, ejecuta `winget search buildtools` y usa el ID que aparezca para la versión 2026.

Cierra y vuelve a abrir PowerShell, y después:

```powershell
code --install-extension ms-vscode.cpptools
code --install-extension ms-vscode.cmake-tools
```

### 1.3. Comprobación final en VS Code

1. *Archivo → Abrir carpeta…* → `Rubikeys RK-61`.
2. `Ctrl+Shift+P` → **CMake: Scan for Kits** → **CMake: Select a Kit**.
3. El proyecto usa **`CMakePresets.json`**, así que VS Code no pide un kit, sino un *configure preset*: elige **Windows x64 (MSVC + Ninja)**.
4. Pulsa **Build** en la barra inferior y luego ▶ para ejecutar.

> **Nota (CMake 4.0.x):** si VS Code intenta usar el generador “Visual Studio 18 2026”, la configuración falla, porque CMake 4.0 aún no conoce ese generador. El preset fuerza **Ninja** y evita el problema. Si `CMakePresets.json` se añade con VS Code abierto, hay que cerrarlo y volver a abrirlo para que CMake Tools lo detecte.

> **Comprobado el 2026-12-15:** Build Tools 2026 (MSVC 19.51) + Ninja 1.13.2 + CMake 4.0.3 compilan y ejecutan `toolchain_check` en x64.

## 2. Compilar

### 2.1. Desde VS Code (lo normal)

1. *Archivo → Abrir carpeta…* → `Rubikeys RK-61`.
2. Si pregunta por un *configure preset*, elige **Windows x64 (MSVC + Ninja)**.
3. **La primera vez**, CMake descarga JUCE 9.0.7 desde GitHub. Necesita Internet y tarda unos minutos; verás el progreso en *Output → CMake/Build*.
4. Pulsa **Build** en la barra inferior.

**Debug o Release.** En el panel de CMake (icono del triángulo en la barra lateral) → *Build* → elige el preset **Debug** o **Release**.
- **Debug:** para desarrollar. Es más lento y tiene comprobaciones internas.
- **Release:** para **tocar en directo**. Usa siempre esta.

### 2.2. Desde la línea de comandos (opcional)

Abre **Developer PowerShell for VS 2026**, que carga el compilador, en la carpeta del proyecto:

```powershell
cmake --preset windows-x64
cmake --build --preset release
```

### 2.3. Dónde queda cada cosa

Sustituye `<Config>` por `Debug` o `Release`:

| Qué | Ruta |
| :--- | :--- |
| Aplicación Standalone | `build\windows-x64\RK61_artefacts\<Config>\Standalone\RK-61.exe` |
| Plugin VST3 | `build\windows-x64\RK61_artefacts\<Config>\VST3\RK-61.vst3` (es una carpeta) |
| Pruebas automáticas | `build\windows-x64\rk61_render_artefacts\<Config>\rk61_render.exe` |

## 3. Ejecutar el Standalone y conectar el GO:KEYS 3

1. Conecta el GO:KEYS 3 por USB-C. Windows lo reconoce solo, sin drivers.
2. **Baja el volumen del GO:KEYS 3**, o desactiva *Local Control* si su menú lo permite. Si no, oirás a la vez su sonido interno y el del RK-61.
3. Abre `RK-61.exe` y pulsa **Audio / MIDI** (o *Options → Audio/MIDI Settings*):
   - **Audio device type:** si tu interfaz tiene driver ASIO (la **Behringer UMC202HD** lo tiene), elige **ASIO** y su driver. Es lo que da menos latencia. Si no, usa **Windows Audio**.
   - **Output:** tu interfaz, altavoces o auriculares.
   - **Audio buffer size:** con ASIO, 128 muestras (o 64 si no hay cortes). Con Windows Audio, el valor más bajo que no corte.
   - **Active MIDI inputs:** el GO:KEYS 3 aparece como **"Roland Digital Piano"**. Marca su casilla.
4. Toca. En el monitor del editor deberías ver:
   - el LED rojo de MIDI parpadeando;
   - la nota y la velocidad;
   - el **pedal** moviéndose (con un pedal continuo verás el medio pedal);
   - el **pitch bend**;
   - el número de voces.

**ASIO y el sonido de Windows.** Con ASIO, el RK-61 usa la interfaz directamente, y con algunos drivers Windows deja de sonar por ella mientras tanto (YouTube, música…). Opciones, de mejor a peor:
1. **Igualar la frecuencia de muestreo.** Muchos drivers ASIO, como el de Behringer según la versión, dejan sonar los dos a la vez si usan la misma frecuencia. En Windows ve a *Configuración → Sistema → Sonido → UMC202HD → Propiedades → Formato* y elige **48000 Hz**, la misma que en el RK-61.
2. **Panel del driver:** el botón *Control Panel* de la ventana Audio/MIDI abre el panel de Behringer. Revisa si tiene alguna opción para compartir el dispositivo con Windows.
3. **Usar "Windows Audio" en el RK-61** cuando quieras escuchar el ordenador a la vez (**comprobado: suenan los dos**). Mejor aún, **"Windows Audio (Low Latency Mode)"**: también comparte la tarjeta con Windows y suele admitir búferes más pequeños. Baja el búfer hasta el valor más bajo que no corte. Para la mínima latencia, ASIO (2,7 ms con 128 muestras).

**Opcional:** el GO:KEYS 3 también es una tarjeta de sonido USB. En *Output* puedes elegirlo para oír el RK-61 por sus altavoces.

**La rueda del GO:KEYS 3** (Home > [f4] SETTING > [f3] COMMON > **Wheel**, con el firmware actualizado):
- Modos: PITCH BEND, MODULATION, BEND-U+MOD, MOD+BEND-D, BEND&MOD y BEND&MOD-X.
- Para saber qué hace cada uno, mueve la rueda hacia ambos lados y mira el monitor: **BEND / MOD CC1** muestra el pitch bend (barra y número) y la modulación ("M", 0–127).
- Para tocar, lo práctico suele ser **BEND-U+MOD** o **MOD+BEND-D**: bend en un sentido y modulación en el otro.
- En el RK-61, la modulación hace lo que indique **Wheel > LFO** en cada parcial (vibrato, filtro o trémolo, según el destino del LFO).

**El medidor de SALIDA** (a la derecha del monitor):
- **Barra y "Pico":** nivel de pico en dBFS. La marca blanca retiene el máximo 1,5 s y se vuelve roja por encima de −1 dB.
- **M:** sonoridad *momentánea* en LUFS (últimos 0,4 s). **S:** *a corto plazo* (últimos 3 s). Es la medida que usan las plataformas de streaming: −14 LUFS es la referencia de Spotify o YouTube.
- **LIM y LED rojo:** cuántos dB está reduciendo el limitador. Si se enciende a menudo con acordes normales, el sonido está demasiado alto: baja *Master Gain*.
- **Orientación al tocar:** picos entre −6 y −1 dB, y S entre −18 y −12 LUFS.

**Sobre el volumen:**
- El botón **Test** de la ventana Audio/MIDI no pasa por el sintetizador: es un tono fijo de JUCE y siempre suena fuerte.
- Para saber con qué fuerza llega tu toque, mira **NOTA / VELOCIDAD** en el monitor (1–127). Si al tocar con normalidad ves valores muy bajos (por debajo de 40), prueba la curva **Soft** en *Velocity Curve*, o revisa la sensibilidad del teclado (*Key Touch*) en el GO:KEYS 3.

**Si algo suena mal:**
- **Notas colgadas:** pulsa **Panic**.
- **Cortes o chasquidos:** sube el *buffer size* y comprueba que estás en **Release**.
- **No llega MIDI:** cierra cualquier otro programa que use el GO:KEYS 3 (DAW, apps de Roland) y vuelve a marcar la entrada MIDI.

## 4. Instalar el VST3 (para usarlo en un DAW)

Copia la carpeta `RK-61.vst3` (versión **Release**) a:

```
C:\Program Files\Common Files\VST3\
```

Hacen falta permisos de administrador. Luego reescanea los plugins en tu DAW: aparece como instrumento **RK-61** del fabricante **Rubikeys**.

## 5. Pruebas automáticas del motor

```powershell
cd "build\windows-x64\rk61_render_artefacts\Release"
.\rk61_render.exe --out prueba_fase1.wav
```

Muestra cada comprobación como `[OK]` o `[FALLO]` y graba `prueba_fase1.wav` con todos los escenarios seguidos, para escucharlos.

Si las tildes se ven raras en la consola, ejecuta antes `chcp 65001`.

## 5b. Auditoría técnica (`AUDITORIA.md`)

**Parte automática.** Desde la carpeta del proyecto (la que contiene `Presets` y `documentacion`):

```powershell
cd "C:\Users\firoh\Desktop\Rubikeys RK-61"
.\build\windows-x64\rk61_render_artefacts\Release\rk61_render.exe --audit .
```

Tarda alrededor de un minuto. Escribe `documentacion\AUDITORIA_RESULTADOS.md`.

**pluginval** (comprueba el VST3 como lo haría un DAW exigente):
1. Descarga la versión de Windows de *pluginval* desde la página de lanzamientos de Tracktion en GitHub (`github.com/Tracktion/pluginval/releases`) y descomprímela, por ejemplo, en `C:\Herramientas\pluginval`.
2. Compila el VST3 en **Release** y ejecuta:

```powershell
C:\Herramientas\pluginval\pluginval.exe --strictness-level 5 --validate "C:\Users\firoh\Desktop\Rubikeys RK-61\build\windows-x64\RK61_artefacts\Release\VST3\RK-61.vst3"
```

3. Al final debe decir `SUCCESS`. Si sale `FAILED`, copia las últimas líneas para revisarlas.

## 6. Archivos que se pueden borrar

- `build\` se regenera solo al compilar. Bórrala si CMake se queda en un estado raro.
