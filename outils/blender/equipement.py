# Organes communs : roues, sièges, planche de bord, moteur, essieux, chenilles, tourelles, canons, inscriptions.
import math

import numpy as np
from tole import V

IDENT = np.eye(3)


def rx(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[1, 0, 0], [0, c, -s], [0, s, c]])


def rz(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])


def ry(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])


def roue(E, piece, R, large, jante=0.62, sculpture='route', style='trous', enjo=True, creux=None, mat_jante='jante', n=30, boulons=5):
    """Roue gauche centrée à l'origine, axe x, face visible vers +x. sculpture : route, tout-terrain, camion, lisse."""
    rj, l = R * jante, large / 2
    creux = l * 0.45 if creux is None else creux
    hf = R - rj
    crampon = {'route': 0.0, 'terrain': 0.022, 'tracteur': 0.035, 'camion': 0.008, 'lisse': 0}[sculpture] * R / 0.4
    Rb = R - crampon
    A = [(-l * 0.72, rj * 0.97), (-l * 0.92, rj + hf * 0.12), (-l, rj + hf * 0.45), (-l * 0.95, Rb - hf * 0.16), (-l * 0.8, Rb - hf * 0.03)]
    if sculpture in ('route', 'camion'):
        p = 0.008 * R / 0.33
        bande = []
        for k in (-0.42, 0.0, 0.42):
            bande += [(l * (k - 0.06), Rb), (l * (k - 0.05), Rb - p), (l * (k + 0.05), Rb - p), (l * (k + 0.06), Rb)]
    else:
        bande = [(-l * 0.4, Rb + 0.002), (l * 0.4, Rb + 0.002)]
    P = A + bande + [(-a, r) for a, r in A[::-1]]
    P = [(a + l, r) for a, r in P]
    E.p(piece, 'pneu', 2).tour((-l, 0, 0), (l, 0, 0), P, n)
    if crampon:
        k = 20 if sculpture == 'terrain' else 16
        for i in range(k):
            for sg in (-1, 1):
                a = 2 * math.pi * (i + (0.5 if sg > 0 else 0)) / k
                M = rx(-a) @ ry(sg * (0.45 if sculpture == 'terrain' else 0.75))
                c = rx(-a) @ V(sg * l * 0.47, Rb + crampon * 0.3, 0)
                E.m('pneu', 0).boite(c, (l * 0.92, crampon * 1.4, R * 2 * math.pi / k * 0.42), 0.004, tourne=M)
    # jante : rebords, voile, moyeu
    J = [(l * 0.74, rj * 1.0), (l * 0.80, rj * 1.02), (l * 0.80, rj * 0.96), (l * 0.70, rj * 0.92), (creux * 0.9, rj * 0.88), (creux * 0.7, rj * 0.80)]
    voile = {'trous': [(creux * 0.95, rj * 0.72), (creux * 1.0, rj * 0.52), (creux * 0.9, rj * 0.40), (creux * 1.0, rj * 0.30)], 'camion': [(creux * 0.4, rj * 0.72), (creux * 0.0, rj * 0.62), (0.0, rj * 0.55), (0.02, rj * 0.45)], 'tole': [(creux * 0.8, rj * 0.7), (creux * 1.05, rj * 0.45), (creux, rj * 0.3)]}[style]
    E.m(mat_jante, 2).tour((0, 0, 0), (1, 0, 0), J + voile + [(voile[-1][0], 0)], n)
    E.m(mat_jante, 1).tour((0, 0, 0), (1, 0, 0), [(-l * 0.74, rj), (-l * 0.8, rj * 1.02), (-l * 0.7, rj * 0.92), (creux * 0.4, rj * 0.88)], n)
    xf = voile[0][0]
    if style in ('trous', 'camion'):
        nt = 10 if style == 'trous' else 8
        for i in range(nt):
            a = 2 * math.pi * i / nt
            c = V(xf + 0.0035 + (0.004 if style == 'camion' else 0), math.cos(a) * rj * 0.70, math.sin(a) * rj * 0.70)
            E.m('chassis', 0).tour(c, c + (1, 0, 0), [(0, rj * 0.085), (0.001, 0)], 8)
    xb = voile[-1][0]
    if enjo:
        k = 0.62 if enjo == 'grand' else 0.40                         # enjoliveur embouti : jonc, gorge, dôme, téton
        E.m('chrome', 1).tour((xf if enjo == 'grand' else xb, 0, 0), (9, 0, 0), [(-0.004, rj * k), (0.010, rj * (k - 0.01)), (0.015, rj * (k - 0.05)), (0.012, rj * (k - 0.10)), (0.022, rj * (k - 0.20)), (0.031, rj * 0.16), (0.031, rj * 0.12), (0.040, rj * 0.10), (0.043, rj * 0.05), (0.044, 0)], 28)
    else:
        E.m('acier', 1).tour((xb, 0, 0), (xb + 1, 0, 0), [(0, rj * 0.2), (l * 0.5, rj * 0.18), (l * 0.55, rj * 0.1), (l * 0.55, 0)], 12)
        for i in range(boulons):
            a = 2 * math.pi * i / boulons
            c = V(xb, math.cos(a) * rj * 0.32, math.sin(a) * rj * 0.32)
            E.m('acier', 0).cyl(c, c + (0.022, 0, 0), 0.011 * R / 0.33, n=6)


