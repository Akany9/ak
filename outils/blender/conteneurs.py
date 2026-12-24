# Conteneurs militaires de 1987 : huit coffres ouvrants et ce qu'ils contiennent. Écrit assets/conteneurs/conteneurs.wrar (même format que les armes), coeur/data/conteneurs_1987.json (charnières, ancres, masses, garnitures), un .blend et un .glb par conteneur.
# python3 conteneurs.py -- [--sortie f.wrar] [--fiches f.json] [--blend f.blend] [--glb dossier]     ARMES_PHOTOS=<dossier de photos.sh>
# Cotes, masses, contenances et inscriptions DÉCLARÉES : ordre de grandeur de matériels courants, aucune caisse précise n'est copiée. Repère et unités : volumes.py.
import json
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import numpy as np
from mathutils import Matrix, Vector

import formes
import volumes
from volumes import Volume, occulteur, rot

formes.MATIERES[:] = volumes.MATIERES                                # avant matieres et armes, qui partagent cette liste
formes.GENRE.clear()
formes.GENRE.update(volumes.GENRE)
import armes
import matieres
from matieres import N, bruit, centre, photo, teinte

BUDGET = (10000, 4100, 1100)                                          # triangles par conteneur et par niveau, DÉCLARÉ : la moitié d'une arme longue
VERS_DROITE, DOS = ((1, 0, 0), (0, 0, -1)), ((0, 1, 0), (0, 0, -1))   # (canon, haut) d'une arme posée à plat, d'une arme debout
POSE = ((0, 0, 1), (0, 1, 0))


# ------------------------------------------------------------------------------------------------ matières
def scan(nom, teintes, contraste, rug, d_rug, force=1.0, part=0.0, metal=0.0, tourner=False, ecaille=None):
    """Photo CC0 ramenée aux teintes voulues ; ecaille : la carte de métal de la photo dit où la peinture est partie."""
    c, n, r = [photo(nom, s) for s in ('diff', 'nor_gl', 'rough')]
    if c is None:
        return None
    if tourner:                                                      # fibres remises à l'horizontale ; la normale tourne avec l'image
        c, r = np.rot90(c), np.rot90(r)
        n = np.rot90(n)
        n = np.stack([1 - n[..., 1], n[..., 0], n[..., 2]], -1)
    m = photo(nom, 'metal') if ecaille else None
    l = c @ [0.3, 0.59, 0.11]
    if m is not None:
        m = np.clip(m[..., 0] * 1.4, 0, 1) * 0.7
        l = np.where(m > 0.2, np.median(l[m < 0.2]), l)
    q = teinte(0.5 + np.clip(centre(l), -3, 3) * contraste, *teintes)
    q = q * (1 - part) + part * c * (q.mean((0, 1)) / np.maximum(c.mean((0, 1)), 1e-3))
    if m is not None:
        q = q * (1 - m[..., None]) + m[..., None] * (c @ [0.3, 0.59, 0.11])[..., None] * np.array(ecaille)
    return np.clip(q, 0, 1), 0.5 + (n[..., :2] - 0.5) * force, np.clip(rug + np.clip(centre(r[..., 0]), -3, 3) * d_rug, 0.05, 0.95), metal


SCANS = {   # matière : photo, teintes DÉCLARÉES, contraste, rugosité, écart, relief, part de la couleur d'origine, métal
    'pin': dict(nom='Wood092', teintes=(0x9A7B4F, 0xC9AE7F, 0xE4D0A6), contraste=0.17, rug=0.72, d_rug=0.05, force=1.5, part=0.25, tourner=True),
    'bois_olive': dict(nom='Wood049', teintes=(0x32351F, 0x4B4E31, 0x606342), contraste=0.13, rug=0.66, d_rug=0.05, force=0.9),
    'bois_brun': dict(nom='Wood049', teintes=(0x3A2A1A, 0x60482E, 0x856A47), contraste=0.17, rug=0.74, d_rug=0.05, force=1.2, part=0.2),
    'tole_olive': dict(nom='green_metal_rust', teintes=(0x2F3621, 0x424B2D, 0x565F3B), contraste=0.09, rug=0.52, d_rug=0.05, force=1.0, part=0.25),
    'tole_grise': dict(nom='PaintedMetal002', teintes=(0x565B59, 0x6E7370, 0x858A86), contraste=0.09, rug=0.5, d_rug=0.06, ecaille=(0.55, 0.52, 0.5)),
    'tole_pale': dict(nom='PaintedMetal012', teintes=(0x8E8B74, 0xAAA78D, 0xBEBBA3), contraste=0.07, rug=0.58, d_rug=0.05, ecaille=(0.72, 0.62, 0.5)),
    'blindage': dict(nom='Metal046B', teintes=(0x23292B, 0x333B3D, 0x454E50), contraste=0.1, rug=0.45, d_rug=0.05, force=1.2),
    'acier': dict(nom='Metal009', teintes=(0x5C5C5C, 0x7B7B7A, 0x999998), contraste=0.13, rug=0.42, d_rug=0.05, metal=1.0),
    'laiton': dict(nom='Metal007', teintes=(0x7D5E2B, 0xB18D47, 0xD6B56C), contraste=0.17, rug=0.32, d_rug=0.06, force=0.7, part=0.25, metal=1.0),
    'caoutchouc': dict(nom='Plastic006', teintes=(0x111111, 0x1B1B1A, 0x272726), contraste=0.12, rug=0.86, d_rug=0.03),
    'sangle': dict(nom='Fabric019', teintes=(0x2C351C, 0x46522D, 0x606D42), contraste=0.18, rug=0.9, d_rug=0.03, force=1.4),
    'toile': dict(nom='Fabric019', teintes=(0x4A4B30, 0x67673F, 0x827F56), contraste=0.13, rug=0.92, d_rug=0.02, force=1.2),
    'carton': dict(nom='Cardboard004', teintes=(0x8A6B42, 0xB08C5C, 0xC9A878), contraste=0.09, rug=0.86, d_rug=0.03, part=0.15),
    'cuir': dict(nom='Leather026', teintes=(0x25150C, 0x452A18, 0x643F24), contraste=0.16, rug=0.55, d_rug=0.06, force=1.2),
    'plastique': dict(nom='Plastic006', teintes=(0x20231C, 0x2E3228, 0x3E4336), contraste=0.12, rug=0.5, d_rug=0.05),
    'rouille': dict(nom='Rust004', teintes=(0x2A130A, 0x5A2D16, 0x8A4D26), contraste=0.18, rug=0.86, d_rug=0.04, force=1.3, part=0.4),
}


def matiere(nom):
    if nom == 'usure':
        return matieres.usure(), np.full((N, N, 2), 0.5), np.full((N, N), 0.5), 0.0
    if nom in SCANS:
        x = scan(**SCANS[nom])
        if x is not None:
            return x
    g = 7000 + 10 * volumes.M[nom]
    fin, large = bruit(g, 60, 256), bruit(g + 1, 0, 5)
    plat = lambda a, b, c, r, h=0.1, me=0.0: (teinte(0.5 + fin * 0.1 + large * 0.1, a, b, c), fin * h, np.clip(r + fin * 0.03, 0, 1), me)
    if nom == 'mousse':                                              # alvéoles ouvertes de mousse de polyuréthane
        t = matieres.marche(bruit(g + 2, 24, 70), 0.9, 1.9)
        return teinte(0.55 + large * 0.07 + fin * 0.06 - t * 0.4, 0x3E4143, 0x676B6D, 0x82878A), fin * 0.15 - t * 0.9, np.full((N, N), 0.95), 0.0
    if nom == 'culots':                                              # cartouches debout dans leur carton : 6 × 6 culots de laiton, jamais modélisés un par un
        y, x = np.mgrid[0:N, 0:N] / N * 6 % 1 - 0.5
        r = np.hypot(x, y)
        d, am, go = matieres.marche(-r, -0.47, -0.44), matieres.marche(-r, -0.19, -0.17), matieres.marche(-np.abs(r - 0.4), -0.05, -0.02)
        c = teinte(0.55 + large * 0.12 + fin * 0.05, 0x6E5226, 0xA98540, 0xD2B067) * (1 - 0.45 * go[..., None])
        c = c * (1 - am[..., None]) + am[..., None] * teinte(0.5 + fin * 0.1, 0x6A3B22, 0x8E5433, 0xAE7148)
        return c * d[..., None] + (1 - d[..., None]) * 0.02, d * 3.0 - go * 1.0 - am * 0.4, 0.34 + 0.4 * (1 - d), 0.7
    if nom == 'bande':                                               # bande de mitrailleuse repliée : 8 cartouches couchées par tuile et leurs maillons
        y, x = np.mgrid[0:N, 0:N] / N
        k = x * 8 % 1 - 0.5
        e = np.where(y < 0.62, 0.43, np.where(y < 0.7, 0.43 - (y - 0.62) * 1.8, np.maximum(0.02, 0.27 * np.sqrt(np.clip((0.98 - y) / 0.26, 0, 1)))))
        d = matieres.marche(e - np.abs(k), 0.0, 0.03)
        b = np.sqrt(np.clip(1 - (k / np.maximum(e, 1e-3)) ** 2, 0, 1)) * d
        ma = matieres.marche(-np.abs(y - 0.33), -0.17, -0.155) * (np.abs(k) < 0.49)
        c = np.where((y > 0.7)[..., None], teinte(0.5 + fin * 0.08, 0x6B3B22, 0x9A5C38, 0xBD7F55), teinte(0.5 + fin * 0.08 + large * 0.1, 0x7A5C2A, 0xAE8A44, 0xD0AE64)) * (0.35 + 0.65 * b[..., None])
        c = c * (1 - ma[..., None]) + ma[..., None] * teinte(0.5 + fin * 0.1, 0x26282A, 0x3A3D3F, 0x54575A)
        return c * np.maximum(d, ma)[..., None] + 0.012, b * 7.0 + ma * 1.2, 0.36 + 0.4 * (1 - np.maximum(d, ma)), 0.6
    return {'encre': lambda: plat(0x14140F, 0x1D1D18, 0x292922, 0.8), 'jaune': lambda: plat(0x8F7416, 0xBD9722, 0xD3AE38, 0.7), 'rouge': lambda: plat(0x6A1610, 0x8E2219, 0xA83A2D, 0.68), 'blanc': lambda: plat(0xA9A694, 0xC6C3B1, 0xDAD7C7, 0.74)}.get(nom, lambda: plat(0x6B6B66, 0x85857F, 0x9D9D96, 0.7))()


