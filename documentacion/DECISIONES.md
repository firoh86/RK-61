# Registro de decisiones

Cada decisión modifica o concreta las especificaciones originales y **manda sobre ellas**.
Formato: contexto → decisión → consecuencias. Si una decisión se revierte, se marca como *Sustituida* y se añade otra nueva.

---

## D-001 — Sin muestras: todo por síntesis
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Contexto:** la especificación preveía un modo `PCM / Multisample` con carga de `.wav`/`.flac`.
- **Decisión:** no habrá muestras. El modo C pasa a ser **`Modeled Keys`**: pianos acústicos (Grand, Upright, Felt) y eléctricos (Tine, Reed) modelados por síntesis modal-aditiva más modelos de martillo, cuerpo y pastilla.
- **Consecuencias:** desaparecen `SampleLayer`, el mapeo por notas/capas de velocidad y la carga de archivos. Los presets no guardan rutas de audio. El realismo depende del modelo: la Fase 4 es la de más investigación y ajuste.

## D-002 — El controlador objetivo es el Roland GO:KEYS 3
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Contexto:** la especificación pedía Mod Wheel, Aftertouch, CC74 y Expression. Según la ficha oficial, el GO:KEYS 3 tiene 61 teclas sensibles a velocidad, rueda de Pitch Bend, toma de pedal Hold con detección continua y USB-C class compliant (audio + MIDI).
- **Decisión:** solo se implementa lo que envía el teclado: notas + velocidad, Pitch Bend y CC64 continuo (**medio pedal**). Se omiten Mod Wheel, Aftertouch, CC74 y Expression.
- **Consecuencias:** el medio pedal pasa a ser una característica de primer nivel en el modelo de piano. Si en el futuro se usa otro teclado, añadir CC1/aftertouch es una ampliación pequeña de la Mod Matrix.

## D-003 — Macros en pantalla en lugar de controles de hardware que no existen
**Fecha:** 2026-12-15 · **Estado:** Aceptada (fuentes concretadas en D-014)
- **Decisión:** dos perillas **Macro 1 / Macro 2** en la interfaz como fuentes de la Mod Matrix, automatizables desde el DAW. Se añade la fuente `Key` (número de nota).

## D-004 — Acento principal rojo `#B92D42` *(revisada en D-044: el rojo pasa al chasis y el acento es cian)*
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Contexto:** la guía visual tenía `accentSteel #B8C0CC` como acento y `accentWarm #D4A373` para los estados activos.
- **Decisión:**
  - `accentPrimary = #B92D42` para los estados encendidos: LED `ON` del parcial, pestaña o parcial seleccionado (subrayado o filo), modulación activa, clip del medidor y arco de la perilla que se está editando.
  - Se eliminan `accentWarm` y el ámbar, para no tener dos acentos compitiendo.
  - `#B8C0CC` (`accentSteel`) se queda como indicador **neutro**: marca radial y arco de valor de las perillas en reposo.
- **Legibilidad (medida):** el rojo sobre `bgCanvas` da un contraste de 3,1:1 y sobre `bgPanel` de 2,9:1. Sirve para gráficos y bloques, **no para texto pequeño**. Si hay texto sobre un fondo rojo, se usa `textPrimary` (≈5:1).
- **Consecuencias:** las variantes atenuadas (`accentPrimaryDim`, para hover y arcos de modulación) se calculan en `ThemeColors.h` a partir del rojo base.

## D-005 — Tamaño de ventana y escalado
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:** base de **1180×740** (la de la guía visual), redimensionable entre 960×620 y 1600×1000 con **escalado proporcional** del layout base. Todo se dibuja en vectorial, así que se ve nítido a cualquier escala y con cualquier DPI de Windows.

## D-006 — Glide / Portamento como parámetro real
**Fecha:** 2026-12-15 · **Estado:** Aceptada (revisada con `AMPLIACION_SCOPE.md`)
- **Decisión:** parámetros globales `Voice Mode` (`Poly`, `Mono`), `Glide Time` (0–2000 ms) y `Glide Mode` (`Always`, `Legato`: solo desliza si se toca una nota sin soltar la anterior).

## D-007 — Gestor de voces propio
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Contexto:** `juce::Synthesiser` trata el sustain como un interruptor y su robo de voces es básico.
- **Decisión:** `VoiceManager` propio con 32 voces preasignadas, robo por prioridad (primero las voces en Release más antiguas, luego la más antigua) con **fundido de 3–5 ms**, medio pedal continuo y modo mono con glide. Note On con velocidad 0 cuenta como Note Off. Se atienden CC120/CC123 y hay un botón **Panic**. `SmoothedValue` en Cutoff, Gain, Pan y Pitch Bend.

## D-008 — Verificación sin Windows por parte de Claude
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:** Claude compila cada fase en Linux (JUCE es multiplataforma) y usa la herramienta `Tools/OfflineRender` para generar `.wav` de prueba y analizarlos. El usuario compila en Windows (Visual Studio 2022, x64) y prueba con el GO:KEYS 3.
- **Consecuencias:** el código debe evitar APIs exclusivas de Windows salvo donde sea imprescindible, como las rutas de carpetas de usuario, que se resuelven con `juce::File::getSpecialLocation`.

## D-009 — Lenguaje visual tomado de la imagen de referencia
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Observaciones de la imagen (`referencia_visual.jpg`):** carcasa grafito mate con esquinas redondeadas, **teclas tipo keycap** con la cara superior algo más clara que los laterales, luz rasante desde arriba a la izquierda, leyendas tono sobre tono casi imperceptibles y logotipo **grabado en bajorrelieve** en el lateral.
- **Decisión:**
  - Los botones del selector de parciales y los botones principales se dibujan como **keycaps**: cara superior `bgElevated`, faldón inferior más oscuro y filo superior `borderHighlight`.
  - El nombre del plugin aparece **grabado**: texto del color del panel, con sombra de 1 px arriba y brillo de 1 px abajo.
  - Las etiquetas secundarias tienen poco contraste y los valores activos son nítidos.
  - El rojo `#B92D42` es el único color de la interfaz y se usa con moderación.

---

## D-010 — Principio rector: directo, simplicidad y calidad antes que cantidad
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Contexto:** `AMPLIACION_SCOPE.md` añadía funciones. El usuario fija el criterio: fuera todo lo que no aporte o complique, porque el objetivo es modelar sonidos y tener una librería efectiva para tocar en directo.
- **Decisión:**
  - Cada control nuevo debe mejorar el sonido o hacerlo más tocable.
  - Los presets pasan un control de calidad antes de entrar en la librería (`PLAN_DE_TRABAJO.md` §4).
  - **Prioridad de esfuerzo:** pianos y synths 80s → bajos → resto de instrumentos de más a menos habitual (plucks/cuerdas → vibráfono → campanas → marimba).

## D-011 — El modelado físico se integra en el modo C (`Physical`); no hay modo D
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Contexto:** la ampliación proponía un modo D opcional de modelado físico. Sin muestras (D-001), el modelado físico es el núcleo del modo C.
- **Decisión:** se mantienen 3 modos: **Analog**, **FM** y **Physical**. Physical tiene submotores, que se desarrollan en este orden:
  1. **Piano** (Grand, Upright, Felt): modal-aditivo con muchos parciales.
  2. **E.Piano** (Tine, Reed).
  3. **String** (Karplus-Strong mejorado).
  4. **Modal** (banco de 8–16 resonadores).
- **Motivo técnico:** 8–16 modos bastan para campanas y marimbas, pero no para un piano creíble, que necesita bastantes más parciales en los graves. Por eso el piano es un submotor propio.

## D-012 — Recortes de alcance
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Fuera:**
  - arpegiador;
  - botones Solo/Mute por parcial;
  - osciloscopio y gráfico de ADSR;
  - filtro BP y ruido rosa;
  - algoritmos FM por encima de 5;
  - LFO1/LFO2 globales;
  - fuentes Random/AmpEnv/PitchBend/Sustain de la matriz y destino Resonance;
  - delay sincronizado al DAW;
  - frecuencias ajustables del EQ y controles del limitador;
  - todo lo relativo a muestras (rutas, carga asíncrona, aviso de archivo no encontrado).
- **Se queda, por su utilidad directa:**
  - Copiar/Pegar parcial, desde menú contextual y sin botones extra;
  - contador de voces;
  - medidor de salida con indicador del limitador;
  - botón Panic.

## D-013 — Efectos: tres conmutables y dos siempre activos
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:**
  - **Chorus** (modos I / II + Mix), **Delay** (ms, Feedback, Mix) y **Reverb** (Size, Decay, Tone, Mix) tienen interruptor ON.
  - **EQ** de 3 bandas (solo ganancias, frecuencias fijas) y **limitador** están siempre activos y sin interruptor.
  - Los efectos se desarrollan en la Fase 3, antes de la librería, porque el chorus y la reverb forman parte del sonido.

## D-014 — Matriz de modulación de 4 ranuras
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:**
  - **Fuentes:** Velocity, Key, LFO (el del parcial), Filter Env, Macro 1, Macro 2.
  - **Destinos:** Cutoff, Pitch, Level, Pan, PWM, FM Index, Brightness (modelos Physical).
  - **Cantidad:** −1 … +1.

## D-015 — Formato de presets: XML de `juce::ValueTree`
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:** los `.zpreset` son XML generado desde el estado del APVTS, con un atributo `formatVersion` para poder migrar presets antiguos. Es el mismo código que guarda el estado en el DAW.

## D-016 — Nuevo orden de fases (12 fases en 4 bloques)
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:**
  - **A. Base:** esqueleto → Analog → efectos → interfaz.
  - **B. Prioridad 1:** piano acústico → FM → E.Piano → librería de synths 80s.
  - **C. Prioridad 2:** bajos.
  - **D. Prioridad 3:** plucks/cuerdas → modal (vibráfono → campanas → marimba).
  - Pulido final.
- La interfaz va antes de la librería para que modelar sonidos sea cómodo. Las 4 fases propuestas en `AMPLIACION_SCOPE.md` se descartan por ser bloques demasiado grandes para probar con frecuencia.

## D-017 — Nombre del producto: **Rubikeys RK-61** (provisional)
**Fecha:** 2026-12-15 · **Estado:** Aceptada (nombre visible provisional)
- **Contexto:** el usuario firma como **rubikeys**. La carpeta del proyecto se renombra de `synthewin54gokeys3` a `Rubikeys RK-61`. El 61 hace referencia a las teclas del GO:KEYS 3, con estilo de nombre de hardware ochentero. Quedan como alternativas RUBEDO, Carmín y Hammer & Tine.
- **Decisión:**
  - Fabricante: `Rubikeys` · Producto: `RK-61`.
  - Identificadores internos **fijos desde la Fase 1**, aunque cambie el nombre visible: código de fabricante `Rbky`, código de plugin `Rk61`, ID de bundle `com.rubikeys.rk61`.
  - “Stealth Monolith” pasa a ser el nombre del lenguaje visual, no del producto.
- **Consecuencias:** el nombre visible puede cambiar más adelante sin problema. Los códigos de fabricante y plugin **no**: si cambian, los DAW tratan el plugin como otro distinto y se pierden las sesiones guardadas.

## D-018 — JUCE 9.0.7 fijado por versión
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Contexto:** la última versión estable publicada es la 9.0.7. Pide CMake ≥ 3.22 y C++17; el proyecto usa C++20. Los cambios incompatibles de la serie 9 (SVG/Drawable, multitáctil, EGL en Linux) no afectan al RK-61.
- **Decisión:** `FetchContent` con `GIT_TAG 9.0.7`. Actualizar JUCE será una decisión nueva, después de leer su `BREAKING_CHANGES.md`.
- **Consecuencias:** la primera configuración descarga JUCE (necesita Git e Internet). Para trabajar sin conexión se puede apuntar a una copia local con `-DFETCHCONTENT_SOURCE_DIR_JUCE=…`.

## D-019 — Carpeta y extensión de presets
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:** los presets del usuario van en `Documentos\Rubikeys\RK-61\Presets`, con extensión **`.zpreset`** (la de la especificación original). Esto sustituye la ruta `StealthMonolith` del plan inicial.

