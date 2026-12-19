# Presets del Rubikeys RK-61: cómo se crean, mapa del sonido y conversor JSON

Este documento explica tres cosas: cómo nacen hoy los presets del RK-61, qué controla cada parámetro (el mapa del sonido) para poder diseñar presets nuevos a partir de él, y cómo usar `rk61_preset.py` para pasar de un JSON legible a un `.zpreset` que el plugin carga, y al revés.

Todo sale del código del proyecto: `Source/Presets/PresetManager.cpp`, `Source/Parameters/ParameterLayout.cpp`, `Source/SynthEngine/` y `Tools/OfflineRender/Main.cpp`. Los datos son del formato `formatVersion = 1` (474 parámetros, Fase 12).

---

## 1. Qué es un preset

Un preset es un archivo **XML** con extensión `.zpreset`. Guarda el valor de cada uno de los 474 parámetros del plugin (el árbol del `AudioProcessorValueTreeState`). El DAW guarda exactamente lo mismo en la sesión, así que un preset y una sesión se leen con el mismo código.

```xml
<?xml version="1.0" encoding="UTF-8"?>

<RK61Preset formatVersion="1" product="RK-61" name="Acid Bass" category="Bass">
  <RK61_STATE>
    <PARAM id="fx_chorus_mix" value="0.300000011920929"/>
    <PARAM id="fx_chorus_mode" value="0.0"/>
    ...
    <PARAM id="voice_mode" value="1.0"/>
  </RK61_STATE>
</RK61Preset>
```

Reglas del archivo:

| Elemento | Regla |
| :--- | :--- |
| Raíz | `<RK61Preset>` con `formatVersion` (hoy `1`), `product="RK-61"`, `name` y, en los de fábrica, `category` |
| Versión | El plugin rechaza un `formatVersion` mayor que el suyo (no carga presets "del futuro") y también el `0` |
| Estado | Un hijo `<RK61_STATE>` con un `<PARAM id="…" value="…"/>` por parámetro, ordenados por `id` |
| Valores | En **unidades reales**: dB, ms, Hz, s, cents; porcentajes de 0 a 1; listas como **índice** (0, 1, 2…); on/off como `0.0` o `1.0`; enteros como número con `.0` |
| Parámetros que faltan | Se cargan con su **valor por defecto**, no heredan el del preset anterior. Así se leen los presets antiguos (49 de los de fábrica no traen `fx_drive`, `fx_mod_rate`, `fx_mod_fdbk` ni `pN_sync`) |
| Parámetros desconocidos | Se ignoran |
| Valores fuera de rango o entre pasos | El plugin los recorta al rango y los redondea al paso del control al cargarlos |
| Nombre | Al cargar desde archivo, el nombre que se ve es el **nombre del archivo**; el atributo `name` lo usa el banco de fábrica |
| Codificación | UTF-8, finales de línea CRLF (el plugin lee cualquiera) |

## 2. Cómo se crean hoy

### 2.1 Desde el plugin (presets del usuario)

- **Save** guarda el estado actual en `%APPDATA%\Rubikeys\RK-61\Presets\<Nombre>.zpreset`. No se usa Documentos porque Windows bloquea la escritura ahí ("Acceso controlado a carpetas", D-060).
- Tope de **30 presets propios** (D-075). Sustituir uno que ya existe sí se puede aunque esté lleno.
- El banco lee esa carpeta **y sus subcarpetas** y muestra todo como categoría **User**, por orden de archivo. El atributo `category` no cuenta ahí.
- Borrar manda el archivo a la papelera. Los de fábrica no se pueden borrar ni sobrescribir.
- **Load** abre cualquier `.zpreset` de cualquier carpeta.
- El banco se vuelve a leer al abrir el plugin y después de guardar o borrar. Un archivo copiado a mano en la carpeta aparece la próxima vez que se abra el plugin (o tras guardar cualquier preset).

### 2.2 Librería de fábrica (los 100 presets de `Presets/Libreria`)

Los de fábrica **no se diseñan en la interfaz: se escriben en C++**, en `Tools/OfflineRender/Main.cpp`, y los genera la herramienta de consola `rk61_render`:

1. `buildKeysLibrary()` (pianos, E.Piano, órganos, keys, mallets, plucks…) y `buildSynth80sLibrary()` (brass, pads, leads, bajos…) describen cada preset con unas funciones auxiliares del espacio de nombres `lib`:
   - `partial(m, n, Osc, Flt, Amp, Lfo)`: una capa Analog con oscilador, filtro, envolvente y LFO.
   - `macros(m, …)`: las dos macros según la convención de la librería (apartado 5).
   - `effects(m, Fx)` y `leslie(m, Les)`: los efectos master.
   - Los motores físicos y FM se rellenan con sus IDs directamente.
2. `rk61_render --make-library Presets/Libreria` recorre esa lista y, para cada preset:
   - **ajusta el nivel** de todas las capas activas hasta que el acorde Do3‑Mi3‑Sol3 a velocidad 100 mida **−18 LUFS**;
   - lo baja si tocando fuerte el limitador trabajaría de más: como mucho 11 dB con 8 notas a ff y pedal, y como mucho 1 dB con un acorde por mano a velocidad 90 (D-078);
   - guarda el `.zpreset` con el propio `PresetManager` del plugin y le añade `category`;
   - hace el **control de calidad** y escribe `Presets/Libreria/CONTROL_CALIDAD.md`: diferencia de nivel en el registro Do2–Do7 menor de 9 dB, dinámica pp→ff entre 4 y 30 dB (o menor de 3 dB si `amp_vel` = 0), CPU, que Macro 1 añada más de 2 dB de brillo y que Macro 2 cambie el sonido.
   - Con la variable `RK61_ONLY="Nombre 1,Nombre 2"` solo procesa esos presets (y no reescribe el informe).
