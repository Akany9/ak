# Motos, scooter, cyclomoteur, attelage, quad et buggys. Proportions relevées à l'œil sur des photos et des images de modèles Sketchfab (docs/ASSETS_SOURCES.md) ; aucun maillage copié.
import math

import equipement as q
import numpy as np
import tole
from tole import V, douce

PI = math.pi


class Engin(tole.Engin):
    def tube(self, P, r, n=6, sym=False, ferme=False, bouts=True):
        """Tubes cintrés : chaque coude franc devient un arc, comme sur une cintreuse."""
        P = [np.array(p, float) for p in P]
        if np.ndim(r) == 0 and 2 < len(P) < 16:
            R, k = [], len(P)
            for i, b in enumerate(P):
                if not ferme and i in (0, k - 1):
                    R.append(b)
                    continue
                u, v = P[i - 1] - b, P[(i + 1) % k] - b
                a, c = np.linalg.norm(u), np.linalg.norm(v)
                if min(a, c) < 1e-6 or np.dot(u, v) / (a * c) < -.985:
                    R.append(b)
                    continue
                g = min(4.5 * r, .45 * a, .45 * c)
                u, v = b + u / a * g, b + v / c * g
                R += [(1 - t) ** 2 * u + 2 * t * (1 - t) * b + t * t * v for t in np.linspace(0, 1, 6)]
            P = R
        return super().tube(P, r, n, sym=sym, ferme=ferme, bouts=bouts)


# ---------------------------------------------------------------- formes
def anneaux(St, m=14, n=32, bombe=.35):
    """St : (z, y milieu, demi-largeur, hauteur au-dessus, au-dessous, exposant) ; peau lissée dans les deux sens, bouts bombés."""
    St = np.array(St, float)
    t = np.concatenate([[0], np.cumsum(np.maximum(np.abs(np.diff(St[:, 0])), .004))])
    T = np.linspace(0, t[-1], m)
    C = [douce(np.stack([t, St[:, k]], 1), T) for k in range(6)]
    R = []

    def rond(i, s=1.0, dz=0.0):
        z, y, w, hu, hd, e = (float(c[i]) for c in C)
        A = np.linspace(0, 2 * PI, n, endpoint=False)
        c, d = np.cos(A), np.sin(A)
        return [(s * w * math.copysign(abs(a) ** (2 / e), a), y + s * (hu if b > 0 else hd) * math.copysign(abs(b) ** (2 / e), b), z + dz) for a, b in zip(c, d)]
    for i, sens in ((0, -1), (m - 1, 1)):
        s0 = np.sign(St[-1, 0] - St[0, 0]) * sens
        r = bombe * min(C[2][i], C[3][i], C[4][i])
        B = [rond(i, max(.001, math.cos(a)), s0 * r * math.sin(a)) for a in np.linspace(PI / 2, 0, 5)[:-1]]
        if i == 0:
            R += B + [rond(k) for k in range(m)]
        else:
            R += B[::-1]
    return np.array(R)


def peau(E, St, mat, niv=2, piece=None, garder=None, x=0.0, dos=None, **k):
    if piece:
        E.p(piece, mat, niv)
    else:
        E.m(mat, niv)
    G = anneaux(St, **k) + (x, 0, 0)
    c = (float(G[:, :, 0].mean()), float(G[:, :, 1].mean()), float(G[:, :, 2].mean()))
    n = len(G)
    for a, b in ((0, n // 2 + 1), (n // 2, n)):                        # deux moitiés : le repère intérieur reste dedans
        H = G[a:b]
        E.nappe(H, ferme=(False, True), ref=tuple(H.mean((0, 1))), fin=False, garder=(lambda i, j, a=a: garder(i + a, j)) if garder else None)
    if dos:
        E.doublure(G, .008, c, dos, garder=garder)
    return G


def aile(E, P, W, creux=.03, mat='peinture', dos='plastique', x=0.0, e=2.6, n=11, m=18):
    """Garde-boue : ligne d'axe P [(y, z)…], demi-largeurs W, bords tombants."""
    P, W = np.array(P, float), np.array(W, float) * np.ones(len(P))
    t = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))])
    T = np.linspace(0, t[-1], m)
    Y, Z, w = (douce(np.stack([t, c], 1), T) for c in (P[:, 0], P[:, 1], W))
    d = np.stack([np.gradient(Y, T), np.gradient(Z, T)], 1)
    d /= np.linalg.norm(d, axis=1)[:, None]
    N = np.stack([d[:, 1], -d[:, 0]], 1)
    if N[m // 2, 0] < 0:
        N = -N
    S = np.linspace(-1, 1, n)
    G = np.array([[(x + s * w[i], Y[i] - creux * abs(s) ** e * N[i, 0], Z[i] - creux * abs(s) ** e * N[i, 1]) for s in S] for i in range(m)])
    r = V(x, *(np.stack([Y, Z], 1) - N * .25).mean(0))
    E.m(mat, 2).nappe(G, ref=r, fin=False)
    E.doublure(G, .004, r, dos)
    return G


def panneau(E, C, x, bombe=.02, ep=.006, mat='peinture', niv=2, penche=0.0, rayon=.03):
    """Flanc moulé : contour C [(z, y)…] aux coins arrondis, bombé vers le dehors ; x signé."""
    C = np.array(C, float)
    R = []
    for i in range(len(C)):
        a, b, c = C[i - 1], C[i], C[(i + 1) % len(C)]
        u, v = (a - b), (c - b)
        r = min(rayon, .45 * np.linalg.norm(u), .45 * np.linalg.norm(v))
        u, v = b + u / np.linalg.norm(u) * r, b + v / np.linalg.norm(v) * r
        R += [(1 - t) ** 2 * u + 2 * t * (1 - t) * b + t * t * v for t in (0, .25, .5, .75, 1)]
    R = np.array(R)
    o = R.mean(0)
    s = math.copysign(1, x)
    G = []
    for k in (1, .93, .75, .5, .25, .001):
        G.append([(x + s * (bombe * (1 - k ** 3) - (ep if k == 1 else 0)) + s * penche * (p[1] - o[1]), p[1], p[0]) for p in (o + (R - o) * k)])
    E.m(mat, niv).nappe(np.array(G), ferme=(False, True), ref=(0, o[1], o[0]), fin=False)


def ressort(E, a, b, r=.028, tours=9, fil=.0038, corps=.013):
    a, b = V(*a), V(*b)
    d = b - a
    L = np.linalg.norm(d)
    d /= L
    u = np.cross(d, (1, 0, 0) if abs(d[0]) < .8 else (0, 1, 0))
    u /= np.linalg.norm(u)
    v = np.cross(d, u)
    E.m('chrome', 1).cyl(a, b, corps * .6, n=10)
    E.m('chassis', 1).cyl(a, a + d * L * .45, corps, n=12)
    E.m('peinture2', 1)
    E.tube([a + d * L * (.14 + .72 * k / (tours * 10)) + r * (u * math.cos(2 * PI * k / 10) + v * math.sin(2 * PI * k / 10)) for k in range(tours * 10 + 1)], fil, 5)
    for t in (.13, .87):
        E.m('acier', 0).tour(a + d * L * t, b + d, [(-.004, r * .5), (-.004, r * 1.18), (.004, r * 1.18), (.004, r * .5)], 16)
    for p in (a, b):
        E.m('acier', 0).cyl(p - (.016, 0, 0), p + (.016, 0, 0), .014, n=12)


def chaine(E, x, a, ra, b, rb):
    """Boucle de chaîne tendue entre pignon a et couronne b (centres (y, z)) : maillons posés un à un."""
    a, b = np.array(a, float), np.array(b, float)
    d = b - a
    D = np.linalg.norm(d)
    f = math.atan2(d[0], d[1])
    g = math.acos(max(-1, min(1, (ra - rb) / D)))
    P = []
    for c, r, s, e in ((a, ra, f + g, f + 2 * PI - g), (b, rb, f - g, f + g)):
        P += [(c[0] + r * math.sin(t), c[1] + r * math.cos(t)) for t in np.linspace(s, e, max(6, int(abs(e - s) * r / .012)))]
    P.append(P[0])
    P = np.array(P)
    t = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))])
    n = int(t[-1] / .0159)
    E.m('acier', 0)
    for k in range(n):
        s = t[-1] * np.array([k, k + .82]) / n
        y, z = np.interp(s, t, P[:, 0]), np.interp(s, t, P[:, 1])
        l = math.atan2(z[1] - z[0], y[1] - y[0])
        E.boite((x + (.0035 if k % 2 else 0), y.mean(), z.mean()), (.009, .0165, .010), .002, tourne=q.rx(l))


def couronne(E, x, y, z, r, dents=40, bras=6):
    E.m('acier', 1).tour((x - .002, y, z), (x + 9, y, z), [(0, r * .80), (0, r), (.004, r), (.004, r * .80), (0, r * .80)], 40)
    for k in range(dents):
        a = 2 * PI * k / dents
        E.m('acier', 0).boite((x, y + (r + .002) * math.cos(a), z + (r + .002) * math.sin(a)), (.004, .008, .006), .001, tourne=q.rx(a))
    for k in range(bras):
        a = 2 * PI * k / bras
        E.boite((x, y + r * .55 * math.cos(a), z + r * .55 * math.sin(a)), (.004, r * .62, r * .16), .001, tourne=q.rx(a))


def roue(E, piece, R, large, disque=False, tambour=.07, sculpture=False, plein=False, rayons=36, jante='chrome', cote=1):
    l = large / 2
    rj = R - large * .92
    prof = [(0, rj + .004), (-.12, rj + (R - rj) * .22), (-.16, rj + (R - rj) * .48), (-.06, rj + (R - rj) * .74), (.18, R - (R - rj) * .10), (.55, R - .003), (1, R)]
    pr = [(l * (1 + a), r) for a, r in prof] if False else [(l * a, r) for a, r in prof] + [(l * (2 - a), r) for a, r in prof[-2::-1]]
    E.p(piece, 'pneu', 2).tour((-l, 0, 0), (l, 0, 0), pr, 48)
    if sculpture:                                                     # crampons : rangs alternés, épaules inclinées
        N = int(2 * PI * R / .062)
        for i in range(N):
            a = 2 * PI * i / N
            for u in ((-.36, .36) if i % 2 else (-.92, 0, .92)):
                k = abs(u) > .5
                E.m('pneu', 0).boite(q.rx(-a) @ V(u * l, R + (.001 if not k else -.012), 0), (l * (.44 if not k else .36), .020, .030), .003, tourne=q.rx(-a) @ q.rz(-math.copysign(.5, u) if k else 0))
    else:                                                             # rainures en long
        E.m('chassis', 0)
        for u in (-.45, 0, .45):
            E.tour((l * u - .003, 0, 0), (9, 0, 0), [(0, R - .001), (0, R + .0005), (.006, R + .0005), (.006, R - .001)], 48)
    E.m('jante' if plein or jante != 'chrome' else 'chrome', 2).tour((-l, 0, 0), (l, 0, 0), [(l * .22, rj + .010), (l * .24, rj - .004), (l * .5, rj - .008), (l * .7, rj - .020), (l * 1.3, rj - .020), (l * 1.5, rj - .008), (l * 1.76, rj - .004), (l * 1.78, rj + .010)], 48)
    if plein:                                                         # jante tôle en deux coquilles, écrous de moyeu
        for s in (1, -1):
            E.m('jante', 2).tour((0, 0, 0), (s, 0, 0), [(.006, rj - .012), (.016, rj * .86), (.004, rj * .66), (.004, rj * .52), (.022, rj * .40), (.026, 0)], 36)
            for k in range(5):
                a = 2 * PI * k / 5
                p = V(s * .004, rj * .58 * math.cos(a), rj * .58 * math.sin(a))
                E.m('acier', 0).tour(p, p + (s, 0, 0), [(0, .010), (.010, .010), (.012, .006), (.014, 0)], 6)
        return
    m = max(l * .9, .045)
    E.m('fonte', 2).tour((-m, 0, 0), (m, 0, 0), [(0, .016), (0, tambour * .92), (.008, tambour), (.018, tambour), (.024, tambour * .62), (2 * m - .024, tambour * .62), (2 * m - .018, tambour * .8), (2 * m - .004, tambour * .8), (2 * m, .016)], 36)
    if disque:
        d = .120 if disque is True else disque
        x = cote * (m + .006)
        E.m('acier', 1).tour((x, 0, 0), (x + 9, 0, 0), [(0, d * .62), (0, d), (.004, d), (.004, d * .62), (0, d * .62)], 48)
        for k in range(6):
            a = 2 * PI * k / 6
            E.boite((x, d * .5 * math.cos(a), d * .5 * math.sin(a)), (.004, d * .42, .014), .001, tourne=q.rx(a))
    for i in range(rayons):                                           # rayons croisés par trois
        a = 2 * PI * i / rayons
        b = a + (.42 if i % 2 else -.42)
        s = 1 if i % 4 < 2 else -1
        E.m('chrome', 0).cyl((s * (m - .014), tambour * .74 * math.cos(b), tambour * .74 * math.sin(b)), (s * .004, (rj - .018) * math.cos(a), (rj - .018) * math.sin(a)), .0017, n=4, bouts=False)


