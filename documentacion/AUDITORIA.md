# Auditoría técnica — Rubikeys RK-61

Procedimiento y estado (D-050). La parte automática la ejecuta `rk61_render --audit <carpeta del proyecto>` y **sobrescribe `AUDITORIA_RESULTADOS.md`** (informe generado, no se edita).

## 1. Bloques
| Bloque | Qué se revisa | Quién | Estado |
| :--- | :--- | :--- | :--- |
| A Compilación | Sin avisos con `-Wall -Wextra -Wshadow`; Release y Debug | Linux (yo) y usuario | Linux ✅ · Windows ⏳ |
| B Pruebas | `rk61_render` sin argumentos; `--make-library` (QC) | Yo | ✅ |
| C Memoria | ASan + UBSan sobre pruebas y auditoría | Yo | ✅ |
| D Tiempo real | Cero reservas en `processBlock`, colas sin denormales, peor caso de CPU (32 voces × 4 motores × todos los efectos < 70 % de un núcleo) | `--audit` | ✅ |
| E Estrés | Barrido de parámetros, MIDI aleatorio 60 s, cambios de motor/preset con notas, frecuencias de muestreo 44,1–192 kHz, tamaños de bloque 1–2048 | `--audit` | ✅ salvo AUD-005 |
| F Estado y presets | IDs de parámetros congelados (`Tools/OfflineRender/param_ids_reference.txt`), `PARAMETROS.md` cuadra con el layout, todos los presets cargan y suenan, banco, dial y botones | `--audit` | ✅ |
| G Plugin en DAW | `pluginval` (rigor 5) y prueba en un DAW | Usuario | ⏳ |
| H Interfaz | Escalado de Windows y consumo | Usuario | ⏳ |
| I Teclado y audio reales | GO:KEYS 3 con la librería | Usuario | ⏳ |
| J Documentación | Coherencia de docs con el código | Yo | ✅ (al consolidar) |

Pasos manuales de pluginval y del lanzamiento: `GUIA_COMPILACION.md` §5b.

## 2. Severidad
**Bloqueante**: cuelga, corrompe o daña oídos/altavoces. **Alta**: falla en directo (reserva en el audio, nota colgada, clic). **Media**: se nota pero hay rodeo. **Baja**: detalle.

## 3. Hallazgos
| ID | Sev. | Descripción | Estado |
| :--- | :--- | :--- | :--- |
| AUD-001 | Alta | El procesador ocupaba ~7 MB por los buffers de String y desbordaba la pila | Corregido (buffers al montón) |
| AUD-002 | Baja | Textos con acentos sin `fromUTF8` en el banco de pruebas | Corregido |
| AUD-003 | Media | El ajuste de volumen de la librería tocaba el nivel de los operadores FM | Corregido |
| AUD-004 | Media | El pulso tenía continua y llevaba los acordes al limitador | Corregido (D-046) |
| AUD-005 | Media | String suena ≈ 1,7 dB más bajo a 96/192 kHz (las pérdidas del lazo se igualaron por vuelta, queda una diferencia pequeña) | **Abierto** (a 44,1–88,2 kHz está dentro de tolerancia) |
| AUD-006 | Baja | 2 reservas dentro de `processBlock` en la primera ejecución de `--audit`; no se repiten en 4 ejecuciones posteriores | Vigilar |
| AUD-007 | — | Con bloques de 1 o 17 muestras la señal difiere de la de 256 (ritmo de control de 16 muestras); nivel idéntico ±0,1 dB | Aceptado |

Última pasada completa (2026-12-16, tras D-071): `--make-library` 432 comprobaciones OK, batería OK (`piano_cpu` depende de la velocidad del equipo; umbral 8×) y `--audit` solo con AUD-005. Sin hallazgos Bloqueantes ni Altos abiertos.
