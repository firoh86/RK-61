# Referencia de parámetros (APVTS)

> **Regla:** un ID publicado **nunca** se renombra ni se reutiliza. Los presets y las sesiones del DAW guardan los parámetros por su ID.
> Fuente de verdad en el código: `Source/Parameters/ParameterIDs.h` y `ParameterLayout.cpp`.

Última actualización: Fase 12 (2026-12-16) · Formato de preset: `formatVersion = 1` · Total: 6 globales + 4 × 108 de parcial + 22 de efectos + 2 macros + 12 de matriz = **474 parámetros**

## Globales

| ID | Nombre | Rango | Por defecto | Notas |
| :--- | :--- | :--- | :--- | :--- |
| `master_gain` | Master Gain | −60 … +12 dB (0 dB al 75 % del giro) | 0 dB | Suavizado 20 ms · tras él, limitador de seguridad (−0,3 dBFS) |
| `vel_curve` | Velocity Curve | Soft · Normal · Hard | Normal | Soft = x^0,6 · Normal = x · Hard = x^1,7 |
| `pb_range` | Pitch Bend Range | 1 … 12 st | 2 st | Bend suavizado 4 ms |
| `voice_mode` | Voice Mode | Poly · Mono | Poly | Al cambiar se silencian las voces |
| `glide_time` | Glide Time | 0 … 2000 ms | 0 ms | 0 = sin glide |
| `glide_mode` | Glide Mode | Always · Legato | Legato | Legato: solo con otra tecla pulsada |

## Parciales (N = 1 … 4) — modo Analog / 80s

Los IDs se forman como **`pN_sufijo`**: por ejemplo `p1_flt_cutoff` o `p3_lfo_rate`. Solo el parcial 1 está activo por defecto.

### Parcial

| Sufijo | Nombre | Rango | Por defecto | Notas |
| :--- | :--- | :--- | :--- | :--- |
| `active` | Active | on/off | P1 on · P2–P4 off | |
| `level` | Level | −60 … +6 dB | 0 dB | |
| `pan` | Pan | L100 … C … R100 | C | Potencia constante (el centro no baja 3 dB) |
| `tune` | Tune | −24 … +24 st | 0 | |
| `fine` | Fine | −100 … +100 ct | 0 | |

### Oscilador y unison

| Sufijo | Nombre | Rango | Por defecto | Notas |
| :--- | :--- | :--- | :--- | :--- |
| `osc_wave` | Osc Wave | Saw · Square · Triangle · Sine · Noise · PD Saw · PD Pulse · PD Reso | Saw | Saw y Square con antialiasing PolyBLEP. Las tres PD son ondas de distorsión de fase (D-073) |
| `pwm` | Pulse Width | 5 … 95 % | 50 % | Square: ancho del pulso. Ondas PD: cantidad de distorsión (0 = seno). Lo mueven también el destino PWM de la matriz y del LFO |
| `unison` | Unison | 1 … 7 | 1 | Nivel normalizado (1/√n). Con más de 1, fases aleatorias en cada nota |
| `detune` | Detune | 0 … 100 ct | 15 ct | Desafinación de los osciladores extremos |
| `spread` | Stereo Spread | 0 … 100 % | 50 % | Reparte el unison en el estéreo |
| `sync` | Osc Sync | 0 … 36 st | 0 (Off) | Hard sync (D-068): el esclavo, `sync` semitonos por encima del maestro, reinicia su fase con cada ciclo del maestro. La altura es la del maestro; el esclavo pone el timbre. Solo en el motor Analog (no con Noise) |

### Filtro (SVF TPT)

