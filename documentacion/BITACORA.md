# Bitácora de desarrollo

Resumen por etapas, la más reciente arriba. El detalle de cada decisión está en `DECISIONES.md`; la bitácora completa anterior a esta condensación se conserva en `_archivo/BITACORA_completa.md` (se puede borrar con `limpiar_restos.bat`).

---

## 2026-12-17 — Categoría en el visor (D-090)
- El visor azul muestra `Categoría · 01-Nombre`; los menús siguen con `01-Nombre`.

## 2026-12-17 — Visor de presets más ancho (D-089)
- El bloque de presets de la barra superior usa todo el hueco libre; el visor azul gana unos 100 px sin mover el resto de la barra.

## 2026-12-17 — Music Box afinado (D-088)
- Music Box pasa del tipo Bell (hum y tercera menor de campana) al tipo Vibraphone, de modos armónicos: deja de sonar desafinado. Nivelado a −18 LUFS.

## 2026-12-17 — Reverse Piano más suave (D-087)
- Reverse Piano por defecto al 80 % y 0,8 s (antes 100 % y 1,8 s), nivelado a −18 LUFS. Gasta más CPU porque suenan el piano normal y el invertido a la vez.

## 2026-12-17 — Número delante del preset (D-086)
- El visor azul y los menús muestran `01-Nombre`, la posición en su categoría, para llevar la cuenta al escuchar y podar.

## 2026-12-17 — Rueda del GO:KEYS (D-085)
- Los giros rápidos de la rueda que llegaban agrupados se tomaban por un botón de categoría y saltaban de categoría; ahora cuentan como pasos de la rueda (hasta ±4). Por probar con el teclado.

## 2026-12-17 — Nombres descriptivos en las recetas (D-084)
- Los 42 presets de D-083 con nombre de marca pasan a nombres descriptivos (Juno Warm Pad → Warm Analog Pad, Minimoog Fat Lead → Thick Mono Lead, DX7 FM Harp → FM Harp…). Mismo sonido y mismo nivel; la tabla de equivalencias está en D-084. Siguen en su categoría: 157 presets.

## 2026-12-17 — 49 recetas clásicas a la librería (D-083)
- Entran 49 presets venidos del conversor JSON (46 recetas de dos tandas más los tres de prueba): bajos, metales, pads, cuerdas, leads, campanas y E.Pianos de estilo clásico: **157 presets**. Todos nivelados con `--level` (−17,9 a −19,0 LUFS). Seis recetas con Macro 2 inerte se retocaron en el JSON. El generador (`--make-library`) reconoce ahora cualquier `.zpreset` que no genere él y lo mantiene en el informe.

## 2026-12-17 — Conversor JSON y herramienta `--level`
- Carpeta `rubiconversor/` (guía, conversor `rk61_preset.py`, esquema JSON): los JSON que escribe una IA pasan a `.zpreset`. Nueva orden `rk61_render --level <entrada> <salida>`: nivela a −18 LUFS cualquier carpeta de `.zpreset` con las mismas reglas que la librería (limitador incluido) y la guarda en `<salida>/<categoría>/`, sin tocar la librería. Probado con tres presets de ejemplo.

## 2026-12-17 — Estilo Moog y mezclas de motores (D-081)
- 8 presets nuevos para escuchar y podar: **Funk Bass**, **Taurus Bass**, **Moog Brass**, **Fat Solo Lead**, **Moog Pluck**, **Moog Flute** (estilo Moog, solo con el motor Analog) y dos mezclas de motores propias del RK-61: **Piano Bloom** (Piano + pad + campana) y **Wood Organ** (Organ + marimba): 108 presets. Pendientes de oír; los que no gusten se quitan.

## 2026-12-17 — Estilo del Organ 2 de los 90 (D-080)
- Presets nuevos: **House Organ** (Organ, hueco, sin Leslie), **3 VCO Bass** (Bass, tres osciladores con PWM) y **Synth Comp** (Poly, acompañamiento analógico tipo Prophet-5): 100 presets. Nivelado a −18 LUFS. Se añade `Tools/Installer/RK61.iss` (Inno Setup) para generar el instalador.

## 2026-12-17 — Repositorio y licencia (D-079)
- VST3 probado en FL Studio y capturas de la guía completas. Se añaden `LICENSE` (AGPLv3), `CHANGELOG.md`, un `README.md` nuevo y un `.gitignore` más completo; se quita `limpiar_restos.bat` de la documentación.