def couches():
    r = []
    for n in volumes.MATIERES:
        c, h, ru, me = matiere(n)
        r.append((np.clip(c, 0, 1), h if h.ndim == 3 else matieres.normale(h), np.clip(np.broadcast_to(ru, (N, N)), 0, 1), float(me), volumes.GENRE.get(n, 5)))
    return r


# ------------------------------------------------------------------------------------------------ outils communs
class Coffre:
    """Un conteneur : volumes par pièce (corps, ouvrant, plateau), charnière et ancres."""
    def __init__(self, ident, nom, archetype, dim, masse, **k):
        self.id, self.nom, self.archetype, self.dim, self.masse = ident, nom, archetype, dim, masse
        self.p, self.axe, self.course, self.plateau = (0, 0, 0), (1, 0, 0), 0.0, None
        self.ancres, self.divers = [], k

    def charniere(self, p, axe, degres):
        self.p, self.axe, self.course = p, axe, math.radians(degres)

    def ancre(self, p, sens=POSE, appui=(0, -1, 0), genre='objet', plateau=False, chargeur=False):
        """appui : quel point de la boîte englobante du contenu vient sur l'ancre, par axe (−1 bas, 0 milieu, 1 haut ; 2 en hauteur : l'axe du canon). genre : ce qui y entre."""
        self.ancres.append(dict(nom='loot_anchor_%02d' % (len(self.ancres) + 1), p=[round(v / 1000, 4) for v in p], avant=[round(v, 5) for v in sens[0]], haut=[round(v, 5) for v in sens[1]], appui=list(appui), genre=genre, plateau=plateau, chargeur=chargeur))


def planches(v, x0, x1, y0, y1, z0, z1, mat, fil, sur, n, jeu=2.0, ch=2.5):
    """n planches côte à côte le long de l'axe `sur`."""
    b = {'x': (x0, x1), 'y': (y0, y1), 'z': (z0, z1)}
    n = n if v.n < 2 else 1
    a, c = b[sur]
    l = (c - a + jeu) / n
    for i in range(n):
        q = dict(b)
        q[sur] = (a + i * l, a + (i + 1) * l - jeu)
        v.pave(*q['x'], *q['y'], *q['z'], mat, fil, ch)


def caisse_bois(v, w, L, P, y0, yb, H, ep, mat, nh=2, nc=3, tasseaux=()):
    """Caisse de planches : corps v de y0 à yb, couvercle w jusqu'à H ; dehors peint, dedans en pin brut clair."""
    x, z, e = L / 2, P / 2, ep - 6
    for s in (-1, 1):
        planches(v, -x, x, y0, yb, s * z, s * (z - e), mat, 'x', 'y', nh)
        planches(v, s * x, s * (x - e), y0, yb, -z + e, z - e, mat, 'z', 'y', nh)
        v.pave(-x + e, x - e, y0 + 6, yb - 4, s * (z - e), s * (z - ep), 'pin', 'x', 1)
        v.pave(s * (x - e), s * (x - ep), y0 + 6, yb - 4, -z + ep, z - ep, 'pin', 'z', 1)
    planches(v, -x + ep, x - ep, y0 + 2, y0 + ep, -z + ep, z - ep, 'pin', 'x', 'z', nc)
    planches(w, -x - 2, x + 2, yb + 1, H, -z - 2, z + 2, mat, 'x', 'z', nc)
    w.pave(-x + ep + 3, x - ep - 3, yb - 5, yb + 1, -z + ep + 3, z - ep - 3, 'pin', 'x', 1)
    for q in tasseaux:
        for s in (-1, 1):
            v.pave(q - 32, q + 32, y0, yb - 1, s * z, s * (z + 16), mat, 'y', 3)
        w.pave(q - 32, q + 32, H, H + 16, -z - 2, z + 2, mat, 'z', 3)
        v.pave(q - 32, q + 32, 0, y0, -z, z, 'bois_brun', 'z', 3)


def encoches(z0, z1, y0, y1, trous, v):
    """Contour (z, y) d'une cale : pour chaque (z, y de l'axe, rayon), un berceau en U ouvert vers le haut."""
    P = [(z0, y0), (z1, y0), (z1, y1)]
    k = (7, 4, 2)[v.n]
    for z, y, r in sorted(trous, reverse=True):
        P += [(z + r, y1)] + [(z + r * math.cos(math.pi * i / k), y - r * math.sin(math.pi * i / k)) for i in range(k + 1)] + [(z - r, y1)]
    return P + [(z0, y1)]


def fleches(v, x, y, z, h):
    """Deux flèches « haut » au pochoir, face avant."""
    if v.n == 0:
        for s in (-1, 1):
            q = x + s * h * 0.42
            v.panneau([(q - h * 0.1, y - h / 2, z), (q + h * 0.1, y - h / 2, z), (q + h * 0.1, y + h * 0.1, z), (q - h * 0.1, y + h * 0.1, z)], 'encre')
            v.panneau([(q - h * 0.28, y + h * 0.1, z), (q + h * 0.28, y + h * 0.1, z), (q, y + h / 2, z)], 'encre')


def danger(v, o, droite, haut, c, mat='rouge'):
    """Losange d'explosif : cadre de couleur, éclat stylisé."""
    if v.n > 1:
        return
    o, d, u = Vector(o), Vector(droite), Vector(haut)
    n = d.cross(u) * 0.6
    los = lambda r, k: v.panneau([o - u * r + n * k, o + d * r + n * k, o + u * r + n * k, o - d * r + n * k], ('blanc', mat, 'encre')[k])
    los(c * 0.62, 0)
    los(c * 0.56, 1)
    if v.n == 0:
        P = [(math.cos(a) * r, math.sin(a) * r) for i in range(14) for a, r in [(2 * math.pi * i / 14, c * (0.26 if i % 2 else 0.12))]]
        for i in range(0, 14):
            a, b = P[i], P[(i + 1) % 14]
            q = o + u * c * 0.08 + n * 2
            v.panneau([q, q + d * a[0] + u * a[1], q + d * b[0] + u * b[1]], 'encre')
        v.panneau([o + d * -c * 0.2 - u * c * 0.26 + n * 2, o + d * c * 0.2 - u * c * 0.26 + n * 2, o + d * c * 0.2 - u * c * 0.2 + n * 2, o - d * c * 0.2 - u * c * 0.2 + n * 2], 'encre')


# ------------------------------------------------------------------------------------------------ les huit conteneurs
def caisse_armes(n):
    L, P, y0, yb, H, ep = 1360, 600, 30, 268, 292, 20
    c = Coffre('caisse_armes', "caisse d'armes longues", 'TopLidChest', (L + 80, H + 16, P + 32), 24, prend='arme longue')
    v, w = Volume(n, 11), Volume(n, 12)
    caisse_bois(v, w, L, P, y0, yb, H, ep, 'bois_olive', 2, 3, (-470, 0, 470))
    v.pave(-655, 655, y0 + ep, y0 + ep + 7, -275, 275, 'mousse', ch=2)
    t, s, y, z0 = math.radians(30), 122.0, y0 + ep + 8, 268.0        # quatre fusils couchés en écailles, 30° : chacun montre son flanc
    dents = [(z0 + 8, y)]
    for k in range(4):
        dents += [(z0 - s * k, y + 6), (z0 - s * (k + 1) + 2, y + 6 + s * math.tan(t))]
    dents = dents + [(z0 - 4 * s, y)]
    for x, e in ((-430, 34), (-60, 30), (380, 34)):
        v.profil(dents, x - e / 2, x + e / 2, 'zy', 'pin', 'z')
        if n == 0:
            for k in range(4):                                       # bande de feutre sous chaque arme
                a, b = Vector((0, y + 7, z0 - s * k - 6)), Vector((0, y + 5 + s * math.tan(t), z0 - s * (k + 1) + 8))
                v.panneau([(x - e / 2, a.y, a.z), (x + e / 2, a.y, a.z), (x + e / 2, b.y, b.z), (x - e / 2, b.y, b.z)], 'mousse')
    for q in (-560, 560):                                            # cales de mousse aux bouts, sangles vertes au couvercle
        v.pave(q - 50, q + 50, y, y + 46, -272, 272, 'mousse', ch=6)
    for q in (-300, 300):
        w.pave(q - 22, q + 22, yb - 8, yb - 5, -250, 250, 'sangle', 'z', 0.8)
        v.pave(q - 22, q + 22, 90, yb - 2, -P / 2 + ep, -P / 2 + ep + 3, 'sangle', 'y', 0.8)
        w.pave(q - 80, q + 80, yb - 30, yb - 8, -210, 210, 'mousse', ch=5)
    for sx in (-L / 2, L / 2):
        v.corde(sx, 185, 0)
        v.pave(sx, sx * (1 + 16 / abs(sx)), y0, yb - 1, -P / 2, -P / 2 + 60, 'bois_olive', 'y', 3)
        v.pave(sx, sx * (1 + 16 / abs(sx)), y0, yb - 1, P / 2 - 60, P / 2, 'bois_olive', 'y', 3)
    for q in (-250, 250):
        v.grenouillere(q, yb, P / 2)
        w.pave(q - 13, q + 13, yb + 3, yb + 14, P / 2 + 2, P / 2 + 10, 'acier', ch=1)
    for q in (-470, 0, 470):
        v.charniere(q + 60, yb, -P / 2 - 5, 70)
        w.pave(q + 32, q + 88, yb + 4, yb + 20, -P / 2 - 6, -P / 2 - 2, 'acier', ch=1)
    v.texte('7,62 MM', 52, (-245, 128, P / 2), (1, 0, 0), (0, 1, 0), 'encre')
    v.texte('4', 74, (120, 128, P / 2), (1, 0, 0), (0, 1, 0), 'encre')
    fleches(v, 575, 150, P / 2, 80)
    w.texte('7,62 MM  x 4', 62, (-235, H, 40), (1, 0, 0), (0, 0, -1), 'encre')
    w.panneau([(150, H, -60), (330, H, -60), (330, H, -170), (150, H, -170)][::1], 'blanc') if n == 0 else None
    c.charniere((0, yb, -P / 2 - 5), (1, 0, 0), -112)
    h = (0, math.sin(t), -math.cos(t))
    for k in range(4):
        c.ancre((-20, y + 7 + 100 * math.sin(t), z0 - s * k - 100 * math.cos(t)), ((1, 0, 0), h), (1, 0, 0), 'arme longue')
    return c, [v, w, None]


