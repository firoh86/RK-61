# Arquitectura — Rubikeys RK-61

Última actualización: 2026-12-16 (D-071). Las secciones por motor llevan la fase en que se hicieron.

## 1. Vista general

```
 GO:KEYS 3 ──USB MIDI──▶ JUCE (Standalone o host VST3)
                              │  MidiBuffer + AudioBuffer
                              ▼
                     PluginProcessor::processBlock
                      │ 1. ¿Panic pendiente?  → VoiceManager::panic()
                      │ 2. updateParameters() → copia atómicos del APVTS
                      │ 3. MIDI con precisión de muestra:
                      │      render hasta el evento → handleMidiMessage → …
                      │ 4. MasterFX: Chorus → Delay → Reverb → EQ 3 bandas
                      │ 5. Master Gain (suavizado) → limitador look-ahead (−0,3 dBFS)
                      │ 6. Medidor de salida: pico + LUFS (ITU-R BS.1770) → UI
                      ▼
                     VoiceManager ──▶ 32 × SynthVoice ──▶ 4 × Partial (7 motores)
                                                          unison 1–7 → filtro SVF → ADSR amp
                                                          + ADSR filtro + LFO
```

| Archivo | Responsabilidad |
| :--- | :--- |
| `PluginProcessor` | Ciclo de audio, parámetros, estado del DAW, punto de entrada del plugin |
| `Parameters/ParameterIDs.h` | IDs estables, enums de elección, `maxVoices`, versión de formato |
| `Parameters/ParameterLayout` | Rangos, valores por defecto y formato de texto de cada parámetro |
| `SynthEngine/VoiceManager` | Asignación y robo de voces, Mono/Poly, glide, pedal, pitch bend, CC de pánico |
| `SynthEngine/SynthVoice` | Una voz: nota, glide, bend, fundido de robo, medio pedal; mezcla sus 4 parciales |
| `SynthEngine/Partial` | Una capa de sonido (modo Analog): unison, filtro, 2 ADSR, LFO, nivel y panorama |
| `SynthEngine/DSP/Oscillators.h` | Saw/Square con PolyBLEP (pulso sin continua, D-046), Triangle, Sine, ruido xorshift, ondas de distorsión de fase PD Saw / PD Pulse / PD Reso (D-073) |
| `SynthEngine/DSP/SvfFilter.h` | Filtro TPT estéreo: LP24, LP12, HP, BP, Notch (D-066), Vowel (D-069) |
| `SynthEngine/DSP/Lfo.h` | LFO con 5 formas y retardo de entrada |
| `SynthEngine/DSP/Envelope.h` | ADSR exponencial con release escalable o congelable |
| `Presets/PresetManager` | XML `<RK61Preset formatVersion=…>` para presets y para el estado del DAW; banco de fábrica + usuario (D-057) |
| `PluginEditor` + `UI/` | Interfaz "Stealth Monolith": contenido de 1316×740 escalado a la ventana, teclado en pantalla y pantalla completa (D-070) |
| `SynthEngine/MasterFX.h` | Cadena de efectos master y sus parámetros (`MasterFxParams`) |
| `SynthEngine/FX/DelayLine.h` | Línea de retardo con lectura Hermite, filtros de un polo, valor suavizado |
| `SynthEngine/FX/Drive.h` | Saturación del master (D-072): tanh asimétrico con sobremuestreo 2×, compensación de nivel; primera etapa de la cadena |
| `SynthEngine/FX/Leslie.h` | Altavoz giratorio: previo, bocina y tambor con inercia (Fase 11b) |
| `SynthEngine/FX/Chorus.h` | Chorus estilo Juno (modos I, II, I+II) y, en el mismo efecto, Phaser (6 pasos todo) y Flanger (D-067) |
| `SynthEngine/FX/StereoDelay.h` | Delay estéreo con realimentación filtrada y saturada |
| `SynthEngine/FX/Reverb.h` | Reverb FDN de 8 líneas (Hadamard, difusores, modulación, RT60 exacto) |
| `SynthEngine/FX/Eq3.h` | EQ de 3 bandas fijas (RBJ) |
| `SynthEngine/DSP/SafetyLimiter.h` | Limitador de seguridad con look-ahead de 1,5 ms |
| `SynthEngine/DSP/LoudnessMeter.h` | Medidor de salida: pico dBFS, LUFS momentáneo (400 ms) y a corto plazo (3 s) |
| `UI/ThemeColors.h` | Paleta "Stealth Monolith" (acento `#B92D42`) |
| `Tools/OfflineRender` | Render sin tarjeta de sonido y pruebas automáticas |

