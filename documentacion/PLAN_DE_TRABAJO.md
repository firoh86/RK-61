# Plan de trabajo — Rubikeys RK-61

> Sintetizador standalone + VST3 para Windows x64 (C++ / JUCE), **100 % síntesis**, pensado para **tocar en directo** con un **Roland GO:KEYS 3** y para modelar sonidos con los que construir una librería corta y de calidad.
>
> Referencias: `ESPECIFICACION.md` (resumen del producto), `DECISIONES.md` (**manda sobre todo lo demás**), `BITACORA.md` (historial), `ARQUITECTURA.md`, `PARAMETROS.md`.

Última actualización: 2026-12-16 — tanda de sintes 80-90 cerrada (D-071); Fase 12 en curso.
"Stealth Monolith" es el nombre del **lenguaje visual** de la interfaz.

---

## 1. Principios
1. **Se toca, no se programa en escena.** Cada control nuevo tiene que mejorar el sonido o hacerlo más tocable; si no, fuera. Se evita crear parámetros nuevos.
2. **Calidad por encima de cantidad.** Un preset entra en la librería solo si supera el control de calidad (§4).
3. **Prioridad:** pianos y sintetizadores ochenteros → bajos → plucks, vibráfono, campanas, marimba, órgano.
4. **Hilo de audio limpio:** sin reservas de memoria, archivos, bloqueos ni interfaz en `processBlock`.
5. Sin muestras; los sonidos se hacen con los motores existentes y **sin copiar melodías**; se mantiene el sistema de 4 parciales.

## 2. Alcance
**Dentro:** 32 voces · 4 parciales con 7 motores (Analog, Piano, FM, E.Piano, String, Modal, Organ) · filtros LP24/LP12/HP/BP/Notch/Vowel · sync, voice drift, ondas de distorsión de fase (D-073) · matriz de 4 ranuras y 2 macros · Drive, Leslie, Chorus/Phaser/Flanger, Delay, Reverb, EQ y limitador · banco de fábrica por categorías + USER · teclado en pantalla y pantalla completa (Standalone) · mapeo del GO:KEYS 3 (pitch bend, CC1, pedal continuo, dial, botones).
**Fuera** (detalle en `ESPECIFICACION.md` §5 y D-012, D-053): muestras, arpegiador, Solo/Mute por parcial, delay sincronizado, aftertouch/CC74, voces, vientos, batería, motor de 6 operadores.

## 3. Fases
Cada fase termina con algo que compila y se puede tocar. Claude compila y prueba en Linux (`rk61_render`); el usuario compila en Windows y prueba con el GO:KEYS 3.

| Fase | Contenido | Estado |
| :--- | :--- | :--- |
| 1 | Esqueleto que suena (voces, pedal, MIDI, medidor) | ☑ validada |
| 2 | Motor Analog de 4 parciales + Glide + Wheel > LFO | ☑ validada |
| 3 | Efectos master | ☑ validada |
| 4 | Interfaz "Stealth Monolith", matriz y macros | ☑ validada |
| 5 | Piano acústico modelado (Grand, Felt, Upright) | ☑ validada (Felt favorito) |
| 6 | Motor FM de 4 operadores | ☑ validada |
| 7 | Pianos eléctricos Tine y Reed | ☑ validada |
| 8 | Librería de synths 80s (+ clásicos, Hits, FM, ataque + cuerpo: D-065, D-070, D-071) | ☑ hecha · 157 presets a −18 LUFS (D-078) · pendiente de oír |
| 9 | Bajos + motor String | ☑ hecha · pendiente de probar |
| Auditoría 1 | Parte automática | ☑ sin hallazgos Altos; manual pendiente |
| 10 | Plucks (String) | ☑ hecha · pendiente de probar |
| 11 | Motor Modal (vibráfono, marimba, campana) | ☑ hecha · pendiente de probar |
| 11b | Órgano, Leslie, Clavinet, Clave | ☑ hecha · pendiente de probar |
| Extras | Filtros BP/Notch/Vowel, Phaser/Flanger, sync, drift, feedback FM, Drive, ondas PD (D-066…D-073) | ☑ hechas |
| 12 | Pulido y validación | ◐ en curso (D-074 y D-075: 157 presets; volúmenes a −18 LUFS, D-078) |

### Fase 12 — estado
- ☑ Piano de cola grande + Reverse (D-061), Reed rehecho (D-062, aprobado), Grand/Upright más reales (D-063), órgano más suave (D-064), banco inmutable + USER (D-057), guardar en `%APPDATA%` (D-060), master hasta +12 dB, pantalla completa, teclado en pantalla, 16:9 (D-070).
- ☐ **Pruebas del usuario pendientes:** ver `PENDIENTE_DE_PROBAR.md` (ancho 16:9, fondo, Full, Vowel, sync, drift, pianos, órganos, los 21 presets nuevos y volúmenes uno a uno).
- ☐ **Cierre técnico:** AUD-005, `pluginval`, escalado de pantalla de Windows (ASIO recomendado frente a Windows Audio), auditoría final.
- ☐ **`GUIA_DE_USO.md`:** manual para sacarle partido (motores con ejemplos, mandos, macros y matriz, efectos, banco, controles del GO:KEYS 3).
- Hecho (D-072, D-073), pendiente de oír: Drive del master y ondas de distorsión de fase. Posibles siguientes: wavetable, ring mod.
- Ideas a futuro: release propio al soltar el pedal; sonido distinto para la mano izquierda en Split (canal 6); soporte MIDI externo con MIDI Learn.

## 4. Control de calidad de presets
Un preset de fábrica cumple **todo**: 1) suena bien en las 61 teclas, registro ≤ 9 dB entre C2 y C7; 2) dinámica coherente de pp a ff; 3) pedal y medio pedal naturales, sin clics; 4) acordes densos sin cortes de CPU ni saturación (limitador ≤ 11,5 dB en el caso extremo, D-078); 5) **−18 LUFS** momentáneo con el acorde Do3-Mi3-Sol3 a v100 (salvo excepciones documentadas); 6) las Macros hacen algo útil (Macro 1 aporta brillo > +2 dB); 7) **lo apruebas tú tocándolo**. Se mide con `rk61_render --make-library` (informe en `Presets/Libreria/CONTROL_CALIDAD.md`).

## 5. Estructura de carpetas
```
Rubikeys RK-61/
├─ CMakeLists.txt · CMakePresets.json · README.md · LICENSE · CHANGELOG.md
├─ documentacion/  (este plan, DECISIONES, BITACORA, ARQUITECTURA, PARAMETROS, ESPECIFICACION, AUDITORIA, GUIA_COMPILACION, PENDIENTE_DE_PROBAR)
├─ Presets/Libreria/<Categoría>/*.zpreset  (se incrustan al compilar)
├─ Resources/      (logo)
├─ Source/         Parameters · SynthEngine (DSP, FM, Physical, FX) · Presets · UI · PluginProcessor/Editor
└─ Tools/OfflineRender/  (rk61_render: render, pruebas, --make-library, --audit)
```