## D-020 — Pruebas automáticas como criterio de “hecho”
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:** cada fase amplía `rk61_render` con escenarios medibles (frecuencia, voces, niveles, clics, estado). Una fase no se da por cerrada con alguna comprobación en `[FALLO]`, ni en Release ni en Debug.
- **Consecuencias:** la escucha y la prueba con el GO:KEYS 3 siguen siendo la última palabra en cuanto a sonido (control de calidad, §4 del plan). Las pruebas automáticas evitan regresiones técnicas.

## D-021 — Niveles de salida y limitador de seguridad adelantado
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Contexto:** en la primera prueba con el GO:KEYS 3 sonaba flojo. La causa era la suma de tres cosas: Master a −6 dB, un nivel por voz conservador y un rango de velocidad de 36 dB. Además, el monitor mostró velocidades muy bajas (v8).
- **Decisión:**
  - Master por defecto a **0 dB**.
  - Nivel por voz ×0,7.
  - Rango de velocidad de **30 dB**.
  - Se adelanta a la Fase 1 un **limitador de seguridad con look-ahead de 1,5 ms** (techo −0,3 dBFS) para poder sonar fuerte sin saturar.
- **Consecuencias:** latencia de 1,5 ms, que se comunica al DAW. El limitador completo (ajustes y medidor) sigue previsto en la Fase 3.

## D-022 — ASIO activado en Windows
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Contexto:** JUCE 9 incluye las cabeceras del ASIO SDK de Steinberg, bajo GPLv3. La interfaz del usuario (Behringer UMC202HD) tiene driver ASIO.
- **Decisión:** `JUCE_ASIO=1` en Windows, para menor latencia al tocar en directo.
- **Consecuencias:** la parte ASIO queda sujeta a la licencia GPLv3 del SDK. Para uso personal no hay problema; se revisará si algún día se distribuye.

## D-023 — Retardo del LFO al estilo clásico
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Contexto:** con una rampa lineal desde el inicio, el vibrato se nota enseguida (lo detectó la prueba `vibrato_retardo`).
- **Decisión:** `lfo_delay` funciona como en los sintes de los 80: la **primera mitad** del tiempo sin efecto y la **segunda mitad** en rampa hasta el valor completo.

## D-024 — Render en sub-bloques de 16 muestras
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:** tono, LFO, cutoff y panorama se calculan una vez cada 16 muestras (0,33 ms). Envolventes, osciladores y filtro funcionan muestra a muestra.
- **Consecuencias:**
  - peor caso de 32 × 4 × 7 a ≈ 7× tiempo real en el equipo de pruebas;
  - la diferencia no es audible;
  - si algún sonido lo necesitara (FM muy rápida), se puede bajar a 8.

## D-025 — Rueda de modulación (CC1): primero comprobar
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Contexto:** según el manual, la rueda del GO:KEYS 3 controla pitch bend **y** modulación (Home > [f4] SETTING > [f3] COMMON > Wheel). No consta si la modulación se envía por MIDI.
- **Decisión:** en la Fase 2 el CC1 solo se muestra en el monitor ("M" en BEND / MOD CC1). Si llega, se incorpora como fuente de la matriz de modulación en la Fase 4 y se revisa la D-002.

## D-026 — Selector de modo del parcial cuando exista el segundo motor
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:** `pN_mode` (Analog · FM · Physical) se añadirá con el motor FM. Mientras solo existe el modo Analog, un selector con opciones vacías iría contra la regla de "nada de funciones vacías".

## D-027 — La rueda del GO:KEYS 3 envía modulación: Wheel > LFO
**Fecha:** 2026-12-15 · **Estado:** Aceptada (revisa D-002 y D-025)
- **Contexto:** tras actualizar el firmware, el GO:KEYS 3 ofrece estos modos de rueda: PITCH BEND, MODULATION, BEND-U+MOD, MOD+BEND-D, BEND&MOD y BEND&MOD-X. Con modulación, el monitor muestra el CC1 hasta 127.
- **Decisión:**
  - Se atiende el **CC1**.
  - Cada parcial tiene **`pN_lfo_wheel`** (Wheel > LFO): con la rueda al máximo, suma ese valor a la profundidad del LFO. Así funcionaban los sintes de los 80: la rueda "abre" el vibrato, el barrido de filtro o el trémolo, según el destino del LFO.
  - CC121 y Panic devuelven la rueda a 0.
  - En la Fase 4, la matriz de modulación podrá usar la rueda como fuente para otros destinos.
- **Consecuencias:** la D-002 deja de ser cierta en este punto. El GO:KEYS 3 sí tiene modulación, compartiendo la rueda con el pitch bend según el modo elegido en el teclado.

## D-028 — ON/OFF de delay y reverb: se corta la entrada, la cola sigue
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:** el botón ON del delay y de la reverb funde la **entrada** al efecto (20 ms). Lo que ya está sonando, ecos o cola, se extingue de forma natural. El chorus, que no tiene cola, funde su señal húmeda (30 ms).
- **Motivo:** en directo, apagar un efecto no debe cortar el sonido de golpe ni producir clics.

## D-029 — Mezcla aditiva en delay y reverb
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:** `Mix` suma la señal húmeda sin bajar la seca. En el chorus, el seco baja un poco al subir el mix para compensar el volumen (medido: −0,1 dB al 50 %).
- **Motivo:** el sonido base no pierde presencia al añadir espacio.

## D-030 — Limitador: el de seguridad es el definitivo, sin controles
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Contexto:** la Fase 3 preveía el "limitador completo". Desde la Fase 1 ya existe un limitador con look-ahead (D-021) y su reducción se ve en el monitor.
- **Decisión:** se mantiene tal cual, con techo −0,3 dBFS y sin controles, como fija la D-012 ("controles del limitador: fuera"). Su indicador ya existe; la interfaz de la Fase 4 lo integrará en el medidor de salida.

## D-031 — Matriz de modulación: 4 ranuras globales, solo destinos implementados
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:** 4 ranuras (fuente, destino, cantidad) comunes a los 4 parciales. Fuentes: Velocity, Key, LFO, Filter Env, Macro 1/2, Mod Wheel. Destinos: Cutoff, Pitch, Level, Pan, PWM. Dos macros que solo sirven como fuente.
- **Motivo:** en directo importan pocas rutas que funcionen bien; una matriz por parcial duplicaría la programación sin aportar (D-012).

## D-032 — Interfaz: controles propios y valor al pasar el ratón
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:** ventana de 1180×740 escalada por transformación; controles propios sobre `ParameterAttachment`; el valor sustituye al nombre al pasar o arrastrar; los controles sin efecto se atenúan; sin LookAndFeel global por defecto.
- **Motivo:** menos ruido visual y escala limpia. Contrastado con Diva, TAL-U-NO-LX, Jup-8 V y JUNO-60: flujo izquierda→derecha, paneles titulados y barra de presets arriba. Mejora futura: textura de ruido sutil.

## D-033 — El piano es un motor del parcial (Analog | Piano)
**Fecha:** 2026-12-15 · **Estado:** Aceptada (concreta D-011 y D-026)
- **Decisión:** `pN_mode` (Analog | Piano) aparece con este primer motor nuevo. El piano sustituye a los osciladores del parcial; el filtro, la envolvente de amplitud, el LFO y la matriz siguen aplicándose. Se pueden hacer capas, por ejemplo piano + pad de cuerdas en otro parcial. FM y el resto de motores se añadirán al final de la lista.
- **Motivo:** apilar piano con otros sonidos es lo habitual en directo, y evita un motor aparte con reglas propias.

## D-034 — Piano modal-aditivo con doble caída, sin muestras
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:** banco de hasta 64 modos con inarmonicidad real, punto de golpeo, martillo dependiente de la velocidad, doble caída (prompt + aftersound), batido entre cuerdas, ruido de martillo y estéreo por modo. Siete controles, no más: Hardness, Decay, Body, Strings, Inharm, Hammer, Width (D-010). Los modelos Grand, Felt y Upright son **presets**, no un selector.
- **Fuera por ahora:** resonancia por simpatía entre cuerdas y pedal con resonancia propia. Se evaluarán cuando se escuche el piano en directo y solo si aportan.
- **Motivo:** la calidad la dan las pocas cosas que importan al oído (doble caída, brillo con la velocidad, batidos, golpe de martillo). Lo demás complica sin que se note.

## D-035 — En modo Piano la envolvente solo sostiene y suelta
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:** en Piano, `amp_decay` y `amp_sustain` no actúan (se atenúan en la interfaz). `amp_release` es el tiempo del apagador y con el pedal el release sigue escalándose igual que en Analog.
- **Motivo:** la caída natural la pone el modelo según la nota; una segunda caída encima daría resultados confusos.

## D-036 — FM como motor del parcial
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:** `pN_mode` gana el valor FM; el parcial usa 4 operadores en lugar de los osciladores y conserva filtro, LFO y matriz.
- **Motivo:** mismo criterio que D-033: se puede apilar FM con otros sonidos en directo sin un motor aparte.

## D-037 — 4 operadores y 5 algoritmos
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:** 4 operadores, 5 algoritmos y feedback solo en el operador 4. Cubre pianos eléctricos FM, campanas, cristal y bajos.
- **Fuera:** 6 operadores, más algoritmos, ratios libres y envolventes de altura (complican sin aportar a los usos previstos; D-010).

## D-038 — FM Index como destino de matriz
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:** el multiplicador del índice de todos los moduladores del parcial es un destino (±3 octavas). Permite que Macro, rueda o LFO abran el timbre sin añadir mandos.

## D-039 — La envolvente del parcial es solo puerta en FM
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:** en FM, cada operador tiene su ADSR; la del parcial solo sostiene y suelta. Se oculta en la interfaz y el filtro con su envolvente pasa a la tercera columna.
- **Motivo:** dos envolventes de amplitud superpuestas darían resultados confusos (como en D-035).

## D-040 — E.Piano como motor del parcial, con dos tipos
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:** `pN_mode` gana E.Piano, con un selector Tine / Reed. Comparten controles (Bell, Bark, Tone, Decay, trémolo); cada tipo los interpreta según su mecánica.
- **Motivo:** dos instrumentos con la misma estructura (barra golpeada + pastilla) no justifican dos motores; un selector evita duplicar controles.

## D-041 — Modelo: viga en voladizo + pastilla no lineal
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:** fundamental + dos modos de viga para el ataque; el carácter lo da la pastilla (tanh con offset en Tine, campana lorentziana en Reed). La amplitud depende de la velocidad, así que tocar fuerte satura de forma natural.
- **Fuera:** simulación de la barra de tono acoplada, del amplificador y del altavoz (complican sin aportar en directo; el EQ, chorus y reverb master cubren el color).

## D-042 — Trémolo con fase global
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:** el trémolo es del instrumento, no de la nota: la fase la lleva el procesador y todas las voces la siguen. Tine = paneo estéreo (como el Suitcase); Reed = amplitud.
- **Motivo:** un trémolo por nota que arranca en cada pulsación suena desordenado al tocar acordes.

## D-043 — En E.Piano la envolvente solo sostiene y suelta
**Fecha:** 2026-12-15 · **Estado:** Aceptada
- **Decisión:** igual que D-035: `amp_decay` y `amp_sustain` no actúan; `amp_release` es el apagador.

## D-044 — Chasis carmesí, acento cian y visores
**Fecha:** 2026-12-15 · **Estado:** Aceptada (revisa D-004)
- **Decisión:** el carmesí `#B92D42` pasa a ser el color del chasis (oscurecido, con grano de grafito) y de las teclas de efecto; el **cian** es el único color de estado. Se añaden visores de filtro, envolventes y forma de onda/osciloscopio, visor LCD de preset y textos solo en inglés.
- **Fuera:** pestañas `1 | 2` en Envelopes y LFO (no hay segundas envolventes ni LFOs y no se van a añadir, D-010) y LEDs de distinto color por parcial.
- **Motivo:** propuesta del usuario; los visores ayudan a aprender a modelar sin añadir controles.