## 2. Hilos

| Hilo | Qué hace | Qué NO hace |
| :--- | :--- | :--- |
| Audio (`processBlock`) | Lee atómicos del APVTS, procesa MIDI y voces | Reservar memoria, archivos, locks, UI |
| Mensajes (UI) | Editor, presets, diálogos | Tocar las voces directamente |

Comunicación UI → audio: `requestPanic()` (flag atómico). Audio → UI, todo con atómicos que el editor lee a 30 Hz:
- `MidiMonitorState`;
- pico y LUFS del `LoudnessMeter`;
- reducción máxima del limitador.

## 3. Gestión de voces

- **32 voces preasignadas** (`std::array`): nunca se reserva memoria al tocar.
- **Poly**, por orden:
  1. Si la tecla ya suena, se reutiliza su voz; el ataque parte del nivel actual, sin clic.
  2. Si no, se usa una voz libre.
  3. Si no hay voces libres, se **roba** con un fundido de 4 ms, por prioridad:
     - en release → sostenida por el pedal → tecla pulsada;
     - y dentro de cada grupo, la más antigua.
- **Mono:**
  - pila de 16 notas con prioridad a la última;
  - legato sin redisparar la envolvente;
  - al soltar, vuelve a la nota anterior que siga pulsada.
- **Glide:** lineal en semitonos.
  - `Always`: desliza siempre desde la última nota tocada.
  - `Legato`: desliza solo si hay otra tecla pulsada.
- **Medio pedal (CC64 continuo).** Al soltar una tecla con el pedal en posición *p*:
  - *p* ≥ 0,95: la nota sigue su envolvente. Si ya estaba en release, el nivel se **congela**, igual que con los apagadores levantados.
  - 0,02 < *p* < 0,95: release alargado ×1/(1−*p*/0,95)², con un máximo de ×200.
  - *p* ≤ 0,02: release normal.
- **Caso límite:** si la tecla se suelta durante el fundido de robo (4 ms), la nota pendiente arranca y se suelta enseguida, así que no se queda colgada.

## 4. El parcial analógico (Fase 2)

```
 por voz ─▶ Partial ─┬─ unison (1–7 osc., desafinados ±detune, abiertos ±spread)
                     ├─ filtro SVF estéreo (cutoff × 2^(keytrack + env + vel + LFO))
                     ├─ ADSR de amplitud × nivel × velocidad × trémolo
                     └─ panorama (potencia constante)
```

- **Ritmo de control:** el render trabaja en sub-bloques de **16 muestras** (0,33 ms a 48 kHz). En cada sub-bloque se recalculan una vez el tono (glide + bend + tune + LFO), el LFO, el cutoff (`tan()`) y el panorama. Las envolventes y el audio van muestra a muestra. Así el peor caso cuesta poco y no hay "zipper".
- **Unison:**
  - las relaciones de afinación y las ganancias L/R solo se recalculan cuando cambian `unison`, `detune` o `spread`;
  - normalización 1/√n;
  - con unison > 1, fases aleatorias en cada nota;
  - los osciladores añadidos con la nota sonando también arrancan con fase aleatoria, así que el volumen no cae al girar el control.
- **Envolventes por parcial:** cada parcial tiene sus dos ADSR. La voz las controla todas a la vez (noteOn, noteOff, medio pedal, congelado), con el mismo comportamiento que en la Fase 1.
- **Voz activa:** mientras algún parcial **activo** tenga su envolvente de amplitud en marcha.
- **Rendimiento medido** (Linux, equipo de pruebas de 2 núcleos): peor caso de 32 voces × 4 parciales × unison 7 a **≈ 7× tiempo real**, unos 14 % de un núcleo.

## 5. Efectos master (Fase 3)

Cadena: (espacio del piano, §5c) → Drive (D-072) → Leslie (Fase 11b, ver §5h) → Chorus → Delay → Reverb → EQ.


