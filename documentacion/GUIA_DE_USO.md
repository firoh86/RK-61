<!--
  Guía de uso del RK-61 (versión web).
  Las imágenes van en la carpeta img/ con el nombre que aparece en cada marcador.
  Cada hueco lleva una línea "📷 Captura NN" que dice qué debe verse en ella.
-->

# Rubikeys RK-61 — Guía de uso

## 1. Qué es el RK-61

El RK-61 es un sintetizador para **Windows x64** que funciona como programa independiente (*Standalone*) y como plugin **VST3**. Todo el sonido se genera por síntesis en tiempo real: **no usa muestras grabadas**, así que el programa es ligero y cada sonido se puede abrir y modificar hasta el fondo.

Nació para tocarse en directo con un teclado controlador, y por eso la interfaz prioriza lo que se toca (presets, rueda, macros, efectos) frente a lo que se programa.

![Vista general del RK-61](img/01-vista-general.png)

> 📷 **Captura 01:** ventana completa del RK-61 con el teclado en pantalla desplegado y un preset de la librería cargado.

### Cómo se enfoca

- **Un sonido se compone con cuatro capas.** Cada capa (*parcial*) tiene su propio motor de sonido, filtro, envolventes y LFO. Mezclando hasta cuatro, un piano puede llevar debajo una capa de cuerdas, o un pad puede mezclar un oscilador analógico con una campana.
- **Pocos controles, bien elegidos.** No hay páginas escondidas: lo que ves es lo que hay.
- **Pensado para tocar.** Dos macros, rueda de modulación, medio pedal, pitch bend, MIDI Learn y un banco de presets organizado por categorías.
- **32 voces de polifonía**, modo Poly o Mono con glide.

### Qué tipos de sintetizador cubre

| Familia | Cobertura | Cómo se consigue en el RK-61 |
| :--- | :--- | :--- |
| **Sustractivo analógico** (Moog, Juno, Prophet…) | Completa | Motor *Analog*: osciladores, unison, filtros y envolventes |
| **Sintetizadores de los 80** (pads, bajos, leads, brass) | Muy amplia | *Analog* con unison, chorus y reverb |
| **Distorsión de fase** (estilo CZ) | Parcial | Tres ondas PD en el motor *Analog* |
| **FM de 4 operadores** (estilo DX/TX) | Parcial: 4 operadores y 5 algoritmos, no 6 | Motor *FM* |
| **Piano acústico** | Modelado físico | Motor *Piano* |
| **Pianos eléctricos** (tipo Rhodes y Wurlitzer) | Modelado físico | Motor *E.Piano* |
| **Cuerda pulsada** (guitarra, arpa, plucks) | Modelado físico | Motor *String* |
| **Percusión afinada** (vibráfono, marimba, campanas) | Modelado físico | Motor *Modal* |
| **Órgano de ruedas fónicas** (tipo B-3) con Leslie | Modelado completo | Motor *Organ* + efecto *Leslie* |

### Lo que el RK-61 no es

- No reproduce muestras ni sonidos PCM (pianos o cuerdas grabados).
- No lleva batería ni percusión de caja o bombo. Solo hay un bajo tipo 808.
- No es un sintetizador de tabla de ondas, granular ni de 6 operadores.
- No incluye secuenciador ni arpegiador.

---

## 2. Los cuatro parciales

El corazón del RK-61 son sus **cuatro parciales**. Un parcial es una capa de sonido completa:

```
Parcial = motor de sonido → filtro → envolvente de amplitud → nivel y panorama
                               ↑            ↑
                       envolvente de filtro + LFO propio
```

Todos los parciales suenan a la vez cuando tocas una nota y se suman. Cada uno tiene:

- su **motor** (uno de los 7),
- su **filtro** y sus **dos envolventes** (filtro y amplitud),
- su **LFO**,
- sus controles de **Level, Pan, Tune y Fine**.

La **matriz de modulación**, los **macros** y los **efectos** son comunes a los cuatro.