## D-045 — Librería de fábrica por categorías y con control de calidad automático
**Fecha:** 2026-12-16 · **Estado:** Aceptada
- **Decisión:** los presets de fábrica viven en `Presets/Libreria/<Categoría>/` (Brass, Pad, Lead, Poly, Strings… y luego Bass, Keys, etc.). Los genera `rk61_render --make-library`, que ajusta el volumen a −18 LUFS y comprueba los puntos 1–6 de PLAN §4. Macro 1 = Brillo y Macro 2 = Color en todos.
- **Motivo:** la estructura por categorías es la que pedirá el navegador inmutable de la Fase 12; medir en vez de estimar mantiene la librería igualada; una convención de macros fija sirve en directo sin mirar la pantalla.
- **Pendiente (Fase 12):** hacer la librería de fábrica de solo lectura y separada de los presets del usuario.

## D-046 — El pulso no lleva continua
**Fecha:** 2026-12-16 · **Estado:** Aceptada
- **Decisión:** `pulseBlep` resta su media (2·ancho − 1), como la salida acoplada en alterna de un sinte analógico.
- **Motivo:** con anchos distintos del 50 % la continua de cada voz se sumaba en los acordes, gastaba margen y hacía actuar al limitador sin aportar nada audible.

## D-047 — Destino de matriz "Timbre"
**Fecha:** 2026-12-16 · **Estado:** Aceptada (renombra el destino FM Index de D-038)
- **Decisión:** el destino 5 de la matriz se llama Timbre y significa lo más útil de cada motor: índice FM en FM, pérdidas de la cuerda en String. Mismo índice de parámetro: los presets no cambian.
- **Motivo:** un solo destino para "abrir el sonido" en cualquier motor, sin multiplicar opciones; permite que Macro 2 sea siempre "Color".

## D-048 — Motor String por guía de ondas
**Fecha:** 2026-12-16 · **Estado:** Aceptada
- **Decisión:** cuerda pulsada Karplus-Strong ampliada: lectura fraccionaria, pérdidas de un polo, dispersión de dos pasatodo, T60 por nota, excitación con peine del punto de pulsación. Seis controles: Pick, Position, Damping, Decay, Stiff, Noise. Buffers reservados en `prepare()`.
- **Fuera:** cuerpo resonante, simpatía entre cuerdas, trastes y armónicos naturales (complican sin aportar a bajos y plucks en directo).

## D-049 — Medida de volumen de la librería
**Fecha:** 2026-12-16 · **Estado:** Aceptada
- **Decisión:** el volumen de cada preset es el máximo de la sonoridad momentánea (400 ms) del acorde de referencia; el registro se mide con el máximo por nota; en la categoría Bass el caso extremo es octava + quinta (4 notas).
- **Motivo:** la sonoridad a 3 s subestimaba los sonidos que caen (cuerdas, pianos) y los subía de más.

## D-050 — Auditorías técnicas como puerta de fase
**Fecha:** 2026-12-16 · **Estado:** Aceptada
- **Decisión:** procedimiento fijo en `AUDITORIA.md`, que se ejecuta antes de la Fase 10 (Auditoría 1), en la Fase 12 (final) y en versión corta tras cambios de motor, parámetros o formato de preset. No se cierra una fase con hallazgos Bloqueantes o Altos abiertos.
- **Motivo:** las pruebas por fase comprueban que cada pieza suena bien; la auditoría busca lo que falla en directo y no se oye en una prueba aislada: reservas de memoria en el audio, combinaciones extremas de parámetros, MIDI desordenado, otras frecuencias de muestreo, compatibilidad de presets y comportamiento dentro de un DAW.

## D-051 — Motor Modal para la percusión afinada
**Fecha:** 2026-12-16 · **Estado:** Aceptada
- **Decisión:** un solo motor de banco modal con tres cuerpos (Vibraphone, Marimba, Bell) y siete controles. El motor de trémolo usa fase global, como el E.Piano. La marimba y la campana no tienen apagador: su "release" largo va en el preset.
- **Fuera:** glockenspiel, celesta, xilófono y steel drum por ahora (variantes de razones que se pueden añadir si hacen falta), y el acoplamiento entre láminas.

## D-052 — Macros y caso extremo en Mallet
**Fecha:** 2026-12-16 · **Estado:** Aceptada
- **Decisión:** en la categoría Mallet, Macro 1 (Brillo) va a Timbre y Macro 2 (Color) baja el filtro. El caso extremo del control de calidad es de 4 notas a la vez, como en Bass.
- **Motivo:** en láminas y campanas el brillo lo da la baqueta, no un filtro; y nadie golpea 8 láminas a la vez.

## D-053 — Ampliación: órgano, clavinet y clave; fuera voces, vientos y batería
**Fecha:** 2026-12-16 · **Estado:** Aceptada
- **Decisión:** se añade la **Fase 11b**: motor de órgano (drawbars, click, percusión, vibrato de escáner) y efecto Leslie, más los presets **Clavinet** y **Harpsichord** con el motor String. Quedan fuera coros/voces, vientos y batería.
- **Motivo:** el órgano es de los sonidos más tocados en directo y no se puede hacer bien con 4 parciales; clavinet y clave salen del motor de cuerda ya existente.

## D-054 — Órgano: motor por parcial y Leslie como efecto master
**Fecha:** 2026-12-16 · **Estado:** Aceptada
- **Decisión:**
  - el órgano es un motor más del parcial (`pN_mode` = Organ) con 9 drawbars, percusión de disparo único, clic y escáner V1–C3;
  - el Leslie es un efecto **global** (el primero de la cadena) con 4 mandos: On, Speed (Slow · Fast · Wheel), Drive y Mix. Sus mandos están en el panel Macros/Play porque se maneja tocando;
  - en los presets de órgano la rueda controla el Leslie (modo Wheel) y no mete vibrato de LFO; la velocidad no cambia el volumen;
  - Macro 1 saca los drawbars agudos (Timbre); Macro 2 cierra el filtro (hasta 4 octavas, porque el órgano tiene la energía en graves y medios).
- **Fuera:** *crosstalk* entre ruedas, *leakage*, la selección de manual superior/inferior y los pedales. Tampoco el freno del Leslie: el GO:KEYS 3 solo tiene la rueda.
- **Motivo:** el Leslie suena a un altavoz que mezcla todas las notas (las fases de rotación son comunes), así que tiene que ser uno solo y global; por voz costaría 32 veces más y sonaría a coro.

## D-056 — Pianos en la librería: Timbre como agudos y margen para tocar fuerte
**Fecha:** 2026-12-16 · **Estado:** Aceptada
- **Decisión:**
  - en los motores Piano y E.Piano, **Timbre** es una estantería de agudos por encima de ~1,5 kHz (±4 dB por octava de Timbre; con 0 no actúa). Macro 1 = Timbre +50 % (brillo), Macro 2 = filtro hacia oscuro;
  - el control de calidad baja el nivel de un preset si el caso extremo (acorde denso a ff con pedal) haría trabajar al limitador más de 5 dB. **Revisado** tras probarlo el usuario (algunos presets sonaban bajos): antes el límite era 2,5 dB y los pianos quedaban a −23…−25 LUFS; ahora a −20,7…−22,3, y el FM E.Piano a −21;
  - en los pianos eléctricos, Amp > Velocity baja al 65–70 % (pp→ff por debajo de 30 dB).
- **Motivo:** el sonido de los pianos validados no cambia con las macros a 0; y un piano tiene mucha más dinámica que un pad: igualarlo a −18 LUFS haría que los acordes fuertes se aplastaran en el limitador.

## D-057 — Banco de presets: fábrica incrustada y de solo lectura, por categorías
**Fecha:** 2026-12-16 · **Estado:** Aceptada
- **Decisión:** la librería se incrusta en el plugin y aparece en el desplegable de presets por categorías (submenús), sin cargar archivos. Los presets propios van en la sección USER (carpeta del usuario). Guardar nunca escribe sobre uno de fábrica.
- **Motivo:** pedido por el usuario: sonidos base inmutables, accesibles por categoría, y un sitio aparte para los suyos.

## D-058 — Cambiar de preset con el dial y las flechas del teclado
**Fecha:** 2026-12-16 · **Estado:** Aceptada (probado por el usuario: funciona)
- **Decisión:** el RK-61 escucha Program Change (con el banco de CC32). Solo usa el **sentido**: un número mayor que el anterior pasa al preset siguiente del banco y uno menor al anterior. El primero solo sincroniza. El cambio se hace en el hilo de mensajes (temporizador a 20 Hz), nunca en el de audio. La barra de estado muestra el último programa recibido (PROG).
- **Motivo:** el dial y las flechas del GO:KEYS 3 no envían un mensaje propio: cambian de sonido interno y mandan su Program Change, cuyo número no tiene que ver con el banco del RK-61. La rueda de modulación queda libre para el Leslie, el wah y el vibrato.

## D-059 — Botones de categoría del GO:KEYS 3
**Fecha:** 2026-12-16 · **Estado:** Aceptada (elección del usuario: "mezcla")
- **Qué envía el teclado** (medido por el usuario con el indicador LAST): Piano → banco 96 programa 1, E.Piano → 96:22, Strings → 96:40, Synth → 96:54, Other → 97:70. Home y Solo/Split no envían nada. Con Split, la mano izquierda va por el canal 6 y la derecha por el 1.
- **Decisión:**
  - un paso de ±1 entre dos Program Change es el dial; un salto mayor (o repetir el mismo) es un botón, que se reconoce por el tramo de su categoría. Se clasifica mensaje a mensaje en el hilo de audio (un giro rápido no se confunde con un botón) y se actúa en el hilo de mensajes;
  - **Piano** → Piano → Keys → Organ; **E.Piano** → E.Piano → Mallet; **Strings** → Pad → Strings → Brass → Poly → Lead → Pluck → Bass. Pulsar otra vez el mismo botón pasa a la siguiente categoría de su grupo (primer preset);
  - **Synth** enciende y apaga la reverb; **Other**, el Leslie. (Strings y Synth intercambiados a petición del usuario tras probarlo.)
- **Fuera por ahora:** sonido distinto para cada mano en Split. El usuario no lo usa (toca acompañamientos de piano); queda anotado como idea muy a futuro.

## D-060 — Guardar y borrar presets dentro de la aplicación
**Fecha:** 2026-12-16 · **Estado:** Aceptada
- **Decisión:** Save pide solo un nombre y guarda en la sección USER (carpeta del usuario), sin explorador de archivos. Si ya existe uno propio con ese nombre, pide confirmación. **Delete** borra el preset propio cargado (a la papelera, recuperable); está desactivado con los de fábrica. Load sigue sirviendo para abrir un `.zpreset` de cualquier carpeta.
- **Motivo:** en Windows, el explorador de "guardar" daba el error "No se encuentra el archivo"; y el usuario prefiere trabajar con los presets dentro de la aplicación.
- **Corrección (tras probarlo):** guardar seguía fallando en `Documentos\Rubikeys\RK-61\Presets`. Causa más probable: el "Acceso controlado a carpetas" de Windows, que protege Documentos de programas nuevos sin avisar. La carpeta pasa a `%APPDATA%\Rubikeys\RK-61\Presets`, que Windows no protege. Nombres de preset de 24 caracteres como máximo (caben en el visor y en el menú). Si falla, el aviso dice si la carpeta no se pudo crear o no tiene permiso de escritura.

## D-061 — Piano de cola "grande": espacio del piano y Reverse
**Fecha:** 2026-12-16 · **Estado:** Aceptada (pendiente de oír por el usuario)
- **Referencia:** Ravel (UA, Steinway B). Lo que le da tamaño se modela sin muestras: resonancia por simpatía y del pedal y una perspectiva de sala propia.
- **Decisión:**
  - 4 parámetros por parcial en modo Piano, a 0 por defecto (los presets anteriores suenan igual): **Resonance**, **Room**, **Reverse** y **Length**;
  - Resonance y Room son envíos a una sola etapa común (`PianoSpace`): 48 cuerdas peine que solo vibran si están libres (pedal o tecla pulsada) y reflexiones tempranas. Es común porque en un piano las cuerdas y la sala son las mismas para todas las notas, y cuesta 32 veces menos que por voz;
  - Reverse invierte la caída de cada modo (los agudos aparecen al final) y entra desde el silencio; se corta al soltar con la envolvente;
  - sin ruidos mecánicos (petición del usuario): en los presets nuevos el golpe de martillo baja al mínimo; en la parte invertida no hay golpe.