| Sufijo | Nombre | Rango | Por defecto | Notas |
| :--- | :--- | :--- | :--- | :--- |
| `flt_type` | Filter Type | LP24 · LP12 · HP · BP · Notch · Vowel | LP24 | BP = paso banda 12 dB (ganancia 1 en el centro); Notch = rechaza la banda del cutoff (D-066); **Vowel** = tres pasos banda en los formantes de una vocal: el cutoff elige la vocal (200 Hz = U · 420 = O · 890 = A · 1,9 kHz = E · 4 kHz = I) y la resonancia estrecha los formantes (D-069). Los presets anteriores no cambian |
| `flt_cutoff` | Cutoff | 20 Hz … 20 kHz | 8 kHz | |
| `flt_res` | Resonance | 0 … 100 % | 15 % | Al 100 % roza la auto-oscilación |
| `flt_env` | Filter Env Amount | −100 … +100 % | 0 % | ±7 octavas en el pico de la envolvente |
| `flt_key` | Key Track | 0 … 100 % | 50 % | 100 % = el cutoff sigue la nota (referencia Do4) |
| `flt_vel` | Velocity > Cutoff | 0 … 100 % | 0 % | Hasta +4 octavas con velocidad máxima |
| `flt_attack` / `flt_decay` / `flt_sustain` / `flt_release` | Filter ADSR | 0,5 ms–10 s / 1 ms–20 s / 0–100 % / 1 ms–20 s | 5 ms / 600 ms / 0 % / 400 ms | |

### Amplitud

| Sufijo | Nombre | Rango | Por defecto | Notas |
| :--- | :--- | :--- | :--- | :--- |
| `amp_attack` / `amp_decay` / `amp_sustain` / `amp_release` | Amp ADSR | 0,5 ms–10 s / 1 ms–20 s / 0–100 % / 1 ms–20 s | 2 ms / 800 ms / 60 % / 350 ms | El medio pedal alarga el release (hasta ×200) o lo congela |
| `amp_vel` | Velocity > Level | 0 … 100 % | 100 % | 100 % = 30 dB entre pp y ff · 0 % = sin dinámica (órganos, pads) |

### LFO (uno por parcial, se reinicia con cada nota)

| Sufijo | Nombre | Rango | Por defecto | Notas |
| :--- | :--- | :--- | :--- | :--- |
| `lfo_wave` | LFO Wave | Sine · Triangle · Saw · Square · S&H | Sine | |
| `lfo_rate` | LFO Rate | 0,05 … 20 Hz | 5 Hz | |
| `lfo_depth` | LFO Depth | 0 … 100 % | 0 % | Escala según el destino (tabla siguiente) |
| `lfo_dest` | LFO Destination | Pitch · Cutoff · PWM · Pan · Amp | Pitch | |
| `lfo_delay` | LFO Delay | 0 … 5 s | 0 | La 1.ª mitad del tiempo sin efecto; la 2.ª entra en rampa |
| `lfo_wheel` | Wheel > LFO | 0 … 100 % | 0 % | Con la rueda de modulación al máximo, suma este valor a *LFO Depth* (como en los sintes de los 80) |

**Escala de LFO Depth según el destino:**

| Destino | Escala | Ejemplo |
| :--- | :--- | :--- |
| Pitch | profundidad² × 12 semitonos | 10 % ≈ ±0,12 st (vibrato suave) · 30 % ≈ ±1 st |
| Cutoff | profundidad × 4 octavas | |
| PWM | profundidad × 45 % de ancho | |
| Pan | profundidad × 100 % | |
| Amp | trémolo de hasta −∞ dB al 100 % | |

## Efectos master (Fase 3)

Cadena: voces → **Leslie → Chorus → Delay → Reverb → EQ** → Master Gain → limitador → medidor.