def boite_munitions(n):
    L, P, yb, H, e = 372, 198, 212, 246, 4
    c = Coffre('boite_munitions', 'boîte à munitions métallique', 'TopLidChest', (L + 22, H + 16, P + 10), 3.2, prend='munitions')
    v, w = Volume(n, 21), Volume(n, 22)
    x, z = L / 2, P / 2
    for s in (-1, 1):
        v.pave(-x, x, 0, yb, s * z, s * (z - 2), 'tole_olive', ch=0.6, sans='z' if s > 0 else 'Z')
        v.pave(-x + 2, x - 2, 4, yb, s * (z - 2), s * (z - e), 'tole_pale', ch=0.4)
        v.pave(s * x, s * (x - 2), 0, yb, -z + 2, z - 2, 'tole_olive', ch=0.6, sans='x' if s > 0 else 'X')
        v.pave(s * (x - 2), s * (x - e), 4, yb, -z + e, z - e, 'tole_pale', ch=0.4)
        v.pave(-x + 30, x - 30, 34, 38, s * z, s * (z + 3.5), 'tole_olive', ch=1.6)              # nervures embouties
        v.pave(-x + 30, x - 30, 168, 172, s * z, s * (z + 3.5), 'tole_olive', ch=1.6)
        for q in (-1, 1):
            v.pave(q * (x - 30), q * (x - 34), 34, 172, s * z, s * (z + 3.5), 'tole_olive', ch=1.6)
    v.pave(-x, x, 0, 2, -z, z, 'tole_olive', ch=0.6)
    v.pave(-x + 2, x - 2, 2, 5, -z + 2, z - 2, 'tole_pale', ch=0.4)
    for s in (-1, 1):                                                # couvercle emboîtant, joint de caoutchouc au fond
        w.pave(-x - 3, x + 3, yb - 14, H, s * (z + 3), s * (z + 1), 'tole_olive', ch=0.6)
        w.pave(s * (x + 3), s * (x + 1), yb - 14, H, -z - 1, z + 1, 'tole_olive', ch=0.6)
        w.pave(-x + 4, x - 4, H - 10, H - 3, s * (z - 2), s * (z - 14), 'caoutchouc', ch=2)
        w.pave(s * (x - 2), s * (x - 14), H - 10, H - 3, -z + 14, z - 14, 'caoutchouc', ch=2)
    w.pave(-x - 3, x + 3, H - 2, H, -z - 3, z + 3, 'tole_olive', ch=0.8)
    w.pave(-x + 14, x - 14, H - 3.4, H - 2, -z + 14, z - 14, 'tole_pale', ch=0)
    w.pave(-x + 40, x - 40, H, H + 3, -z + 30, z - 30, 'tole_olive', ch=1.6)
    for q in (-62, 62):
        w.pave(q - 9, q + 9, H + 3, H + 12, -9, 9, 'acier', ch=1)
    w.tige([(-62, H + 9, 0), (-58, H + 12, 0), (58, H + 12, 0), (62, H + 9, 0)] if n else [(-62, H + 7, 0), (-56, H + 13, 0), (-40, H + 14, 0), (40, H + 14, 0), (56, H + 13, 0), (62, H + 7, 0)], 4, 'acier', 8)
    v.pave(x, x + 5, yb - 92, yb - 24, -26, 26, 'acier', ch=1)       # verrou à levier sur le petit côté opposé à la charnière
    v.pave(x + 5, x + 13, yb - 84, yb - 30, -19, 19, 'acier', ch=2)
    v.tige([(x + 9, yb - 34, -15), (x + 11, yb - 2, -15), (x + 11, yb - 2, 15), (x + 9, yb - 34, 15)], 2.4, 'acier', 6)
    w.pave(x + 3, x + 9, yb - 6, yb + 4, -13, 13, 'acier', ch=1)
    for q in (-55, 55):
        v.charniere(-x - 5, yb - 4, q, 46, 'z')
        w.pave(-x - 6, -x - 3, yb - 4, yb + 16, q - 23, q + 23, 'acier', ch=0.6)
    v.texte('7,62 MM', 34, (-20, 124, z), (1, 0, 0), (0, 1, 0), 'jaune')
    v.texte('CARTRIDGES', 20, (-20, 84, z), (1, 0, 0), (0, 1, 0), 'jaune')
    v.texte('7,62 MM', 34, (20, 124, -z), (-1, 0, 0), (0, 1, 0), 'jaune')
    c.charniere((-x - 5, yb - 4, 0), (0, 0, 1), 110)
    for s in (-1, 1):
        c.ancre((s * 90, 5, 0), genre='munitions')
    return c, [v, w, None]


def caisse_explosifs(n):
    L, P, y0, yb, H, ep = 460, 340, 22, 196, 214, 17
    c = Coffre('caisse_explosifs', "caisse d'explosifs et de grenades", 'TopLidChest', (L + 80, H + 16, P + 32), 7.5, prend='engin')
    v, w = Volume(n, 31), Volume(n, 32)
    caisse_bois(v, w, L, P, y0, yb, H, ep, 'bois_olive', 2, 2, (-165, 165))
    x, z, f = L / 2 - ep, P / 2 - ep, y0 + ep
    v.pave(-x, x, f, f + 9, -z, z, 'mousse', ch=2)
    for q in (-1, 1):                                                # croisillons : 3 × 2 alvéoles
        v.pave(q * x / 3 - 5, q * x / 3 + 5, f + 9, f + 104, -z, z, 'pin', 'z', 1.5)
    v.pave(-x, x, f + 9, f + 101, -5, 5, 'pin', 'x', 1.5)
    w.pave(-x + 8, x - 8, yb - 17, yb - 5, -z + 8, z - 8, 'mousse', ch=4)
    for sx in (-L / 2, L / 2):
        v.corde(sx, 150, 0, 120, 50)
        danger(v, (sx, 74, 0), (0, 0, -1 if sx > 0 else 1), (0, 1, 0), 70)
    v.grenouillere(0, yb, P / 2, 62)
    w.pave(-13, 13, yb + 3, yb + 13, P / 2 + 2, P / 2 + 10, 'acier', ch=1)
    for q in (-90, 90):
        v.charniere(q, yb, -P / 2 - 5, 60)
        w.pave(q - 28, q + 28, yb + 4, yb + 16, -P / 2 - 6, -P / 2 - 2, 'acier', ch=1)
    if n < 2:                                                        # filet rouge tout autour, losange et mot sur la face et le dessus
        for a, b in ((-L / 2, -199), (-131, 131), (199, L / 2)):
            v.panneau([(a, 44, P / 2), (b, 44, P / 2), (b, 58, P / 2), (a, 58, P / 2)], 'rouge')
    danger(v, (-82, 122, P / 2), (1, 0, 0), (0, 1, 0), 78)
    v.texte('PERIGO', 26, (66, 82, P / 2), (1, 0, 0), (0, 1, 0), 'rouge')
    danger(w, (-60, H, 0), (1, 0, 0), (0, 0, -1), 150)
    w.texte('EXPLOSIVOS', 24, (60, H, 122), (1, 0, 0), (0, 0, -1), 'rouge')
    c.charniere((0, yb, -P / 2 - 5), (1, 0, 0), -112)
    for s in (1, -1):
        for q in (-1, 0, 1):
            c.ancre((q * (2 * x / 3), f + 9, s * (z + 5) / 2), ((0, 1, 0), (0, 0, 1)), (0, 0, -1), 'engin')
    return c, [v, w, None]


def caisse_rpg7(n):
    L, P, y0, yb, H, ep = 1080, 520, 30, 236, 260, 19
    c = Coffre('caisse_rpg7', 'caisse de lance-roquettes', 'TopLidChest', (L + 80, H + 16, P + 32), 19, prend='lanceur')
    v, w = Volume(n, 41), Volume(n, 42)
    caisse_bois(v, w, L, P, y0, yb, H, ep, 'bois_olive', 2, 3, (-380, 0, 380))
    f, x, z = y0 + ep, L / 2 - ep, P / 2 - ep
    v.pave(-x, x, f, f + 6, -z, z, 'mousse', ch=2)
    zt, z1, z2, yt, yr = -140.0, 62.0, 172.0, f + 74, f + 58         # lanceur au fond, crosse vers soi ; roquettes tête-bêche sur deux rangs
    ouv = lambda r: lambda q: encoches(-z, z, f, f + 92, [(zt, yt, r)] + q, v)
    v.profil(ouv(26)([(z1, yr, 25), (z2, yr, 46)]), -330 - 14, -330 + 14, 'zy', 'pin', 'z')
    v.profil(encoches(-z, -30, f, f + 92, [(zt, yt, 27)], v), 296, 324, 'zy', 'pin', 'z')
    for q, r in ((-440, 46), (-190, 25), (190, 25), (440, 46)):       # tête large dehors, tube étroit vers le milieu
        v.profil(encoches(8, z, f, f + 78, [(z1, yr, r), (z2, yr, r)], v), q - 12, q + 12, 'zy', 'pin', 'z')
    v.pave(-10, 10, f, f + 100, 0, z, 'pin', 'z', 2)
    v.pave(-x, x, f, f + 60, -4, 6, 'pin', 'x', 2)
    for q in (-300, 300):
        w.pave(q - 90, q + 90, yb - 24, yb - 5, -200, 200, 'mousse', ch=5)
        w.pave(q - 22, q + 22, yb - 27, yb - 24, -200, 200, 'sangle', 'z', 0.8)
    for sx in (-L / 2, L / 2):
        v.corde(sx, 165, 0, 160, 60)
        for q in (-1, 1):
            v.pave(sx, sx * (1 + 16 / abs(sx)), y0, yb - 1, q * P / 2, q * (P / 2 - 60), 'bois_olive', 'y', 3)
        for q in (-1, 1):                                            # caisse renforcée : cornières d'acier
            v.pave(sx * (1 + 3 / abs(sx)), sx * (1 - 60 / abs(sx)), y0 + 4, y0 + 40, q * (P / 2 + 3), q * P / 2, 'acier', ch=1)
            v.pave(sx * (1 + 3 / abs(sx)), sx * (1 - 60 / abs(sx)), yb - 40, yb - 4, q * (P / 2 + 3), q * P / 2, 'acier', ch=1)
    for q in (-200, 200):
        v.grenouillere(q, yb, P / 2)
        w.pave(q - 13, q + 13, yb + 3, yb + 14, P / 2 + 2, P / 2 + 10, 'acier', ch=1)
        v.charniere(q, yb, -P / 2 - 5, 80)
        w.pave(q - 38, q + 38, yb + 4, yb + 18, -P / 2 - 6, -P / 2 - 2, 'acier', ch=1)
    v.texte('RPG-7', 42, (106, 116, P / 2), (1, 0, 0), (0, 1, 0), 'encre')
    danger(v, (-282, 118, P / 2), (1, 0, 0), (0, 1, 0), 92)
    fleches(v, 470, 140, P / 2, 70)
    w.texte('RPG-7', 80, (-190, H, 0), (1, 0, 0), (0, 0, -1), 'encre')
    danger(w, (190, H, 0), (1, 0, 0), (0, 0, -1), 190)
    c.charniere((0, yb, -P / 2 - 5), (1, 0, 0), -112)
    c.ancre((0, yt, zt), VERS_DROITE, (0, 2, 0), 'lanceur')
    for q, d in ((-320, -1), (320, 1)):                              # ogives vers les bouts de la caisse
        for zz in (z1, z2):
            c.ancre((q, yr, zz), ((d, 0, 0), (0, 1, 0)), (0, 2, 0), 'roquette')
    return c, [v, w, None]


