"""Jeux de textures PBR raccordables (couleur, normale OpenGL, ORM = AO/rugosité/métal) de l'immeuble haussmannien.

    python3 textures.py <dossier de sortie>        (numpy, scipy, pillow)
Tout est calculé : aucune photo ni texture tierce, donc aucun droit à créditer.
"""
import sys, os
from concurrent.futures import ProcessPoolExecutor
import numpy as np
from scipy.ndimage import gaussian_filter
from PIL import Image

SORTIE = sys.argv[1] if len(sys.argv) > 1 else '.'
flou = lambda a, s: gaussian_filter(a, s, mode='wrap')
lisse = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))
rgb = lambda *c: np.array(c, float) / 255


def bruit(n, pente, graine, aniso=(1, 1), coupe=0):
    """Bruit fractal raccordable (spectre en 1/f^pente), centré, écart type 1."""
    r = np.random.default_rng(graine)
    fy, fx = np.meshgrid(np.fft.fftfreq(n) * n * aniso[1], np.fft.rfftfreq(n) * n * aniso[0], indexing='ij')
    f = np.hypot(fx, fy); f[0, 0] = 1
    a = f ** -pente * (f > coupe); a[0, 0] = 0
    b = np.fft.irfft2(np.fft.rfft2(r.normal(size=(n, n))) * a, s=(n, n))
    return b / b.std()


def ecrire(nom, taille, couleur, h, rug, metal=0., ao_force=1.):
    """h : relief en mètres ; taille : côté du motif en mètres."""
    n = h.shape[0]; pas = taille / n
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) / (2 * pas)
    dy = (np.roll(h, 1, 0) - np.roll(h, -1, 0)) / (2 * pas)          # +V vers le haut (OpenGL / glTF)
    N = np.dstack([-dx, -dy, np.ones_like(h)]); N /= np.linalg.norm(N, axis=2, keepdims=True)
    ao = np.clip(1 - ao_force * sum(np.clip(flou(h, s) - h, 0, None) / (s * pas) for s in (2, 6, 16)), .25, 1)
    plein = lambda v: np.broadcast_to(np.asarray(v, float), h.shape)
    img = lambda a: Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8))
    img(couleur).save(f'{SORTIE}/{nom}_couleur.jpg', quality=92, subsampling=0)
    img(N * .5 + .5).save(f'{SORTIE}/{nom}_normale.png', optimize=True)
    img(np.dstack([ao, plein(rug), plein(metal)])).save(f'{SORTIE}/{nom}_orm.jpg', quality=92, subsampling=0)
    return nom


def calcaire(n, taille, g):
    """Calcaire lutétien : grain fin, coquilles en creux (cérithes), veines horizontales du lit de carrière."""
    k = n / 1024 * 4 / taille
    grain, nuage = bruit(n, .5, g), bruit(n, 1.5, g + 1)
    lit = bruit(n, 1.3, g + 2, (4, 1))
    trous = lisse(2.1, 3., flou(bruit(n, .2, g + 3, coupe=20), 1.1 * k) / flou(bruit(n, .2, g + 3, coupe=20), 1.1 * k).std())
    h = .00022 * grain + .0005 * nuage - .0022 * trous
    c = rgb(208, 188, 151)[None, None] * (1 + .024 * nuage + .02 * lit + .02 * grain)[..., None]
    c = c * (1 - .35 * trous[..., None]) + .012 * lit[..., None] * np.array([1, .3, -1.2])
    return c, h, .80 + .035 * nuage + .06 * trous