def guidon(E, g, larg, haut=.13, recul=.10, barre=False, mat='chrome', leviers=True, retros=True, feux=False, r=.011):
    P = [g + (-larg, haut, -recul), g + (-larg * .62, haut * .96, -recul * .55), g + (-larg * .30, haut * .22, 0), g + (-.05, 0, 0), g + (.05, 0, 0), g + (larg * .30, haut * .22, 0), g + (larg * .62, haut * .96, -recul * .55), g + (larg, haut, -recul)]
    P = np.array(P)
    t = np.linspace(0, 7, 43)
    E.m(mat, 1).tube(list(np.stack([douce(np.stack([np.arange(8), P[:, k]], 1), t) for k in range(3)], 1)), r, 12)
    for s in (.045, -.045):
        E.m('acier', 1).boite(g + (s, 0, 0), (.022, .040, .036), .006)
    if barre:
        a = g + (larg * .47, haut * .62, -recul * .25)
        E.m(mat, 1).cyl(a * (-1, 1, 1), a, .007, n=10)
        E.m('mousse', 1).cyl(a * (-.45, 1, 1), a * (.45, 1, 1), .024, n=20)
    for s in (1, -1):
        b, d = g + (s * larg, haut, -recul), V(s * (larg * .38), haut * .04, -recul * .45)
        d = d / np.linalg.norm(d)
        a = b - d * .125
        E.m('ebonite', 1).tour(a, b, [(-.004, .012), (-.004, .021), (.002, .021), (.004, .0165)] + [(k, .0160 + .0012 * (i % 2)) for i, k in enumerate(np.linspace(.010, .116, 17))] + [(.118, .020), (.126, .019), (.128, 0)], 18)
        if leviers:                                                   # cocotte, levier galbé, câble
            c = a - d * .035
            E.m('acier', 1).tour(c - d * .012, c + d, [(0, .013), (0, .019), (.026, .019), (.026, .013)], 16)
            E.boite(c + (0, -.002, .028), (.030, .016, .034), .005)
            E.m('chrome', 1).tube([c + (0, -.002, .040), c + d * .05 + (0, -.004, .062), c + d * .11 + (0, -.008, .062), c + d * .158 + (0, -.012, .066)], [.006, .006, .005, .0065], 8)
            E.m('ebonite', 0).tube([c + (s * -.012, 0, .040), c + (s * -.07, -.01, .085), g + (s * .06, -.06, .075), g + (s * .045, -.20, .03)], .0032, 6)
        if retros:
            c = a - d * .07
            o = c + (s * .035, .155, -.02)
            E.m('chrome', 0).tube([c, c + (s * .006, .07, .012), o], .0042, 7)
            E.m('plastique', 1).tour(o + (0, 0, .020), o + (0, 0, -9), [(0, 0), (.004, .024), (.012, .044), (.024, .050), (.028, .047)], 28)
            E.m('miroir' if 'miroir' in MIROIR else 'chrome', 1).tour(o + (0, 0, -.006), o + (0, 0, -9), [(0, .047), (.001, 0)], 28)
        if feux:
            c = g + (s * .17, -.045, .05)
            E.m('chrome', 0).cyl(g + (s * .06, -.045, .05), c, .006, n=8)
            E.m('feu_orange', 1).tour(c + (0, 0, -.022), c + (0, 0, 9), [(0, 0), (.004, .020), (.018, .030), (.034, .029), (.042, .020), (.045, 0)], 20)


MIROIR = ()


def phare(E, p, r, coque='chrome', piece='ph_g', haut=0.0):
    E.m(coque, 1).tour(p, p + (0, 0, 1), [(-r * 1.15, 0), (-r * 1.10, r * .42), (-r * .80, r * .78), (-r * .35, r * .97), (0, r * 1.02)], 32)
    E.m('chrome', 1).tour(p, p + (0, 0, 1), [(-.004, r * 1.02), (.004, r * 1.07), (.014, r * 1.05), (.016, r * .95)], 32)
    E.p(piece, 'phare', 2).tour(p, p + (0, 0, 1), [(.010, r * .96), (.018, r * .80), (.026, r * .45), (.029, 0)], 32)
    E.pivot(piece, p)


def feu_ar(E, p, l=.09, h=.05, plaque=True, clignos=True, pente=.25):
    E.p('caisse', 'plastique', 1).boite(p + (0, 0, .022), (l * 1.08, h * 1.15, .036), .010)
    E.p('fe_g', 'feu_rouge', 1).boite(p + (0, 0, -.010), (l, h, .034), .012)
    E.pivot('fe_g', p)
    E.p('caisse')
    if plaque:
        c = p + (0, -h / 2 - .075, .002)
        E.m('plastique', 1).boite(c + (0, 0, .006), (.19, .125, .004), .002)
        E.m('plaque', 1).rect(c + (0, 0, .002), (-.090, 0, 0), (0, .058, 0))
        E.m('acier', 0).cyl(p + (0, -.01, .02), c + (0, .05, .008), .008, n=8)
    if clignos:
        for s in (1, -1):
            c = p + (s * .135, -.005, .03)
            E.m('chrome', 0).cyl(p + (s * .03, -.005, .03), c, .006, n=8)
            E.m('feu_orange', 1).tour(c + (0, 0, .022), c + (0, 0, -9), [(0, 0), (.004, .020), (.018, .029), (.034, .028), (.042, .019), (.045, 0)], 20)


def pot(E, P, R, mat='chassis', n=16, m=40):
    """Échappement : ligne lissée P, rayons R au droit des points."""
    P, R = np.array(P, float), np.array(R, float)
    t = np.arange(len(P))
    T = np.linspace(0, len(P) - 1, m)
    E.m(mat, 1).tube(list(np.stack([douce(np.stack([t, P[:, k]], 1), T) for k in range(3)], 1)), list(douce(np.stack([t, R], 1), T)), n)


# ---------------------------------------------------------------- groupe moteur de moto
def monocylindre(E, ym, zm, deux_temps=True, eau=False, penche=.20):
    """Carter en fonte d'aluminium, couvercles d'allumage et d'embrayage, cylindre à ailettes (ou chemisé d'eau), culasse, carburateur, kick et sélecteur."""
    E.p('caisse')
    peau(E, [(zm - .20, ym - .01, .055, .055, .055, 3), (zm - .10, ym - .01, .085, .085, .085, 3), (zm + .03, ym - .02, .090, .095, .095, 3), (zm + .14, ym - .03, .080, .080, .080, 3), (zm + .18, ym - .03, .060, .055, .055, 3)], 'fonte', 2, m=10)
    for s, z, r, e in ((1, zm + .06, .078, .050), (-1, zm + .02, .088, .062)):
        o = V(s * .080, ym - .02, z)
        E.m('acier', 1).tour(o, o + (s, 0, 0), [(0, r), (e * .55, r), (e * .85, r * .90), (e, r * .70), (e, 0)], 36)
        for k in range(6):
            a = 2 * PI * k / 6 + .3
            p = o + (s * e * .55, r * .93 * math.cos(a), r * .93 * math.sin(a))
            E.m('chrome', 0).tour(p, p + (s, 0, 0), [(0, .005), (.012, .005), (.013, 0)], 8)
    T = q.rx(penche)
    b = V(0, ym + .055, zm + .055)
    H = .19 if deux_temps else .21
    if eau:
        E.m('fonte', 2).boite(b + T @ V(0, H * .45, 0), (.125, H * .92, .135), .030, tourne=T)
        E.m('acier', 1).boite(b + T @ V(0, H * .97, 0), (.120, .040, .125), .016, tourne=T)
        E.m('ebonite', 1).tube([b + T @ V(.03, H * .98, .05), b + V(.07, H * 1.0, .14), b + V(.115, H * .75, .20)], .013, 10)
    else:
        E.m('fonte', 2).cyl(b, b + T @ V(0, H, 0), .052, n=24)
        N = 9
        for k in range(N):
            f = (k + .7) / N
            g = 1 if k < N - 2 else .92
            E.m('acier' if k % 2 else 'fonte', 1 if k % 2 == 0 else 0).boite(b + T @ V(0, H * f, 0), (.150 * g, .0055, .160 * g), .0025, tourne=T)
        E.m('fonte', 1).boite(b + T @ V(0, H + .012, 0), (.080, .045, .085), .014, tourne=T)
    E.m('phare', 0).cyl(b + T @ V(0, H + .02, 0), b + T @ V(0, H + .06, .012), .008, n=10)
    E.m('ebonite', 0).tube([b + T @ V(0, H + .055, .012), b + T @ V(0, H + .085, -.01), b + V(.02, H + .05, -.09)], [.010, .008, .004], 8)
    c = b + T @ V(0, H * (.42 if deux_temps else .75), -.115)         # carburateur et boîte à air
    E.m('fonte', 1).cyl(c + (0, .004, .050), c + (0, -.004, -.045), .024, n=18)
    E.boite(c + (0, .005, 0), (.050, .090, .044), .010)
    E.cyl(c + (0, -.040, 0), c + (0, -.072, 0), .022, n=16)
    E.m('ebonite', 1).tour(c + (0, -.004, -.040), c + (0, .02, -.40), [(0, .026), (.02, .030), (.03, .027), (.04, .034), (.05, .031), (.07, .042), (.10, .050)], 18)
    E.m('chrome', 1).tube([V(-.138, ym - .02, zm - .08), V(-.155, ym + .02, zm - .10), V(-.158, ym + .13, zm - .14), V(-.170, ym + .150, zm - .145), V(-.215, ym + .155, zm - .13)], [.010, .009, .008, .008, .009], 10)      # kick
    E.m('chrome', 0).tube([V(.128, ym - .07, zm - .02), V(.140, ym - .072, zm + .09), V(.170, ym - .070, zm + .125)], [.007, .006, .008], 8)      # sélecteur
    return b, T, H


def cale_pieds(E, y, z, l=.24, large=False):
    for s in (1, -1):
        a = V(s * .115, y, z)
        E.m('acier', 1).cyl((s * .05, y, z), a, .012, n=10)
        E.boite(a + (s * (l - .115) / 2, 0, 0), (l - .115, .018, .042 if large else .030), .004)
        for k in range(6):
            E.m('ebonite' if not large else 'acier', 0).boite(a + (s * (l - .115) * (k + .5) / 6, .012, 0), (.006, .010, .040 if large else .030), .002)


def bequille(E, y, z, x=.13):
    E.m('chassis', 1).tube([(x - .03, y, z), (x + .03, y * .5, z - .05), (x + .075, .010, z - .11)], [.011, .010, .010], 8)
    E.boite((x + .080, .008, z - .11), (.045, .012, .035), .004)


