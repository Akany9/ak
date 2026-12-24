# Munitions de 1987 : obus, roquettes, bombes, missiles, et les paniers qui les portent. Écrit assets/munitions/munitions.wrar (même format et même programme que les armes).
# python3 munitions.py -- --sortie f.wrar     ARMES_PHOTOS=<dossier de photos.sh>
# Cotes hors tout : fiches publiées (docs/ARMEMENT_VEHICULES.md) ; formes de détail et bandes de couleur DÉCLARÉES d'après photos et modèles Sketchfab regardés, aucun maillage copié.
# Millimètres. Axe z : le nez vers +z, l'origine au milieu du corps, y vers le haut (anneaux de suspension). Pièce 0 : ce qui vole. Pièce 1 : la douille d'un obus, ou les têtes des roquettes d'un panier. Pièce 2 : ailettes déployées après le tir.
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import volumes

volumes.MATIERES[:] = ['p_olive', 'p_gris', 'p_bleu', 'p_blanc', 'p_noir', 'laiton', 'acier', 'cuivre', 'alu', 'verre', 'encre', 'jaune', 'rouge', 'orange', 'marron', 'vert', 'rouille', 'usure']
volumes.GENRE.clear()
volumes.GENRE.update({'p_olive': 3, 'p_gris': 3, 'p_bleu': 3, 'p_blanc': 3, 'p_noir': 3, 'marron': 3, 'laiton': 1, 'acier': 1, 'cuivre': 1, 'alu': 1})
volumes.TUILE.clear()
volumes.TUILE.update({'p_olive': 620.0, 'p_gris': 620.0, 'p_bleu': 620.0, 'p_blanc': 620.0, 'p_noir': 420.0, 'laiton': 300.0, 'acier': 300.0, 'cuivre': 160.0, 'alu': 300.0, 'marron': 500.0})
volumes.M.clear()
volumes.M.update({n: i for i, n in enumerate(volumes.MATIERES)})
import bpy
import numpy as np

import conteneurs as co
from volumes import Volume, occulteur, rot
import armes
import matieres
from matieres import N, bruit, teinte

P = co.SCANS
P['p_olive'] = dict(nom='green_metal_rust', teintes=(0x2B3220, 0x3B4429, 0x4C5636), contraste=0.08, rug=0.50, d_rug=0.05, force=0.7, part=0.2)
P['p_gris'] = dict(nom='PaintedMetal002', teintes=(0x5B6161, 0x757C7B, 0x8D9391), contraste=0.07, rug=0.46, d_rug=0.06, force=0.7, ecaille=(0.55, 0.52, 0.5))
P['p_bleu'] = dict(nom='PaintedMetal002', teintes=(0x515F66, 0x69787F, 0x82919A), contraste=0.07, rug=0.44, d_rug=0.06, force=0.6)
P['p_blanc'] = dict(nom='PaintedMetal012', teintes=(0xB2B2AA, 0xCFCFC7, 0xE0E0DA), contraste=0.05, rug=0.40, d_rug=0.05, force=0.5, ecaille=(0.62, 0.60, 0.56))
P['p_noir'] = dict(nom='PaintedMetal002', teintes=(0x16181A, 0x222527, 0x323638), contraste=0.08, rug=0.44, d_rug=0.06, force=0.7)
P['marron'] = dict(nom='PaintedMetal002', teintes=(0x33241A, 0x4B3526, 0x634938), contraste=0.08, rug=0.5, d_rug=0.05, force=0.6)
P['laiton'] = dict(nom='Metal007', teintes=(0xA07A38, 0xD3AE62, 0xEDD293), contraste=0.13, rug=0.30, d_rug=0.06, force=0.6, part=0.1, metal=0.82)          # étuis neufs : plus clairs que ceux des armes, et un peu de diffus, faute de décor à refléter
P['acier'] = dict(nom='Metal009', teintes=(0x5F6468, 0x82868A, 0xA2A5A8), contraste=0.10, rug=0.42, d_rug=0.05, force=0.6, metal=0.82)
P['cuivre'] = dict(nom='Metal007', teintes=(0x5E2F1C, 0x9A5434, 0xC47E58), contraste=0.15, rug=0.34, d_rug=0.06, force=0.6, metal=1.0)
P['alu'] = dict(nom='Metal009', teintes=(0x8A8C8E, 0xA9ABAD, 0xC4C6C8), contraste=0.10, rug=0.36, d_rug=0.05, force=0.6, metal=1.0)


def matiere(nom):
    if nom in P or nom == 'usure':
        assert nom == 'usure' or co.photo(P[nom]['nom'], 'diff') is not None, 'photo absente (photos.sh) : ' + P[nom]['nom']
        return co_matiere(nom)
    g = 9100 + 10 * volumes.M[nom]
    fin, large = bruit(g, 60, 256), bruit(g + 1, 0, 5)
    plat = lambda a, b, c, r, me=0.0: (teinte(0.5 + fin * 0.08 + large * 0.1, a, b, c), fin * 0.1, np.clip(r + fin * 0.03, 0, 1), me)
    return {'encre': plat(0x101010, 0x171716, 0x22221F, 0.7), 'jaune': plat(0xA98A17, 0xCDA824, 0xDCBE46, 0.55), 'rouge': plat(0x7C1810, 0xA32519, 0xBA3A2C, 0.55), 'orange': plat(0xA0480E, 0xC96014, 0xDC7A2C, 0.55),
            'vert': plat(0x1F4A2A, 0x2C6338, 0x3D7A49, 0.55), 'verre': plat(0x120E10, 0x241A1C, 0x3A2A2C, 0.08)}[nom]


co_matiere, co.matiere = co.matiere, matiere