![Selector de parciales](img/04-selector-parciales.png)

> 📷 **Captura 04:** la fila de los cuatro parciales con motores distintos (por ejemplo Piano, Analog, String y FM), con el parcial 1 seleccionado.

**El selector.** Cada pestaña (*PARTIAL 1…4*) muestra el motor que lleva, si el parcial está activo y su nivel. Pulsa una para editarla. Al empezar, solo el parcial 1 está activo.

**Clic derecho** en una pestaña: *Copy partial*, *Paste to partial* e *Init partial*. Sirve para duplicar una capa y desafinarla un poco, o para empezar de cero.

![Menú del parcial](img/05-menu-parcial.png)

> 📷 **Captura 05:** el menú de clic derecho sobre una pestaña de parcial.

### Controles comunes

Todas las perillas y barras se manejan igual:

| Acción | Efecto |
| :--- | :--- |
| Arrastrar | Cambia el valor |
| **Shift** + arrastrar | Ajuste fino |
| Doble clic | Vuelve al valor por defecto |
| Rueda del ratón | Cambia el valor |
| Pasar el ratón | Muestra el valor numérico en lugar del nombre |
| Clic derecho | Menú de **MIDI Learn** (ver §9) |

### Los siete motores

Cada parcial elige el motor en su lista *Mode*. Lo que se muestra en el panel de la izquierda cambia según el motor; el filtro, las envolventes y el LFO de la derecha son los mismos para todos.

#### Analog

El sintetizador sustractivo clásico: un oscilador (con unison) que pasa por el filtro.

![Motor Analog](img/06-motor-analog.png)

> 📷 **Captura 06:** el editor del parcial con el motor Analog: panel *Oscillator* completo.

| Control | Qué hace |
| :--- | :--- |
| **Wave** | Saw, Square, Triangle, Sine, Noise y tres ondas de distorsión de fase: **PD Saw**, **PD Pulse** y **PD Reso** |
| **Pulse W** | En Square, el ancho del pulso. En las ondas PD, la cantidad de distorsión (0 = seno puro) |
| **Unison** | De 1 a 7 osciladores por nota |
| **Detune** | Cuánto se desafinan entre sí los osciladores de unison |
| **Spread** | Cuánto se reparten en el estéreo |
| **Sync** | *Hard sync*: el oscilador esclavo reinicia su fase con cada ciclo del maestro. El control marca cuántos semitonos por encima suena el esclavo, y ahí está el timbre. Con la matriz se puede barrer |
| **Tune / Fine** | Afinación en semitonos y en centésimas |
| **Pan** | Panorama del parcial |

Los controles que no tienen efecto en la situación actual (por ejemplo *Detune* con *Unison* en 1) aparecen atenuados.

#### Piano

Un piano acústico **modelado**: cada nota son decenas de modos de vibración de la cuerda, con su martillo, sus batidos entre cuerdas y su inarmonicidad.

![Motor Piano](img/09-motor-piano.png)

> 📷 **Captura 09:** el panel del motor Piano con todas sus perillas, incluidas *Resonance*, *Room*, *Reverse* y *Length*.

| Control | Qué hace |
| :--- | :--- |
| **Hardness** | Dureza del martillo: más duro, más brillante |
| **Decay** | Escala de los tiempos de caída |
| **Body** | Cuerpo: más grave cálido, menos agudo |
| **Strings** | Desafinación entre las cuerdas de cada nota (los batidos del piano real) |
| **Inharm** | Inarmonicidad. También define el tamaño del instrumento: valores bajos suenan a piano de cola, altos a vertical |
| **Hammer** | Ruido del martillo y golpe grave |
| **Width** | Anchura estéreo |
| **Resonance** | Resonancia por simpatía: con el pedal pisado vibran las 48 cuerdas; sin él, solo las de las teclas pulsadas |
| **Room** | Cantidad de sala (reflexiones tempranas), de cerca a lejos |
| **Reverse** | Mezcla de la nota normal con la nota al revés, que crece hasta el ataque |
| **Length** | Cuánto tarda en crecer la nota al revés |

