#!/usr/bin/env python3
# Qualitron by DarthPoti - imagenes de la guia (1120x520, se ven a 560x260)
# Copyright (C) 2026 DarthPoti - SPDX-License-Identifier: GPL-3.0-or-later
#
# Uso: python3 gen.py <fuentes> <capturas del panel> <icono 1024> <version> <salida data/guia>
# Las capturas del panel salen de tests/vista_panel.cpp (una carpeta es/ y otra en/).
import sys, os
from PIL import Image, ImageDraw, ImageFont, ImageFilter
FONTS, SHOTS, ICON, VERSION, OUT = sys.argv[1:6]
OSW = os.path.join(FONTS, 'TK3_WkUHHAIjg75cFRf3bXL8LICs1xZogUE.ttf')
MONO = os.path.join(FONTS, 'J7aHnp1uDWRBEqV98dVQztYldFc7pA.ttf')
SANS = '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
SANSB = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
BG, PANEL, RED, BLUE, LIGHT, GREY, GREEN, AMBER = '#11161d', '#1a212b', '#cf4655', '#3e8fd6', '#e6ebf0', '#7d8896', '#35c46f', '#e9a93a'
W, H = 1120, 520

T = {
 'es': dict(tag='Semáforo de calidades de Twitch\n+ información del directo', b=['Gratis', 'Win · Mac · Linux', 'API oficial de Twitch'],
   s2='Paneles › Qualitron', s2b=['Verde: hay calidades', 'Ámbar: comprobando', 'Rojo: solo la original'],
   s3='twitch.tv/activate', s3b='Escribe el código y pulsa «Autorizar»',
   s4=['Título', 'Categoría', 'Etiquetas', 'Idioma', 'Clasificación'], s4b='Guardar en Twitch',
   s5a='Iniciar transmisión', s5b='Twitch publica tu directo', s5c='Semáforo', s5t='en segundos',
   s5k=['Título · Categoría · Etiquetas', 'Título · Categoría · Para niños'], s5kb='YouTube en beta',
   s6a='Reiniciar directo', s6b='o en automático, al segundo',
   s7='¡LISTO!', s7b='Herramientas › CodePoti › Qualitron',
   news='NOVEDADES', n=['Retransmisión mejorada', 'Calidades desde el principio', 'Actívala con un clic']),
 'en': dict(tag="Twitch quality options traffic light\n+ stream information", b=['Free', 'Win · Mac · Linux', 'Official Twitch API'],
   s2='Docks › Qualitron', s2b=['Green: quality options', 'Amber: checking', 'Red: source only'],
   s3='twitch.tv/activate', s3b='Type the code and press “Authorize”',
   s4=['Title', 'Category', 'Tags', 'Language', 'Classification'], s4b='Save to Twitch',
   s5a='Start streaming', s5b='Twitch publishes your stream', s5c='Traffic light', s5t='in seconds',
   s5k=['Title · Category · Tags', 'Title · Category · Made for kids'], s5kb='YouTube in beta',
   s6a='Restart stream', s6b='or automatically, in one second',
   s7='ALL SET!', s7b='Tools › CodePoti › Qualitron',
   news="WHAT'S NEW", n=['Enhanced Broadcasting', 'Qualities from the start', 'Turn it on in one click']),
}

def font(p, s): return ImageFont.truetype(p, s)

def base():
    im = Image.new('RGB', (W, H), BG)
    d = ImageDraw.Draw(im)
    for x in range(0, W, 40): d.line([(x, 0), (x, H)], fill='#151b23')
    for y in range(0, H, 40): d.line([(0, y), (W, y)], fill='#151b23')
    glow = Image.new('RGB', (W, H), (0, 0, 0)); g = ImageDraw.Draw(glow)
    g.ellipse([700, -300, 1400, 300], fill='#1d2a3a')
    glow = glow.filter(ImageFilter.GaussianBlur(120))
    return Image.blend(im, Image.composite(glow, im, glow.convert('L').point(lambda v: 255 if v > 10 else 0)), 0.6)

def wordmark(d, x, y, size):
    f = font(OSW, size)
    d.text((x, y), 'QUALI', font=f, fill=LIGHT)
    d.text((x + d.textlength('QUALI', font=f), y), 'TRON', font=f, fill=BLUE)