# ------------------------------------------------------------------------------------------------ briques
def corps(v, prof, mats, cotes=32, us=0.12):
    """Révolution (z, rayon) d'arrière en avant, coupée aux changements de matière : mats = [(z de départ, matière)…]."""
    B = [m[0] for m in mats[1:]]
    Q = []
    for (a, r), (b, s) in zip(prof, prof[1:]):
        c = sorted(z for z in B if min(a, b) < z < max(a, b))
        Q += [(a, r)] + [(z, r + (s - r) * (z - a) / (b - a)) for z in c]
    Q.append(prof[-1])
    if v.n < 2:                                                      # longues viroles : deux coupes près des bouts, l'ombre des soudures et des ceintures ne s'étale plus sur toute la longueur
        T = abs(prof[-1][0] - prof[0][0])
        E = []
        for (a, r), (b, s) in zip(Q, Q[1:]):
            e = min(.045 * T, .22 * abs(b - a))
            E += [(a, r)] + ([(a + math.copysign(e, b - a), r + (s - r) * e / abs(b - a)), (b - math.copysign(e, b - a), s + (r - s) * e / abs(b - a))] if abs(b - a) > .10 * T else [])
        Q = E + [Q[-1]]
    for i, (z, m) in enumerate(mats):
        f = mats[i + 1][0] if i + 1 < len(mats) else 9e9
        S = [q for q in Q if (z - 1e-6 <= q[0] or i == 0) and q[0] <= f + 1e-6]
        if len(S) > 1:
            v.tour((0, 0, 0), (0, 0, 1), S, m, cotes, us)
    return v


def ogive(z0, r, z1, bout, n=7, p=1.75):
    """Ogive de (z0, r) à (z1, bout)."""
    return [(z0 + (z1 - z0) * k / n, bout + (r - bout) * (1 - (k / n) ** p)) for k in range(1, n + 1)]


def ailettes(v, n, P, ep, mat, a0=0.0, biais=0.0, us=0.35):
    """n plaques radiales : contour P (z, rayon)."""
    for k in range(n):
        v.a((0, 0, 0), rot('z', a0 + 360 * k / n))
        v.profil([(z, r) for z, r in P], -ep / 2, ep / 2, 'zy', mat, us=us)
    return v.a()


def fusee(v, z, r, h, mat='laiton', bout=.35):
    """Fusée d'ogive : embase moletée, cône, membrane."""
    corps(v, [(z, r * 1.03), (z + h * .16, r * 1.03), (z + h * .17, r * .94), (z + h * .34, r * .90), (z + h * .85, r * (bout + .12)), (z + h, r * bout), (z + h, 0)], [(z, mat)], 24, .3)
    if v.n == 0:
        for k in (0, 180):                                           # encoches de la clé
            v.a((0, 0, 0), rot('z', k)).pave(-r * .16, r * .16, r * .90, r * 1.05, z + h * .02, z + h * .14, 'acier', ch=.4)
        v.a()


def ceinture(v, z, r, l, mat='cuivre'):
    if v.n < 2:
        S = [(z, r), (z + l * .08, r * 1.028)]
        for k in range(3 if v.n == 0 else 0):
            S += [(z + l * (.28 + .22 * k), r * 1.028), (z + l * (.30 + .22 * k), r * 1.012), (z + l * (.34 + .22 * k), r * 1.012), (z + l * (.36 + .22 * k), r * 1.028)]
        v.tour((0, 0, 0), (0, 0, 1), S + [(z + l * .92, r * 1.028), (z + l, r)], mat, 32, .25)


def pochoir(v, s, h, z, r, mat='encre', angles=(90, -90)):
    """Inscription le long du corps, une ligne par angle (0 : dessus)."""
    if v.n:
        return
    for a in angles:
        v.a((0, 0, 0), rot('z', a))
        v.texte(s, h, (0, r + .3, z), (0, 0, 1), (1, 0, 0), mat)
    v.a()


def anneaux(v, zs, r, h=38, mat='acier'):
    """Anneaux de suspension soudés sur le dos."""
    for z in zs:
        v.cyl((0, r - 6, z), (0, r + 6, z), 16, mat, 12, 2)
        if v.n < 2:
            v.tige([(0, r + 4 + h * .62 * math.sin(a) if 0 < a < math.pi else r + 4, z + 17 * math.cos(a)) for a in np.linspace(0, math.pi, 7)], 5, mat, 6)


def douille(L, rb, rc, col, bourrelet, mat, culot=None, epaule=.12):
    """Étui : culot, gorge ou bourrelet, corps conique, épaule, collet ouvert. z de 0 à L ; rb, rc : rayons au culot et au collet."""
    def f(v):
        c = L - col
        corps(v, [(0, 0), (0, bourrelet - 1), (1, bourrelet), (max(2.5, L * .012), bourrelet), (max(3, L * .014), rb * .93), (L * .026, rb * .93), (L * .034, rb), (c - L * epaule * (rb > rc * 1.04), rb - (rb - rc) * (.25 if rb > rc * 1.04 else 1)), (c, rc), (L, rc), (L, rc * .95), (L - col * .7, rc * .95), (L - col * .7, 0)], [(-1, mat)], 36, .18)
        r = bourrelet * .24                                          # vis porte-amorce
        v.tour((0, 0, .2), (0, 0, -1), [(0, r), (.5, r), (.5, r * .55), (.1, r * .5), (.1, 0)], culot or 'laiton', 16, .3)
    return f


