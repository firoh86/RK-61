# Registro de sonidos clásicos compatibles con Rubikeys RK-61

Lista de sintetizadores de síntesis pura (sin samples PCM) de los años 70, 80 y principios de los 90 cuyos sonidos se pueden recrear con los motores del **RK-61** (`Analog`, `FM`, `Piano`, `E.Piano`, `String`, `Modal`, `Organ`).

**Recetas:** cada sonido tiene su JSON en `recetas/json/` y su `.zpreset` (sin nivelar) en `recetas/zpreset/`. Antes de usarlos, nivélalos con `rk61_render --level recetas/zpreset niveladas` y escúchalos: ninguna receta se ha oído todavía.

**Leyenda de estado:** `[ ]` Pendiente · `[x]` Lo quiero / Seleccionado

---

## 1. Analógicos clásicos (motor `Analog` + filtros `LP24` / `LP12`)

### Roland Juno-60 / Juno-106 (1982–1984)
* **Clave en el RK-61:** `Saw` / `Square` (`pulse_width`), `LP24`, **`Chorus I+II`**
- [ ] **Juno Warm Pad** — Pad ancho, cálido y sedoso con chorus clásico (muy *synth-pop* y *synthwave*). *Notas:* receta `Juno Warm Pad.json` (Pad · Analog + Analog + Analog; base de fábrica: Juno Pad). Sierra + pulso con PWM lento + sub una octava abajo, como el mezclador del Juno; filtro LP24 que se abre despacio y chorus I+II.
- [ ] **Juno Chorus Strings** — Cuerdas sintéticas brillantes con movimiento estéreo. *Notas:* receta `Juno Chorus Strings.json` (Strings · Analog + Analog; base de fábrica: 80s Strings). Sierras con una segunda capa una octava arriba, LP12 abierto y vibrato retardado; Chorus II da el movimiento estéreo.
- [ ] **Juno Sub/Square Bass** — Bajo redondo y limpio que encaja en cualquier mezcla pop. *Notas:* receta `Juno Sub Square Bass.json` (Bass · Analog + Analog; base de fábrica: Sub Bass / Moog Bass). Pulso cuadrado + sub una octava abajo, LP24 con poca envolvente: redondo y limpio. Chorus I muy ligero.
- [ ] **Juno Poly Keys / Pluck** — Acordes cortos y percusivos con envolvente de filtro rápida. *Notas:* receta `Juno Poly Keys.json` (Pluck · Analog + Analog; base de fábrica: Pluck Synth / Bright Poly). Sierra + pulso con envolvente de filtro rápida y algo de sostén (para que tenga cuerpo y llegue al volumen), chorus y un eco corto.

### Roland Jupiter-8 / Prophet-5 (1978–1984)
* **Clave en el RK-61:** 2–3 capas `Analog`, **`unison`**, `detune`, **`hard sync`** (`osc.sync`), `LP24`
- [ ] **Jupiter-8 Synth Brass** — Brass gigante, brillante y con pegada para riffs de los 80. *Notas:* receta `Jupiter-8 Synth Brass.json` (Brass · Analog + Analog; base de fábrica: Synth Brass / Jump Brass). Dos capas de sierra abiertas en estéreo y desafinadas; el filtro se abre con un ataque de 60 ms y más con la velocidad (la pegada).
- [ ] **Prophet-5 Hard Sync Lead** — Lead agresivo y cortante con barrido de `sync` (estilo *The Cars* / *prog-pop*). *Notas:* receta `Prophet-5 Hard Sync Lead.json` (Lead · Analog; base de fábrica: Sync Lead). Sierra con hard sync a +7 st; la envolvente de filtro barre el sync en cada nota y la rueda lo lleva más arriba. Mono con glide corto.
- [ ] **Jupiter Poly Stab** — Acorde gordo y abierto para stabs pop. *Notas:* receta `Jupiter Poly Stab.json` (Poly · Analog + Analog; base de fábrica: Layered Chords / Bright Poly). Unison de 3 sierras + capa una octava arriba, filtro que se cierra rápido tras el golpe: acorde gordo y abierto.
- [ ] **Prophet Brass Pad** — Pad con ataque de latón suave y cuerpo analógico. *Notas:* receta `Prophet Brass Pad.json` (Pad · Analog + Analog; base de fábrica: Synth Brass / Warm PWM Pad). Sierra + pulso con PWM lento; ataque de latón suave (200 ms) y filtro que se abre a lo largo de 350 ms.