3. Los **presets hechos a mano** se leen de la propia carpeta y se nivelan igual. Hoy solo está `Pluck/RBK-Plucky`. Para añadir otro hay que sumarlo a esta lista de `makeLibrary()`:
   ```cpp
   for (const char* handmade : { "Pluck/RBK-Plucky" })
   ```
4. Al **compilar**, CMake incrusta en el plugin todo `Presets/Libreria/**/*.zpreset` (`file(GLOB_RECURSE …)` + `juce_add_binary_data`, recurso `FactoryPresets`). Para que un preset nuevo salga de fábrica basta con dejarlo en `Presets/Libreria/<Categoría>/` y volver a compilar.
5. El menú ordena las categorías así: Piano, E.Piano, Organ, Keys, Pad, Strings, Brass, Hits, Poly, Lead, Pluck, Bass, Mallet. Una categoría desconocida va al final, por orden alfabético. Dentro de cada una, por nombre.

Otras órdenes útiles de `rk61_render`: `--preset archivo.zpreset --out archivo.wav` (render de prueba con ese preset), `--loudness carpeta` (mide el volumen tocando de verdad) y `--audit`.

### 2.3 Con el conversor (este documento)

Escribes el sonido en un **JSON legible**, por nombres y en unidades reales, y `rk61_preset.py to-preset` genera el `.zpreset`. Lo que no escribas queda con el valor por defecto del plugin (el preset Init). Sirve tanto para escribir a mano como para que una IA genere presets a partir del mapa y del esquema.

---

## 3. Mapa del sonido

### 3.1 Recorrido de la señal

```mermaid
flowchart LR
  subgraph VOZ["Cada nota (hasta 32 voces · Poly o Mono)"]
    direction TB
    subgraph P["Capa N (1-4) · partials[N]"]
      direction LR
      M["Motor<br/>engine:<br/>Analog · Piano · FM ·<br/>E.Piano · String ·<br/>Modal · Organ"] --> F["Filtro<br/>filter<br/>LP24 · LP12 · HP ·<br/>BP · Notch · Vowel"]
      F --> A["Amplificador<br/>amp (ADSR)"]
      A --> LP["level · pan"]
      FE(["Env. filtro"]) -.-> F
      L(["LFO de la capa<br/>lfo"]) -.-> M & F & A & LP
    end
  end
  LP --> S(("Suma de<br/>capas"))
  S --> D["Drive"] --> LE["Leslie"] --> CH["Chorus /<br/>Phaser /<br/>Flanger"] --> DL["Delay"] --> RV["Reverb"] --> EQ["EQ 3 bandas"] --> G["Master Gain"] --> LIM["Limitador<br/>-0,3 dBFS<br/>(sin controles)"]
  MX{{"Matriz global (4 ranuras)<br/>Velocity · Key · LFO · Filter Env ·<br/>Macro 1 · Macro 2 · Mod Wheel<br/>→ Cutoff · Pitch · Level · Pan ·<br/>PWM · Timbre · Sync"}} -.-> P
```

- Un preset tiene **hasta 4 capas** (parciales) que suenan a la vez con cada nota. Cada capa elige su **motor**, y todas pasan por su **filtro**, su **amplificador** y su **nivel y panorama**.
- La **matriz de modulación es global**: cada ranura se aplica a las 4 capas a la vez (D-031). Las fuentes LFO y Filter Env son las de cada capa.
- Los **efectos** son del master, comunes a todo el preset. El orden es fijo.
- Fuera del preset: el pitch bend (rango `pb_range`), la rueda de modulación (CC1), el sustain con medio pedal (CC64) y las macros por CC74 (Macro 1) y CC71 (Macro 2).

### 3.2 Qué actúa con cada motor

Filtro, LFO, nivel, pan, afinación y matriz valen para **todos** los motores. Lo que cambia es la sección propia y cómo se comporta la envolvente de amplitud:

| Motor (`engine`) | Sección propia del JSON | Envolvente `amp` | Qué hace **Timbre** (matriz) | Para qué se usa en fábrica |
| :--- | :--- | :--- | :--- | :--- |
| **Analog** | `osc` (onda, ancho de pulso, unison, detune, spread, sync) | Completa | Nada (usa Cutoff o PWM) | Pads, bajos, leads, brass, poly |
| **Piano** | `piano` (martillo, caída, cuerdas, cuerpo, resonancia, sala, reverse) | Solo `attack` y `release` (el release es el apagador); `decay` y `sustain` no actúan | Más agudos | Pianos acústicos |
| **FM** | `fm` (algoritmo, feedback y 4 operadores con su ADSR) | Solo hace de puerta; mandan las envolventes de los operadores | Índice de modulación (±3 octavas con cantidad ±1) | Pianos FM, campanas, bajos FM |
| **E.Piano** | `epiano` (Tine o Reed, bell, bark, tone, trémolo) | Como Piano | Más agudos | Rhodes y Wurlitzer |
| **String** | `string` (púa, posición, amortiguación, rigidez, ruido) | Como Piano | Brillo de la cuerda (menos pérdidas) | Guitarras, arpa, clave, plucks |
| **Modal** | `modal` (vibráfono, marimba o campana; baqueta, motor) | Como Piano | Modos altos más fuertes y largos | Mallets, celesta |
| **Organ** | `organ` (9 drawbars, percusión, clic, vibrato/chorus) | Completa (ataque y release cortos = órgano) | Abre los drawbars agudos (4′ en adelante) | Órganos tipo B-3 (con Leslie) |

Los parámetros de los otros motores se guardan igualmente en el archivo, pero no suenan.