# ------------------------------------------------------------------------------------------------ obus
def obus(D, L, mat, bandes=(), nez='fusee', culot=.86, ceint=(.14,), renfort=True, og=.45, texte=None, encre='p_blanc', etui=None, fus='laiton', fuh=.16):
    """Obus gyrostabilisé. culot : rayon de l'arrière ; ceint : place des ceintures ; og : part de l'ogive ; bandes : (place, largeur, matière)."""
    def f(n):
        v, r, z0 = Volume(n), D / 2, -L * .42
        z = lambda t: z0 + L * t
        fin = 1 - fuh if nez == 'fusee' else 1
        bout = r * (.42 if nez == 'fusee' else .03 if nez == 'pointe' else .5)
        S = [(z(0), 0), (z(0), r * culot * .96), (z(.012), r * culot), (z(.09), r * .985), (z(1 - og), r * .985)]
        if renfort:
            S += [(z(1 - og + .004), r), (z(1 - og + .05), r)]
        S += ogive(z(1 - og + (.055 if renfort else 0)), r * .985, z(fin), bout, p=1.6 if nez != 'plat' else 3.2)
        if nez != 'fusee':
            S.append((z(1) + .1, 0))
        M = [(-9e9, mat)]
        for t, l, m in sorted(bandes):
            M += [(z(t), m), (z(t + l), mat)]
        corps(v, S, M)
        for t in ceint:
            ceinture(v, z(t), r * .985, L * .035)
        if nez == 'fusee':
            fusee(v, z(fin), r * .42, L * fuh, fus)
        if texte:
            for i, s in enumerate(texte):
                pochoir(v, s, r * .30, z(.40), r * .985, encre, ((90, -90), (40, -140))[i])
        d = None
        if etui:
            d = Volume(n)
            etui(d)
            for i, s in enumerate(d.S):                              # l'obus est serti dans le collet
                s[0].z += z0 - (etui.L - L * .10)
        return v, d, None
    return f


def etui(L, rb, rc, col, bou, mat='laiton', **k):
    f = douille(L, rb, rc, col, bou, mat, **k)
    f.L = L
    return f


def a_ailettes(D, L, mat, sonde=True, nb=6, env=None, rq=.42, bandes=(), texte=None, encre='p_blanc', etuis=None, lame=None, fus='laiton'):
    """Obus à charge creuse ou explosif à ailettes déployantes : tête cylindrique, sonde ou fusée, poutre, empennage."""
    def f(n):
        v, w, r = Volume(n), Volume(n), D / 2
        z0, z1 = -L * .5, L * .5
        zq, zt = z0 + L * .30, z1 - (L * .30 if sonde else L * .13)
        S = [(z0, 0), (z0, r * rq * .8), (z0 + L * .02, r * rq), (zq - L * .05, r * rq), (zq + L * .03, r * .90), (zq + L * .045, r * .985), (zq + L * .08, r)]
        S += [(zq + L * .10, r), (zq + L * .105, r * .97), (zt - L * .10, r * .97), (zt - L * .095, r), (zt - L * .06, r)] if sonde else [(zq + L * .14, r), (zq + L * .145, r * .98)]
        S += [(zt, r * .82), (zt + 1, r * .32), (z1 - L * .05, r * .28), (z1 - L * .04, r * .34), (z1 - L * .008, r * .32), (z1, r * .2), (z1, 0)] if sonde else ogive(z0 + L * .46, r * .98, zt, r * .40)
        M = [(-9e9, 'acier'), (zq - L * .05, mat)]
        for t, l, m in sorted(bandes):
            M += [(z0 + L * t, m), (z0 + L * (t + l), mat)]
        if sonde:
            M += [(z1 - L * .04, 'acier')]
        corps(v, S, M)
        if not sonde:
            fusee(v, zt, r * .40, L * .13, fus)
        R = (env or D * 1.9) / 2                                     # ailettes pliées le long de la poutre, puis ouvertes
        ra, h = r * rq, L * .16
        if v.n < 2:
            ailettes(v, nb, [(z0 + 3, ra * .8), (z0 + h, ra * .8), (z0 + h * .97, r * .93), (z0 + h * .2, r * .93), (z0 + 3, r * .7)], max(1.6, D * .022), 'alu')
        ailettes(w, nb, [(z0 + h * .55, ra * .8), (z0 + h * .95, ra * .9), (z0 + h * .30, R), (z0 - h * .02, R * .98), (z0 + h * .15, ra * .9)], max(1.8, D * .025), 'alu')
        if texte:
            pochoir(v, texte, r * .30, z0 + L * .52, r * .985, encre)
        d = None
        if etuis:
            d = Volume(n)
            etuis(d)
            for q in d.S:
                q[0].z += zq - (etuis.L - L * .16)
        return v, d, w
    return f


def fleche(D, L, env, nb, mat='acier', etuis=None, sabot=None, calibre=115):
    """Obus-flèche : barreau, coiffe, empennage. Le sabot et l'étui forment la pièce 1 : ils restent derrière."""
    def f(n):
        v, r, z0 = Volume(n), D / 2, -L * .5
        z = lambda t: z0 + L * t
        S = [(z(0), 0), (z(0), r * .75), (z(.015), r * .9), (z(.10), r * .9), (z(.13), r)]
        if v.n == 0:                                                 # gorges où mordent les secteurs du sabot
            for k in range(9):
                t = .42 + .022 * k
                S += [(z(t), r), (z(t + .004), r * .93), (z(t + .012), r * .93), (z(t + .016), r)]
        corps(v, S + [(z(.80), r), (z(.86), r * .92), (z(.99), r * .10), (z(1), 0)], [(-9e9, mat), (z(.80), 'alu')], 24)
        ailettes(v, nb, [(z(.005), r * .7), (z(.17), r * .7), (z(.12), env / 2), (z(.0), env / 2)], max(2, D * .08), 'alu')
        d = Volume(n)
        R = calibre / 2
        d.tour((0, 0, 0), (0, 0, 1), [(z(.40), r * 1.02), (z(.41), R * .55), (z(.46), R * .62), (z(.50), R * .985), (z(.58), R * .985), (z(.60), R * .60), (z(.66), R * .5), (z(.70), r * 1.02)], 'alu', 36, .2)
        ceinture(d, z(.515), R * .985, L * .035)
        if etuis:
            q = Volume(n)
            etuis(q)
            for s in q.S:
                s[0].z += z(.50) - etuis.L + 8
            b = len(d.S)
            d.S += q.S
            d.T += [tuple(i + b for i in t) for t in q.T]
        return v, d, None
    return f