# ---------------------------------------------------------------- tout-terrain et motocross
def verte(c, t):
    E = Engin(c['id'])
    m = sum(c['essieux']) / 2
    za, zr, R = m, m - c['essieux'][1], c['rayon']
    cross = t == 'cross'
    quatre = c['id'] == 'honda_xl125'
    sel = c['sieges'][0]
    ys = sel[1] - .015                                                # dessus de selle, sous le bassin
    dor = 'cadran' if False else 'jante'
    roue(E, 'roue_av', R * 1.04, .078, disque=cross, sculpture=True, jante='jante' if cross else 'chrome', cote=1, tambour=.045 if cross else .070)
    roue(E, 'roue_ar', R, .112, disque=False, sculpture=True, jante='jante' if cross else 'chrome', tambour=.068)
    tete = V(0, R + .60, za - .34)
    ax = V(0, tete[1] - R, tete[2] - za)
    ax /= np.linalg.norm(ax)
    # fourche : plongeurs, fourreaux, soufflets, tés
    haut = np.linalg.norm(V(0, tete[1] - R, tete[2] - za)) + .10
    E.p('fourche', 'chrome', 2)
    for s in (1, -1):
        o = V(s * .092, R, za)
        E.m('chrome', 2).cyl(o + ax * .30, o + ax * haut, .0185 if not cross else .0215, n=20)
        E.m('fonte' if not cross else 'jante', 2).tour(o - ax * .035, o + ax, [(0, 0), (0, .020), (.02, .026), (.10, .026), (.34, .0275), (.40, .030), (.41, .022)], 22)
        E.m('ebonite', 1).tour(o + ax * .355, o + ax * 9, [(.021 * k / 2, .034 + (.007 if k % 2 else -.004)) for k in range(0, 23 if not cross else 13)], 20)
        E.m('acier', 0).cyl(o + (s * .012, 0, 0), o + (s * .036, 0, 0), .012, n=6)
    E.m('acier', 1).cyl((-.10, R, za), (.10, R, za), .009, n=12)
    for y in (-.075, .070):
        E.m('acier', 2).boite(tete + ax * y, (.235, .030, .062), .012, tourne=q.rx(math.atan2(ax[2], ax[1])))
    if cross:                                                         # étrier et flexible
        E.m('acier', 1).boite((.082, R + .095, za - .075), (.045, .085, .050), .012, tourne=q.rx(-.6))
        E.m('ebonite', 0).tube([(.09, R + .13, za - .09), (.115, R + .30, za - .19), (.10, tete[1] - .05, tete[2] + .03)], .004, 6)
    else:
        E.m('ebonite', 0).tube([(-.07, R + .06, za - .02), (-.105, R + .28, za - .13), (-.09, tete[1] - .02, tete[2] + .06)], .004, 6)
    g = tete + ax * .125
    guidon(E, g, c['dim'][1] / 2 - .012, .115, .10, barre=True, mat='chrome' if not cross else 'jante', retros=not cross, feux=not cross)
    y0 = 2 * R * 1.04
    aile(E, [(y0 + .015, za - .30), (y0 + .075, za - .20), (y0 + .100, za - .05), (y0 + .085, za + .14), (y0 + .030, za + .30), (y0 - .015, za + .375)], [.055, .070, .078, .078, .066, .040], .030)
    f = tete + ax * -.02 + (0, .0, .085)
    if cross:                                                         # plaque de course galbée, ouïes
        G = [[(x * w, y, f[2] - .30 * (x * w) ** 2 * 4 + (y - f[1]) * -.28) for x in np.linspace(-1, 1, 11)] for y, w in ((f[1] - .125, .075), (f[1] - .115, .092), (f[1] - .04, .108), (f[1] + .05, .112), (f[1] + .10, .100), (f[1] + .115, .080))]
        E.m('peinture', 2).nappe(np.array(G), ref=f - (0, 0, .3), fin=False)
        E.doublure(np.array(G), .004, f - (0, 0, .3), 'plastique')
        q.texte(E, '27', f + (0, 0, .006), (1, 0, 0), (0, 1, -.28), .12, 'plastique', piece='fourche')
    else:
        phare(E, f + (0, .0, .045), .078, 'plastique' if c['id'] == 'yamaha_dt125' else 'chrome')
        E.p('fourche')
        for s in (1, -1):
            E.m('chassis', 1).boite(f + (s * .086, 0, .01), (.006, .05, .09), .002)
        for x, r_, pc in ((.052, .036, 'a_vit'), (-.046, .032, 'a_tr')):
            q.cadran(E, g + (x, .030, .055), r_, -.9, pc)
            E.p('fourche', 'plastique', 1).tour(g + (x, .026, .055), g + (x, -9, 4), [(0, r_ * 1.12), (.03, r_ * 1.05), (.05, r_ * .6), (.052, 0)], 24)
    E.pivot('fourche', tete, ax)
    # cadre simple berceau dédoublé
    ym, zm = R + .035, (za + zr) / 2 + .045
    E.p('caisse', 'peinture' if cross else 'chassis', 1)
    E.tour(tete - ax * .075, tete + ax, [(0, .030), (.13, .030)], 24)
    zs = sel[2] + .20
    E.tube([tete + (0, .02, -.015), (0, ys - .06, zs + .06), (0, ys - .115, zs - .10)], .020, 12)
    E.tube([tete - ax * .05, (0, ym + .26, zm + .235), (0, ym + .02, zm + .235)], .0195, 12)
    bras = V(0, ym + .02, zm - .235)
    zq = zr - R * .55
    for s in (1, -1):
        E.tube([(0, ym + .03, zm + .235), (s * .07, ym - .10, zm + .16), (s * .085, ym - .135, zm), (s * .09, ym - .10, zm - .18), (s * .085, bras[1], bras[2]), (s * .07, ys - .16, zs - .12), (s * .05, ys - .115, zs - .09)], .0135, 10)
        E.tube([(s * .05, ys - .105, zs - .08), (s * .085, ys - .105, sel[2] - .10), (s * .08, ys - .080, zq + .10)], .0125, 10)
        E.tube([(s * .088, bras[1] + .06, bras[2]), (s * .088, ys - .10, zr + .13)], .0115, 10)
    # bras oscillant et suspension
    E.m('fonte' if cross else 'chassis', 1).cyl((-.10, bras[1], bras[2]), (.10, bras[1], bras[2]), .020, n=16)
    for s in (1, -1):
        L = np.linalg.norm(V(0, R - bras[1], zr - bras[2]))
        a = math.atan2(-(R - bras[1]), -(zr - bras[2]))
        E.boite((s * .098, (R + bras[1]) / 2, (zr + bras[2]) / 2), (.026, .050 if cross else .036, L + .05), .010, tourne=q.rx(-a))
        E.m('acier', 0).cyl((s * .08, R, zr), (s * .125, R, zr), .013, n=6)
        E.m('fonte' if cross else 'chassis', 1)
    E.cyl((-.10, R, zr), (.10, R, zr), .009, n=10)
    if cross or not quatre:                                           # monoamortisseur : Pro-Link, Monocross
        ressort(E, (0, bras[1] + .02, bras[2] - .075), (0, ys - .13, zs - .12), .036, 8, .0055, .020)
    else:
        for s in (1, -1):
            ressort(E, (s * .115, R + .045, zr + .03), (s * .115, ys - .115, zr + .145), .026, 11, .0036)
    b, T, H = monocylindre(E, ym, zm, not quatre, cross)
    couronne(E, .078, R, zr, .088, 44)
    couronne(E, .078, ym - .005, zm - .165, .026, 13, 0)
    chaine(E, .078, (ym - .005, zm - .165), .026, (R, zr), .088)
    e0 = b + T @ V(0, H * (.45 if not quatre else .92), .07)
    if quatre:                                                        # 4 temps : tube long, silencieux relevé à droite
        pot(E, [e0, e0 + (-.02, -.01, .10), (-.085, ym - .02, zm + .27), (-.115, ym - .10, zm + .10), (-.125, ym - .02, zm - .14), (-.135, ys - .20, zr + .20)], [.019] * 6, 'chrome')
        a, z1 = V(-.135, ys - .20, zr + .20), V(-.150, ys - .115, zr - .17)
        E.m('chassis', 2).tour(a, z1, [(0, .018), (.01, .036), (.03, .043), (.34, .043), (.365, .034), (.368, .014), (.40, .014), (.40, .010)], 28)
        E.m('chrome', 1).tour(a + (z1 - a) * .25 + (-.040, 0, 0), a + (z1 - a) * .9 + (-.040, 0, 0), [(0, .004), (.01, .010), (.20, .010), (.21, .004)], 10)
    else:                                                             # 2 temps : pot de détente ventru, contre-cône, silencieux
        pot(E, [e0, e0 + (-.02, .005, .09), (-.075, ym + .03, zm + .285), (-.100, ym - .085, zm + .20), (-.118, ym - .07, zm + .03), (-.125, ym + .10, zm - .13), (-.130, ys - .19, zr + .28), (-.135, ys - .165, zr + .20)],
            [.021, .022, .034, .052, .055, .046, .022, .014], 'chassis' if not cross else 'acier', 18, 56)
        a, z1 = V(-.135, ys - .165, zr + .20), V(-.140, ys - .105, zr - .10)
        E.m('acier' if cross else 'chassis', 2).tour(a, z1, [(-.02, .014), (0, .030), (.012, .032), (.235, .032), (.25, .026), (.252, .012), (.29, .012), (.29, .009)], 24)
    # réservoir, selle, flancs
    zt0, zt1 = tete[2] - .055, sel[2] + (.13 if cross else .13)
    if cross:
        St = [(zt0, ys + .055, .050, .060, .070, 2.4), (zt0 - .07, ys + .045, .105, .080, .110, 2.6), (zt0 - .17, ys + .015, .118, .070, .130, 2.8), (zt1 + .05, ys - .025, .088, .040, .080, 2.8), (zt1, ys - .035, .070, .025, .050, 2.6)]
    else:
        St = [(zt0, ys + .075, .045, .060, .070, 2.3), (zt0 - .05, ys + .072, .100, .092, .105, 2.5), (zt0 - .13, ys + .058, .130, .098, .120, 2.7), (zt0 - .20, ys + .035, .122, .078, .105, 2.7), (zt0 - .27, ys + .002, .092, .046, .070, 2.6), (zt0 - .33, ys - .020, .062, .018, .035, 2.4)]
    E.p('caisse')
    peau(E, St, 'peinture', 2, m=18, n=40, bombe=.5)
    zc = zt0 - .105
    yc = ys + (.132 if not cross else .118)
    E.m('ebonite' if cross else 'chrome', 1).tour((0, yc - .012, zc), (0, 9, zc), [(0, .034), (.010, .036), (.022, .036), (.028, .030), (.030, 0)], 28)
    if cross:
        E.m('ebonite', 0).tube([(0, yc + .018, zc), (0, yc + .05, zc + .02), (0, yc + .03, zc + .10), (0, tete[1] + .02, tete[2] - .02)], .003, 6)
    zfin = zr - .02 if cross else min(c['sieges'][-1][2] - .13, zr + .17)
    pave = [(zt0 - .17 if cross else zt1 + .05, ys + (.075 if cross else .012), .046 if cross else .070, .020, .030, 3), (zt1 + .02, ys + .012, .066, .030, .050, 3.4), (sel[2], ys - .005, .098, .032, .062, 3.8), ((sel[2] + zfin) / 2, ys + .004, .108, .034, .062, 3.8), (zfin + .04, ys + .022, .100, .034, .050, 3.6), (zfin, ys + .026, .080, .020, .030, 3)]
    peau(E, pave, 'skai', 2, m=20, n=36, bombe=.6)
    E.m('chrome' if not cross else 'chassis', 0).tube([(s * .100, ys - .045, z) for s, z in ()] or [(.101, ys - .046, sel[2]), (.108, ys - .038, (sel[2] + zfin) / 2), (.100, ys - .012, zfin + .04)], .003, 6, sym=True)
    ya = ys - .075
    for s in (1, -1):
        panneau(E, [(sel[2] + .11, ya + .015), (zfin + .10, ya + .030), (zfin + .06, ya - .040), (sel[2] - .20, ya - .195), (sel[2] + .02, ya - .215), (sel[2] + .10, ya - .10)], s * .108, .022, penche=.12)
        if cross:                                                     # écopes devant les radiateurs
            G = []
            for i, (z, y1, y0_, x) in enumerate(((zt1 + .10, ys + .005, ys - .060, .108), (zt0 - .12, ys + .045, ys - .125, .138), (zt0 - .02, ys + .050, ys - .195, .158), (zt0 + .07, ys + .020, ys - .235, .168), (zt0 + .115, ys - .030, ys - .225, .164))):
                G.append([(s * (x + .014 * math.sin(PI * v)), y0_ + (y1 - y0_) * v, z) for v in np.linspace(0, 1, 9)])
            E.m('peinture', 2).nappe(np.array(G), ref=(0, ys - .08, zt0))
            E.doublure(np.array(G), .004, (0, ys - .08, zt0), 'plastique')
            E.m('acier', 1).boite((s * .110, ys - .165, zt0 + .035), (.080, .230, .034), .006, tourne=q.rx(-.18))
            for k in range(14):
                E.m('chassis', 0).boite((s * .110, ys - .265 + .0155 * k, zt0 + .055 + .0028 * k), (.070, .003, .010), .001, tourne=q.rx(-.18))
    yq = ys - .035
    fin_ = c['avant'] + za - c['dim'][0]
    aile(E, [(yq - .055, zr + .22), (yq - .020, zfin + .10), (yq + .005, zfin - .06), (yq - .005, zr - .24), (yq - .040, max(fin_ + .05, zr - .43))], [.070, .088, .092, .084, .062], .032)
    E.p('caisse', 'plastique', 1).boite((0, yq - .11, zr + .22), (.13, .11, .10), .02)      # boîte à air
    cale_pieds(E, ym - .115, zm - .065, .255, True)
    if not cross:
        bequille(E, ym - .12, zm - .10)
        feu_ar(E, V(0, yq - .030, max(fin_ + .05, zr - .43) + .010), .085, .055)
        E.m('acier', 0)
        E.tube([(.10, ys - .005, zfin + .02), (.10, ys + .045, zfin - .05), (.09, ys + .045, zfin - .24), (0, ys + .045, zfin - .27)], .007, 8, sym=True)     # porte-paquet
        for z in (.10, .17, .24):
            E.cyl((-.098, ys + .045, zfin - z), (.098, ys + .045, zfin - z), .006, n=8)
        E.tube([(.085, ys + .045, zfin - .18), (.075, yq, zfin - .10)], .006, 8, sym=True)
        E.m('chrome', 1).tour((-.112, ys - .20, sel[2] + .13), (-9, ys - .20, sel[2] + .13), [(0, .036), (.016, .036), (.022, .028), (.023, 0)], 20)      # avertisseur
    E.m('acier', 0).tube([(-.12, ym - .11, zm - .05), (-.150, ym - .10, zm + .06), (-.170, ym - .095, zm + .10)], [.007, .006, .009], 8)     # pédale de frein
    return E