def cantine(n):
    L, P, yb, H, e = 820, 440, 268, 344, 4
    c = Coffre('cantine', 'cantine militaire', 'TopLidChest', (L + 40, H + 6, P + 24), 13, prend='')
    v, w, p = Volume(n, 51), Volume(n, 52), Volume(n, 53)
    x, z = L / 2, P / 2
    for o, a, b in ((v, 0, yb), (w, yb + 1, H)):
        for s in (-1, 1):
            o.pave(-x, x, a, b, s * z, s * (z - 2), 'tole_olive', ch=0.7, sans='z' if s > 0 else 'Z')
            o.pave(-x + 2, x - 2, a + 3 * (o is v), b - 3 * (o is w), s * (z - 2), s * (z - e), 'tole_pale', ch=0.4)
            o.pave(s * x, s * (x - 2), a, b, -z + 2, z - 2, 'tole_olive', ch=0.7, sans='x' if s > 0 else 'X')
            o.pave(s * (x - 2), s * (x - e), a + 3 * (o is v), b - 3 * (o is w), -z + e, z - e, 'tole_pale', ch=0.4)
            for q in (-1, 1):                                        # coins d'acier rivetés
                y1, y2 = (a, a + 56) if o is v else (b - 46, b)
                o.pave(s * (x + 2.5), s * (x - 52), y1, y2, q * (z + 2.5), q * z, 'acier', ch=0.8)
                o.pave(s * (x + 2.5), s * x, y1, y2, q * z, q * (z - 52), 'acier', ch=0.8)
                o.rivets([(s * (x - 14), (y1 + y2) / 2 + 14, q * (z + 2.5)), (s * (x - 40), (y1 + y2) / 2 - 10, q * (z + 2.5))], 4, (0, 0, q))
    v.pave(-x, x, 0, 2, -z, z, 'tole_olive', ch=0.7)
    v.pave(-x + 2, x - 2, 2, 5, -z + 2, z - 2, 'tole_pale', ch=0.4)
    w.pave(-x, x, H - 2, H, -z, z, 'tole_olive', ch=0.7)
    w.pave(-x + 2, x - 2, H - 5, H - 2, -z + 2, z - 2, 'tole_pale', ch=0.4)
    v.pave(-x - 3, x + 3, yb - 16, yb, z, z + 4, 'tole_olive', ch=1.4)
    for q in (-250, 0, 250):                                         # nervures du couvercle
        w.pave(q - 18, q + 18, H, H + 5, -z + 34, z - 34, 'tole_olive', ch=2.4)
    for s in (-1, 1):
        v.anse(s * x, 190, 0)
        v.grenouillere(s * 250, yb, z + 3, 66)
        w.pave(s * 250 - 13, s * 250 + 13, yb + 3, yb + 14, z, z + 9, 'acier', ch=1)
        v.charniere(s * 230, yb, -z - 5, 90)
        w.pave(s * 230 - 44, s * 230 + 44, yb + 4, yb + 22, -z - 6, -z, 'acier', ch=1)
        v.pave(s * (x - e), s * (x - e - 12), 188, 192, -z + 10, z - 10, 'tole_pale', ch=0.6)        # cornières qui portent le plateau
    v.pave(-22, 22, yb - 62, yb - 2, z + 1, z + 5, 'acier', ch=1)
    v.tige([(0, yb - 30, z + 5), (0, yb - 26, z + 17), (0, yb - 18, z + 17), (0, yb - 14, z + 5)], 3, 'acier', 6)
    w.pave(-13, 13, yb - 40, yb + 34, z + 5, z + 8, 'acier', ch=0.8)
    a, b, y1 = x - 20, 98.0, 196.0                                   # plateau amovible, au-dessus de la moitié avant ; il monte et recule avec le couvercle
    for s in (-1, 1):
        p.pave(-a, a, y1, y1 + 56, 100 + s * b, 100 + s * (b - 3), 'tole_grise', ch=0.8)
        p.pave(s * a, s * (a - 3), y1, y1 + 56, 100 - b + 3, 100 + b - 3, 'tole_grise', ch=0.8)
    p.pave(-a + 3, a - 3, y1, y1 + 3, 100 - b + 3, 100 + b - 3, 'tole_pale', ch=0.6)
    p.pave(-2, 2, y1 + 3, y1 + 50, 100 - b + 3, 100 + b - 3, 'tole_grise', ch=0.6)
    c.plateau = (0, 128, -216)
    w.panneau([(-330, H, 150), (-200, H, 150), (-200, H, 90), (-330, H, 90)], 'blanc') if n == 0 else None
    v.panneau([(-68, 98, z), (68, 98, z), (68, 142, z), (-68, 142, z)], 'blanc') if n < 2 else None
    v.texte('KIT', 26, (0, 120, z + 0.5), (1, 0, 0), (0, 1, 0), 'encre')
    c.charniere((0, yb, -z - 5), (1, 0, 0), -108)
    for q in (-285, -95, 95, 285):
        c.ancre((q, 5, 15), VERS_DROITE, (1, 0, 0), 'divers')
    for q in (-190, 190):
        c.ancre((q, y1 + 3, 100), VERS_DROITE, (1, 0, 0), 'divers', plateau=True)
    return c, [v, w, p]


def casier(n):
    L, P, H, e, ys = 480, 480, 1850, 3, 1440
    c = Coffre('casier', "casier d'armurerie", 'HingedDoorSingle', (L, H, P + 40), 38, prend='')
    v, w = Volume(n, 61), Volume(n, 62)
    x, z = L / 2, P / 2
    for s in (-1, 1):
        v.pave(s * x, s * (x - 2), 60, H, -z, z, 'tole_grise', ch=0.8, sans='x' if s > 0 else 'X')
        v.pave(s * (x - 2), s * (x - 4), 62, H - 2, -z + 2, z - 4, 'tole_pale', ch=0.4)
        v.pave(s * x, s * (x - 26), 60, H, z - 2, z, 'tole_grise', ch=0.8)
        for q in (-1, 1):
            v.pave(s * (x - 4), s * (x - 44), 0, 60, q * (z - 4), q * (z - 44), 'tole_grise', ch=1)
    v.pave(-x, x, 60, H, -z, -z + 2, 'tole_grise', ch=0.8, sans='Z')
    v.pave(-x + 2, x - 2, 62, H - 2, -z + 2, -z + 4, 'tole_pale', ch=0.4)
    v.pave(-x, x, 60, 63, -z, z, 'tole_pale', ch=0.6)
    v.pave(-x, x, H - 3, H, -z, z, 'tole_grise', ch=0.8)
    v.pave(-x + 26, x - 26, 60, 84, z - 4, z, 'tole_grise', ch=0.8)
    v.pave(-x + 26, x - 26, H - 30, H - 3, z - 4, z, 'tole_grise', ch=0.8)
    v.pave(-x + 4, x - 4, ys, ys + 3, -z + 4, z - 12, 'tole_pale', ch=0.6)
    v.pave(-x + 4, x - 4, ys - 22, ys, z - 15, z - 12, 'tole_pale', ch=0.6)
    v.cyl((-x + 4, ys - 60, 40), (x - 4, ys - 60, 40), 10, 'acier', 10)                              # barre de penderie
    hx, hz = -140.0, -150.0                                          # crochet en U et sabot de l'arme longue, au fond à gauche
    v.pave(hx - 40, hx + 40, 760, 790, -z + 4, -z + 10, 'acier', ch=1)
    for s in (-1, 1):
        v.tige([(hx + s * 32, 775, -z + 8), (hx + s * 32, 775, hz + 6), (hx + s * 31, 779, hz + 28)], 5, 'caoutchouc', 7)
    v.pave(hx - 62, hx + 62, 63, 72, -z + 6, 0, 'caoutchouc', ch=2)
    v.pave(hx - 62, hx + 62, 72, 96, -8, 0, 'acier', ch=1.5)
    w.pave(-x + 28, x - 28, 88, H - 32, z - 2, z + 1, 'tole_grise', ch=0.8, sans='z')                 # porte : tôle, retours, doublure claire, ouïes
    w.pave(-x + 30, x - 30, 90, H - 34, z - 16, z - 14, 'tole_pale', ch=0.4)
    for s in (-1, 1):
        w.pave(s * (x - 28), s * (x - 30), 88, H - 32, z - 16, z - 2, 'tole_grise', ch=0.5)
    for y in (88, H - 34):
        w.pave(-x + 30, x - 30, y, y + 2, z - 16, z - 2, 'tole_grise', ch=0.5)
    if n < 2:
        for y0 in (250, 1640):
            for k in range(4):
                w.profil([(z + 1, y0 + k * 26), (z + 9, y0 + k * 26 + 2), (z + 1, y0 + k * 26 + 14)], -85, 85, 'zy', 'tole_grise')
                w.panneau([(-84, y0 + k * 26 - 3, z + 1), (84, y0 + k * 26 - 3, z + 1), (84, y0 + k * 26, z + 1), (-84, y0 + k * 26, z + 1)], 'encre')
    w.pave(x - 82, x - 50, 930, 1050, z + 1, z + 4, 'acier', ch=1)
    w.tige([(x - 66, 950, z + 4), (x - 66, 958, z + 26), (x - 66, 1022, z + 26), (x - 66, 1030, z + 4)], 5, 'acier', 8)
    w.cyl((x - 66, 1042, z + 4), (x - 66, 1042, z + 9), 7, 'laiton', 10, 1)
    w.pave(x - 32, x - 22, 960, 1020, z - 12, z - 6, 'acier', ch=1)                                  # pêne
    w.pave(-46, 46, 1500, 1540, z + 1, z + 3, 'acier', ch=0.8)
    w.panneau([(-42, 1503, z + 3), (42, 1503, z + 3), (42, 1537, z + 3), (-42, 1537, z + 3)], 'blanc') if n < 2 else None
    w.texte('12', 24, (0, 1520, z + 3.6), (1, 0, 0), (0, 1, 0), 'encre')
    for y in (300, 950, 1600):
        v.charniere(-x + 26, y, z + 3, 70, 'y')
    c.charniere((-x + 26, 0, z + 3), (0, 1, 0), -112)
    c.ancre((hx, 73, hz), DOS, (0, 2, -1), 'arme longue', chargeur=True)
    c.ancre((-120, ys + 3, 90), VERS_DROITE, (1, 0, 0), 'arme de poing')
    c.ancre((35, ys + 3, -70), POSE, (0, -1, 0), 'munitions')
    c.ancre((130, ys + 3, 20), POSE, (0, -1, 0), 'equipement')
    c.ancre((110, ys - 62, 40), ((1, 0, 0), (0, 1, 0)), (0, 1, 0), 'vetement')
    c.ancre((110, 63, 60), POSE, (0, -1, 0), 'equipement')
    return c, [v, w, None]