def balle(D, L, mat_balle, pointe, anneau, LD, rb, rim, col, mat='laiton', nez='pointe'):
    """Cartouche de mitrailleuse ou de canon automatique : balle, puis étui."""
    def f(n):
        v, r = Volume(n), D / 2
        z0 = -L * .42
        z = lambda t: z0 + L * t
        S = [(z(0), 0), (z(0), r * .80), (z(.14), r), (z(.44), r)] + ogive(z(.44), r, z(1 if nez == 'pointe' else .86), r * (.07 if nez == 'pointe' else .55), p=1.7) + ([(z(1) + .05, 0)] if nez == 'pointe' else [])
        corps(v, S, [(-9e9, mat_balle), (z(.62 if anneau else .66), anneau or mat_balle), (z(.68), pointe or mat_balle)], 20)
        if nez != 'pointe':
            fusee(v, z(.86), r * .55, L * .14, 'laiton', .5)
            ceinture(v, z(.20), r * .99, L * .07)
        d = Volume(n)
        douille(LD, rb, r * 1.03, col, rim, mat)(d)
        for s in d.S:
            s[0].z += z(.30) - LD
        return v, d, None
    return f


def bombe_mortier(D, L, mat, bande=None, texte=None):
    def f(n):
        v, r, z0 = Volume(n), D / 2, -L * .52
        z = lambda t: z0 + L * t
        S = [(z(0), 0), (z(0), r * .30), (z(.30), r * .30), (z(.34), r * .42), (z(.48), r * .80), (z(.58), r * .97), (z(.585), r)]
        for k in range(3 if n == 0 else 0):                          # gorges d'étanchéité
            S += [(z(.60 + k * .012), r), (z(.602 + k * .012), r * .96), (z(.606 + k * .012), r * .96), (z(.608 + k * .012), r)]
        S += [(z(.66), r)] + ogive(z(.66), r * .98, z(.88), r * .46, p=1.9)
        corps(v, S, [(-9e9, 'alu'), (z(.32), mat)] + ([(z(.70), bande), (z(.735), mat)] if bande else []))
        fusee(v, z(.88), r * .46, L * .12, 'alu')
        ailettes(v, 8, [(z(.0), r * .25), (z(.17), r * .25), (z(.14), r * .90), (z(.02), r * .90)], 1.6, 'alu')
        if n == 0:
            for k in range(8):                                       # relais de poudre, en anneau sur la queue
                a = math.pi / 4 * k
                v.cyl((r * .42 * math.cos(a), r * .42 * math.sin(a), z(.20)), (r * .42 * math.cos(a), r * .42 * math.sin(a), z(.28)), r * .13, 'p_blanc', 8, 1)
        if texte:
            pochoir(v, texte, r * .26, z(.64), r, 'jaune')
        return v, None, None
    return f


# ------------------------------------------------------------------------------------------------ roquettes
def roquette(D, L, mat, tete, lt, mt, nb, env, corde, creuse=False, textes=None, tuyeres=1, fixe=False, fus='laiton', bande=None):
    """Tube-moteur, tête, fusée ; ailettes ouvertes en vol (pièce 2)."""
    def f(n):
        v, w, r, R = Volume(n), Volume(n), D / 2, tete / 2
        z0 = -L * .5
        zt = L * .5 - lt
        S = [(z0, 0), (z0, r * .62), (z0 + 1, r * .95), (z0 + corde * .06, r), (zt - 8, r), (zt, R if R > r else r * 1.0), (zt + 2, R)]
        S += [(zt + lt * .42, R)] + ogive(zt + lt * .42, R, L * .5 - (lt * .16 if not creuse else lt * .26), R * (.42 if not creuse else .24), p=1.6 if not creuse else 1.05)
        M = [(-9e9, mat), (zt, mt)] + ([(zt + lt * .10, bande), (zt + lt * .18, mt)] if bande else [])
        corps(v, S, M, 28)
        if creuse:
            corps(v, [(L * .5 - lt * .26, R * .24), (L * .5 - lt * .03, R * .20), (L * .5, R * .12), (L * .5, 0)], [(-9e9, 'acier')], 16)
        else:
            fusee(v, L * .5 - lt * .16, R * .42, lt * .16, fus)
        if n < 2:                                                    # divergent des tuyères
            for k in range(tuyeres):
                a = 2 * math.pi * k / max(1, tuyeres)
                q = (0, 0) if tuyeres == 1 else (r * .52 * math.cos(a), r * .52 * math.sin(a))
                g = r * (.62 if tuyeres == 1 else .24)
                v.tour((*q, z0 - .5), (*q, z0 + 99), [(-1, g * 1.15), (-1, g), (g * .8, g * .5), (g * .8, 0)], 'acier', 14, .3)
        c, e = corde, env / 2
        if n < 2 and not fixe:
            ailettes(v, nb, [(z0 + 2, r * .92), (z0 + c, r * .92), (z0 + c, r * 1.03), (z0 + 4, r * 1.03)], max(1, D * .02), 'acier')
        ailettes(w, nb, ([(z0 + c * .20, r * .9), (z0 + c * .44, r * .9), (z0 - c * .30, e), (z0 - c * .46, e * .98)] if not fixe else [(z0 + 4, r * .9), (z0 + c, r * .9), (z0 + c * .88, e), (z0 + c * .06, e)]), max(1.2, D * .022), 'acier' if not fixe else mat)
        if textes:
            pochoir(v, textes[0], r * .34, zt - L * .16, r, textes[1])
        return v, None, w
    return f