# ---------------------------------------------------------------- Vespa PX
def vespa(c):
    E = Engin(c['id'])
    m = sum(c['essieux']) / 2
    za, zr, R = m, m - c['essieux'][1], c['rayon']
    for p in ('roue_av', 'roue_ar'):
        roue(E, p, R, .088, plein=True)
    ym = R
    tete = V(0, .86, za - .235)
    ax = V(0, tete[1] - R, tete[2] - za + .03)
    ax /= np.linalg.norm(ax)
    E.p('fourche', 'peinture', 2)
    E.cyl(V(0, 2 * R + .10, za - .10), tete + ax * .10, .026, n=20)
    E.m('chassis', 1).tube([(.072, R, za), (.078, R + .12, za - .055), (.052, 2 * R + .06, za - .09), (0, 2 * R + .12, za - .10)], [.020, .022, .022, .026], 14)      # bras unique, côté droit de roue
    ressort(E, (.100, R + .01, za - .035), (.085, 2 * R + .05, za - .10), .022, 7, .0035)
    G = []                                                            # garde-boue en goutte d'eau
    for a in np.linspace(.12, 2.62, 22):
        r_ = R + .062 + .030 * math.sin(a)
        w = .088 * (1 - .32 * abs((a - 1.45) / 1.3) ** 2.4)
        G.append([(w * math.sin(u), R + r_ * math.sin(a) * (1 - .0 * abs(u)) - .115 * (1 - math.cos(u)) * math.sin(a) ** .6 * 1.0, za + r_ * math.cos(a) - .060 * (1 - math.cos(u)) * math.cos(a)) for u in np.linspace(-PI / 2, PI / 2, 15)])
    E.p('fourche', 'peinture', 2).nappe(np.array(G), ref=(0, R, za), fin=False)
    E.doublure(np.array(G), .003, (0, R, za), 'peinture')
    E.m('chrome', 1).tube([(0, R + (R + .098) * math.sin(a) , za + (R + .098) * math.cos(a)) for a in np.linspace(.55, 1.5, 9)], [.002] + [.006] * 7 + [.002], 8)      # crête
    g = tete + (0, .175, -.005)
    lg = c['dim'][1] / 2 - .01
    peau(E, [(g[2] - .075, g[1] - .005, .050, .035, .045, 2.6), (g[2] - .02, g[1], .085, .050, .062, 2.6), (g[2] + .05, g[1] - .006, .088, .058, .070, 2.4), (g[2] + .095, g[1] - .012, .076, .068, .070, 2.1)], 'peinture', 2, 'fourche', m=12, n=36)      # tête de fourche carénée
    for s in (1, -1):
        E.m('peinture', 2).tube([g + (s * .06, 0, .0), g + (s * .16, .005, -.015), g + (s * (lg - .12), .012, -.050)], [.034, .024, .019], 18)
        a, b = g + (s * (lg - .125), .012, -.050), g + (s * lg, .018, -.082)
        E.m('ebonite', 1).tour(a, b, [(0, .022)] + [(.006 + .0075 * k, .0185 + .001 * (k % 2)) for k in range(15)] + [(.122, .023), (.130, .021), (.132, 0)], 18)
        E.m('chrome', 1).tube([a + (-s * .015, -.004, .022), a + (s * .05, -.012, .060), b + (s * .0, -.016, .058)], [.007, .006, .008], 8)
        o = g + (s * .24, .23, -.06)
        E.m('chrome', 0).tube([g + (s * .13, .02, -.01), g + (s * .17, .13, -.03), o], .0045, 8)
        E.m('chrome', 1).tour(o + (0, 0, .020), o + (0, 0, -9), [(0, 0), (.006, .028), (.016, .050), (.024, .054), (.026, .050), (.024, 0)], 28)
        w = g + (s * .115, -.048, .060)
        E.m('feu_orange', 1).boite(w, (.045, .026, .030), .010)
    phare(E, g + (0, -.012, .093), .066, 'peinture')
    q.cadran(E, g + (0, .056, .0), .040, -1.15, 'a_vit')
    E.pivot('fourche', tete, ax)
    # bouclier : large plaque galbée, bord roulé, puis plancher
    pro = [(.905, tete[2] - .022, .075, .02), (.875, tete[2] - .012, .165, .05), (.80, tete[2] + .000, .222, .07), (.66, tete[2] + .008, .245, .08), (.50, tete[2] + .004, .240, .07), (.38, tete[2] - .018, .222, .05), (.29, tete[2] - .070, .205, .025), (.245, tete[2] - .145, .195, .005), (.232, tete[2] - .25, .190, 0), (.232, zr + .42, .175, 0), (.245, zr + .33, .150, 0)]
    pro = np.array(pro)
    t = np.linspace(0, len(pro) - 1, 34)
    K = np.stack([douce(np.stack([np.arange(len(pro)), pro[:, k]], 1), t) for k in range(4)], 1)
    G = np.array([[(s * w, y, z - f * abs(s) ** 2.2) for s in np.linspace(-1, 1, 17)] for y, z, w, f in K])
    E.p('caisse', 'peinture', 2).nappe(G, ref=(0, .75, zr + .3), fin=False)
    E.doublure(G, .005, (0, .75, zr + .3), 'peinture')
    for j in (0, -1):
        E.m('acier', 1).tube([tuple(p) for p in G[1:24, j]], .0065, 8)
    peau(E, [(tete[2] - .035, .60, .030, .24, .22, 2.6), (tete[2] + .015, .60, .046, .225, .205, 2.4), (tete[2] + .050, .60, .036, .19, .17, 2.2)], 'peinture', 1, 'caisse', m=8, n=26)     # cache-avertisseur
    E.p('caisse', 'peinture', 2).tube([(0, .845, tete[2] + .004), (0, .74, tete[2] + .035), (0, .62, tete[2] + .075), (0, .52, tete[2] + .108)], [.034, .046, .056, .060], 24)      # nez du bouclier, autour de la colonne
    for k in range(0):
        E.m('chassis', 0).boite((0, .725 - .017 * k, tete[2] + .0605), (.040, .006, .006), .002)
    E.m('peinture', 2).boite((0, .57, tete[2] - .115), (.36, .32, .13), .03)          # vide-poches
    E.m('chassis', 1).boite((0, .70, tete[2] - .182), (.30, .006, .006), .002)
    E.m('chrome', 0).cyl((0, .66, tete[2] - .178), (0, .66, tete[2] - .19), .012, n=14)
    for x in (-.125, -.065, .065, .125):
        E.m('ebonite', 0).tube([(x, .242, tete[2] - .17), (x, .237, tete[2] - .26), (x, .237, zr + .44)], .006, 6)
    E.m('ebonite', 1).boite((0, .243, (tete[2] - .22 + zr + .42) / 2), (.085, .014, tete[2] - zr - .68), .005)
    E.m('ebonite', 1).boite((-.10, .27, tete[2] - .24), (.05, .012, .075), .004, tourne=q.rx(-.4))     # frein arrière, côté droit
    # poutre-coque arrière et deux joues
    ys = c['sieges'][0][1] - .02
    peau(E, [(zr + .335, .45, .070, .22, .19, 3), (zr + .29, .46, .105, .260, .22, 3), (zr + .16, .50, .140, .230, .20, 2.8), (zr - .06, .51, .150, .215, .14, 2.6), (zr - .24, .50, .130, .175, .06, 2.4), (zr - .37, .475, .095, .125, .035, 2.3), (zr - .43, .455, .060, .070, .02, 2.2)], 'peinture', 2, 'caisse', m=20, n=40)
    for s in (1, -1):
        G = peau(E, [(zr + .275, .470, .030, .090, .110, 2.2), (zr + .20, .465, .085, .140, .155, 2.3), (zr + .06, .455, .118, .160, .165, 2.4), (zr - .10, .450, .122, .155, .155, 2.4), (zr - .25, .455, .098, .130, .120, 2.3), (zr - .37, .465, .055, .080, .065, 2.2), (zr - .41, .470, .020, .035, .025, 2)], 'peinture', 2, 'caisse', x=s * .148, m=20, n=36, bombe=.8)
        E.m('chrome', 0).tube([(s * .235, .318, zr + .20), (s * .262, .305, zr - .02), (s * .240, .335, zr - .28)], [.003, .005, .003], 8)
    for k in range(6):                                                # ouïes de la joue moteur, à droite
        E.m('chassis', 0).boite((-.268, .52 - .026 * k, zr - .02), (.008, .010, .15), .003)
    E.m('fonte', 2).boite((-.075, R + .03, zr + .10), (.12, .17, .32), .04)
    E.m('acier', 1).cyl((-.045, R, zr), (-.11, R, zr), .060, n=24)
    ressort(E, (-.06, R + .06, zr - .10), (-.05, .46, zr - .14), .030, 6, .006)
    pot(E, [(-.06, R - .02, zr + .22), (-.07, .11, zr + .20), (-.05, .105, zr + .08)], [.016, .017, .018], 'chassis', m=14)
    E.m('chassis', 2).boite((-.02, .115, zr + .06), (.23, .075, .14), .030)
    pot(E, [(.02, .12, zr), (.075, .13, zr - .10), (.085, .13, zr - .24)], [.012, .012, .011], 'chassis', m=12)
    z1 = min(c['sieges'][-1][2] - .16, zr + .14)
    peau(E, [(zr + .36, ys - .040, .060, .022, .030, 3), (zr + .32, ys - .025, .105, .034, .040, 3.4), (zr + .16, ys - .018, .130, .038, .045, 3.6), (zr + .02, ys - .010, .132, .040, .048, 3.6), (zr - .16, ys - .002, .125, .040, .048, 3.4), (zr - .22, ys - .006, .095, .026, .034, 3)], 'skai', 2, 'caisse', m=18, n=36, bombe=.6)
    E.m('ebonite', 0).tube([(-.135, ys - .025, zr + .10), (0, ys + .026, zr + .10), (.135, ys - .025, zr + .10)], .008, 8)       # sangle
    feu_ar(E, V(0, .515, zr - .405), .095, .070, clignos=False)
    for s in (1, -1):
        E.m('feu_orange', 1).boite((s * .165, .515, zr - .365), (.045, .040, .030), .012)
    E.m('chassis', 1).tube([(.10, .20, zr + .44), (.15, .015, zr + .36), (-.15, .015, zr + .36), (-.10, .20, zr + .44)], .010, 10)          # béquille centrale
    E.m('chrome', 1).tube([(-.175, R + .10, zr + .28), (-.215, R + .12, zr + .30), (-.235, R + .21, zr + .20), (-.270, R + .215, zr + .20)], .008, 9)       # kick
    return E