def ratelier(n):
    L, P, H = 1000, 380, 900
    c = Coffre('ratelier', "râtelier d'armes", 'OpenShelfOrRack', (L, H, P), 21, prend='arme longue')
    v = Volume(n, 71)
    x, z, a = L / 2, P / 2, math.radians(9)
    for s in (-1, 1):                                                # montants, pieds, écharpes
        v.pave(s * x, s * (x - 44), 0, H, -z, -z + 70, 'bois_brun', 'y', 4)
        v.pave(s * x, s * (x - 44), 0, 62, -z + 70, z, 'bois_brun', 'z', 4)
        v.profil([(-z + 70, 62), (z - 40, 62), (-z + 70, 380)], s * (x - 34), s * (x - 12), 'zy', 'bois_brun', 'y')
    v.pave(-x + 44, x - 44, 30, 60, -z + 60, z - 6, 'bois_brun', 'x', 4)
    v.pave(-x + 44, x - 44, 60, 66, -z + 70, z - 24, 'caoutchouc', ch=2)
    v.pave(-x + 44, x - 44, 60, 104, z - 24, z - 6, 'bois_brun', 'x', 3)
    planches(v, -x + 44, x - 44, 34, H - 60, -z + 6, -z + 18, 'pin', 'x', 'y', 6, 4)                # fond de pin clair : les armes noires se détachent
    v.pave(-x + 44, x - 44, H - 58, H - 2, -z, -z + 34, 'bois_brun', 'x', 4)
    X = [-352.5 + 141 * i for i in range(6)]
    zb = lambda y: 78 - (y - 66) * math.tan(a)                       # axe des canons, penchés de 9° vers le mur
    y0, y1 = 742, 776
    ze = zb((y0 + y1) / 2)
    for y, r in ((y0, 27),):
        P_ = [(-x + 44, -z + 34), (x - 44, -z + 34), (x - 44, ze + 40)]
        k = (8, 4, 2)[n]
        for q in X[::-1]:
            P_ += [(q + r, ze + 40)] + [(q + r * math.cos(math.pi * i / k), ze - r * math.sin(math.pi * i / k)) for i in range(k + 1)] + [(q - r, ze + 40)]
        v.profil(P_ + [(-x + 44, ze + 40)], y, y1, 'xz', 'bois_brun', 'x')
    for q in X:                                                      # sabots séparés, feutre des encoches, numéros
        if q < X[-1]:
            v.pave(q + 62, q + 79, 66, 130, -z + 70, z - 24, 'bois_brun', 'z', 3)
        if n == 0:
            k = 8
            v.tige([(q + 27 * math.cos(math.pi * i / k), y1 + 1, ze - 27 * math.sin(math.pi * i / k)) for i in range(k + 1)], 3, 'sangle', 6)
        v.texte(str(X.index(q) + 1), 24, (q, 82, z - 6), (1, 0, 0), (0, 1, 0), 'blanc')
    if n < 2:                                                        # cornières d'acier soudé
        for s in (-1, 1):
            v.pave(s * (x + 2), s * (x - 46), H - 90, H - 40, -z + 70, -z + 74, 'acier', ch=1)
            v.pave(s * (x + 2), s * x, 10, 90, -z + 40, -z + 130, 'acier', ch=1)
    c.charniere((0, 0, 0), (1, 0, 0), 0)
    f, h = (0, math.cos(a), -math.sin(a)), (0, -math.sin(a), -math.cos(a))
    for q in X:
        c.ancre((q, 68, zb(68)), (f, h), (0, 2, -1), 'arme longue', chargeur=True)
    return c, [v, None, None]


def coffre_fort(n):
    L, P, H, e, d = 620, 520, 980, 55, 88
    c = Coffre('coffre_fort', 'coffre-fort de commandement', 'SafeVault', (L, H, P + d + 60), 310, prend='')
    v, w = Volume(n, 81), Volume(n, 82)
    x, z = L / 2, P / 2
    for s in (-1, 1):
        v.pave(s * x, s * (x - e + 4), 40, H, -z, z, 'blindage', ch=5)
        v.pave(s * (x - e + 4), s * (x - e), 40 + e, H - e, -z + e, z - 3, 'tole_grise', ch=0.6)
        for q in (-1, 1):
            v.cyl((s * (x - 70), 0, q * (z - 70)), (s * (x - 70), 40, q * (z - 70)), 32, 'caoutchouc', 14, 4)
    v.pave(-x + e - 4, x - e + 4, 40, 40 + e - 4, -z, z, 'blindage', ch=5)
    v.pave(-x + e - 4, x - e + 4, H - e + 4, H, -z, z, 'blindage', ch=5)
    v.pave(-x + e - 4, x - e + 4, 40 + e - 4, H - e + 4, -z, -z + e - 4, 'blindage', ch=2)
    v.pave(-x + e, x - e, 40 + e - 4, 40 + e, -z + e, z - 3, 'tole_grise', ch=0.6)
    v.pave(-x + e, x - e, H - e, H - e + 4, -z + e, z - 3, 'tole_grise', ch=0.6)
    v.pave(-x + e, x - e, 40 + e, H - e, -z + e - 4, -z + e, 'blindage', ch=0.6)                     # fond sombre
    h1, h2 = 95 + 275, 95 + 555
    for y in (h1, h2):
        v.pave(-x + e, x - e, y - 4, y, -z + e, z - 60, 'tole_grise', ch=1)
        v.pave(-x + e, x - e, y - 22, y - 4, z - 63, z - 60, 'tole_grise', ch=1)
    w.pave(-x + 6, x - 6, 46, H - 6, z + 4, z + d, 'blindage', ch=7)
    w.pave(-x + e + 6, x - e - 6, 40 + e + 6, H - e - 6, z - 22, z + 4, 'tole_grise', ch=3)          # bloc de la porte, qui entre dans le cadre
    w.pave(-x + e + 60, x - e - 60, 180, H - 200, z - 25, z - 22, 'tole_pale', ch=1)
    w.rivets([(s * (x - e - 74), y, z - 25) for s in (-1, 1) for y in (196, H - 216)], 6, (0, 0, -1))
    for y in (190, 400, 610, 820):                                   # pênes d'acier sur le chant
        w.cyl((x - e - 6, y, z - 9), (x - e + 22, y, z - 9), 11, 'acier', 14, 2)
        v.pave(x - e - 0.6, x - e, y - 16, y + 16, z - 26, z + 0, 'encre', ch=0) if n == 0 else None
    for q in (-130, 130):
        w.cyl((q, H - e - 6, z - 9), (q, H - e + 14, z - 9), 11, 'acier', 14, 2)
        w.cyl((q, 40 + e + 6, z - 9), (q, 40 + e - 14, z - 9), 11, 'acier', 14, 2)
    f = z + d
    for y in (170, H - 130):                                         # gonds
        w.cyl((-x + 4, y - 55, f - 40), (-x + 4, y + 55, f - 40), 20, 'acier', 16, 4)
    w.cyl((40, 610, f), (40, 610, f + 12), 58, 'acier', 26, 2)       # volant à cinq branches
    w.cyl((40, 610, f + 12), (40, 610, f + 52), 20, 'acier', 18, 4)
    k = (30, 14, 7)[n]
    w.tige([(40 + 92 * math.cos(2 * math.pi * i / k), 610 + 92 * math.sin(2 * math.pi * i / k), f + 42) for i in range(k + 1)], 9, 'acier', 8)
    for i in range(5):
        q = 2 * math.pi * i / 5 + math.pi / 2
        w.cyl((40, 610, f + 42), (40 + 90 * math.cos(q), 610 + 90 * math.sin(q), f + 42), 6, 'acier', 7)
    w.cyl((-120, 640, f), (-120, 640, f + 9), 46, 'acier', 26, 2)    # combinaison
    w.cyl((-120, 640, f + 9), (-120, 640, f + 30), 30, 'encre', 24, 3)
    if n == 0:
        for i in range(20):
            q = 2 * math.pi * i / 20
            u = Vector((math.cos(q), math.sin(q), 0))
            t = Vector((-u.y, u.x, 0))
            o = Vector((-120, 640, f + 9))
            w.panneau([o + u * 34 - t, o + u * (43 if i % 5 else 45) - t, o + u * (43 if i % 5 else 45) + t, o + u * 34 + t][::1], 'encre')
        w.pave(-121, -119, 652, 668, f + 30, f + 31, 'blanc', ch=0)
    w.cyl((-120, 540, f), (-120, 540, f + 5), 15, 'laiton', 16, 1)
    w.pave(-122, -118, 532, 546, f + 5, f + 5.6, 'encre', ch=0) if n == 0 else None
    w.pave(-60, 140, H - 160, H - 110, f, f + 3, 'laiton', ch=1)
    w.texte('COMANDO', 24, (40, H - 135, f + 3), (1, 0, 0), (0, 1, 0), 'encre')
    c.charniere((-x + 4, 0, f - 40), (0, 1, 0), -108)
    for p in ((40, h2, 55), (-10, h2, -95), (-125, h1, 0), (125, h1, 0), (-120, 95, 0), (125, 95, 0)):   # étagère du haut : arme de poing devant, pistolet-mitrailleur derrière
        c.ancre(p, VERS_DROITE, (1, 0, 0), 'precieux')
    return c, [v, w, None]