def siege(E, p, large=0.48, dossier=0.58, incl=0.28, mat='skai', tete=False, pied=0.16, sens=1, ep=0.13, niv=1):
    """Siège dont le point d'assise (hanche) est p : assise, dossier penché, coutures, glissières."""
    x, y, z = p
    E.p('interieur', mat, niv)
    M = rx(-sens * 0.10)
    E.boite((x, y - 0.10, z + sens * 0.13), (large, ep, 0.50), 0.035, tourne=M)
    D = rx(sens * -incl)
    c = V(x, y - 0.06, z - sens * 0.10) + D @ V(0, dossier / 2, -sens * ep / 2)
    E.boite(c, (large, dossier, ep * 0.85), 0.035, tourne=D)
    if niv == 0 or True:
        E.m(mat, 0)
        for k in (-0.22, 0.0, 0.22):
            E.boite(V(x + k * large, y - 0.10 + ep / 2 + 0.002, z + sens * 0.14), (large * 0.17, 0.012, 0.42), 0.006, tourne=M)
            E.boite(c + D @ V(k * large, 0, sens * ep * 0.43), (large * 0.17, dossier * 0.8, 0.012), 0.006, tourne=D)
    if tete:
        E.boite(V(x, y - 0.06, z - sens * 0.10) + D @ V(0, dossier + 0.10, -sens * ep / 2), (large * 0.5, 0.15, 0.07), 0.025, tourne=D)
    if pied:
        E.m('chassis', 0)
        for k in (-0.36, 0.36):
            E.boite((x + k * large, y - 0.165 - pied / 2, z + sens * 0.12), (0.03, pied, 0.40), 0.004)


def volant(E, centre, r=0.20, incl=0.55, n=44, branches=2, mat='plastique', colonne=True, fin=None):
    """Volant : l'axe de rotation est celui de la colonne ; incl : angle du plan par rapport à la verticale."""
    c = V(*centre)
    ax = V(0, math.sin(incl), -math.cos(incl))                       # vers le conducteur
    M = rx(incl)
    P = [c + M @ V(r * math.cos(t), r * math.sin(t), 0) for t in np.linspace(0, 2 * math.pi, n, endpoint=False)]
    E.p('volant', mat, 1).tube(P, 0.0125, 6, ferme=True)
    for k in range(branches):
        a = math.pi * k if branches == 2 else math.pi / 2 + 2 * math.pi * k / branches
        E.m('chrome' if branches == 2 else mat, 0)
        for e in (-0.012, 0.012):
            E.tube([c + M @ V(0.03 * math.cos(a), 0.03 * math.sin(a) - 0.01 + e, 0.02), c + M @ V(r * 0.97 * math.cos(a), r * 0.97 * math.sin(a) + e * 0.5, 0)], 0.006, 5)
    E.m(mat, 1).cyl(c - ax * 0.035, c + ax * 0.005, 0.045, 0.035, 12)
    E.pivot('volant', c, ax)
    if colonne:
        E.p('interieur', 'plastique', 1).cyl(c - ax * 0.03, V(*fin) if fin is not None else c - ax * 0.42, 0.03, 0.028, 8)
        E.m('plastique', 0).tube([c - ax * 0.06, c - ax * 0.06 + M @ V(0.16, 0.02, 0)], 0.006, 5)