# ---------------------------------------------------------------- Peugeot 103
def cyclo(c):
    E = Engin(c['id'])
    m = sum(c['essieux']) / 2
    za, zr, R = m, m - c['essieux'][1], c['rayon']
    for p in ('roue_av', 'roue_ar'):
        roue(E, p, R, .058, tambour=.052)
    tete = V(0, .72, za - .215)
    ax = V(0, tete[1] - R, tete[2] - za + .04)
    ax /= np.linalg.norm(ax)
    ys = c['sieges'][0][1] - .02
    E.p('fourche', 'peinture', 2)
    for s in (1, -1):
        o = V(s * .058, R, za)
        E.m('chrome', 1).cyl(o, o + ax * .30, .013, n=14)
        E.m('peinture', 2).tour(o + ax * .16, o + ax * 9, [(0, .016), (.01, .021), (.26, .021), (.30, .014)], 16)
        E.m('acier', 0).cyl(o + (s * .006, 0, 0), o + (s * .026, 0, 0), .011, n=6)
    E.m('peinture', 2).boite(tete - ax * .075, (.155, .034, .055), .012, tourne=q.rx(math.atan2(ax[2], ax[1])))
    E.cyl(tete - ax * .08, tete + ax * .12, .015, n=16)
    aile(E, [(R + (R + .028) * math.sin(a), za + (R + .028) * math.cos(a)) for a in np.linspace(.35, 2.75, 9)], .040, .020, 'peinture', 'peinture', m=26)
    g = tete + ax * .135
    guidon(E, g, c['dim'][1] / 2 - .01, .10, .15, mat='chrome', retros=False)
    f = tete + (0, .055, .085)
    peau(E, [(f[2] - .11, f[1], .045, .050, .055, 2.6), (f[2] - .05, f[1], .070, .066, .070, 2.8), (f[2] + .005, f[1], .076, .070, .072, 2.9)], 'peinture', 2, 'fourche', m=8, n=32)
    E.m('chrome', 1).boite(f + (0, 0, .012), (.142, .130, .012), .005)
    E.p('ph_g', 'phare', 2).boite(f + (0, 0, .018), (.128, .116, .016), .007)
    E.pivot('ph_g', f)
    q.cadran(E, f + (0, .078, -.045), .034, -1.0, 'a_vit')
    E.pivot('fourche', tete, ax)
    # poutre emboutie qui contient le réservoir, puis bas de cadre
    P = [(tete[2] - .005, tete[1] - .02), (tete[2] - .10, tete[1] - .13), (tete[2] - .21, .48), (tete[2] - .33, .415), (zr + .36, .395), (zr + .24, .42)]
    W = [.036, .050, .062, .062, .056, .046]
    Hh = [.060, .068, .075, .070, .062, .055]
    t = np.linspace(0, 5, 26)
    Kz, Ky = (douce(np.stack([np.arange(6), [p[k] for p in P]], 1), t) for k in (0, 1))
    Kw, Kh = (douce(np.stack([np.arange(6), v], 1), t) for v in (W, Hh))
    dz, dy = np.gradient(Kz), np.gradient(Ky)
    n_ = np.hypot(dz, dy)
    G = np.array([[(w * math.copysign(abs(math.cos(a)) ** (2 / 3.2), math.cos(a)), y - dz_ / k * -h * math.copysign(abs(math.sin(a)) ** (2 / 3.2), math.sin(a)) * -1, z + dy_ / k * -h * math.copysign(abs(math.sin(a)) ** (2 / 3.2), math.sin(a)) * -1) for a in np.linspace(0, 2 * PI, 32, endpoint=False)]
                  for z, y, w, h, dz_, dy_, k in zip(Kz, Ky, Kw, Kh, dz, dy, n_)])
    E.p('caisse', 'peinture', 2)
    for a, b in ((0, 9), (8, 18), (17, 26)):
        E.nappe(G[a:b], ferme=(False, True), ref=tuple(G[a:b].mean((0, 1))), fin=False)
    E.poser(G[-1], [tuple(range(32))], ref=tuple(G[-3].mean(0)))
    E.poser(G[0], [tuple(range(32))], ref=tuple(G[2].mean(0)))
    E.cyl(tete - ax * .075, tete + ax * .06, .024, n=20)
    E.m('ebonite', 1).tour((0, .555, tete[2] - .175), (0, .85, tete[2] - .06), [(-.01, .022), (.012, .024), (.018, .020), (.019, 0)], 20)     # bouchon, au creux de la poutre
    se = V(0, ys - .045, c['sieges'][0][2])
    b0 = V(0, .40, se[2] + .11 + .02)
    E.m('peinture', 2).tube([(0, .39, zr + .30), (0, .50, (zr + .27 + se[2]) / 2 + .03)], .024, 16)
    E.m('chrome', 1).tube([(0, .47, (zr + .28 + se[2]) / 2 + .04), se], .0135, 14)
    for s in (1, -1):
        E.m('peinture', 1).tube([(s * .035, .405, zr + .30), (s * .070, .33, zr + .15), (s * .076, R, zr)], .013, 12)
        E.tube([(s * .030, .50, zr + .22), (s * .078, .60, zr + .05), (s * .078, .62, zr - .10)], .010, 10)
        ressort(E, (s * .092, R + .02, zr), (s * .092, .60, zr + .055), .021, 10, .003)
        E.m('acier', 0).cyl((s * .07, R, zr), (s * .106, R, zr), .010, n=6)
    # selle cyclo à ressorts
    G = [[(sx * w, ys - .02 - .030 * abs(sx) ** 2.4 + up, se[2] + z) for sx in np.linspace(-1, 1, 13)] for z, w, up in ((.150, .020, -.012), (.135, .034, 0), (.06, .050, .002), (-.02, .085, -.004), (-.08, .118, .004), (-.125, .122, .012), (-.150, .095, .010))]
    E.m('skai', 2).nappe(np.array(G), ref=(0, ys - .2, se[2]))
    E.doublure(np.array(G), .028, (0, ys - .2, se[2]), 'skai')
    for s in (1, -1):
        ressort(E, (s * .070, ys - .115, se[2] - .09), (s * .070, ys - .040, se[2] - .09), .018, 4, .0035, .006)
    aile(E, [(R + (R + .030) * math.sin(a), zr + (R + .030) * math.cos(a)) for a in np.linspace(.75, 2.95, 9)], .042, .022, 'peinture', 'peinture', m=26)
    # moteur couché, carters moulés, poulie
    E.m('fonte', 2)
    peau(E, [(zr + .22, .265, .045, .045, .045, 3), (zr + .32, .262, .062, .062, .062, 3), (zr + .42, .262, .058, .060, .060, 3), (zr + .46, .265, .040, .040, .040, 3)], 'fonte', 2, 'caisse', m=9)
    for k in range(8):
        E.m('acier' if k % 2 else 'fonte', 0).boite((0, .285 + .004 * k, zr + .46 + .013 * k), (.105, .100, .0045), .002, tourne=q.rx(-.25))
    E.m('fonte', 1).cyl((0, .28, zr + .44), (0, .32, zr + .58), .032, n=18)
    for s, x in ((1, .088), (-1, .086)):
        panneau(E, [(zr + .56, .355), (zr + .20, .345), (zr - .06, .325), (zr - .07, .265), (zr + .18, .205), (zr + .42, .185), (zr + .54, .235)], s * x, .016, mat='plastique', rayon=.05)
        E.m('acier', 1).tour((s * .100, .262, zr + .36), (s * 9, .262, zr + .36), [(0, .030), (.006, .030), (.008, .012), (.010, 0)], 24)
        p0 = V(s * .108, .262, zr + .36)                              # pédales
        p1 = p0 + (s * .012, -.115 * s, .02 * s)
        E.m('chrome', 1).tube([p0 - (s * .02, 0, 0), p0, p1], .0075, 10)
        E.m('ebonite', 1).boite(p1 + (s * .055, 0, 0), (.090, .022, .060), .005)
        E.m('chrome', 0).cyl(p1, p1 + (s * .10, 0, 0), .006, n=8)
    pot(E, [(-.02, .255, zr + .53), (-.05, .19, zr + .54), (-.085, .16, zr + .42), (-.100, .165, zr + .25)], [.012, .012, .013, .015], 'chrome', m=22)
    E.m('chrome', 2).tour((-.100, .165, zr + .25), (-.112, .180, zr - .22), [(0, .015), (.012, .028), (.40, .030), (.425, .022), (.427, .008), (.45, .008)], 24)
    E.m('acier', 0)                                                   # porte-bagages
    zq = zr - .30
    E.tube([(.075, .645, zr + .16), (.075, .655, zq + .02), (.045, .655, zq - .02), (0, .655, zq - .025)], .006, 9, sym=True)
    for x in (-.035, 0, .035):
        E.tube([(x, .655, zr + .15), (x, .655, zq - .02)], .0045, 7)
    for z in (zr + .13, zr - .06, zq + .04):
        E.cyl((-.074, .650, z), (.074, .650, z), .005, n=8)
    E.tube([(.075, .650, zq + .06), (.082, .47, zr - .10), (.082, R + .02, zr - .005)], .0055, 8, sym=True)
    feu_ar(E, V(0, .565, zr - .315), .060, .062, clignos=False)
    E.m('chrome', 1).tube([(.05, .215, zr + .34), (.085, .012, zr + .27), (-.085, .012, zr + .27), (-.05, .215, zr + .34)], .009, 10)
    return E


