#!/usr/bin/env python3
# Qualitron by DarthPoti - marca (icono, instalador, portada del README)
# Copyright (C) 2026 DarthPoti - SPDX-License-Identifier: GPL-3.0-or-later
# Uso: python3 marca.py <carpeta de fuentes Oswald/Share Tech Mono> <salida>
import math, sys, os
from PIL import Image, ImageDraw, ImageFont, ImageFilter
F = sys.argv[1].rstrip('/') + '/'
OSW = F + 'TK3_WkUHHAIjg75cFRf3bXL8LICs1xZogUE.ttf'
MONO = F + 'J7aHnp1uDWRBEqV98dVQztYldFc7pA.ttf'
BG, PANEL, RED, BLUE, LIGHT, GREY = '#11161d', '#1a212b', '#cf4655', '#3e8fd6', '#e6ebf0', '#7d8896'
AMBER, GREEN = '#e9a93a', '#35c46f'
out = sys.argv[2]; os.makedirs(out, exist_ok=True)

def hexagon(c, r):
    return [(c + r * math.cos(math.radians(60 * i - 90)), c + r * math.sin(math.radians(60 * i - 90))) for i in range(6)]

def dim(hexc, f=0.32):
    h = hexc.lstrip('#'); r, g, b = (int(h[i:i + 2], 16) for i in (0, 2, 4))
    return (int(r * f), int(g * f), int(b * f), 255)

def icon(S):
    k = 4; N = S * k
    im = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    c = N / 2
    d.polygon(hexagon(c, N * 0.47), fill=PANEL)
    d.polygon(hexagon(c, N * 0.44), outline=BLUE, width=int(N * 0.045))
    # semaforo vertical
    w, h = N * 0.25, N * 0.52
    x0, y0 = c - w / 2, c - h / 2
    d.rounded_rectangle([x0, y0, x0 + w, y0 + h], radius=w * 0.42, fill='#0b0f14', outline=LIGHT, width=int(N * 0.018))
    r = w * 0.31
    cols = [RED, AMBER, GREEN]
    for i, col in enumerate(cols):
        cy = y0 + h * (0.2 + 0.3 * i)
        lit = i == 2
        if lit:
            glow = Image.new('RGBA', (N, N), (0, 0, 0, 0)); g = ImageDraw.Draw(glow)
            g.ellipse([c - r * 1.9, cy - r * 1.9, c + r * 1.9, cy + r * 1.9], fill=GREEN + '88')
            glow = glow.filter(ImageFilter.GaussianBlur(N * 0.03))
            im.alpha_composite(glow); d = ImageDraw.Draw(im)
        d.ellipse([c - r, cy - r, c + r, cy + r], fill=col if lit else dim(col))
    # "Q": cola roja que sale del semaforo abajo a la derecha
    d.line([(x0 + w * 0.78, y0 + h * 0.86), (x0 + w * 1.42, y0 + h * 1.04)], fill=RED, width=int(N * 0.05))
    return im.resize((S, S), Image.LANCZOS)

def wordmark(d, x, y, size, ink=LIGHT):
    f = ImageFont.truetype(OSW, size)
    d.text((x, y), 'QUALI', font=f, fill=ink)
    w = d.textlength('QUALI', font=f)
    d.text((x + w, y), 'TRON', font=f, fill=BLUE)
    return w + d.textlength('TRON', font=f)

ic = icon(1024)
for s in (256, 64):
    ic.resize((s, s), Image.LANCZOS).save(f'{out}/qualitron-icono-{s}.png')
ic.save(f'{out}/qualitron-icono-1024.png')
ic.save(f'{out}/qualitron.ico', sizes=[(16, 16), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])

b = Image.new('RGB', (164, 314), BG); d = ImageDraw.Draw(b)
b.paste(icon(124), (20, 40), icon(124))
wordmark(d, 22, 182, 28)
d.text((24, 226), 'BY DARTHPOTI', font=ImageFont.truetype(MONO, 12), fill=GREY)
d.rectangle([22, 250, 60, 254], fill=RED)
b.save(f'{out}/instalador-bienvenida.bmp')
h = Image.new('RGB', (150, 57), BG); d = ImageDraw.Draw(h)
h.paste(icon(45), (4, 6), icon(45))
wordmark(d, 54, 13, 20)
h.save(f'{out}/instalador-cabecera.bmp')

for name, bg, ink in (('fondo-oscuro', BG, LIGHT), ('fondo-claro', '#ffffff', PANEL)):
    p = Image.new('RGB', (1280, 640), bg); d = ImageDraw.Draw(p)
    p.paste(icon(360), (90, 140), icon(360))
    wordmark(d, 500, 190, 150, ink)
    d.text((506, 380), '// OBS PLUGIN · BY DARTHPOTI', font=ImageFont.truetype(MONO, 30), fill=GREY)
    d.text((506, 430), 'Semáforo de calidades + info del directo', font=ImageFont.truetype(MONO, 26), fill=BLUE)
    p.save(f'{out}/qualitron-portada-{name}-1280x640.png')
print('ok')
