# Controladores MIDI con soporte

Solo entran controladores cuyos mensajes de fábrica **están confirmados por el fabricante** (manual, ficha o editor) o por el manual de Omnisphere 3 (Spectrasonics), que usa esos números. Lo que no se pudo confirmar queda fuera de soporte (D-075): no hay nadie que lo verifique con el aparato en la mano.

Casi todo es reasignable desde el editor de cada marca; esta lista describe el estado de fábrica. **Con MIDI Learn cualquier knob, fader o botón de cualquier controlador, esté o no en esta lista, se asigna a mano a un control del RK-61** (clic derecho en el control, y mueves el knob).

---

## 1. Qué hace hoy el RK-61 con cada mensaje

| Mensaje | Efecto |
| :--- | :--- |
| Notas, Pitch Bend | Sí |
| CC1 (rueda de modulación) | Fuente Mod Wheel de la matriz y profundidad del LFO |
| **CC74 (brillo)** | **Macro 1** (D-075). Casi todos los presets la definen como brillo |
| **CC71 (resonancia)** | **Macro 2** (D-075) |
| CC64 (pedal) | Sustain, con medio pedal |
| CC120 / CC121 / CC123–127 | All Sound Off / Reset Controllers / All Notes Off |
| Program Change y banco (CC0, CC32) | Dial = preset anterior o siguiente; salto = botón de categoría del GO:KEYS 3 (D-058, D-059) |
| **Cualquier CC asignado con MIDI Learn** | Mueve el control elegido (clic derecho en el mando; D-076) |
| Cualquier otro CC | Sin efecto: solo se muestra en el indicador LAST |
| Aftertouch, CC7, CC11 | No (D-075) |
| Canal | Todos (no se filtra) |

CC1, CC7, CC11, CC64, CC71, CC74 y CC120–123 son mensajes estándar de la norma MIDI; el resto de la lista depende de cada fabricante.

---

## 2. Controladores confirmados

### Roland GO:KEYS 3 (el de referencia)
Ver D-027, D-058 y D-059: rueda (CC1), pedal Hold (CC64), dial y flechas (Program Change) y botones de categoría.

### Roland A-88MKII
| Control | Mensaje | En el RK-61 |
| :--- | :--- | :--- |
| Botones S1 / S2 | CC80 / CC81 | Sin función |

### Akai MPK Mini mk3 (programa «PGM: MPC»)
| Control | Mensaje | En el RK-61 |
| :--- | :--- | :--- |
| Knobs 1, 2, 7, 8 | CC70, CC71, CC76, CC77 | Solo el knob 2 (CC71 → Macro 2) |
| Pads con el botón CC activo (banco A) | Pad 5 = CC20, pad 6 = CC21 | Sin función |
| Pads con el botón Prog Change activo | Program Change | Se interpretan como dial o botón de categoría (sin sentido práctico) |
| Pads, por defecto | Notas | Suenan como notas |

### Novation Launchkey (MK1 confirmada; en la MK3 y la MK4 dependen del modo)
| Control | Mensaje | En el RK-61 |
| :--- | :--- | :--- |
| Knobs 1–8 | CC21–28 | Sin función |
| Faders 1–8 (49 y 61 teclas) | CC41–48 | Sin función |
| Fader 9 | CC7 | Sin función |
| Rueda de modulación | CC1, fija | Sí |
| Pedal | CC64 por defecto (configurable en Components) | Sí |

En la MK3 y la MK4 los knobs y faders sirven por defecto al DAW; para mandar CC fijos hay que crear un **modo personalizado** con el editor Components.

### Arturia MiniLab 3
| Control | Mensaje | En el RK-61 |
| :--- | :--- | :--- |
| Knob 1 | CC74 | **Macro 1** |
| Knob 2 | CC71 | **Macro 2** |
| Knobs 7 y 8 | CC19 y CC16 | Sin función |
| Faders 1–4 | CC82, CC83, CC85, CC17 | Sin función |

