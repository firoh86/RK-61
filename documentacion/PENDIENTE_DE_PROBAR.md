# Pendiente de probar (lista para el usuario)

Última actualización: 2026-12-16 (tarde). Marca lo que vayas probando y dime qué falla o qué ajustar.

**Ya comprobado por mí (sin interfaz, en Linux):** batería de pruebas (`rk61_render` sin argumentos) todo OK; `--audit` solo AUD-005; `--make-library` con 392 comprobaciones OK y todos los presets a −18 LUFS (D-070, D-078). **No he visto ni oído** la interfaz ni los sonidos.

## 1. Compilar
- [ ] Cerrar el standalone y compilar (evita `LNK1104`). La librería de presets ya viene calibrada: no hace falta ejecutar `--make-library`.
- [ ] Opcional en tu PC: `rk61_render` (sin argumentos) y `rk61_render --audit`. Avisa de cualquier línea que falle (`piano_cpu` depende de la velocidad del equipo; el umbral es 8×).

## 2. Interfaz nueva (D-070)
- [ ] **Ancho 16:9:** la ventana es más ancha (1316 × 740). Mira si algún panel queda raro o con huecos (editor del parcial, Performance, barra superior).
- [ ] **Fondo:** desplegar y recoger el teclado ("Keys"): el degradado del fondo no debe cambiar.
- [ ] **Pantalla completa (Full / F11 / Alt+Intro; Esc sale):** en un monitor 16:9 no debe haber bandas; lo que sobre en otros formatos debe ser negro.
- [ ] Teclado en pantalla: rueda de pitch bend, Oct −/+, Transpose, teclas iluminadas con el GO:KEYS 3, tocar con el teclado del ordenador.
- [ ] Logo en el panel LFO 1 y selector de preset ancho.
- [ ] **Enlace a la guía (D-077):** pasa el ratón por «RK-61» en la barra superior (la marca se aviva, cursor de mano y tooltip) y pulsa: debe abrir `https://firoh86.github.io/#/sonido/rk-61/guia` en el navegador. Prueba también en el VST3.
- [ ] Master FX: nueva disposición y gráfica del filtro con BP, Notch y Vowel.

## 3. Sonido
- [ ] Filtro **Vowel** (cutoff 200 Hz = U, 420 = O, 890 = A, 1,9 kHz = E, 4 kHz = I; la resonancia estrecha).
- [ ] Sync de osciladores (mando Sync, destino Sync en la matriz).
- [ ] Pianos (D-063: Grand, Upright, Felt, Reverse) y órganos (D-064).
- [ ] Los presets nuevos, ahora con volumen calibrado: Velvet Saw Pad, Vowel Choir · Layered Chords, Phaser Poly · Jump Brass, FM Brass · Glide Strings · Moog Bass, ARP Bass · Orchestral Hit, Wheel Blast, Digital Gong (categoría Hits) · FM Piano · FM Organ · Syn Vox, Sync Lead. Dime cuáles sobran, faltan o hay que ajustar.
- [ ] FM Brass / FM Piano / FM Organ y Syn Vox son aproximaciones a los patches de DX7 que te gustan; para afinarlos: notas sueltas del DX7 sin efectos, mantenidas 4 s y a dos velocidades.

- [ ] **Voice drift** (D-071): en las capas Analog cada nota nace con ±3 cents y ±5 % de cutoff distintos. Toca la misma nota repetida con un pad o una sierra: debe sonar "más vivo", sin desafinar. Si molesta o no se nota, dime y cambio las constantes.
- [ ] **Feedback FM:** FM Bass, Digital Gong, FM Piano, FM Brass: el brillo debe caer más natural al apagarse la nota.
- [ ] **Ataque + cuerpo (5 presets nuevos):** Bell Attack Pad, Pluck Choir (Pad) · Pan Chiff (Lead) · Struck Strings (Strings) · Piano Pad (Poly).
- [ ] Botón **Full** encendido mientras estás en pantalla completa.
- [ ] **Drive** (D-072): cuarto mando de la celda "EQ / DRIVE" del panel Master FX (comprueba que cabe bien). Con 0 no cambia nada; sube con un piano, un órgano y un pad: debe dar mordiente sin subir el volumen. Prueba también con Leslie y Chorus encendidos.
- [ ] **Ondas PD** (D-073): en el selector de onda, PD Saw / PD Pulse / PD Reso; **Pulse W** es la cantidad (el rótulo no cambia). Mueve Pulse W y prueba la matriz (Filter Env → PWM) para el barrido. Presets: PD Reso Lead (Lead), PD Bass (Bass), PD Pluck (Pluck).
- [ ] **Presets con Drive:** Drive Lead (Lead) y Drive Bass (Bass).
- [ ] **MIDI Learn (D-076):**
  - Clic derecho en una perilla, una barra o un botón ON/OFF abre el menú con «MIDI Learn».
  - Tras elegirlo, el control se perfila en el color de acento; al llegar un CC se quita el perfil y el control sigue ese CC (si no tienes controlador con knobs, el indicador LAST te dice si llega algo).
  - «Clear MIDI mapping» quita el de ese control; «Clear all» quita todos. Tras cerrar y abrir la aplicación se mantienen.
  - Los desplegables (ondas, modos) no llevan MIDI Learn.