| ID | Nombre | Rango | Por defecto | Notas |
| :--- | :--- | :--- | :--- | :--- |
| `fx_leslie_on` | Leslie On | on/off | off | Fase 11b. Altavoz giratorio: bocina (agudos) y tambor (graves) con cruce a 800 Hz, Doppler y vaivén de volumen, micrófonos a ±90° (estéreo). Fundido al encender o apagar |
| `fx_leslie_speed` | Leslie Speed | Slow · Fast · Wheel | Wheel | Slow: chorale (bocina 0,8 Hz, tambor 0,67 Hz) · Fast: tremolo (6,7 / 5,9 Hz). Los rotores aceleran y frenan con inercia (bocina ≈ 0,8 s, tambor ≈ 3,5 s). **Wheel**: rueda de modulación a la mitad o más = rápido |
| `fx_leslie_drive` | Leslie Drive | 0 … 100 % | 20 % | Previo de válvulas (saturación suave) antes de los rotores; volumen compensado |
| `fx_leslie_mix` | Leslie Mix | 0 … 100 % | 100 % | 100 % = solo el altavoz giratorio |
| `fx_chorus_on` | Chorus On | on/off | off | Fundido de 30 ms al encender o apagar |
| `fx_chorus_mode` | Modo del efecto | Chorus I · Chorus II · Chorus I+II · Phaser · Flanger | Chorus I | I: lento y amplio (0,51 Hz) · II: más intenso (0,86 Hz) · I+II: vibrato rápido y sutil (9,75 Hz) |
| `fx_chorus_mix` | Chorus Mix | 0 … 100 % | 50 % | 50 % = seco y húmedo a partes iguales (el clásico); volumen compensado. En Phaser y Flanger, 100 % = mitad seco, mitad efecto (muesca más profunda) |
| `fx_mod_rate` | Mod Rate | 0,05 … 8 Hz | 0,4 Hz | Solo Phaser y Flanger (D-067): velocidad del barrido. Oculto en los modos de chorus |
| `fx_mod_fdbk` | Mod Feedback | 0 … 90 % | 50 % | Solo Phaser y Flanger: realimentación (más resonante y metálico). Oculto en los modos de chorus |
| `fx_delay_on` | Delay On | on/off | off | Corta la **entrada**: los ecos que ya suenan se extinguen solos |
| `fx_delay_time` | Delay Time | 10 … 2000 ms | 375 ms | Al cambiarlo, el tiempo se desliza como una cinta (sin clic) |
| `fx_delay_feedback` | Delay Feedback | 0 … 95 % | 35 % | Realimentación filtrada (150 Hz – 5 kHz): cada eco algo más oscuro |
| `fx_delay_mix` | Delay Mix | 0 … 100 % | 25 % | Aditivo: la señal seca no baja |
| `fx_reverb_on` | Reverb On | on/off | off | Corta la **entrada**: la cola se extingue sola |
| `fx_reverb_size` | Reverb Size | 0 … 100 % | 50 % | Tamaño de la sala |
| `fx_reverb_decay` | Reverb Decay | 0,3 … 10 s | 2 s | Tiempo de reverberación RT60 (medido: 2 s → −31 dB/s) |
| `fx_reverb_tone` | Reverb Tone | 0 … 100 % | 60 % | Oscura (1,5 kHz) ↔ brillante (16 kHz) |
| `fx_reverb_mix` | Reverb Mix | 0 … 100 % | 20 % | Aditivo |
| `fx_eq_low` | EQ Low (120 Hz) | ±12 dB | 0 | Estantería. **Siempre activo** |
| `fx_eq_mid` | EQ Mid (1 kHz) | ±12 dB | 0 | Campana Q 0,7 |
| `fx_eq_high` | EQ High (8 kHz) | ±12 dB | 0 | Estantería |
| `fx_drive` | Master Drive | 0 … 100 % | 0 | Saturación del master (D-072), primera etapa antes del Leslie. 0 = apagado; compensa el nivel |

El **limitador** (techo −0,3 dBFS, look-ahead de 1,5 ms) no tiene controles (D-012). Su reducción se ve en el monitor (LIM).

## Motor Piano (Fase 5) — por parcial, `pN_…`

`pN_mode` elige el motor del parcial: **Analog** (0), **Piano** (1), **FM** (2), **E.Piano** (3), **String** (4), **Modal** (5) u **Organ** (6). Los demás parámetros del oscilador (`osc_wave`, `unison`, `detune`, `spread`, `pwm`) solo actúan en Analog; los `pn_*` solo en Piano. Filtro, LFO, matriz y Level/Pan/Tune/Fine/Release valen para los dos. Los presets anteriores siguen válidos (por defecto, Analog).