**Algoritmos FM** (`>` = modula a). La portadora suena; el nivel de un modulador es el índice de modulación:

| `algorithm` | Portadoras | Uso típico |
| :--- | :--- | :--- |
| `4>3>2>1` | 1 | Bajos, brass, sonidos densos |
| `4>3 + 2>1` (por defecto) | 1 y 3 | Piano eléctrico, campanas |
| `(4>3, 2)>1` | 1 | |
| `4, 3, 2>1` | 1 | Brillante, brass |
| `4>3 + 2 + 1` | 1, 2 y 3 | Aditivo con un par FM |

### 3.3 Escalas que conviene saber

| Control | Escala |
| :--- | :--- |
| `filter.env_amount` | ±1 = ±7 octavas en el pico de la envolvente |
| `filter.velocity` | 1 = hasta +4 octavas con velocidad máxima |
| `filter.key_track` | 1 = el corte sigue la nota (referencia Do4) |
| `filter.type = Vowel` | El corte elige la vocal: 200 Hz U · 420 O · 890 A · 1900 E · 4000 I; la resonancia estrecha los formantes |
| `amp.velocity` | 1 = 30 dB entre pp y ff · 0 = sin dinámica (órganos, algunos pads) |
| `lfo.depth` según `lfo.destination` | Pitch: profundidad² × 12 st (0,1 ≈ ±0,12 st, vibrato suave; 0,3 ≈ ±1 st) · Cutoff: × 4 octavas · PWM: × 0,45 · Pan: × 1 · Amp: trémolo hasta −∞ dB |
| `lfo.wheel` | Con la rueda al máximo se suma a `lfo.depth` (vibrato de rueda de los 80) |
| `lfo.delay` | La primera mitad del tiempo no hay efecto; la segunda entra en rampa |
| Matriz, `amount` ±1 | Cutoff ±4 oct · Pitch ±12 st · Level ±24 dB · Pan ±1 · PWM ±0,45 · Sync ±24 st · Timbre según el motor (tabla 3.2) |
| `osc.unison` | Nivel normalizado (1/√n); con más de 1, fases aleatorias en cada nota |
| `osc.pulse_width` | En Square, ancho del pulso; en las ondas PD, cantidad de distorsión de fase |
| `osc.sync` | El esclavo, N semitonos por encima, se reinicia con cada ciclo del maestro; la altura es la del maestro. No actúa con Noise |
| `organ.drawbars` | 0–8; cada paso = −3 dB; 0 = fuera |
| `organ.percussion` | Disparo único: solo suena si no había teclas pulsadas |
| `fx.delay.on` / `fx.reverb.on` | Apagar corta la entrada; la cola se extingue sola |
| `fx.chorus.rate` / `feedback` | Solo en Phaser y Flanger |
| `fx.leslie.speed = Wheel` | Rueda a la mitad o más = rápido |

### 3.4 Tablas de parámetros

Columnas: la **clave en el JSON legible**, el **id** en el `.zpreset`, el rango, el valor por defecto y qué hace. En las capas, `N` es 1–4 y en el JSON la capa es `partials[N-1]`. Solo la capa 1 está activa por defecto.

#### Globales (`global`)

| Clave JSON | id | Rango | Por defecto | Unidad | Qué hace |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `global.master_gain` | `master_gain` | -60 … 12 | 0 | dB | Volumen general (después, limitador a -0,3 dBFS) |
| `global.velocity_curve` | `vel_curve` | Soft · Normal · Hard | Normal |  | Curva de velocidad: Soft x^0,6 · Normal x · Hard x^1,7 |
| `global.pitch_bend_range` | `pb_range` | 1 … 12 | 2 | st | Rango del pitch bend |
| `global.voice_mode` | `voice_mode` | Poly · Mono | Poly |  | Polifónico (32 voces) o monofónico |
| `global.glide_time` | `glide_time` | 0 … 2000 | 0 | ms | Portamento; 0 = sin glide |
| `global.glide_mode` | `glide_mode` | Always · Legato | Legato |  | Legato: solo con otra tecla pulsada |

#### Capas — Capa

| Clave JSON | id | Rango | Por defecto | Unidad | Qué hace |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `active` | `pN_active` | on/off | capa 1 on, 2–4 off (una capa escrita en el JSON queda on) |  | Capa encendida |
| `level` | `pN_level` | -60 … 6 | 0 | dB | Nivel de la capa |
| `pan` | `pN_pan` | -1 … 1 | 0 | -1..1 | Panorama (-1 izquierda, 1 derecha) |
| `tune` | `pN_tune` | -24 … 24 | 0 | st | Transposición |
| `fine` | `pN_fine` | -100 … 100 | 0 | ct | Afinación fina |
| `engine` | `pN_mode` | Analog · Piano · FM · E.Piano · String · Modal · Organ | Analog |  | Motor de la capa |

#### Capas — Oscilador, solo Analog (`osc`)

| Clave JSON | id | Rango | Por defecto | Unidad | Qué hace |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `osc.wave` | `pN_osc_wave` | Saw · Square · Triangle · Sine · Noise · PD Saw · PD Pulse · PD Reso | Saw |  | Forma de onda |
| `osc.pulse_width` | `pN_pwm` | 0,05 … 0,95 | 0,5 | 0.05..0.95 | Ancho de pulso (Square) o cantidad de distorsión de fase (PD) |
| `osc.unison` | `pN_unison` | 1 … 7 | 1 | voces | Osciladores apilados |
| `osc.detune` | `pN_detune` | 0 … 100 | 15 | ct | Desafinación del unison |
| `osc.spread` | `pN_spread` | 0 … 1 | 0,5 | 0..1 | Reparto estéreo del unison |
| `osc.sync` | `pN_sync` | 0 … 36 | 0 | st | Hard sync: esclavo N semitonos por encima; 0 = off |