def panier(D, L, tubes, r0, mat, nez, calibre, ident, plein):
    """Panier à roquettes : fût, tubes ouverts à l'avant, sangles, prise ; pièce 1 : les têtes qui dépassent."""
    def f(n):
        v, w, R = Volume(n), Volume(n), D / 2
        a, b = -L / 2, L / 2
        corps(v, [(a, 0), (a, R * .55), (a + L * .05, R * .80), (a + L * .16, R * .98), (a + L * .18, R), (b - L * nez, R), (b - L * nez * .55, R * .985), (b - 2, R * .955), (b, R * .92), (b - 1, R * .90), (b - 6, R * .90)], [(-9e9, mat), (b - L * nez * .4, 'acier')], 40)
        T = [(0, 0)] if tubes[0] == 1 else []
        for c, m in enumerate(tubes[0 if tubes[0] != 1 else 1:]):
            q = r0[c]
            T += [(q * math.cos(2 * math.pi * k / m + .2 * c), q * math.sin(2 * math.pi * k / m + .2 * c)) for k in range(m)]
        v.tour((0, 0, b - 6), (0, 0, b), [(0, R * .90), (0, 0)], 'alu', 40, .1)
        g = calibre / 2 + 1.5
        for x, y in T:
            if n < 2:
                v.tour((x, y, b - 5.6), (x, y, b + 99), [(0, g * 1.12), (4.5, g * 1.12), (4.5, g), (.3, g * .98)], 'acier', 12, .2)
            v.tour((x, y, b - 5.4), (x, y, b + 99), [(0, g), (0, 0)], 'encre', 12)
            if plein:
                h = calibre * 1.9
                corps(w.a((x, y, b - 5)), [(0, calibre * .49), (h * .45, calibre * .49)] + ogive(h * .45, calibre * .49, h * .85, calibre * .2, 4) + [(h * .86, calibre * .17), (h, calibre * .10), (h, 0)], [(-9e9, plein), (h * .85, 'laiton')], 12)
        w.a()
        for t in (.30, .62):
            v.tour((0, 0, a + L * t), (0, 0, 9e3), [(0, R), (1, R * 1.018), (L * .022, R * 1.018), (L * .022 + 1, R)], mat, 40, .3)
        v.pave(-24, 24, R - 5, R + 14, -190, 190, mat, ch=4)
        anneaux(v, (-125, 125), R + 12, 24)
        pochoir(v, ident, R * .22, a + L * .46, R, 'encre' if mat != 'p_olive' else 'jaune')
        if n == 0:
            v.rivets([(R * math.sin(q), R * math.cos(q), a + L * .88) for q in np.linspace(0, 2 * math.pi, 16, endpoint=False)], 3.4, (0, 0, 1))
        return v, w if plein else None, None
    return f


# ------------------------------------------------------------------------------------------------ bombes
def bombe(D, L, mat, queue, bandes=(), texte=(), encre='encre', nez='fusee', suspension=(125, -125)):
    """queue : 'anneau' (FAB M-62 : quatre plans et une couronne), 'boite' (FAB-500), 'cone' (Mk 80 : quatre dérives basses), 'frein' (Mk 82 Snakeye : quatre volets)."""
    def f(n):
        v, w, r = Volume(n), None, D / 2
        z0 = -L * .5
        z = lambda t: z0 + L * t
        us = queue in ('cone', 'frein')
        if us:                                                       # profil Aero 1A, tout en courbe
            S = [(z(0), 0), (z(0), r * .30), (z(.05), r * .36), (z(.20), r * .62), (z(.31), r * .86), (z(.40), r * .97), (z(.50), r)] + ogive(z(.50), r, z(.955), r * .22, 10, 2.0)
        else:                                                        # corps soudé en tôle épaisse, anneau antiricochet
            S = [(z(0), 0), (z(0), r * .34), (z(.03), r * .38), (z(.26), r * .90), (z(.29), r), (z(.70), r)] + ogive(z(.70), r, z(.93), r * .36, 8, 2.1)
        M = [(-9e9, mat)]
        for t, l, m in sorted(bandes):
            M += [(z(t), m), (z(t + l), mat)]
        corps(v, S, M, 40)
        if n < 2:                                                    # cordons de soudure, bourrelet de nez
            for t in ((.29, .70) if not us else (.36,)):
                v.tour((0, 0, z(t)), (0, 0, 9e3), [(-5, r), (-2, r * 1.012), (3, r * 1.012), (6, r)], mat, 40, .5)
            if not us:
                v.tour((0, 0, z(.845)), (0, 0, 9e3), [(0, r * .70), (4, r * .80), (18, r * .79), (30, r * .62)], mat, 36, .4)
        if nez == 'fusee':
            fusee(v, z(.955 if us else .93), r * (.22 if us else .36), L * (.045 if us else .07), 'alu' if us else 'laiton')
            if n == 0:                                               # moulinet d'armement
                c = z(1) - 8
                for k in range(4):
                    v.a((0, 0, c), rot('z', 90 * k)).pave(-6, 6, 4, r * .30, -1, 1, 'alu', ch=.3)
                v.a()
        anneaux(v, suspension, r)
        if queue == 'anneau' or queue == 'boite':
            c, e = L * .19, r * (1.0 if queue == 'anneau' else 1.0)
            ailettes(v, 4, [(z(0) - 4, r * .32), (z(.24), r * .84), (z(.17), e), (z(0) - 4, e)], 4, mat, 45)
            v.tour((0, 0, z(0) - 4), (0, 0, 9e3), [(0, e * .985), (0, e), (c * .55, e), (c * .55, e * .985), (0, e * .985)], mat, 40, .5)
            if n == 0 and queue == 'boite':
                v.tour((0, 0, z(.115)), (0, 0, 9e3), [(0, e * .985), (0, e), (c * .22, e), (c * .22, e * .985), (0, e * .985)], mat, 40, .5)
        else:
            e = r * (1.38 if queue == 'cone' else 1.02)
            if queue == 'cone':
                ailettes(v, 4, [(z(0), r * .28), (z(.235), r * .60), (z(.10), e), (z(.012), e)], 5, mat, 45)
            else:
                v.tour((0, 0, z(0) - 30), (0, 0, 9e3), [(0, 0), (0, r * .50), (24, r * .50), (24, r * .30)], mat, 28, .4)
                ailettes(v, 4, [(z(0) - 26, r * .3), (z(.27), r * .75), (z(.25), r * .80), (z(.0) - 26, r * .98)], 9, mat, 45)
                w = Volume(n)                                        # volets ouverts : ils freinent la bombe et laissent l'avion s'éloigner
                for k in range(4):
                    R = rot('z', 45 + 90 * k) @ rot('x', -72)
                    w.a(tuple(rot('z', 45 + 90 * k) @ __import__('mathutils').Vector((0, r * .72, z(.24)))), R)
                    w.pave(-r * .34, r * .34, -4, 4, -L * .27, 0, mat, ch=2)
                    w.pave(-r * .10, r * .10, 4, 14, -L * .25, -10, 'acier', ch=2)
                w.a()
        for i, s in enumerate(texte):
            pochoir(v, s, r * .20, z(.52 if not us else .56), r * (1 if i == 0 else .995), encre, ((68, -68), (96, -96), (40, -40))[i])
        return v, None, w
    return f