def cadran(E, c, r, incl, piece, a0=-2.2, long=0.82, couleur='feu_orange'):
    """Compteur : cuvette, face graduée (matière cadran), aiguille à part, son axe et sa position au repos."""
    c = V(*c)
    M = rx(incl)
    n = M @ V(0, 0, -1)
    E.p('interieur', 'chrome', 0).tour(c, c + n, [(0.0, r), (0.012, r * 1.06), (0.012, r * 1.13), (0.0, r * 1.15)], 20)
    E.rect(c + n * 0.0015, M @ V(-r, 0, 0), M @ V(0, r, 0), 'cadran')
    if piece:
        u = M @ V(-math.sin(a0), math.cos(a0), 0)
        w = np.cross(n, u)
        E.p(piece, couleur, 0).poser([c + n * 0.005 - u * r * 0.18 - w * r * 0.035, c + n * 0.005 - u * r * 0.18 + w * r * 0.035, c + n * 0.005 + u * r * long], [(0, 1, 2)], ref=c - n)
        E.pivot(piece, c + n * 0.005, n)
        E.p('interieur', 'plastique', 0).tour(c + n * 0.004, c + n, [(0, r * 0.11), (0.004, r * 0.09), (0.005, 0)], 8)


def planche(E, z, y, large, hanche, prof=0.30, haut=0.20, style='bois', cote=1, radio=True, simple=False, volant_=True, rv=0.20, incl=0.50, branches=2):
    """Planche de bord : z de sa face tournée vers les sièges, y de son dessus ; hanche : point d'assise du conducteur."""
    E.p('interieur', 'plastique', 1)
    x = hanche[0]
    C = [(z + prof, y - haut), (z + prof, y), (z + 0.03, y + 0.01), (z - 0.005, y - 0.02), (z + 0.03, y - haut * 0.55), (z + 0.02, y - haut)]
    E.plaque(C, large, 0, 0.0, 0.004)
    # casquette et compteurs devant le conducteur
    yc = y - 0.075 if not simple else y - 0.06
    r = 0.052 if not simple else 0.045
    E.m('plastique', 0).boite((x, y + 0.012, z - 0.0), (0.36, 0.02, 0.12), 0.008)
    E.m('garniture', 0).boite((x, yc, z + 0.013), (0.36, 0.13, 0.03), 0.006)
    cadran(E, (x + 0.075, yc, z - 0.004), r, 0.10, 'a_vit')
    cadran(E, (x - 0.055, yc, z - 0.004), r * 0.92, 0.10, 'a_tr')
    cadran(E, (x - 0.145, yc + 0.025, z - 0.004), 0.021, 0.10, 'a_ess', -0.9)
    cadran(E, (x - 0.145, yc - 0.028, z - 0.004), 0.021, 0.10, 'a_temp', -0.9)
    for k in range(4):
        E.p('interieur', ('feu_rouge', 'feu_orange', 'phare', 'feu_rouge')[k], 0).boite((x + 0.06 - 0.03 * k, yc - 0.058, z - 0.004), (0.012, 0.008, 0.004), 0.002)
    if radio:
        E.m('plastique', 0).boite((0, y - 0.09, z + 0.0), (0.19, 0.055, 0.03), 0.004)
        E.m('chrome').boite((0, y - 0.09, z - 0.016), (0.10, 0.02, 0.004), 0.001)
        for k in (-0.075, 0.075):
            E.cyl((k, y - 0.09, z - 0.015), (k, y - 0.09, z - 0.032), 0.011, n=10)
        for k in (-0.05, 0, 0.05):
            E.m('plastique').cyl((k, y - 0.15, z + 0.01), (k, y - 0.15, z - 0.012), 0.009, n=8)
    E.m('plastique', 0).boite((-x * cote * 0.95, y - 0.11, z + 0.012), (0.34, 0.11, 0.03), 0.008)                    # boîte à gants
    E.m('chrome').boite((-x * cote * 0.95, y - 0.075, z - 0.005), (0.05, 0.012, 0.01), 0.002)
    if volant_:
        volant(E, (x, max(hanche[1] + 0.22, y - 0.03), z - 0.17), rv, incl, branches=branches, fin=(x, y - haut * 0.8, z + 0.12))
    # pédales et levier
    for k in (-0.10, 0.0, 0.11):
        E.p('interieur', 'plastique', 0).boite((x + k, hanche[1] - 0.12, z + 0.16), (0.05, 0.07, 0.012), 0.003, tourne=rx(-0.5))
        E.m('chassis').tube([(x + k, hanche[1] - 0.10, z + 0.17), (x + k, y - haut, z + 0.24)], 0.007, 4)