- **Fuera:** licencias de muestras de terceros (D-001); un mando Tone propio (ya están el filtro y la Macro 1 con Timbre = agudos).

## D-063 — Grand y Upright más cerca de un piano real
**Fecha:** 2026-12-16 · **Estado:** Aceptada (pendiente de oír por el usuario)
- **Petición:** el usuario oye los pianos "demasiado a sintetizador". Referencia del Grand: Steinway modelo B (la de Ravel); el Upright, un vertical de estudio normal. Decidió un cambio **global** del motor Piano (también afecta a Felt y Reverse).
- **Decisión** (sin parámetros nuevos ni cambios de interfaz):
  - **Tabla armónica:** cada parcial pasa por una respuesta de tabla (paso alto de 2.º orden en ~70 Hz y ocho resonancias o valles). Con esto el fundamental de los graves queda débil y mandan los armónicos 2–6, como en un piano real, y cada nota tiene su timbre según dónde caen sus parciales.
  - **Tamaño del instrumento:** sale de `Inharm` (cuerdas cortas ↔ más inarmonicidad ↔ vertical). Con Inharm ≤ 1 la tabla es de cola; con 1,6 o más, de vertical (paso alto en ~98 Hz, más caja en 250–900 Hz y agudos hasta −4 dB). Grand (1,0) y Felt (0,8) usan la de cola; Upright (1,6), la de vertical.
  - **Afinación estirada:** curva cúbica, graves bajos y agudos altos (±28 cents como máximo), multiplicada por Inharm (tope 1,2). La4 no cambia.
  - **Doble caída más marcada:** el "prompt" cae en el 45 % del tiempo del "aftersound" (antes 60 %).
  - **Panorama por tecla:** graves algo a la izquierda y agudos a la derecha (proporcional a Width).
- **Medido** (banco aparte con el propio `PianoModel.h`, antes y después): fundamental de La1 de −8 a −14 dB respecto al mayor parcial en Grand y a −17 dB en Upright; La1 −9,5 cents, La2 −1,6, La4 0; equilibrio de nivel por el registro (potencia L+R) 2,9 dB en Grand y 6,2 dB en Upright y Felt (antes 3,0 y 5,1 dB; máximo del control de calidad: 8).
- **Pruebas ajustadas:** `piano_afinacion` (el 10.º parcial de La2 sube más de 1100,8 Hz en vez de 1101,5) y `piano_registro` (mide la potencia media de L y R, no solo L).
- **Riesgo:** al ser global, Felt cambia algo (graves menos puros, afinación estirada). Si no gusta, se puede mantener Felt como estaba con un selector Board (Off / Grand / Upright), opción que se descartó por ahora.

## D-092 — Icono del programa y del instalador
**Fecha:** 2026-12-19 · **Estado:** Aceptada (a falta de compilar)
- **Contexto:** el Standalone, sus accesos directos y el instalador usaban el icono genérico de Windows.
- **Decisión:** un icono propio con los colores de la interfaz (`ThemeColors.h`): chasis carmesí, visor cian (con «RK-61» desde 64 px) y teclado. Lo dibuja `Tools/Icon/draw_icon.py` con cairo, **cada tamaño por separado**: de 16 a 48 px píxel a píxel (teclas negras centradas en el hueco entre blancas, sin bordes borrosos) y en vectorial desde 64 px. El logo manuscrito no sirve para un icono: no se lee a 16 px y sus letras van unidas.
- **Dónde se usa:** `ICON_BIG` (256 px) e `ICON_SMALL` (32 px, el de la barra de tareas) en `juce_add_plugin`; JUCE construye con ellos el icono del `.exe` (16, 32, 48 y 256). `Resources/Icons/RK61.ico` (16–256, todos dibujados a mano) es el icono del instalador (`SetupIconFile`), de los accesos directos del menú Inicio y del escritorio, y el de «Aplicaciones instaladas».
- **Consecuencias:** sin efecto en el sonido ni en los códigos del plugin (D-017). El VST3 no lleva icono propio en Windows; el DAW muestra el suyo.

## D-091 — Renombrar presets propios y exportar la receta
**Fecha:** 2026-12-19 · **Estado:** Aceptada (a falta de compilar y probar)
- **Petición:** el usuario quiere cambiar el nombre de sus presets guardados y poder sacar la «receta» de un sonido que le guste para guardarla o compartirla.
- **Decisión:** un botón **...** en la barra superior, entre Delete y Load, abre un menú con dos opciones:
  - **Rename...** (solo presets de USER): cambia el nombre del archivo en su carpeta y el atributo `name` de dentro. No guarda los mandos actuales; el preset queda como estaba guardado. Si ya existe uno con ese nombre, avisa y no hace nada. Cambiar solo mayúsculas se permite. El tope de 30 no cuenta, porque no se crea ningún preset.
  - **Export recipe (.json + .zpreset)...**: exporta **lo que suena ahora**, aunque no esté guardado. El usuario elige dónde (por defecto el Escritorio, porque Documentos puede estar protegido, D-060) y se escriben `<nombre>.json` y, al lado, `<nombre>.zpreset`. El JSON es el mismo que da `rk61_preset.py to-json` (modo exacto): nombres en vez de índices, unidades reales y solo lo que difiere del valor por defecto. La categoría solo se escribe si el sonido viene de un preset de fábrica.
- **Una sola tabla de parámetros:** el exportador (`Source/Presets/RecipeExport.cpp`, C++ estándar sin JUCE) usa `Source/Presets/RecipeTable.h`, que **genera** `RubiConversor/rk61_preset.py cpp-table`. Si se añade un parámetro, se añade en la tabla del conversor y se vuelve a generar la cabecera. Si la tabla no coincide con los parámetros del plugin, la exportación se niega con un aviso en vez de escribir una receta incompleta.
- **Comprobado** (sin compilar el plugin): el exportador, compilado aparte, da exactamente el mismo JSON que el conversor con los 157 presets de fábrica y uno de usuario, también con un nombre con comillas, barra y caracteres no ASCII; y ese JSON vuelve al mismo preset con `to-preset`. `PresetManager.cpp` y `TopBarComponent.cpp` pasan una comprobación de sintaxis contra JUCE 9.0.7 (GCC, sin avisos).
- **Pendiente:** compilar con MSVC y probar en Standalone y en FL Studio. Importar un JSON desde el plugin queda para más adelante (por ahora, `to-preset` y Load).

## D-090 — Categoría en el visor de presets
**Fecha:** 2026-12-17 · **Estado:** Aceptada (a falta de compilar)
- **Contexto:** el usuario quiere ver en qué categoría está el preset que suena.
- **Decisión:** el visor azul muestra `Categoría · 01-Nombre` (por ejemplo `Strings · 01-80s Strings`); los presets de usuario, `User · Nombre`. Los submenús siguen con `01-Nombre`, porque ya cuelgan de su categoría. Solo cambia el texto mostrado; el nombre del preset no se toca.
- **Consecuencias:** el texto no es ya uno de los elementos del menú, así que el visor se escribe con `setText` tras marcar el elemento activo; el menú marca igualmente el preset actual.

## D-089 — Visor de presets más ancho
**Fecha:** 2026-12-17 · **Estado:** Aceptada (a falta de compilar)
- **Contexto:** con el número delante del nombre (D-086) y nombres largos como `Analog Ensemble Strings`, el visor azul quedaba justo.
- **Decisión:** el bloque de navegación de presets (flechas, visor y botones) ya no se limita a 580 px: ocupa todo el hueco entre la marca y el vúmetro/VEL, dejando 10 px de aire a cada lado. El visor gana ese ancho (unos 100 px con la barra del estándar). Los bloques de la derecha (VEL, master, vúmetro, Panic, teclado, audio) no se mueven; las flechas y los botones Save/Delete/Load/Init se apartan unos píxeles hacia fuera.
- **Consecuencias:** deja sitio para añadir la categoría delante del nombre si se decide.

## D-088 — Music Box afinado
**Fecha:** 2026-12-17 · **Estado:** Aceptada (a falta de oído)
- **Contexto:** el usuario oía el Music Box desafinado. Era el tipo Bell del motor Modal: sus modos son los de una campana (un «hum» una octava abajo, una tercera menor en 1,183 y una quinta en 1,506), que a una caja de música le dan un acorde raro encima de cada nota.
- **Decisión:** pasa al tipo Vibraphone (modos 1, 4 y 10, armónicos) con dureza 0,7 y caída 0,25; el resto igual (amortiguador 0,7, filtro a 5 kHz, tune +12, sala suave). Se regenera con `RK61_ONLY="Music Box"` y se nivela: −18,0 LUFS, pp→ff 9,1 dB, registro 3,4 dB, Macro 1 +9,9 dB.
- **Consecuencias:** el Glockenspiel, el Crystal Bell y el Tubular Bell siguen siendo tipo Bell (en el tubular es lo buscado). Si el Glockenspiel también suena raro, se le puede aplicar lo mismo.

## D-087 — Reverse Piano por defecto: 80 % y 0,8 s
**Fecha:** 2026-12-17 · **Estado:** Aceptada (a falta de oído)
- **Contexto:** el usuario prefiere el Reverse Piano menos extremo: antes era 100 % al revés y 1,8 s de crecimiento.
- **Decisión:** el preset carga con Reverse 80 % y Length 0,8 s (`pn_rev_mix` 0.8, `pn_rev_len` 0.8); el resto igual. Regenerado con `RK61_ONLY="Reverse Piano"` y nivelado otra vez: −18,0 LUFS, pp→ff 21 dB, limitador 2,6 dB en el caso extremo.
- **Consecuencias:** con la mezcla por debajo del 100 % suenan a la vez el piano normal y el invertido, así que la CPU sube (de 7,5 % a 17,8 % en la medida, 5,7× tiempo real, justo por debajo del mínimo de 6× del control). Es un coste normal para un PC, pero queda anotado por si se quiere vigilar.

## D-086 — Número de preset delante del nombre
**Fecha:** 2026-12-17 · **Estado:** Aceptada (a falta de compilar)
- **Contexto:** con 157 presets el usuario quiere llevar la cuenta de cuál está escuchando y anotar los que quitará.
- **Decisión:** en el visor azul y en los submenús de cada categoría el preset sale como `01-Dark Cinematic Piano`: la posición dentro de su categoría, con dos cifras, en el orden alfabético en que se muestra. Los presets de usuario no llevan número. Solo cambia el texto del menú (`TopBarComponent::rebuildPresetList`); el nombre real del preset no se toca.
- **Consecuencias:** el número cambia si se añade o quita un preset de la categoría, así que para listar los que se quitan conviene apuntar el nombre y no solo el número.

## D-085 — La rueda del GO:KEYS ya no se confunde con un botón de categoría
**Fecha:** 2026-12-17 · **Estado:** Aceptada (a falta de probar con el teclado)
- **Contexto:** al girar la rueda del GO:KEYS 3 el preset saltaba de categoría. La rueda manda Program Change ±1, pero si se gira deprisa los mensajes pueden llegar agrupados (±2, ±3…); el código solo aceptaba ±1 como rueda y trataba cualquier otro salto como un botón de categoría (D-059), que se reconoce por tramos y cambia de categoría.
- **Decisión:** en `VoiceManager` un salto que no llega a un número de inicio de botón (96:0, 96:21, 96:39, 96:53, 97:69) y es de hasta ±4 cuenta como pasos de la rueda. Repetir el mismo número que no es de un botón se ignora. Los botones siguen igual porque siempre mandan el primer sonido de su categoría.
- **Consecuencias:** si aun así saltara, hay que anotar los números que muestra la barra de estado (diagnóstico «2 · canal · LSB · programa») al girar la rueda y ajustar el umbral con ellos.