# ---------------------------------------------------------------- attelage Ural
def ural(c, secours):
    E = Engin(c['id'])
    m = sum(c['essieux']) / 2
    za, zr, R = m, m - c['essieux'][1], c['rayon']
    for p in ('roue_av', 'roue_ar'):
        roue(E, p, R, .098, tambour=.095, sculpture=False, rayons=40)
    tete = V(0, R + .52, za - .30)
    ax = V(0, tete[1] - R, tete[2] - za)
    ax /= np.linalg.norm(ax)
    h = np.linalg.norm(V(0, tete[1] - R, tete[2] - za)) + .07
    E.p('fourche', 'peinture', 2)
    for s in (1, -1):
        o = V(s * .100, R, za)
        E.m('fonte', 1).tour(o - ax * .03, o + ax, [(0, 0), (0, .020), (.02, .027), (.16, .027), (.17, .024)], 20)
        E.m('chrome', 1).cyl(o + ax * .15, o + ax * .30, .018, n=16)
        E.m('peinture', 2).tour(o + ax * .25, o + ax * 9, [(0, .026), (.01, .034), (.10, .036), (h - .27, .033), (h - .25, .024)], 22)
        E.m('acier', 0).cyl(o, o + (s * .036, 0, 0), .013, n=6)
    for y in (-.06, .065):
        E.m('fonte', 2).boite(tete + ax * y, (.255, .030, .070), .013, tourne=q.rx(math.atan2(ax[2], ax[1])))
    g = tete + ax * .115
    guidon(E, g, .36, .10, .14, retros=True)
    aile(E, [(R + (R + .045) * math.sin(a), za + (R + .045) * math.cos(a)) for a in np.linspace(.42, 2.85, 9)], .078, .045, 'peinture', 'peinture', m=28)
    for s in (1, -1):
        E.m('chassis', 0).tube([(s * .10, R, za), (s * .082, R + (R + .03) * math.sin(2.55), za + (R + .03) * math.cos(2.55))], .006, 8)
    phare(E, tete + (0, .045, .115), .090, 'peinture')
    q.cadran(E, tete + (0, .125, .060), .038, -.8, 'a_vit')
    E.pivot('fourche', tete, ax)
    ym, zm, ys = R + .03, .055, c['sieges'][0][1] - .02
    E.p('caisse', 'chassis', 1)
    E.tour(tete - ax * .06, tete + ax, [(0, .033), (.12, .033)], 24)
    E.tube([tete + (0, .0, -.02), (0, ys - .12, zm - .06), (0, ys - .17, zr + .22)], .020, 12)
    for s in (1, -1):
        E.tube([tete + (s * .015, -.03, -.01), (s * .11, ym + .10, zm + .30), (s * .13, ym - .15, zm + .19), (s * .13, ym - .17, zm - .10), (s * .11, ym - .10, zm - .30), (s * .105, R + .05, zr + .12), (s * .105, ys - .16, zr + .12), (s * .05, ys - .155, zm - .15)], .0155, 11)
        ressort(E, (s * .125, R + .03, zr), (s * .120, ys - .10, zr + .08), .033, 8, .006, .020)
        E.m('chassis', 1).tube([(s * .10, ym - .02, zm - .33), (s * .110, R, zr)], .018, 12)
        E.m('chassis', 1)
    # bicylindre à plat
    E.m('fonte', 2)
    peau(E, [(zm - .22, ym, .085, .100, .100, 3), (zm - .08, ym, .110, .125, .120, 3), (zm + .10, ym + .01, .130, .140, .130, 2.8), (zm + .20, ym + .02, .105, .115, .110, 2.4), (zm + .235, ym + .02, .080, .085, .085, 2.2)], 'fonte', 2, 'caisse', m=12, n=36)
    peau(E, [(zm - .40, ym - .01, .070, .080, .080, 3), (zm - .30, ym, .088, .098, .095, 3), (zm - .20, ym, .092, .100, .098, 3)], 'fonte', 2, 'caisse', m=6)      # boîte
    for s in (1, -1):
        z0 = zm + .06 + s * .018
        E.m('fonte', 2).cyl((s * .12, ym, z0), (s * .30, ym, z0), .052, n=22)
        for k in range(10):
            E.m('acier' if k % 2 else 'fonte', 1 if k % 2 else 0).tour((s * (.140 + .0155 * k), ym, z0), (s * 9, ym, z0), [(0, .05), (0, .090), (.004, .090), (.004, .05)], 28)
        E.m('acier', 2)
        o = V(s * .300, ym, z0)
        E.tour(o, o + (s, 0, 0), [(0, .060), (0, .088), (.028, .088), (.050, .078), (.062, .050), (.064, 0)], 30)          # cache-culbuteurs
        E.m('chrome', 0).tour(o + (s * .060, 0, 0), o + (s * 9, 0, 0), [(0, .010), (.012, .010), (.013, 0)], 6)
        E.m('ebonite', 0).tube([(s * .27, ym + .085, z0 + .02), (s * .22, ym + .14, z0 + .03), (s * .06, ym + .20, zm + .05)], .005, 7)
        E.m('fonte', 1).boite((s * .19, ym + .015, z0 - .125), (.060, .085, .055), .012)
        E.m('ebonite', 1).tube([(s * .19, ym + .02, z0 - .15), (s * .13, ym + .05, z0 - .23), (s * .05, ym + .10, zm - .22)], .017, 12)
        pot(E, [(s * .265, ym - .03, z0 + .085), (s * .262, ym - .10, z0 + .12), (s * .215, ym - .165, z0 + .02), (s * .165, ym - .165, zm - .24), (s * .165, ym - .150, zr + .22)], [.020] * 5, 'chrome', m=26)
        E.m('chrome', 2).tour((s * .165, ym - .150, zr + .22), (s * .170, ym - .110, zr - .33), [(0, .020), (.05, .040), (.40, .044), (.52, .030), (.545, .014)], 26)
    E.m('chrome', 1).tube([(-.090, ym - .01, zr + .42), (-.095, R, zr + .03)], .014, 14)      # arbre de transmission, à droite
    E.m('fonte', 2).tour((-.060, R, zr), (-9, R, zr), [(0, .05), (0, .098), (.040, .092), (.062, .060), (.064, 0)], 32)
    # réservoir en goutte, genouillères
    zt0, zt1 = tete[2] - .06, .10
    E.p('caisse')
    peau(E, [(zt0, ys + .065, .055, .070, .085, 2.3), (zt0 - .07, ys + .070, .118, .105, .115, 2.4), (zt0 - .18, ys + .060, .152, .112, .125, 2.5), (zt0 - .29, ys + .035, .140, .090, .115, 2.5), (zt1 + .02, ys + .005, .095, .050, .080, 2.4), (zt1 - .02, ys - .010, .060, .025, .045, 2.3)], 'peinture', 2, m=20, n=40, bombe=.7)
    for s in (1, -1):
        panneau(E, [(zt0 - .16, ys + .085), (zt1 + .06, ys + .040), (zt1 + .07, ys - .030), (zt0 - .18, ys - .020)], s * .143, .012, mat='ebonite', rayon=.045)
    E.m('chrome', 1).tour((0, ys + .165, zt0 - .13), (0, 9, zt0 - .13), [(0, .036), (.012, .038), (.022, .034), (.026, 0)], 28)
    # deux selles de caoutchouc sur ressorts
    for k, (z, y) in enumerate(((c['sieges'][0][2], ys), (c['sieges'][1][2] - .04, ys + .035))):
        G = [[(sx * w, y - .030 * abs(sx) ** 2.5 + up, z + dz) for sx in np.linspace(-1, 1, 15)] for dz, w, up in ((.165, .022, -.020), (.145, .040, -.006), (.07, .070, -.004), (-.01, .118, -.012), (-.08, .145, 0), (-.125, .140, .014), (-.150, .100, .016))]
        E.m('skai', 2).nappe(np.array(G), ref=(0, y - .2, z))
        E.doublure(np.array(G), .022, (0, y - .2, z), 'skai')
        for s in (1, -1):
            ressort(E, (s * .080, y - .125, z - .09), (s * .080, y - .030, z - .09), .022, 5, .0045, .007)
        E.m('chassis', 1).tube([(-.080, y - .125, z - .09), (0, y - .115, z + .02), (.080, y - .125, z - .09)], .008, 8)
        if k:
            E.m('chrome', 1).tube([(-.075, y - .02, z + .185), (-.075, y + .045, z + .195), (.075, y + .045, z + .195), (.075, y - .02, z + .185)], .009, 10)
    aile(E, [(R + (R + .045) * math.sin(a), zr + (R + .045) * math.cos(a)) for a in np.linspace(.62, 2.95, 9)], .080, .048, 'peinture', 'peinture', m=28)
    feu_ar(E, V(0, .60, zr - .335), .080, .055, clignos=False)
    cale_pieds(E, ym - .15, zm - .16, .27)
    E.m('chrome', 1).tube([(.10, ym - .05, zm - .30), (.150, ym - .03, zm - .32), (.165, ym + .10, zm - .38), (.235, ym + .10, zm - .36)], .009, 9)
    # nacelle : barque emboutie, passage d'homme bordé, coffre à l'arrière
    xs = -c['dim'][1] * .62 + .02
    z0, z1 = za + .26, zr - .46
    St = [(z0, .50, .070, .070, .090, 2.4), (z0 - .10, .50, .150, .130, .150, 2.6), (z0 - .38, .52, .235, .225, .220, 2.8), (z0 - .75, .53, .275, .285, .230, 3.6), (z0 - 1.25, .54, .280, .300, .225, 4.4), (z1 + .16, .57, .272, .285, .200, 4.6), (z1, .60, .250, .240, .165, 4.2)]
    zo1, zo0 = z0 - .74, z0 - 1.38                                    # ouverture
    G = anneaux(St, 34, 48, .22)
    trou = [[G[min(i, len(G) - 1)][:, 2].mean() < zo1 and G[min(i + 1, len(G) - 1)][:, 2].mean() > zo0 and 5 <= j < 19 for j in range(48)] for i in range(len(G))]
    peau(E, St, 'peinture', 2, 'caisse', garder=lambda i, j: not trou[i][j % 48], x=xs, m=34, n=48, bombe=.22, dos='garniture')
    I = [i for i in range(len(G)) if any(trou[i])]
    a, b = I[0], I[-1] + 1
    B = [G[a][j] for j in range(5, 20)] + [G[i][19] for i in range(a + 1, b)] + [G[b][j] for j in range(19, 4, -1)] + [G[i][5] for i in range(b - 1, a, -1)]
    E.p('caisse', 'ebonite', 1).tube([V(*p) + (xs, 0, 0) for p in B], .013, 10, ferme=True)
    s_ = c['sieges'][-1]
    q.siege(E, (xs, s_[1] + .02, (zo0 + zo1) / 2 - .10), .40, .40, pied=0)
    G = [[(xs + u * w, y, z - .10 * abs(u) ** 2.5) for u in np.linspace(-1, 1, 13)] for y, z, w in ((.80, zo1 + .02, .20), (.90, zo1 + .00, .205), (1.00, zo1 - .05, .18), (1.03, zo1 - .065, .14))]
    E.p('caisse', 'verre', 1).nappe(np.array(G), ref=(xs, .85, zo1 - .5))
    E.m('chrome', 0).tube([tuple(p) for p in np.array(G)[-1]], .004, 7)
    E.m('chrome', 1).tube([(xs - .17, .815, zo1 + .055), (xs - .17, .885, zo1 + .05), (xs + .17, .885, zo1 + .05), (xs + .17, .815, zo1 + .055)], .009, 10)
    E.m('chassis', 1)                                                 # châssis tubulaire et trois attaches
    E.tube([(xs + .27, .315, z0 - .20), (xs + .10, .300, z0 - .02), (xs - .10, .300, z0 - .02), (xs - .30, .315, z0 - .22), (xs - .30, .315, zr + .02), (xs + .27, .315, zr + .02)], .021, 12, ferme=True)
    for a, b in (((xs + .27, .315, z0 - .32), (-.12, ym - .12, zm + .20)), ((xs + .27, .315, zr + .16), (-.11, ym - .10, zm - .30)), ((xs + .27, .335, zm), (-.03, ys - .12, zm + .05))):
        E.cyl(a, b, .015, n=12)
    p = V(xs - .375, R, zr + .22)
    E.p('caisse')
    A = Engin('roue')                                                 # troisième roue : la même, posée fixe
    roue(A, 'caisse', R, .098, tambour=.095, rayons=40)
    for S, F, M, N, U in zip(*[[A.L['caisse'][k]] for k in range(5)]):
        X = np.concatenate(S) + p
        for mt in sorted(set(M)):
            I = [i for i, k in enumerate(M) if k == mt]
            for nv in sorted({N[i] for i in I}):
                J = [F[i] for i in I if N[i] == nv]
                u = sorted({int(k) for f in J for k in f})
                r = {k: n for n, k in enumerate(u)}
                b_, L_ = E.L['caisse'][5], E.L['caisse']
                L_[0].append(X[u])
                L_[1] += [tuple(b_ + r[int(k)] for k in f) for f in J]
                L_[2] += [mt] * len(J)
                L_[3] += [nv] * len(J)
                L_[4] += [U[i] for i in I if N[i] == nv]
                L_[5] += len(u)
    E.m('chassis', 1).cyl(p + (0, 0, 0), p + (.16, 0, 0), .020, n=14)
    aile(E, [(R + (R + .05) * math.sin(a), p[2] + (R + .05) * math.cos(a)) for a in np.linspace(.25, 2.95, 9)], .080, .048, 'peinture', 'peinture', x=p[0], m=28)
    E.m('feu_orange', 1).boite((p[0], 2 * R + .075, p[2] + .06), (.040, .030, .050), .010)
    secours(E, c, z1 - .06, .70, xs, R * .92)
    return E