En este motor la caída la determina el modelo, así que *Decay* y *Sustain* de la envolvente de amplitud no actúan; *Attack* y *Release* sí (el release es el apagador).

#### FM

Cuatro operadores que se modulan entre sí, como en los sintetizadores FM clásicos.

![Motor FM](img/10-motor-fm.png)

> 📷 **Captura 10:** el panel del motor FM con los cuatro operadores a la vista y el selector de algoritmo.

| Control | Qué hace |
| :--- | :--- |
| **Algorithm** | Cómo se conectan los operadores (5 algoritmos). `>` significa «modula a» |
| **Feedback** | Realimentación del operador 4. Sigue la envolvente del propio operador |
| **Key Scl** | Escala por tecla: menos modulación en los agudos |
| **Ratio** | Razón de frecuencia de cada operador (0,25 a 16) |
| **Level** | En una portadora es el volumen; en un modulador, la cantidad de modulación |
| **Vel** | Sensibilidad a la velocidad de cada operador |
| **A / D / S / R** | Envolvente de cada operador |

Los operadores que modulan ponen el timbre y los que suenan directamente ponen el volumen. La envolvente de amplitud del parcial solo hace de puerta; mandan las de los operadores.

#### E.Piano

Piano eléctrico con su pastilla: el tipo Rhodes (púa) y el tipo Wurlitzer (lengüeta).

![Motor E.Piano](img/11-motor-epiano.png)

> 📷 **Captura 11:** el panel del motor E.Piano con el tipo *Tine* seleccionado.

| Control | Qué hace |
| :--- | :--- |
| **Type** | *Tine* (tipo Rhodes) o *Reed* (tipo Wurlitzer) |
| **Bell** | El «ding» del ataque |
| **Bark** | Saturación de la pastilla al tocar fuerte: más mordiente con más velocidad |
| **Tone** | Voicing: en Tine cambia la asimetría de la pastilla; en Reed, la inclinación del espectro y la caja |
| **Decay** | Escala de los tiempos de caída |
| **Trem Rate / Trem Depth** | Velocidad y profundidad del trémolo (en Tine es un panorama estéreo; en Reed, de volumen) |

#### String

Cuerda pulsada por guía de ondas: guitarra, arpa, bajo, plucks.

![Motor String](img/12-motor-string.png)

> 📷 **Captura 12:** el panel del motor String.

| Control | Qué hace |
| :--- | :--- |
| **Pick** | De dedo blando a púa dura |
| **Position** | Punto de pulsación: cerca del puente (fino) o hacia el centro (redondo) |
| **Damping** | Cuánto brillo pierde la cuerda en cada vuelta: más, y el sonido se apaga antes |
| **Decay** | Escala del tiempo de caída |
| **Stiff** | Rigidez: cuerda más gruesa, con armónicos agudos algo más altos |
| **Noise** | Golpe del dedo o de la púa |

#### Modal

Percusión afinada: un banco de resonadores que imita láminas y campanas.

![Motor Modal](img/13-motor-modal.png)

> 📷 **Captura 13:** el panel del motor Modal con el tipo *Vibraphone*.

| Control | Qué hace |
| :--- | :--- |
| **Type** | Vibraphone, Marimba o Bell |
| **Mallet** | Baqueta de blanda a dura (la velocidad también la endurece) |
| **Decay** | Escala del tiempo de caída |
| **Damping** | Los modos agudos se apagan antes |
| **Position** | Punto de golpe: del centro de la lámina al borde |
| **Motor Rate / Motor** | Velocidad y profundidad del motor del vibráfono (trémolo) |

#### Organ

Órgano de ruedas fónicas con nueve drawbars, percusión, clic de tecla y escáner de vibrato/chorus.

![Motor Organ](img/14-motor-organ.png)