def levier(E, x, y, z, h=0.30):
    E.p('interieur', 'plastique', 0).cyl((x, y, z), (x, y + 0.05, z), 0.06, 0.02, 10)
    E.m('chrome').tube([(x, y + 0.03, z), (x, y + h * 0.6, z - 0.02), (x, y + h, z - 0.05)], 0.007, 5)
    E.m('plastique').tour((x, y + h - 0.02, z - 0.05), (x, y + h + 1, z - 0.05), [(0, 0.008), (0.015, 0.022), (0.035, 0.02), (0.045, 0)], 8)


def moteur(E, c, d, cyl=4, piece='caisse', trans=True):
    """Bloc en fonte, culasse, filtre à air rond, ventilateur, batterie ; c : centre, d : dimensions."""
    c = V(*c)
    L, H, P = d[0], d[1], d[2]
    E.p(piece, 'fonte', 1).boite(c, (L, H * 0.6, P), 0.02)
    E.m('acier').boite(c + (0, H * 0.38, 0), (L * 0.7, H * 0.2, P * 0.92), 0.015)
    E.m('fonte', 1).boite(c - (0, H * 0.4, 0), (L * 0.7, H * 0.24, P * 0.7), 0.03)
    E.m('chassis', 0).tour(c + (L * 0.15, H * 0.5, 0), c + (L * 0.15, H, 0), [(0, 0), (0, P * 0.26), (0.06, P * 0.26), (0.065, P * 0.1), (0.07, 0)], 14)
    for k in range(cyl):
        z = c[2] + P * 0.4 - P * 0.8 * (k + 0.5) / cyl
        E.m('acier', 0).tube([(c[0] - L * 0.5, c[1] + H * 0.22, z), (c[0] - L * 0.75, c[1] + H * 0.1, z), (c[0] - L * 0.75, c[1] - H * 0.3, z - 0.05)], 0.02, 5)
        E.m('plastique', 0).tube([(c[0] + L * 0.05, c[1] + H * 0.5, z), (c[0] + L * 0.4, c[1] + H * 0.62, z), (c[0] + L * 0.55, c[1] + H * 0.2, c[2])], 0.006, 4)
    for k in range(5):
        a = 2 * math.pi * k / 5
        E.m('plastique', 0).boite(c + V(math.cos(a) * 0.09, math.sin(a) * 0.09, P * 0.6), (0.05, 0.14, 0.008), tourne=rz(a - math.pi / 2) @ ry(0.4))
    if trans:
        E.m('fonte', 1).cyl(c - (0, H * 0.15, P * 0.5), c - (0, H * 0.2, P * 0.5 + 0.45), 0.13, 0.07, 10)


def essieu(E, z, voie, R, pont=True, lames=True, raideur=0.05, camion=False, ylame=None):
    """Pont ou essieu, lames de ressort, amortisseurs, tambours."""
    k = 1.7 if camion else 1.0
    E.p('caisse', 'chassis', 1).cyl((voie / 2 - 0.1, R, z), (-voie / 2 + 0.1, R, z), 0.032 * k, n=8)
    if pont:
        E.m('fonte', 1).tour((0.12 * k, R, z), (-1, R, z), [(0, 0.04 * k), (0.05 * k, 0.12 * k), (0.12 * k, 0.15 * k), (0.19 * k, 0.12 * k), (0.24 * k, 0.04 * k)], 12)
        E.cyl((0, R, z), (0, R + 0.03, z + 0.24 * k), 0.06 * k, 0.045 * k, 8)
    E.m('fonte', 1).cyl((voie / 2 - 0.12 * k, R, z), (voie / 2 - 0.05, R, z), R * 0.42, n=14, sym=True)
    if lames:
        x = voie / 2 - 0.24 * k
        L = 0.55 * (1.15 if camion else 1.0)
        for q in range(4 if camion else 3):
            l = L * (1 - 0.2 * q)
            E.m('chassis', 0 if q else 1).nappe([[(x + e, R + 0.06 + 0.10 * (abs(t) / L) ** 2 * k - 0.012 * q, z + t) for t in np.linspace(-l, l, 5)] for e in (-0.03 * k, 0.03 * k)], ref=(x, 9, z), sym=True)
        E.m('chassis', 0).boite((x, R + 0.05, z), (0.07 * k, 0.12 * k, 0.09 * k), 0.01, sym=True)
    E.m('chassis', 0).cyl((voie / 2 - 0.30 * k, R + 0.02, z - 0.10), (voie / 2 - 0.34 * k, R + 0.36, z - 0.16), 0.025, n=8, sym=True)