| Sufijo | Qué es | Rango (defecto) |
| :--- | :--- | :--- |
| `mode` | Motor del parcial: Analog · Piano · FM · E.Piano · String · Modal · Organ | lista (Analog) |
| `pn_hard` | Dureza del martillo: más duro = más brillante | 0–100 % (50 %) |
| `pn_decay` | Escala de los tiempos de caída | 0,25–3× (1×) |
| `pn_detune` | Desafinación entre cuerdas (batidos). En el grave se reduce solo | 0–6 ct (1,2) |
| `pn_inharm` | Inarmonicidad (multiplica la real de la nota). También fija el tamaño del instrumento (D-063): ≤ 1 = tabla de cola, ≥ 1,6 = vertical; y la cantidad de afinación estirada (tope 1,2) | 0–2× (1×) |
| `pn_thump` | Ruido de martillo y golpe grave | 0–100 % (40 %) |
| `pn_body` | Cuerpo: más grave cálido, menos agudo | 0–100 % (40 %) |
| `pn_width` | Anchura estéreo (el aftersound se abre más que el ataque) | 0–100 % (40 %) |
| `pn_reso` | **Resonance** (Fase 12): envío a las 48 cuerdas por simpatía. Con el pedal pisado vibran todas; sin él, solo las de las teclas pulsadas | 0–100 % (0) |
| `pn_room` | **Room** (Fase 12): envío a las reflexiones tempranas de la sala (cerca ↔ lejos) | 0–100 % (0) |
| `pn_rev_mix` | **Reverse** (Fase 12): mezcla de la nota normal y la nota al revés (crece hasta el ataque y se corta al soltar) | 0–100 % (0) |
| `pn_rev_len` | **Length**: cuánto tarda en crecer la nota al revés | 0,3–3,5 s (1,5 s) |

En modo Piano, `amp_decay` y `amp_sustain` no actúan (la caída la da el modelo); `amp_attack` y `amp_release` sí (el release es el apagador); `amp_vel` (Velocity > Level) pone la dinámica.

## Motor FM (Fase 6) — por parcial, `pN_…`

Con `pN_mode` = FM el parcial usa 4 operadores en lugar de los osciladores. Filtro, LFO, matriz, Level/Pan/Tune/Fine valen igual. La envolvente de amplitud del parcial solo hace de puerta; mandan las de los operadores.

| Sufijo | Qué es | Rango (defecto) |
| :--- | :--- | :--- |
| `fm_alg` | Algoritmo (`>` = modula): 4>3>2>1 · 4>3 + 2>1 · (4>3, 2)>1 · 4, 3, 2>1 · 4>3 + 2 + 1 | lista (2.º) |
| `fm_fb` | Feedback del operador 4 | 0–100 % (0) |
| `fm_key` | Escala por tecla: menos índice en agudos, más en graves | 0–100 % (0) |
| `fmN_ratio` (N = 1–4) | Razón de frecuencia del operador | 0,25–16, paso 0,25 (1) |
| `fmN_level` | Nivel: de portadora = volumen; de modulador = índice | 0–100 % (op1 80 %, op2 35 %, resto 0) |
| `fmN_vel` | Sensibilidad a la velocidad | 0–100 % (50 %) |
| `fmN_a` / `fmN_d` / `fmN_s` / `fmN_r` | Envolvente ADSR del operador | 1 ms / 800 ms / 40 % / 300 ms |

Destino de matriz nuevo: **Timbre** (antes "FM Index", D-047): en FM, ± 3 octavas de multiplicador del índice con cantidad ±1.

## Motor E.Piano (Fase 7) — por parcial, `pN_…`

Con `pN_mode` = E.Piano el parcial usa el modelo de piano eléctrico en lugar de los osciladores. Como en Piano, `amp_decay` y `amp_sustain` no actúan (la caída la da el modelo); `amp_release` es el apagador.