### Minimoog Model D (1970, clásico de los 80 y 90)
* **Clave en el RK-61:** `voice_mode: Mono`, `glide_time`, hasta 3 capas `Analog` en octavas, `drive`
- [ ] **Minimoog Classic Bass** — Bajo grueso y profundo con pegada en el filtro. *Notas:* receta `Minimoog Classic Bass.json` (Bass · Analog + Analog + Analog; base de fábrica: Moog Bass). Tres osciladores como el Model D: sierra, cuadrada una octava abajo y sierra desafinada; LP24 con pegada y un toque de drive.
- [ ] **Minimoog Funk Bass** — Bajo con envolvente de filtro muy marcada y resonancia media. *Notas:* receta `Minimoog Funk Bass.json` (Bass · Analog + Analog; base de fábrica: quack). Envolvente de filtro muy marcada (decay 180 ms) con resonancia media y velocidad al filtro: «quack» funk.
- [ ] **Minimoog Fat Lead (tipo Emerson)** — Lead monofónico gordo con *portamento* (`glide_time`). *Notas:* receta `Minimoog Fat Lead.json` (Lead · Analog + Analog + Analog; base de fábrica: Moog Lead). Lead mono gordo tipo Emerson: sierras + cuadrada una octava abajo + triángulo arriba, portamento siempre activo y vibrato retardado.
- [ ] **G-Funk Whistle Lead** — Lead de onda `Sine`/`Triangle` agudo con portamento suave (principios de los 90). *Notas:* receta `G-Funk Whistle Lead.json` (Lead · Analog; base de fábrica: Sine Whistle). Triángulo agudo (más armónicos que un seno, para que Macro 1 tenga qué abrir), portamento suave siempre activo y vibrato con la rueda.

### Oberheim OB-Xa / OB-8 (1980–1983)
* **Clave en el RK-61:** Capas `Analog` con `pan` abierto, filtro **`LP12`** (más abierto y brillante), `detune` suave
- [ ] **OB-Xa Jump Brass** — El clásico polysynth/brass brillante y masivo de 1984. *Notas:* receta `OB-Xa Jump Brass.json` (Brass · Analog + Analog + Analog; base de fábrica: Jump Brass). Dos sierras muy abiertas en estéreo + pulso una octava abajo, filtro LP12 brillante con ataque rápido: el polysynth masivo de 1984.
- [ ] **OB-8 Lush Pad** — Pad muy amplio en estéreo, aireado y épico. *Notas:* receta `OB-8 Lush Pad.json` (Pad · Analog + Analog; base de fábrica: Lush Pad). Dos capas de unison de 4 sierras, una a cada lado (pan ±0,35), LP12 con movimiento lento del LFO y cola de reverb larga.
- [ ] **Oberheim Poly Sweep** — Acordes que se abren despacio con `filter.env_amount`. *Notas:* receta `Oberheim Poly Sweep.json` (Poly · Analog + Analog; base de fábrica: Sweep Pad / Layered Chords). Filtro casi cerrado (350 Hz) con mucha envolvente y ataque de 1,2 s: cada acorde se abre despacio.