def echappement(E, x, z0, z1, y, r=0.022, pot=True, sortie=None):
    E.p('caisse', 'echappement', 1).tube([(x, y + 0.05, z0), (x, y, z0 - 0.3), (x, y, z1 + 0.2), sortie or (x, y, z1)], r, 7)
    if pot:
        c = (z0 + z1) / 2 - 0.3
        E.tour((x, y, c + 0.28), (x, y, c - 1), [(0, r), (0.02, r * 3), (0.54, r * 3), (0.56, r)], 10)


def longerons(E, z0, z1, x, y, h=0.16, niv=2, traverses=5):
    E.p('caisse', 'chassis', niv).boite((x, y, (z0 + z1) / 2), (0.07, h, z0 - z1), 0.006, sym=True)
    for k in range(traverses):
        E.m(None, 1).boite((0, y, z0 - 0.1 - (z0 - z1 - 0.2) * k / (traverses - 1)), (2 * x, h * 0.7, 0.07), 0.005)


def reservoir(E, x, y, z, r=0.22, l=0.8, cote=1):
    E.p('caisse', 'chassis', 1).tour((cote * x, y, z + l / 2), (cote * x, y, z - 9), [(0, 0), (0, r * 0.95), (0.02, r), (l - 0.02, r), (l, r * 0.95), (l, 0)], 14)
    for k in (-0.3, 0.3):
        E.m('acier', 0).tour((cote * x, y, z + l * k + 0.02), (cote * x, y, z - 9), [(0, r * 1.02), (0.04, r * 1.02)], 14)
    E.m('plastique', 0).cyl((cote * x, y + r * 0.96, z + l * 0.3), (cote * x, y + r + 0.03, z + l * 0.3), 0.04, n=10)


def chenille(E, P, large, x, pas=0.137, ep=0.05):
    """Tracé fermé du train (z, y) dans le sens de marche et maillon modelé, posé par le moteur le long du tracé."""
    P = np.asarray(P, float)
    E.chenille = [large, x, pas, P]
    E.p('maillon', 'acier', 1).boite((0, 0, 0), (large, ep * 0.5, pas * 0.86), 0.006)
    E.m('acier', 0).boite((0, -ep * 0.45, 0), (large * 0.94, ep * 0.5, pas * 0.22), 0.005)
    E.boite((0, ep * 0.7, 0), (0.05, ep * 1.1, pas * 0.35), 0.012)
    for k in (-0.42, 0.42):
        E.cyl((k * large, 0, -pas * 0.5), (k * large * 0.8, 0, -pas * 0.5), ep * 0.28, n=6)
    E.pivot('maillon', (x, 0, 0))


def galet(E, piece, R, large, style='etoile', double=True):
    """Galet de roulement centré à l'origine, axe x."""
    l = large / 2
    for a, b in ((-l, -l * 0.18), (l * 0.18, l)) if double else ((-l, l),):
        E.p(piece, 'pneu', 2).tour((a, 0, 0), (b, 0, 0), [(0, R * 0.86), (0, R), (b - a, R), (b - a, R * 0.86)], 24)
        E.m('jante', 2).tour((a, 0, 0), (b, 0, 0), [(0, R * 0.86), ((b - a) * 0.35, R * 0.72), ((b - a) * 0.5, R * 0.3), ((b - a) * 0.2, R * 0.28), ((b - a) * 0.0, R * 0.2), (0, 0)] if a < 0 else [((b - a), R * 0.86), ((b - a) * 0.65, R * 0.72), ((b - a) * 0.5, R * 0.3), ((b - a) * 0.9, R * 0.28), ((b - a) * 1.12, R * 0.2), ((b - a) * 1.12, 0)], 24)
    n = {'etoile': 5, 'nervures': 12, 'plein': 0, 'trous': 6}[style]
    for i in range(n):
        a = 2 * math.pi * i / n
        M = rx(-a)
        if style == 'trous':
            c = M @ V(l * 0.72, R * 0.52, 0)
            E.m('chassis', 0).tour(c, c + (1, 0, 0), [(0, R * 0.12), (0.002, 0)], 8)
        else:
            E.m('jante', 0).boite(M @ V(l * 0.66, R * 0.52, 0), (l * 0.4, R * 0.42, R * (0.16 if n == 5 else 0.05)), 0.008, tourne=M)
    for i in range(6):
        a = 2 * math.pi * i / 6
        c = V(l * 1.05, math.cos(a) * R * 0.14, math.sin(a) * R * 0.14)
        E.m('acier', 0).cyl(c, c + (0.02, 0, 0), 0.012, n=6)