CONTENEURS = [caisse_armes, boite_munitions, caisse_explosifs, caisse_rpg7, cantine, casier, ratelier, coffre_fort]


# ------------------------------------------------------------------------------------------------ contenus : origine sous l'objet ; z est sa face avant
def carton_cartouches(v, x, y, z, a, mat='jaune', ouvert=False, l=78, h=38, p=82, texte='7,62x39', ch=1.6):
    v.a((x, y, z), rot('y', a))
    if ouvert and v.n < 2:                                           # rabats ouverts : les culots sont une image avec relief
        for s in (-1, 1):
            v.pave(s * l / 2, s * (l / 2 - 1.5), 0, h, -p / 2, p / 2, 'carton', ch=0.4)
            v.pave(-l / 2, l / 2, 0, h, s * p / 2, s * (p / 2 - 1.5), 'carton', ch=0.4)
        v.pave(-l / 2 + 1.5, l / 2 - 1.5, 0, h - 4, -p / 2 + 1.5, p / 2 - 1.5, 'culots', ch=0, maille=1e9)
    else:
        v.pave(-l / 2, l / 2, 0, h, -p / 2, p / 2, 'carton', ch=ch, maille=1e9)
        if v.n < 2:
            v.panneau([(-l / 2 + 9, h, 12), (l / 2 - 9, h, 12), (l / 2 - 9, h, -14), (-l / 2 + 9, h, -14)], mat)
        if v.n < 2 and ch:
            v.texte(texte, 10, (0, h + 0.4, -1), (1, 0, 0), (0, 0, -1), 'encre')
            v.panneau([(-l / 2 + 9, 9, p / 2), (l / 2 - 9, 9, p / 2), (l / 2 - 9, h - 9, p / 2), (-l / 2 + 9, h - 9, p / 2)], mat)
    v.a()


def pile_cartons(couches_, reste):
    def f(n):
        v = Volume(n, 101)
        for k in range(couches_ + (reste > 0)):
            for i in range(4 if k < couches_ else reste):
                carton_cartouches(v, (-1, 1, 1, -1)[i] * 41.5, k * 38.6, (1, 1, -1, -1)[i] * 43, v.alea.uniform(-1.6, 1.6), ouvert=k == couches_ + (reste > 0) - 1 and i == (1 if reste != 1 else 0), ch=1.6 if k >= couches_ - (reste == 0) else 0)
        return v
    return f


def pile_bande(plis):
    def f(n):
        v = Volume(n, 111)
        for k in range(plis):                                        # bande repliée en accordéon ; le dernier pli dépasse
            d = v.alea.uniform(-5, 5)
            dernier = k == plis - 1
            v.a((d, k * 15.2, v.alea.uniform(-3, 3)), rot('y', v.alea.uniform(-1.2, 1.2)))
            v.pave(-78, 78 - 50 * dernier, 0, 14, -56, 56, 'bande', 'x', 3, maille=1e9, use=0.2)
            if v.n < 2 and not dernier:
                s = 1 if k % 2 else -1
                v.cyl((s * 76, 14.6, -40), (s * 76, 14.6, 46), 9, 'laiton', 8)
        if v.n < 2:
            v.a((0, plis * 15.2 - 1, 0), rot('z', 7) @ rot('y', 9)).pave(-70, 20, 0, 13, -56, 56, 'bande', 'x', 3, maille=1e9, use=0.2)
        return v.a()
    return f


def boite(mat, texte, encre, l=140, h=62, p=88, bande=None):
    def f(n):
        v = Volume(n, 121)
        v.pave(-l / 2, l / 2, 0, h, -p / 2, p / 2, mat, ch=2)
        if bande and n < 2:
            v.panneau([(-l / 2, h, p * 0.2), (l / 2, h, p * 0.2), (l / 2, h, -p * 0.2), (-l / 2, h, -p * 0.2)], bande)
            v.panneau([(-l / 2, h * 0.25, p / 2), (l / 2, h * 0.25, p / 2), (l / 2, h * 0.75, p / 2), (-l / 2, h * 0.75, p / 2)], bande)
        v.texte(texte, 17, (0, h + 0.4, 0), (1, 0, 0), (0, 0, -1), encre)
        v.texte(texte, 14, (0, h / 2, p / 2 + 0.4), (1, 0, 0), (0, 1, 0), encre)
        return v
    return f


def trousse(n):
    v = Volume(n, 131)
    v.pave(-105, 105, 0, 58, -68, 68, 'toile', ch=7)
    v.pave(-106, 106, 58, 82, -69, 69, 'toile', ch=9)
    v.pave(-12, 12, 30, 72, 68, 74, 'sangle', 'y', 1.5)
    if n < 2:
        v.panneau([(-34, 82, 34), (34, 82, 34), (34, 82, -34), (-34, 82, -34)], 'blanc')
        for a, b in ((26, 9), (9, 26)):
            v.panneau([(-a, 82.6, b), (a, 82.6, b), (a, 82.6, -b), (-a, 82.6, -b)], 'rouge')
    v.tige([(-46, 78, -52), (-40, 96, -52), (40, 96, -52), (46, 78, -52)], 5, 'sangle', 6)
    return v


def ration(n):
    v = Volume(n, 132)
    v.pave(-85, 85, 0, 46, -58, 58, 'carton', ch=2)
    v.cyl((-40, 46, -14), (-40, 80, -14), 36, 'acier', 20, 2)
    v.cyl((40, 46, 8), (40, 74, 8), 32, 'tole_olive', 20, 2)
    v.texte('RACION', 15, (0, 23, 58), (1, 0, 0), (0, 1, 0), 'encre')
    return v


def jumelles(n):
    v = Volume(n, 133)
    for s in (-1, 1):
        v.a((s * 34, 26, 0), rot('y', -s * 2))
        v.tour((0, 0, -62), (0, 0, 70), [(0, 0), (0, 15), (24, 16), (30, 22), (60, 24), (84, 25), (92, 29), (132, 30), (132, 25), (124, 24), (124, 0)], 'plastique', 18, 0.2)
        v.tour((0, 0, 0), (0, 0, 1), [(60.5, 0), (60.5, 24)], 'encre', 16)
    v.a()
    v.pave(-20, 20, 18, 34, -26, 30, 'plastique', ch=3)
    v.cyl((0, 26, -44), (0, 26, 36), 8, 'acier', 12, 1)
    v.tige([(-46, 30, -30), (-80, 8, -10), (-70, 4, 60), (0, 4, 84), (70, 4, 60), (80, 8, -10), (46, 30, -30)], 3.5, 'cuir', 6)
    return v


def papiers(titre, mat, encre):
    def f(n):
        v = Volume(n, 134)
        for k in range((4, 2, 1)[n]):
            v.a((v.alea.uniform(-9, 9), 1 + k * 3, v.alea.uniform(-7, 7)), rot('y', v.alea.uniform(-7, 7))).pave(-60, 60, 0, 2.6, -82, 82, 'blanc', ch=0.5)
        v.a((0, 13 if n == 0 else 7 if n == 1 else 3.6, 0), rot('y', -4)).pave(-64, 64, 0, 7, -87, 87, mat, ch=1.2)
        v.texte(titre, 15, (0, 7, -26), (1, 0, 0), (0, 0, -1), encre)
        if n < 2:
            v.panneau([(-44, 7, 26), (44, 7, 26), (44, 7, 22), (-44, 7, 22)], encre)
            v.panneau([(-44, 7, 40), (26, 7, 40), (26, 7, 36), (-44, 7, 36)], encre)
        return v.a()
    return f


def casque(n):
    v = Volume(n, 135)
    q, k = (24, 14, 8)[n], (7, 5, 3)[n]
    P = []
    for i in range(k + 1):                                           # coque ovale, bord bas à l'arrière
        a = math.pi / 2 * i / k
        P.append([(118 * math.cos(b) * math.sin(a), 24 + 142 * math.cos(a) ** 0.9 - (10 if i == k else 0), 140 * math.sin(b) * math.sin(a)) for b in (2 * math.pi * j / q for j in range(q + 1))])
    t = volumes.TUILE['tole_olive']
    for sens, r in ((1, 1.0), (-1, 0.96)):
        G = [[v.som((x * r, y * r, z * r), Vector((x / 118 ** 2, (y - 24) / 142 ** 2 + 1e-6, z / 140 ** 2)).normalized() * sens, (x / t, z / t), 0.9 if i == k and sens > 0 else 0.0, 'tole_olive' if sens > 0 else 'cuir') for x, y, z in l] for i, l in enumerate(P)]
        for i in range(k):
            for j in range(q):
                v.quad(G[i][j], G[i + 1][j], G[i + 1][j + 1], G[i][j + 1])
    v.tige([(118 * math.cos(2 * math.pi * j / q), 14, 140 * math.sin(2 * math.pi * j / q)) for j in range(q + 1)], 3, 'tole_olive', 6)
    v.tige([(-108, 14, 10), (-70, 3, 90), (70, 3, 90), (108, 14, 10)], 4, 'cuir', 5)
    return v


