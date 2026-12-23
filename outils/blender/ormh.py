# Textures compactes ORMH : R occlusion, G rugosité, B métal, A hauteur ; une seule lecture par matière, aucune image de hauteur à part. La hauteur est retrouvée en intégrant la carte de normales
# (elle dit donc exactement la même chose qu'elle), l'occlusion en découle. python3 ormh.py <dossier> écrit les images, relief.json (creux réel en mm, coupure en m) et contrôle.jpg.
import bpy  # noqa: F401  (ouvre bmesh aux modules partagés)
import json
import os
import sys

import numpy as np
from matieres import N, bruit, marche, normale, teinte

# creux réel du relief (mm) et distance de coupure de la parallaxe (m) ; absent : pas de parallaxe, la normale suffit
RELIEF = {'pneu': (7.0, 6), 'skai': (1.2, 3), 'garniture': (1.2, 3), 'moquette': (4.0, 4), 'bache': (1.5, 5), 'bois': (1.5, 5), 'gaine': (1.5, 2), 'fonte': (.8, 4), 'terre': (12.0, 12),
          'tole_larmee': (3.0, 7), 'caisse_bois': (9.0, 10), 'brique': (10.0, 14), 'tole_ondulee': (18.0, 20), 'laterite': (30.0, 15)}


def integrer(n):
    """Frankot-Chellappa : normales xy (0 à 1, raccordables) → hauteur 0 à 1, au sens des moindres carrés."""
    x, y = (n[..., 0] - .5) * 2, (n[..., 1] - .5) * 2
    z = np.sqrt(np.clip(1 - x * x - y * y, .05, 1))
    p, q = np.fft.fft2(-x / z), np.fft.fft2(-y / z)
    u, v = np.meshgrid(np.fft.fftfreq(n.shape[1]) * 2 * np.pi, np.fft.fftfreq(n.shape[0]) * 2 * np.pi)
    d = np.sin(u) ** 2 + np.sin(v) ** 2                               # différences centrées, comme normale()
    d[d < 1e-9] = 1e9
    h = np.fft.ifft2((-1j * np.sin(u) * p - 1j * np.sin(v) * q) / d).real
    return h


def cadrer(h):
    a, b = np.percentile(h, (.5, 99.5))
    return np.clip((h - a) / (b - a), 0, 1) if b - a > 1e-6 else np.full(h.shape, .5)


def adoucir(h, s):
    f = np.hypot(*np.meshgrid(np.fft.fftfreq(h.shape[1]) * h.shape[1], np.fft.fftfreq(h.shape[0]) * h.shape[0]))
    return np.fft.ifft2(np.fft.fft2(h) * np.exp(-2 * (np.pi * s * f / h.shape[0]) ** 2)).real


def occlusion(h, force=1.0):
    """Un creux est d'autant plus sombre qu'il passe sous la moyenne de son voisinage, à trois échelles."""
    o = sum(np.clip(adoucir(h, s) - h, 0, 1) * k for s, k in ((3, .9), (9, .8), (27, .6)))
    return np.clip(1 - o * force * 1.6, .25, 1)


def emballer(n, ru, me, h=None, force=1.0):
    h = cadrer(integrer(n) if h is None else h)
    plat = float(np.std(n)) < 1e-4
    h = np.full(h.shape, .5) if plat else h
    f = lambda x: np.broadcast_to(np.asarray(x, float), (n.shape[0], n.shape[1]))
    return np.stack([np.ones(h.shape) if plat else occlusion(h, force), f(ru), f(me), h], -1)