- **Encender y apagar sin clics.** El chorus funde la señal húmeda en 30 ms. El delay y la reverb funden su **entrada** (20 ms): al apagarlos, la cola se extingue de forma natural, como en un equipo de directo.
- **Sin coste cuando están apagados.** Cada efecto deja de procesar en cuanto está apagado y sin nada pendiente: el delay después de un ciclo completo en silencio, la reverb tras 0,5 s en silencio.
- **Chorus:**
  - una línea modulada por canal, con LFO triangular en fase opuesta L/R;
  - retardo central de 3,5 ms y ±1,85 ms (I/II) o 3,3 ± 0,25 ms (I+II);
  - paso bajo de 9 kHz, como el BBD.
- **Delay:**
  - lectura Hermite y deslizamiento del tiempo;
  - realimentación con paso alto de 150 Hz, paso bajo de 5 kHz y saturación suave, así que no se desboca;
  - al preparar, el tiempo se fija sin deslizar, para que un preset no arranque con efecto de cinta.
- **Reverb FDN:**
  - predelay de 12 ms y 4 difusores all-pass;
  - 8 líneas de 31,7–65,4 ms × (0,5 + 1,5·Size);
  - matriz de Hadamard;
  - ganancia por línea 10^(−3·L/(RT60·fs));
  - paso bajo por línea (Tone) y modulación de ±0,25 ms.
- **EQ:** biquads RBJ, que solo se recalculan al cambiar una ganancia. Con las 3 bandas a 0 dB no se procesa.
- **Coste:** el peor caso de voces con todos los efectos sigue a ≈ 7× tiempo real; los efectos apenas cuestan.

## 5b. Interfaz y matriz de modulación (Fase 4)

- **Matriz.** 4 ranuras fuente → destino × cantidad, global para los 4 parciales. Se aplica a ritmo de control (sub-bloques de 16 muestras) dentro de `Partial::render`. La rueda se suaviza ~10 ms en `VoiceManager`.
- **Ventana.** `PluginEditor` contiene un componente interior de 1316×740 que se escala con una transformación según el ancho (1070–1800 de ancho, proporción fija; en pantalla completa se ensancha hasta 16:9). Todo se diseña en esas coordenadas.
- **Componentes** (`Source/UI`): `StealthLookAndFeel` (perilla de arco de acero, rojo al estar activa), `StealthControls` (perilla, barra, toggle y combo con `ParameterAttachment` propio: arrastre relativo, Shift = fino ×0,2, doble clic = por defecto, rueda del ratón; el nombre se sustituye por el valor al pasar), `TopBar`, `PartialSelector` (4 keycaps; clic derecho: copiar, pegar, inicializar), `PartialEditor` (Oscilador · Filtro · Envolventes · LFO), `ModMatrix`, `MasterFx` (cuadrícula 2×2), `StatusBar`.
- **Controles sin efecto** (Pulse W sin onda Square; Detune/Spread sin unison) se atenúan.
- **Hilos.** La interfaz solo lee atómicos y APVTS; los medidores se refrescan a 30 Hz y la matriz a 10 Hz.

- **Aspecto (D-044).** Chasis carmesí con grano de grafito (`Theme::drawChassis`, imagen de ruido de 128×128 generada una vez y en mosaico), paneles de grafito con bisel (`Theme::drawPanel`) y cian como color de estado.
- **Visores** (`Source/UI/Visualizers.*`): curva del filtro, envolventes y forma de onda. El editor los refresca a 30 Hz y cada uno solo repinta si cambian sus parámetros. El osciloscopio lee `PluginProcessor::ScopeBuffer`: 4096 muestras mono de la salida, escritas por el hilo de audio con un índice atómico (sin bloqueos ni asignaciones).

## 5c. Motor Piano (Fase 5)

Código en `Source/SynthEngine/Physical/PianoModel.h`. El parcial lo usa **en lugar de los osciladores** (D-033); filtro, envolvente de amplitud, LFO y matriz siguen en la cadena.

- **Modelo modal-aditivo.** Cada parcial armónico n de la cuerda son dos resonadores (rotación compleja con caída exponencial, un producto complejo por muestra, sin tablas ni seno por muestra):
  - *prompt*: caída rápida, frecuencia exacta;
  - *aftersound*: caída lenta, desafinado unos cents (batido entre cuerdas).
  Esa doble caída es la firma del piano.