#### Capas — Filtro, todos los motores (`filter`)

| Clave JSON | id | Rango | Por defecto | Unidad | Qué hace |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `filter.type` | `pN_flt_type` | LP24 · LP12 · HP · BP · Notch · Vowel | LP24 |  | Tipo de filtro |
| `filter.cutoff` | `pN_flt_cutoff` | 20 … 20000 | 8000 | Hz | Frecuencia de corte (en Vowel elige la vocal) |
| `filter.resonance` | `pN_flt_res` | 0 … 1 | 0,15 | 0..1 | Resonancia |
| `filter.env_amount` | `pN_flt_env` | -1 … 1 | 0 | -1..1 | Envolvente de filtro (±7 octavas) |
| `filter.key_track` | `pN_flt_key` | 0 … 1 | 0,5 | 0..1 | Seguimiento de teclado (1 = sigue la nota) |
| `filter.velocity` | `pN_flt_vel` | 0 … 1 | 0 | 0..1 | Velocidad -> corte (hasta +4 octavas) |
| `filter.attack` | `pN_flt_attack` | 0,5 … 10000 | 5 | ms | Ataque de la envolvente de filtro |
| `filter.decay` | `pN_flt_decay` | 1 … 20000 | 600 | ms | Caída de la envolvente de filtro |
| `filter.sustain` | `pN_flt_sustain` | 0 … 1 | 0 | 0..1 | Sostenido de la envolvente de filtro |
| `filter.release` | `pN_flt_release` | 1 … 20000 | 400 | ms | Relajación de la envolvente de filtro |

#### Capas — Amplitud (`amp`)

| Clave JSON | id | Rango | Por defecto | Unidad | Qué hace |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `amp.attack` | `pN_amp_attack` | 0,5 … 10000 | 2 | ms | Ataque |
| `amp.decay` | `pN_amp_decay` | 1 … 20000 | 800 | ms | Caída |
| `amp.sustain` | `pN_amp_sustain` | 0 … 1 | 0,6 | 0..1 | Sostenido |
| `amp.release` | `pN_amp_release` | 1 … 20000 | 350 | ms | Relajación |
| `amp.velocity` | `pN_amp_vel` | 0 … 1 | 1 | 0..1 | Velocidad -> nivel (1 = 30 dB de pp a ff; 0 = sin dinámica) |

#### Capas — LFO de la capa (`lfo`)

Se reinicia con cada nota.

| Clave JSON | id | Rango | Por defecto | Unidad | Qué hace |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `lfo.wave` | `pN_lfo_wave` | Sine · Triangle · Saw · Square · S&H | Sine |  | Forma del LFO |
| `lfo.rate` | `pN_lfo_rate` | 0,05 … 20 | 5 | Hz | Velocidad |
| `lfo.depth` | `pN_lfo_depth` | 0 … 1 | 0 | 0..1 | Profundidad (escala según destino) |
| `lfo.destination` | `pN_lfo_dest` | Pitch · Cutoff · PWM · Pan · Amp | Pitch |  | Destino |
| `lfo.delay` | `pN_lfo_delay` | 0 … 5000 | 0 | ms | Retardo de entrada |
| `lfo.wheel` | `pN_lfo_wheel` | 0 … 1 | 0 | 0..1 | Rueda de modulación -> profundidad |

#### Capas — Piano (`piano`)

| Clave JSON | id | Rango | Por defecto | Unidad | Qué hace |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `piano.hardness` | `pN_pn_hard` | 0 … 1 | 0,5 | 0..1 | Dureza del martillo (más = más brillante) |
| `piano.decay` | `pN_pn_decay` | 0,25 … 3 | 1 | x | Escala de los tiempos de caída |
| `piano.detune` | `pN_pn_detune` | 0 … 6 | 1,2 | ct | Desafinación entre cuerdas (batidos) |
| `piano.inharmonicity` | `pN_pn_inharm` | 0 … 2 | 1 | x | Inarmonicidad; <=1 cola, >=1,6 vertical |
| `piano.hammer_noise` | `pN_pn_thump` | 0 … 1 | 0,4 | 0..1 | Ruido de martillo y golpe grave |
| `piano.body` | `pN_pn_body` | 0 … 1 | 0,4 | 0..1 | Cuerpo: más grave cálido, menos agudo |
| `piano.width` | `pN_pn_width` | 0 … 1 | 0,4 | 0..1 | Anchura estéreo |
| `piano.resonance` | `pN_pn_reso` | 0 … 1 | 0 | 0..1 | Resonancia por simpatía (48 cuerdas) |
| `piano.room` | `pN_pn_room` | 0 … 1 | 0 | 0..1 | Reflexiones tempranas de la sala |
| `piano.reverse_mix` | `pN_pn_rev_mix` | 0 … 1 | 0 | 0..1 | Mezcla con la nota al revés |
| `piano.reverse_length` | `pN_pn_rev_len` | 0,3 … 3,5 | 1,5 | s | Cuánto tarda en crecer la nota al revés |

#### Capas — E.Piano (`epiano`)

| Clave JSON | id | Rango | Por defecto | Unidad | Qué hace |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `epiano.type` | `pN_ep_type` | Tine · Reed | Tine |  | Tine (Rhodes) o Reed (Wurlitzer) |
| `epiano.bell` | `pN_ep_bell` | 0 … 1 | 0,4 | 0..1 | Ding del ataque y golpe de martillo |
| `epiano.bark` | `pN_ep_bark` | 0 … 1 | 0,35 | 0..1 | Saturación de la pastilla al tocar fuerte |
| `epiano.tone` | `pN_ep_tone` | 0 … 1 | 0,5 | 0..1 | Voicing de la pastilla |
| `epiano.decay` | `pN_ep_decay` | 0,25 … 3 | 1 | x | Escala de los tiempos de caída |
| `epiano.tremolo_rate` | `pN_ep_trem_rate` | 1 … 10 | 4,5 | Hz | Velocidad del trémolo |
| `epiano.tremolo_depth` | `pN_ep_trem_depth` | 0 … 1 | 0 | 0..1 | Profundidad del trémolo (Tine = paneo, Reed = amplitud) |