def panel(lang, name, crop=None, height=None):
    p = Image.open(os.path.join(SHOTS, lang, f'panel-{name}.png')).convert('RGB')
    if crop: p = p.crop(crop)
    if height:
        p = p.resize((int(p.width * height / p.height), height), Image.LANCZOS)
    return p

def paste_card(im, p, x, y):
    sh = Image.new('RGBA', (p.width + 40, p.height + 40), (0, 0, 0, 0))
    ImageDraw.Draw(sh).rounded_rectangle([20, 24, p.width + 20, p.height + 24], 14, fill=(0, 0, 0, 160))
    sh = sh.filter(ImageFilter.GaussianBlur(10))
    im.paste(sh, (x - 20, y - 20), sh)
    m = Image.new('L', p.size, 0); ImageDraw.Draw(m).rounded_rectangle([0, 0, p.width - 1, p.height - 1], 12, fill=255)
    im.paste(p, (x, y), m)
    ImageDraw.Draw(im).rounded_rectangle([x, y, x + p.width - 1, y + p.height - 1], 12, outline='#2e3947', width=2)

def pill(d, x, y, text, col=BLUE, size=22):
    f = font(SANSB, size); w = d.textlength(text, font=f)
    d.rounded_rectangle([x, y, x + w + 36, y + size + 22], (size + 22) // 2, fill=PANEL, outline=col, width=2)
    d.text((x + 18, y + 9), text, font=f, fill=LIGHT)
    return w + 36

def lights(d, x, y, on, scale=1.0):
    w, h = 210 * scale, 72 * scale
    d.rounded_rectangle([x, y, x + w, y + h], h / 2, fill='#14191f', outline='#3a4452', width=3)
    cols = [RED, AMBER, GREEN]
    r = 24 * scale
    for i, c in enumerate(cols):
        cx = x + 37 * scale + i * 68 * scale; cy = y + h / 2
        if i == on:
            d.ellipse([cx - r * 1.35, cy - r * 1.35, cx + r * 1.35, cy + r * 1.35], fill=c + '55' if False else None)
            d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=c, outline='#ffffff55', width=2)
        else:
            h_ = c.lstrip('#'); rgb = tuple(int(int(h_[k:k + 2], 16) * 0.3) for k in (0, 2, 4))
            d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=rgb)

def arrow(d, x0, y, x1, col=BLUE):
    d.line([(x0, y), (x1 - 14, y)], fill=col, width=6)
    d.polygon([(x1, y), (x1 - 20, y - 13), (x1 - 20, y + 13)], fill=col)