> 📷 **Captura 14:** el panel del motor Organ con los nueve drawbars, la percusión y el selector *Vib / Chorus*.

| Control | Qué hace |
| :--- | :--- |
| **Drawbars** (16′ · 5⅓′ · 8′ · 4′ · 2⅔′ · 2′ · 1⅗′ · 1⅓′ · 1′) | Nivel de cada armónico, de 0 a 8; cada paso son −3 dB |
| **Percussion** | *Off*, *2nd* (4′) o *3rd* (2⅔′). Suena solo en la primera nota si no había otras teclas pulsadas |
| **Fast** | Caída rápida o lenta de la percusión |
| **Click** | Clic de los contactos al pulsar la tecla |
| **Vib / Chorus** | Escáner: *Off*, *V1–V3* (vibrato) y *C1–C3* (chorus) |

La velocidad no cambia el volumen, como en un órgano de verdad. Para completar el sonido, enciende el **Leslie** (§6).

---

## 3. Filtro y envolventes (cada parcial)

![Filtro y envolventes](img/08-envolventes.png)

> 📷 **Captura 08:** las columnas *Filter (TVF)* y *Envelopes* del parcial, con la curva del filtro y las envolventes dibujadas.

### Filtro

| Control | Qué hace |
| :--- | :--- |
| **Type** | **LP24** y **LP12** (paso bajo), **HP** (paso alto), **BP** (paso banda), **Notch** (rechazo de banda) y **Vowel** |
| **Cutoff** | Frecuencia de corte (20 Hz a 20 kHz) |
| **Resonance** | Realza el corte; al máximo roza la auto-oscilación |
| **Env Amt** | Cuánto mueve la envolvente de filtro el corte, hacia arriba o hacia abajo |
| **Key Trk** | Cuánto sigue el corte a la nota tocada |
| **Vel > Cut** | Cuánto abre el corte la velocidad |

**Vowel** es un filtro de formantes: el *Cutoff* elige la vocal (de U, pasando por O, A y E, hasta I) y la *Resonance* estrecha los formantes. Con una envolvente o el LFO sobre el corte, el sonido «habla».

![Visor del filtro](img/07-filtro-visor.png)

> 📷 **Captura 07:** el visor de la curva del filtro con el tipo *Vowel*, y otra con *LP24* (junta las dos en una sola imagen si puedes).

### Envolventes

Hay **dos ADSR** por parcial:

- **Amp** (amplitud): da forma al volumen de la nota. *Vel > Lvl* decide cuánto cambia el volumen con la velocidad; a 0 % no hay dinámica (lo normal en órganos y pads).
- **Filter Env** (filtro): mueve el corte con el tiempo, según *Env Amt*.

---

## 4. LFO, matriz y macros

### LFO

Cada parcial tiene su LFO, que se reinicia con cada nota.

![LFO](img/15-lfo.png)

> 📷 **Captura 15:** el panel del LFO con la onda y el destino visibles.

| Control | Qué hace |
| :--- | :--- |
| **Wave** | Sine, Triangle, Saw, Square y S&H (aleatoria) |
| **Rate** | Velocidad (0,05 a 20 Hz) |
| **Depth** | Profundidad. La escala depende del destino (con *Pitch*, valores bajos ya dan un vibrato notable) |
| **Delay** | Tiempo antes de que el LFO entre: ideal para un vibrato que aparece al sostener la nota |
| **Wheel > LFO** | Cuánta profundidad suma la rueda de modulación del teclado |
| **Destination** | Pitch, Cutoff, PWM, Pan o Amp (trémolo) |

### Matriz de modulación

Cuatro ranuras comunes a los cuatro parciales. Cada una conecta una **fuente** con un **destino** y una **cantidad** (positiva o negativa).

![Matriz de modulación](img/16-matriz-mod.png)

> 📷 **Captura 16:** el panel *Mod Matrix* con al menos dos ranuras rellenas (por ejemplo *Mod Wheel > Cutoff* y *Macro 1 > Timbre*).