- [ ] **Retoques de D-075:**
  - RBK-Plucky aparece en Pluck, con su sonido de siempre.
  - X Files Whistle (Lead): silbido con eco; toca notas ligadas para oír el glide y espera un poco para el vibrato.
  - USER marca «n/30» y, con 30, Save con un nombre nuevo avisa y no guarda.
  - El menú de presets se abre hacia abajo con un preset de USER elegido; los demás desplegables se abren hacia el lado donde caben (prueba el de abajo del todo).
  - «RK-61» centrado en la barra superior.
  - Ninguna tecla blanca iluminada muestra raya a la derecha (prueba varias, también en pantalla completa).
  - La rueda de pitch bend de la pantalla se mueve cuando mueves la del GO:KEYS 3 y vuelve al centro al soltarla.
  - Con un controlador que mande CC74 y CC71 (p. ej. un Arturia): se mueven la Macro 1 y la Macro 2.
- [ ] **36 presets nuevos (D-074):**
  - Mallet: Glockenspiel, Music Box, Kalimba, Steel Drum, Xylophone.
  - Pluck: Mandolin, Muted Guitar, Koto, Banjo. Strings: Pizzicato Strings, Ensemble Strings.
  - Keys: Celesta, Toy Piano, Wah Clav (rueda = wah). Organ: Drive Organ, Pipe Organ, Combo Organ.
- [ ] **House Organ** (D-080, nuevo): ¿suena a ese órgano hueco y nasal de los stabs del house? Prueba acordes cortos y la Macro 1 (drawbars agudos). Si no, dime cómo lo oyes y cambio el registro.
- [ ] **3 VCO Bass** (Bass) y **Synth Comp** (Poly), D-080: el bajo, ¿tiene cuerpo y golpe sin embarrar? ¿Se oye el movimiento del PWM? El comp, ¿acompaña bien con acordes y entra el filtro al tocar fuerte? Dime qué ajustar.
- [ ] **Estilo Moog y mezclas (D-081, 8 presets nuevos):** Funk Bass, Taurus Bass (Bass); Moog Brass (Poly); Fat Solo Lead, Moog Flute (Lead); Moog Pluck (Pluck); Piano Bloom (Poly: toca suave y fuerte, ¿florece el pad y entra el martillo?); Wood Organ (Organ). Dime cuáles se quedan, cuáles ajusto y cuáles se quitan.
- [ ] **49 recetas clásicas (D-083):** bajos, metales, leads, pads, cuerdas, campanas y E.Pianos de estilo clásico (lista en `CONTROL_CALIDAD.md`). Escúchalas y marca cuáles quitar o ajustar. Ojo con las repetidas en espíritu: *90s Club Organ* y *House Organ*, *Mono Funk Bass* y *Funk Bass*, *Classic Mono Bass* y *Moog Bass*.
  - E.Piano: Overdriven Wurly, Phaser Rhodes, Dyno Tines. Piano: Honky-tonk, Dark Cinematic Piano.
  - Pad: Juno Pad, Sweep Pad, Glass Pad, Evolving PD Pad. Brass: Soft Brass Pad.
  - Lead: Moog Lead, Square Lead, Sine Whistle. Bass: Slap Bass, Acid Bass, Rubber Bass, Sub Bass, 808 Bass, 808 Grit (en legato desliza).
- [ ] **Volúmenes nivelados a −18 LUFS (D-078):** Honky-tonk, Orchestral Hit, Upright, FM E.Piano, PD Pluck, Celesta, Toy Piano, Felt, Muted Guitar, Grand, Dark Cinematic, Drive Organ y RBK-Plucky. Orchestral Hit, PD Pluck y Kalimba quedaron algo más bajos (−21,1 / −19,9 / −19,5) para no limitar tocando a velocidad 90. Honky-tonk y los pianos dependen de *Vel > Lvl* (100 %): tocando suave suenan bastante menos; la curva *Soft* de la barra superior o bajar *Vel > Lvl* lo compensa.

## 4. Decisiones que te tocan
- [ ] ¿Chorus + Phaser a la vez? Hoy comparten celda (uno activo).
- [ ] Siguiente paso de la lista de sintes 80-90: wavetable o phase distortion; (el motor DX7 de 6 operadores se descartó).

## 5. Cierre técnico del plan
- [ ] AUD-005 (motor String ≈ 1,7 dB más bajo a 96/192 kHz), pluginval, escalado de pantalla. (VST3 probado en FL Studio y guía de uso revisada: hechos.)
- [ ] **Rueda del GO:KEYS (D-085):** gira la rueda despacio y deprisa: tiene que recorrer los presets seguidos sin saltar de categoría; los botones de categoría siguen funcionando como antes.