| Sufijo | Qué es | Rango (defecto) |
| :--- | :--- | :--- |
| `ep_type` | Tine (tipo Rhodes) · Reed (tipo Wurlitzer) | lista (Tine) |
| `ep_bell` | "Ding" del ataque y golpe de martillo | 0–100 % (40 %) |
| `ep_bark` | Saturación de la pastilla al tocar fuerte | 0–100 % (35 %) |
| `ep_tone` | Voicing: Tine = asimetría de la pastilla (armónicos pares); Reed = inclinación del espectro | 0–100 % (50 %) |
| `ep_decay` | Escala de los tiempos de caída | 0,25–3× (1×) |
| `ep_trem_rate` | Velocidad del trémolo | 1–10 Hz (4,5) |
| `ep_trem_depth` | Profundidad: Tine = paneo estéreo; Reed = amplitud | 0–100 % (0) |

## Motor String (Fase 9) — por parcial, `pN_…`

Con `pN_mode` = String el parcial es una cuerda pulsada (guía de ondas). Como en Piano, `amp_decay` y `amp_sustain` no actúan; `amp_release` es el apagado de la cuerda. El destino de matriz **Timbre** reduce o aumenta las pérdidas (más brillo con cantidad positiva).

| Sufijo | Qué es | Rango (defecto) |
| :--- | :--- | :--- |
| `st_pick` | Pulsación: dedo blando ↔ púa dura (la velocidad también abre) | 0–100 % (50 %) |
| `st_pos` | Punto de pulsación: cerca del puente (fino) ↔ centro (redondo, sin pares) | 0–100 % (25 %) |
| `st_damp` | Pérdida de agudos por vuelta: más = se apaga el brillo antes | 0–100 % (40 %) |
| `st_decay` | Escala del tiempo de caída | 0,25–3× (1×) |
| `st_stiff` | Rigidez: armónicos agudos algo más altos (cuerda gruesa) | 0–100 % (20 %) |
| `st_noise` | Golpe del dedo o de la púa | 0–100 % (30 %) |

## Motor Modal (Fase 11) — por parcial, `pN_…`

Con `pN_mode` = Modal el parcial es percusión afinada (banco de resonadores). `amp_decay` y `amp_sustain` no actúan; `amp_release` es el apagador (largo en marimba y campana, que no tienen). **Timbre** sube los modos altos y alarga su vida.

| Sufijo | Qué es | Rango (defecto) |
| :--- | :--- | :--- |
| `md_type` | Vibraphone · Marimba · Bell | lista (Vibraphone) |
| `md_hard` | Baqueta: blanda ↔ dura (la velocidad también la endurece) | 0–100 % (50 %) |
| `md_decay` | Escala del tiempo de caída | 0,25–3× (1×) |
| `md_damp` | Los modos altos se apagan antes | 0–100 % (30 %) |
| `md_pos` | Punto de golpe: centro de la lámina ↔ borde (más modos altos) | 0–100 % (30 %) |
| `md_mot_rate` | Velocidad del motor (trémolo; fase común a todas las notas) | 1–10 Hz (5) |
| `md_mot_depth` | Profundidad del motor | 0–100 % (0) |

## Motor Organ (Fase 11b) — por parcial, `pN_…`

Con `pN_mode` = Organ el parcial es un órgano de ruedas fónicas tipo B-3: nueve senos con drawbars, percusión, clic de tecla y escáner de vibrato/chorus. La velocidad no cambia el volumen (como en el órgano real; los presets ponen `amp_vel` = 0). La envolvente de amplitud funciona entera (ataque y release cortos = órgano). **Timbre** abre los drawbars agudos (4′ en adelante). Para el Leslie, ver efectos master.

| Sufijo | Qué es | Rango (defecto) |
| :--- | :--- | :--- |
| `og_db1` `og_db2` `og_db3` `og_db4` `og_db5` `og_db6` `og_db7` `og_db8` `og_db9` (`og_dbN`) | Drawbars 16′ · 5⅓′ · 8′ · 4′ · 2⅔′ · 2′ · 1⅗′ · 1⅓′ · 1′. Cada paso = −3 dB; 0 = fuera | 0–8 (8 8 8 0 0 0 0 0 0) |
| `og_perc` | Percusión: Off · 2nd (4′) · 3rd (2⅔′). **Disparo único**: solo suena si no había teclas pulsadas (en legato no) | lista (Off) |
| `og_perc_fast` | Caída de la percusión: rápida (≈ 0,2 s) o lenta (≈ 1 s) | on/off (on) |
| `og_click` | Clic de los contactos al pulsar (y más suave al soltar) | 0–100 % (40 %) |
| `og_vib` | Escáner: Off · V1 · V2 · V3 (vibrato) · C1 · C2 · C3 (chorus = vibrato + señal directa). 6,86 Hz, fase común a todas las notas | lista (Off) |