## D-084 — Nombres descriptivos para las recetas clásicas
**Fecha:** 2026-12-17 · **Estado:** Aceptada (a falta de oído)
- **Contexto:** los 49 presets de D-083 llevaban nombres de sintetizadores y marcas comerciales (Juno, Minimoog, DX7, Prophet, TB-303, CS-80…). El proyecto se publica con licencia libre y conviene que los nombres que ve el usuario sean descriptivos.
- **Decisión:** se renombran 42 de los 49 (los otros 7 ya eran descriptivos: Robot Vowel Bass, Hybrid Pop Brass, G-Funk Whistle Lead, Hoover Lead, 80s Bell Analog Pad, 80s Digital Choir Pad y Crystal Strings). Cada preset sigue en su carpeta de `Presets/Libreria/<Categoría>/`; cambian el nombre interno, el fichero, la receta JSON de `rubiconversor/recetas/` y las filas de `CONTROL_CALIDAD.md`. El sonido no cambia ni un parámetro, así que el nivelado de D-083 sigue valiendo. Ningún nombre nuevo coincide con otro de la librería.
- **Consecuencias:** los registros `Registro_sonidos_clasicos_vol1/2.md` y las descripciones dentro de las recetas conservan la referencia original como documentación. Tabla de equivalencias:

| Categoría | Nombre nuevo | Nombre anterior (referencia original) |
|---|---|---|
| Bass | Phase Bass | CZ Phase Bass |
| Bass | Organ Bass | House Organ Bass |
| Bass | Sub Square Bass | Juno Sub Square Bass |
| Bass | Classic Mono Bass | Minimoog Classic Bass |
| Bass | Mono Funk Bass | Minimoog Funk Bass |
| Bass | Punchy Bass | Polysix Punchy Bass |
| Bass | Snappy Bass | SH-101 Snappy Bass |
| Bass | Resonant Acid Bass | TB-303 Acid Bass |
| Bass | Digital FM Bass | TX81Z Lately Bass |
| Brass | Warm Brass | Alpha Juno Warm Brass |
| Brass | Blade Brass | CS-80 Blade Brass |
| Brass | Metallic Brass | DX7 Metallic Brass |
| Brass | Analog Poly Brass | Jupiter-8 Synth Brass |
| Brass | Pop Hit Brass | MJ 87 Brass |
| Brass | Big Jump Brass | OB-Xa Jump Brass |
| E.Piano | Crystal E.Piano | DX7 Crystal E.Piano |
| E.Piano | Classic Tine EP | Rhodes Tine Classic |
| E.Piano | Pop Reed EP | Wurlitzer Reed Pop |
| Hits | Sci-Fi Sample Hold | ARP S-H Sci-Fi |
| Lead | Sync Sweep Lead | ARP Sync Lead |
| Lead | Thick Mono Lead | Minimoog Fat Lead |
| Lead | Hard Sync Lead | Prophet-5 Hard Sync Lead |
| Lead | Mono Lead | SH-101 Mono Lead |
| Lead | Anthem Saw Lead | SuperSaw Anthem Lead |
| Mallet | FM Tubular Bell | DX7 Tubular Bell |
| Mallet | Grit Bell | SQ-80 Grit Bell |
| Organ | 90s Club Organ | 90s House Organ |
| Organ | Gospel Rock Organ | B-3 Gospel Rock |
| Pad | Glassy Pad | CZ Glassy Pad |
| Pad | Warm Analog Pad | Juno Warm Pad |
| Pad | Wide Lush Pad | OB-8 Lush Pad |
| Pad | Brass Pad | Prophet Brass Pad |
| Pad | Talk Choir Pad | Talkbox Vowel Choir Pad |
| Pluck | Resonant Pluck | CZ Resonant Pluck |
| Pluck | FM Harp | DX7 FM Harp |
| Pluck | Poly Keys | Juno Poly Keys |
| Poly | Neon Poly | Blinding Poly |
| Poly | Poly Stab | Jupiter Poly Stab |
| Poly | Poly Sweep | Oberheim Poly Sweep |
| Strings | Silk Strings | CS-80 Silk Strings |
| Strings | Chorus Strings | Juno Chorus Strings |
| Strings | Analog Ensemble Strings | Polysix Ensemble Strings |

## D-083 — Las 49 recetas clásicas entran en la librería de fábrica
**Fecha:** 2026-12-17 · **Estado:** Aceptada (a falta de oído)
- **Contexto:** el usuario trae dos tandas de recetas JSON (33 + 13) escritas con una IA, más los tres presets de prueba del conversor, y quiere que entren en la librería.
- **Decisión:** se validan con `rk61_preset.py`, se convierten y se nivelan con `rk61_render --level` (D-082) y se copian a `Presets/Libreria/<Categoría>/`: 10 Bass, 7 Brass, 7 Lead, 7 Pad, 4 Strings, 3 E.Piano, 3 Pluck, 3 Poly, 2 Mallet, 2 Organ y 1 Hits. Todos quedan entre −17,9 y −19,0 LUFS; ninguno tocó el limitador por encima de 7,2 dB en el caso extremo. Se retocaron en el JSON seis casos con la Macro 2 casi inerte (Hybrid Pop Brass, 80s Bell Analog Pad, Crystal Strings, FM Tubular Bell, Grit Bell: Macro 2 → Cutoff oscuro; 80s Digital Choir Pad: Timbre 100 %); *Organ Bass* lleva más sustain para poder llegar a −18 LUFS.
- **Generador:** `makeLibrary` incorpora ahora cualquier `.zpreset` de la carpeta de destino que no genere él (con su categoría) y lo nivela y registra en `CONTROL_CALIDAD.md`; sustituye a la lista fija de hechos a mano.
- **Consecuencias:** 157 presets. Los fuentes JSON están en `rubiconversor/recetas/`. Quedan sin cumplir el control de Macro 1 (> +2 dB de brillo) siete presets que ya son brillantes de partida (Digital FM Bass, Resonant Pluck, Blade Brass, Thick Mono Lead, Glassy Pad, Pop Hit Brass, Organ Bass): el mando abre el filtro pero se oye poco. Los nombres con marcas de sintetizadores se sustituyeron por nombres descriptivos en D-084.

## D-082 — Presets desde JSON (conversor) y nivelado con `--level`
**Fecha:** 2026-12-17 · **Estado:** Aceptada
- **Contexto:** el usuario prepara un kit (`rubiconversor/`) para que una IA escriba presets en JSON legible y un script los convierta a `.zpreset`. El conversor no mide volumen.
- **Decisión:** `rk61_render --level <entrada> <salida>` lee los `.zpreset` de la carpeta de entrada y aplica el mismo nivelado que `--make-library`: −18 LUFS (acorde Do3-Mi3-Sol3, v100), limitador ≤ 11 dB en el caso extremo y ≤ 1 dB con un acorde por mano a v90, más el control de calidad. Guarda en `<salida>/<categoría>/<nombre>.zpreset`; las capas apagadas conservan su nivel; los parámetros desconocidos se ignoran. No toca `Presets/Libreria` ni `CONTROL_CALIDAD.md`.
- **Consecuencias:** cualquier preset que salga del conversor se nivela en un paso antes de usarlo. Un preset que no llega a −18 ni con el nivel al máximo (+6 dB) es demasiado flojo de diseño (percusivo con sustain bajo); se corrige en el JSON, no con el volumen.

## D-081 — Estilo Moog y mezclas de motores
**Fecha:** 2026-12-17 · **Estado:** Aceptada (a falta de oído)
- **Contexto:** el usuario quiere sonidos cercanos a un Moog y algo «muy nuestro» que aproveche que cada parcial puede llevar un motor distinto. Decide escuchar antes de dejar todo en la librería.
- **Decisión:** 8 presets, sin mandos ni código de motor nuevos (solo el generador): **Funk Bass** (Bass, mono, filtro que ladra), **Taurus Bass** (Bass, pedal largo con seno grave), **Moog Brass** (Poly, filtro que se abre despacio), **Fat Solo Lead** (Lead, tres osciladores, glide 90 ms), **Moog Pluck** (Pluck, cola breve; −20,4 LUFS por el margen del limitador), **Moog Flute** (Lead, triangular con vibrato retardado) y las mezclas **Piano Bloom** (Poly: Piano con *Vel > Lvl* 100 % + pad de sierras con *Vel > Lvl* 15 % + campana Modal: suave se oye el pad, fuerte entra el martillo) y **Wood Organ** (Organ: drawbars `008060400` + golpe de marimba Modal).
- **Consecuencias:** 108 presets. Todos pasan el control de calidad; Macro 1 con más recorrido en Brass, Lead y Flute (100 %); Taurus y Flute usan la convención de Macro 2 sin PWM. El usuario escucha y poda: los que no convenzan se borran de `Presets/Libreria` y de `makeLibrary`. Rango de teclas por parcial (split) sigue sin hacerse.

## D-080 — House Organ, 3 VCO Bass y Synth Comp: tres sonidos de teclados de los 90
**Fecha:** 2026-12-17 · **Estado:** Aceptada
- **Contexto:** el usuario pide acercarse al sonido «Organ 2» de un teclado de muestras clásico, sin muestras (D-001) y sin controles nuevos.
- **Decisión:** preset **House Organ** con el motor Organ: drawbars `008460503` (8′ con 2⅔′ y 1⅗′, armónicos impares, timbre hueco y nasal), percusión de 3.ª rápida, release corto, sin Leslie ni vibrato y reverb de sala pequeña. Nombre sin marcas. Se nivela a −18 LUFS como el resto. Vive en `buildSynth80sLibrary` junto a los demás órganos.
- **También:** **3 VCO Bass** (Bass: sierra, pulso con PWM lento y cuadrada una octava abajo, filtro LP24 con golpe corto, monofónico sin glide; distinto del Moog Bass, que lleva glide y es más cerrado) y **Synth Comp** (Poly: sierra doble y pulso con PWM lento, filtro que entra con la fuerza; acompañamiento de acordes analógico estilo Prophet-5, seco). Son dos presets separados porque el RK-61 no tiene *split* de teclado (los cuatro parciales suenan en todo el teclado); un rango de teclas por parcial queda como idea a decidir.
- **Consecuencias:** 100 presets. Falta oírlo: el registro de drawbars se ajusta tocándolo. No se imita la textura de muestra (ataque grabado), solo el carácter. Se añade `Tools/Installer/RK61.iss` para generar el instalador con Inno Setup.

## D-079 — Licencia AGPLv3 y repositorio público
**Fecha:** 2026-12-17 · **Estado:** Aceptada
- **Contexto:** el RK-61 va a ser de libre distribución y gratuito (sin venta ni firma de código); el código se publica en GitHub y la guía de uso vive en la web del autor. JUCE tiene doble licencia (AGPLv3 o comercial) y la parte ASIO usa cabeceras GPLv3 (D-022).
- **Decisión:** el proyecto se publica bajo **AGPLv3**, que es compatible con ambas. Se añade `LICENSE` (texto oficial), `CHANGELOG.md` y un `README.md` con descarga, aviso de SmartScreen, compilación y licencia. `.gitignore` excluye `build/`, ficheros de IDE, registros y `documentacion/rubi info/` (material personal). `limpiar_restos.bat` ya no existe y se quitó de la documentación.
- **Consecuencias:** cualquiera puede usar, modificar y redistribuir el RK-61 si publica su código con la misma licencia. Los binarios no van firmados; SmartScreen avisa y la guía lo explica. Pendiente: crear el repositorio y la primera *Release* (0.1.0) con `RK-61.exe` y `RK-61.vst3` en un zip.

