# Matières des véhicules (29 couches, ordre de tole.MATIERES). Mêmes photos CC0 que les armes (photos.sh) quand elles sont là, sinon calcul. La peinture est neutre : le jeu la teinte (couleur propre à chaque véhicule).
import os

import math

import numpy as np
from matieres import N, bruit, marche, normale, photo, rayures, scan, teinte
from tole import MATIERES, TUILE

SCANS = {  # scan, teintes, contraste, rugosité, écart, relief, part d'origine, métal
    'peinture2': ('Metal049A', (0x757575, 0x808080, 0x8B8B8B), 0.05, 0.42, 0.05, 0.5, 0.0, 0.0),
    'chassis': ('Metal046B', (0x141413, 0x1E1D1C, 0x2C2A27), 0.12, 0.66, 0.06, 0.9, 0.0, 0.0),
    'jante': ('Metal046B', (0x7F807E, 0x9A9B98, 0xB2B2AE), 0.08, 0.44, 0.05, 0.5, 0.0, 0.0),
    'plastique': ('Plastic006', (0x111110, 0x1A1A19, 0x262624), 0.13, 0.62, 0.05, 0.9, 0.0, 0.0),
    'skai': ('Leather037', (0x3E2616, 0x5A3820, 0x74492A), 0.10, 0.46, 0.06, 1.3, 0.0, 0.0),
    'garniture': ('Fabric019', (0x4A4438, 0x676052, 0x857C6B), 0.10, 0.90, 0.03, 0.9, 0.0, 0.0),
    'bois': ('Wood049', (0x4B3826, 0x7A6146, 0x9F8664), 0.17, 0.78, 0.05, 1.3, 0.25, 0.0),
    'bache': ('Fabric019', (0x3B3D2A, 0x565A3C, 0x737652), 0.12, 0.9, 0.03, 1.2, 0.0, 0.0),
    'acier': ('Metal009', (0x5E5D5B, 0x7C7B78, 0x9A9995), 0.14, 0.42, 0.07, 1.0, 0.0, 0.9),
    'fonte': ('Metal038', (0x2E2D2B, 0x45433F, 0x5E5B55), 0.16, 0.72, 0.05, 1.3, 0.0, 0.5),
    'interieur': ('PaintedMetal009', (0x5E5C55, 0x77746B, 0x8C897E), 0.07, 0.6, 0.05, 0.5, 0.0, 0.0),
    'mousse': ('Leather037', (0x141413, 0x1D1D1C, 0x2A2A28), 0.10, 0.58, 0.05, 1.2, 0.0, 0.0),
    'moquette': ('Carpet016', (0x24201B, 0x37312A, 0x4C443A), 0.14, 0.95, 0.02, 1.4, 0.0, 0.0),
    'rouille': ('Rust004', (0x2A130A, 0x5A2D16, 0x8A4D26), 0.18, 0.86, 0.04, 1.3, 0.4, 0.0),
}
METAL = {'chrome': 1.0}


