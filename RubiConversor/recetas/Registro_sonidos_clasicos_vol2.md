## 4. Más clásicos compatibles para añadir

**Recetas (volumen 2):** JSON en `recetas/json_v2/` y `.zpreset` sin nivelar en `recetas/zpreset_v2/`. Nivélalos con `rk61_render --level recetas/zpreset_v2 niveladas` y escúchalos: ninguna receta se ha oído todavía.

### Roland Alpha Juno-1 / Juno-2 (1985–1986)
* **Clave en el RK-61:** `Analog` (`Saw` + `unison` alto + `detune`), `pitch` modulado con `Filter Env` o `LFO` en la matriz, `Chorus I+II`
- [ ] **Hoover Lead / Bass** — El sonido "aspiradora" mítico de finales de los 80 y principios de los 90 (rave, techno-pop). *Notas:* receta `Hoover Lead.json` (Lead · Analog + Analog; base de fábrica: swoop). Pared de sierras con unison 7 muy desafinado + otra una octava abajo; la envolvente de filtro (sin mover el filtro) da a cada nota el «swoop» de tono hacia abajo, y el portamento siempre activo y el Chorus I+II hacen el resto. Sirve también como bajo una octava más abajo.
- [ ] **Alpha Juno Warm Brass** — Más gordo y cremoso que el Juno-106. *Notas:* receta `Alpha Juno Warm Brass.json` (Brass · Analog + Analog; base de fábrica: Synth Brass). Unison de 3 sierras + pulso con PWM lento bajo un LP24 que se abre con un ataque de 80 ms: más gordo y cremoso que el brass del Juno-106.

### Yamaha CS-80 (1977, sonido eterno en los 80 y *synthwave*)
* **Clave en el RK-61:** 2 capas `Analog` con `detune` y `pan` abiertos, filtro `LP12` + `env_amount` lento, `Mod Wheel` al brillo y al vibrato
- [ ] **CS-80 Blade Brass** — El legendario brass/pad épico y expresivo (estilo Vangelis / *synthwave* moderno). *Notas:* receta `CS-80 Blade Brass.json` (Brass · Analog + Analog; base de fábrica: Soft Brass Pad / Synth Brass). Dos capas muy abiertas (pan ±0,4) y desafinadas, LP12 con envolvente lenta y mucha velocidad al filtro; la rueda abre el brillo (Mod Wheel > Cutoff) y añade vibrato a la vez, como el ribbon y el aftertouch del CS-80. Reverb grande estilo Vangelis.
- [ ] **CS-80 Silk Strings** — Cuerdas analógicas muy suaves y con mucho movimiento. *Notas:* receta `CS-80 Silk Strings.json` (Strings · Analog + Analog; base de fábrica: Lush Pad / 80s Strings). Dos capas de unison suave a cada lado, LP12 con poca resonancia y un LFO de corte distinto en cada capa (0,4 y 0,55 Hz) para el movimiento; la rueda abre el brillo.

### ARP Odyssey / ARP 2600 (70s, muy presentes en los 80)
* **Clave en el RK-61:** `Analog`, `voice_mode: Mono`, `hard sync` (`osc.sync`), `LFO` con forma `S&H` (Sample & Hold)
- [ ] **ARP Sync Lead** — Lead agudo y chillón con mucho carácter. *Notas:* receta `ARP Sync Lead.json` (Lead · Analog; base de fábrica: Sync Lead). Sierra con sync fijo alto (+12 st), agudo y chillón; aquí el barrido lo hacen la rueda y la velocidad (no la envolvente, como en el Prophet). Mono con glide corto.
- [ ] **ARP S&H Sci-Fi / Perc** — Secuencia aleatoria clásica de filtro/pitch con `LFO: S&H`. *Notas:* receta `ARP S-H Sci-Fi.json` (Hits · Analog; base de fábrica: Acid Bass). Pulso cuadrado con filtro muy resonante y LFO Sample & Hold a 8 Hz sobre el corte: la secuencia aleatoria clásica. Para la versión de tono aleatorio, cambia lfo.destination a Pitch y baja depth a 0,3. La rueda abre el filtro.

