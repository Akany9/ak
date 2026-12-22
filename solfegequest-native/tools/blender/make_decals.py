#!/usr/bin/env python3
"""Décalcomanies des illustrations (masques blanc = encre) : graduation de métronome façon Maelzel et
sérigraphie d'un clavier maître générique (sans marque). Écrit dans textures/scores/."""
import pathlib
from PIL import Image, ImageDraw, ImageFont

R = pathlib.Path(__file__).resolve().parents[2]
D = pathlib.Path(__file__).resolve().parent / "textures" / "scores"
D.mkdir(parents=True, exist_ok=True)
F = str(R / "assets" / "Inter-SemiBold.ttf")
SERIF = str(R / "assets" / "Fraunces.ttf")


def metronome():
    # plaque trapézoïdale : 512 × 2048, graduations de 40 à 208 (échelle de Maelzel) et termes italiens
    W, H = 512, 2048
    im = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(im)
    marks = [40, 42, 44, 46, 48, 50, 52, 54, 56, 58, 60, 63, 66, 69, 72, 76, 80, 84, 88, 92, 96, 100, 104, 108, 112, 116, 120,
             126, 132, 138, 144, 152, 160, 168, 176, 184, 192, 200, 208]
    terms = {40: "Largo", 60: "Larghetto", 66: "Adagio", 76: "Andante", 108: "Moderato", 120: "Allegro", 168: "Presto", 200: "Prestissimo"}
    fn = ImageFont.truetype(F, 34)
    ft = ImageFont.truetype(SERIF, 30)
    y0, y1 = H - 120, 140             # 40 en bas (balancier court), 208 en haut
    for i, m in enumerate(marks):
        y = y0 + (y1 - y0) * i / (len(marks) - 1)
        d.line([(W / 2 - 40, y), (W / 2 + 40, y)], fill=255, width=4)
        tx = str(m)
        w = d.textlength(tx, font=fn)
        d.text((W / 2 - 54 - w, y - 20), tx, font=fn, fill=255)
        if m in terms:
            d.text((W / 2 + 54, y - 18), terms[m], font=ft, fill=255)
    d.line([(W / 2, y1 - 40), (W / 2, y0 + 40)], fill=255, width=3)
    d.rectangle([12, 12, W - 12, H - 12], outline=255, width=6)
    im.save(D / "metro_scale.png")


def controller():
    # sérigraphie de la façade (vue de dessus, 2048 × 1024) : filets rouges = canal G, texte blanc = canal R
    W, H = 2048, 1024
    ink = Image.new("L", (W, H), 0)
    red = Image.new("L", (W, H), 0)
    di, dr = ImageDraw.Draw(ink), ImageDraw.Draw(red)
    f = ImageFont.truetype(F, 26)
    # filets de séparation des zones (pads | écran | potentiomètres)
    for x in (560, 1150, 1400):
        dr.line([(x, 40), (x, 560)], fill=255, width=5)
    dr.line([(40, 580), (W - 40, 580)], fill=255, width=5)
    for k in range(8):
        cx = 640 + (k % 4) * 125
        di.text((cx + 8, 290 if k < 4 else 535), str(k + 1), font=f, fill=255)
    for k, t in enumerate(["CUTOFF", "RESO", "ATTACK", "RELEASE", "DRIVE", "LFO", "DELAY", "REVERB"]):
        cx = 1480 + (k % 4) * 140
        w = di.textlength(t, font=f)
        di.text((cx - w / 2, 255 if k < 4 else 525), t, font=f, fill=255)
    for k, t in enumerate(["OCT −", "OCT +", "TAP", "ARP", "LATCH", "BANK"]):   # boutons (zone de gauche)
        w = di.textlength(t, font=f)
        di.text((120 + (k % 3) * 150 - w / 2, 300 if k < 3 else 500), t, font=f, fill=255)
    di.text((1190, 440), "PROGRAM", font=f, fill=255)
    rgb = Image.merge("RGB", (ink, red, Image.new("L", (W, H), 0)))
    rgb.save(D / "ctrl_panel.png")


metronome()
controller()
print("ok")