#### Capas — String (`string`)

| Clave JSON | id | Rango | Por defecto | Unidad | Qué hace |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `string.pick` | `pN_st_pick` | 0 … 1 | 0,5 | 0..1 | Dedo blando <-> púa dura |
| `string.position` | `pN_st_pos` | 0 … 1 | 0,25 | 0..1 | Punto de pulsación: puente <-> centro |
| `string.damping` | `pN_st_damp` | 0 … 1 | 0,4 | 0..1 | Pérdida de agudos por vuelta |
| `string.decay` | `pN_st_decay` | 0,25 … 3 | 1 | x | Escala del tiempo de caída |
| `string.stiffness` | `pN_st_stiff` | 0 … 1 | 0,2 | 0..1 | Rigidez (inarmonicidad de cuerda gruesa) |
| `string.noise` | `pN_st_noise` | 0 … 1 | 0,3 | 0..1 | Golpe del dedo o la púa |

#### Capas — Modal (`modal`)

| Clave JSON | id | Rango | Por defecto | Unidad | Qué hace |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `modal.type` | `pN_md_type` | Vibraphone · Marimba · Bell | Vibraphone |  | Tipo de resonador |
| `modal.hardness` | `pN_md_hard` | 0 … 1 | 0,5 | 0..1 | Baqueta blanda <-> dura |
| `modal.decay` | `pN_md_decay` | 0,25 … 3 | 1 | x | Escala del tiempo de caída |
| `modal.damping` | `pN_md_damp` | 0 … 1 | 0,3 | 0..1 | Los modos altos se apagan antes |
| `modal.position` | `pN_md_pos` | 0 … 1 | 0,3 | 0..1 | Punto de golpe: centro <-> borde |
| `modal.motor_rate` | `pN_md_mot_rate` | 1 … 10 | 5 | Hz | Velocidad del motor (trémolo) |
| `modal.motor_depth` | `pN_md_mot_depth` | 0 … 1 | 0 | 0..1 | Profundidad del motor |

#### Capas — Organ (`organ`)

En el JSON, `drawbars` es una lista de 9 enteros en el orden 16′ 5⅓′ 8′ 4′ 2⅔′ 2′ 1⅗′ 1⅓′ 1′.

| Clave JSON | id | Rango | Por defecto | Unidad | Qué hace |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `organ.drawbars[0]` | `pN_og_db1` | 0 … 8 | 8 | 0..8 | Drawbar 16' (cada paso -3 dB) |
| `organ.drawbars[1]` | `pN_og_db2` | 0 … 8 | 8 | 0..8 | Drawbar 5 1/3' (cada paso -3 dB) |
| `organ.drawbars[2]` | `pN_og_db3` | 0 … 8 | 8 | 0..8 | Drawbar 8' (cada paso -3 dB) |
| `organ.drawbars[3]` | `pN_og_db4` | 0 … 8 | 0 | 0..8 | Drawbar 4' (cada paso -3 dB) |
| `organ.drawbars[4]` | `pN_og_db5` | 0 … 8 | 0 | 0..8 | Drawbar 2 2/3' (cada paso -3 dB) |
| `organ.drawbars[5]` | `pN_og_db6` | 0 … 8 | 0 | 0..8 | Drawbar 2' (cada paso -3 dB) |
| `organ.drawbars[6]` | `pN_og_db7` | 0 … 8 | 0 | 0..8 | Drawbar 1 3/5' (cada paso -3 dB) |
| `organ.drawbars[7]` | `pN_og_db8` | 0 … 8 | 0 | 0..8 | Drawbar 1 1/3' (cada paso -3 dB) |
| `organ.drawbars[8]` | `pN_og_db9` | 0 … 8 | 0 | 0..8 | Drawbar 1' (cada paso -3 dB) |
| `organ.percussion` | `pN_og_perc` | Off · 2nd · 3rd | Off |  | Percusión (disparo único) |
| `organ.percussion_fast` | `pN_og_perc_fast` | on/off | on |  | Caída rápida (0,2 s) o lenta (1 s) |
| `organ.click` | `pN_og_click` | 0 … 1 | 0,4 | 0..1 | Clic de los contactos |
| `organ.vibrato` | `pN_og_vib` | Off · V1 · V2 · V3 · C1 · C2 · C3 | Off |  | Escáner de vibrato/chorus |

#### Capas — FM (`fm`)

| Clave JSON | id | Rango | Por defecto | Unidad | Qué hace |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `fm.algorithm` | `pN_fm_alg` | 4>3>2>1 · 4>3 + 2>1 · (4>3, 2)>1 · 4, 3, 2>1 · 4>3 + 2 + 1 | 4>3 + 2>1 |  | Algoritmo (> = modula a) |
| `fm.feedback` | `pN_fm_fb` | 0 … 1 | 0 | 0..1 | Realimentación del operador 4 |
| `fm.key_scale` | `pN_fm_key` | 0 … 1 | 0 | 0..1 | Menos índice en agudos |

#### Capas — FM, cada operador (`fm.operators[0..3]`)

En el id, `fmK` es el operador K (1–4). Por defecto, nivel 0,8 en el operador 1, 0,35 en el 2 y 0 en el 3 y el 4.