## 2026-12-17 — Volúmenes a −18 LUFS (D-078)
- Tras tocarlos: Orchestral Hit, PD Pluck y Kalimba bajan 3,0 / 1,9 / 1,2 dB para no limitar con un acorde por mano a velocidad 90; el resto queda a −18 LUFS. Herramienta nueva `--loudness`.
- Doce presets bajos (pianos, FM E.Piano, Orchestral Hit, PD Pluck, Muted Guitar, Celesta, Toy Piano) y Drive Organ, más RBK-Plucky, nivelados a −18 LUFS. El margen del limitador en el acorde extremo (8 notas ff + pedal) pasa de 5 a 11 dB; solo ahí actúa más.

## 2026-12-17 — Guía de uso y enlace desde la app (D-077)
- Nueva `GUIA_DE_USO.md` (qué es el RK-61, parciales, los 7 motores, filtro y envolventes, LFO, matriz, macros, efectos, Leslie, cadena de señal, audio, teclado y MIDI) con huecos para las capturas; la web la aloja en `#/sonido/rk-61/guia`. «RK-61» de la barra superior abre esa página. Cadena de señal dibujada con el estilo de la app. Decisión: sin firma de código.

## 2026-12-17 — MIDI Learn (D-076)
- Clic derecho en cualquier mando o botón para asignarle un CC y canal; el mapa se guarda en `%APPDATA%\Rubikeys\RK-61\midi_map.xml`. Probado en `--audit`; la interfaz, por sintaxis.

## 2026-12-17 — Retoques tras probar (D-075)
- RBK-Plucky a la librería (96 presets); USER limitado a 30; CC74 y CC71 mueven las Macro 1 y 2; menús siempre hacia abajo salvo que no quepan; «RK-61» centrado en la barra superior; raya en las teclas blancas iluminadas corregida (banco con las 61 teclas a 55 anchos) y la rueda de pitch bend de la pantalla sigue a la del teclado MIDI.
- Preset nuevo X Files Whistle (Lead): 97 presets.
- `CONTROLADORES_MIDI.md` reducido a lo confirmado por el fabricante.

## 2026-12-16 (noche) — Lista de controladores MIDI
- Nuevo `CONTROLADORES_MIDI.md`: mensajes de fábrica de Akai, Novation, Arturia, NI, Roland, Korg, M-Audio y Nektar, con fiabilidad por dato, qué atiende hoy el RK-61 y una propuesta de soporte (aftertouch, CC7/CC11, CC74/CC71, MIDI Learn) pendiente de decidir.

## 2026-12-16 (noche) — 36 presets nuevos y bajo 808 (D-074)
- Librería de 59 a **95 presets** (mallets, pulsadas, E.Pianos con Drive/Phaser, órganos, pads y leads clásicos, bajos incluido el 808, pianos con otro carácter). Solo el bajo 808 entra de la percusión; sin bombos ni cajas.
- Control de calidad: 760 comprobaciones OK. Lista de volúmenes por debajo de −18 LUFS en D-074, a repasar con el usuario.

## 2026-12-16 (noche) — Drive del master y ondas de distorsión de fase (D-072, D-073)
- **Drive:** nueva etapa de saturación con sobremuestreo 2× antes del Leslie (`FX/Drive.h`), parámetro `fx_drive` (474 en total), cuarto mando en la celda EQ.
- **PD:** ondas PD Saw, PD Pulse y PD Reso en el selector de onda; Pulse W es la cantidad y el destino PWM la barre. Sin mandos nuevos.
- **Librería:** 59 presets (nuevos: PD Reso Lead, PD Bass, PD Pluck, Drive Lead, Drive Bass), 472 comprobaciones OK. Pruebas `fx_drive` y `onda_PD_*`; `--audit` solo con AUD-005. UI sin compilar (solo sintaxis).