| Fuentes | Destinos |
| :--- | :--- |
| Velocity · Key · LFO · Filter Env · Macro 1 · Macro 2 · Mod Wheel | **Cutoff** (±4 octavas) · **Pitch** (±12 semitonos) · **Level** (±24 dB) · **Pan** · **PWM** · **Timbre** · **Sync** |

**Timbre** hace algo distinto según el motor: el índice de modulación en FM, el brillo de la cuerda en String, los modos agudos en Modal, los drawbars agudos en Organ y los agudos en Piano y E.Piano.

**Ejemplo, para asignar la rueda al corte:** en una ranura elige fuente *Mod Wheel*, destino *Cutoff* y sube *Amount*.

### Macros y Play

El panel **Macros / Play** reúne lo que se toca en directo:

![Macros y Play](img/17-macros-play.png)

> 📷 **Captura 17:** el panel *Macros / Play* completo.

- **Macro 1 y Macro 2:** dos mandos que no hacen nada por sí solos; sirven de **fuente** en la matriz. Cada preset decide qué mueven (en la librería, Macro 1 suele abrir el brillo). Se pueden mover con el ratón o con un controlador: los CC 74 y 71 los mueven por defecto (§9).
- **Voice:** *Poly* o *Mono*.
- **Glide** y **Glide Mode:** el tiempo de deslizamiento entre notas y si actúa siempre o solo en legato.
- **Bend Rng:** el rango del pitch bend, de 1 a 12 semitonos.
- **Leslie:** interruptor, velocidad (*Slow*, *Fast* o *Wheel*), *Drive* y *Mix*.

---

## 5. Efectos maestros

Los efectos actúan sobre la suma de las 32 voces.

![Master FX](img/18-master-fx.png)

> 📷 **Captura 18:** el panel *Master FX* completo, con los efectos encendidos para que se vean sus perillas.

| Efecto | Controles |
| :--- | :--- |
| **Chorus / Phaser / Flanger** | Modo (Chorus I, II, I+II, Phaser, Flanger) y **Mix**. En Phaser y Flanger aparecen también **Rate** y **Fdbk** |
| **Delay** | **Time** (10 ms a 2 s), **Fdbk** y **Mix**. Cada eco sale algo más oscuro |
| **Reverb** | **Size**, **Decay** (0,3 a 10 s), **Tone** y **Mix** |
| **EQ / Drive** | **Low** (120 Hz), **Mid** (1 kHz) y **High** (8 kHz), de ±12 dB, más **Drive**, la saturación del master |

![Modos del chorus](img/19-chorus-modos.png)

> 📷 **Captura 19:** el efecto de modulación en modo *Phaser* o *Flanger*, con *Rate* y *Fdbk* visibles.

Detrás de todo van el **Master** (volumen general, en la barra superior) y un **limitador de seguridad** sin controles que evita saturar la salida.

---

## 6. Leslie

El **Leslie** es un altavoz giratorio con bocina (agudos) y tambor (graves) que giran a velocidades distintas, con efecto Doppler y vaivén de volumen en estéreo. Es el compañero natural del motor Organ, pero funciona con cualquier sonido.

![Leslie](img/20-leslie.png)

> 📷 **Captura 20:** el panel *Macros / Play* con el Leslie encendido y *Speed* en *Wheel*.

- **Speed:** *Slow* (coro lento), *Fast* (trémolo rápido) o *Wheel*: la rueda de modulación a la mitad o más pide la velocidad rápida. Los rotores aceleran y frenan con inercia, como en el altavoz real.
- **Drive:** saturación de válvulas antes de los rotores.
- **Mix:** a 100 % solo se oye el altavoz giratorio.

---

## 7. La cadena de señal

Este es el camino completo del sonido, desde la tecla hasta la salida:

