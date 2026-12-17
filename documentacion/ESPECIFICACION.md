# Especificación — Rubikeys RK-61

Resumen único de las tres especificaciones originales (SINTETIZADOR_WIN64_SPEC, UI_DESIGN_SPEC y AMPLIACION_SCOPE, ya retiradas). **`DECISIONES.md` manda sobre este documento**; aquí solo queda lo que sigue vigente.

## 1. Producto
- Sintetizador **Standalone + VST3** para Windows x64, C++20 y JUCE 9.0.7 (D-018). Todo es síntesis, sin muestras (D-001).
- Pensado para tocar en directo con el Roland GO:KEYS 3 y para modelar sonidos con los que formar una librería corta y de calidad.
- Familias de sonido: pianos acústicos y eléctricos modelados, sintetizadores de los 80, bajos, plucks, mallets y órgano.

## 2. Motor
- **32 voces**, 4 parciales por voz. Cada parcial elige motor: Analog, Piano, FM (4 operadores, 5 algoritmos), E.Piano (Tine y Reed), String, Modal u Organ.
- Analog: Saw, Square/PWM, Triangle, Sine, Noise; unison hasta 7; sync; filtros LP24, LP12, HP, BP, Notch y Vowel; 2 ADSR y 1 LFO por parcial.
- Matriz de 4 ranuras (fuentes: Velocity, Key, LFO, Filter Env, Macro 1, Macro 2; destinos: Cutoff, Pitch, Level, Pan, PWM, Timbre, Sync, FM Index) y 2 macros.
- Voz: Poly/Mono, Glide (Always/Legato), curva de velocidad Soft/Normal/Hard, pitch bend, sustain con medio pedal, CC120/CC123 y Panic.
- Efectos master: Leslie → Chorus (o Phaser/Flanger) → Delay → Reverb → EQ de 3 bandas → limitador de seguridad.
- Presets: XML `.zpreset` (`juce::ValueTree`), banco de fábrica incrustado y por categorías, sección USER en `%APPDATA%\Rubikeys\RK-61\Presets`.

## 3. Reglas de tiempo real
- Nada de reservas de memoria, archivos, bloqueos ni interfaz dentro de `processBlock`.
- Parámetros por `AudioProcessorValueTreeState` y atómicos; render en sub-bloques de 16 muestras.
- Note On con velocidad 0 = Note Off; robo de voz con fundido de 3–5 ms.

## 4. Lenguaje visual "Stealth Monolith" (vigente tras D-044)
- Superficie mate grafito con volumen por luz y biseles finos; chasis carmesí con grano, acento cian como color de estado, leyendas sobrias pero legibles.
- Colores centralizados en `Source/UI/ThemeColors.h`; controles propios en `Source/UI/` (perilla con arco, Shift = ajuste fino, doble clic = valor por defecto, valor al pasar el ratón).
- Distribución: barra superior · selector de 4 parciales · editor del parcial (Oscilador, Filtro, Envolventes, LFO) · matriz, macros y efectos · barra de estado · teclado en pantalla opcional.
- Tamaño base **1316 × 740** (16:9), escalado con proporción fija; en pantalla completa se ensancha hasta 16:9 y el sobrante es negro (D-070).
- Referencia de aspecto: `referencia_visual.jpg`.

## 5. Descartado (ver D-001, D-012, D-053)
Muestras `.wav`, motor de muestras, rutas portátiles y carga asíncrona; arpegiador; Solo/Mute por parcial; delay sincronizado al DAW; controles del limitador; aftertouch y CC74 (el GO:KEYS 3 no los envía); voces, vientos y batería.