def barbotin(E, piece, R, large, dents=13):
    l = large / 2
    for sg in (-1, 1):
        E.p(piece, 'jante', 1).tour((sg * l * 0.55, 0, 0), (sg * (l * 0.55 + 1), 0, 0), [(0, R * 0.9), (0.03, R * 0.9), (0.03, R * 0.5), (0.05, R * 0.3), (0.06, 0)], 22)
        for i in range(dents):
            a = 2 * math.pi * i / dents
            E.m('acier', 0).boite(rx(-a) @ V(sg * (l * 0.55 + 0.012), R * 0.94, 0), (0.03, R * 0.2, R * 0.2), 0.008, tourne=rx(-a))
    E.m('jante', 1).cyl((-l * 0.6, 0, 0), (l * 0.6, 0, 0), R * 0.55, n=16)


def train(E, x, large, R, zs, zav, yav, rav, zar, yar, rar, jeu=0.02, avant_moteur=False, retour=None, pas=0.137, style='etoile', double=True, xg=None):
    """Train chenillé : galets zs (rayon R), poulie avant, barbotin arrière (ou l'inverse), brin supérieur ; le tracé suit les cercles."""
    C = [(zav, yav, rav)] + [(zs[0], R + jeu, R), (zs[-1], R + jeu, R)] + [(zar, yar, rar)] + ([(z, y, r) for z, y, r in (retour or [])])
    # enveloppe tangente aux cercles, échantillonnée
    P = []
    n = len(C)
    e = 0.03
    T = []
    for i in range(n):                                                # sens : avant → sol → arrière → retour
        a, b = C[i], C[(i + 1) % n]
        d = V(b[0] - a[0], b[1] - a[1])
        L = np.linalg.norm(d)
        d /= L
        q = (a[2] - b[2]) / L
        nx = V(-d[1], d[0])                                           # normale extérieure (à droite du sens de marche, vue de gauche)
        nn = nx * math.sqrt(max(0, 1 - q * q)) + d * q
        T.append((V(a[0], a[1]) + nn * (a[2] + e), V(b[0], b[1]) + nn * (b[2] + e), nn))
    sens = 1
    for i in range(n):
        p, q, nn = T[i]
        k = max(1, int(np.linalg.norm(q - p) / 0.25))
        for j in range(k):
            P.append(p + (q - p) * j / k)
        c, n1 = C[(i + 1) % n], T[(i + 1) % n][2]
        a0, a1 = math.atan2(nn[1], nn[0]), math.atan2(n1[1], n1[0])
        da = (a1 - a0 + math.pi) % (2 * math.pi) - math.pi
        m = max(1, int(abs(da) / 0.3))
        for j in range(m):
            a = a0 + da * j / m
            P.append(V(c[0], c[1]) + V(math.cos(a), math.sin(a)) * (c[2] + e))
    chenille(E, P, large, x, pas)
    galet(E, 'galet', R, large * 0.8, style, double)
    barbotin(E, 'barbotin', rar if not avant_moteur else rav, large * 0.8)
    galet(E, 'poulie', rav if not avant_moteur else rar, large * 0.6, 'plein', double)
    E.pivot('galet', (x, R + jeu, 0))
    E.pivot('barbotin', (x, yar if not avant_moteur else yav, zar if not avant_moteur else zav))
    E.pivot('poulie', (x, yav if not avant_moteur else yar, zav if not avant_moteur else zar))
    for z in zs:
        E.p('caisse', 'chassis', 1).tube([(x - large * 0.62, R + 0.12, z + 0.3), (x - large * 0.45, R + jeu, z)], 0.06, 7, sym=True)
    for z, y, r in retour or []:
        E.p('caisse', 'jante', 1).cyl((x - large * 0.3, y, z), (x + large * 0.2, y, z), r, n=12, sym=True)