# ---------------------------------------------------------------- surfaces du monde : la hauteur est dessinée, le reste en vient
def monde():
    y, x = np.mgrid[0:N, 0:N] / N
    R = {}
    # tôle larmée : larmes croisées à 45 degrés
    h = np.zeros((N, N))
    for a, (dx, dy) in ((1, (0, 0)), (-1, (.5, .5))):
        u, v = (x * 8 + dx) % 1 - .5, (y * 8 + dy) % 1 - .5
        s, t = (u + a * v) / 2 ** .5, (v - a * u) / 2 ** .5
        h = np.maximum(h, 1 - marche(np.hypot(s / .40, t / .095), .75, 1.05))
    use = bruit(8101, 1, 9)
    R['tole_larmee'] = teinte(.45 + h * .18 + use * .06, 0x3C3B38, 0x6A6762, 0x97938B), h + bruit(8102, 30, 200) * .015, np.clip(.62 - .22 * h + .05 * use, .2, .95), np.clip(.75 + .2 * h, 0, 1)
    # caisse militaire : trois planches, veine, têtes de clous
    p = (y * 3) % 1
    joint = marche(np.minimum(p, 1 - p), .012, .045)
    r = np.floor(y * 3)
    veine = bruit(8111, 6, 220, 9, 1)
    clou = np.zeros((N, N))
    for cx in (.06, .94):
        for cy in (.25, .75):
            clou = np.maximum(clou, 1 - marche(np.hypot(x - cx, (p - cy) / 3), .007, .011))
    h = joint * (.80 + .06 * np.sin(r * 2.1)) + veine * .022 * joint - .10 * clou
    c = teinte(.45 + veine * .10 + .07 * np.sin(r * 5) + bruit(8112, 0, 6) * .06, 0x2C311D, 0x4A5230, 0x67704A) * (.35 + .65 * joint[..., None])
    c = c * (1 - clou[..., None] * .7) + clou[..., None] * .7 * np.array([.30, .20, .14])
    R['caisse_bois'] = c, h, np.clip(.78 + veine * .03 - .2 * clou, .3, 1), clou * .6
    # brique de terre cuite, joints creux, faces éclatées
    yb = y * 8
    xb = (x * 4 + (np.floor(yb) % 2) * .5)
    u, v = xb % 1, yb % 1
    b = marche(np.minimum(np.minimum(u, 1 - u) * 2, np.minimum(v, 1 - v)), .05, .13)
    k = np.sin((np.floor(xb) % 4) * 12.9898 + np.floor(yb) * 78.233) * 43758.5453 % 1
    ecl = marche(bruit(8121, 3, 30), 1.1, 2.2) * b
    h = b * (.78 + .16 * k) - .30 * ecl + bruit(8122, 20, 180) * .03
    c = teinte(.30 + .40 * k + bruit(8123, 2, 40) * .08, 0x5E2B1A, 0x8E4527, 0xB4683F) * b[..., None] + (1 - b[..., None]) * teinte(.5 + bruit(8124, 10, 120) * .15, 0x7B6E5E, 0x9C8E7B, 0xB5A995)
    R['brique'] = c * (1 - .25 * ecl[..., None]), h, np.clip(.90 + bruit(8125, 20, 200) * .03, .5, 1), 0.0
    # tôle ondulée galvanisée, rouille dans les creux
    o = .5 + .5 * np.cos(2 * np.pi * x * 8)
    ro = marche(bruit(8131, 1, 14, 1, .35) * .6 + (1 - o) * .9, .55, 1.6)
    R['tole_ondulee'] = teinte(.5 + bruit(8132, 2, 60) * .12, 0x7E817F, 0x9FA19E, 0xBBBCB7) * (1 - ro[..., None]) + ro[..., None] * teinte(.5 + bruit(8133, 4, 90) * .18, 0x3E1D10, 0x6E3A1E, 0x9A5A30), o + bruit(8134, 20, 160) * .008, .42 + .46 * ro, .85 * (1 - ro)
    # latérite : ornières molles, gravillons enchâssés, croûte fendillée
    g = bruit(8141, 24, 70)
    gr = marche(g, 1.0, 1.7)
    cr = 1 - marche(np.abs(bruit(8142, 3, 16)), 0, .10)
    h = .45 + bruit(8143, 0, 4) * .12 + gr * .28 - cr * .18 + bruit(8144, 40, 220) * .02
    R['laterite'] = teinte(.45 + bruit(8145, 0, 7) * .10 + gr * .18 - cr * .22, 0x5C2A15, 0x93502C, 0xBE8354), h, np.clip(.93 - .08 * gr, .6, 1), 0.0
    return {n: (np.clip(c, 0, 1), cadrer(h), np.clip(np.broadcast_to(ru, (N, N)), .04, 1), np.broadcast_to(me, (N, N))) for n, (c, h, ru, me) in R.items()}


def decaler(uv, vue, h, creux):
    """La parallaxe du jeu : une lecture de hauteur, décalage limité par l'inclinaison. uv (…,2), vue en repère tangent (vers l'œil), creux en part de tuile."""
    v = vue / np.linalg.norm(vue, axis=-1, keepdims=True)
    return uv + v[..., :2] / (v[..., 2:3] + .42) * ((h - 1.0) * creux)[..., None]


def main(d):
    import peintures
    from tole import MATIERES
    from PIL import Image
    os.makedirs(d, exist_ok=True)
    F, J = {}, {}
    for n, (c, nm, ru, me) in zip(MATIERES, peintures.toutes()):
        F[n] = c, nm, emballer(nm, ru, me, force=1.0 if n in RELIEF else .3)
    for n, (c, h, ru, me) in monde().items():
        nm = normale(h * 14)
        F[n] = c, nm, emballer(nm, ru, me, h)
    for n, (c, nm, t) in F.items():
        s = lambda a, k: Image.fromarray((np.clip(a, 0, 1)[::-1] * 255 + .5).astype(np.uint8), k)
        s(t, 'RGBA').save('%s/%s_ormh.png' % (d, n))
        s(c, 'RGB').save('%s/%s_couleur.png' % (d, n))
        s(np.concatenate([nm, np.ones((*nm.shape[:2], 1))], -1), 'RGB').save('%s/%s_normale.png' % (d, n))
        J[n] = dict(creux_mm=RELIEF[n][0], coupure_m=RELIEF[n][1]) if n in RELIEF else dict(creux_mm=0, coupure_m=0)
    json.dump(J, open(d + '/relief.json', 'w'), indent=1)
    # contrôle : la hauteur redonne-t-elle la normale ? se raccorde-t-elle ?
    for n, (c, nm, t) in F.items():
        h = t[..., 3]
        if h.std() < 1e-3:
            continue
        g = (np.roll(h, 1, 1) - np.roll(h, -1, 1)).ravel()
        r = np.corrcoef(g, (nm[..., 0] - .5).ravel())[0, 1]
        saut = np.abs(h[:, 0] - h[:, -1]).mean() / max(1e-6, np.abs(np.diff(h, axis=1)).mean())
        print('%-14s accord %.3f  raccord %.2f  occlusion %.2f à %.2f' % (n, r, saut, t[..., 0].min(), t[..., 0].max()), '' if abs(r) > .8 and saut < 1.6 else '  A VOIR')


if __name__ == '__main__':
    main(sys.argv[1])