def pierre_taille():
    """Appareil réglé : 8 assises par motif de 4 m, joints de 5 mm à la chaux, joints verticaux décalés."""
    n, T, A = 2048, 4., 8
    c, h, r = calcaire(n, T, 10); al = np.random.default_rng(3)
    x = (np.arange(n) + .5) / n * T; haut = T / A; y = x % haut; dy = np.minimum(y, haut - y)
    avant = []
    for a in range(A):
        while True:
            w = al.uniform(.62, 1.3, 4); w *= T / w.sum(); j = np.sort((np.cumsum(w) + al.uniform(0, T)) % T)
            ecart = lambda q: min(abs((u - v + T / 2) % T - T / 2) for u in j for v in q)
            if (not avant or ecart(avant[-1]) > .16) and (a < A - 1 or ecart(avant[0]) > .16) and w.min() > .55: break
        avant.append(j); L = slice(a * n // A, (a + 1) * n // A)
        d = np.abs((x[:, None] - j[None] + T / 2) % T - T / 2).min(1)
        bloc = np.searchsorted(j, x) % 4
        D = np.minimum(d[None, :], dy[L][:, None]) + .0009 * bruit(n, 1.2, 77)[L]
        joint = 1 - lisse(.0022, .0042, D); arete = 1 - lisse(.003, .011, D)
        ton = al.normal(0, .03, 4)[bloc]; chaud = al.normal(0, .010, 4)[bloc]; plan = al.normal(0, .0006, 4)[bloc]
        pente = al.normal(0, .0008, 4)[bloc]
        c[L] *= (1 + ton)[None, :, None]; c[L] += chaud[None, :, None] * np.array([1, .1, -1])
        h[L] += plan[None] + pente[None] * (y[L] / haut - .5)[:, None] - .0018 * arete
        h[L] = np.where(joint > 0, h[L] * (1 - joint) - .0042 * joint, h[L])
        c[L] = c[L] * (1 - .55 * joint[..., None]) + .55 * joint[..., None] * rgb(168, 154, 130) - .03 * arete[..., None]
        r[L] = r[L] * (1 - joint) + .93 * joint
    return ecrire('pierre_taille', T, c, h, r, ao_force=1.4)


def pierre_lisse():
    c, h, r = calcaire(1024, 2., 40); return ecrire('pierre_moulure', 2., c * 1.02, h, r)


def zinc():
    n = 1024; a, b, f = bruit(n, 1.6, 1), bruit(n, 1.1, 2, (3, 1)), bruit(n, .4, 3)
    coul = lisse(.6, 2.4, bruit(n, 1.2, 4, (9, 1)))
    c = rgb(139, 146, 152)[None, None] * (1 + .06 * a + .035 * b + .012 * f)[..., None] + .05 * coul[..., None]
    return ecrire('zinc', 2., c, .0011 * a + .00006 * f, .47 + .05 * a + .16 * coul, .85 - .45 * coul)


def enduit():
    n = 1024; a, b, f = bruit(n, 1.6, 5), bruit(n, 1.1, 6, (5, 1)), bruit(n, .8, 7)
    fis = np.exp(-(np.abs(bruit(n, 1.9, 8)) / .006) ** 2) * lisse(.3, 1.2, bruit(n, 1.8, 9))
    c = rgb(205, 196, 178)[None, None] * (1 + .045 * a + .03 * b + .02 * f - .35 * fis)[..., None]
    return ecrire('enduit_platre', 3., c, .0012 * a + .0006 * f - .0025 * fis, .88 + .03 * f)


def fer():
    n = 512; a, f = bruit(n, 1., 11), bruit(n, .7, 12); rouille = lisse(1.9, 2.9, bruit(n, 1.3, 13))[..., None]
    c = rgb(30, 33, 34) * (1 + .12 * a[..., None]) * (1 - rouille) + rgb(98, 56, 34) * rouille
    return ecrire('fer_forge', .5, c, .00016 * a + .00007 * f - .0002 * rouille[..., 0], .42 + .05 * a + .35 * rouille[..., 0], 0.)


def bois(nom, teinte, use, g, rug):
    n = 512; v = bruit(n, 1.1, g, (1, 14)); a = bruit(n, 1.5, g + 1); ecaille = lisse(1.7, 2.1, bruit(n, 1.3, g + 2, (1, 4)))
    c = rgb(*teinte) * (1 + .03 * v + .04 * a)[..., None] * (1 - use * ecaille[..., None]) + rgb(120, 98, 74) * use * ecaille[..., None]
    return ecrire(nom, 1., c, .00022 * v - .0004 * ecaille * use, rug + .04 * a + .2 * use * ecaille)


def brique():
    n = 1024; T = .96; y, x = np.mgrid[0:n, 0:n] / n * T; hb, lb = .06, .24
    rg = (y // hb).astype(int); xs = (x + rg % 2 * lb / 2) % T; col = (xs // lb).astype(int)
    d = np.minimum(np.minimum(xs % lb, lb - xs % lb), np.minimum(y % hb, hb - y % hb)) + .0007 * bruit(n, 1., 21)
    j = 1 - lisse(.0035, .0065, d); t = np.random.default_rng(5).normal(0, .1, (16, 4))[rg % 16, col % 4]; f = bruit(n, .8, 22)
    c = rgb(158, 92, 66)[None, None] * (1 + t + .06 * f)[..., None]; c = c * (1 - j[..., None]) + rgb(176, 164, 144) * j[..., None]
    return ecrire('brique', T, c, .0005 * f * (1 - j) - .006 * j, .82 + .1 * j)


def terre_cuite():
    n = 512; a, f = bruit(n, 1.6, 31), bruit(n, .7, 32)
    return ecrire('terre_cuite', .5, rgb(184, 104, 68)[None, None] * (1 + .1 * a + .04 * f)[..., None], .0003 * f, .78 + .05 * a)


def faience():
    """Carreaux de faïence stannifère de 15 cm : bleu de cobalt, jaune d'antimoine, glaçure bombée et tressaillée."""
    n, T, k = 1024, .6, 4; y, x = (np.mgrid[0:n, 0:n] + .5) / n * k
    u, v = x % 1 - .5, y % 1 - .5; R, th = np.hypot(u, v), np.arctan2(v, u)
    trait = lambda d, e: 1 - lisse(e * .7, e * 1.3, np.abs(d))
    plein = lambda d: 1 - lisse(-.006, .006, d)
    coin = np.hypot(np.abs(u) - .5, np.abs(v) - .5)
    c = np.ones((n, n, 3)) * rgb(236, 234, 222) * (1 + .012 * bruit(n, 1.6, 51))[..., None]
    lave = 1 + .13 * bruit(n, 1.2, 52)
    def pose(m, t): nonlocal c; c = c * (1 - m[..., None]) + rgb(*t) * lave[..., None] * m[..., None]
    pose(plein(R - (.14 + .13 * np.abs(np.cos(2 * th)) ** .7)), (86, 128, 186))      # quatre pétales
    pose(trait(R - (.14 + .13 * np.abs(np.cos(2 * th)) ** .7), .011), (24, 50, 118))
    pose(plein(R - (.09 + .05 * np.abs(np.cos(4 * th)))), (236, 234, 222)); pose(plein(R - .065), (222, 164, 48))
    pose(trait(R - .065, .009), (24, 50, 118)); pose(trait(R - .385, .012), (30, 62, 136))
    pose(plein(coin - .17), (30, 62, 136)); pose(plein(coin - .11), (222, 164, 48)); pose(trait(coin - .215, .008), (30, 62, 136))
    d = (.5 - np.maximum(np.abs(u), np.abs(v))) * T / k; j = 1 - lisse(.0008, .0018, d)
    crq = np.exp(-(np.abs(bruit(n, 1.25, 53)) / .02) ** 2); c *= (1 - .10 * crq)[..., None]; pose(j, (170, 160, 142))
    bomb = -.0012 * np.exp(-d / .004); pl = np.random.default_rng(8).normal(0, .004, (2, k, k)); iy, ix = y.astype(int), x.astype(int)
    h = bomb + (u * pl[0][iy, ix] + v * pl[1][iy, ix]) * T / k * (1 - j) + .00004 * bruit(n, 1.6, 54) - .0015 * j
    return ecrire('faience', T, c, h, .09 + .05 * crq + .75 * j)


def dallage():
    n = 1024; T = 4.; y, x = np.mgrid[0:n, 0:n] / n * T; rg = (y // .5).astype(int); xs = (x + (rg % 2) * .5) % T
    d = np.minimum(np.minimum(xs % 1, 1 - xs % 1), np.minimum(y % .5, .5 - y % .5)); j = 1 - lisse(.004, .01, d)
    f, a = bruit(n, .4, 61), bruit(n, 1.5, 62); t = np.random.default_rng(6).normal(0, .06, (8, 4))[rg % 8, xs.astype(int) % 4]
    return ecrire('granit', T, rgb(142, 139, 134)[None, None] * (1 + t + .09 * f + .05 * a - .5 * j)[..., None], .0005 * f - .006 * j, .74 + .05 * a)


def asphalte():
    n = 1024; f, a = bruit(n, .15, 71), bruit(n, 1.5, 72)
    return ecrire('asphalte', 3., rgb(74, 74, 76)[None, None] * (1 + .16 * f + .07 * a)[..., None], .0011 * flou(f, .8), .86 + .03 * a)


if __name__ == '__main__':
    os.makedirs(SORTIE, exist_ok=True)
    with ProcessPoolExecutor(4) as p:
        t = [p.submit(f) for f in (pierre_taille, pierre_lisse, zinc, enduit, fer, brique, terre_cuite, faience, dallage, asphalte)]
        t += [p.submit(bois, *a) for a in (('bois_croisee', (222, 219, 208), .5, 81, .45), ('bois_porte', (72, 42, 25), .15, 85, .36),
                                           ('bois_devanture', (26, 58, 46), .15, 89, .33), ('bois_persienne', (196, 196, 186), .5, 93, .55))]
        for f in t: print(f.result())