```mermaid
flowchart TD
    MIDI["Teclado MIDI<br/>notas · rueda · pedal · CC"] --> VM["Gestor de voces<br/>32 voces · Poly/Mono · Glide"]

    subgraph VOZ ["Cada voz (×32)"]
        direction TB
        P1["Parcial 1"] --- P2["Parcial 2"] --- P3["Parcial 3"] --- P4["Parcial 4"]
    end

    VM --> VOZ

    subgraph PARCIAL ["Cada parcial"]
        direction TB
        MOT["Motor<br/>Analog · Piano · FM · E.Piano<br/>String · Modal · Organ"] --> FLT["Filtro<br/>LP24 · LP12 · HP · BP · Notch · Vowel"]
        FLT --> AMP["Envolvente de amplitud"]
        AMP --> PAN["Nivel · Pan"]
        ENVF["Envolvente de filtro"] -.-> FLT
        LFO["LFO"] -.-> FLT
        LFO -.-> MOT
    end

    VOZ --> PARCIAL
    MAT["Matriz de modulación (4 ranuras)<br/>Velocity · Key · LFO · Filter Env<br/>Macro 1 · Macro 2 · Mod Wheel"] -.-> PARCIAL

    PAN --> SUMA["Suma de las voces"]
    SUMA --> ESP["Espacio del piano<br/>(resonancia por simpatía + sala)"]
    ESP --> DRV["Drive"]
    DRV --> LES["Leslie"]
    LES --> CHO["Chorus / Phaser / Flanger"]
    CHO --> DLY["Delay"]
    DLY --> REV["Reverb"]
    REV --> EQ["EQ de 3 bandas"]
    EQ --> MST["Master"]
    MST --> LIM["Limitador de seguridad"]
    LIM --> OUT["Salida de audio"]
```

![Diagrama de la cadena](img/21-cadena-senal.png)

> 📷 **Captura 21 (opcional):** si tu web no dibuja diagramas Mermaid, exporta el diagrama de arriba como imagen y colócalo aquí.

Ideas clave:

- Las líneas **continuas** son el camino del audio; las **punteadas**, la modulación.
- Filtro, envolventes y LFO funcionan igual con cualquier motor.
- La matriz y los macros afectan a los cuatro parciales a la vez.
- Los efectos van **después** de sumar las voces: el reverb y el chorus son comunes a todo el sonido.

---

## 8. Configuración

### Audio (versión Standalone)

Pulsa **Audio / MIDI** en la barra superior. Se abre el diálogo de dispositivos.

![Diálogo de audio y MIDI](img/22-audio-midi.png)

> 📷 **Captura 22:** el diálogo *Audio / MIDI* con el desplegable *Audio device type* abierto, mostrando *ASIO* y *Windows Audio*.

![Configuración recomendada](img/23-audio-asio.png)

> 📷 **Captura 23:** el mismo diálogo con un driver ASIO elegido, 48000 Hz y 128 muestras, y la entrada MIDI del teclado activada.

| Ajuste | Recomendación |
| :--- | :--- |
| **Audio device type** | **ASIO**, si tu interfaz de audio tiene driver ASIO: es lo que menos latencia da. Si no, *Windows Audio* |
| **Output** | Tu interfaz de audio o tus auriculares |
| **Sample rate** | **48000 Hz**. Es la frecuencia con la que se ha probado el RK-61; 96 y 192 kHz aún no están validadas |
| **Buffer size** | Con ASIO, **128 muestras** (o 64 si no hay cortes). Con Windows Audio, el valor más bajo que no corte |
| **MIDI inputs** | Activa la casilla de tu teclado |

> **Latencia.** Con 128 muestras a 48 kHz el retardo del buffer son unos 2,7 ms. Con *Windows Audio* suele hacer falta un buffer mucho mayor (alrededor de 480 muestras, 10 ms).

> **ASIO y el resto de sonidos de Windows.** Con ASIO, algunos drivers dejan de reproducir el sonido del sistema (vídeos, música) mientras el RK-61 está abierto. Si te pasa, iguala la frecuencia de muestreo del dispositivo en Windows a la del RK-61 (*Configuración → Sistema → Sonido → tu interfaz → Propiedades → Formato → 48000 Hz*).