### Roland SH-101 / TB-303 (1982)
* **Clave en el RK-61:** `Mono`, `Saw` o `Square`, filtro `LP24` con `resonance` alta, `drive`
- [ ] **SH-101 Snappy Bass** — Bajo seco, directo y percusivo de pop-dance de finales de los 80. *Notas:* receta `SH-101 Snappy Bass.json` (Bass · Analog + Analog; base de fábrica: Moog Bass / Drive Bass). Sierra + sub-oscilador cuadrado, envolvente de filtro muy corta (150 ms) y release seco: directo y percusivo.
- [ ] **SH-101 Mono Lead** — Lead simple, brillante y muy tocable. *Notas:* receta `SH-101 Mono Lead.json` (Lead · Analog + Analog; base de fábrica: Square Lead). Sierra y pulso mezclados como en el SH-101, LP24 brillante, glide legato corto y vibrato retardado con la rueda.
- [ ] **TB-303 Acid Bass** — Bajo resonante y ácido con saturación (`drive`). *Notas:* receta `TB-303 Acid Bass.json` (Bass · Analog; base de fábrica: slides). Sierra con LP24 muy resonante y envolvente marcada; el glide legato hace los «slides» y el drive da la saturación ácida.

---

## 2. Digitales de síntesis pura (`FM` de 4 operadores y ondas `PD`)

### Yamaha DX7 / TX81Z (1983–1987)
* **Clave en el RK-61:** Motor **`FM`** (algoritmos `4>3 + 2>1`, `4>3>2>1`, etc.)
- [ ] **TX81Z Lately Bass / Solid Bass** — El bajo FM más famoso del pop, R&B y house de finales de los 80 y principios de los 90. *Notas:* receta `TX81Z Lately Bass.json` (Bass · FM; base de fábrica: FM Bass). Bajo FM de dos pares: el modulador 2 da el golpe brillante y cae rápido; el par 4>3 una octava abajo pone el cuerpo. Feedback para el gruñido.
- [ ] **DX7 Crystal E.Piano** — Piano eléctrico brillante y cristalino de baladas pop de los 80. *Notas:* receta `DX7 Crystal E.Piano.json` (E.Piano · FM; base de fábrica: tine). El E.Piano del DX7: dos pares 1:1, con el operador 4 a razón 14 para el «tine» metálico del ataque, sensible a la velocidad; chorus suave.
- [ ] **DX7 Tubular / Glass Bell** — Campana digital con ataque metálico. *Notas:* receta `DX7 Tubular Bell.json` (Mallet · FM; base de fábrica: Crystal Bell / Tubular Bell). Campana FM con razones inarmónicas (1:3,5 y 2,75:7,75) y caídas largas; el operador 4 aporta el golpe metálico.
- [ ] **DX7 Metallic Brass** — Brass con ataque FM brillante y mordiente. *Notas:* receta `DX7 Metallic Brass.json` (Brass · FM; base de fábrica: FM Brass). Tres moduladores sobre una portadora (algoritmo 4, 3, 2>1) con feedback: ataque brillante y mordiente que crece con la velocidad.
- [ ] **DX7 FM Harp / Pluck** — Sonido punteado y limpio estilo *new wave*. *Notas:* receta `DX7 FM Harp.json` (Pluck · FM; base de fábrica: Harp / FM Piano). Punteado FM limpio: los moduladores caen en 250–500 ms y queda un tono casi puro que se apaga en 2,5 s.

### Casio CZ-101 / CZ-1000 (1984–1985)
* **Clave en el RK-61:** Ondas **`PD Saw`**, **`PD Pulse`**, **`PD Reso`** (`pulse_width` controla la distorsión de fase)
- [ ] **CZ Phase Bass** — Bajo digital con ataque filoso y mucho cuerpo. *Notas:* receta `CZ Phase Bass.json` (Bass · Analog + Analog; base de fábrica: PD Bass). Onda PD Saw cuya distorsión barre la envolvente (Filter Env > PWM), con un seno una octava abajo de cuerpo: ataque filoso y redondo a la vez.
- [ ] **CZ Resonant Pluck** — Pluck característico de onda `PD Reso`. *Notas:* receta `CZ Resonant Pluck.json` (Pluck · Analog; base de fábrica: PD Pluck). Onda PD Reso: la envolvente de filtro (sin mover el filtro) barre la resonancia digital en cada nota. Algo de sostén para que tenga cuerpo.
- [ ] **CZ Glassy Pad** — Pad digital frío y nítido de mediados de los 80. *Notas:* receta `CZ Glassy Pad.json` (Pad · Analog + Analog; base de fábrica: Evolving PD Pad). PD Pulse con unison y PWM muy lento + PD Saw una octava arriba; filtro abierto y sin resonancia: frío y nítido.