- **Frecuencias:** f_n = n·f0·√(1 + B·n²), con B según la nota (más alto en graves y agudos).
- **Amplitud:** punto de golpeo a 1/8 de la cuerda (anula el 8.º parcial), paso bajo del martillo cuyo corte sube con la velocidad y la dureza, pendiente 1/√n e inclinación de "cuerpo".
- **Caída (T60):** el fundamental baja con la altura (≈ 40 s en La0, ≈ 8 s en La4) y los parciales agudos caen antes. El prompt cae a ~60 % del tiempo del aftersound (mínimo 120 ms).
- **Ruido de martillo:** clic de fieltro (paso bajo, 6 ms) y golpe grave (220 Hz, 30 ms), más fuerte con la velocidad y en graves.
- **Estéreo:** cada modo tiene su posición (reparto por sección áurea); el aftersound se abre el doble que el ataque, escalado por Width.
- **Nivel:** se normaliza la energía de los primeros 250 ms (con tope de +5 dB), de modo que el nivel es parecido en todo el registro (≈ 5 dB de diferencia entre La0 y Do8); los graves se recortan hasta 3,5 dB para que los picos a v127 no lleguen al limitador. La dinámica la da Velocity > Level.
- **Altura en vivo:** pitch bend, glide y vibrato recalculan la rotación de cada modo solo cuando cambia el tono (ratio respecto a la nota original).
- **Voces:** hasta 64 modos por nota (menos en agudos: solo hasta 17 kHz). Un modo se descarta cuando su amplitud cae por debajo de −90 dB, y la voz se libera sola cuando no queda ninguno, aunque la tecla siga pulsada (sin consumir CPU).
- **Coste medido:** 24 notas con pedal ≈ 11 % de un núcleo en el equipo de pruebas.
- **Reverse (Fase 12, D-061):** una segunda copia de los modos con la caída invertida (rotación de módulo > 1). Cada modo arranca donde estaría tras "Length" y crece hasta su valor de ataque; los que caen deprisa (los agudos) aparecen al final, así que el sonido se abre al crecer. Entra además desde el silencio (curva cuadrática). Pasado "Length", vuelve a caer con normalidad; al soltar, la envolvente del parcial lo corta. Los modos de caída muy rápida limitan su recorrido a −240 dB para que el crecimiento quepa en coma flotante. Sin golpe de martillo en la parte invertida.
- **Espacio del piano (Fase 12, `Physical/PianoSpace.h`):** una sola etapa para todo el sintetizador, antes de los efectos master. Las notas en modo Piano le mandan señal por dos envíos (Resonance y Room del parcial):
  - 48 cuerdas por simpatía (Do2–Si5), cada una un filtro peine afinado con paso bajo en el lazo (los armónicos altos se apagan antes). Solo vibran las cuerdas libres: con el pedal (y medio pedal) todas; sin él, las de las teclas pulsadas. Una cuerda con apagador deja de recibir señal y se apaga en ~0,1 s. T60 libre ≈ 7 s en el grave, más corto en el agudo. Estéreo desde el sitio del pianista (graves a la izquierda);
  - sala: 6 reflexiones tempranas por canal (7–46 ms) con un paso bajo suave a 5,5 kHz;
  - sin señal y en silencio no procesa. Coste del acorde denso con pedal: ≈ 6–7 % de un núcleo (con el resto de la nota).

## 5d. Motor FM (Fase 6)

Código en `Source/SynthEngine/FM/FmModel.h` (el feedback del operador 4 se realimenta con su envolvente, D-071). Igual que el piano, el parcial lo usa **en lugar de los osciladores** (D-036); filtro, LFO y matriz siguen en la cadena.