| Clave JSON | id | Rango | Por defecto | Unidad | Qué hace |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `ratio` | `pN_fmK_ratio` | 0,25 … 16 | 1 | x | Razón de frecuencia |
| `level` | `pN_fmK_level` | 0 … 1 | 0,8 | 0..1 | Portadora: volumen · modulador: índice |
| `velocity` | `pN_fmK_vel` | 0 … 1 | 0,5 | 0..1 | Sensibilidad a la velocidad |
| `attack` | `pN_fmK_a` | 0,5 … 10000 | 1 | ms | Ataque |
| `decay` | `pN_fmK_d` | 1 … 20000 | 800 | ms | Caída |
| `sustain` | `pN_fmK_s` | 0 … 1 | 0,4 | 0..1 | Sostenido |
| `release` | `pN_fmK_r` | 1 … 20000 | 300 | ms | Relajación |

#### Modulación (`modulation`)

Las ranuras van en `modulation.matrix[0..3]`; en el id, `mod_K_` es la ranura K (1–4).

| Clave JSON | id | Rango | Por defecto | Unidad | Qué hace |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `macro_1` | `macro_1` | 0 … 1 | 0 | 0..1 | Macro 1 (solo fuente de la matriz) |
| `macro_2` | `macro_2` | 0 … 1 | 0 | 0..1 | Macro 2 (solo fuente de la matriz) |
| `matrix[K-1].source` | `mod_K_src` | Off · Velocity · Key · LFO · Filter Env · Macro 1 · Macro 2 · Mod Wheel | Off |  | Fuente |
| `matrix[K-1].destination` | `mod_K_dst` | Cutoff · Pitch · Level · Pan · PWM · Timbre · Sync | Cutoff |  | Destino |
| `matrix[K-1].amount` | `mod_K_amt` | -1 … 1 | 0 | -1..1 | Cantidad (±1 = Cutoff ±4 oct · Pitch ±12 st · Level ±24 dB · Pan ±1 · PWM ±0,45) |

#### Efectos (`fx`)

| Clave JSON | id | Rango | Por defecto | Unidad | Qué hace |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `drive` | `fx_drive` | 0 … 1 | 0 | 0..1 | Saturación del master (0 = apagado) |
| `leslie.on` | `fx_leslie_on` | on/off | off |  | Altavoz giratorio |
| `leslie.speed` | `fx_leslie_speed` | Slow · Fast · Wheel | Wheel |  | Velocidad (Wheel = rueda) |
| `leslie.drive` | `fx_leslie_drive` | 0 … 1 | 0,2 | 0..1 | Previo de válvulas |
| `leslie.mix` | `fx_leslie_mix` | 0 … 1 | 1 | 0..1 | Mezcla |
| `chorus.on` | `fx_chorus_on` | on/off | off |  | Chorus / Phaser / Flanger |
| `chorus.mode` | `fx_chorus_mode` | Chorus I · Chorus II · Chorus I+II · Phaser · Flanger | Chorus I |  | Modo |
| `chorus.mix` | `fx_chorus_mix` | 0 … 1 | 0,5 | 0..1 | Mezcla |
| `chorus.rate` | `fx_mod_rate` | 0,05 … 8 | 0,4 | Hz | Velocidad (solo Phaser y Flanger) |
| `chorus.feedback` | `fx_mod_fdbk` | 0 … 0,9 | 0,5 | 0..0.9 | Realimentación (solo Phaser y Flanger) |
| `delay.on` | `fx_delay_on` | on/off | off |  | Eco |
| `delay.time` | `fx_delay_time` | 10 … 2000 | 375 | ms | Tiempo |
| `delay.feedback` | `fx_delay_feedback` | 0 … 0,95 | 0,35 | 0..0.95 | Realimentación |
| `delay.mix` | `fx_delay_mix` | 0 … 1 | 0,25 | 0..1 | Mezcla (aditiva) |
| `reverb.on` | `fx_reverb_on` | on/off | off |  | Reverberación |
| `reverb.size` | `fx_reverb_size` | 0 … 1 | 0,5 | 0..1 | Tamaño |
| `reverb.decay` | `fx_reverb_decay` | 0,3 … 10 | 2 | s | RT60 |
| `reverb.tone` | `fx_reverb_tone` | 0 … 1 | 0,6 | 0..1 | Oscura (1,5 kHz) <-> brillante (16 kHz) |
| `reverb.mix` | `fx_reverb_mix` | 0 … 1 | 0,2 | 0..1 | Mezcla (aditiva) |
| `eq.low` | `fx_eq_low` | -12 … 12 | 0 | dB | Estantería 120 Hz |
| `eq.mid` | `fx_eq_mid` | -12 … 12 | 0 | dB | Campana 1 kHz |
| `eq.high` | `fx_eq_high` | -12 … 12 | 0 | dB | Estantería 8 kHz |

---

## 4. El JSON legible

### 4.1 Reglas

- Solo `name` es obligatorio. **Lo que falta toma el valor por defecto** del plugin, igual que el preset Init.
- Una capa que aparece en `partials` queda **activa** salvo que ponga `"active": false`. Para dejar una capa vacía en medio, escribe `{ "active": false }`.
- Las listas (motor, onda, filtro, algoritmo, fuente o destino…) se escriben **por su nombre**, sin importar mayúsculas ni espacios (`"Chorus I+II"`, `"4>3 + 2>1"`), o por su índice.
- Los on/off van como `true` / `false`.
- Las unidades son las del plugin: dB, ms, Hz, s, cents; **los porcentajes van de 0 a 1** (0,5 = 50 %).
- La matriz es una lista de hasta 4 ranuras. La posición de la ranura no cambia el sonido.
- `description` y `notes` son libres: no se guardan en el `.zpreset`.
- `raw` permite fijar cualquier parámetro por su id del plugin (`{"raw": {"p1_flt_cutoff": 400}}`) y se aplica al final.
- Una clave mal escrita, una opción que no existe o un valor fuera de rango **dan error** con la lista de lo que vale. Con `--clamp` los valores fuera de rango se recortan y se avisa.
- `category`: una de las 13 de fábrica para el banco; en la carpeta del usuario el plugin la muestra como User.

