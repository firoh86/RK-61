#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
rk61_preset.py — conversor de presets del Rubikeys RK-61 (.zpreset <-> JSON legible).

Uso rápido:
    python rk61_preset.py to-preset mi_sonido.json            -> "Mi Sonido.zpreset"
    python rk61_preset.py to-json "Acid Bass.zpreset"          -> "Acid Bass.json" (exacto)
    python rk61_preset.py to-json "Acid Bass.zpreset" --clean  -> solo lo que suena
    python rk61_preset.py validate mi_sonido.json
    python rk61_preset.py init -o plantilla.json               -> preset Init completo
    python rk61_preset.py schema -o rk61_preset.schema.json    -> JSON Schema
    python rk61_preset.py params                               -> tabla de los 474 parámetros
    python rk61_preset.py cpp-table -o ../Source/Presets/RecipeTable.h   -> la misma tabla para el plugin

Sin dependencias: solo la biblioteca estándar de Python 3.8+.

El formato .zpreset es el que escribe Source/Presets/PresetManager.cpp (formatVersion 1):
XML con raíz <RK61Preset formatVersion="1" product="RK-61" name="..." category="...">
y un hijo <RK61_STATE> con un <PARAM id="..." value="..."/> por parámetro del APVTS,
ordenados por id. Los valores van en unidades reales (dB, ms, Hz, 0..1); las listas
(choice) guardan el índice; los on/off, 0.0 o 1.0. La tabla de abajo sale de
Source/Parameters/ParameterLayout.cpp; si el plugin añade parámetros, hay que añadirlos aquí.
"""

import argparse
import json
import math
import os
import re
import struct
import sys
import xml.etree.ElementTree as ET

FORMAT_VERSION = 1
ROOT_TAG = "RK61Preset"
STATE_TAG = "RK61_STATE"
PRODUCT = "RK-61"

FACTORY_CATEGORIES = ["Piano", "E.Piano", "Organ", "Keys", "Pad", "Strings", "Brass", "Hits",
                      "Poly", "Lead", "Pluck", "Bass", "Mallet"]

ENGINES = ["Analog", "Piano", "FM", "E.Piano", "String", "Modal", "Organ"]

# Sección del JSON de cada motor (solo actúa con ese motor).
ENGINE_SECTION = {"Analog": "osc", "Piano": "piano", "FM": "fm", "E.Piano": "epiano",
                  "String": "string", "Modal": "modal", "Organ": "organ"}


# =====================================================================================
#  Tabla de parámetros
# =====================================================================================
class Param:
    __slots__ = ("id", "path", "kind", "min", "max", "step", "default", "choices", "unit", "desc")

    def __init__(self, pid, path, kind, mn=None, mx=None, step=0.0, default=0.0, choices=None, unit="", desc=""):
        self.id, self.path, self.kind = pid, tuple(path), kind
        self.min, self.max, self.step = mn, mx, step
        self.default, self.choices, self.unit, self.desc = default, choices, unit, desc

    # valor por defecto tal como se guarda en el XML (float)
    def default_stored(self):
        return f32(self.default)


PARAMS = []


def add(pid, path, kind, *a, **k):
    PARAMS.append(Param(pid, path, kind, *a, **k))


def flt(pid, path, mn, mx, default, step=0.0, unit="", desc=""):
    add(pid, path, "float", mn, mx, step, default, unit=unit, desc=desc)


def pct(pid, path, default, desc="", mx=1.0):
    add(pid, path, "float", 0.0, mx, 0.001, default, unit="0..1", desc=desc)


def integer(pid, path, mn, mx, default, unit="", desc=""):
    add(pid, path, "int", mn, mx, 1.0, default, unit=unit, desc=desc)


def choice(pid, path, choices, default, desc=""):
    add(pid, path, "choice", 0, len(choices) - 1, 1.0, default, choices=choices, desc=desc)


def boolean(pid, path, default, desc=""):
    add(pid, path, "bool", 0, 1, 1.0, 1.0 if default else 0.0, desc=desc)


# ---- Globales ----
flt("master_gain", ["global", "master_gain"], -60, 12, 0.0, 0.1, "dB", "Volumen general (después, limitador a -0,3 dBFS)")
choice("vel_curve", ["global", "velocity_curve"], ["Soft", "Normal", "Hard"], 1, "Curva de velocidad: Soft x^0,6 · Normal x · Hard x^1,7")
integer("pb_range", ["global", "pitch_bend_range"], 1, 12, 2, "st", "Rango del pitch bend")
choice("voice_mode", ["global", "voice_mode"], ["Poly", "Mono"], 0, "Polifónico (32 voces) o monofónico")
flt("glide_time", ["global", "glide_time"], 0, 2000, 0.0, 0.0, "ms", "Portamento; 0 = sin glide")
choice("glide_mode", ["global", "glide_mode"], ["Always", "Legato"], 1, "Legato: solo con otra tecla pulsada")

# ---- Parciales ----
FEET = ["16'", "5 1/3'", "8'", "4'", "2 2/3'", "2'", "1 3/5'", "1 1/3'", "1'"]
for i in range(4):
    n = i + 1
    P = lambda s: "p%d_%s" % (n, s)
    base = ["partials", i]
    boolean(P("active"), base + ["active"], i == 0, "Capa encendida")
    flt(P("level"), base + ["level"], -60, 6, 0.0, 0.1, "dB", "Nivel de la capa")
    flt(P("pan"), base + ["pan"], -1, 1, 0.0, 0.01, "-1..1", "Panorama (-1 izquierda, 1 derecha)")
    integer(P("tune"), base + ["tune"], -24, 24, 0, "st", "Transposición")
    flt(P("fine"), base + ["fine"], -100, 100, 0.0, 0.1, "ct", "Afinación fina")
    choice(P("mode"), base + ["engine"], ENGINES, 0, "Motor de la capa")
    # Piano
    pb = base + ["piano"]
    pct(P("pn_hard"), pb + ["hardness"], 0.5, "Dureza del martillo (más = más brillante)")
    flt(P("pn_decay"), pb + ["decay"], 0.25, 3.0, 1.0, 0.0, "x", "Escala de los tiempos de caída")
    flt(P("pn_detune"), pb + ["detune"], 0, 6, 1.2, 0.01, "ct", "Desafinación entre cuerdas (batidos)")
    flt(P("pn_inharm"), pb + ["inharmonicity"], 0, 2, 1.0, 0.01, "x", "Inarmonicidad; <=1 cola, >=1,6 vertical")
    pct(P("pn_thump"), pb + ["hammer_noise"], 0.4, "Ruido de martillo y golpe grave")
    pct(P("pn_body"), pb + ["body"], 0.4, "Cuerpo: más grave cálido, menos agudo")
    pct(P("pn_width"), pb + ["width"], 0.4, "Anchura estéreo")
    pct(P("pn_reso"), pb + ["resonance"], 0.0, "Resonancia por simpatía (48 cuerdas)")
    pct(P("pn_room"), pb + ["room"], 0.0, "Reflexiones tempranas de la sala")
    pct(P("pn_rev_mix"), pb + ["reverse_mix"], 0.0, "Mezcla con la nota al revés")
    flt(P("pn_rev_len"), pb + ["reverse_length"], 0.3, 3.5, 1.5, 0.01, "s", "Cuánto tarda en crecer la nota al revés")
    # E.Piano
    eb = base + ["epiano"]
    choice(P("ep_type"), eb + ["type"], ["Tine", "Reed"], 0, "Tine (Rhodes) o Reed (Wurlitzer)")
    pct(P("ep_bell"), eb + ["bell"], 0.4, "Ding del ataque y golpe de martillo")
    pct(P("ep_bark"), eb + ["bark"], 0.35, "Saturación de la pastilla al tocar fuerte")
    pct(P("ep_tone"), eb + ["tone"], 0.5, "Voicing de la pastilla")
    flt(P("ep_decay"), eb + ["decay"], 0.25, 3.0, 1.0, 0.0, "x", "Escala de los tiempos de caída")
    flt(P("ep_trem_rate"), eb + ["tremolo_rate"], 1, 10, 4.5, 0.01, "Hz", "Velocidad del trémolo")
    pct(P("ep_trem_depth"), eb + ["tremolo_depth"], 0.0, "Profundidad del trémolo (Tine = paneo, Reed = amplitud)")
    # String
    sb = base + ["string"]
    pct(P("st_pick"), sb + ["pick"], 0.5, "Dedo blando <-> púa dura")
    pct(P("st_pos"), sb + ["position"], 0.25, "Punto de pulsación: puente <-> centro")
    pct(P("st_damp"), sb + ["damping"], 0.4, "Pérdida de agudos por vuelta")
    flt(P("st_decay"), sb + ["decay"], 0.25, 3.0, 1.0, 0.0, "x", "Escala del tiempo de caída")
    pct(P("st_stiff"), sb + ["stiffness"], 0.2, "Rigidez (inarmonicidad de cuerda gruesa)")
    pct(P("st_noise"), sb + ["noise"], 0.3, "Golpe del dedo o la púa")
    # Modal
    mb = base + ["modal"]
    choice(P("md_type"), mb + ["type"], ["Vibraphone", "Marimba", "Bell"], 0, "Tipo de resonador")
    pct(P("md_hard"), mb + ["hardness"], 0.5, "Baqueta blanda <-> dura")
    flt(P("md_decay"), mb + ["decay"], 0.25, 3.0, 1.0, 0.0, "x", "Escala del tiempo de caída")
    pct(P("md_damp"), mb + ["damping"], 0.3, "Los modos altos se apagan antes")
    pct(P("md_pos"), mb + ["position"], 0.3, "Punto de golpe: centro <-> borde")
    flt(P("md_mot_rate"), mb + ["motor_rate"], 1, 10, 5.0, 0.01, "Hz", "Velocidad del motor (trémolo)")
    pct(P("md_mot_depth"), mb + ["motor_depth"], 0.0, "Profundidad del motor")
    # Organ
    ob = base + ["organ"]
    dflt = [8, 8, 8, 0, 0, 0, 0, 0, 0]
    for d in range(9):
        flt(P("og_db%d" % (d + 1)), ob + ["drawbars", d], 0, 8, dflt[d], 1.0, "0..8", "Drawbar " + FEET[d] + " (cada paso -3 dB)")
    choice(P("og_perc"), ob + ["percussion"], ["Off", "2nd", "3rd"], 0, "Percusión (disparo único)")
    boolean(P("og_perc_fast"), ob + ["percussion_fast"], True, "Caída rápida (0,2 s) o lenta (1 s)")
    pct(P("og_click"), ob + ["click"], 0.4, "Clic de los contactos")
    choice(P("og_vib"), ob + ["vibrato"], ["Off", "V1", "V2", "V3", "C1", "C2", "C3"], 0, "Escáner de vibrato/chorus")
    # FM
    fb = base + ["fm"]
    choice(P("fm_alg"), fb + ["algorithm"], ["4>3>2>1", "4>3 + 2>1", "(4>3, 2)>1", "4, 3, 2>1", "4>3 + 2 + 1"], 1,
           "Algoritmo (> = modula a)")
    pct(P("fm_fb"), fb + ["feedback"], 0.0, "Realimentación del operador 4")
    pct(P("fm_key"), fb + ["key_scale"], 0.0, "Menos índice en agudos")
    for op in range(4):
        o = "fm%d_" % (op + 1)
        opb = fb + ["operators", op]
        flt(P(o + "ratio"), opb + ["ratio"], 0.25, 16, 1.0, 0.25, "x", "Razón de frecuencia")
        pct(P(o + "level"), opb + ["level"], 0.8 if op == 0 else (0.35 if op == 1 else 0.0),
            "Portadora: volumen · modulador: índice")
        pct(P(o + "vel"), opb + ["velocity"], 0.5, "Sensibilidad a la velocidad")
        flt(P(o + "a"), opb + ["attack"], 0.5, 10000, 1.0, 0.0, "ms", "Ataque")
        flt(P(o + "d"), opb + ["decay"], 1, 20000, 800.0, 0.0, "ms", "Caída")
        pct(P(o + "s"), opb + ["sustain"], 0.4, "Sostenido")
        flt(P(o + "r"), opb + ["release"], 1, 20000, 300.0, 0.0, "ms", "Relajación")
    # Oscilador (Analog)
    ab = base + ["osc"]
    choice(P("osc_wave"), ab + ["wave"], ["Saw", "Square", "Triangle", "Sine", "Noise", "PD Saw", "PD Pulse", "PD Reso"], 0, "Forma de onda")
    add(P("pwm"), ab + ["pulse_width"], "float", 0.05, 0.95, 0.001, 0.5, unit="0.05..0.95",
        desc="Ancho de pulso (Square) o cantidad de distorsión de fase (PD)")
    integer(P("unison"), ab + ["unison"], 1, 7, 1, "voces", "Osciladores apilados")
    flt(P("detune"), ab + ["detune"], 0, 100, 15.0, 0.0, "ct", "Desafinación del unison")
    pct(P("spread"), ab + ["spread"], 0.5, "Reparto estéreo del unison")
    flt(P("sync"), ab + ["sync"], 0, 36, 0.0, 0.01, "st", "Hard sync: esclavo N semitonos por encima; 0 = off")
    # Filtro
    lb = base + ["filter"]
    choice(P("flt_type"), lb + ["type"], ["LP24", "LP12", "HP", "BP", "Notch", "Vowel"], 0, "Tipo de filtro")
    flt(P("flt_cutoff"), lb + ["cutoff"], 20, 20000, 8000.0, 0.0, "Hz", "Frecuencia de corte (en Vowel elige la vocal)")
    pct(P("flt_res"), lb + ["resonance"], 0.15, "Resonancia")
    add(P("flt_env"), lb + ["env_amount"], "float", -1.0, 1.0, 0.001, 0.0, unit="-1..1", desc="Envolvente de filtro (±7 octavas)")
    pct(P("flt_key"), lb + ["key_track"], 0.5, "Seguimiento de teclado (1 = sigue la nota)")
    pct(P("flt_vel"), lb + ["velocity"], 0.0, "Velocidad -> corte (hasta +4 octavas)")
    flt(P("flt_attack"), lb + ["attack"], 0.5, 10000, 5.0, 0.0, "ms", "Ataque de la envolvente de filtro")
    flt(P("flt_decay"), lb + ["decay"], 1, 20000, 600.0, 0.0, "ms", "Caída de la envolvente de filtro")
    pct(P("flt_sustain"), lb + ["sustain"], 0.0, "Sostenido de la envolvente de filtro")
    flt(P("flt_release"), lb + ["release"], 1, 20000, 400.0, 0.0, "ms", "Relajación de la envolvente de filtro")
    # Amplitud
    mpb = base + ["amp"]
    flt(P("amp_attack"), mpb + ["attack"], 0.5, 10000, 2.0, 0.0, "ms", "Ataque")
    flt(P("amp_decay"), mpb + ["decay"], 1, 20000, 800.0, 0.0, "ms", "Caída")
    pct(P("amp_sustain"), mpb + ["sustain"], 0.6, "Sostenido")
    flt(P("amp_release"), mpb + ["release"], 1, 20000, 350.0, 0.0, "ms", "Relajación")
    pct(P("amp_vel"), mpb + ["velocity"], 1.0, "Velocidad -> nivel (1 = 30 dB de pp a ff; 0 = sin dinámica)")
    # LFO
    fob = base + ["lfo"]
    choice(P("lfo_wave"), fob + ["wave"], ["Sine", "Triangle", "Saw", "Square", "S&H"], 0, "Forma del LFO")
    flt(P("lfo_rate"), fob + ["rate"], 0.05, 20, 5.0, 0.0, "Hz", "Velocidad")
    pct(P("lfo_depth"), fob + ["depth"], 0.0, "Profundidad (escala según destino)")
    choice(P("lfo_dest"), fob + ["destination"], ["Pitch", "Cutoff", "PWM", "Pan", "Amp"], 0, "Destino")
    flt(P("lfo_delay"), fob + ["delay"], 0, 5000, 0.0, 0.0, "ms", "Retardo de entrada")
    pct(P("lfo_wheel"), fob + ["wheel"], 0.0, "Rueda de modulación -> profundidad")

# ---- Modulación ----
pct("macro_1", ["modulation", "macro_1"], 0.0, "Macro 1 (solo fuente de la matriz)")
pct("macro_2", ["modulation", "macro_2"], 0.0, "Macro 2 (solo fuente de la matriz)")
MOD_SOURCES = ["Off", "Velocity", "Key", "LFO", "Filter Env", "Macro 1", "Macro 2", "Mod Wheel"]
MOD_DESTS = ["Cutoff", "Pitch", "Level", "Pan", "PWM", "Timbre", "Sync"]
for s in range(4):
    mb = ["modulation", "matrix", s]
    choice("mod_%d_src" % (s + 1), mb + ["source"], MOD_SOURCES, 0, "Fuente")
    choice("mod_%d_dst" % (s + 1), mb + ["destination"], MOD_DESTS, 0, "Destino")
    add("mod_%d_amt" % (s + 1), mb + ["amount"], "float", -1.0, 1.0, 0.001, 0.0, unit="-1..1",
        desc="Cantidad (±1 = Cutoff ±4 oct · Pitch ±12 st · Level ±24 dB · Pan ±1 · PWM ±0,45)")

# ---- Efectos ----
pct("fx_drive", ["fx", "drive"], 0.0, "Saturación del master (0 = apagado)")
boolean("fx_leslie_on", ["fx", "leslie", "on"], False, "Altavoz giratorio")
choice("fx_leslie_speed", ["fx", "leslie", "speed"], ["Slow", "Fast", "Wheel"], 2, "Velocidad (Wheel = rueda)")
pct("fx_leslie_drive", ["fx", "leslie", "drive"], 0.2, "Previo de válvulas")
pct("fx_leslie_mix", ["fx", "leslie", "mix"], 1.0, "Mezcla")
boolean("fx_chorus_on", ["fx", "chorus", "on"], False, "Chorus / Phaser / Flanger")
choice("fx_chorus_mode", ["fx", "chorus", "mode"], ["Chorus I", "Chorus II", "Chorus I+II", "Phaser", "Flanger"], 0, "Modo")
pct("fx_chorus_mix", ["fx", "chorus", "mix"], 0.5, "Mezcla")
flt("fx_mod_rate", ["fx", "chorus", "rate"], 0.05, 8, 0.4, 0.0, "Hz", "Velocidad (solo Phaser y Flanger)")
add("fx_mod_fdbk", ["fx", "chorus", "feedback"], "float", 0.0, 0.9, 0.001, 0.5, unit="0..0.9", desc="Realimentación (solo Phaser y Flanger)")
boolean("fx_delay_on", ["fx", "delay", "on"], False, "Eco")
flt("fx_delay_time", ["fx", "delay", "time"], 10, 2000, 375.0, 0.0, "ms", "Tiempo")
add("fx_delay_feedback", ["fx", "delay", "feedback"], "float", 0.0, 0.95, 0.001, 0.35, unit="0..0.95", desc="Realimentación")
pct("fx_delay_mix", ["fx", "delay", "mix"], 0.25, "Mezcla (aditiva)")
boolean("fx_reverb_on", ["fx", "reverb", "on"], False, "Reverberación")
pct("fx_reverb_size", ["fx", "reverb", "size"], 0.5, "Tamaño")
flt("fx_reverb_decay", ["fx", "reverb", "decay"], 0.3, 10, 2.0, 0.0, "s", "RT60")
pct("fx_reverb_tone", ["fx", "reverb", "tone"], 0.6, "Oscura (1,5 kHz) <-> brillante (16 kHz)")
pct("fx_reverb_mix", ["fx", "reverb", "mix"], 0.2, "Mezcla (aditiva)")
flt("fx_eq_low", ["fx", "eq", "low"], -12, 12, 0.0, 0.1, "dB", "Estantería 120 Hz")
flt("fx_eq_mid", ["fx", "eq", "mid"], -12, 12, 0.0, 0.1, "dB", "Campana 1 kHz")
flt("fx_eq_high", ["fx", "eq", "high"], -12, 12, 0.0, 0.1, "dB", "Estantería 8 kHz")

BY_ID = {p.id: p for p in PARAMS}
BY_PATH = {p.path: p for p in PARAMS}
assert len(PARAMS) == 474, len(PARAMS)


# =====================================================================================
#  Números: float32 como el plugin, y texto con el mismo formato que JUCE
# =====================================================================================
def f32(x):
    return struct.unpack("<f", struct.pack("<f", float(x)))[0]


def juce_number(v):
    """Formato de juce::var(double) -> String: entero con '.0', si no %.16g del float32."""
    v = f32(v)
    if v == 0:
        return "0.0"
    if v == math.floor(v) and abs(v) < 1e15:
        return "%d.0" % int(v)
    return "%.16g" % v


def short_number(v):
    """El texto más corto que vuelve al mismo float32 (para el JSON legible)."""
    v = f32(v)
    if v == math.floor(v) and abs(v) < 1e15:
        return int(v) if v != 0 else 0
    for p in range(1, 18):
        s = "%.*g" % (p, v)
        if f32(float(s)) == v:
            return float(s)
    return v


def snap(p, v):
    """Igual que NormalisableRange: limita al rango y redondea al paso (en float32)."""
    v = f32(min(max(v, p.min), p.max))
    if p.step > 0:
        # start + interval * floor((v - start) / interval + 0.5), cada operación en float como en C++
        lo, st = f32(p.min), f32(p.step)
        k = math.floor(f32(f32(f32(v - lo) / st) + f32(0.5)))
        s = f32(lo + f32(st * f32(k)))
        s = f32(min(max(s, p.min), p.max))
        # Si ya está en el paso (salvo el último bit), se conserva tal cual.
        if abs(s - v) > max(1e-6, abs(v) * 1e-6):
            v = s
    return v


# =====================================================================================
#  Conversión de valores JSON <-> valor guardado
# =====================================================================================
class PresetError(Exception):
    pass


def norm_choice(s):
    return re.sub(r"\s+", "", str(s)).lower()


def json_to_stored(p, value, where, clamp=False, warnings=None):
    """Valor del JSON -> float guardado en el XML (con validación)."""
    if p.kind == "bool":
        if isinstance(value, bool):
            return 1.0 if value else 0.0
        if value in (0, 1):
            return float(value)
        raise PresetError("%s: se esperaba true/false, no %r" % (where, value))
    if p.kind == "choice":
        if isinstance(value, bool):
            raise PresetError("%s: se esperaba una de %s" % (where, p.choices))
        if isinstance(value, (int, float)) and float(value).is_integer():
            idx = int(value)
            if 0 <= idx < len(p.choices):
                return float(idx)
            raise PresetError("%s: índice %d fuera de 0..%d %s" % (where, idx, len(p.choices) - 1, p.choices))
        if isinstance(value, str):
            for idx, c in enumerate(p.choices):
                if norm_choice(c) == norm_choice(value):
                    return float(idx)
        raise PresetError("%s: %r no es una opción válida. Opciones: %s" % (where, value, " | ".join(p.choices)))
    # float / int
    if isinstance(value, bool) or not isinstance(value, (int, float)) or not math.isfinite(value):
        raise PresetError("%s: se esperaba un número, no %r" % (where, value))
    if value < p.min or value > p.max:
        msg = "%s: %s fuera de rango [%s, %s] %s" % (where, value, short_number(p.min), short_number(p.max), p.unit)
        if not clamp:
            raise PresetError(msg + " (usa --clamp para recortarlo)")
        if warnings is not None:
            warnings.append(msg + " -> recortado")
    if p.kind == "int":
        r = round(value)
        if r != value and warnings is not None:
            warnings.append("%s: %s redondeado a %d" % (where, value, r))
        return float(min(max(r, p.min), p.max))
    return snap(p, value)


def human_number(v):
    """5 cifras significativas: quita el ruido de los rangos con curva (44.999996 -> 45)."""
    x = float("%.5g" % f32(v))
    return int(x) if x == math.floor(x) and abs(x) < 1e15 else x


def stored_to_json(p, v, human=False):
    if p.kind == "bool":
        return v >= 0.5
    if p.kind == "choice":
        idx = int(round(v))
        return p.choices[idx] if 0 <= idx < len(p.choices) else idx
    if p.kind == "int":
        return int(round(v))
    return human_number(v) if human else short_number(v)


def is_default(p, v):
    return f32(v) == f32(p.default_stored())


# =====================================================================================
#  .zpreset (XML)
# =====================================================================================
_XML_LEGAL = set(" .,;:-()_+=?!$#@[]/|*%~{}'\\")


def xml_attr(s):
    """Como escapeIllegalXmlChars de JUCE: ASCII legible tal cual, el resto como entidad."""
    out = []
    for ch in str(s):
        if (ch.isascii() and ch.isalnum()) or ch in _XML_LEGAL:
            out.append(ch)
        else:
            out.append({"&": "&amp;", '"': "&quot;", ">": "&gt;", "<": "&lt;"}.get(ch, "&#%d;" % ord(ch)))
    return "".join(out)


def xml_open_tag(tag, attrs, indent=0, wrap=60):
    """Etiqueta de apertura con el mismo corte de línea que XmlElement::writeTo (lineWrapLength 60)."""
    text, line_len = "<" + tag, 0
    for k, v in attrs:
        if line_len > wrap:
            text += "\r\n" + " " * (indent + len(tag) + 1)
            line_len = 0
        piece = ' %s="%s"' % (k, xml_attr(v))
        text += piece
        line_len += len(piece.encode("utf-8"))
    return text + ">"


def write_zpreset(path, name, category, values):
    """values: {id: float}. Escribe los 474 parámetros, como el plugin al guardar."""
    lines = ['<?xml version="1.0" encoding="UTF-8"?>', ""]
    attrs = [("formatVersion", FORMAT_VERSION), ("product", PRODUCT), ("name", name)]
    if category:
        attrs.append(("category", category))
    lines.append(xml_open_tag(ROOT_TAG, attrs))
    lines.append("  <%s>" % STATE_TAG)
    for pid in sorted(BY_ID):
        v = values.get(pid, BY_ID[pid].default_stored())
        lines.append('    <PARAM id="%s" value="%s"/>' % (pid, juce_number(v)))
    lines.append("  </%s>" % STATE_TAG)
    lines.append("</%s>" % ROOT_TAG)
    data = ("\r\n".join(lines) + "\r\n").encode("utf-8")
    with open(path, "wb") as fh:
        fh.write(data)


def read_zpreset(path):
    """Devuelve (name, category, {id: float}, avisos). Rellena con el valor por defecto lo que falte."""
    try:
        root = ET.parse(path).getroot()
    except ET.ParseError as e:
        raise PresetError("%s: XML no válido (%s)" % (path, e))
    if root.tag != ROOT_TAG:
        raise PresetError("%s: la raíz es <%s>, se esperaba <%s>" % (path, root.tag, ROOT_TAG))
    version = int(root.get("formatVersion", "0") or 0)
    if version <= 0 or version > FORMAT_VERSION:
        raise PresetError("%s: formatVersion=%s no soportado (este conversor conoce el %d)" % (path, version, FORMAT_VERSION))
    state = root.find(STATE_TAG)
    if state is None:
        raise PresetError("%s: falta <%s>" % (path, STATE_TAG))
    notes, values = [], {}
    for el in state.findall("PARAM"):
        pid, val = el.get("id"), el.get("value")
        if pid not in BY_ID:
            notes.append("parámetro desconocido ignorado: %s" % pid)
            continue
        values[pid] = float(val)
    missing = [pid for pid in BY_ID if pid not in values]
    if missing:
        notes.append("%d parámetros ausentes (preset anterior): se usan sus valores por defecto: %s"
                     % (len(missing), ", ".join(sorted(missing))))
    for pid in missing:
        values[pid] = BY_ID[pid].default_stored()
    name = root.get("name") or os.path.splitext(os.path.basename(path))[0]
    return name, root.get("category", ""), values, notes


# =====================================================================================
#  JSON legible (anidado)
# =====================================================================================
def set_path(d, path, value):
    cur = d
    for k, nxt in zip(path[:-1], path[1:]):
        if isinstance(k, int):
            while len(cur) <= k:
                cur.append({} if not isinstance(nxt, int) else [])
            if isinstance(nxt, int) and not isinstance(cur[k], list):
                cur[k] = []
            cur = cur[k]
        else:
            if k not in cur:
                cur[k] = [] if isinstance(nxt, int) else {}
            cur = cur[k]
    last = path[-1]
    if isinstance(last, int):
        while len(cur) <= last:
            cur.append(None)
        cur[last] = value
    else:
        cur[last] = value


def partial_engine(values, i):
    return ENGINES[int(round(values["p%d_mode" % (i + 1)]))]


def relevant(p, values):
    """¿Influye este parámetro en el sonido? (para --clean, según el código del plugin)."""
    path = p.path
    if path[0] == "partials":
        i = path[1]
        n = i + 1
        if values["p%d_active" % n] < 0.5:
            return False
        eng = partial_engine(values, i)
        sec = path[2] if len(path) > 3 else None
        if sec in ENGINE_SECTION.values() and sec != ENGINE_SECTION[eng]:
            return False
        if sec == "amp" and path[3] in ("decay", "sustain") and eng in ("Piano", "E.Piano", "String", "Modal"):
            return False   # la caída la da el modelo físico
        if sec == "osc" and path[3] == "sync" and int(values["p%d_osc_wave" % n]) == 4:
            return False   # sin sync con Noise
        if sec == "osc" and path[3] in ("detune", "spread") and int(round(values["p%d_unison" % n])) == 1:
            return False   # con una sola voz no hay desafinación ni reparto
        if sec == "osc" and path[3] == "pulse_width" and int(values["p%d_osc_wave" % n]) not in (1, 5, 6, 7):
            return False   # solo Square y las ondas PD
        if sec == "piano" and path[3] == "reverse_length" and values["p%d_pn_rev_mix" % n] == 0:
            return False
        if sec == "epiano" and path[3] == "tremolo_rate" and values["p%d_ep_trem_depth" % n] == 0:
            return False
        if sec == "modal" and path[3] == "motor_rate" and values["p%d_md_mot_depth" % n] == 0:
            return False
        if sec == "organ" and path[3] == "percussion_fast" and values["p%d_og_perc" % n] == 0:
            return False
        if sec == "lfo" and path[3] != "depth":
            uses_lfo = values["p%d_lfo_depth" % n] > 0 or values["p%d_lfo_wheel" % n] > 0 or any(
                int(values["mod_%d_src" % (s + 1)]) == 3 and values["mod_%d_amt" % (s + 1)] != 0 for s in range(4))
            if not uses_lfo:
                return False
        return True
    if path[0] == "fx" and len(path) == 3 and path[2] != "on":
        fx = path[1]
        if fx in ("leslie", "chorus", "delay", "reverb") and values["fx_%s_on" % fx] < 0.5:
            return False
        if fx == "chorus" and path[2] in ("rate", "feedback") and int(values["fx_chorus_mode"]) < 3:
            return False
    if p.id == "glide_mode" and values["glide_time"] == 0:
        return False
    if path[:2] == ("modulation", "matrix"):
        s = path[2] + 1
        if int(values["mod_%d_src" % s]) == 0 or values["mod_%d_amt" % s] == 0:
            return False
    return True


def values_to_json(name, category, values, mode="exact"):
    """mode: 'exact' (todo lo distinto del valor por defecto), 'clean' (solo lo que suena), 'full' (todo)."""
    out = {"name": name, "category": category or ""}
    partials, matrix = {}, {}
    for p in PARAMS:   # orden lógico de la tabla
        v = values[p.id]
        if mode == "full":
            keep = True
        elif mode == "clean":
            differs = stored_to_json(p, v, True) != stored_to_json(p, p.default_stored(), True)
            always = p.path[-1] in ("engine", "on", "source", "destination", "amount") or "drawbars" in p.path
            keep = relevant(p, values) and (differs or always)
        else:
            keep = not is_default(p, v)
        if p.path[0] == "partials":
            i = p.path[1]
            if mode == "clean" and values["p%d_active" % (i + 1)] < 0.5:
                continue
            d = partials.setdefault(i, {})
            if keep:
                d[p.path[2:]] = stored_to_json(p, v, mode == "clean")
            continue
        if p.path[:2] == ("modulation", "matrix"):
            d = matrix.setdefault(p.path[2], {})
            if keep:
                d[p.path[3]] = stored_to_json(p, v, mode == "clean")
            continue
        if keep:
            set_path(out, p.path, stored_to_json(p, v, mode == "clean"))

    # Parciales: lista hasta el último con contenido; "active" y "engine" siempre explícitos.
    plist = []
    for i in range(4):
        d = partials.get(i)
        if d is None:
            continue
        has = bool(d) or values["p%d_active" % (i + 1)] >= 0.5
        if mode == "full":
            has = True
        if not has:
            continue
        while len(plist) < i:
            plist.append({"active": False})
        entry = {"active": values["p%d_active" % (i + 1)] >= 0.5, "engine": partial_engine(values, i)}
        for sub, val in d.items():
            if sub in (("active",), ("engine",)):
                continue
            set_path(entry, list(sub), val)
        plist.append(entry)
    if plist:
        out["partials"] = plist

    slots = []
    for s in range(4):
        d = matrix.get(s, {})
        if mode == "clean":
            if d.get("source", "Off") != "Off" and "amount" in d:
                slots.append(d)
            continue
        slots.append(d)
    while slots and not slots[-1] and mode != "full":
        slots.pop()
    if slots:
        out.setdefault("modulation", {})["matrix"] = slots

    # Los arrays de drawbars/operadores pueden quedar con huecos (None): se rellenan con el defecto.
    _fill_array_gaps(out, values)
    # Orden de las claves de primer nivel
    order = ["name", "category", "description", "global", "partials", "modulation", "fx"]
    return {k: out[k] for k in order if k in out}


def _fill_array_gaps(out, values):
    for i, part in enumerate(out.get("partials", [])):
        org = part.get("organ", {})
        if "drawbars" in org:
            db = org["drawbars"]
            n = i + 1
            org["drawbars"] = [int(round(values["p%d_og_db%d" % (n, d + 1)])) for d in range(9)]
        fm = part.get("fm", {})
        if "operators" in fm:
            fm["operators"] = [o if isinstance(o, dict) else {} for o in fm["operators"]]


KNOWN_TOP = {"name", "category", "description", "notes", "global", "partials", "modulation", "fx", "raw", "$schema"}


def json_to_values(doc, clamp=False):
    """JSON legible -> ({id: float}, name, category, avisos). Lanza PresetError si algo no cuadra."""
    if not isinstance(doc, dict):
        raise PresetError("el JSON debe ser un objeto")
    warnings = []
    unknown = set(doc) - KNOWN_TOP
    if unknown:
        raise PresetError("claves desconocidas en el primer nivel: %s (válidas: %s)" % (sorted(unknown), sorted(KNOWN_TOP)))
    name = doc.get("name")
    if not isinstance(name, str) or not name.strip():
        raise PresetError("falta 'name' (texto)")
    category = doc.get("category", "") or ""
    if not isinstance(category, str):
        raise PresetError("'category' debe ser texto")

    values = {p.id: p.default_stored() for p in PARAMS}

    def walk(node, path):
        if isinstance(node, dict):
            for k, v in node.items():
                walk(v, path + (k,))
        elif isinstance(node, list) and not _is_leaf_path(path):
            for idx, v in enumerate(node):
                walk(v, path + (idx,))
        else:
            apply_leaf(path, node)

    def apply_leaf(path, value):
        where = "".join("[%d]" % x if isinstance(x, int) else ("." + x if i else x) for i, x in enumerate(path))
        p = BY_PATH.get(path)
        if p is None:
            raise PresetError("clave desconocida: %s%s" % (where, _suggest(path)))
        values[p.id] = json_to_stored(p, value, where, clamp, warnings)

    for key in ("global", "modulation", "fx"):
        if key in doc:
            if not isinstance(doc[key], dict):
                raise PresetError("'%s' debe ser un objeto" % key)
            if key == "modulation":
                mod = dict(doc[key])
                matrix = mod.pop("matrix", None)
                walk(mod, ("modulation",))
                if matrix is not None:
                    if not isinstance(matrix, list) or len(matrix) > 4:
                        raise PresetError("modulation.matrix debe ser una lista de hasta 4 ranuras")
                    for s, slot in enumerate(matrix):
                        if not isinstance(slot, dict):
                            raise PresetError("modulation.matrix[%d] debe ser un objeto" % s)
                        walk(slot, ("modulation", "matrix", s))
            else:
                walk(doc[key], (key,))

    if "partials" in doc:
        parts = doc["partials"]
        if not isinstance(parts, list) or len(parts) > 4:
            raise PresetError("'partials' debe ser una lista de hasta 4 capas")
        for i, part in enumerate(parts):
            if not isinstance(part, dict):
                raise PresetError("partials[%d] debe ser un objeto" % i)
            # Una capa escrita está encendida salvo que diga "active": false.
            values["p%d_active" % (i + 1)] = 1.0
            for k, v in part.items():
                if k == "organ" and isinstance(v, dict) and "drawbars" in v:
                    org = dict(v)
                    dbs = org.pop("drawbars")
                    if not isinstance(dbs, list) or len(dbs) != 9:
                        raise PresetError("partials[%d].organ.drawbars debe ser una lista de 9 valores (16' ... 1')" % i)
                    for d, val in enumerate(dbs):
                        apply_leaf(("partials", i, "organ", "drawbars", d), val)
                    walk(org, ("partials", i, "organ"))
                elif k == "fm" and isinstance(v, dict) and "operators" in v:
                    fm = dict(v)
                    ops = fm.pop("operators")
                    if not isinstance(ops, list) or len(ops) > 4:
                        raise PresetError("partials[%d].fm.operators debe ser una lista de hasta 4 operadores" % i)
                    for o, op in enumerate(ops):
                        if not isinstance(op, dict):
                            raise PresetError("partials[%d].fm.operators[%d] debe ser un objeto" % (i, o))
                        walk(op, ("partials", i, "fm", "operators", o))
                    walk(fm, ("partials", i, "fm"))
                else:
                    walk(v, ("partials", i, k))

    raw = doc.get("raw", {})
    if not isinstance(raw, dict):
        raise PresetError("'raw' debe ser un objeto {id: valor}")
    for pid, v in raw.items():
        p = BY_ID.get(pid)
        if p is None:
            raise PresetError("raw: id desconocido %r" % pid)
        values[pid] = json_to_stored(p, v, "raw." + pid, clamp, warnings)

    warnings += lint(values)
    return values, name.strip(), category.strip(), warnings


def _is_leaf_path(path):
    return False


def _suggest(path):
    parent = path[:-1]
    opts = sorted({str(p.path[len(parent)]) for p in PARAMS if p.path[:len(parent)] == parent and len(p.path) > len(parent)})
    return (" (en este nivel valen: %s)" % ", ".join(opts)) if opts else ""


def lint(values):
    """Avisos de sentido común (no impiden convertir)."""
    w = []
    active = [i for i in range(4) if values["p%d_active" % (i + 1)] >= 0.5]
    if not active:
        w.append("ninguna capa activa: el preset no sonará")
    for i in active:
        n = i + 1
        eng = partial_engine(values, i)
        if eng == "FM":
            alg = int(values["p%d_fm_alg" % n])
            carriers = {0: [0], 2: [0], 3: [0], 1: [0, 2], 4: [0, 1, 2]}[alg]
            if all(values["p%d_fm%d_level" % (n, c + 1)] <= 1e-3 for c in carriers):
                w.append("capa %d (FM): todas las portadoras del algoritmo tienen nivel 0, no sonará" % n)
        if eng == "Analog" and values["p%d_flt_type" % n] == 0 and values["p%d_flt_cutoff" % n] < 60 \
                and values["p%d_flt_env" % n] <= 0:
            w.append("capa %d: LP con corte < 60 Hz y sin envolvente: casi no sonará" % n)
        if values["p%d_level" % n] <= -59.9:
            w.append("capa %d activa con nivel -inf" % n)
        if eng == "Organ" and all(values["p%d_og_db%d" % (n, d + 1)] == 0 for d in range(9)):
            w.append("capa %d (Organ): todos los drawbars a 0" % n)
    return w


# =====================================================================================
#  JSON Schema (para editores y para generar presets con IA)
# =====================================================================================
def param_schema(p):
    desc = p.desc + ((" [" + p.unit + "]") if p.unit else "")
    if p.kind == "bool":
        return {"type": "boolean", "default": bool(p.default), "description": desc}
    if p.kind == "choice":
        return {"description": desc + " · también vale el índice 0..%d" % (len(p.choices) - 1),
                "default": p.choices[int(p.default)],
                "anyOf": [{"enum": p.choices}, {"type": "integer", "minimum": 0, "maximum": len(p.choices) - 1}]}
    s = {"type": "integer" if p.kind == "int" else "number",
         "minimum": short_number(p.min), "maximum": short_number(p.max),
         "default": short_number(p.default), "description": desc}
    if p.step and p.kind == "float" and p.step >= 0.01:
        s["description"] += " · paso %s" % short_number(p.step)
    return s


def build_schema():
    def obj(props, desc=None):
        o = {"type": "object", "additionalProperties": False, "properties": props}
        if desc:
            o["description"] = desc
        return o

    def subtree(prefix):
        """Construye el objeto para todos los parámetros cuyo path empieza por prefix (sin arrays)."""
        props = {}
        for p in PARAMS:
            if p.path[:len(prefix)] != prefix or len(p.path) != len(prefix) + 1:
                continue
            props[p.path[-1]] = param_schema(p)
        return props

    # Parcial (se usa el parcial 1 como molde; los 4 son iguales salvo 'active' por defecto)
    part = {}
    for p in PARAMS:
        if p.path[:2] != ("partials", 0):
            continue
        rest = p.path[2:]
        if len(rest) == 1:
            part[rest[0]] = param_schema(p)
    for sec in ("osc", "filter", "amp", "lfo", "piano", "epiano", "string", "modal"):
        part[sec] = obj(subtree(("partials", 0, sec)))
    org = subtree(("partials", 0, "organ"))
    org["drawbars"] = {"type": "array", "minItems": 9, "maxItems": 9,
                       "description": "Drawbars 16' 5 1/3' 8' 4' 2 2/3' 2' 1 3/5' 1 1/3' 1' (0..8, cada paso -3 dB)",
                       "items": {"type": "integer", "minimum": 0, "maximum": 8}}
    part["organ"] = obj(org, "Solo con engine = Organ")
    fm = subtree(("partials", 0, "fm"))
    fm["operators"] = {"type": "array", "maxItems": 4, "description": "Operadores 1..4",
                       "items": obj(subtree(("partials", 0, "fm", "operators", 0)))}
    part["fm"] = obj(fm, "Solo con engine = FM")
    part["active"]["description"] += ". Si se omite en una capa escrita, vale true"
    part["active"].pop("default", None)

    mod = subtree(("modulation",))
    mod["matrix"] = {"type": "array", "maxItems": 4, "description": "Matriz global de 4 ranuras (se aplica a las 4 capas)",
                     "items": obj(subtree(("modulation", "matrix", 0)))}
    fx = {"drive": param_schema(BY_ID["fx_drive"])}
    for name in ("leslie", "chorus", "delay", "reverb", "eq"):
        fx[name] = obj(subtree(("fx", name)))

    return {
        "$schema": "https://json-schema.org/draft/2020-12/schema",
        "$id": "rk61_preset.schema.json",
        "title": "Rubikeys RK-61 — preset en JSON legible",
        "description": "Todo es opcional salvo 'name': lo que falte toma el valor por defecto del plugin (preset Init). "
                       "Unidades reales: dB, ms, Hz, s, cents; los porcentajes van de 0 a 1.",
        "type": "object", "additionalProperties": False, "required": ["name"],
        "properties": {
            "$schema": {"type": "string"},
            "name": {"type": "string", "description": "Nombre del preset (y del archivo)"},
            "category": {"type": "string", "description": "Categoría del banco de fábrica: " + ", ".join(FACTORY_CATEGORIES)
                         + ". En la carpeta del usuario el plugin la muestra como 'User'"},
            "description": {"type": "string", "description": "Libre; no se guarda en el .zpreset"},
            "notes": {"description": "Libre; no se guarda en el .zpreset"},
            "global": obj(subtree(("global",))),
            "partials": {"type": "array", "maxItems": 4, "description": "Hasta 4 capas (parciales) que suenan a la vez",
                         "items": obj(part)},
            "modulation": obj(mod),
            "fx": obj(fx, "Cadena: Drive > Leslie > Chorus > Delay > Reverb > EQ > Master Gain > limitador"),
            "raw": {"type": "object", "description": "Sobrescribe parámetros por su id del plugin (p. ej. p1_flt_cutoff)",
                    "additionalProperties": {"type": ["number", "boolean", "string"]}},
        },
    }


# =====================================================================================
#  Tabla para el plugin (C++): Source/Presets/RecipeTable.h
# =====================================================================================
def build_cpp_table():
    """Cabecera C++ con la tabla de parámetros, para que el plugin exporte recetas con el mismo formato."""
    def cstr(t):
        return '"' + str(t).replace("\\", "\\\\").replace('"', '\\"') + '"'

    choice_sets = {}
    for p in PARAMS:
        if p.kind == "choice":
            key = tuple(p.choices)
            if key not in choice_sets:
                choice_sets[key] = "choices%d" % len(choice_sets)
    out = ["// GENERADO por RubiConversor/rk61_preset.py (orden: cpp-table). No editar a mano:",
           "// si cambian los parámetros, se cambia la tabla de rk61_preset.py y se vuelve a generar.",
           "#pragma once",
           "",
           "namespace rk61::recipe",
           "{",
           "enum class Kind { Float, Int, Bool, Choice };",
           "",
           "struct ParamInfo",
           "{",
           "    const char* id;             // id del parámetro en el APVTS",
           "    const char* path;           // ruta en el JSON legible, separada por '/' (los números son posiciones de lista)",
           "    Kind kind;",
           "    float defaultValue;         // valor por defecto guardado (float32, como el plugin)",
           "    int numChoices;",
           "    const char* const* choices; // nombres de las opciones (Kind::Choice)",
           "};",
           ""]
    for key, name in choice_sets.items():
        out.append("inline constexpr const char* %s[] = { %s };" % (name, ", ".join(cstr(c) for c in key)))
    out.append("")
    out.append("// En el orden lógico del JSON (el mismo que rk61_preset.py).")
    out.append("inline constexpr ParamInfo params[] =")
    out.append("{")
    kinds = {"float": "Kind::Float", "int": "Kind::Int", "bool": "Kind::Bool", "choice": "Kind::Choice"}
    for p in PARAMS:
        path = "/".join(str(x) for x in p.path)
        d = f32(p.default_stored())
        dv = "%.9g" % d              # 9 cifras: vuelve exactamente al mismo float32
        if "." not in dv and "e" not in dv:
            dv += ".0"
        if p.kind == "choice":
            ch = "%d, %s" % (len(p.choices), choice_sets[tuple(p.choices)])
        else:
            ch = "0, nullptr"
        out.append("    { %s, %s, %s, %sf, %s }," % (cstr(p.id), cstr(path), kinds[p.kind], dv, ch))
    out.append("};")
    out.append("")
    out.append("inline constexpr int numParams = %d;" % len(PARAMS))
    out.append("inline constexpr int formatVersion = %d;   // presetFormatVersion que describe esta tabla" % FORMAT_VERSION)
    out.append("}")
    return "\n".join(out) + "\n"


# =====================================================================================
#  Línea de órdenes
# =====================================================================================
ILLEGAL = '"#@,;:<>*^|?\\/'


def legal_filename(name):
    s = "".join(c for c in name.strip() if c not in ILLEGAL and ord(c) >= 32)
    return s[:128].strip() or "Sin nombre"


def expand(inputs, ext):
    out = []
    for i in inputs:
        if os.path.isdir(i):
            for root, _, files in os.walk(i):
                out += [os.path.join(root, f) for f in sorted(files) if f.lower().endswith(ext)]
        else:
            out.append(i)
    return out


def out_path(args, src, filename, multi):
    if args.output and not multi and not os.path.isdir(args.output):
        return args.output
    folder = args.output if args.output else os.path.dirname(os.path.abspath(src))
    if args.output and not os.path.isdir(folder):
        os.makedirs(folder, exist_ok=True)
    return os.path.join(folder, filename)


def cmd_to_preset(args):
    files = expand(args.inputs, ".json")
    multi = len(files) > 1
    ok = True
    for f in files:
        try:
            with open(f, encoding="utf-8-sig") as fh:
                doc = json.load(fh)
            values, name, category, warns = json_to_values(doc, clamp=args.clamp)
            if args.category:
                category = args.category
            dst = out_path(args, f, legal_filename(name) + ".zpreset", multi)
            write_zpreset(dst, name, category, values)
            print("OK  %s -> %s" % (f, dst))
            for w in warns:
                print("    aviso: " + w)
        except (PresetError, json.JSONDecodeError, OSError) as e:
            ok = False
            print("ERROR  %s: %s" % (f, e), file=sys.stderr)
    return 0 if ok else 1


def cmd_to_json(args):
    files = expand(args.inputs, ".zpreset")
    multi = len(files) > 1
    mode = "full" if args.full else ("clean" if args.clean else "exact")
    ok = True
    for f in files:
        try:
            name, category, values, notes = read_zpreset(f)
            doc = values_to_json(name, category, values, mode)
            dst = out_path(args, f, os.path.splitext(os.path.basename(f))[0] + ".json", multi)
            with open(dst, "w", encoding="utf-8", newline="\n") as fh:
                json.dump(doc, fh, ensure_ascii=False, indent=2)
                fh.write("\n")
            print("OK  %s -> %s" % (f, dst))
            for n_ in notes:
                print("    nota: " + n_)
        except (PresetError, OSError) as e:
            ok = False
            print("ERROR  %s: %s" % (f, e), file=sys.stderr)
    return 0 if ok else 1


def cmd_validate(args):
    ok = True
    for f in args.inputs:
        try:
            if f.lower().endswith(".zpreset"):
                _, _, values, notes = read_zpreset(f)
                warns = notes + lint(values)
            else:
                with open(f, encoding="utf-8-sig") as fh:
                    _, _, _, warns = json_to_values(json.load(fh), clamp=False)
            print("OK  " + f)
            for w in warns:
                print("    aviso: " + w)
        except (PresetError, json.JSONDecodeError, OSError) as e:
            ok = False
            print("ERROR  %s: %s" % (f, e), file=sys.stderr)
    return 0 if ok else 1


def cmd_init(args):
    values = {p.id: p.default_stored() for p in PARAMS}
    doc = values_to_json(args.name, args.category, values, "full")
    text = json.dumps(doc, ensure_ascii=False, indent=2) + "\n"
    if args.output:
        with open(args.output, "w", encoding="utf-8", newline="\n") as fh:
            fh.write(text)
        print("OK  -> " + args.output)
    else:
        sys.stdout.write(text)
    return 0


def cmd_schema(args):
    text = json.dumps(build_schema(), ensure_ascii=False, indent=2) + "\n"
    if args.output:
        with open(args.output, "w", encoding="utf-8", newline="\n") as fh:
            fh.write(text)
        print("OK  -> " + args.output)
    else:
        sys.stdout.write(text)
    return 0


def cmd_cpp_table(args):
    text = build_cpp_table()
    if args.output:
        with open(args.output, "w", encoding="utf-8", newline="\n") as fh:
            fh.write(text)
        print("OK  -> " + args.output)
    else:
        sys.stdout.write(text)
    return 0


def cmd_params(args):
    rows = ["id\truta JSON\ttipo\trango\tpor defecto\tunidad\tdescripción"]
    for p in PARAMS:
        if p.path[0] == "partials" and p.path[1] != 0 and not args.all:
            continue
        path = ".".join("[%d]" % x if isinstance(x, int) else x for x in p.path).replace(".[", "[")
        rng = " | ".join(p.choices) if p.kind == "choice" else ("on/off" if p.kind == "bool" else
                                                                 "%s..%s" % (short_number(p.min), short_number(p.max)))
        rows.append("\t".join([p.id, path, p.kind, rng, str(stored_to_json(p, p.default_stored())), p.unit, p.desc]))
    sys.stdout.write("\n".join(rows) + "\n")
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description="Conversor de presets del Rubikeys RK-61 (.zpreset <-> JSON)")
    sub = ap.add_subparsers(dest="cmd", required=True)

    a = sub.add_parser("to-preset", help="JSON -> .zpreset")
    a.add_argument("inputs", nargs="+", help="archivos .json o carpetas")
    a.add_argument("-o", "--output", help="archivo de salida, o carpeta si hay varios")
    a.add_argument("--category", help="fuerza la categoría")
    a.add_argument("--clamp", action="store_true", help="recorta valores fuera de rango en vez de dar error")
    a.set_defaults(func=cmd_to_preset)

    b = sub.add_parser("to-json", help=".zpreset -> JSON")
    b.add_argument("inputs", nargs="+", help="archivos .zpreset o carpetas")
    b.add_argument("-o", "--output", help="archivo de salida, o carpeta si hay varios")
    g = b.add_mutually_exclusive_group()
    g.add_argument("--clean", action="store_true", help="solo lo que influye en el sonido (para leer o dar a una IA)")
    g.add_argument("--full", action="store_true", help="los 474 parámetros")
    b.set_defaults(func=cmd_to_json)

    c = sub.add_parser("validate", help="comprueba .json o .zpreset sin escribir nada")
    c.add_argument("inputs", nargs="+")
    c.set_defaults(func=cmd_validate)

    d = sub.add_parser("init", help="plantilla JSON con todos los valores por defecto (preset Init)")
    d.add_argument("-o", "--output")
    d.add_argument("--name", default="Init")
    d.add_argument("--category", default="")
    d.set_defaults(func=cmd_init)

    e = sub.add_parser("schema", help="escribe el JSON Schema del formato")
    e.add_argument("-o", "--output")
    e.set_defaults(func=cmd_schema)

    f = sub.add_parser("params", help="tabla de parámetros (TSV)")
    f.add_argument("--all", action="store_true", help="incluye los parciales 2-4")
    f.set_defaults(func=cmd_params)

    h = sub.add_parser("cpp-table", help="escribe la tabla de parámetros para el plugin (Source/Presets/RecipeTable.h)")
    h.add_argument("-o", "--output")
    h.set_defaults(func=cmd_cpp_table)

    args = ap.parse_args(argv)
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())