# ---------------------------------------------------------------- quad 1987 (type Honda FourTrax)
def quad(c):
    E = Engin(c['id'])
    m = sum(c['essieux']) / 2
    za, zr, R, vo = m, m - c['essieux'][1], c['rayon'], c['voie']
    l = .20                                                           # pneus ballon basse pression, crampons en chevron
    for p, w in (('roue_av', l), ('roue_ar', l * 1.12)):
        h, rj = w / 2, R * .50
        E.p(p, 'pneu', 2).tour((-h, 0, 0), (h, 0, 0), [(.010, rj), (-.004, rj + .018), (-.010, R * .74), (.006, R * .88), (.030, R * .955), (h, R * .975), (2 * h - .030, R * .955), (2 * h - .006, R * .88), (2 * h + .010, R * .74), (2 * h + .004, rj + .018), (2 * h - .010, rj)], 48)
        for i in range(22):
            a = 2 * PI * i / 22
            for s in (1, -1):
                b = a + (0 if s > 0 else PI / 22)
                E.m('pneu', 0).boite(q.rx(-b) @ V(s * h * .50, R * .982, 0), (h * .98, .022, .026), .004, tourne=q.rx(-b) @ q.ry(s * .55) @ q.rz(-s * .10))
        E.m('jante', 2).tour((-h, 0, 0), (h, 0, 0), [(.006, rj + .012), (.008, rj - .004), (.030, rj - .012), (.045, rj - .035), (2 * h - .045, rj - .035), (2 * h - .030, rj - .012), (2 * h - .008, rj - .004), (2 * h - .006, rj + .012)], 40)
        for s in (1, -1):
            E.tour((0, 0, 0), (s, 0, 0), [(.022, rj - .034), (.034, rj * .62), (.030, .045), (.060, .040), (.062, 0)], 32)
            for k in range(4):
                a = 2 * PI * k / 4 + .4
                o = V(s * .032, .062 * math.cos(a), .062 * math.sin(a))
                E.m('chrome', 0).tour(o, o + (s, 0, 0), [(0, .010), (.012, .010), (.014, 0)], 6)
            E.m('jante', 2)
    ys = c['sieges'][0][1] - .02
    ym, zm = R + .06, .03
    tete = V(0, ys + .10, za - .30)
    ax = V(0, .90, -.43)
    ax /= np.linalg.norm(ax)
    # cadre, train avant, pont arrière
    E.p('caisse', 'chassis', 1)
    for s in (1, -1):
        E.tube([(s * .05, tete[1] - .02, tete[2]), (s * .14, ys - .10, .10), (s * .14, ys - .12, zr - .10), (s * .10, ym + .02, zr - .16)], .016, 11)
        E.tube([(s * .05, tete[1] - .10, tete[2] + .03), (s * .15, R + .05, za - .10), (s * .16, R - .08, za - .20), (s * .16, R - .08, zr + .22), (s * .12, ym + .02, zr + .05)], .016, 11)
        for z in (za - .11, za + .10):                                # triangles superposés
            E.tube([(s * .13, R - .06, z), (s * (vo / 2 - .12), R - .045, za)], .012, 10)
            E.tube([(s * .12, R + .11, z), (s * (vo / 2 - .13), R + .085, za)], .010, 10)
        E.m('fonte', 1).boite((s * (vo / 2 - .115), R + .02, za), (.040, .165, .060), .012)
        ressort(E, (s * (vo / 2 - .19), R - .03, za + .02), (s * .16, ys - .16, za - .06), .030, 8, .005, .017)
        E.m('chassis', 1).tube([(s * .03, R + .02, za - .13), (s * (vo / 2 - .13), R + .015, za - .085)], .008, 9)          # biellette
        E.cyl((s * .07, R, za), (s * (vo / 2 - .09), R, za), .014, n=12)
    E.m('fonte', 2)
    peau(E, [(za - .09, R, .060, .070, .070, 2.6), (za, R, .085, .090, .085, 2.4), (za + .09, R, .055, .060, .060, 2.6)], 'fonte', 2, m=8)
    E.m('chassis', 1).cyl((-(vo / 2 - .11), R, zr), (vo / 2 - .11, R, zr), .030, n=18)
    peau(E, [(zr - .11, R, .070, .075, .080, 2.4), (zr, R, .105, .110, .105, 2.4), (zr + .11, R, .070, .070, .070, 2.6)], 'fonte', 2, m=8)
    ressort(E, (0, R + .09, zr + .06), (0, ys - .13, zr + .22), .040, 7, .007, .022)
    monocylindre(E, ym, zm, False, False, .45)
    E.m('chassis', 1).cyl((0, ym - .06, zm - .20), (0, R, zr + .10), .024, n=14)
    pot(E, [(-.04, ym + .20, zm + .20), (-.10, ym + .10, zm + .24), (-.155, ym + .06, zm + .04), (-.165, ym + .10, zr + .30)], [.017] * 4, 'chrome', m=24)
    E.m('chassis', 2).tour((-.165, ym + .10, zr + .30), (-.190, ym + .17, zr - .26), [(0, .018), (.02, .048), (.46, .052), (.50, .036), (.502, .014), (.54, .014)], 26)
    # colonne, guidon, nacelle
    E.p('fourche', 'chassis', 1).cyl(tete - ax * .30, tete + ax * .10, .016, n=14)
    g = tete + ax * .13
    guidon(E, g, .385, .085, .13, mat='chassis', retros=False)
    peau(E, [(g[2] - .055, g[1] + .012, .045, .025, .030, 2.8), (g[2] + .0, g[1] + .018, .075, .040, .045, 2.8), (g[2] + .075, g[1] + .012, .060, .034, .040, 2.6)], 'plastique', 2, 'fourche', m=9)
    q.cadran(E, g + (0, .064, -.012), .034, -.9, 'a_vit')
    E.pivot('fourche', tete, ax)
    E.p('caisse')
    # réservoir et selle
    zt = tete[2] - .05
    peau(E, [(zt + .02, ys + .015, .080, .055, .100, 2.6), (zt - .06, ys + .025, .130, .075, .140, 2.7), (zt - .16, ys + .010, .140, .060, .140, 2.8), (zt - .25, ys - .015, .115, .025, .090, 2.8)], 'peinture', 2, m=14, n=36, bombe=.5)
    E.m('ebonite', 1).tour((0, ys + .088, zt - .10), (0, 9, zt - .10), [(0, .034), (.020, .036), (.026, .030), (.028, 0)], 24)
    peau(E, [(zt - .16, ys + .020, .085, .040, .040, 3), (zt - .24, ys - .005, .120, .036, .060, 3.6), (-.12, ys - .015, .145, .036, .070, 3.8), (zr + .12, ys - .005, .150, .038, .065, 3.8), (zr + .02, ys + .005, .130, .030, .045, 3.4)], 'skai', 2, m=18, n=36, bombe=.6)
    # ailes : grandes coques larges, retombées, soudées au corps
    for av in (1, 0):
        z = za if av else zr
        U = np.linspace(0, 1, 15)
        for s in (1, -1):
            G = []
            for a in np.linspace(.35 if av else .15, 2.85 if av else 2.75, 20):
                r_ = R + .085
                yy, zz = R + .030 + r_ * math.sin(a) ** .85 * .97, z + r_ * 1.08 * math.cos(a)
                G.append([(s * (.115 + (vo / 2 + l * .42 - .115) * u), yy + (.055 * (1 - u) ** 1.6 if math.sin(a) > .5 else .02 * (1 - u)) - .040 * max(0, u - .72) ** 1.3 / .19 * (1 if math.sin(a) > .3 else .4), zz) for u in U])
            G = np.array(G)
            G[:, :, 1] = np.minimum(G[:, :, 1], ys + .02)
            E.m('peinture', 2).nappe(G, ref=(s * vo / 2, R, z), fin=False)
            E.doublure(G, .005, (s * vo / 2, R, z), 'plastique')
            E.m('ebonite', 1).tube([tuple(p) for p in G[:, -1]], .006, 8)
    G = np.array([[(x * .135, y - .020 * abs(x) ** 2.5, z) for x in np.linspace(-1, 1, 13)] for y, z in ((ys - .01, zt + .06), (ys - .005, za + .02), (ys - .035, za + .22), (ys - .10, za + .33), (ys - .20, za + .37))])
    E.m('peinture', 2).nappe(G, ref=(0, R, za - .1))
    E.doublure(G, .005, (0, R, za - .1), 'plastique')
    G = np.array([[(x * .150, y - .018 * abs(x) ** 2.5, z) for x in np.linspace(-1, 1, 13)] for y, z in ((ys - .035, zr + .16), (ys - .030, zr - .06), (ys - .045, zr - .24), (ys - .09, zr - .34), (ys - .17, zr - .39))])
    E.m('peinture', 2).nappe(G, ref=(0, R, zr + .1))                   # croupion entre les deux ailes
    E.doublure(G, .005, (0, R, zr + .1), 'plastique')
    for s, n in ((1, 'ph_g'), (-1, 'ph_d')):
        p = V(s * .145, ys - .13, za + .335)
        E.p('caisse')
        phare(E, p, .056, 'plastique', n)
    E.p('caisse')
    # porte-bagages et pare-buffle tubulaires
    E.m('chassis', 1)
    yr = ys + .055
    for z0, z1, w in ((za - .10, za + .34, .33), (zr + .02, zr - .42, .36)):
        E.tube([(w, yr, z0), (w, yr, z1), (-w, yr, z1), (-w, yr, z0)], .0105, 11, ferme=True)
        for k in range(1, 7):
            x = -w + 2 * w * k / 7
            E.tube([(x, yr, z0), (x, yr, z1)], .006, 8)
        for s in (1, -1):
            E.tube([(s * w * .55, yr, z1), (s * .14, ys - .13, (z0 * .3 + z1 * .7))], .009, 9)
            E.tube([(s * w * .55, yr, z0), (s * .13, ys - .11, z0)], .009, 9)
    zb = za + c['avant'] - .02
    E.tube([(.13, R - .06, za + .10), (.17, R, zb), (.20, ys - .15, zb), (.17, ys - .04, zb - .02), (.17, yr, za + .34)], .0125, 11, sym=True)
    for y in (R + .02, ys - .15, ys - .04):
        E.cyl((-.19, y, zb), (.19, y, zb), .011, n=12)
    for s, n in ((1, 'fe_g'), (-1, 'fe_d')):
        p = V(s * .25, ys - .10, zr - R - .105)
        E.p('caisse', 'plastique', 1).boite(p + (0, 0, .03), (.085, .055, .04), .010)
        E.p(n, 'feu_rouge', 1).boite(p, (.075, .045, .030), .010)
        E.pivot(n, p)
    E.p('caisse', 'acier', 1).boite((0, R + .01, zr - .20), (.05, .014, .20), .004)      # attelage
    E.m('chrome', 1).tour((0, R + .016, zr - .285), (0, 9, zr - .285), [(0, .012), (.012, .012), (.02, .022), (.036, .025), (.052, .018), (.058, 0)], 24)
    for s in (1, -1):
        E.m('acier', 1).boite((s * .235, R - .03, -.02), (.13, .018, .22), .005)
        for k in range(6):
            E.boite((s * .235, R - .016, -.11 + .036 * k), (.11, .010, .006), .001)
        E.m('chassis', 1).tube([(s * .16, R - .08, .06), (s * .30, R - .045, .07)], .010, 9)
    E.m('acier', 0).tube([(-.17, R - .02, .10), (-.215, R + .02, .16), (-.245, R + .025, .19)], [.008, .007, .011], 9)
    return E