### 4.2 Ejemplo mínimo

```json
{
  "name": "Mi Bajo Simple",
  "category": "Bass",
  "global": { "voice_mode": "Mono", "glide_time": 30 },
  "partials": [
    {
      "engine": "Analog",
      "level": -8,
      "osc":    { "wave": "Square", "pulse_width": 0.3 },
      "filter": { "type": "LP24", "cutoff": 300, "resonance": 0.3, "env_amount": 0.6, "key_track": 0.3, "decay": 250 },
      "amp":    { "attack": 1, "decay": 500, "sustain": 0.8, "release": 80, "velocity": 0.5 }
    }
  ],
  "modulation": {
    "matrix": [
      { "source": "Macro 1", "destination": "Cutoff", "amount": 0.5 },
      { "source": "Macro 2", "destination": "PWM",    "amount": 0.8 }
    ]
  }
}
```

En `ejemplos/` hay también **Campana Sobre Pad** (pad Analog con unison y campana FM una octava arriba) y la plantilla **Init completa**, con los 474 parámetros y sus valores por defecto.

### 4.3 Ejemplo leído de fábrica (`to-json --clean`)

Así queda *Jazz Organ* al convertirlo, quitando lo que no suena:

```json
{
  "name": "Jazz Organ",
  "category": "Organ",
  "partials": [
    {
      "active": true,
      "engine": "Organ",
      "level": -8.5,
      "organ": { "drawbars": [8, 8, 8, 0, 0, 0, 0, 0, 0], "percussion": "3rd", "click": 0.5, "vibrato": "C3" },
      "filter": { "type": "LP12", "cutoff": 12000, "resonance": 0, "key_track": 0 },
      "amp": { "attack": 3, "decay": 10, "sustain": 1, "release": 45, "velocity": 0 }
    }
  ],
  "modulation": {
    "matrix": [
      { "source": "Macro 1", "destination": "Timbre", "amount": 1 },
      { "source": "Macro 2", "destination": "Cutoff", "amount": -1 }
    ]
  },
  "fx": {
    "leslie": { "on": true, "drive": 0.15 },
    "chorus": { "on": false },
    "delay": { "on": false },
    "reverb": { "on": true, "size": 0.35, "decay": 1.2, "tone": 0.5, "mix": 0.1 }
  }
}
```

---

## 5. Convenciones de la librería de fábrica

Para que un preset nuevo se comporte como los de fábrica en directo:

- **Macro 1 = brillo** y **Macro 2 = color**, en las ranuras 1 y 2 de la matriz. Combinaciones usadas en los 100 presets:

  | Tipo de preset | Ranura 1 (Macro 1) | Ranura 2 (Macro 2) | Presets |
  | :--- | :--- | :--- | ---: |
  | Pianos, E.Pianos y sonidos FM | Timbre +0,5 | Cutoff −1 | 19 |
  | Analog con capa de pulso | Cutoff +0,5 (o +1) | PWM +0,8 | 26 |
  | Órganos, mallets y keys modales | Timbre +1 | Cutoff −1 (o −0,5 en mallets) | 17 |
  | String (plucks, keys) y bajos con color | Cutoff +0,5 | Timbre +1 (o +0,6) | 17 |
  | Solo sierras (sin pulso) | Cutoff +0,5 (o +1) | Cutoff −0,5 | 21 |

- La **rueda** añade vibrato: `lfo.wheel` entre 0,12 y 0,3 con `lfo.destination = Pitch` (en los pads, más movimiento del LFO).
- **Órganos y clave**: `amp.velocity = 0` (sin dinámica, como el instrumento real).
- **Volumen**: nivel de las capas ajustado para que el acorde Do3‑Mi3‑Sol3 a v100 mida **−18 LUFS**, con `master_gain` a 0 dB y `velocity_curve` Normal en los 100 presets. El conversor **no mide volumen**. Hay tres maneras de nivelar: ajustar `level` de oído con el medidor PEAK/LUFS del plugin, meter el preset en la lista de hechos a mano y pasar `rk61_render --make-library`, o —lo más rápido— `rk61_render --level carpeta_con_zpreset carpeta_salida`, que nivela a −18 LUFS con las mismas reglas (limitador incluido), hace el control de calidad y guarda los presets en `carpeta_salida/<Categoría>/`. Con `RK61_REPORT=informe.md` escribe la tabla de resultados.
- Valores de referencia de la librería por categoría (capa principal; mín / mediana / máx):

  | Categoría | Presets | Capas | Motores | Amp attack (ms) | Amp release (ms) | Cutoff Analog (Hz) | Efectos habituales |
  | :--- | ---: | :--- | :--- | :--- | :--- | :--- | :--- |
  | Piano | 7 | 1 | Piano, FM | 1 | 90 / 200 / 2500 | — | Reverb |
  | E.Piano | 7 | 1 | E.Piano, FM | 1–2 | 120 / 180 / 350 | — | Reverb, chorus |
  | Organ | 8 | 1 (una de 2) | Organ, Analog, FM | 1 / 3 / 3 | 45 / 45 / 2500 | 1800 | Reverb, Leslie |
  | Keys | 5 | 1–2 | String, Modal | 1 | 60 / 350 / 700 | — | Reverb |
  | Pad | 10 | 2 (1–3) | Analog (+ Modal, FM, String) | 1 / 500 / 700 | 500 / 1500 / 2300 | 620 / 1500 / 2000 | Chorus + reverb |
  | Strings | 5 | 2 (1–3) | Analog, String, Modal | 1 / 220 / 450 | 120 / 700 / 900 | 2800 / 3200 / 4200 | Chorus + reverb |
  | Brass | 5 | 1–3 | Analog, FM | 1 / 8 / 120 | 200 / 280 / 2500 | 480 / 750 / 900 | Chorus + reverb |
  | Hits | 3 | 1–4 | Analog, FM | 0,5 / 1 / 6 | 260 / 500 / 2500 | 500 / 1100 / 1100 | Reverb |
  | Poly | 6 | 2–3 | Analog, FM | 1 / 2 / 35 | 250 / 320 / 350 | 1000 / 1300 / 1800 | Chorus + reverb |
  | Lead | 10 | 1 (hasta 3) | Analog, FM | 1 / 4 / 70 | 140 / 200 / 700 | 800 / 1500 / 6000 | Delay + reverb |
  | Pluck | 10 | 1 (o 2) | String, Analog, FM | 1 | 70 / 250 / 2500 | 2200 | Reverb |
  | Bass | 15 | 2 (1–3) | Analog, String, FM | 1 / 1 / 6 | 70 / 90 / 350 | 230 / 420 / 1800 | Pocos; drive en 3 |
  | Mallet | 9 | 1 | Modal, FM | 1–2 | 250 / 500 / 4000 | — | Reverb |