def canon(E, p, long, r0, r1, frein=None, manchon=None, evac=None, masque=None, piece='canon', mat='peinture', bouche=0.8):
    """Tube tourné vers l'avant depuis p : frein de bouche, évacuateur de fumée, masque."""
    p = V(*p)
    P = [(0, r0), (long * 0.35, r0 * 0.97), (long * 0.351, (r0 + r1) / 2 * 1.02), (long - 0.02, r1), (long, r1 * 0.97)]
    E.p(piece, mat, 2).tour(p, p + (0, 0, 1), P, 14)
    E.m('chassis', 1).tour(p + (0, 0, long), p + (0, 0, -9), [(0, r1 * 0.97), (0, r1 * bouche), (0.35, r1 * bouche), (0.35, 0)], 12)
    if evac:
        a, l, r = evac
        E.m(mat, 1).tour(p + (0, 0, long * a), p + (0, 0, long * a + 1), [(0, r1), (0.03, r), (l - 0.03, r), (l, r1)], 14)
    if manchon:
        a, l, r = manchon
        E.m('chassis', 1).tour(p + (0, 0, long * a), p + (0, 0, long * a + 1), [(0, r1), (0.0, r), (l, r), (l, r1)], 14)
    if frein == 'double':
        E.m(mat, 1).tour(p + (0, 0, long - r1 * 6), p + (0, 0, long), [(0, r1), (r1, r1 * 1.6), (r1 * 2.2, r1 * 1.6), (r1 * 2.4, r1 * 1.1), (r1 * 3.2, r1 * 1.1), (r1 * 3.4, r1 * 1.6), (r1 * 5.6, r1 * 1.6), (r1 * 6, r1)], 12)
        for sg in (1, -1):
            for k in (1.6, 4.5):
                E.m('chassis', 0).boite(p + (sg * r1 * 1.5, 0, long - r1 * 6 + r1 * k), (r1 * 0.35, r1 * 1.3, r1 * 1.1), 0.004)
    elif frein == 'multi':
        E.m(mat, 1).tour(p + (0, 0, long - r1 * 8), p + (0, 0, long), [(0, r1), (r1 * 0.3, r1 * 1.25), (r1 * 7.8, r1 * 1.25), (r1 * 8, r1)], 12)
        for k in range(8):
            for sg in (1, -1):
                E.m('chassis', 0).boite(p + (sg * r1 * 1.18, 0, long - r1 * (7.4 - k * 0.95)), (r1 * 0.25, r1 * 1.2, r1 * 0.35))
    if masque:
        E.m(mat, 2).boite(p + (0, 0, masque[3] if len(masque) > 3 else 0), masque[:3], min(masque[:3]) * 0.25)


def mitrailleuse(E, p, long=1.1, r=0.018, piece='canon', bande=True, poignees=True, boite=1, mat='acier'):
    """Mitrailleuse de bord vue de l'extérieur : boîte de culasse, tube à ailettes, poignées, caisse à munitions."""
    p = V(*p)
    E.p(piece, mat, 1).boite(p + (0, 0, -0.18), (0.075, 0.11, 0.42), 0.01)
    E.cyl(p, p + (0, 0, long), r, r * 0.85, 8)
    E.m(mat, 0).tour(p + (0, 0, 0.05), p + (0, 0, 9), [x for k in range(9) for x in ((k * long * 0.05, r), (k * long * 0.05 + 0.004, r * 1.5), (k * long * 0.05 + 0.014, r * 1.5), (k * long * 0.05 + 0.018, r))], 8)
    E.tour(p + (0, 0, long - 0.02), p + (0, 0, 9), [(0, r * 0.9), (0.02, r * 1.7), (0.09, r * 1.9), (0.1, r)], 8)
    E.boite(p + (0, 0.055, long * 0.7), (0.008, 0.05, 0.012), 0.002)
    if poignees:
        E.m('bois', 0)
        for sg in (1, -1):
            E.cyl(p + (sg * 0.06, -0.06, -0.44), p + (sg * 0.06, 0.06, -0.44), 0.015, n=8)
        E.m(mat).boite(p + (0, 0, -0.42), (0.15, 0.02, 0.03), 0.004)
    if boite:
        E.m('peinture', 1).boite(p + (boite * 0.17, -0.08, -0.08), (0.14, 0.22, 0.34), 0.01)
    if bande:
        for k in range(6):
            E.m('chrome', 0).cyl(p + (boite * (0.04 + 0.014 * k), 0.035 - 0.004 * k * k * 0.4, -0.14), p + (boite * (0.04 + 0.014 * k), 0.035 - 0.004 * k * k * 0.4, -0.02), 0.006, n=5)