def cadran():
    """Planche de cadrans : moitié haute, vitesse (0 à 180, −126° à 126°) et tours (0 à 60) ; bas, petits cadrans sur ±52° : essence, température, charge, huile, leurs versions soviétiques graduées en quarts, montre."""
    from PIL import Image, ImageDraw, ImageFont
    k = 4
    t = N * k
    im = Image.new('RGB', (t, t), (13, 13, 14))
    d = ImageDraw.Draw(im)
    blanc, rouge = (232, 230, 214), (205, 52, 30)
    pol = lambda h: ImageFont.load_default(size=max(6, int(h)))
    pt = lambda cx, cy, a, r: (cx + np.sin(np.radians(a)) * r, cy - np.cos(np.radians(a)) * r)
    def arc(cx, cy, R, a0, a1, n, gros, textes, zone=None, col=blanc, h=.15):
        if zone:
            d.arc([cx - R * .93, cy - R * .93, cx + R * .93, cy + R * .93], a0 + (a1 - a0) * zone[0] - 90, a0 + (a1 - a0) * zone[1] - 90, fill=rouge, width=int(R * .07))
        for i in range(n + 1):
            a = a0 + (a1 - a0) * i / n
            g = i % gros == 0
            d.line([pt(cx, cy, a, R * (.74 if g else .84)), pt(cx, cy, a, R * .94)], fill=col, width=int(R * (.030 if g else .014)))
            if g and textes:
                d.text(pt(cx, cy, a, R * .57), str(textes[i // gros]), fill=col, anchor='mm', font=pol(R * h))
    q, R = t / 4, t / 4 * .97
    arc(q, q, R, -126, 126, 36, 4, [str(v) for v in range(0, 181, 20)])
    d.text((q, q + R * .30), 'km/h', fill=blanc, anchor='mm', font=pol(R * .12))
    d.rectangle([q - R * .30, q + R * .44, q + R * .30, q + R * .60], fill=(40, 40, 40))
    d.text((q, q + R * .52), '0 6 4 8 1 7', fill=blanc, anchor='mm', font=pol(R * .13))
    arc(3 * q, q, R, -126, 126, 30, 5, [str(v) for v in range(0, 61, 10)], (.86, 1.0))
    d.text((3 * q, q + R * .32), 'x100 tr/min', fill=blanc, anchor='mm', font=pol(R * .10))
    p, r = t / 8, t / 8 * .95
    vert = (150, 215, 165)
    for i, (col, lig, n, gros, tx, zone, mot, h) in enumerate(((0, 0, 4, 2, ('E', '1/2', 'F'), (0, .12), 'FUEL', .24), (1, 0, 4, 2, ('C', '', 'H'), (.85, 1), 'TEMP', .26), (2, 0, 4, 2, ('-', '0', '+'), None, 'AMP', .30), (3, 0, 4, 2, ('0', '2', '4'), (0, .15), 'OIL', .24),
                                                               (0, 1, 4, 1, ('0', '1/4', '1/2', '3/4', '1'), (0, .10), '', .17), (1, 1, 4, 2, ('40', '80', '120'), (.80, 1), '', .19), (2, 1, 6, 2, ('0', '2', '4', '6'), (0, .15), '', .20))):
        cx, cy = p * (2 * col + 1), t / 2 + p * (2 * lig + 1)
        arc(cx, cy + r * .20, r * 1.02, -51.6, 51.6, n, gros, tx, zone, vert if lig else blanc, h)
        d.text((cx, cy + r * .52), mot or ('БЕНЗИН' if col == 0 else '°C' if col == 1 else 'кг/см²'), fill=vert if lig else blanc, anchor='mm', font=pol(r * .20))
    cx, cy = p * 7, t / 2 + p * 3
    arc(cx, cy, r, 0, 330, 11, 1, ['12'] + [str(v) for v in range(1, 12)], h=.19)
    d.line([pt(cx, cy, 305, r * .45), (cx, cy)], fill=blanc, width=int(r * .06))
    d.line([pt(cx, cy, 60, r * .70), (cx, cy)], fill=blanc, width=int(r * .04))
    return np.asarray(im.resize((N, N), Image.LANCZOS), float)[::-1] / 255


def plaque():
    """Plaque minéralogique sans valeur réelle : fond clair, caractères noirs."""
    from PIL import Image, ImageDraw, ImageFont
    im = Image.new('L', (N * 2, N * 2), 205)
    d = ImageDraw.Draw(im)
    d.rectangle([20, 40, N * 2 - 20, N * 2 - 40], outline=25, width=16)
    t = Image.new('L', (420, 90), 205)
    ImageDraw.Draw(t).text((210, 44), 'TY 1987 K', fill=22, anchor='mm', font=ImageFont.load_default(size=74), stroke_width=2, stroke_fill=22)
    im.paste(t.resize((N * 2 - 90, N * 2 - 220)), (45, 110))
    x = np.asarray(im.resize((N, N), Image.LANCZOS), float)[::-1] / 255
    return np.stack([x, x, x * 0.92], -1)


def flou(x, n):
    """Moyenne glissante raccordable."""
    for a in (0, 1):
        x = sum(np.roll(x, k, a) for k in range(-n, n + 1)) / (2 * n + 1)
    return x


def jante_volant(cousue):
    """Jante de volant déroulée : u, un huitième de tour ; v, autour du boudin (0,25 vers le conducteur, 0,5 vers le moyeu).
    cousue : gaine de simili grainé, couture sellier côté moyeu ; sinon ébonite moulée, faïencée, ondulée sous les doigts. Usure : grain lustré et bruni là où passent les paumes, crasse au creux, craquelures."""
    u, v = np.meshgrid(np.arange(N) / N, np.arange(N) / N)
    autour = lambda a, l: np.exp(-(np.minimum(np.abs(v - a), 1 - np.abs(v - a)) / l) ** 2)
    paume = np.clip(autour(.22, .20) * (.62 + .30 * bruit(7201, 1, 5)), 0, 1)
    if cousue:
        s = scan('Leather037', (0x0, 0x808080, 0xFFFFFF), .16, .60, .05, 1.0, 0.0)
        gr = s[0][..., 0] - .5 if s else bruit(7202, 30, 120) * .16
        rainure = autour(.5, .010)
        k = 24
        t = (u * k + (v - .5) * k * .55) % 1                          # points obliques, 6,5 mm
        fil = np.clip(1 - np.abs(t - .5) / .36, 0, 1) ** .5 * np.clip(1 - np.abs(v - .5) / .040, 0, 1) ** .4
        fil = np.where((np.abs(t - .5) < .36) & (np.abs(v - .5) < .040), fil, 0)
        trou = np.exp(-((t - .5) / .10) ** 2) * (np.exp(-((np.abs(v - .5) - .042) / .008) ** 2))
        craque = marche(bruit(7203, 14, 90, 1.0, .30), 1.9, 2.8) * np.clip(paume * 1.3 - .35, 0, 1)
        h = gr * .75 * (1 - .72 * paume) - rainure * .9 + fil * 1.1 - trou * .8 - craque * .7 + autour(.5, .09) * .25
        c = teinte(.45 + gr * .7 * (1 - .6 * paume) + bruit(7204, 1, 7) * .05, 0x141312, 0x211F1D, 0x36322E)
        c = c * (1 - .45 * paume[..., None]) + np.array([0x3B, 0x2C, 0x22]) / 255 * .45 * paume[..., None]          # noir qui passe au brun
        c = c * (1 - craque[..., None] * .7) + np.array([0x7A, 0x66, 0x50]) / 255 * craque[..., None] * .7           # trame qui apparaît
        c = np.where(fil[..., None] > .05, np.array([0x8A, 0x80, 0x6E]) / 255 * (.45 + .55 * fil[..., None]), c * (1 - .5 * np.maximum(rainure, trou)[..., None]))
        ru = .66 + gr * .15 - .33 * paume + .2 * craque + .15 * rainure
        return c, normale(flou(h, 1) * 3.2), np.clip(ru, .22, .95), 0.0
    s = scan('Plastic006', (0x0, 0x808080, 0xFFFFFF), .13, .4, .04, 1.0, 0.0)
    gr = s[0][..., 0] - .5 if s else bruit(7205, 40, 256) * .10
    a, b = bruit(7206, 3, 22, 1.0, .55), bruit(7207, 8, 60, .6, 1.0)
    faience = np.maximum(np.exp(-(a / .035) ** 2) * (bruit(7208, 1, 6) > -.3), np.exp(-(b / .030) ** 2) * .6 * (bruit(7209, 1, 6) > .5))
    faience = faience * (1 - .5 * paume)
    joint = autour(0.0, .006) + autour(.5, .006)                      # plan de joint du moule
    doigts = (.5 + .5 * np.cos(2 * math.pi * 7 * u)) * autour(.5, .17)
    oxyde = np.clip((1 - paume) * (.45 + .22 * bruit(7210, 1, 10)), 0, 1)
    c = teinte(.42 + gr * .5 + bruit(7211, 1, 8) * .06, 0x0B0B0C, 0x151516, 0x242323)
    c = c * (1 - .42 * oxyde[..., None]) + np.array([0x3D, 0x3A, 0x33]) / 255 * .42 * oxyde[..., None]                # ébonite grise de soleil
    c = c * (1 - .8 * faience[..., None]) + np.array([0x4A, 0x39, 0x2A]) / 255 * .55 * faience[..., None]            # poussière dans les craquelures
    h = gr * .18 + doigts * 4.0 + joint * .5 - faience * .55
    return c, normale(flou(h, 1) * 2.6), np.clip(.20 + .36 * oxyde + faience * .3 + gr * .1, .10, .9), 0.0


def pneu():
    """Bande déroulée : u, un quart de tour ; v, d'un talon à l'autre (0–0,3 flanc intérieur, 0,3–0,7 roulement, 0,7–1 flanc extérieur). Marque inventée, mentions en anglais comme sur les pneus d'époque."""
    from PIL import Image, ImageDraw, ImageFont
    from lettrage import POLICE
    k = 3
    h = Image.new('L', (N * k, N * k), 90)
    d = ImageDraw.Draw(h)
    e = N * k
    y = lambda v: v * e
    for v0 in (0, .7):                                                # flancs : cordons, bourrelet de protection, stries
        r = (lambda t: y(v0 + .3 * t)) if v0 else (lambda t: y(.3 - .3 * t))
        for t, w, g in ((.04, 10, 150), (.10, 5, 60), (.60, 5, 130), (.66, 4, 60), (.86, 14, 160), (.93, 8, 50)):
            d.line([0, r(t), e, r(t)], fill=g, width=w)
        for i in range(96):                                           # épaule crantée
            x = (i + .5) * e / 96
            d.line([x, r(.0), x, r(.09)], fill=40, width=5)
    f, g = ImageFont.truetype(POLICE, int(.080 * e)), ImageFont.truetype(POLICE, int(.034 * e))
    d.text((e * .30, y(.7 + .3 * .35)), 'WARENDER', fill=190, anchor='mm', font=f)
    d.text((e * .79, y(.7 + .3 * .27)), '7.50 R 16', fill=180, anchor='mm', font=ImageFont.truetype(POLICE, int(.055 * e)))
    d.text((e * .79, y(.7 + .3 * .46)), 'TUBE TYPE  8 PLY', fill=165, anchor='mm', font=g)
    d.text((e * .30, y(.7 + .3 * .75)), 'MAX LOAD 1120 KG AT 450 KPA COLD', fill=150, anchor='mm', font=ImageFont.truetype(POLICE, int(.024 * e)))
    d.rectangle([0, y(.3), e, y(.7)], fill=205)                       # roulement : quatre sillons, pavés, lamelles
    for v in (.36, .44, .56, .64):
        d.line([(x, y(v) + (12 if (x // (e // 24)) % 2 else -12)) for x in range(0, e + 1, e // 24)], fill=15, width=26)
    for i in range(24):
        x = i * e / 24
        for a, b, s, w, gr in ((.30, .355, 1, 16, 15), (.645, .70, -1, 16, 15), (.445, .485, 1, 7, 60), (.515, .555, -1, 7, 60), (.37, .43, -1, 7, 60), (.57, .63, 1, 7, 60)):
            d.line([x, y(a), x + s * e / 50, y(b)], fill=gr, width=w)
    H = np.asarray(h.resize((N, N), Image.LANCZOS), float) / 255
    s = scan('Plastic006', (0x0, 0x808080, 0xFFFFFF), 0.13, 0.86, 0.04, 1.0, 0.0)
    gr = s[0][..., 0] - .5 if s else bruit(7100, 40, 256) * .12
    v = np.arange(N)[:, None] / N
    roul = (v > .3) & (v < .7)
    creux = np.clip((.45 - H) * 2.2, 0, 1)
    fissure = marche(bruit(7101, 20, 200, 1.0, .10), 1.7, 2.6) * (~roul) * .8     # gomme craquelée par le soleil
    L = .5 + gr * .8 + bruit(7102, 1, 8) * .07 + (H - .45) * np.where(roul, .10, .55) - fissure * .25
    c = teinte(L, 0x121211, 0x232221, 0x3A3835)
    pous = np.clip(creux * .75 * roul + np.clip(bruit(7103, 1, 14) * .06 + .04, 0, .2), 0, 1)[..., None]     # poussière dans les sillons
    c = c * (1 - pous) + np.array([0x5E, 0x44, 0x30]) / 255 * pous
    return c, normale(flou(H, 1) * 4.0 + gr * .5 - fissure * .8), np.clip(np.where(roul, .80, .68) + creux * .15 + gr * .2 + bruit(7104, 1, 9) * .03, .4, .97), 0.0


def optique():
    """Projecteur de 1987 vu de face : parabole argentée, ampoule et son cache, verre à stries verticales, prismes en travers, repères moulés."""
    y, x = np.mgrid[0:N, 0:N] / N * 2 - 1 + 1 / N
    r = np.hypot(x, y)
    H = np.abs(np.sin(x * np.pi * 9)) ** .7 * .5                       # stries
    pr = (np.abs(y + .12) < .20) & (np.abs(x) < .78)
    H = np.where(pr, .35 + .5 * np.abs(((x * 4.5 + .5) % 1) - .5) * 2, H)
    bas = (y < -.45)
    H = np.where(bas, .3 + .4 * np.abs(((y * 9) % 1) - .5) * 2, H)
    bord = marche(np.maximum(r, np.maximum(np.abs(x), np.abs(y)) * .98), .90, .97)
    H = H * (1 - bord) + bord * .9
    L = .62 - .30 * np.clip(r, 0, 1.2) + .30 * np.exp(-((x + .28) ** 2 + (y - .32) ** 2) / .06) + .18 * np.sin(x * 26) * np.cos(y * 7 + x * 3) * (1 - np.clip(r, 0, 1)) + (H - .4) * .35
    L = L - .34 * marche(-r, -.22, -.14) + .55 * marche(-r, -.10, -.05)  # cache, puis ampoule
    L = L * (1 - .55 * bord)
    c = teinte(L, 0x15181A, 0x6C7477, 0xC4CACC, 0xFFFFFF)
    c *= 1 - .20 * np.clip(bruit(7201, 1, 14) * .4 + .2, 0, 1)[..., None] * np.array([.6, .85, 1.2])      # voile jauni
    return c, normale(flou(H, 1) * 2.4), np.clip(.10 + .05 * bruit(7202, 1, 12) + .12 * bord, .06, .4), 0.35


def cabochon(nom, g):
    """Feu moulé, 11 cm par tuile : losanges prismatiques, catadioptre au centre, plastique fané."""
    y, x = np.mgrid[0:N, 0:N] / N
    a, b = (x + y) * 12 % 1, (x - y) * 12 % 1
    H = np.minimum(np.minimum(a, 1 - a), np.minimum(b, 1 - b)) * 2
    st = np.abs(((y * 10) % 1) - .5) * 2
    H = np.where(np.abs(x - .5) < .34, H, st * .7)
    c = {'feu_rouge': (0x2E0403, 0x86100A, 0xD2281B), 'feu_orange': (0x5A2404, 0xC25E0C, 0xF39A34)}[nom]
    return teinte(.25 + .55 * H + .05 * bruit(g, 1, 10), *c), normale(flou(H, 1) * 3.0), np.clip(.14 + .06 * bruit(g + 1, 1, 14), .07, .4), 0.0


def echappement():
    """Tôle d'échappement : acier bruni, bleui et jauni par la chaleur, rouille en plaques, coulures de condensation."""
    r = scan('Rust004', (0x23110A, 0x55301C, 0x85502E), 0.18, 0.86, 0.04, 1.5, 0.45) or (teinte(.5 + bruit(7301, 4, 90) * .16, 0x23110A, 0x55301C, 0x85502E), normale(bruit(7302, 10, 200) * .3), np.full((N, N), .85))
    m = scan('Metal038', (0x3A3836, 0x5C5954, 0x7E7A72), 0.16, 0.50, 0.07, 1.4, 0.0) or (teinte(.5 + bruit(7303, 4, 90) * .16, 0x3A3836, 0x5C5954, 0x7E7A72), normale(bruit(7304, 10, 200) * .3), np.full((N, N), .5))
    w = np.clip(bruit(7305, 0, 3) * .22 + .5, 0, 1)
    ch = teinte(w, 0x6E5A3A, 0x5C4438, 0x44485C, 0x58646A, 0x6A655C)
    b = m[0] * .45 + ch * .55
    k = marche(bruit(7306, 2, 50) + .35 * bruit(7307, 30, 220), -.15, .75)[..., None]
    return b * (1 - k) + r[0] * k, m[1] * (1 - k) + r[1] * k, m[2] * (1 - k[..., 0]) + r[2] * k[..., 0], 0.45


def laque():
    """Peinture de carrosserie sur tôle : peau d'orange, paillettes, micro-rayures de lavage, voile vertical des pluies. Neutre : le jeu la teinte."""
    e = photo('Scratches005', 'opa')
    r = np.clip(e[..., 0] * 1.4, 0, 1) if e is not None else rayures(7002, 2.9)
    pa = marche(bruit(7003, 150, 256), 1.5, 2.6)                       # paillettes d'aluminium
    v = bruit(7004, 1, 12, .12, 1.0)                                   # coulures
    L = .5 + bruit(7005, 0, 5) * .06 + v * .012 + pa * .16 - r * .10
    return teinte(L, 0x6A6A6A, 0x808080, 0x989898), normale(bruit(7006, 24, 90) * .014 + bruit(7007, 1, 4) * .30 - r * .12 + pa * .02), np.clip(.27 + bruit(7008, 0, 6) * .035 + r * .22 + v * .008, .12, .7), 0.0


def usure():
    """R : rayures ; V : écaillage ; B : coulures et taches (poussière, boue)."""
    a, b = photo('Scratches003', 'opa'), photo('PaintedMetal004', 'metal')
    t = np.clip(0.5 + 0.22 * bruit(9004, 1, 12) + 0.10 * bruit(9005, 12, 120), 0, 1)
    if a is None or b is None:
        return np.stack([rayures(9001), marche(bruit(9003, 4, 60), 0.6, 1.4), t], -1)
    return np.stack([np.clip(a[..., 0] * 1.7, 0, 1), b[..., 0], t], -1)


def matiere(nom):
    g = 7000 + 10 * MATIERES.index(nom)
    grain, large, plat = bruit(g, 60, 256), bruit(g + 1, 0, 5), np.full((N, N, 2), 0.5)
    if nom == 'usure':
        return usure(), plat, np.full((N, N), 0.5), 0.0
    if nom in ('peinture', 'pneu', 'phare', 'echappement'):
        return {'peinture': laque, 'pneu': pneu, 'phare': optique, 'echappement': echappement}[nom]()
    if nom in ('gaine', 'ebonite'):
        return jante_volant(nom == 'gaine')
    if nom == 'cadran':
        return cadran(), plat, np.full((N, N), 0.35), 0.0
    if nom == 'plaque':
        return plaque(), plat, np.full((N, N), 0.4), 0.0
    if nom in SCANS:
        s, t, k, ru, dr, fo, pa, me = SCANS[nom]
        x = scan(s, t, k, ru, dr, fo, pa)
        if x is None:
            x = teinte(0.5 + large * k * 0.8 + grain * k * 0.4, *t), normale(grain * 0.15 * fo), ru + grain * dr, me
            return x
        if x is not None:
            c, n, r = x
            if nom == 'chassis':
                e = marche(bruit(g + 3, 2, 20), 1.0, 2.2)[..., None]
                c = c * (1 - e) + np.array([0x4A, 0x2C, 0x1A]) / 255 * e
            return c, n, r, me
    if nom == 'terre':                                                # latérite
        return teinte(0.5 + large * 0.10 + grain * 0.12, 0x6B3A20, 0x96562F, 0xB97A4B), normale(grain * 0.25 + bruit(g + 2, 6, 40) * 0.2), 0.92 + grain * 0.03, 0.0
    if nom == 'chrome':
        r = rayures(g + 2, 2.6)
        p = marche(bruit(g + 3, 10, 90), 2.3, 3.0)
        return teinte(0.5 + large * 0.05, 0xC2C3C4, 0xCFD0D1, 0xDADBDC) * (1 - 0.6 * p[..., None]), normale(-r * 0.15 - p * 0.4), 0.09 + r * 0.15 + p * 0.5, 1.0
    if nom in ('feu_rouge', 'feu_orange'):
        return cabochon(nom, g)
    if nom == 'verre':
        return teinte(0.5 + large * 0.1, 0x1C2422, 0x222B29, 0x29322F), plat, np.clip(0.04 + 0.03 * large, 0.03, 1), 0.0
    if nom == 'marquage':                                             # planche de caractères : champ de distance dans la couleur et la rugosité
        import lettrage
        p = lettrage.planche(N)
        return np.stack([p] * 3, -1), plat, p, 0.0
    return teinte(0.5 + grain * 0.1, 0x181818, 0x202020, 0x2A2A2A), normale(grain * 0.1), 0.7 + grain * 0.03, 0.0


def toutes():
    r = []
    for n in MATIERES:
        c, h, ru, me = matiere(n)
        r.append((np.clip(c, 0, 1), h, np.clip(ru, 0.04, 1), me))
    return r