# ------------------------------------------------------------------------------------------------ missiles
def missile(D, L, sections, plans, nez, bandes=(), textes=(), queue=None, tuyere=.7):
    """sections : [(part de L, rayon relatif)] ; plans : [(nombre, angle, contour (place, rayon m → mm), épaisseur, matière)] ; nez : 'ir' (dôme de verre) ou 'radio' (ogive)."""
    def f(n):
        v, r, z0 = Volume(n), D / 2, -L * .5
        z = lambda t: z0 + L * t
        dome = r * sections[-1][1]
        S = [(z(0), 0), (z(0), r * tuyere)] + [(z(t), r * q) for t, q in sections]
        S += [(z(1) - dome * .95 + dome * .95 * math.sin(a), max(.0, dome * math.cos(a)) if a < 1.57 else 0) for a in np.linspace(0, math.pi / 2, 8)][1:] if nez == 'ir' else []
        M = [(-9e9, 'p_blanc' if nez == 'ir' else 'p_olive')]
        for t, l, m in sorted(bandes):
            M += [(z(t), m), (z(t + l), M[0][1])]
        if nez == 'ir':
            M += [(z(1) - dome * 1.02, 'verre')]
        corps(v, S, M, 32)
        if n < 2:
            v.tour((0, 0, z(0) - .5), (0, 0, 9e3), [(-1, r * tuyere * 1.05), (-1, r * tuyere), (r * .5, r * tuyere * .45), (r * .5, 0)], 'encre', 20, .2)
            for t in (.18, .34, .52, .70, .86):                      # joints de tronçons, vis
                q = float(np.interp(t, [s[0] for s in sections], [s[1] for s in sections])) * r
                v.tour((0, 0, z(t)), (0, 0, 9e3), [(0, q), (.6, q * 1.012), (5, q * 1.012), (5.6, q)], 'alu', 32, .4)
                if n == 0:
                    for k in range(8):
                        v.a((0, 0, 0), rot('z', 22 + 45 * k)).cyl((0, q * .98, z(t) + 14), (0, q * 1.012, z(t) + 14), 2.6, 'acier', 6)
                    v.a()
        for nb, a0, P, ep, mat in plans:
            ailettes(v, nb, [(z(t), h) for t, h in P], ep, mat, a0)
        if queue:
            queue(v, z, r)
        for s, t, h, m in textes:
            pochoir(v, s, r * h, z(t), r, m, (45, -135))
        return v, None, None
    return f


def rollerons(v, z, r):                                               # K-13 : roues gyroscopiques au bout des ailes, lancées par le vent
    for k in range(4):
        v.a((0, 0, 0), rot('z', 45 + 90 * k))
        if v.n < 2:
            v.pave(-4, 4, 232, 262, z(.012), z(.052), 'alu', ch=1)
            v.cyl((-7, 250, z(.026)), (7, 250, z(.026)), 20, 'acier', 14, 1.5)
    v.a()


def queue_9m17(v, z, r):                                              # traceur, tuyères latérales, antenne
    for k in (0, 180):
        v.a((0, 0, 0), rot('z', k)).cyl((r * .62, 0, z(0) - 14), (r * .62, 0, z(0) + 40), 15, 'acier', 12, 2)
        v.cyl((0, r * .98, z(.44)), (0, r * 1.14, z(.40)), 13, 'acier', 12, 2)
    v.a()