**En un DAW (VST3).** El audio y el MIDI los gestiona el DAW; el botón *Audio / MIDI* no aparece. Carga el RK-61 en una pista de instrumento y envíale el MIDI de tu teclado.

![RK-61 en un DAW](img/31-vst3-daw.png)

> 📷 **Captura 31:** el RK-61 abierto como plugin VST3 dentro de tu DAW.

### Barra superior

![Barra superior](img/02-barra-superior.png)

> 📷 **Captura 02:** la barra superior entera, con un preset cargado en el visor.

De izquierda a derecha:

- **RK-61:** la marca. Pulsarla abre esta guía en la web.
- **Visor de presets** con **<** y **>** para pasar al anterior o al siguiente.
- **Save · Delete · ... · Load · Init:** guardar tu sonido, borrarlo, renombrarlo o exportar su receta (menú **...**), cargar un `.zpreset` desde disco y volver al sonido inicial.
- **Velocity curve:** *Soft*, *Normal* o *Hard*, para adaptar la respuesta a tu teclado y tu forma de tocar.
- **Master:** volumen general, con el vúmetro.
- **Panic:** silencia todo y libera notas atascadas.
- **Audio / MIDI**, **Full** y **Keys** (solo en Standalone los dos primeros).

### Presets

![Menú de presets](img/03-menu-presets.png)

> 📷 **Captura 03:** el menú de presets abierto, con el encabezado *FACTORY* y un submenú de categoría desplegado.

Los presets de fábrica están agrupados por categorías: Piano, E.Piano, Organ, Keys, Pad, Strings, Brass, Poly, Lead, Pluck, Bass y Mallet. Debajo, en **USER**, van los tuyos.

![Guardar un preset](img/29-guardar-preset.png)

> 📷 **Captura 29:** el cuadro *Save preset* pidiendo el nombre.

- **Save** guarda en `%APPDATA%\Rubikeys\RK-61\Presets`. Puedes tener hasta **30** presets de usuario (el menú muestra *USER n/30*). Guardar con un nombre existente pregunta antes de sustituirlo.
- **Delete** manda el preset a la papelera de reciclaje.
- **... → Rename...** cambia el nombre de un preset tuyo (solo los de *USER*). Cambia el nombre, no el sonido: si has tocado mandos después de cargarlo, guarda antes con *Save*.
- **... → Export recipe...** guarda lo que suena ahora, aunque no lo hayas guardado, en dos archivos con el nombre que elijas: la receta `.json` (legible, la misma que usa RubiConversor) y el `.zpreset`. Sirve para hacer copias, compartir un sonido o retocarlo a mano y volver a convertirlo.
- Los presets de fábrica no se pueden sobrescribir: guarda una copia con otro nombre.

![Sección USER](img/30-menu-user.png)

> 📷 **Captura 30:** el menú de presets con la sección *USER* y algunos presets propios.

### Teclado en pantalla

**Keys** muestra u oculta un teclado en la parte inferior. Sirve para probar sonidos sin teclado físico y para ver qué notas llegan por MIDI: las teclas se iluminan al tocar.

![Teclado en pantalla](img/24-teclado-pantalla.png)

> 📷 **Captura 24:** el teclado en pantalla con un acorde iluminado.

![Octavas y rueda](img/25-teclado-octavas.png)

> 📷 **Captura 25:** el lado izquierdo del teclado con *Oct −*, *Oct +*, *Transpose* y la rueda de pitch bend desviada.

- **Oct − / Oct +** cambian la octava hasta tres arriba o abajo; **Transpose** la devuelve a 0.
- La **rueda de pitch bend** se mueve cuando mueves la del teclado físico, y también se puede arrastrar con el ratón.
- Puedes tocar las teclas con el ratón.

### Pantalla completa