- **Operadores:** 4, cada uno con fase propia, seno de tabla (4096 puntos, interpolación lineal) y envolvente ADSR propia.
- **Algoritmos:** 5 topologías (ver PARAMETROS). Las portadoras suman a la salida; los moduladores entran en la fase del operador siguiente. Feedback solo en el operador 4.
- **Índice:** `level² × velocidad × escala por tecla × multiplicador de matriz × 2 ciclos`. La ganancia de portadora es `level² × velocidad`.
- **Control:** sub-bloques de 16 muestras; la altura se recalcula en vivo para bend, glide y vibrato.
- **Envolvente de amplitud del parcial:** solo puerta; su release es el mayor release de portadora + 20 ms.
- **Vida de la voz:** el modelo está activo mientras alguna portadora audible no esté en reposo; con sustain 0 la voz se libera sola aunque la tecla siga pulsada.
- **Coste medido:** 24 notas con 4 operadores ≈ 7 % de un núcleo.

## 5e. Motor E.Piano (Fase 7)

Código en `Source/SynthEngine/Physical/EPianoModel.h`. Igual que Piano y FM, sustituye a los osciladores del parcial (D-040).

- **Vibración:** viga en voladizo con resonadores de rotación compleja: fundamental (T60 según registro: Tine ≈ 7 s en Do4, Reed ≈ 3,6 s) y dos modos inarmónicos (Tine ×6,27 y ×17,55) (el "ding", decenas a cientos de ms), según Bell y velocidad. El golpe arranca con desplazamiento 0 y un contacto de martillo de 2 ms (sin clic).
- **Amplitud física** 0,06–1 según la velocidad: de ella depende cuánto satura la pastilla, así que la dinámica cambia el timbre.
- **Pastilla Tine (electromagnética):** `tanh(drive·u + offset) − tanh(offset)`; Bark sube el drive y Tone el offset (asimetría → armónicos pares).
- **Reed (tipo Wurlitzer, rehecho en la Fase 12, D-062):**
  - **Lengüeta:** además del fundamental, un segundo resonador casi igual (batido de 0,45–1,35 Hz, distinto en cada nota) que la hace "respirar", y modos altos ×6,95 y ×19,2 (el plomo de la punta los sube).
  - **Pastilla electrostática:** `y = u + k·u²/(1+0,6|u|)`; la señal crece al acercarse la lengüeta y se encoge al alejarse. Da el 2.º armónico ya a velocidad media y más armónicos al apretar. Bark sube `k`.
  - **Preamplificador:** `tanh(g·y)/g` con `g = 1 + 4,5·Bark` (aprieta y muerde al tocar fuerte).
  - **Caja de altavoz pequeño** (4 filtros por voz): corta graves a 62 Hz, resalta el medio (1,2–3,3 kHz, +1…+12 dB) y se apaga arriba (1,7–9 kHz, 4.º orden). **Tone** mueve las tres cosas a la vez.
  - **Caída de afinación:** al golpear fuerte la nota nace hasta 9 cents por debajo y vuelve al reposo al apagarse.
  - Compensación de registro propia (`rel^-0,30`): la caja come graves.
- **Después de la pastilla:** golpe de martillo (ruido filtrado de 4 ms), bloqueo de continua (18 Hz), ajuste de nivel por registro.
- **Trémolo:** el procesador mantiene una fase global por parcial; cada nota arranca en ella, así que todas las voces van en sincronía. Tine = paneo estéreo de potencia constante; Reed = amplitud.
- **Vida de la voz:** se libera sola cuando el fundamental cae por debajo de −90 dB.
- **Coste medido:** 24 notas con trémolo ≈ 4 % de un núcleo.

## 5f. Motor String (Fase 9)

Código en `Source/SynthEngine/Physical/StringModel.h`. Sustituye a los osciladores del parcial, como los demás motores físicos.

- **Lazo (guía de ondas, Karplus-Strong ampliado):** línea de retardo con lectura fraccionaria (Hermite cúbica, admite bend y glide sin saltos) → pérdidas de un polo (Damping; las notas agudas pierden menos por vuelta) → dos pasatodo de dispersión (Stiff; coeficiente limitado en agudos para que quepa en el periodo) → ganancia de lazo calculada para el T60 de la nota (≈ 5 s en La1, más corto hacia el agudo, × Decay).
- **Afinación exacta:** se resta el retardo de fase real de las pérdidas y de la dispersión a la frecuencia de la nota (error < 0,1 Hz en las pruebas).
- **Excitación (un periodo):** ruido con paso bajo de dos polos según Pick y la velocidad, peine del punto de pulsación (Position), sin continua y normalizado; ganancia de registro +1,5 dB/oct sobre Do2. Golpe aparte (Noise).
- **Buffers en el montón:** 8192 + 4096 muestras por cuerda, reservadas en `prepare()` (no en el hilo de audio); dentro del objeto habrían hecho que el procesador ocupara ~7 MB.
- **Vida de la voz:** se libera sola a −90 dB. **Coste:** 24 cuerdas ≈ 3 % de un núcleo.