---

## 6. El conversor `rk61_preset.py`

Python 3.8 o posterior, sin dependencias. En Windows: `py rk61_preset.py …`.

| Orden | Qué hace |
| :--- | :--- |
| `to-preset sonido.json [-o salida]` | JSON → `.zpreset`. Admite varios archivos o carpetas; con varios, `-o` es la carpeta de salida. El archivo se llama como `name`. Opciones: `--category`, `--clamp` |
| `to-json preset.zpreset [-o salida]` | `.zpreset` → JSON con todo lo que difiere del valor por defecto. Es **exacto**: al volver a convertirlo sale el mismo archivo |
| `to-json … --clean` | Solo lo que influye en el sonido: quita capas apagadas, secciones de otros motores, efectos apagados, ranuras vacías y el ruido de redondeo (45 en vez de 44.999996). Es para leer o para dar a una IA de referencia; al volver a convertirlo suena igual, pero el archivo no es idéntico |
| `to-json … --full` | Los 474 parámetros |
| `validate archivo…` | Comprueba `.json` o `.zpreset` sin escribir nada, con avisos de sentido común (ninguna capa activa, portadoras FM a 0, filtro cerrado, drawbars a 0…) |
| `init -o plantilla.json` | Plantilla con todos los valores por defecto (preset Init) |
| `schema -o rk61_preset.schema.json` | JSON Schema del formato (autocompletado en VS Code, validación de lo que genere una IA) |
| `params [--all]` | Tabla de parámetros en TSV |
| `cpp-table -o ../Source/Presets/RecipeTable.h` | La misma tabla como cabecera C++, para la exportación del plugin (D-091) |

Para usar el resultado:

- **Como preset propio**: copia el `.zpreset` a `%APPDATA%\Rubikeys\RK-61\Presets\` y abre el plugin, o ábrelo con **Load** desde cualquier carpeta.
- **Como preset de fábrica**: déjalo en `Presets/Libreria/<Categoría>/`, nivélalo (apartado 5) y vuelve a compilar.

En VS Code, añade `"$schema": "./rk61_preset.schema.json"` al principio del JSON para tener autocompletado y comprobación de rangos mientras escribes.

**Comprobado**: los 100 presets de fábrica pasan a JSON y vuelven a `.zpreset`. Los 51 que traen los 474 parámetros salen **idénticos byte a byte**, incluidos el formato de los números, el orden y el corte de líneas de JUCE. Los 49 antiguos salen con los mismos valores más los 7 parámetros nuevos con su valor por defecto, que es lo que hace el plugin al cargarlos. Los 303 JSON generados cumplen el esquema.

**Mantenimiento**: la tabla de parámetros está dentro de `rk61_preset.py` y sale de `ParameterLayout.cpp`. Si el plugin añade un parámetro, se añade una línea en la tabla y se regenera la cabecera del plugin con `cpp-table`. Si sube `presetFormatVersion`, hay que subir `FORMAT_VERSION`. Si la cabecera queda desfasada, el plugin se niega a exportar y lo avisa.

**Desde el plugin**: el menú **...** de la barra de presets tiene **Export recipe**, que escribe la receta `.json` de lo que suena (el mismo JSON que `to-json`, modo exacto) y su `.zpreset` al lado. Para leerla más corta, pásala por `to-preset` y luego `to-json --clean`.

---

## 7. Generar presets con una IA

Dale a la IA este documento y `rk61_preset.schema.json`, y como referencia uno o dos presets de fábrica de la categoría pasados por `to-json --clean`. Pídele **solo el JSON**. Un encargo que funciona bien:

> Diseña un preset para el Rubikeys RK-61 siguiendo el mapa del sonido y el esquema adjuntos. Sonido: «pad cálido de los 80 con un brillo que se abre despacio». Usa 1 o 2 capas, Macro 1 = brillo y Macro 2 = color según las convenciones de fábrica, y la rueda para el vibrato. Devuelve solo el JSON válido según el esquema, con `name`, `category` y `description`.

Después: `rk61_preset.py validate` (o directamente `to-preset`, que valida), escuchar, ajustar `level` y repetir.