## 2026-12-16 — Cierre de la tanda de sintes 80-90 (D-063 a D-071)
- **Interfaz:** ventana 1316×740 (16:9), fondo que no cambia al plegar el teclado, negro alrededor del contenido y ensanche hasta 16:9 en pantalla completa; botón Full encendido en pantalla completa. Teclado en pantalla (61 teclas, rueda de pitch bend, Oct −/+, Transpose), logo en el panel LFO, pantalla completa (F11 / Alt+Intro / Esc). Sin compilar en Linux; el usuario confirma fondo, bandas negras y 16:9.
- **Motor:** filtros BP, Notch y Vowel (D-066, D-069); Phaser y Flanger en la celda del Chorus (D-067); sync duro de osciladores (D-068); feedback FM que sigue la envolvente y *voice drift* (±3 cents, ±5 % de cutoff, solo Analog, D-071). Confirmados por el usuario: sync, Phaser/Flanger y BP/Notch.
- **Sonido:** Grand y Upright más cerca de un piano real (D-063); clic del órgano más suave (D-064); sonidos clásicos de los 80 y categoría Hits (D-065); 5 presets de ataque + cuerpo (D-071).
- **Librería:** 54 presets a −18 LUFS (acorde Do-Mi-Sol, v100), recalibrados con `--make-library` en Linux (D-070). Audit: solo AUD-005.
- **Descartado por el usuario:** motor de 6 operadores tipo DX7 (demasiados controles); queda el sistema de 4 parciales.
- **Documentación:** consolidada (esta entrada); especificaciones originales unidas en `ESPECIFICACION.md`.

## 2026-12-16 — Fase 12: pulido con el usuario (D-055 a D-062)
- Banco de fábrica inmutable, por categorías, con sección USER; guardar y borrar en `%APPDATA%` (D-057, D-060); nombres de 24 caracteres.
- Dial y flechas del GO:KEYS 3 cambian de preset (Program Change, D-058); sus botones saltan de categoría o conmutan Reverb y Leslie (D-059).
- Piano de cola "grande": resonancia por simpatía, sala y **Reverse** (D-061); Reed rehecho hacia Wurlitzer (D-062, "está mejor"); Tine con más pegada. Master hasta +12 dB.
- CPU con 32 voces medida por el usuario: pico de 3 %.
- Pruebas del usuario: presets de las fases 8–11b bien; Leslie "más controlado". Windows Audio solo da 48 kHz / 480 muestras; con ASIO (UMC202HD) se baja la latencia.

## 2026-12-16 — Fases 8 a 11b: librería, bajos, plucks, mallets y órgano
- Fase 8: 8 synths ochenteros con control de calidad automático (`--make-library`, `CONTROL_CALIDAD.md`). Fase 9: motor **String** y 4 bajos. Fase 10: 4 plucks. Fase 11: motor **Modal** (Vibraphone, Marimba, Bell) y 3 presets. Fase 11b: motor **Organ** (9 drawbars), **Leslie**, Clavinet y Clave (D-053, D-054).
- Auditoría 1 (D-050, `rk61_render --audit`): sin hallazgos Bloqueantes ni Altos. Corregidos AUD-001 a AUD-004; AUD-005 sigue abierto.

## 2026-12-15 — Fases 1 a 7: del esqueleto a los pianos
- **Entorno:** VS Code + MSVC Build Tools + CMake + Ninja con `CMakePresets.json` (preset Windows x64); nombre del producto Rubikeys RK-61 (D-017).
- **Fase 1:** 32 voces, medio pedal, medidor pico/LUFS; ASIO configurado (UMC ASIO, 48 kHz, 128 muestras). **Fase 2:** motor Analog de 4 parciales, rueda de modulación (Wheel > LFO, D-027). **Fase 3:** Chorus, Delay, Reverb FDN, EQ y limitador. **Fase 4:** interfaz "Stealth Monolith", matriz de 4 ranuras y 2 macros; pasada de interfaz D-044 (chasis carmesí, acento cian, visores).
- **Fase 5:** piano modal-aditivo (Felt, el favorito). **Fase 6:** motor FM de 4 operadores. **Fase 7:** E.Piano Tine y Reed.
- Cada fase validada por el usuario con el GO:KEYS 3 antes de pasar a la siguiente.

## 2026-12-15 — Fase 0: alcance y plan
- Leídas las especificaciones originales; comprobado que el GO:KEYS 3 envía notas, velocidad, pitch bend y pedal continuo (la rueda envía CC1 en modo MODULATION; sin aftertouch).
- Criterio del usuario: directo, simple y calidad antes que cantidad; prioridad pianos y synths 80s → bajos → resto. Decisiones D-001 a D-016.