## Modulación (Fase 4)

Grupo "Modulation" del editor. Los presets anteriores siguen válidos: estos parámetros valen "Off"/0 por defecto.

| ID | Qué es | Rango |
| :--- | :--- | :--- |
| `macro_1`, `macro_2` | Macros: solo valen como **fuente** de la matriz | 0–1 |
| `mod_N_src` (N = 1–4) | Fuente: Off · Velocity · Key · LFO · Filter Env · Macro 1 · Macro 2 · Mod Wheel | lista |
| `mod_N_dst` | Destino: Cutoff · Pitch · Level · Pan · PWM · Timbre · **Sync** (±100 % = ±24 st de ratio del esclavo, D-068) (Timbre = índice FM; brillo de la cuerda en String; modos altos en Modal; drawbars agudos en Organ; agudos en Piano y E.Piano) | lista |
| `mod_N_amt` | Cantidad | −1…+1 |

Escala con cantidad ±1: **Cutoff ±4 octavas · Pitch ±12 semitonos · Level ±24 dB · Pan ±1 · PWM ±0,45**. La matriz es **global** y se aplica a los 4 parciales (D-031).

## Controles MIDI atendidos (GO:KEYS 3)

| Mensaje | Efecto |
| :--- | :--- |
| Note On / Note Off | Notas. **Note On con velocidad 0 = Note Off** |
| Pitch Bend | ± `pb_range` semitonos |
| CC1 (rueda de modulación) | Fuente `Mod Wheel` de la matriz y suma profundidad al LFO de cada parcial según `Wheel > LFO`, suavizada unos 10 ms. **Confirmado: el GO:KEYS 3 la envía** con la rueda en un modo con MOD. CC121 y Panic la devuelven a 0 |
| Program Change (+ banco CC32) | **Dial y flechas del GO:KEYS 3** (al cambiar de sonido del teclado): número mayor que el anterior = preset siguiente del banco, menor = anterior. El primero solo sincroniza. La barra de estado lo muestra en PROG (D-058) |
| Botones de categoría (Program Change con salto) | **Piano** → Piano / Keys / Organ · **E.Piano** → E.Piano / Mallet · **Strings** → Pad / Strings / Brass / Hits / Poly / Lead / Pluck / Bass (pulsar otra vez = siguiente categoría del grupo) · **Synth** → Reverb on/off · **Other** → Leslie on/off (D-059) |
| Cualquier CC asignado con **MIDI Learn** | Mueve el parámetro asignado (0…127 = todo el rango; en botones, ≥ 64 = ON). Clic derecho en el control; el mapa va en `%APPDATA%\Rubikeys\RK-61\midi_map.xml` (D-076). No se asignan CC0, 1, 6, 32, 38, 64, 98–101 ni 120–127 |
| CC74 / CC71 | **Macro 1 / Macro 2** (0…127 = 0…1). El hilo de audio guarda el valor y la interfaz lo aplica a 20 Hz; solo cuenta un valor nuevo, así que un preset recién cargado no se pisa (D-075) |
| CC64 (continuo) | Sustain con **medio pedal**: 0 = apagadores abajo · intermedio = release más lento · ≥ 95 % = mantiene |
| CC120 All Sound Off | Silencio inmediato (fundido de 4 ms) |
| CC121 Reset Controllers | Pedal arriba y pitch bend al centro |
| CC123 All Notes Off (y CC124–127) | Suelta todas las teclas (el pedal se respeta) |
| Botón **Panic** | CC120 + pedal arriba + pitch bend al centro |

## Previstos (aún no existen)

Ninguno.

## Obsoletos

Ninguno.