BOMBE_US = [(.80, .035, 'jaune')]
MODELES = {
    'obus_100_ap': obus(100, 390, 'p_noir', nez='pointe', og=.52, ceint=(.13, .19), texte=('100 БР-412Д',), etui=etui(695, 62, 50.5, 90, 73.5)),
    'obus_100_apds': obus(100, 215, 'alu', [(.62, .5, 'acier')], nez='pointe', og=.66, ceint=(.10,), culot=.95, renfort=False, etui=etui(695, 62, 50.5, 90, 73.5)),
    'obus_100_heat': a_ailettes(100, 610, 'p_gris', bandes=[(.47, .03, 'rouge')], texte='3БК5М', encre='encre', etuis=etui(695, 62, 50.5, 90, 73.5)),
    'obus_100_he': obus(100, 492, 'p_gris', og=.42, ceint=(.10,), texte=('100 ОФ-412',), encre='encre', etui=etui(695, 62, 50.5, 90, 73.5)),
    'obus_115_fleche': fleche(42, 548, 113, 6, etuis=etui(728, 73.5, 58.5, 110, 78.5, 'acier'), calibre=115),
    'obus_115_heat': a_ailettes(115, 682, 'p_gris', bandes=[(.47, .03, 'rouge')], texte='3БК4М', encre='encre', etuis=etui(728, 73.5, 58.5, 110, 78.5, 'acier')),
    'obus_115_he': a_ailettes(115, 645, 'p_gris', sonde=False, texte='115 ОФ-18', encre='encre', etuis=etui(728, 73.5, 58.5, 110, 78.5, 'acier')),
    'obus_105_fleche': fleche(33, 420, 90, 6, etuis=etui(617, 68.5, 53.5, 95, 73.5), calibre=105),
    'obus_105_heat': a_ailettes(105, 640, 'p_noir', nb=6, bandes=[(.50, .025, 'jaune')], texte='105 HEAT-T M456', encre='jaune', etuis=etui(617, 68.5, 53.5, 95, 73.5)),
    'obus_105_hesh': obus(105, 468, 'p_noir', [(.52, .035, 'jaune')], nez='plat', og=.40, culot=.97, ceint=(.10,), renfort=False, texte=('105 TK HESH',), encre='jaune', etui=etui(617, 68.5, 53.5, 95, 73.5)),
    'obus_90_heat': a_ailettes(90, 520, 'p_olive', nb=6, bandes=[(.46, .03, 'jaune')], texte='90 HEAT', encre='jaune', etuis=etui(350, 47, 45.5, 60, 52)),
    'obus_90_he': a_ailettes(90, 500, 'p_olive', sonde=False, nb=6, bandes=[(.60, .03, 'jaune')], texte='90 HE', encre='jaune', etuis=etui(350, 47, 45.5, 60, 52)),
    'pg15v': a_ailettes(73, 640, 'p_olive', nb=6, env=230, rq=.40, bandes=[(.62, .02, 'encre')], texte='ПГ-15В', encre='encre'),
    'og15v': a_ailettes(73, 620, 'p_olive', sonde=False, nb=6, env=230, rq=.40, texte='ОГ-15В', encre='encre'),
    'obus_20': balle(20, 82, 'jaune', None, 'rouge', 139, 14.4, 14.4, 24, nez='fusee'),
    'obus_20_ap': balle(20, 80, 'p_noir', 'p_noir', 'jaune', 139, 14.4, 14.4, 24),
    'balle_145': balle(14.9, 66, 'cuivre', 'encre', 'rouge', 114, 13.45, 13.5, 19, 'acier'),
    'balle_127': balle(13.0, 64, 'cuivre', 'encre', 'rouge', 108, 10.9, 10.9, 18, 'acier'),
    'obus_23': balle(23, 104, 'p_gris', None, 'vert', 152, 17.1, 17.3, 30, 'acier', nez='fusee'),
    'obus_23_ap': balle(23, 100, 'p_noir', 'p_noir', 'rouge', 152, 17.1, 17.3, 30, 'acier'),
    'obus_30': balle(30, 146, 'p_gris', None, 'jaune', 165, 20, 20, 40, nez='fusee'),
    'obus_30_ap': balle(30, 140, 'p_noir', 'p_noir', 'rouge', 165, 20, 20, 40),
    'obus_76': obus(76.2, 364, 'p_olive', [(.52, .03, 'jaune')], og=.50, ceint=(.10,), texte=('76/62 HE',), encre='jaune', etui=etui(636, 56, 38.5, 90, 62)),
    'mortier_60': bombe_mortier(60, 262, 'p_olive', 'jaune', '60 HE'),
    'mortier_81': bombe_mortier(81, 378, 'p_olive', 'jaune', '81 HE'),
    'mortier_81_fum': bombe_mortier(81, 390, 'p_bleu', 'orange', '81 SMK'),
    'obus_122': obus(121.9, 564, 'p_gris', og=.48, ceint=(.10,), texte=('122 ОФ-462', '21,76 кг'), encre='encre', etui=etui(284, 66, 61.5, 40, 73.5, epaule=0)),
    'obus_122_heat': a_ailettes(121.9, 730, 'p_gris', bandes=[(.47, .03, 'rouge')], texte='122 БК-13', encre='encre', etuis=etui(284, 66, 61.5, 40, 73.5, epaule=0)),
    'obus_130': obus(130, 671, 'p_gris', og=.60, culot=.80, ceint=(.13, .19), texte=('130 ОФ-482М',), encre='encre', etui=etui(845, 82, 65.5, 110, 90)),
    'obus_130_ap': obus(130, 560, 'p_noir', nez='pointe', og=.55, culot=.84, ceint=(.13, .19), texte=('130 БР-482',), etui=etui(845, 82, 65.5, 110, 90)),
    'obus_155': None,
    'grad': roquette(121.9, 2870, 'p_olive', 121.9, 640, 'p_olive', 4, 226, 260, textes=('9М22У', 'encre'), tuyeres=7),
    's5_m': roquette(55, 915, 'acier', 57, 250, 'p_gris', 8, 232, 130, textes=('С-5М', 'encre')),
    's5_k': roquette(55, 1000, 'acier', 57, 330, 'p_gris', 8, 232, 130, creuse=True, textes=('С-5К', 'encre'), bande='rouge'),
    'sneb': roquette(66, 910, 'alu', 68, 330, 'p_olive', 8, 240, 110, textes=('SNEB 68', 'encre'), bande='jaune'),
    'sneb_c': roquette(66, 910, 'alu', 68, 330, 'p_noir', 8, 240, 110, creuse=True, textes=('SNEB 68', 'encre'), bande='jaune'),
    'fab250': bombe(300, 1924, 'p_gris', 'anneau', texte=('ФАБ-250 М-62', 'ТГАФ-5'), encre='encre'),
    'fab500': bombe(400, 2425, 'p_gris', 'boite', texte=('ФАБ-500 М-62', 'ТГАФ-5'), encre='encre'),
    'ofab100': bombe(273, 1300, 'p_gris', 'anneau', texte=('ОФАБ-100-120',), encre='encre'),
    'mk81': bombe(229, 1880, 'p_olive', 'cone', BOMBE_US, ('BOMB GP 250 LB', 'MK 81 MOD 1'), 'jaune', suspension=(178, -178)),
    'mk82': bombe(273, 2210, 'p_olive', 'cone', BOMBE_US, ('BOMB GP 500 LB', 'MK 82 MOD 1'), 'jaune', suspension=(178, -178)),
    'mk82f': bombe(273, 2170, 'p_olive', 'frein', BOMBE_US, ('BOMB GP 500 LB', 'MK 82 SNAKEYE'), 'jaune', suspension=(178, -178)),
    'r3s': missile(127, 2830, [(.01, .98), (.93, 1), (.955, .92), (.972, .60)], [(4, 45, [(.0, 60), (.165, 60), (.045, 264), (.0, 264)], 5, 'p_blanc'), (4, 45, [(.775, 58), (.885, 58), (.79, 200), (.775, 200)], 4, 'p_blanc')], 'ir', [(.30, .012, 'marron'), (.62, .012, 'jaune')], [('Р-3С', .48, .5, 'encre')], rollerons),
    'r60': missile(120, 2090, [(.01, .95), (.86, 1), (.90, .94), (.965, .52)], [(4, 45, [(.0, 55), (.33, 55), (.10, 195), (.0, 195)], 5, 'p_blanc'), (4, 45, [(.80, 56), (.875, 56), (.835, 140), (.80, 140)], 4, 'p_gris'), (4, 45, [(.905, 50), (.94, 45), (.935, 85), (.905, 85)], 3, 'p_gris')], 'ir', [(.40, .014, 'marron'), (.60, .014, 'jaune')], [('Р-60', .50, .5, 'encre')]),
    'magic': missile(157, 2720, [(.01, .95), (.90, 1), (.94, .86), (.968, .50)], [(4, 45, [(.0, 74), (.13, 74), (.07, 330), (.0, 330)], 6, 'p_blanc'), (4, 45, [(.80, 74), (.86, 74), (.835, 180), (.80, 180)], 5, 'p_blanc'), (4, 45, [(.875, 74), (.93, 70), (.905, 235), (.875, 235)], 5, 'p_blanc')], 'ir', [(.36, .016, 'marron'), (.66, .016, 'jaune')], [('MAGIC', .52, .5, 'encre')]),
    '9m17': missile(148, 1160, [(.02, .80), (.14, .88), (.30, 1), (.66, 1), (.74, .92), (.90, .62), (.985, .20), (1.0, .0)], [(4, 45, [(.02, 60), (.50, 72), (.14, 340), (.02, 340)], 6, 'p_olive')], 'radio', [(.60, .02, 'encre')], [('9М17П', .44, .42, 'encre')], queue_9m17, .55),
    'panier_ub16': panier(320, 1680, (4, 12), (45, 112), 'p_gris', .10, 57, 'УБ-16-57', 'p_gris'),
    'panier_ub32': panier(481, 1830, (4, 11, 17), (45, 118, 196), 'p_gris', .12, 57, 'УБ-32', 'p_gris'),
    'panier_matra': panier(400, 1620, (1, 6, 11), (72, 146), 'p_olive', .12, 68, 'MATRA F2', 'p_olive'),
}


