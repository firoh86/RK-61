#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Icono del Rubikeys RK-61 (D-092): chasis carmesí, visor cian y teclado, con los colores de ThemeColors.h.

Cada tamaño pequeño (16-48 px) se dibuja píxel a píxel para que se lea en la barra de tareas;
desde 64 px se dibuja en vectorial. Genera en Resources/Icons:
  rk61_icon_256.png  -> ICON_BIG de CMake      rk61_icon_32.png -> ICON_SMALL de CMake
  rk61_icon_48.png / rk61_icon_512.png         RK61.ico -> instalador y accesos directos
Requiere: pip install cairocffi pillow
"""
import math
import sys
import cairocffi as cairo

CRIMSON_TOP = (0xb3 / 255, 0x2a / 255, 0x41 / 255)
CRIMSON_BOT = (0x74 / 255, 0x14 / 255, 0x25 / 255)
GRAPHITE = (0x20 / 255, 0x1d / 255, 0x20 / 255)
SLOT = (0x16 / 255, 0x16 / 255, 0x17 / 255)
CYAN = (0x42 / 255, 0xb7 / 255, 0xff / 255)
LCD = (0x00 / 255, 0x7e / 255, 0xcc / 255)
KEY_WHITE = (0xee / 255, 0xee / 255, 0xf0 / 255)
KEY_SHADE = (0xc4 / 255, 0xc4 / 255, 0xc9 / 255)


def rrect(cr, x, y, w, h, r):
    r = min(r, w / 2, h / 2)
    cr.new_sub_path()
    cr.arc(x + w - r, y + r, r, -math.pi / 2, 0)
    cr.arc(x + w - r, y + h - r, r, 0, math.pi / 2)
    cr.arc(x + r, y + h - r, r, math.pi / 2, math.pi)
    cr.arc(x + r, y + r, r, math.pi, 3 * math.pi / 2)
    cr.close_path()


def snap(v, px):
    """A tamaños pequeños, coordenadas en píxel entero para bordes nítidos."""
    return round(v) if px <= 48 else v


def tile(cr, S, fill="crimson"):
    m = max(1.0, S * 0.06) if S > 16 else 0.5
    x = y = m
    w = h = S - 2 * m
    rrect(cr, x, y, w, h, S * 0.2)
    if fill == "crimson":
        g = cairo.LinearGradient(0, y, 0, y + h)
        g.add_color_stop_rgb(0, *CRIMSON_TOP)
        g.add_color_stop_rgb(1, *CRIMSON_BOT)
    else:
        g = cairo.LinearGradient(0, y, 0, y + h)
        g.add_color_stop_rgb(0, 0.19, 0.18, 0.19)
        g.add_color_stop_rgb(1, 0.10, 0.09, 0.10)
    cr.set_source(g)
    cr.fill_preserve()
    if S >= 32:   # borde fino oscuro + brillo arriba
        cr.set_source_rgba(0, 0, 0, 0.45)
        cr.set_line_width(max(1.0, S / 128))
        cr.stroke()
        rrect(cr, x + S * 0.02, y + S * 0.02, w - S * 0.04, h * 0.45, S * 0.17)
        hl = cairo.LinearGradient(0, y, 0, y + h * 0.45)
        hl.add_color_stop_rgba(0, 1, 1, 1, 0.16)
        hl.add_color_stop_rgba(1, 1, 1, 1, 0.0)
        cr.set_source(hl)
        cr.fill()
    else:
        cr.new_path()
    return x, y, w, h


def keyboard(cr, S, x0, y0, w, h, whites):
    """Teclado: 'whites' teclas blancas con las negras del patrón do-re-mi."""
    px = S
    rrect(cr, x0, y0, w, h, S * 0.05)
    cr.set_source_rgb(*SLOT)
    cr.fill()
    pad = max(1.0, S * 0.025) if S > 24 else 1.0
    gap = max(1.0, S * 0.018) if S > 24 else 1.0
    kx0, ky0, kw, kh = x0 + pad, y0 + pad, w - 2 * pad, h - 2 * pad
    wk = (kw - gap * (whites - 1)) / whites
    for i in range(whites):
        x = kx0 + i * (wk + gap)
        xa, xb = snap(x, px), snap(x + wk, px)
        r = S * 0.03 if S >= 48 else 0
        rrect(cr, xa, ky0, xb - xa, kh, r)
        g = cairo.LinearGradient(0, ky0, 0, ky0 + kh)
        g.add_color_stop_rgb(0, *KEY_WHITE)
        g.add_color_stop_rgb(1, *KEY_SHADE)
        cr.set_source(g)
        cr.fill()
    pattern = [1, 1, 0, 1, 1, 1, 0]          # negra tras do, re, fa, sol, la
    bw = wk * 0.66
    bh = kh * 0.6
    for i in range(whites - 1):
        if not pattern[i % 7]:
            continue
        cxk = kx0 + (i + 1) * (wk + gap) - gap / 2
        xa, xb = snap(cxk - bw / 2, px), snap(cxk + bw / 2, px)
        rrect(cr, xa, ky0, max(1, xb - xa), snap(bh, px), S * 0.02 if S >= 48 else 0)
        cr.set_source_rgb(*SLOT)
        cr.fill()


def lcd(cr, S, x, y, w, h, text=None):
    rrect(cr, x, y, w, h, S * 0.04)
    g = cairo.LinearGradient(0, y, 0, y + h)
    g.add_color_stop_rgb(0, *CYAN)
    g.add_color_stop_rgb(1, *LCD)
    cr.set_source(g)
    cr.fill()
    if text and S >= 64:
        cr.select_font_face("DejaVu Sans", cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD)
        cr.set_font_size(h * 0.66)
        xb, yb, tw, th, _, _ = cr.text_extents(text)
        cr.move_to(x + (w - tw) / 2 - xb, y + (h - th) / 2 - yb)
        cr.set_source_rgb(0.96, 0.96, 0.97)
        cr.show_text(text)


# --------------------------------------------------------------------- diseños
# Tamaños pequeños dibujados píxel a píxel (nítidos en la barra de tareas y el escritorio).
#   m: margen del chasis · r: radio · lcd: (y0, alto, margen lateral) · keys: (y0, alto, n.º teclas, ancho)
#   border: marco oscuro a los lados del teclado · bw/bh: tecla negra (ancho impar, centrada en el hueco)
PIXEL_LAYOUT = {
    16: dict(m=0, r=3, lcd=(3, 3, 3), keys=(8, 6, 3, 4), border=False, bw=3, bh=3),
    20: dict(m=1, r=4, lcd=(4, 3, 4), keys=(10, 7, 3, 4), border=True, bw=3, bh=4),
    24: dict(m=1, r=4, lcd=(4, 4, 5), keys=(11, 9, 4, 4), border=True, bw=3, bh=5),
    32: dict(m=2, r=6, lcd=(6, 6, 7), keys=(15, 12, 5, 4), border=True, bw=3, bh=7),
    40: dict(m=2, r=8, lcd=(7, 8, 8), keys=(19, 15, 6, 4), border=True, bw=3, bh=9),
    48: dict(m=3, r=9, lcd=(9, 9, 9), keys=(23, 17, 7, 4), border=True, bw=3, bh=10),
}


def design_a_pixel(cr, S):
    L = PIXEL_LAYOUT[S]
    m = L["m"]
    rrect(cr, m, m, S - 2 * m, S - 2 * m, L["r"])
    g = cairo.LinearGradient(0, m, 0, S - m)
    g.add_color_stop_rgb(0, *CRIMSON_TOP)
    g.add_color_stop_rgb(1, *CRIMSON_BOT)
    cr.set_source(g)
    cr.fill()
    cr.set_antialias(cairo.ANTIALIAS_NONE)

    ly, lh, lm = L["lcd"]
    cr.rectangle(lm, ly, S - 2 * lm, lh)
    cr.set_source_rgb(*CYAN)
    cr.fill()
    cr.rectangle(lm, ly + lh - 1, S - 2 * lm, 1)
    cr.set_source_rgb(*LCD)
    cr.fill()

    ky, kh, n, k = L["keys"]
    width = n * k + (n - 1)
    kx0 = (S - width) // 2
    b = 1 if L["border"] else 0
    cr.rectangle(kx0 - b, ky - 1, width + 2 * b, kh + 2)       # panel oscuro
    cr.set_source_rgb(*SLOT)
    cr.fill()
    for i in range(n):
        x = kx0 + i * (k + 1)
        cr.rectangle(x, ky, k, kh)
        cr.set_source_rgb(*KEY_WHITE)
        cr.fill()
        cr.rectangle(x, ky + kh - 1, k, 1)
        cr.set_source_rgb(*KEY_SHADE)
        cr.fill()
    pattern = [1, 1, 0, 1, 1, 1, 0]
    for i in range(n - 1):
        if pattern[i % 7]:
            gap = kx0 + i * (k + 1) + k
            cr.rectangle(gap - L["bw"] // 2, ky, L["bw"], L["bh"])
            cr.set_source_rgb(*SLOT)
            cr.fill()


def design_a(cr, S):
    """Sintetizador: chasis carmesí, visor cian y teclado."""
    if S in PIXEL_LAYOUT:
        return design_a_pixel(cr, S)
    x, y, w, h = tile(cr, S)
    if S <= 24:
        lcd(cr, S, snap(x + w * 0.16, S), snap(y + h * 0.15, S), snap(w * 0.68, S), max(2, snap(h * 0.2, S)))
        keyboard(cr, S, snap(x + w * 0.1, S), snap(y + h * 0.46, S), snap(w * 0.8, S), snap(h * 0.42, S), 4)
    else:
        lcd(cr, S, x + w * 0.14, y + h * 0.13, w * 0.72, h * 0.22, "RK-61")
        keyboard(cr, S, x + w * 0.09, y + h * 0.45, w * 0.82, h * 0.44, 7 if S >= 48 else 5)


DESIGNS = {"A": design_a}


def render(design, S, path):
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, S, S)
    cr = cairo.Context(surf)
    cr.set_antialias(cairo.ANTIALIAS_BEST)
    DESIGNS[design](cr, S)
    surf.write_to_png(path)


if __name__ == "__main__":
    # Uso: python draw_icon.py [carpeta]   (por defecto Resources/Icons junto a este script: ../../Resources/Icons)
    import os
    from PIL import Image
    here = os.path.dirname(os.path.abspath(__file__))
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.normpath(os.path.join(here, "..", "..", "Resources", "Icons"))
    os.makedirs(out, exist_ok=True)
    tmp = {}
    for S in (16, 20, 24, 32, 40, 48, 64, 96, 128, 256, 512):
        p = os.path.join(out, "rk61_icon_%d.png" % S)
        render("A", S, p)
        tmp[S] = p
    # .ico de Windows con cada tamaño dibujado a mano (BMP de 32 bits; 256 en PNG, como hace Windows)
    frames = [Image.open(tmp[S]).convert("RGBA") for S in (256, 64, 48, 40, 32, 24, 20, 16)]
    frames[0].save(os.path.join(out, "RK61.ico"), format="ICO", sizes=[f.size for f in frames],
                   append_images=frames[1:], bitmap_format="bmp")
    # Solo se guardan en el repo los que usan CMake, el instalador y la web
    for S in (16, 20, 24, 40, 64, 96, 128):
        os.remove(tmp[S])
    print("OK ->", out)