## 5g. Motor Modal (Fase 11)

Código en `Source/SynthEngine/Physical/ModalModel.h`. Sustituye a los osciladores del parcial.

- **Banco modal:** hasta 8 resonadores de rotación compleja con las razones de cada cuerpo:
  - Vibraphone: 1 : 4 : 10, más un modo casi unísono (batido del resonador).
  - Marimba: 1 : 4 : 9,2.
  - Bell: 0,5 · 1 · 1,183 · 1,506 · 2 · 2,514 · 2,662 · 3,011 (hum, prime, tercera menor, quinta, nominal…).
- **Caída:** T60 por instrumento y registro (vibráfono ≈ 7 s en Do4, marimba ≈ 1,3 s, campana ≈ 9 s), × Decay. Los modos altos duran menos, más aún con Damping.
- **Baqueta:** paso bajo de 2.º orden sobre los modos; el corte (f0 · 1,5…15,5) sube con la dureza y la velocidad. Punto de golpe: hacia el borde ganan los modos altos. Clic breve filtrado.
- **Nivel:** energía inicial normalizada (equilibrio por registro ≤ 5 dB) y calibración por instrumento.
- **Timbre:** ganancia de los modos altos (×2 con +100 %) y su caída más lenta.
- **Motor:** trémolo de amplitud con fase global del procesador (como el trémolo del E.Piano, D-042).
- **Coste:** 24 campanas (8 modos) ≈ 3,6 % de un núcleo.

## 5h. Motor Organ y Leslie (Fase 11b)

Código en `Source/SynthEngine/Physical/OrganModel.h` y `Source/SynthEngine/FX/Leslie.h`.

- **Ruedas fónicas:** 9 senos por nota (tabla con interpolación lineal) a 0,5 · 1,5 · 1 · 2 · 3 · 4 · 5 · 6 · 8 × f0. Cada paso de drawbar = −3 dB. Por encima de 5,9 kHz la rueda vuelve una octava abajo (*foldback*, como el órgano real), así que nunca hay alias.
- **Percusión:** seno a 2× o 3× que cae −40 dB en 0,2 s (Fast) o 1 s. **Disparo único**: el gestor de voces solo la arma si no había teclas pulsadas, así que en legato no suena (como en el B-3).
- **Clic de tecla:** ruido en banda (≈ 1–4 kHz) de 3 ms al pulsar y, más suave, al soltar.
- **Escáner de vibrato/chorus:** retardo modulado a 6,86 Hz (0,10 / 0,18 / 0,30 ms para V1–V3). Chorus = mitad vibrato y mitad señal directa. La fase es global (`ogScannerPhase` en el procesador), así que todas las notas se mueven juntas.
- **Sin dinámica:** la velocidad no cambia el nivel. La envolvente de amplitud funciona entera: ataque y release cortos dan la puerta del órgano.
- **Timbre:** "saca" los drawbars de 4′ en adelante (+100 % = todos a 8; −100 % = todos dentro), con subida lineal entre 0 y 1 para que no haya saltos.
- **Leslie (efecto master, el primero de la cadena):**
  - previo de válvulas: `tanh` con ganancia 1 + 7·Drive²; la compensación deja la ganancia total en 1 al nivel eficaz típico de un preset de órgano (≈ 0,12), así que encender el Leslie no sube el volumen;
  - cruce a 800 Hz: tambor (graves) y bocina (agudos);
  - cada rotor tiene Doppler (retardo modulado: bocina ±0,45 ms, tambor ±0,08 ms) y vaivén de volumen (45 % y 25 %); micrófonos a ±90° para el estéreo;
  - velocidades: bocina 0,8 / 6,7 Hz y tambor 0,67 / 5,9 Hz, con inercia (la bocina llega en ≈ 0,8 s y el tambor en ≈ 3,5 s);
  - modo **Wheel**: la rueda a la mitad o más pide la velocidad rápida;
  - apagado no procesa, pero los rotores siguen girando "en silencio" para no saltar al encender.