## D-078 — Volumen manda: los presets que quedaban bajos suben a −18 LUFS (salvo tres que limitan)
**Fecha:** 2026-12-17 · **Estado:** Aceptada (pendiente de oír por el usuario)
- **Contexto:** el generador bajaba el nivel de un preset si, con 8 notas a fuerza máxima y el pedal pisado, el limitador de seguridad actuaba más de 5 dB. Eso dejaba doce presets entre −18,9 y −24,5 LUFS (pianos, FM E.Piano, Orchestral Hit, plucks, Celesta, Toy Piano) y a Drive Organ en −17,2. El usuario pidió que todos queden a −18.
- **Decisión:** el margen del limitador en ese caso extremo pasa de 5 a **11 dB** (`limiterMargin` en `makeLibrary`) y el ajuste de volumen hace hasta 8 pasadas (tolerancia 0,1 dB). Todos quedan en −18,0 LUFS (Drive Organ −17,9, Muted Guitar −18,1). La prueba de calidad acepta hasta 11,5 dB de limitador en ese caso.
- **Consecuencia (lo que hay que oír):** solo con 8 notas a ff y pedal, el limitador trabaja más: Honky-tonk 10,6 dB, Orchestral Hit 10,9, Upright 8,2, FM E.Piano 7,6, PD Pluck 7,1, Celesta 6,8, Toy Piano 6,7, Felt 6,2, Muted Guitar 5,8, Grand 5,5, Dark Cinematic 5,1. Con acordes normales (3 notas, v100) el volumen es el mismo que el del resto de la librería. Si alguno aplasta al tocar fuerte, se baja ese preset a mano.
- **Ajuste posterior (el usuario, tocando):** Honky-tonk marcaba un pico de −6 dB y Orchestral Hit limitaba. La causa no era el nivel de referencia (v100) sino la velocidad real del usuario, de 75 a 90: Honky-tonk lleva *Vel > Lvl* al 100 % (20 dB de dinámica) y Orchestral Hit al 60 % (casi no cambia), así que a velocidad media Orchestral Hit suena y limita mucho más. Se deja todo como está salvo los presets que tocan el limitador con **un acorde por mano a velocidad 90**: Orchestral Hit (−21,1 LUFS, bajado 3,0 dB), PD Pluck (−19,9, 1,9 dB) y Kalimba (−19,5, 1,2 dB). Regla nueva en el generador (`playLimiterMax`): a v90 el limitador no pasa de 1 dB; si pasa, se baja el nivel lo justo. Honky-tonk y el resto no cambian. El volumen de cada preset sigue medido a v100 con el acorde de referencia; la dinámica (*Vel > Lvl*) se ajusta preset a preset con el mando.
- **RBK-Plucky** entra en el nivelado (el generador lee los presets hechos a mano de `Presets/Libreria`): −6,0 → −5,3 dB en el parcial 1. Sigue sin Macro 1 de brillo (el preset es del usuario y no lo asigna), por eso el control de calidad lo marca.
- **Dark Cinematic Piano:** CPU de 5,5× tiempo real en el equipo de pruebas (2 núcleos, más lento que al medir la primera vez; el límite es 6×). Es el más pesado de la librería (resonancia, sala y reverse a la vez); en un PC normal sobra margen.
- **Herramientas:** `RK61_REPORT=archivo` escribe las filas del control de calidad cuando se usa `RK61_ONLY`. `rk61_render --loudness carpeta` mide cada preset con un acorde por mano (v100 y v120): sonoridad M máxima, M a 1 s, S a 3 s, pico y limitador; con `RK61_VELS="70,90,100"` y `RK61_ONLY="Nombre"` mide a esas velocidades.

## D-077 — Enlace a la guía de uso en la web desde la marca «RK-61»
**Fecha:** 2026-12-17 · **Estado:** Aceptada (pendiente de probar por el usuario)
- **Decisión:** al pulsar el texto «RK-61» de la barra superior se abre en el navegador la guía de uso: `https://firoh86.github.io/#/sonido/rk-61/guia`. Sin controles nuevos: la marca ya existía. Al pasar el ratón la marca se aviva un poco (sin subrayado ni color nuevo), el cursor pasa a mano y el tooltip dice «Open the RK-61 guide (web)».
- **Dónde:** `TopBarComponent` (`guideUrl`, `mouseMove`, `mouseExit`, `mouseUp`, `getTooltip`). Solo cuenta un clic izquierdo que empieza y acaba sobre la marca; funciona igual en Standalone y VST3.
- **Documentación:** `GUIA_DE_USO.md` es el texto de la guía; las capturas van a `public/rk-61/guia de uso` de la web (nombres `NN-nombre.png`, ver los marcadores del propio documento). La cadena de señal está dibujada como imagen (`21-cadena-senal.png` y `.svg`). Falta la captura 31 (VST3 en el DAW) y las que se sacan con el programa abierto.
- **Sin firma de código:** el RK-61 será de libre distribución y no se firma; Windows mostrará el aviso de SmartScreen la primera vez (la guía de la web debe explicarlo).

## D-076 — MIDI Learn: asignar cualquier CC y canal a un control
**Fecha:** 2026-12-17 · **Estado:** Aceptada (la lógica está probada; el menú y el perfilado en pantalla, pendientes de probar)
- **Decisión:** como en otros VST, **clic derecho** en una perilla, barra, drawbar o botón ON/OFF abre «MIDI Learn / Clear MIDI mapping / Clear all MIDI mappings». Con «MIDI Learn» el control se perfila en el color de acento y el primer CC que llegue (con su canal) queda asignado. Un CC con su canal mueve un solo parámetro y un parámetro tiene un solo CC. El valor 0…127 recorre todo el rango; en los botones, 64 o más es ON.
- **Alcance:** todos los parámetros con perilla, barra, drawbar o botón. Quedan fuera los desplegables (formas de onda, modos, tipos de filtro).
- **No se pueden asignar** los CC con función propia: 0, 1, 6, 32, 38, 64, 98–101 y 120–127 (banco, rueda, pedal, datos y modos de canal). Los CC74 y CC71 siguen moviendo las Macro 1 y 2 si no se les ha dado otra asignación.
- **Dónde se guarda:** aparte de los presets, en `%APPDATA%\Rubikeys\RK-61\midi_map.xml`; vale para todos los presets, no se pisa al cargarlos y lo comparten el Standalone y el VST3.
- **Cómo está hecho:** el hilo de audio solo usa atómicos (una tabla canal × CC → parámetro y el último valor por parámetro); la interfaz recoge los valores cada 50 ms y los aplica, igual que el Program Change y los CC74 y CC71. Un aprendizaje pendiente se cancela al cerrar el editor.
- **Pruebas:** `--audit` aprende CC21 en el canal 3 mientras ignora el pedal, mueve solo ese parámetro y ese canal, y guarda y recarga el mapa. Las pruebas no tocan el `midi_map.xml` del usuario (`PluginProcessor::persistMidiMap`). La interfaz se comprobó por sintaxis.
- **Sustituye** el descarte de MIDI Learn de D-075. Para los controladores de `CONTROLADORES_MIDI.md`, cualquiera se asigna ahora a mano.

## D-075 — RBK-Plucky de fábrica, tope de 30 presets propios, CC74 y CC71, menús y logo
**Fecha:** 2026-12-17 · **Estado:** Aceptada (pendiente de probar por el usuario)
- **RBK-Plucky** (preset propio del usuario, motor FM) pasa a la librería de fábrica, categoría **Pluck** (96 presets). Se copia tal cual, sin recalibrar su volumen: entra en la lista de volúmenes por repasar.
- **USER con tope de 30 presets** (`PresetManager::maxUserPresets`). Guardar con un nombre nuevo estando lleno avisa y no guarda; sustituir uno existente sí se puede. El menú muestra el contador («USER 12/30»).
- **X Files Whistle** (Lead): el sonido del silbido de la sintonía de Expedientes X, sin su melodía. Triangular con un seno agudo y un soplo, vibrato que entra tarde (650 ms), subida de unos 1,2 semitonos al atacar, glide en legato, eco de 450 ms y reverb de 4,5 s. 97 presets; control de calidad OK (−18 LUFS, registro 2,6 dB, Macro 1 +4,8 dB).
- **Controladores MIDI** (`CONTROLADORES_MIDI.md`): solo los confirmados por el fabricante o por Omnisphere; lo demás queda fuera de soporte porque no hay quien lo verifique.
- **Soporte que se añade:** **CC74 → Macro 1** y **CC71 → Macro 2**, por el mismo camino del Program Change (el hilo de audio deja el valor y la interfaz lo aplica a 20 Hz). Sin controles nuevos, y un preset recién cargado no se pisa hasta que se mueva el knob. Lo confirman Arturia (MiniLab 3, KeyLab Essential mk3), Akai (CC71) y Nektar LX25+ (CC74).
- **Descartado por ahora:** aftertouch (fuente nueva en la matriz), CC7 y CC11 (chocan con el volumen general y la automatización) y MIDI Learn (sistema completo que no se puede probar sin el aparato).
- **Menús desplegables:** se abren hacia abajo y solo se invierten si no caben. Se mide la lista (elementos, separadores y cabeceras) contra el espacio libre bajo y sobre el selector, dentro de la ventana. Antes JUCE los subía para dejar a la vista el preset elegido, y con uno de USER (al final) se abrían hacia arriba.
- **Logo «RK-61»** centrado en su hueco de la barra superior.
- **Teclado en pantalla, raya a la derecha de la tecla iluminada:** la línea de separación caía a un píxel entero y la cara de la tecla, a uno fraccionario, así que según el ancho quedaba una línea oscura dentro de la tecla con un resto de luz a su derecha. Ahora los bordes van a píxel entero. Comprobado con un banco que dibuja el componente real: cada tecla blanca iluminada sola, 55 anchos de 640 a 1900 píxeles (1980 casos); el código anterior fallaba en 464 y el nuevo en ninguno.
- **Rueda de pitch bend del teclado en pantalla:** sigue al Pitch Bend que llega por MIDI (GO:KEYS 3) leyendo el valor que ya guarda el motor, 30 veces por segundo; mientras la arrastras con el ratón no hace caso al MIDI. Comprobado: arriba, abajo y centro dan 1, −0,5 y 0.
- **Pruebas:** `--audit` con CC74 y CC71 recorriendo todo el rango de las macros, y batería sin argumentos, todo OK; la compilación de la interfaz solo se comprobó por sintaxis.

## D-074 — 36 presets nuevos; solo el bajo 808, sin percusión
**Fecha:** 2026-12-16 · **Estado:** Aceptada (medida, pendiente de oír por el usuario)
- **Petición:** ampliar la librería con todos los grupos propuestos (mallets y pulsadas, pianos eléctricos y órganos con Drive/Phaser/Vowel, clásicos 80-90, leads, bajos y pianos con otro carácter); los volúmenes se revisan después, uno a uno.
- **Percusión (D-053 se mantiene):** no se hacen bombos, cajas ni hi-hats; los usuarios de DAW ya usan librerías de percusión aparte. **Excepción:** el **bajo 808** (un seno con caída rápida de tono) es un bajo, no percusión: entra en Bass.
- **808 Bass / 808 Grit:** seno por un LP12 que sigue el teclado, más una sierra muy baja que da algo que brillar a la Macro 1; la envolvente del filtro (como modulador, sin tocar el cutoff) baja el tono (destino Pitch, +55 %) en ≈ 55 ms; decay largo con sustain bajo; mono con glide en legato; Drive del master al 30 % (Bass) y al 80 % (Grit).
- **Presets nuevos (36):**
  - Mallet: Glockenspiel, Music Box, Kalimba, Steel Drum, Xylophone.
  - Pluck: Mandolin, Muted Guitar, Koto, Banjo. Strings: Pizzicato Strings, Ensemble Strings.
  - Keys: Celesta, Toy Piano, Wah Clav. Organ: Drive Organ, Pipe Organ, Combo Organ.
  - E.Piano: Overdriven Wurly, Phaser Rhodes, Dyno Tines. Piano: Honky-tonk, Dark Cinematic Piano.
  - Pad: Juno Pad, Sweep Pad, Glass Pad, Evolving PD Pad. Brass: Soft Brass Pad.
  - Lead: Moog Lead, Square Lead, Sine Whistle. Bass: Slap Bass, Acid Bass, Rubber Bass, Sub Bass, 808 Bass, 808 Grit.