def couronne(E, y, z, r, h=0.14):
    """Chemin de roulement entre caisse et tourelle."""
    E.p('caisse', 'chassis', 1).cyl((0, y - h, z), (0, y + 0.03, z), r, n=24)


def ecoutille(E, c, r=0.28, n=(0, 1, 0), piece='caisse', mat='peinture'):
    c, n = V(*c), V(*n)
    E.p(piece, mat, 1).tour(c, c + n, [(0, r * 1.12), (0.025, r * 1.12), (0.03, r), (0.05, r * 0.96), (0.06, 0)], 18)
    E.m('chassis', 0).boite(c + n * 0.065 + (0, 0, r * 0.4), (0.12, 0.015, 0.02), 0.004)
    E.boite(c + n * 0.04 - (0, 0, r * 1.05), (0.14, 0.05, 0.07), 0.01)


def periscope(E, c, piece='caisse'):
    E.p(piece, 'peinture', 0).boite(c, (0.15, 0.08, 0.10), 0.012)
    E.m('verre', 0).rect(V(*c) + (0, 0.005, 0.0515), (0.06, 0, 0), (0, 0.022, 0))


def texte(E, mot, c, u, v, h, mat='marquage', niv=1, piece='caisse'):
    """Inscription imprimée : c centre, u direction d'écriture, v haut, h hauteur de capitale. Posée à la fin, sur la tôle (lettrage.py)."""
    E.__dict__.setdefault('textes', []).append((mot, V(*c), V(*u), V(*v), h, mat, max(1, niv), piece))


def helice(E, piece, c, axe, pales, R, corde, torsion=0.5, ep=0.12, moyeu=0.1, mat='chassis', haut=None, fleche=0.0, racine=0.12):
    """Rotor ou hélice : pales profilées ; axe de rotation `axe`."""
    c, w = V(*c), V(*axe)
    w /= np.linalg.norm(w)
    a = np.cross(w, (0, 0, 1) if abs(w[2]) < 0.9 else (0, 1, 0))
    a /= np.linalg.norm(a)
    b = np.cross(w, a)
    E.p(piece, 'chassis', 2).cyl(c - w * moyeu, c + w * moyeu, moyeu, moyeu * 0.8, 12)
    for k in range(pales):
        t = 2 * math.pi * k / pales
        r = a * math.cos(t) + b * math.sin(t)
        s = np.cross(w, r)
        G = []
        for q in np.linspace(0, 1, 7):
            x = R * (racine + (1 - racine) * q)
            tw = torsion * (1 - q) + 0.06
            ch = corde * (0.45 if q == 0 else 1.0)
            n, d = w * math.cos(tw) - s * math.sin(tw), s * math.cos(tw) + w * math.sin(tw)
            o = c + r * x + w * (fleche * q * q)
            G.append([o + d * ch * u + n * ch * ep * v for u, v in ((0.35, 0), (0.2, 0.5), (-0.2, 0.35), (-0.65, 0), (-0.2, -0.35), (0.2, -0.5))])
        E.m(mat, 2).nappe(G, ferme=(False, True), ref=c + r * R * 0.5)
        E.m('feu_orange' if R < 4 else mat, 1).nappe([[p + (q - np.mean(G[-1], 0)) * 0 for q, p in zip(G[-1], G[-1])], [np.mean(G[-1], 0)] * 6], ferme=(False, True), ref=c)
        E.m('acier', 1).tube([c + r * moyeu * 0.5, c + r * R * racine * 1.05], corde * 0.16, 6)
    E.pivot(piece, c, w)