### Arturia KeyLab Essential mk3
| Control | Mensaje | En el RK-61 |
| :--- | :--- | :--- |
| Knob 2 | CC71 | **Macro 2** |
| Knobs 3–9 | CC76, 77, 93, 18, 19, 16, 17 | Sin función |
| Sliders 1–5 | CC73, 75, 79, 72, 80 | Sin función |
| Botón de pantalla 2 | CC31 | Sin función |

El knob 1 de este modelo no figura en la fuente consultada: queda sin confirmar.

### Native Instruments Komplete Kontrol S-Series MK2 y Kontrol S MK3 (modo MIDI)
| Control | Mensaje | En el RK-61 |
| :--- | :--- | :--- |
| Knobs 1–8 (página 1) | CC14–21 | Sin función |

### Nektar Impact LX+ y LX MK3
Cinco presets internos; el 5, «Learn Friendly 2», es el que usa Spectrasonics.

| Modelo y preset | Control | Mensaje | En el RK-61 |
| :--- | :--- | :--- | :--- |
| LX49+ y LX61+, preset de mezcla | Faders 1–8 | CC7 en los canales 1–8 | Sin función |
| LX49+ y LX61+, preset de mezcla | Fader 9 / botones 1–8 / botón 9 | CC7 / CC12 / CC65 | Sin función |
| LX49+ y LX61+, preset general | Faders 3–8 | CC72, 91, 92, 93, 94, 95 | Sin función |
| LX61+ (perfil Omnisphere) | Knobs 1–4 (fila inferior) | CC89, 90, 96, 97 | Sin función |
| LX25+ | Knob 1 | CC74 | **Macro 1** |
| LX25+ | Knobs 6, 7, 8 | CC76, 77, 10 | Sin función |

### Korg Keystage
Knobs 1–8 en 16 páginas. Con MIDI 2.0 (Property Exchange) los CC se asignan solos; en la página de usuario son libres. Sin lista fija: el RK-61 solo reaccionará si un knob manda CC74 o CC71.

---

## 3. Fuera de soporte

Sin datos de fábrica confirmados, o asignables sin un valor fijo:
- Korg nanoKONTROL2, microKEY y nanoKEY.
- M-Audio Oxygen y Keystation.
- Akai: joystick y pedal del MPK Mini, y los modelos MPK 249 y 261.
- Roland A-49 (D-Beam, pedal de expresión) y la rueda de la A-88MKII.
- Arturia MiniLab 3, knobs 3–6, y KeyLab con Analog Lab (macros y navegación).
- NI Komplete Kontrol A-Series y M32, y la página 2 de los knobs de la Kontrol S MK3.

Si algún día alguien confirma los números de un modelo, se añade a la sección 2.

## 4. Qué se soporta y qué no (D-075)

- **Sí:** CC74 → Macro 1 y CC71 → Macro 2. Usan lo que ya existe (las macros de cada preset), sin crear controles ni tocar el motor de audio, y casi todos los controladores con knobs mandan al menos uno de esos dos.
- **No:** aftertouch (pide una fuente nueva en la matriz y solo lo confirman unos pocos teclados), CC7 y CC11 (chocan con el volumen general y con la automatización del anfitrión) y el MIDI Learn por defecto en una lista de aparatos. El MIDI Learn manual sí existe (D-076). Aftertouch, CC7 y CC11 se retoman si algún día se prueba con un controlador real.

## Fuentes

Manuales y fichas oficiales de Roland (A-88MKII), Akai (MPK Mini mk3), Novation (Launchkey), Arturia (MiniLab 3, KeyLab Essential mk3), Native Instruments (Kontrol S MK3) y Korg (Keystage); perfiles de hardware del manual de Omnisphere 3 de Spectrasonics (MPK Mini mk3, MiniLab 3, KeyLab Essential 61 mk3, Komplete Kontrol S49 mk2, Impact LX25+, LX61+ y LX61 mk3); Sound On Sound para la rueda de la Launchkey.