- **Coste:** acorde de 8 notas con los 9 drawbars y el Leslie ≈ 3–4 % de un núcleo.

## 5i. Banco de presets (D-057)

- **Fábrica:** los `.zpreset` de `Presets/Libreria/<Categoría>/` se incrustan al compilar (`juce_add_binary_data`, espacio `FactoryPresets`). Cada archivo lleva su categoría (`category="…"`, la escribe `--make-library`). No hay archivo en disco: no se pueden sobrescribir.
- **Usuario:** todos los `.zpreset` de `%APPDATA%\Rubikeys\RK-61\Presets` (y subcarpetas). No en Documentos: Windows lo protege y no deja escribir a programas nuevos (D-060). Save pide un nombre y guarda ahí; Delete manda el preset propio cargado a la papelera (D-060). Load sigue abriendo cualquier archivo.
- **Orden:** Piano, E.Piano, Organ, Keys, Pad, Strings, Brass, Poly, Lead, Pluck, Bass, Mallet; dentro, por nombre. Los del usuario van detrás. `<` y `>` recorren el banco entero en ese orden.
- **Menú:** encabezado FACTORY con un submenú por categoría y encabezado USER con los propios.
- **Estado del DAW:** guarda el nombre y la categoría, así que al reabrir la sesión el menú vuelve a señalar el preset.

## 6. Niveles

- **Por voz:** `Σ parciales (oscilador × filtro × envolvente × velocidad × nivel × panorama) × 0,7`.
- **Velocidad:** pp ≈ −30 dB respecto a ff, tras aplicar la curva elegida.
- **Medidos con Master 0 dB** (OfflineRender):

  | Caso | Pico |
  | :--- | :--- |
  | Una nota v100 (Saw, sonido por defecto) | ≈ −8,5 dBFS |
  | Una nota v100 (Sine) | ≈ −11 dBFS |
  | ff (v127) | ≈ −5 dBFS |
  | Acorde de 4 notas | ≈ −1 dBFS |
  | 32 voces | −0,3 dBFS (actúa el limitador) |

- **Limitador de seguridad** (`DSP/SafetyLimiter.h`):
  - techo −0,3 dBFS, release 80 ms;
  - **look-ahead de 1,5 ms**, latencia que se comunica al DAW;
  - la ganancia baja en rampa (mínimo deslizante, release y media móvil), así que no produce clics. Con un ataque instantáneo sí los producía: lo detectó la prueba `robo_40`.
  - En la Fase 3 se añaden ajustes y un medidor de reducción.

## 7. Pruebas automáticas (`rk61_render`)

`rk61_render` (sin argumentos) ejecuta unos 150 escenarios sobre el **procesador real** y escribe `prueba_fase1.wav` con todo el audio. Cubren:
- **Voces y MIDI:** afinación, Note On con velocidad 0, dinámica pp–ff, pedal y medio pedal, robo de voces sin clics (2.ª diferencia < 0,02), CC120/121/123, pitch bend ±2 st, mono/legato/glide, rueda de modulación.
- **Motor Analog:** formas de onda, filtros (LP24, LP12, HP, BP, Notch, Vowel), envolventes, unison (estéreo y nivel), vibrato con retardo, trémolo, sync (autocorrelación), voice drift (0 cents apagado; −2,4…+2,7 con él), capas y panorama.
- **Motores físicos y FM:** piano, FM (incluido el feedback con envolvente), E.Piano, String, Modal y Organ: afinación, registro, caída, CPU.
- **Efectos:** chorus/phaser/flanger, delay (eco exacto), reverb (RT60 real), colas al apagar, EQ, medidor LUFS (BS.1770).
- **Estado:** DAW, `.zpreset`, banco de fábrica y rechazo de versiones futuras.

`--make-library <carpeta>` genera y valida la librería (`RK61_ONLY="A,B"` limita a esos presets); `--audit <proyecto>` hace la auditoría automática (ver `AUDITORIA.md`). La suite va ≈ 150 veces más rápido que el tiempo real; `piano_cpu` depende de la velocidad del equipo (umbral 8×).