- **Ajustes que salieron del control de calidad:** los mallets y Celesta / Toy Piano llevan Macro 1 = Timbre y Macro 2 = filtro hacia oscuro hasta 4 octavas (como los Mallet de fábrica); Combo Organ, siendo analógico, abre y cierra el filtro con las macros (la categoría Organ usa por defecto macros de drawbars); Sub Bass compensa el registro con Key → Level (+80 %), porque un seno puro suena 20 dB más flojo en los graves en la medida LUFS; Wah Clav no lleva Drive propio para no pasarse del registro (prueba el Drive del master encima).
- **Volúmenes que no están a −18 LUFS** (margen para tocar fuerte, a repasar con el usuario): Honky-tonk −24,1 (la pérdida es del recorte de headroom), Orchestral Hit −24,5, Upright −21,7, FM E.Piano −21,1, PD Pluck −20,6, Celesta −20,3, Toy Piano −20,2, Felt −19,8, Muted Guitar −19,4, Grand −18,9, Dark Cinematic −18,7 y Drive Organ −17,2.
- **Pruebas:** `--make-library` completo: 95 presets, 760 comprobaciones OK, 0 fallos; batería sin argumentos sin fallos; `--audit` solo con AUD-005.

## D-073 — Ondas de distorsión de fase (PD Saw, PD Pulse, PD Reso)
**Fecha:** 2026-12-16 · **Estado:** Aceptada (medida, pendiente de oír por el usuario)
- **Petición:** "ve haciendo 1 y 2": drive en Master FX y oscilador de distorsión de fase, sin controles nuevos si es posible.
- **Decisión:** tres ondas nuevas al final del selector `osc_wave` (índices 5, 6 y 7; los presets anteriores no cambian). Son cosenos con la fase deformada, al estilo Casio CZ (`dsp::pdWave`, `Oscillators.h`). **No hay mandos nuevos:** la cantidad es **Pulse W** (0 = seno; 100 % = muy brillante) y se mueve también con el destino **PWM** de la matriz (envolvente de filtro, velocidad, macros) y del LFO. Eso reproduce el recurso clásico: la envolvente barre la cantidad y el sonido nace brillante y se redondea.
  - **PD Saw:** la mitad rápida del ciclo se estrecha (tipo diente de sierra).
  - **PD Pulse:** ráfaga de un ciclo seguida de reposo; la continua se resta analíticamente.
  - **PD Reso:** seno a k·f0 (k = 1…16) con ventana de diente de sierra: pico de resonancia que se barre.
- **Antialiasing:** las tres son continuas (sin saltos), así que no usan PolyBLEP; la deformación y k se limitan según la altura de la nota (como un seguimiento de teclado), de modo que las notas agudas se abren menos. Compatibles con unison, sync (`naiveWave`) y el visor de onda.
- **Interfaz:** Pulse W se habilita también con las ondas PD; el rótulo sigue siendo "Pulse W".
- **Presets (3):** Lead · **PD Reso Lead**, Bass · **PD Bass**, Pluck · **PD Pluck**.
- **Pruebas:** `onda_PD_Saw/Pulse/Reso` (altura exacta, brillo creciente con Pulse W, sin continua, nivel razonable).
- **Límites:** en PD Pulse con la cantidad al máximo y notas muy graves el sonido es muy rico en armónicos; el filtro del parcial lo domestica. Rótulo de Pulse W sin cambiar según la onda.

## D-072 — Drive del master
**Fecha:** 2026-12-16 · **Estado:** Aceptada (medida, pendiente de oír por el usuario)
- **Decisión:** una etapa de saturación **al principio de la cadena** (Drive → Leslie → Chorus/Phaser/Flanger → Delay → Reverb → EQ), con **un solo parámetro nuevo** `fx_drive` (0…100 %, por defecto 0 = apagado y sin coste), el cuarto mando de la celda EQ ("EQ / DRIVE"). Total: **474 parámetros**.
- **Algoritmo (`FX/Drive.h`):** `tanh` con ganancia 1 + 24·d² y una pequeña asimetría (armónicos pares e impares), **sobremuestreo 2×** con Butterworth de 4.º orden antes y después, paso bajo de 1 polo que cierra con el Drive, bloqueo de continua y **compensación de nivel** (un acorde de ≈ 0,12 RMS suena igual de fuerte con Drive 0 y 100 %). El mando se suaviza (20 ms) y se funde dentro de los primeros 2 puntos, sin clics.
- **Por qué antes del Leslie:** satura la mezcla de todas las capas (como un pedal o un previo) y el Leslie, el chorus y la reverb dan color a lo saturado. El previo propio del Leslie (`fx_leslie_drive`) sigue ahí para el órgano.
- **Presets (2):** Lead · **Drive Lead** (55 %), Bass · **Drive Bass** (50 %).
- **Prueba:** `fx_drive` (seno limpio con 0; 3.er armónico a −18 dB con 100 %; nivel ±2 dB; sin clics al mover el mando).
- **Límites:** el Drive no es por parcial; saturar a fondo un acorde denso genera intermodulación (es el carácter buscado). Con 96/192 kHz no se necesita más sobremuestreo, pero el coste crece con la frecuencia de muestreo.

## D-071 — Ataque + cuerpo, voice drift y feedback FM con envolvente
**Fecha:** 2026-12-16 · **Estado:** Aceptada (pendiente de oír por el usuario)
- **Petición:** descartar los 6 operadores del DX7 y cubrir los sintes de síntesis lineal (D-50, JD-800) con lo que hay: capas de ataque + cuerpo, voice drift y feedback que siga la envolvente. Sin mandos nuevos.
- **Feedback FM (`FmModel.h`):** lo que se realimenta en el operador 4 es su salida **con la envolvente** (y nada si su nivel es 0), como en el DX7. Antes se realimentaba el seno sin envolvente, y el operador seguía "raspando" aunque se apagara. Prueba nueva `fm_feedback_envolvente`: con feedback 1,0, los agudos (> 1,5 kHz) bajan 22 dB al pasar la envolvente del operador 4 al 25 % (con el código anterior solo bajaban 1 dB y la prueba fallaba). Los presets FM con feedback (FM Bass, Digital Gong, FM Piano, FM Brass) apenas cambian y siguen en −18 LUFS.
- **Voice drift (`Partial.h/.cpp`):** al empezar cada nota, una capa **Analog** recibe una desviación aleatoria pero determinista (sale de la semilla de la nota) de **±3 cents** de afinación y **±5 %** (≈ ±0,07 octavas) de cutoff. Las capas FM, Piano, EPiano, String, Modal y Organ no la reciben. Sin mando: `rk61::voiceDriftAmount` (1 = activo; 0 = apagado). Las pruebas lo apagan (miden alturas al cent) y la prueba `voice_drift` lo enciende a propósito: ocho notas iguales quedan entre −2,4 y +2,7 cents; apagado, idénticas.
- **Presets de ataque + cuerpo (5):** Pad · **Bell Attack Pad** (golpe de campana Modal sobre sierras lentas) · Pad · **Pluck Choir** (punteo de cuerda String sobre coro vocal con filtro Vowel) · Lead · **Pan Chiff** (flauta de pan: cuerpo senoidal con vibrato tardío y soplido de ruido al atacar; mono) · Strings · **Struck Strings** (golpe de marimba sobre cuerdas) · Poly · **Piano Pad** (piano eléctrico FM sobre colchón de sierras). Todos a −18 LUFS, registro ≤ 9 dB, macros funcionando (Macro 2 = filtro hacia oscuro).
- **Descartado:** el motor FM de 6 operadores (`motorde6parcialesFM.cpp`): demasiados parámetros y no cambia lo que cubrimos; ideas útiles ya aplicadas (feedback con envolvente).
- **Pruebas:** batería sin argumentos OK (salvo `piano_cpu` por velocidad de la máquina de pruebas, no del código), `--make-library` 432 comprobaciones OK.
- **Límites:** medido, no oído; el drift de ±3 cents puede notarse en notas largas sueltas (es el efecto buscado); si se quiere más o menos, se cambia la constante en `Partial.cpp` (0,03 y 0,07).

## D-070 — Nivelado real de la librería, fondo fijo, bandas negras y ancho 16:9
**Fecha:** 2026-12-16 · **Estado:** Aceptada (la parte de interfaz, pendiente de ver por el usuario). Posterior: el botón **Full** queda encendido (como Keys) en pantalla completa.
- **Petición:** nivelar los volúmenes de los presets con un acorde de referencia común y comprobarlo; renderizar el fondo con el piano desplegado para que el degradado no cambie; pantalla completa con negro en lo que sobra; ampliar el ancho hasta 16:9.
- **Volumen:** `rk61_render` se compiló y ejecutó por primera vez aquí (Linux, solo la parte sin interfaz) y se regeneró toda la librería con `--make-library`. Referencia única: acorde Do3-Mi3-Sol3, v100, sonoridad momentánea máxima a **−18 LUFS**. Resultado: **392 comprobaciones OK**. Los que quedan por debajo a propósito son los pianos con mucha dinámica y el FM E.Piano (se bajan para dejar margen al tocar fuerte: Grand −18,9 · Felt −19,8 · Upright −21,7 · FM E.Piano −21,1) y Orchestral Hit (−24,5, margen de 6,4 dB por ser un golpe muy puntiagudo).
- **Ajustes de presets que salieron del control de calidad:**
  - **Orchestral Hit:** la caída era de 0,4 s y la medida de volumen empieza a los 0,4 s, así que se calibraba la cola (−31 LUFS y 16,6 dB de recorte); ahora cae en ≈ 1 s.
  - **Macros sin efecto:** en los presets FM (Digital Gong, FM Brass, FM Piano, Syn Vox) Macro 1 = Timbre (índice FM) y Macro 2 = filtro hacia oscuro, como en los pianos FM; en los de solo sierras (Velvet Saw Pad, Wheel Blast, Sync Lead, Vowel Choir) Macro 2 = filtro hacia oscuro (el PWM no tenía nada que mover). Layered Chords, Jump Brass, Orchestral Hit y Vowel Choir: Macro 1 con más recorrido y filtros base algo más cerrados.
  - **Velvet Saw Pad:** seguimiento de teclado del filtro 0,35 → 0,7 (el registro pasa de 9,4 a 4,9 dB).
  - **Vowel Choir:** el filtro Vowel con el cutoff fijo hacía el nivel muy desigual entre octavas (16,7 dB). Ahora el filtro vocal sigue el teclado al 80 % y la capa de octava es un paso bajo que sigue la nota: 8,8 dB.
- **Herramienta:** variable de entorno `RK61_ONLY="Preset 1,Preset 2"` para procesar solo unos presets con `--make-library` (no reescribe `CONTROL_CALIDAD.md`).
- **Prueba `osc_sync` corregida:** medía la altura contando cruces por cero, y con sync hay tres por periodo (daba 660 Hz); ahora usa la autocorrelación en el periodo del maestro (0,999).
- **Resultados de la batería:** `rk61_render` sin argumentos: todo OK a 48 kHz. `--audit`: solo AUD-005 (el motor String ≈ 1,7 dB más bajo a 96 y 192 kHz, ya conocido).
- **Fondo:** el chasis se dibuja siempre con la altura del layout con el teclado en pantalla desplegado; con el teclado recogido la ventana solo enseña la parte de arriba del mismo fondo, y el degradado ya no cambia al desplegarlo.
- **Pantalla completa:** lo que sobra alrededor del contenido es **negro** (antes el color base del chasis).
- **Ancho 16:9:** el diseño pasa de 1180 × 740 a **1316 × 740** (16:9 con el teclado recogido). Los límites de la ventana son 1070 … 1800 px de ancho (misma escala mínima que antes). En pantalla completa el contenido se ensancha según la pantalla hasta 16:9 (con el teclado desplegado, hasta ≈ 1564 × 880 lógicos); los módulos flexibles (editor del parcial, Performance) reparten el ancho extra, y solo en pantallas más anchas que 16:9 quedan franjas negras.
- **Límite:** el ancho nuevo no se ha visto en pantalla (no se puede compilar la interfaz aquí): puede haber huecos o desajustes en alguna ficha del editor.