# ---------------------------------------------------------------- buggys tubulaires
def buggy(c, t, roues, garnissage):
    E = Engin(c['id'])
    L, l, h = c['dim']
    m = c['essieux'][1] / 2
    za, zr, R = m, -m, c['rayon']
    zav, zar = m + c['avant'], m + c['avant'] - L
    sable = t == 'sable'
    roues(E, c, 'tracteur' if sable else 'terrain', 'tole', R * .70, False, .5)
    s0 = c['sieges'][0]
    s0 = (min(s0[0], l * .30 - .20), *s0[1:])
    x = max(l * .30, s0[0] + .235)
    y0 = min(R + .01, s0[1] - .175)                                   # longerons bas, sous l'assise
    yc = s0[1] + .19                                                  # ceinture à hauteur de hanche
    zt = s0[2] + .60                                                  # traverse de tableau
    zp = min(za + .16, garnissage.portee(s0, y0 + .035) + .20)        # cloison des pédales
    zd = s0[2] - .33                                                  # arceau principal derrière les dossiers
    yt = max(h, s0[1] + .86) if not sable else h
    E.p('caisse', 'peinture', 2)
    T = lambda P, r=.021, n=14, sym=True: E.tube(P, r, n, sym=sym)
    xt = x * .78
    T([(.20, y0 + .10, zav - .03), (.27, y0 + .02, zp), (x, y0, zt - .06), (x, y0, zd), (.24, y0 + .03, zr - .10)], .022)                       # longeron bas
    T([(.20, y0 + .14, zav - .03), (.28, yc - .08, zp), (x, yc, zt), (x, yc, zd), (.27, yc - .03, zr - .08), (.24, yc - .10, zar + .06)], .021)         # ceinture
    T([(x, y0, zd), (x, yc, zd), (xt + .02, yt - .10, zd - .02), (xt - .05, yt, zd - .02), (0, yt + .005, zd - .02)], .024)                                 # arceau
    T([(x, yc, zt), (xt + .02, yt - .13, s0[2] + .30), (xt - .04, yt - .015, s0[2] + .18), (xt - .05, yt, zd - .02)], .022)                    # montant et toit
    T([(xt - .04, yt - .015, s0[2] + .18), (0, yt - .010, s0[2] + .18)], .020)
    T([(xt - .02, yt - .08, zd - .02), (.27, yc - .03, zr - .08)], .020)                                                             # jambe de force
    T([(x, y0, zt), (x, yc, zt)], .019)
    T([(x, y0, zd + .02), (x, yc, zt - .28)], .015)                                                                             # diagonale de flanc
    T([(x, y0, zt - .06), (x, yc, zt - .28)], .015)
    T([(xt - .05, yt, zd - .02), (0, y0 + .02, zd)], .015)                                                                      # croix d'arceau
    for y, z, w in ((yc, zt, x), (y0, zt - .06, x), (y0, zd, x), (yc, zd, x), (yc - .03, zr - .08, .27), (y0 + .03, zr - .10, .24), (yc - .08, zp, .28), (y0 + .02, zp, .27), (y0 + .10, zav - .03, .20), (y0 + .14, zav - .03, .20), (yc - .10, zar + .06, .24)):
        E.cyl((-w, y, z), (w, y, z), .018, n=14)
    for s in (1, -1):                                                 # goussets
        for p in ((x, y0, zd), (x, yc, zt)):
            E.m('peinture', 1).plaque([(p[2], p[1]), (p[2] + .075, p[1]), (p[2], p[1] + (.075 if p[1] == y0 else -.075))], .004, 0, s * p[0], .001)
    # nez et tableau de tôle pliée, plancher larmé
    G = [[(u * w, y - .025 * abs(u) ** 3, z) for u in np.linspace(-1, 1, 13)] for y, z, w in ((y0 + .165, zav - .02, .19), (y0 + .20, zav - .10, .215), (yc - .055, zp, .285), (yc + .030, (zp + zt) / 2, x * .92), (yc + .045, zt + .02, x * .98), (yc + .035, zt - .045, x * .98))]
    E.m('peinture', 2).nappe(np.array(G), ref=(0, y0, zt - .2))
    E.doublure(np.array(G), .004, (0, y0, zt - .2), 'peinture')
    E.m('peinture2', 2).boite((0, yc - .055, zt - .035), (2 * x - .05, .165, .012), .004)
    E.m('acier', 1).boite((0, y0 + .020, (zp + zd) / 2), (2 * x - .08, .006, zp - zd), .002)
    E.m('acier', 0)
    for i in range(int((zp - zd) / .075)):
        for j in range(-4, 5):
            E.boite((j * x * .21 + (.02 if i % 2 else -.02), y0 + .0245, zd + .04 + .075 * i), (.036, .003, .008), .001, tourne=q.ry(.8 if (i + j) % 2 else -.8))
    E.m('acier', 1).boite((0, (y0 + yc) / 2 + .0, zp + .012), (.50, yc - y0 - .08, .006), .002)
    # train avant : bras tirés façon Coccinelle, combinés ; train arrière à trompettes
    vo = c['voie'] / 2
    for s in (1, -1):
        for y in (R - .055, R + .065):
            E.m('chassis', 1).cyl((s * .0, y, za + .11), (s * .30, y, za + .11), .030, n=18)
            E.boite((s * (vo - .19), y - .004, za + .055), (.032, .040, .16), .010)
            E.cyl((s * .29, y, za + .11), (s * (vo - .18), y, za + .11), .018, n=14)
        E.m('fonte', 1).boite((s * (vo - .145), R, za), (.050, .175, .060), .014)
        E.m('acier', 1).cyl((s * (vo - .15), R, za), (s * (vo - .04), R, za), .026, n=16)
        E.m('chassis', 1).tube([(s * .04, R + .02, za - .06), (s * (vo - .15), R + .01, za - .055)], .009, 10)
        ressort(E, (s * (vo - .20), R - .04, za + .02), (s * .27, yc - .06, zp + .02 if zp < za + .1 else za - .02), .034, 9, .006, .020)
        E.m('chassis', 1).tube([(s * .10, R, zr), (s * (vo - .10), R, zr)], [.050, .034], 16)
        E.tube([(s * x * .85, y0 + .03, zr + .34), (s * (vo - .15), R, zr + .02)], .020, 12)
        E.m('acier', 1).tour((s * (vo - .12), R, zr), (s * 9, R, zr), [(0, .04), (0, .115), (.05, .115), (.055, .05)], 28)
        ressort(E, (s * (vo - .19), R + .02, zr - .02), (s * .27, yc - .05, zr - .05), .036, 9, .0065, .022)
    # moteur à plat, turbine carénée, échappement
    zm = zr - .30
    E.p('caisse')
    peau(E, [(zr + .24, R + .01, .060, .070, .070, 2.6), (zr + .08, R + .01, .095, .100, .100, 2.6), (zr - .10, R + .01, .150, .140, .120, 3)], 'fonte', 2, m=8)
    if sable:
        E.m('fonte', 2).boite((0, R + .03, zm + .02), (.24, .22, .30), .030)
        for s in (1, -1):
            for z in (zm + .09, zm - .05):
                for k in range(8):
                    E.m('acier' if k % 2 else 'fonte', 0).boite((s * (.135 + .016 * k), R + .03, z), (.005, .135, .118), .002)
            E.m('fonte', 1).boite((s * .275, R + .03, zm + .02), (.030, .120, .250), .012)
            E.m('chassis', 1).boite((s * .20, R + .115, zm + .02), (.19, .035, .28), .014)
            pot(E, [(s * .24, R - .04, zm + .10), (s * .25, R - .10, zm + .06), (s * .18, R - .11, zm - .14), (s * .06, R - .03, zm - .26)], [.017] * 4, 'chassis', m=18)
        E.m('chassis', 2).tour((0, R + .25, zm - .12), (0, R + .25, zm + 9), [(0, .10), (.01, .125), (.09, .125), (.10, .08)], 32)
        E.m('acier', 1).tour((0, R + .25, zm - .125), (0, R + .25, zm - 9), [(0, .055), (.012, .058), (.020, .048), (.028, .058), (.032, .02), (.034, 0)], 28)
        E.m('chassis', 2).tour((0, R + .34, zm + .07), (0, 9, zm + .07), [(0, .03), (.02, .085), (.075, .085), (.085, .07), (.087, 0)], 32)
        E.m('chassis', 2).cyl((-.17, R - .03, zm - .27), (.17, R - .03, zm - .27), .048, n=22)
        for s in (1, -1):
            E.m('chrome', 1).tube([(s * .08, R - .03, zm - .30), (s * .09, R + .06, zm - .40), (s * .09, R + .16, zm - .44)], .020, 14)
    else:
        q.moteur(E, (0, R + .16, zm + .04), (.32, .30, .36), 4)
        pot(E, [(-.15, R + .16, zm + .06), (-.21, R + .06, zm), (-.20, R + .05, zm - .16), (-.17, R + .16, zm - .26)], [.018] * 4, 'chassis', m=18)
    # réservoir de tôle derrière les sièges, batterie, extincteur
    E.m('peinture2', 2).boite((0, yc - .055, zd - .15), (min(2 * x - .16, .74), .20, .17), .035)
    E.m('chrome', 1).tour((min(x - .16, .26), yc + .042, zd - .15), (min(x - .16, .26), 9, zd - .15), [(0, .030), (.014, .032), (.022, .028), (.024, 0)], 24)
    E.m('feu_rouge', 1).tour((-x + .055, yc - .20, zd + .10), (-x + .055, yc + .10, zd + .10), [(0, .03), (.004, .038), (.24, .038), (.27, .015), (.30, .015), (.302, 0)], 20)
    for s in c['sieges'][:2]:
        q.siege(E, (math.copysign(s0[0], s[0]) if abs(s[0]) > .05 else 0, *s[1:]), min(.42, x - .03), .56, mat='skai', pied=.03, tete=sable)
    if len(c['sieges']) > 2:
        q.siege(E, c['sieges'][2], .40, .34, pied=.03)
    q.volant(E, (s0[0], min(yc + .10, s0[1] + .30), s0[2] + .42), .165, .55, branches=3)
    for dx, r_, pc in ((.075, .042, 'a_vit'), (-.075, .036, 'a_tr')):
        q.cadran(E, (s0[0] + dx, yc - .045, zt - .046), r_, 0, pc)
    E.p('interieur', 'chrome', 0)
    for k in range(3):
        o = V(k * .045 - .02, yc - .06, zt - .042)
        E.tour(o, o + (0, 0, -9), [(0, .009), (.006, .009), (.008, .004), (.024, .005), (.026, 0)], 12)
    garnissage.pedalier(E, s0[0], y0 + .30, True, zp, y0 + .026, s0)
    lz = s0[2] + .28
    E.p('interieur', 'acier', 1).tube([(0, y0 + .03, lz), (0, y0 + .20, lz - .01), (0, y0 + .33, lz - .05)], .007, 10)
    E.m('ebonite', 1).tour((0, y0 + .32, lz - .05), (0, 9, lz - .05), [(0, .008), (.008, .020), (.024, .024), (.040, .018), (.046, 0)], 20)
    E.m('chrome', 1).tube([(-.05, y0 + .03, lz - .16), (-.05, y0 + .07, lz - .10), (-.05, y0 + .15, lz + .06)], .009, 10)
    for sg, cg in ((1, 'g'), (-1, 'd')):
        p = V(sg * .215, yc - .02, zp + .07)
        E.p('caisse', 'chassis', 0).cyl(p - (0, .02, 0), (sg * .25, yc - .10, zp + .01), .010, n=10)
        phare(E, p, .072, 'chrome', 'ph_' + cg)
        r = V(sg * .20, yc - .10, zar + .035)
        E.p('caisse', 'plastique', 1).tour(r + (0, 0, .02), r + (0, 0, -9), [(0, 0), (.003, .034), (.024, .036)], 24)
        E.p('fe_' + cg, 'feu_rouge', 1).tour(r + (0, 0, -.004), r + (0, 0, -9), [(0, .034), (.010, .030), (.018, .016), (.020, 0)], 24)
        E.pivot('fe_' + cg, r)
    if sable:                                                         # rampe de projecteurs
        for k in (-1.5, -.5, .5, 1.5):
            p = V(k * .19, yt + .085, s0[2] + .17)
            E.p('caisse', 'chassis', 0).cyl(p - (0, .10, 0), p, .008, n=8)
            E.m('chassis', 1).tour(p, p + (0, 0, 1), [(-.07, 0), (-.065, .025), (-.02, .060), (.006, .064)], 26)
            E.m('phare', 1).tour(p, p + (0, 0, 1), [(.004, .060), (.012, .035), (.015, 0)], 26)
    return E