---

## 3. Híbridos y teclados míticos de la época

### Estilo Layer finales de los 80 (inspirado en D-50 / JD-800 sin PCM)
* **Clave en el RK-61:** Capa 1 **`Analog`** (cuerpo cálido) + Capa 2 **`FM`** o **`Modal`** (ataque brillante)
- [ ] **80s Bell + Analog Pad** — Pad cálido con brillo de campana al principio de cada nota. *Notas:* receta `80s Bell Analog Pad.json` (Pad · FM + Analog; base de fábrica: Bell Attack Pad / Campana Sobre Pad). Capa FM de campana que se apaga en 1,5 s sobre un pad de sierras que entra despacio. Macro 1 abre los dos filtros; Macro 2 sube el índice FM.
- [ ] **Hybrid Pop Brass** — Cuerpo de sierra analógica + ataque metálico FM. *Notas:* receta `Hybrid Pop Brass.json` (Brass · Analog + FM; base de fábrica: Synth Brass / FM Brass). Cuerpo de sierras con el filtro de brass + una capa FM corta (cae en 80–300 ms) que pone el ataque metálico; la velocidad lo afila.
- [ ] **Crystal Strings** — Cuerdas analógicas + transitorio cristalino FM. *Notas:* receta `Crystal Strings.json` (Strings · Analog + FM; base de fábrica: 80s Strings / Glass Pad). Cuerdas de unison con LP12 abierto + transitorio FM cristalino una octava arriba que se apaga en menos de 1 s.

### Clásicos electromecánicos y órgano (motores físicos dedicados)
* **Clave en el RK-61:** Motores **`Organ`** (+ `Leslie`), **`E.Piano`** (`Tine` / `Reed`), **`Modal`**
- [ ] **Hammond B-3 Gospel / Rock** — Órgano con drawbars y `Leslie` rápido/lento con la rueda. *Notas:* receta `B-3 Gospel Rock.json` (Organ · Organ; base de fábrica: Gospel Organ / Rock Organ). Drawbars 88 8800 004, escáner C3 y Leslie en modo Wheel: rueda abajo = lento, arriba = rápido. Sin dinámica, como el órgano real.
- [ ] **90s House Organ** — Sonido percusivo tipo M1 hecho con `Organ` o `FM`. *Notas:* receta `90s House Organ.json` (Organ · Organ; base de fábrica: House Organ). El órgano percusivo tipo M1: drawbars 00 8660 004 con percusión 2nd rápida y una envolvente que cae a un sostén del 35 % (suficiente para llegar al volumen).
- [ ] **Rhodes Tine Classic** — Piano eléctrico cálido con `tremolo` estéreo y un punto de `bark`. *Notas:* receta `Rhodes Tine Classic.json` (E.Piano · E.Piano; base de fábrica: Tine EP / Phaser Rhodes). Tine con bell y bark moderados y el trémolo estéreo del Suitcase (paneo a 4,5 Hz).
- [ ] **Wurlitzer Reed Pop** — Piano eléctrico más rugoso y con mordida. *Notas:* receta `Wurlitzer Reed Pop.json` (E.Piano · E.Piano; base de fábrica: Reed EP / Overdriven Wurly). Reed con bark alto (mordida al tocar fuerte), trémolo de amplitud suave y un toque de drive del master.