def gen(lang):
    t = T[lang]; out = os.path.join(OUT, lang); os.makedirs(out, exist_ok=True)
    icon = Image.open(ICON).convert('RGBA')

    # 1 bienvenida
    im = base(); d = ImageDraw.Draw(im)
    ic = icon.resize((300, 300), Image.LANCZOS); im.paste(ic, (70, 110), ic)
    wordmark(d, 410, 120, 120)
    d.multiline_text((416, 270), t['tag'], font=font(MONO, 30), fill=BLUE, spacing=8)
    x = 416
    for b in t['b']: x += pill(d, x, 380, b, size=20) + 14
    d.text((416, 455), 'BY DARTHPOTI', font=font(MONO, 22), fill=GREY)
    im.save(os.path.join(out, 'paso-1.png'))

    # 2 el panel
    im = base(); d = ImageDraw.Draw(im)
    p = panel(lang, '4-verde-conectado', (0, 0, 680, 520), 380); paste_card(im, p, 590, 70)
    d.text((60, 60), t['s2'], font=font(SANSB, 34), fill=LIGHT)
    for i, (txt, on) in enumerate(zip(t['s2b'], [2, 1, 0])):
        lights(d, 60, 140 + i * 110, on, 0.75)
        d.text((240, 152 + i * 110), txt, font=font(SANS, 28), fill=LIGHT)
    im.save(os.path.join(out, 'paso-2.png'))

    # 3 conectar
    im = base(); d = ImageDraw.Draw(im)
    p1 = panel(lang, '1-desconectado', (0, 270, 680, 560), 200)
    p2 = panel(lang, '2-codigo', (0, 300, 680, 700), 250)
    paste_card(im, p1, 50, 60); paste_card(im, p2, 620, 60)
    arrow(d, 50 + p1.width + 25, 170, 600)
    d.text((620, 330), t['s3'], font=font(MONO, 34), fill=BLUE)
    d.text((620, 385), t['s3b'], font=font(SANS, 24), fill=LIGHT)
    im.save(os.path.join(out, 'paso-3.png'))

    # 4 informacion
    im = base(); d = ImageDraw.Draw(im)
    p = panel(lang, '3-conectado', (0, 270, 680, 960), 470); paste_card(im, p, 560, 25)
    for i, txt in enumerate(t['s4']):
        d.ellipse([60, 78 + i * 70, 84, 102 + i * 70], fill=BLUE)
        d.text((104, 72 + i * 70), txt, font=font(SANS, 30), fill=LIGHT)
    pill(d, 60, 430, '✓ ' + t['s4b'], GREEN, 24)
    im.save(os.path.join(out, 'paso-4.png'))

    # 5 kick y youtube
    im = base(); d = ImageDraw.Draw(im)
    pk = panel(lang, '8-kick-conectado', (0, 270, 680, 680), 330)
    py = panel(lang, '11-youtube-conectado', (0, 270, 680, 700), 330)
    paste_card(im, pk, 40, 40); paste_card(im, py, 600, 40)
    for i, (name, col, x) in enumerate([('KICK', '#53fc18', 40), ('YOUTUBE', '#e62117', 600)]):
        d.text((x, 400), name, font=font(OSW, 40), fill=col)
        d.text((x, 455), t['s5k'][i], font=font(SANS, 22), fill=LIGHT)
    pill(d, 860, 405, t['s5kb'], AMBER, 18)
    im.save(os.path.join(out, 'paso-5.png'))

    # 6 empieza el directo
    im = base(); d = ImageDraw.Draw(im)
    pill(d, 50, 120, '▶ ' + t['s5a'], RED, 24)
    arrow(d, 50, 230, 380); d.text((60, 250), t['s5b'], font=font(SANS, 22), fill=GREY)
    lights(d, 420, 190, 1, 1.0); arrow(d, 650, 226, 760)
    lights(d, 790, 190, 2, 1.0)
    d.text((420, 310), t['s5t'], font=font(OSW, 64), fill=GREEN)
    d.text((800, 300), t['s5c'], font=font(SANS, 26), fill=LIGHT)
    im.save(os.path.join(out, 'paso-6.png'))

    # 7 si sale en rojo
    im = base(); d = ImageDraw.Draw(im)
    lights(d, 60, 80, 0, 1.3)
    pill(d, 60, 230, '↻ ' + t['s6a'], RED, 28)
    d.text((60, 320), t['s6b'], font=font(SANS, 26), fill=LIGHT)
    lights(d, 640, 160, 2, 1.3)
    arrow(d, 400, 205, 610, GREEN)
    im.save(os.path.join(out, 'paso-7.png'))

    # 8 listo
    im = base(); d = ImageDraw.Draw(im)
    ic = icon.resize((260, 260), Image.LANCZOS); im.paste(ic, (120, 130), ic)
    d.text((440, 150), t['s7'], font=font(OSW, 130), fill=GREEN)
    d.text((446, 330), t['s7b'], font=font(MONO, 28), fill=GREY)
    im.save(os.path.join(out, 'paso-8.png'))

    # novedades
    im = base(); d = ImageDraw.Draw(im)
    ic = icon.resize((220, 220), Image.LANCZOS); im.paste(ic, (60, 150), ic)
    d.text((330, 50), f'{t["news"]} {VERSION}', font=font(OSW, 64), fill=BLUE)
    for i, txt in enumerate(t['n']):
        d.text((330, 170 + i * 95), '✓', font=font(SANSB, 44), fill=GREEN)
        d.text((390, 176 + i * 95), txt, font=font(SANS, 34), fill=LIGHT)
    im.save(os.path.join(out, 'novedades.png'))

for l in ('es', 'en'): gen(l)
print('ok')