def tissu(v, A, mat, us=0.0):
    """Surface à partir d'une grille de points, deux faces."""
    A = [[Vector(p) for p in l] for l in A]
    t = volumes.TUILE.get(mat, 250.0)
    for s in (1, -1):
        G = []
        for i, l in enumerate(A):
            g = []
            for j, p in enumerate(l):
                a = l[min(j + 1, len(l) - 1)] - l[max(j - 1, 0)]
                b = A[min(i + 1, len(A) - 1)][j] - A[max(i - 1, 0)][j]
                g.append(v.som(p, a.cross(b).normalized() * s, (p.x / t + p.z / t, p.y / t), us, mat))
            G.append(g)
        for i in range(len(G) - 1):
            for j in range(len(G[0]) - 1):
                v.quad(G[i][j], G[i + 1][j], G[i + 1][j + 1], G[i][j + 1])


def anneau_tissu(v, coupes, mat, q=24):
    """Manche ou corps de vêtement : coupes [(centre, demi-largeur x, demi-épaisseur z, plis), …] de haut en bas."""
    q = max(8, int(q * (1, 0.6, 0.4)[v.n]))
    A = []
    for i, ((x, y, z), a, b, pli) in enumerate(coupes):
        A.append([(x + a * math.cos(w) * (1 + pli * math.sin(5 * w + i)), y, z + b * math.sin(w) * (1 + 2 * pli * math.sin(7 * w + 2 * i))) for w in (2 * math.pi * j / q for j in range(q + 1))])
    tissu(v, A, mat)


def uniforme(n):
    """Veste et pantalon sur un cintre ; origine en haut du crochet : l'objet pend sous son ancre."""
    v = Volume(n, 136)
    v.tige([(0, 0, 0), (12, -4, 0), (12, -18, 0), (0, -26, 0), (0, -46, 0)], 2.5, 'acier', 6)
    v.tige([(-150, -92, 0), (-70, -58, 0), (0, -46, 0), (70, -58, 0), (150, -92, 0)], 6, 'bois_brun', 7)
    anneau_tissu(v, [((0, -44, 0), 46, 34, 0), ((0, -62, 0), 96, 42, 0.02), ((0, -96, 0), 162, 50, 0.03), ((0, -190, 0), 158, 58, 0.04), ((0, -330, 0), 150, 56, 0.06), ((0, -470, 0), 152, 58, 0.07), ((0, -620, 0), 158, 60, 0.09)], 'toile')
    for s in (-1, 1):
        anneau_tissu(v, [((s * 150, -92, 0), 24, 44, 0), ((s * 174, -190, 4), 32, 44, 0.05), ((s * 182, -350, 8), 31, 40, 0.08), ((s * 180, -540, 10), 28, 34, 0.06)], 'toile', 14)
        v.pave(s * 78 - 42, s * 78 + 42, -300, -204, 52, 64, 'toile', ch=4)
        v.pave(s * 78 - 44, s * 78 + 44, -230, -200, 60, 69, 'toile', ch=3)
        anneau_tissu(v, [((s * 62, -600, -6), 62, 40, 0.05), ((s * 60, -800, -6), 56, 38, 0.08), ((s * 58, -1000, -6), 52, 34, 0.08), ((s * 58, -1180, -6), 48, 30, 0.06)], 'toile', 14)
    v.pave(-3, 3, -610, -80, 58, 63, 'sangle', 'y', 1.5)
    return v


def gilet(n):
    """Porte-chargeurs de poitrine posé debout, sangles repliées."""
    v = Volume(n, 137)
    v.a((0, 0, 0), rot('x', -8))
    v.pave(-130, 130, 0, 250, -18, 8, 'toile', ch=8)
    for q in (-78, 0, 78):
        v.pave(q - 35, q + 35, 20, 190, 8, 46, 'toile', ch=8)
        v.pave(q - 37, q + 37, 140, 196, 40, 52, 'toile', ch=5)
        v.cyl((q, 152, 52), (q, 152, 55), 6, 'laiton', 10)
    for s in (-1, 1):
        v.tige([(s * 100, 244, -6), (s * 90, 290, -20), (s * 40, 280, -36), (s * 60, 120, -40)], 9, 'sangle', 6)
    return v.a()


def charge_sacoche(n):
    v = Volume(n, 138)
    v.pave(-52, 52, 0, 92, -34, 34, 'toile', ch=6)
    v.pave(-54, 54, 84, 100, -36, 37, 'toile', ch=6)
    v.pave(-10, 10, 40, 94, 34, 40, 'sangle', 'y', 1.5)
    v.cyl((22, 98, 0), (22, 122, 0), 8, 'laiton', 12, 2)
    v.tige([(22, 122, 0), (30, 136, 6), (4, 134, 16), (-20, 118, 20), (-10, 104, 24)], 2.6, 'encre', 6)
    danger(v, (-26, 56, 34.5), (1, 0, 0), (0, 1, 0), 34)
    return v


def bombe_tuyau(n):
    v = Volume(n, 139)
    v.cyl((0, 0, 8), (0, 0, 122), 20, 'acier', 20, 1)
    for z in (0, 104):
        v.cyl((0, 0, z), (0, 0, z + 26), 25, 'rouille', 6 if n < 2 else 5, 3, 0.6)
    v.tige([(0, 0, 130), (3, 2, 142), (12, 6, 150), (20, 4, 146)], 2.6, 'encre', 6)
    v.cyl((0, 0, 52), (0, 0, 70), 21.4, 'jaune', 20)
    return v


def fumigene(n):
    v = Volume(n, 140)
    v.cyl((0, 0, 0), (0, 0, 118), 30, 'tole_olive', 24, 3)
    v.cyl((0, 0, 62), (0, 0, 80), 30.6, 'blanc', 24)
    v.cyl((0, 0, 118), (0, 0, 136), 11, 'acier', 14, 2)
    v.tige([(0, 8, 134), (0, 26, 130), (0, 34, 108), (0, 34, 60)], 4, 'acier', 6)
    v.tige([(-10 + 11 * math.cos(2 * math.pi * i / 10) - 8, 0, 130 + 11 * math.sin(2 * math.pi * i / 10)) for i in range(11)], 1.5, 'acier', 5)
    v.texte('FUMO', 14, (30.4, 0, 40), (0, 1, 0), (0, 0, 1), 'blanc')
    return v


def mallette(n):
    v = Volume(n, 141)
    v.pave(-120, 120, 0, 34, -84, 84, 'cuir', ch=5)
    v.pave(-121, 121, 35.5, 62, -85, 85, 'cuir', ch=6)
    v.pave(-119, 119, 34, 36, -83, 84, 'laiton', ch=0.6)
    for s in (-1, 1):
        v.pave(s * 74 - 13, s * 74 + 13, 22, 48, 85, 89, 'laiton', ch=1.2)
        for q in (-1, 1):
            v.pave(s * 122, s * 96, 40, 63, q * 86, q * 62, 'laiton', ch=2)
    v.tige([(-36, 34, 86), (-32, 36, 108), (32, 36, 108), (36, 34, 86)], 5.5, 'cuir', 8)
    return v


def liasses(n):
    v = Volume(n, 142)
    for k in range(3):
        for i in range(2 if k < 2 else 1):
            v.a(((i - 0.5) * 74 if k < 2 else -10, k * 17, v.alea.uniform(-4, 4)), rot('y', v.alea.uniform(-4, 4)))
            v.pave(-35, 35, 0, 16.4, -76, 76, 'blanc', ch=0.8)
            v.pave(-35.6, 35.6, -0.2, 17, -14, 14, ('carton', 'jaune')[(k + i) % 2], ch=0.8)
            if n < 2:
                v.panneau([(-29, 16.4, 70), (29, 16.4, 70), (29, 16.4, 18), (-29, 16.4, 18)], 'tole_olive')
                v.panneau([(-29, 16.4, -18), (29, 16.4, -18), (29, 16.4, -70), (-29, 16.4, -70)], 'tole_olive')
    return v.a()


OBJETS = {
    'ammo_stack_full': pile_cartons(5, 0), 'ammo_stack_half': pile_cartons(2, 3), 'ammo_stack_low': pile_cartons(0, 3),
    'ammo_belt_full': pile_bande(12), 'ammo_belt_half': pile_bande(7), 'ammo_belt_low': pile_bande(2),
    'boite_762x39': boite('carton', '7,62x39', 'encre', bande='jaune'), 'boite_9x19': boite('carton', '9x19', 'encre', 118, 48, 74, 'blanc'), 'boite_cartouches': boite('tole_olive', 'MUN', 'jaune', 150, 70, 92),
    'trousse': trousse, 'ration': ration, 'jumelles': jumelles, 'papiers': papiers('MAPAS', 'carton', 'encre'), 'codes_radio': papiers('CODIGOS', 'rouge', 'blanc'), 'casque': casque, 'uniforme': uniforme, 'gilet': gilet,
    'charge_sacoche': charge_sacoche, 'bombe_tuyau': bombe_tuyau, 'fumigene': fumigene, 'mallette_diamants': mallette, 'liasses': liasses,
}