## D-069 — Filtro de formantes (Vowel)
**Fecha:** 2026-12-16 · **Estado:** Aceptada (pendiente de oír por el usuario)
- **Petición:** cubrir lo que falta de los sintes 80-90, de menor a mayor esfuerzo; cuarto paso (voces: "aah-ooh", coros, talk-box).
- **Decisión:** nuevo tipo de filtro **Vowel** (índice 5, al final de `flt_type`), **sin parámetros nuevos**: tres pasos banda en paralelo en F1, F2 y F3 de una vocal. El **cutoff elige la vocal** (200 Hz = U, 420 = O, 890 = A, 1,9 kHz = E, 4 kHz = I, con paso suave entre ellas, en orden U-O-A-E-I para que F1 y F2 cambien con suavidad). La **resonancia** estrecha los formantes. Cutoff modulable con LFO, envolvente, rueda, macros y key tracking: barrido de vocales.
- **Formantes** (voz masculina media): U 300/870/2240 · O 570/840/2410 · A 730/1090/2440 · E 530/1840/2480 · I 270/2290/3010 Hz.
- **Medido** (banco aparte, ruido blanco): los picos caen en los formantes de cada vocal (p. ej. U: 36,9 y 37,6 dB en F1 y F2, 6 dB entre ambos); compensación de nivel ×3 (la salida queda ≈ −10 dB respecto a la entrada de ruido; con una sierra suena más); barrido con modulación y resonancia variable estable (sin NaN).
- **Gráfica del filtro:** dibuja la suma de los tres formantes.
- **Prueba nueva:** `filtro_vowel` (el pico pasa de 2,3 kHz con la I a 870 Hz con la U).
- **Presets:** Pad · **Vowel Choir** (LFO pasea la vocal; Macro 1 la mueve) y Poly · **Phaser Poly** (el phaser de D-067).
- **Límite:** voz masculina media; medido, no oído. (Vowel Choir usa seguimiento de teclado del 80 %, ver D-070.)

## D-068 — Sincronización dura de osciladores (hard sync)
**Fecha:** 2026-12-16 · **Estado:** Aceptada (pendiente de oír por el usuario)
- **Petición:** cubrir lo que falta de los sintes 80-90, de menor a mayor esfuerzo; tercer paso (sync de osciladores, el lead agresivo del Prophet/Oberheim).
- **Decisión:** un mando nuevo por parcial, **Sync** (`p?_sync`, 0–36 semitonos, 0 = Off), en el motor Analog junto a Pulse W. El oscilador maestro marca la altura; el esclavo, Sync semitonos más agudo, reinicia su fase cada vez que el maestro completa un ciclo. Cada voz del unison lleva su pareja maestro/esclavo. Sin Sync el esclavo sigue al maestro, así que activarlo no produce saltos.
- **Destino nuevo en la matriz: Sync** (índice 6, al final): ±100 % = ±24 st. Con Filter Env, LFO, Macro o rueda se hace el barrido clásico.
- **Antialiasing:** formas ingenuas con corrección PolyBLEP de 2 muestras en cada salto (el reinicio y los saltos propios del esclavo), con el instante exacto del salto. Medido en banco aparte: con ratio 1 coincide con el saw PolyBLEP (diferencia −∞ dB); con ratio 2,5 el periodo es exactamente el del maestro (autocorrelación 0,996–0,998 en Saw, Square, Triangle y Sine); la energía aliasada de 14 a 22 kHz baja 11,5 dB frente a un reinicio sin corrección (maestro 1,5 kHz, ratio 3,3).
- **Preset de ejemplo:** Lead · **Sync Lead** (el filtro-envolvente barre el Sync al atacar; rueda = más Sync).
- **Prueba nueva:** `osc_sync` (altura del maestro con y sin sync, sin NaN, nivel comparable).
- **Límite:** medido, no oído; el plugin entero sin compilar.

## D-067 — Phaser y Flanger en la celda del Chorus
**Fecha:** 2026-12-16 · **Estado:** Aceptada (pendiente de oír por el usuario)
- **Petición:** cubrir lo que falta de los sintes 80-90 de menor a mayor esfuerzo; los efectos nuevos, sin agrandar el panel Master FX (intercambiar dentro del mismo sector).
- **Decisión:** el efecto de la celda superior izquierda pasa a tener cinco modos en el mismo desplegable: Chorus I, Chorus II, Chorus I+II (sin cambios), **Phaser** y **Flanger** (índices 3 y 4, al final: los presets y sesiones guardados siguen igual). El botón ON rotula el modo ("Chorus" / "Phaser" / "Flanger"). Mix es el mismo mando; **Rate** y **Fdbk** (parámetros nuevos `fx_mod_rate`, `fx_mod_fdbk`) aparecen solo en Phaser y Flanger.
- **Cambio de interfaz:** el desplegable pasa a la fila del botón ON (se quita el rótulo "MODE"; los nombres ya dicen "Chorus I…"). Mismo tamaño de panel.
- **DSP:** Phaser = 6 etapas de paso todo de 1.er orden, barrido exponencial 250 Hz – 3,5 kHz con LFO senoidal (L y R a 90°), realimentación hasta 0,81. Flanger = línea de 0,5–4,5 ms con LFO senoidal (L y R a 90°) y realimentación filtrada (paso bajo 9 kHz) hasta 0,86. Mix 100 % = mitad seco, mitad efecto.
- **Medido** (banco aparte, ruido): estables con realimentación 0 – 90 %, sin NaN; el nivel cambia entre −3,4 y +0,8 dB; el espectro muestra los barridos de las muescas (rango ≈ 29 dB); los modos de chorus no cambian (mismo camino de código).
- **Límite:** medido, no oído. No compilado el plugin.

## D-066 — Filtros paso banda y notch
**Fecha:** 2026-12-16 · **Estado:** Aceptada (pendiente de oír por el usuario)
- **Petición:** cubrir con los motores actuales lo que falta de los sintetizadores de los 80-90, de menor a mayor esfuerzo; primer paso.
- **Decisión:** dos tipos nuevos de filtro, **BP** y **Notch**, añadidos al final de `flt_type` (índices 3 y 4) para que los presets y sesiones guardados sigan igual. Son del mismo filtro de estado variable; sin parámetros nuevos.
- **Medido** (banco aparte, cutoff 1 kHz, 48 kHz): BP ganancia 0 dB en el centro y −14 dB a 100 Hz con res 0; con res 0,9 se estrecha (−16 dB a 500 Hz). Notch cae más de 150 dB en el centro y se estrecha con la resonancia (−20 dB a 900 Hz con res 0, −3,5 dB con res 0,9).
- **Uso:** Notch para el barrido tipo phaser con el LFO o la envolvente sobre Cutoff; BP para sonidos nasales o de "wah" y voces de formante (con dos parciales a cutoffs distintos).

## D-065 — Sonidos clásicos de los 80 y categoría nueva "Hits"
**Fecha:** 2026-12-16 · **Estado:** Aceptada (pendiente de oír por el usuario)
- **Petición:** presets de los sonidos típicos de los 80 (Michael Jackson y época) hechos con nuestros motores, sin copiar melodías, cada uno en su categoría; crear categoría si no existe.
- **Presets nuevos (9):** Pad · Velvet Saw Pad; Poly · Layered Chords; Brass · Jump Brass; Strings · Glide Strings (monofónico, glide en legato 95 ms); Bass · Moog Bass (mono, glide 28 ms) y ARP Bass (mono, seco); **Hits** · Orchestral Hit, Wheel Blast (la rueda abre el filtro mediante el slot 3 de la matriz) y Digital Gong (FM, ratios inarmónicos).
- **Categoría nueva "Hits":** golpes y efectos cortos. Orden en el menú: después de Brass. Se añade al grupo del botón **Strings** del GO:KEYS 3 (entre Brass y Poly).
- **Ampliación (FM de teclado digital, a petición del usuario tras escuchar sus preferidos de DX7: Brass 1, E.Piano 1, Piano 2/3, E.Organ 1):** Brass · FM Brass, Piano · FM Piano, Organ · FM Organ, con el motor FM (algoritmo 4>3 + 2>1). El E.Piano 1 ya lo cubre FM E.Piano. Aproximaciones por conocimiento del tipo de sonido, no copias de los patches.
- **Syn Vox (Lead):** voz sintética FM casi senoidal (ratios 1, 2 y 3 con poca modulación), mono con glide 45 ms en legato y vibrato retardado (550 ms). Es la aproximación del sonido tipo "SYN-VOX" del DX7 que usa la sintonía de Expediente X, solo el timbre; no se copia ninguna melodía.
- **Sin parámetros nuevos.** Solo se usan motores Analog y FM existentes; macros y rueda como el resto de la librería (Macro 1 = brillo, Macro 2 = color).
- **Límite:** los archivos se escribieron con niveles estimados. `rk61_render --make-library` los recalibra a −18 LUFS y regenera `CONTROL_CALIDAD.md`; mientras tanto el limitador protege, pero el volumen puede variar algunos dB.

## D-064 — Clic de tecla del órgano más suave
**Fecha:** 2026-12-16 · **Estado:** Aceptada (pendiente de oír por el usuario)
- **Problema:** en Jazz, Rock y Gospel Organ el usuario oye, al pulsar y al soltar, "un ruido blanco y un chasquido" (no saturación).
- **Causa probable:** el clic era una ráfaga de ruido de 1 a 4 kHz con borde digital (entraba de golpe) y el mismo clic, algo más flojo, al soltar. Sobre un sonido de senos graves destaca como un siseo.
- **Decisión:** banda de ≈ 350–1800 Hz con pasa bajo de 2 polos, entrada suave de 0,5 ms, caída de 4 ms, clic de soltar al 40 % del de pulsar (antes 60 %). Sin parámetros nuevos; el mando Click sigue mandando.
- **Medido** (banco aparte, Click 50 %): energía del clic de pulsar −4,7 dB, de soltar −6,2 dB; centroide espectral de 5,1 kHz a 1,9 kHz al pulsar y de 4,2 kHz a 1,6 kHz al soltar.
- **Prueba ajustada:** `og_click` pide +8 dB de agudos (antes +15), porque ahora hay menos energía por encima de 1,5 kHz.
- **Límite:** medido, no oído. Si sigue molestando, bajar Click en el preset o acortar aún más la caída.

## D-055 — Cuerda sin dinámica cuando Amp > Velocity es bajo
**Fecha:** 2026-12-16 · **Estado:** Aceptada
- **Decisión:** en el motor String, la fuerza de la pulsación sigue a la velocidad solo en la medida en que lo pide `amp_vel`: con 30 % o más, igual que antes; con 0, todas las notas igual de fuertes (la velocidad solo abre algo el brillo).
- **Motivo:** el clave real no tiene dinámica. Los presets existentes usan 45–70 % y no cambian.

## D-062 — Reed rehecho para acercarlo a un Wurlitzer
**Fecha:** 2026-12-16 · **Estado:** Aceptada (pendiente de oír por el usuario)
- **Problema:** el usuario dijo que el Reed estaba lejos de un Wurlitzer. Medido en un banco de pruebas, el modelo anterior era demasiado limpio (2.º armónico a −47 dB con velocidad suave y −23 dB con media), con el espectro muy inclinado y sin el color de caja.
- **Decisión:** se rehace solo el tipo Reed, sin parámetros nuevos (siguen 467): pastilla electrostática asimétrica, preamplificador, caja de altavoz pequeño controlada por Tone, segunda vibración de la lengüeta (batido) y caída de afinación al golpear fuerte. Detalle en ARQUITECTURA §5e. El preset Reed EP sube a Bark 0,6, Bell 0,4 y trémolo 5,4 Hz al 30 %.
- **Resultado medido:** 2.º armónico ≈ −21 dB con velocidad media y 4 dB más al apretar; armónicos hasta el 4.º–5.º a velocidad alta con cola que cae por capas; equilibrio de registro 3,7 dB; pp→ff 27 dB; −18 LUFS.
- **Prueba nueva:** `ep_reed_armonicos`. Se ajustaron `ep_tone_reed` (Tone sigue abriendo el brillo, +6,8 dB) y `ep_registro_reed`.
- **Límites:** es un modelo, no una réplica; no tiene el ruido de la mecánica (petición del usuario) ni el del amplificador. Si aún no convence, los mandos a tocar son Bark (mordida), Tone (caja) y Bell (ataque).