def erfb(n):
    """155 mm à portée allongée : ogive sur toute la longueur, quatre tenons, culot fuselé."""
    v, r = Volume(n), 77.5
    L = 938
    z = lambda t: -L * .42 + L * t
    corps(v, [(z(0), 0), (z(0), r * .74), (z(.10), r * .93), (z(.115), r * .99), (z(.24), r * .99)] + ogive(z(.24), r * .985, z(.89), r * .34, 12, 1.65), [(-9e9, 'p_olive'), (z(.62), 'jaune'), (z(.635), 'p_olive')], 44)
    ceinture(v, z(.13), r * .99, L * .035)
    fusee(v, z(.89), r * .34, L * .11, 'laiton', .2)
    for k in range(4):                                               # tenons inclinés comme les rayures
        v.a((0, 0, 0), rot('z', 45 + 90 * k))
        v.profil([(z(.44), r * .55), (z(.55), r * .55), (z(.54), r), (z(.45), r)], -7, 7, 'zy', 'p_olive', us=.4)
    v.a()
    pochoir(v, '155 HE ERFB', r * .30, z(.32), r * .985, 'jaune')
    return v, None, None


MODELES['obus_155'] = erfb


def principal():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    opt = armes.option
    tex = co.couches()
    blocs = []
    for ident, f in MODELES.items():
        q = [f(n) for n in range(3)]
        tri = [sum(v.triangles() for v in p if v) for p in q]
        S = [s[0] for s in q[0][0].S]
        print('%-16s %5d %5d %5d triangles  %4.0f × %4.0f mm' % (ident, *tri, max(s.z for s in S) - min(s.z for s in S), 2 * max(math.hypot(s.x, s.y) for s in S)))
        assert tri[0] > tri[1] > tri[2], ident
        parties = []
        for k in range(3):
            if q[0][k] is None:
                parties.append(None)
                continue
            occ = occulteur([x for x in ([q[0][k]] + ([q[0][0]] if k == 2 else [])) if x], False)
            parties.append([p[k].tableaux(occ, 120.0) for p in q])
        r = max(math.hypot(s.x, s.y) for s in S)
        blocs.append(armes.bloc_arme(ident, dict(tuyere=(0, 0, min(s.z for s in S)), bouche=(0, 0, max(s.z for s in S))) if 'tuyere' in armes.POINTS else {}, 0.0, 0, parties))
    if opt('--sortie'):
        armes.ecrire(opt('--sortie'), N, tex, matieres.comprimer(tex), blocs)


if __name__ == '__main__':
    principal()