### Korg Polysix / Mono/Poly (1981)
* **Clave en el RK-61:** `Analog`, `Saw` o `Square` con `pulse_width`, `Chorus` / `Phaser` / `Flanger` integrado
- [ ] **Polysix Ensemble Strings** — Cuerdas con efecto `Phaser` o `Chorus` espeso, muy de los 80. *Notas:* receta `Polysix Ensemble Strings.json` (Strings · Analog + Analog; base de fábrica: 80s Strings / Sweep Pad). Sierras con LP12 abierto + pulso fino una octava arriba, pasadas por un Phaser lento y profundo: el ensemble de los 80 con más color que el chorus del Juno.
- [ ] **Polysix Punchy Bass** — Bajo analógico con pegada rápida y cuerpo medio. *Notas:* receta `Polysix Punchy Bass.json` (Bass · Analog + Analog; base de fábrica: Drive Bass / Moog Bass). Sierra + cuadrada una octava abajo con pegada rápida (decay de filtro 220 ms) y sostén alto para el cuerpo medio; un poco de drive.

### Roland JP-8000 / SuperSaw (finales de los 90, pero 100% `Analog` en RK-61)
* **Clave en el RK-61:** `Analog` con **`unison: 7`**, `detune` alto y `spread: 1.0`
- [ ] **SuperSaw Anthem Lead** — La pared de sierras desafinadas para leads y acordes masivos (trance/pop moderno). *Notas:* receta `SuperSaw Anthem Lead.json` (Lead · Analog + Analog; base de fábrica: Lush Pad / Bright Poly). Unison 7 con detune alto y spread 1 + otra capa de 5 una octava abajo; polifónico para acordes masivos, filtro casi abierto, delay y reverb de trance.

### Formantes / Voces sintéticas (exclusivo del filtro `Vowel` del RK-61)
* **Clave en el RK-61:** `filter.type: "Vowel"` con `LFO` o `Filter Env` moviendo el `cutoff` (200 Hz U · 420 O · 890 A · 1900 E · 4000 I)
- [ ] **Talkbox / Vowel Choir Pad** — Pad con efecto de coro o voz sintética que cambia de vocal al tocar o con la rueda. *Notas:* receta `Talkbox Vowel Choir Pad.json` (Pad · Analog + Analog; base de fábrica: O). Unison de sierras por el filtro Vowel en «O» (420 Hz); un LFO lento la balancea y la rueda la lleva hacia «A» y «E» (Mod Wheel > Cutoff). Una capa de triángulo una octava arriba da aire.
- [ ] **Robot Vowel Bass** — Bajo agresivo con formantes en movimiento (estilo Daft Punk / pop moderno). *Notas:* receta `Robot Vowel Bass.json` (Bass · Analog + Analog; base de fábrica: U). Sierras por el filtro Vowel: la envolvente barre de «U» a «A» en cada nota y un LFO lo mantiene en movimiento; una cuadrada una octava abajo con LP24 sostiene los graves que el Vowel quita. Drive para la agresividad; la rueda abre las vocales.

### Kawai K1 / Ensoniq SQ-80 (texturas digitales lo-fi de finales de los 80)
* **Clave en el RK-61:** Capas `FM` + `String` o `Modal` + `Analog` filtradas con `LP12`
- [ ] **80s Digital Choir / Glass Pad** — Pad aireado y un poco frío, perfecto para intros de baladas de finales de los 80. *Notas:* receta `80s Digital Choir Pad.json` (Pad · FM + Analog; base de fábrica: A). Capa FM suave de ataque lento (índice bajo) con LP12, frío y limpio, + unison de sierras por el filtro Vowel en «A» como coro; mucha reverb.
- [ ] **SQ-80 Grit Bell** — Campana ligeramente sucia con ataque rápido (`Modal` + `drive` muy suave). *Notas:* receta `SQ-80 Grit Bell.json` (Mallet · Modal + FM; base de fábrica: Tubular Bell / Crystal Bell). Campana Modal de baqueta dura + un golpe FM corto (cae en 150–400 ms) que ensucia el ataque; drive suave del master para el grano lo-fi.