# effets lus par le cœur (coeur/src/conteneurs.cpp) : ce que le joueur gagne en prenant l'objet. Masses et quantités DÉCLARÉES.
EFFETS = [
    dict(id='boite_762x39', nom='cartouches 7,62 × 39', effet='AmmoBox762x39', n=1, kg=1.0), dict(id='boite_9x19', nom='cartouches 9 × 19', effet='AmmoBox9x19', n=1, kg=0.7), dict(id='boite_cartouches', nom='boîte de cartouches', effet='AmmoBox', n=1, kg=0.9),
    dict(id='pile_762x39', nom='cartons de 7,62 × 39', effet='AmmoBox762x39', n=10, kg=1.0, pile='ammo_stack'), dict(id='pile_9x19', nom='cartons de 9 × 19', effet='AmmoBox9x19', n=10, kg=0.7, pile='ammo_stack'), dict(id='pile_bandes', nom='bandes de mitrailleuse', effet='AmmoBox', n=8, kg=1.4, pile='ammo_belt'), dict(id='pile_cartons', nom='cartons de cartouches', effet='AmmoBox', n=10, kg=0.9, pile='ammo_stack'),
    dict(id='trousse', nom='trousse de soins', effet='MedKit', n=1, kg=1.2), dict(id='ration', nom='ration', effet='RationPack', n=1, kg=0.6), dict(id='jumelles', nom='jumelles', effet='objet', n=1, kg=0.9), dict(id='papiers', nom='cartes et papiers', effet='renseignement', n=1, kg=0.4), dict(id='codes_radio', nom='codes radio', effet='renseignement', n=1, kg=0.4),
    dict(id='casque', nom='casque', effet='decor', n=1, kg=1.3), dict(id='uniforme', nom='uniforme', effet='Cloth', n=3, kg=1.6), dict(id='gilet', nom='porte-chargeurs', effet='decor', n=1, kg=0.9),
    dict(id='charge_sacoche', nom='charge explosive', effet='Powder', n=4, kg=2.0), dict(id='bombe_tuyau', nom='bombe artisanale', effet='grenade', n=1, kg=0.8), dict(id='fumigene', nom='grenade fumigène', effet='SmokeGrenade', n=1, kg=0.6), dict(id='grenade_f1', nom='grenade F-1', effet='grenade', n=1, kg=0.6), dict(id='grenade_m67', nom='grenade M67', effet='grenade', n=1, kg=0.4),
    dict(id='roquette', nom='roquette', effet='roquette', n=1, kg=2.3), dict(id='mallette_diamants', nom='mallette de diamants bruts', effet='argent', n=4000, kg=1.5), dict(id='liasses', nom='solde de la garnison', effet='argent', n=1500, kg=0.6),
]


# ------------------------------------------------------------------------------------------------ sortie
def versB(p):
    return (p[0], -p[2], p[1])


def objet(nom, v, mats, origine=(0, 0, 0), collection=None):
    """Volume → objet Blender (mètres), matières, dépliage et normales d'origine."""
    o = Vector(origine)
    me = bpy.data.meshes.new(nom)
    me.from_pydata([[c / 1000 for c in versB(s[0] - o)] for s in v.S], [], v.T)
    util = sorted({s[4] for s in v.S})
    for m in util:
        me.materials.append(mats[m])
    me.polygons.foreach_set('material_index', [util.index(v.S[t[0]][4]) for t in v.T])
    uv = me.uv_layers.new(name='UV')
    uv.data.foreach_set('uv', [c for t in v.T for i in t for c in v.S[i][2]])
    me.normals_split_custom_set_from_vertices([Vector(versB(s[1])).normalized() for s in v.S])
    ob = bpy.data.objects.new(nom, me)
    ob.location = [c / 1000 for c in versB(o)]
    (collection or bpy.context.scene.collection).objects.link(ob)
    return ob


def matrice(a):
    """Repère d'une ancre dans Blender : Y local = canon, Z local = haut de l'objet, comme les modèles d'armes du .blend."""
    f, h = Vector(versB(a['avant'])), Vector(versB(a['haut']))
    m = Matrix((f.cross(h), f, h)).transposed().to_4x4()
    m.translation = Vector(versB(a['p']))
    return m


def collection(c, vol, mats, sc, prefixe=True, x=0.0):
    """Une collection par conteneur : corps, ouvrant articulé sur sa charnière, plateau, ancres vides ; la propriété « ouverture » (0 à 1) du corps fait tout bouger."""
    col = bpy.data.collections.new(c.id)
    sc.collection.children.link(col)
    corps = objet(c.id + '_corps', vol[0], mats, collection=col)
    corps['ouverture'] = 1.0 if c.course else 0.0
    corps.id_properties_ui('ouverture').update(min=0.0, max=1.0, description="0 fermé, 1 grand ouvert (open_progress)")
    for k in ('nom', 'archetype', 'masse'):
        corps[k] = getattr(c, k)
    def pilote(ob, chemin, i, expr):
        d = ob.driver_add(chemin, i).driver
        q = d.variables.new()
        q.name = 'o'
        q.targets[0].id, q.targets[0].data_path = corps, '["ouverture"]'
        d.expression = expr
    plateau = None
    if vol[1]:
        ob = objet(c.id + '_ouvrant', vol[1], mats, c.p, col)
        ob.parent = corps
        ax = Vector(versB(c.axe))
        i = max(range(3), key=lambda k: abs(ax[k]))
        pilote(ob, 'rotation_euler', i, 'o*%f' % (c.course * ax[i]))
    if vol[2]:
        plateau = objet(c.id + '_plateau', vol[2], mats, collection=col)
        plateau.parent = corps
        for i, q in enumerate(versB(c.plateau)):
            if q:
                pilote(plateau, 'location', i, 'max(0,o-0.4)/0.6*%f' % (q / 1000))
    for a in c.ancres:
        e = bpy.data.objects.new(a['nom'] + ('.' + c.id if prefixe else ''), None)
        e.empty_display_type, e.empty_display_size = 'ARROWS', 0.08
        e['genre'], e['appui'] = a['genre'], a['appui']
        e.parent = plateau if a['plateau'] else corps
        e.matrix_basis = matrice(a)
        col.objects.link(e)
    corps.location.x = x
    return col


def fiche(c, tri):
    f = dict(id=c.id, nom=c.nom, archetype=c.archetype, dim=[round(d / 1000, 3) for d in c.dim], masse=c.masse, triangles=tri,
             charniere=dict(p=[round(v / 1000, 4) for v in c.p], axe=list(c.axe), course=round(c.course, 4)), ancres=c.ancres)
    if c.plateau:
        f['plateau'] = [round(v / 1000, 4) for v in c.plateau]
    return f


def principal():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    opt = armes.option
    tex = couches() if opt('--sortie') or opt('--blend') or opt('--glb') else None
    blocs, fiches, faits = [], [], []
    for f in CONTENEURS:
        niv = [f(n) for n in range(3)]
        c, tri = niv[0][0], [sum(v.triangles() for v in q[1] if v) for q in niv]
        print('%-18s %5d %5d %5d triangles, %d ancres' % (c.id, *tri, len(c.ancres)))
        assert all(a <= b for a, b in zip(tri, BUDGET)) and tri[0] > tri[1] > tri[2], (c.id, tri)
        parties = []
        for k in range(3):
            if niv[0][1][k] is None:
                parties.append(None)
                continue
            occ = occulteur([niv[0][1][k]] + ([niv[0][1][0]] if k == 2 else []), k == 0)            # chaque pièce s'ombre seule : le couvercle est fait pour être vu ouvert
            parties.append([q[1][k].tableaux(occ) for q in niv])
        blocs.append(armes.bloc_arme(c.id, {}, 0.0, 0, parties))
        fiches.append(fiche(c, tri))
        faits.append((c, niv[0][1]))
    objets = []
    for ident, f in OBJETS.items():
        q = [f(n) for n in range(3)]
        print('  %-18s %5d %5d %5d' % (ident, *[v.triangles() for v in q]))
        occ = occulteur([q[0]], False)
        blocs.append(armes.bloc_arme(ident, {}, 0.0, 0, [[v.tableaux(occ) for v in q], None, None]))
        objets.append((ident, q[0]))
    if opt('--sortie'):
        armes.ecrire(opt('--sortie'), N, tex, matieres.comprimer(tex), blocs)
    if opt('--fiches'):
        import garnitures
        with open(opt('--fiches'), 'w', encoding='utf-8') as g:
            json.dump(dict(note="Écrit par outils/blender/conteneurs.py. Mètres, radians, kilogrammes ; repère du conteneur : x vers sa gauche, y haut, z vers celui qui l'ouvre. Toutes les valeurs sont DÉCLARÉES.", conteneurs=fiches, objets=EFFETS, garnitures=garnitures.GARNITURES, lieux=garnitures.LIEUX, camps=garnitures.CAMPS, depuis=garnitures.DEPUIS), g, ensure_ascii=False, separators=(',', ':'))
    if opt('--blend') or opt('--glb'):
        mats = armes.materiaux(tex, None)
        if opt('--glb'):
            os.makedirs(opt('--glb'), exist_ok=True)
            for c, vol in faits:                                     # un fichier par conteneur : les ancres y portent leur nom exact
                col = collection(c, vol, mats, bpy.context.scene, False)
                bpy.ops.object.select_all(action='DESELECT')
                bpy.data.objects[c.id + '_corps']['ouverture'] = 0.0
                bpy.context.view_layer.update()
                for o in col.objects:
                    o.animation_data_clear()
                    if o.type == 'MESH' and o.name != c.id + '_corps':
                        o.rotation_euler = (0, 0, 0)
                    o.select_set(True)
                bpy.ops.export_scene.gltf(filepath='%s/%s.glb' % (opt('--glb'), c.id), use_selection=True, export_format='GLB', export_image_format='JPEG', export_extras=True, export_animations=False)
                for o in list(col.objects):
                    bpy.data.objects.remove(o)
                bpy.data.collections.remove(col)
        if opt('--blend'):
            x = 0.0
            for c, vol in faits:
                x += c.dim[0] / 2000
                collection(c, vol, mats, bpy.context.scene, True, x)
                x += c.dim[0] / 2000 + 0.5
            col = bpy.data.collections.new('contenus')
            bpy.context.scene.collection.children.link(col)
            for i, (ident, v) in enumerate(objets):
                objet(ident, v, mats, (0, 0, 0), col).location = (0.4 * i, -1.6, 1.35 if ident == 'uniforme' else 0)
            armes.eclairer(bpy.context.scene)
            bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(opt('--blend')), compress=True)


if __name__ == '__main__':
    principal()