**Full** (o **F11**) pone el RK-61 a pantalla completa; **Esc** sale. La interfaz se ensancha hasta 16:9 y lo que sobra en los lados se rellena de negro.

![Pantalla completa](img/26-pantalla-completa.png)

> 📷 **Captura 26:** el RK-61 a pantalla completa.

### Barra de estado

![Barra de estado](img/27-barra-estado.png)

> 📷 **Captura 27:** la barra de estado inferior mientras tocas un acorde con pedal.

Muestra en tiempo real: la actividad **MIDI**, las **voces** en uso, la última **nota**, el **pedal**, el **pitch bend** y la **rueda de modulación**, el número de **programa**, el último mensaje recibido y el nivel de salida (**peak**) con la reducción del limitador (**LIM**).

---

## 9. Controladores MIDI

### Mensajes que entiende

| Mensaje | Efecto |
| :--- | :--- |
| Notas, con velocidad | Tocan; *Note On* con velocidad 0 cuenta como *Note Off* |
| Pitch bend | Hasta ±12 semitonos, según *Bend Rng* |
| **CC1** (rueda de modulación) | Fuente *Mod Wheel* de la matriz y suma profundidad al LFO (*Wheel > LFO*) |
| **CC64** (sustain) | Pedal con **medio pedal**: los valores intermedios alargan el release |
| **CC74 / CC71** | Mueven **Macro 1** y **Macro 2** |
| **Program Change** | Cambia al preset siguiente o anterior |
| CC120, 121 y 123 | *All Sound Off*, *Reset Controllers* y *All Notes Off* |

### MIDI Learn

Cualquier control se puede asignar a un mando físico, como en otros plugins:

1. Haz **clic derecho** sobre una perilla, barra o interruptor y elige **MIDI Learn**. El control se rodea con un contorno de color.
2. **Mueve el mando** de tu controlador. Queda asignado, con su canal.
3. A partir de ahí, el mando recorre todo el rango del parámetro (en los interruptores, un valor de 64 o más es *On*).

![Menú de MIDI Learn](img/28-midi-learn-menu.png)

> 📷 **Captura 28:** el menú de clic derecho sobre una perilla con *MIDI Learn*, *Cancel MIDI Learn*, *Clear MIDI mapping* y *Clear all MIDI mappings*.

![MIDI Learn activo](img/32-midi-learn-activo.png)

> 📷 **Captura 32:** una perilla con el contorno de «escuchando» mientras espera que muevas un mando.

- **Clear MIDI mapping** quita la asignación de ese control; **Clear all MIDI mappings** quita todas.
- No se pueden asignar los controladores reservados (CC0, 1, 6, 32, 38, 64, 98 a 101 y 120 en adelante).
- Las asignaciones se guardan solas en `%APPDATA%\Rubikeys\RK-61\midi_map.xml` y se mantienen al reabrir el programa.

### Controladores compatibles

El RK-61 está pensado y probado con el **Roland GO:KEYS 3**: sus botones de categoría, su dial y su rueda funcionan directamente (los botones de categoría saltan entre grupos de presets, y los botones *Synth* y *Other* encienden el Reverb y el Leslie).

Para otros teclados controladores, la lista de los mandos más usados de cada fabricante, con los CC que envían de fábrica, está en [CONTROLADORES_MIDI.md](CONTROLADORES_MIDI.md). Solo se incluyen los que el fabricante documenta; para cualquier otro, MIDI Learn resuelve la asignación en dos clics.

---

## 10. Atajos y consejos

- **Pulsa y prueba.** Casi todo lo que no entiendas se aprende moviéndolo mientras suena una nota sostenida.
- **Empieza con un preset** parecido a lo que buscas y quita o cambia una sola cosa.
- **Capas:** activa un segundo parcial con otro motor, baja su nivel y ajusta *Tune* o *Fine* para dar anchura.
- **Doble clic** en cualquier control lo devuelve a su valor por defecto; **Shift** da ajuste fino.
- **¿Algo suena atascado?** *Panic*.
