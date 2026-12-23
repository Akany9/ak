# Aéronefs, bateaux, pièces d'artillerie, remorques. Fuselages lissés sur les profils relevés (z depuis le nez, dessus, dessous) ; voilures en plan : corde, flèche, dièdre.
import math

import numpy as np
import equipement as q
import modeles as mo
from tole import Engin, V, douce


def fuselage(E, P, n=36, mat='peinture', carre=2.0, piece='caisse', bout=True, garder=None, x=0.0):
    """P : [(z, y bas, y haut, demi-largeur, exposant)] ; sections superelliptiques lissées."""
    P = np.array([(*p, carre) if len(p) == 4 else p for p in P], float)
    o = P[:, 0].argsort()
    A = P[o]
    zs = []
    for a, b in zip(A[:, 0], A[1:, 0]):
        k = max(1, int(round((b - a) / max(.12, (A[-1, 0] - A[0, 0]) / 70))))
        zs += [a + (b - a) * i / k for i in range(k)]
    zs = np.array(zs + [A[-1, 0]])
    yb, yh, w, e = [douce(A[:, [0, i]], zs) for i in (1, 2, 3, 4)]
    T = np.linspace(0, 2 * math.pi, n, endpoint=False) + math.pi / n
    c, s = np.cos(T), np.sin(T)
    G = np.array([[(ww * np.sign(cc) * abs(cc) ** (2 / ee), (a + b) / 2 + (b - a) / 2 * np.sign(ss) * abs(ss) ** (2 / ee), z) for cc, ss in zip(c, s)] for z, a, b, ww, ee in zip(zs, yb, yh, w, e)])
    G[:, :, 0] += x
    ref = V(x, (yb + yh).mean() / 2, zs.mean())
    cen = lambda i: G[i].mean(0)
    F = []
    mt = []
    N = len(zs)
    for i in range(N - 1):
        for j in range(n):
            if garder and not garder((zs[i] + zs[i + 1]) / 2, T[j] + math.pi / n):
                continue
            F.append((i * n + j, i * n + (j + 1) % n, (i + 1) * n + (j + 1) % n, (i + 1) * n + j))
            mt.append(mat)
    S = G.reshape(-1, 3)
    if F:                                                              # orientation : loin de l'axe
        f = F[len(F) // 2]
        a = S[list(f)]
        if np.dot(np.cross(a[1] - a[0], a[2] - a[0]), a.mean(0) - cen(f[0] // n)) < 0:
            F = [g[::-1] for g in F]
    E.p(piece, mat, 2).poser(S, F, mat=mt)
    if bout:
        for i in (0, N - 1):
            E.poser(G[i], [tuple(range(n))], ref=ref, mat=[mat])
    F0 = lambda z: (*[float(np.interp(z, zs, q)) for q in (yb, yh, w, e)],)
    E.formes = getattr(E, 'formes', []) + [F0]
    if not hasattr(E, 'fus'):
        E.fus = lambda z: (float(np.interp(z, zs, yb)), float(np.interp(z, zs, yh)), float(np.interp(z, zs, w)))
    return G


def aile(E, x0, z0, c0, x1, z1, c1, y0, y1, ep=.05, sym=True, mat='peinture', piece='caisse', vertical=False, saumon=True):
    """Voilure : emplanture (x0, bord d'attaque z0, corde c0) → saumon (x1, z1, c1) ; vertical : dérive (x = hauteur)."""
    prof = [(0, 0), (.03, .6), (.12, .95), (.35, 1), (.7, .55), (1, .03), (.7, -.35), (.35, -.6), (.12, -.55), (.03, -.35)]
    G = []
    for u in np.linspace(0, 1, 9):
        x, z, c, y = x0 + (x1 - x0) * u, z0 + (z1 - z0) * u, c0 + (c1 - c0) * u, y0 + (y1 - y0) * u
        e = ep * c * (1 if u < 1 else .6)
        G.append([((e * b * .8, x, z - c * a) if vertical else (x, y + e * b, z - c * a)) for a, b in prof])
    G = np.array(G)
    E.p(piece, mat, 2)
    n = len(prof)
    F = [(i * n + j, i * n + (j + 1) % n, (i + 1) * n + (j + 1) % n, (i + 1) * n + j) for i in range(4) for j in range(n)] + [tuple(4 * n + j for j in range(n)), tuple(range(n))[::-1]]
    E.poser(G.reshape(-1, 3), F, plein=True, sym=sym and not vertical)
    # charnières des gouvernes : trait en creux figuré par un jonc sombre
    a, b = G[0], G[-1]
    k = lambda g, t: g[4] * (1 - t) + g[5] * t
    E.m('chassis', 0).tube([k(a, .1) + (0, .002, 0) if not vertical else k(a, .1), k(b, .1)], .008, 4, sym=sym and not vertical)
    return G


def train_roue(E, c, x, z, y1, dessus=None, jambes=1, avant=False, fourche=False):
    """Jambe de train, compas, fût ; la roue elle-même est posée par le moteur."""
    R = c['rayon']
    E.p('caisse', 'jante', 1).cyl((x, y1, z + .04), (x, R + .12, z), .05 * R / .33, n=10)
    E.m('chrome', 1).cyl((x, R + .25, z), (x, R, z), .034 * R / .33, n=10)
    E.m('jante', 0).tube([(x, R + .40, z + .06), (x, R + .24, z + .16), (x, R + .08, z + .05)], .016, 5)
    E.cyl((x - .09, R, z), (x + .09, R, z), .03, n=8)


def nacelle(E, x, y, z0, l, r, mat='olive', piece='caisse', paniers=True, sym=True):
    for sx in ((x, -x) if sym else (x,)):
        E.p(piece, 'peinture2', 1).tour((sx, y, z0), (sx, y, z0 - 9), [(0, r * .92), (.05, r), (l * .8, r), (l, r * .4), (l, 0)], 14)
        if paniers:
            E.m('chassis', 1).tour((sx, y, z0 - .005), (sx, y, z0 + 9), [(0, r * .92), (0, 0)], 14)
            for i in range(7):
                a = 2 * math.pi * i / 6
                o = V(sx + (0 if i == 6 else r * .6 * math.cos(a)), y + (0 if i == 6 else r * .6 * math.sin(a)), z0 + .0)
                E.m('acier', 0).tour(o, o + (0, 0, 1), [(0, r * .22), (.012, r * .22), (.012, r * .17), (-.02, 0)], 8)


def verriere(E, P, n=12, montants=(), base=0.0, mat='verre'):
    """Verrière bulle : [(z, y base, hauteur, demi-largeur)], arceaux aux z donnés."""
    P = np.array(P, float)
    G = np.array([[(w * math.cos(a), yb + h * math.sin(a) ** .85, z) for a in np.linspace(0, math.pi, n)] for z, yb, h, w in P])
    ref = V(0, P[:, 1].mean() - .3, P[:, 0].mean())
    E.p('v_pb', mat, 2).nappe(G, ref=ref)
    E.pivot('v_pb', ref)
    o = P[:, 0].argsort()
    for z in montants:
        yb, h, w = (float(np.interp(z, P[o, 0], P[o, i])) for i in (1, 2, 3))
        E.p('caisse', 'peinture', 1).tube([(w * 1.01 * math.cos(a), yb + h * 1.01 * math.sin(a) ** .85, z) for a in np.linspace(0, math.pi, n)], .022, 5)
    E.p('caisse', 'peinture', 1).tube([(w, yb, z) for z, yb, h, w in P], .022, 5, sym=True)


def poste(E, s, place=1, manche=True, mat='bache', tableau=True):
    """Siège éjectable ou de pilote, manche, tableau de bord à cadrans."""
    x, y, z = s
    q.siege(E, s, .46, .78, .22, mat, True, .10)
    if manche:
        E.p('interieur', 'plastique', 0).tube([(x, y - .30, z + .32), (x, y - .02, z + .34), (x, y + .12, z + .30)], .014, 6)
        E.boite((x, y + .14, z + .30), (.035, .10, .045), .01)
    if tableau:
        def dedans(zz):
            a, b, w, e = E.formes[0](zz)
            return all((abs(u) / max(w, 1e-3)) ** e + (abs(v - (a + b) / 2) / max((b - a) / 2, 1e-3)) ** e < .92 for u in (abs(x) + .28,) for v in (y - .05,))
        zt = .78
        while zt > .42 and hasattr(E, 'formes') and abs(x) > .1 and not dedans(z + zt):
            zt -= .04
        z += zt - .78
        E.p('interieur', 'plastique', 1).boite((x, y + .10, z + .78), (.56, .40, .10), .03)
        for i, (a, b, r) in enumerate(((.17, .10, .05), (0, .10, .055), (-.17, .10, .05), (.17, -.03, .045), (0, -.03, .05), (-.17, -.03, .045), (.10, -.13, .032), (-.10, -.13, .032))):
            q.cadran(E, (x + a, y + .14 + b, z + .728), r, .0, {0: 'a_vit', 1: None, 2: 'a_tr', 6: 'a_ess', 7: 'a_temp'}.get(i) if place == 1 else None)


def bord(E, z, y):
    """Demi-largeur du fuselage à la hauteur y."""
    a, b, w, e = E.formes[0](z)
    return w * max(0.0, 1 - min(1, abs(y - (a + b) / 2) / max((b - a) / 2, 1e-3)) ** e) ** (1 / e)


def flancs_plats(E, mot, x, y, z, h, mat='marquage', piece='caisse'):
    if hasattr(E, 'formes'):
        x = max([x] + [bord(E, z + d * h * len(mot) * .35, y + k * h * .5) + .004 for d in (-1, 0, 1) for k in (-1, 0, 1)])
    mo.flancs_plats(E, mot, x, y, z, h, mat, piece)


def etoile(E, x, y, z, r, n=(1, 0, 0), sorte='rouge', piece='caisse', sym=True):
    """Cocarde simple : disque et étoile, ou anneaux."""
    if hasattr(E, 'formes'):
        x = max([x] + [bord(E, z + d * r, y + k * r) + .004 for d in (-1, 0, 1) for k in (-1, 0, 1)])
    for sg in (1, -1) if sym else (1,):
        nn = V(*n) * (sg, 1, 1)
        nn = nn / np.linalg.norm(nn)
        u = np.cross((0, 1, 0) if abs(nn[1]) < .9 else (0, 0, 1), nn)
        u /= np.linalg.norm(u)
        v = np.cross(nn, u)
        c = V(sg * x, y, z)
        def disque(k, m, e):
            P = [c + nn * e + (u * math.cos(a) + v * math.sin(a)) * k for a in np.linspace(0, 2 * math.pi, 20, endpoint=False)]
            E.p(piece, m, 1).poser(P + [c + nn * e], [(i, (i + 1) % 20, 20) for i in range(20)], ref=c - nn)
        if sorte == 'rouge':
            P = []
            for i in range(10):
                a = math.pi / 2 + math.pi * i / 5
                k = r if i % 2 == 0 else r * .40
                P.append(c + nn * .010 + (u * math.cos(a) + v * math.sin(a)) * k)
            E.p(piece, 'feu_rouge', 1).poser(P + [c + nn * .010], [(i, (i + 1) % 10, 10) for i in range(10)], ref=c - nn)
        else:
            disque(r, 'marquage', .008)
            disque(r * .66, 'feu_orange' if sorte == 'orange' else 'chassis', .011)
            disque(r * .33, 'marquage', .014)


def helico(c):
    E = Engin(c['id'])
    i = c['id']
    L, l, h = c['dim']
    R = c['rayon']
    m = sum(c['essieux']) / 2
    av = m + c['avant']
    N, w = m, c['voie'] / 2
    Z = lambda d: av - d
    mo.roues(E, c, 'lisse', 'tole', R * .55, False, .5)
    S = c['sieges']
    if i == 'alouette_3':
        nez = Z(0)
        fuselage(E, [(nez - 2.55, .62, 2.05, .74, 2.8), (nez - 3.3, .82, 2.0, .62, 2.6), (nez - 4.0, 1.10, 1.92, .42, 2.4)], carre=2.8)
        fuselage(E, [(nez - .02, .66, .72, .20), (nez - .35, .50, .90, .58), (nez - 1.0, .46, .96, .78), (nez - 2.6, .50, 1.05, .80)], carre=3.0)
        G = [(nez - .06, .70, .10, .22), (nez - .30, .78, .55, .56), (nez - .75, .90, .95, .74), (nez - 1.35, .98, 1.12, .79), (nez - 2.0, 1.0, 1.14, .79), (nez - 2.6, 1.02, 1.05, .76)]
        verriere(E, G, 13, (nez - .75, nez - 1.42, nez - 2.05, nez - 2.58))
        E.p('caisse', 'peinture', 1).tube([(0, .74, nez - .06), (0, 1.33, nez - .30), (0, 1.86, nez - .75), (0, 2.11, nez - 1.35), (0, 2.15, nez - 2.0)], .02, 5)
        # poutre de queue en tôle, bloc turbine à découvert
        E.m('peinture', 2).tour((0, 1.52, nez - 3.7), (0, 1.86, nez - 8.0), [(0, .40), (1.2, .27), (4.35, .13)], 14)
        E.m('fonte', 1).tour((0, 2.10, nez - 2.35), (0, 2.10, -99), [(0, .0), (.02, .20), (.55, .26), (1.0, .22), (1.45, .17), (1.5, .14)], 14)
        E.m('acier', 1).tour((0, 2.10, nez - 3.85), (0, 2.10, -99), [(0, .17), (.35, .17), (.34, .14), (.0, .1)], 14)
        E.cyl((.0, 1.95, nez - 2.25), (0, 2.65, nez - 2.25), .12, .07, 10)
        zr = nez - 2.25
        q.helice(E, 'rotor', (0, 2.92, zr), (0, 1, 0), 3, 5.51, .35, .10, .10, .16)
        E.p('caisse', 'acier', 1).cyl((0, 2.55, zr), (0, 2.85, zr), .06, n=10)
        q.helice(E, 'anticouple', (.22, 1.95, nez - 8.05), (1, 0, 0), 3, .95, .16, .2, .12, .06)
        aile(E, .05, nez - 7.1, .40, .75, nez - 7.15, .36, 1.75, 1.75, .09)
        for sg in (1, -1):
            E.p('caisse', 'peinture', 1).plaque([(nez - 6.95, 1.35), (nez - 7.35, 1.35), (nez - 7.50, 2.25), (nez - 7.15, 2.25)], .03, 0, sg * .78, .008)
            E.m('jante', 1).tube([(sg * .55, .75, c['z'][1] + .5), (sg * w, R + .05, c['z'][1])], .03, 7)
            E.tube([(sg * .45, 1.25, c['z'][1] + .1), (sg * w, R + .05, c['z'][1])], .035, 7)
        train_roue(E, c, 0, c['z'][0], .7)
        E.p('caisse', 'acier', 1).tube([(0, 1.70, nez - 7.9), (.0, 1.05, nez - 8.0), (0, .98, nez - 8.3)], .015, 5)
        for s in S:
            q.siege(E, s, .42, .5, pied=.12)
        E.p('interieur', 'plastique', 1).boite((0, S[0][1] + .05, S[0][2] + .78), (.55, .42, .14), .03)
        for a, nn in ((.17, 'a_vit'), (0, 'a_tr'), (-.17, 'a_ess')):
            q.cadran(E, (a, S[0][1] + .14, S[0][2] + .708), .055, 0, nn)
        E.p('interieur', 'plastique', 0).tube([(S[0][0], S[0][1] - .3, S[0][2] + .34), (S[0][0], S[0][1] + .14, S[0][2] + .3)], .014, 6)
        # canon de 20 mm latéral
        q.canon(E, (.95, 1.05, nez - 1.9), 1.6, .028, .018, manchon=(.0, .3, .04))
        E.p('canon', 'chassis', 1).boite((.95, 1.03, nez - 2.15), (.14, .18, .7), .02)
        E.pivot('canon', (.9, 1.05, nez - 2.0), (1, 0, 0))
        E.p('tourelle', 'chassis', 1).cyl((.9, .55, nez - 2.0), (.9, 1.0, nez - 2.0), .05, n=8)
        E.pivot('tourelle', (.9, .8, nez - 2.0), (0, 1, 0))
        etoile(E, .64, 1.45, nez - 3.15, .17, sorte='orange')
    elif i == 'sa330_puma':
        nez = Z(0)
        fuselage(E, [(nez, 1.25, 1.55, .12, 2), (nez - .25, .85, 1.95, .55, 2.3), (nez - .9, .62, 2.40, .85, 2.7), (nez - 1.9, .55, 3.05, .90, 3.6), (nez - 2.5, .55, 3.10, .90, 3.8), (nez - 7.2, .55, 3.10, .90, 3.8), (nez - 8.4, .95, 3.10, .80, 3.0), (nez - 9.6, 1.75, 3.12, .50, 2.4), (nez - 13.0, 2.25, 3.10, .24, 2.2), (nez - 13.6, 2.35, 3.10, .16, 2.2)], 24)
        fuselage(E, [(nez - 2.3, 3.0, 3.35, .30, 2.4), (nez - 2.9, 3.0, 3.72, .66, 2.8), (nez - 4.2, 3.0, 3.95, .70, 3), (nez - 5.6, 3.0, 4.10, .60, 2.6), (nez - 7.6, 3.0, 3.70, .45, 2.4), (nez - 8.8, 3.0, 3.15, .25, 2.2)], 16)
        for sg in (1, -1):
            E.p('caisse', 'chassis', 1).tour((sg * .34, 3.45, nez - 2.55), (sg * .34, 3.45, nez + 9), [(-.4, .2), (.05, .26), (.08, .22), (-.1, .16), (-.12, 0)], 16)
            E.m('acier', 1).cyl((sg * .45, 3.62, nez - 5.2), (sg * .85, 3.70, nez - 5.45), .22, .24, 14)
        vitres_nez(E, [((.50, 2.18, nez - .62), (.34, .44)), ((-.50, 2.18, nez - .62), (.34, .44))], (0, .75, 1))
        baies(E, .905, [(nez - 1.62, 2.10, .30, .32)], (nez, 0))
        baies(E, .905, [(nez - 3.2 - 1.02 * k, 2.08, .30, .22) for k in range(4)], (nez, 0))
        porte_glissante(E, .915, nez - 3.55, nez - 5.0, .72, 2.55)
        for sg in (1, -1):
            fus_z = c['z'][1]
            fuselage(E, [(fus_z + 1.0, .75, .95, .05), (fus_z + .6, .55, 1.15, .2), (fus_z, .48, 1.25, .28), (fus_z - 1.0, .62, 1.12, .2), (fus_z - 1.6, .8, .95, .04)], 20, x=sg * 1.05)
        # nacelles de train : décalées de part et d'autre
        zr = nez - 5.05
        E.p('caisse', 'acier', 1).cyl((0, 4.0, zr), (0, 4.45, zr), .14, .10, 12)
        q.helice(E, 'rotor', (0, 4.50, zr), (0, 1, 0), 4, 7.5, .54, .10, .10, .24)
        q.helice(E, 'anticouple', (-.42, 3.95, nez - 14.55), (1, 0, 0), 5, 1.52, .19, .2, .12, .10)
        aile(E, 2.6, nez - 12.9, 1.35, 4.05, nez - 14.35, .62, 0, 0, .14, vertical=True)
        aile(E, .1, nez - 13.5, .75, 2.1, nez - 13.6, .62, 2.45, 2.40, .10, sym=True)
        train_roue(E, c, 0, c['z'][0], .7)
        for sg in (1, -1):
            E.p('caisse', 'peinture', 1).tube([(sg * .85, .95, c['z'][1]), (sg * w, .90, c['z'][1]), (sg * w, R + .05, c['z'][1])], .06, 8)
        places(E, S, 2)
        etoile(E, .50, 2.42, nez - 9.6, .28, sorte='orange')
        flancs_plats(E, '137', .32, 2.72, nez - 11.6, .30, 'marquage')
    elif i == 'mi8_hip':
        nez = Z(0)
        fuselage(E, [(nez, 1.35, 1.75, .15, 2), (nez - .35, .85, 2.35, .75, 2.2), (nez - 1.1, .55, 2.85, 1.10, 2.4), (nez - 2.2, .48, 3.05, 1.25, 2.6), (nez - 8.2, .48, 3.05, 1.25, 2.6), (nez - 9.6, .85, 3.05, 1.0, 2.4), (nez - 11.0, 1.95, 3.05, .55, 2.1), (nez - 16.0, 2.55, 3.10, .26, 2), (nez - 17.0, 2.7, 3.2, .18, 2)], 26)
        fuselage(E, [(nez - 2.4, 2.9, 3.55, .55, 2.5), (nez - 3.2, 2.9, 3.85, .80, 2.8), (nez - 5.5, 2.9, 3.95, .75, 2.8), (nez - 7.8, 2.9, 3.6, .5, 2.4), (nez - 9.2, 2.9, 3.1, .25, 2.2)], 16)
        for sg in (1, -1):
            E.p('caisse', 'chassis', 1).tour((sg * .36, 3.40, nez - 2.35), (sg * .36, 3.40, nez + 9), [(-.4, .2), (.03, .30), (.06, .27), (-.05, .2), (-.02, .06), (.1, 0)], 16)
            E.m('acier', 1).cyl((sg * .55, 3.42, nez - 4.9), (sg * 1.0, 3.45, nez - 5.0), .20, .22, 14)
            fz = c['z'][1]
            E.p('caisse', 'peinture', 2).tour((sg * 1.42, 1.15, fz + 2.6), (sg * 1.42, 1.15, -99), [(0, .05), (.15, .25), (.4, .33), (2.4, .33), (2.8, .2), (2.9, 0)], 14)
        vitres_nez(E, [((.42, 2.25, nez - .42), (.36, .34)), ((-.42, 2.25, nez - .42), (.36, .34)), ((.50, 1.30, nez - .16), (.30, .30)), ((-.50, 1.30, nez - .16), (.30, .30))], (0, .45, 1))
        baies(E, 1.23, [(nez - 1.55, 2.05, .40, .40)], (nez, 0))
        hublots(E, 1.255, [nez - 3.2 - 1.05 * k for k in range(5)], 2.05, .20)
        porte_glissante(E, 1.262, nez - 2.35, nez - 3.15 + .0, .75, 2.45, un=True)
        zr = nez - 4.75
        E.p('caisse', 'acier', 1).cyl((0, 3.9, zr), (0, 4.45, zr), .20, .14, 12)
        q.helice(E, 'rotor', (0, 4.52, zr), (0, 1, 0), 5, 10.6, .52, .10, .10, .32)
        q.helice(E, 'anticouple', (.42, 4.35, nez - 17.2), (1, 0, 0), 3, 1.95, .26, .2, .12, .12)
        aile(E, 2.9, nez - 15.6, 1.5, 4.5, nez - 16.9, .7, 0, 0, .14, vertical=True)
        aile(E, .1, nez - 14.8, .70, 1.45, nez - 14.85, .62, 2.85, 2.85, .10)
        train_roue(E, c, 0, c['z'][0], .7)
        for sg in (1, -1):
            E.p('caisse', 'jante', 1).tube([(sg * 1.2, .95, c['z'][1] + .3), (sg * w, R + .05, c['z'][1])], .055, 8)
            E.tube([(sg * 1.25, 1.75, c['z'][1] - .05), (sg * w, R + .05, c['z'][1])], .06, 8)
        places(E, S, 2)
        etoile(E, .50, 2.55, nez - 10.9, .33)
        flancs_plats(E, '45', 1.0, 2.4, nez - 9.3, .42, 'feu_orange')
    else:                                                               # Mi-24
        nez = Z(0)
        fuselage(E, [(nez, 1.45, 1.75, .12, 2), (nez - .4, 1.05, 1.95, .48, 2.4), (nez - 1.5, .85, 2.10, .62, 3), (nez - 3.0, .80, 2.35, .74, 3), (nez - 4.0, .80, 2.95, .85, 3.4), (nez - 7.4, .80, 2.98, .85, 3.4), (nez - 8.6, 1.05, 2.98, .72, 2.8), (nez - 10.2, 1.75, 2.98, .48, 2.4), (nez - 14.2, 2.35, 2.98, .22, 2.1), (nez - 15.6, 2.5, 3.05, .14, 2)], 24)
        fuselage(E, [(nez - 2.9, 2.75, 3.15, .45, 2.5), (nez - 3.4, 2.75, 3.60, .72, 2.8), (nez - 6.0, 2.75, 3.75, .70, 2.8), (nez - 8.6, 2.75, 3.45, .42, 2.4), (nez - 10.4, 2.75, 2.98, .2, 2.2)], 16)
        # deux verrières en tandem
        def bulle(z0, y0, hh, ww, lg):
            P = [(z0 + .02, y0, .05, ww * .35), (z0 - lg * .18, y0 + .02, hh * .62, ww * .8), (z0 - lg * .42, y0 + .05, hh * .96, ww), (z0 - lg * .72, y0 + .08, hh, ww), (z0 - lg, y0 + .10, hh * .72, ww * .85)]
            verriere(E, P, 12, (z0 - lg * .42, z0 - lg * .72))
        bulle(nez - .55, 1.88, .62, .52, 1.45)
        bulle(nez - 1.95, 2.12, .82, .56, 1.55)
        for sg in (1, -1):
            E.p('caisse', 'chassis', 1).tour((sg * .38, 3.32, nez - 2.85), (sg * .38, 3.32, nez + 9), [(-.4, .2), (.03, .28), (.06, .25), (-.05, .2), (-.02, .07), (.1, 0)], 16)
            E.m('acier', 1).cyl((sg * .5, 3.32, nez - 5.3), (sg * .98, 3.36, nez - 5.4), .19, .21, 14)
        baies(E, .86, [(nez - 4.35 - .72 * k, 2.35, .24, .19) for k in range(4)], (nez, 0))
        porte_glissante(E, .865, nez - 4.05, nez - 5.55, .95, 2.75, un=False)
        # moignons, paniers, missiles
        aile(E, .7, nez - 5.7, 1.45, 3.25, nez - 6.05, .95, 2.30, 1.55, .12)
        for x, y in ((1.75, 1.45), (2.45, 1.18)):
            nacelle(E, x, y, nez - 5.4, 1.75, .21)
            for sg in (1, -1):
                E.p('caisse', 'peinture', 1).boite((sg * x, y + .28, nez - 6.1), (.07, .22, .9), .015)
        for sg in (1, -1):
            E.p('caisse', 'peinture', 1).boite((sg * 3.25, 1.35, nez - 6.35), (.05, .55, .75), .015)
            for k in (-.12, .12):
                E.m('chassis', 1).tour((sg * 3.25 + k, 1.12, nez - 5.6), (sg * 3.25 + k, 1.12, -99), [(0, .055), (1.6, .055), (1.6, 0)], 10)
        # tourelle de menton
        zt = nez - .95
        E.p('tourelle', 'peinture', 2).tour((0, .92, zt), (0, -9, zt), [(0, .30), (.14, .30), (.30, .18), (.32, 0)], 16)
        E.pivot('tourelle', (0, .9, zt), (0, 1, 0))
        for k in range(4):
            a = math.pi / 4 + math.pi / 2 * k
            E.p('canon', 'acier', 1).cyl((.035 * math.cos(a), .72 + .035 * math.sin(a), zt + .2), (.035 * math.cos(a), .72 + .035 * math.sin(a), zt + 1.05), .012, n=6)
        E.m('chassis', 1).cyl((0, .72, zt), (0, .72, zt + .35), .085, .07, 12)
        E.pivot('canon', (0, .72, zt), (1, 0, 0))
        E.p('caisse', 'chassis', 1).tour((.42, 1.0, nez - 1.4), (.42, -9, nez - 1.4), [(-.05, .16), (.16, .16), (.24, .1), (.25, 0)], 14)
        E.m('acier', 1).cyl((-.30, 1.75, nez - .2), (-.30, 1.77, nez + .95), .02, .012, 6)
        zr = nez - 5.75
        E.p('caisse', 'acier', 1).cyl((0, 3.7, zr), (0, 4.02, zr), .20, .14, 12)
        q.helice(E, 'rotor', (0, 4.08, zr), (0, 1, 0), 5, 8.6, .58, .10, .10, .32)
        q.helice(E, 'anticouple', (.40, 4.05, nez - 16.6), (1, 0, 0), 3, 1.95, .27, .2, .12, .12)
        aile(E, 2.7, nez - 14.6, 1.7, 4.25, nez - 16.3, .8, 0, 0, .14, vertical=True)
        aile(E, .1, nez - 14.6, .95, 1.75, nez - 15.0, .62, 2.55, 2.55, .10)
        train_roue(E, c, 0, c['z'][0], .95)
        for sg in (1, -1):
            E.p('caisse', 'jante', 1).tube([(sg * .8, 1.35, c['z'][1] + .1), (sg * w, R + .3, c['z'][1]), (sg * w, R + .03, c['z'][1])], .06, 8)
        for s in S[:1]:
            poste(E, (0, 1.72, nez - 2.85))
        poste(E, (0, 1.40, nez - 1.55), 0, tableau=False)
        etoile(E, .62, 2.35, nez - 9.0, .33)
        flancs_plats(E, '32', .78, 2.45, nez - 7.85, .42, 'feu_orange')
    for sg, cg, m in ((1, 'g', 'feu_rouge'), (-1, 'd', 'feu_orange')):
        p = V(sg * (E.fus(0)[2] + .02 if hasattr(E, 'fus') else .8), 1.6 if i != 'alouette_3' else 1.0, 0)
        E.p('fe_' + cg, m, 1).boite((sg * w * .9, 1.2, c['z'][1] + .4), (.05, .05, .08), .015)
        E.pivot('fe_' + cg, p)
    p = V(0, E_bas(E, c['z'][0] + .6), c['z'][0] + .6)
    E.p('ph_g', 'phare', 1).tour(p, p + (0, -.6, 1), [(-.02, .10), (.04, .09), (.07, .04), (.075, 0)], 12)
    E.pivot('ph_g', p)
    return E


def E_bas(E, z):
    return max(.45, E.fus(z)[0])


def vitres_nez(E, L, n):
    """Pare-brise : panneaux de verre moulés sur le nez (projection sur le fuselage), encadrés."""
    f = E.formes[0]
    def pose(o, d):
        def dedans(p):
            a, b, w, e = f(p[2])
            return (abs(p[0]) / max(w, 1e-3)) ** e + (abs(p[1] - (a + b) / 2) / max((b - a) / 2, 1e-3)) ** e < 1
        t = 2.5
        while t > -2.5 and not dedans(o + d * t):
            t -= .02
        return o + d * (t + .01)
    for (x, y, z), (a, b) in L:
        nn = V(x * 1.1, n[1], n[2])
        nn /= np.linalg.norm(nn)
        u = np.cross((0, 1, 0), nn)
        u /= np.linalg.norm(u)
        v = np.cross(nn, u)
        c = V(x, y, z)
        r = lambda p: math.copysign(abs(p) ** 1.0, p)
        G = np.array([[pose(c + u * a * r(p) * (1 - .10 * q ** 4) + v * b * r(q) * (1 - .10 * p ** 4), nn) for q in np.linspace(-1, 1, 5)] for p in np.linspace(-1, 1, 6)])
        ref = G.mean((0, 1)) - nn
        E.p('caisse', 'interieur', 1).nappe(G + nn * .004, ref=ref)
        E.p('v_pb', 'verre', 2).nappe(G + nn * .014, ref=ref)
        E.pivot('v_pb', G.mean((0, 1)))
        E.p('caisse', 'peinture', 1).tube(np.concatenate([G[:, 0], G[-1, 1:], G[-2::-1, -1], G[0, -2:0:-1]]) + nn * .012, .020, 5, ferme=True)


def baies(E, x, L, _):
    for z, y, a, b in L:
        for sg, cg in ((1, 'g'), (-1, 'd')):
            P = [(1, .7), (.7, 1), (-.7, 1), (-1, .7), (-1, -.7), (-.7, -1), (.7, -1), (1, -.7)]
            c = V(sg * (x + .008), y, z)
            E.p('v_' + cg, 'verre', 1).poser([c + (0, b * s, a * p) for p, s in P], [tuple(range(8))], ref=c - (sg, 0, 0))
            E.pivot('v_' + cg, c)
            E.p('caisse', 'plastique', 1).tube([c + (0, b * s, a * p) for p, s in P], .014, 4, ferme=True)
            E.m('interieur', 1).poser([c + (-sg * .005, b * s, a * p) for p, s in P], [tuple(range(8))], ref=c - (sg, 0, 0))


def hublots(E, x, Zs, y, r):
    for z in Zs:
        for sg, cg in ((1, 'g'), (-1, 'd')):
            c = V(sg * x, y, z)
            E.p('v_' + cg, 'verre', 1).tour(c, c + (sg, 0, 0), [(.006, r), (.015, 0)], 14)
            E.pivot('v_' + cg, c)
            E.p('caisse', 'plastique', 1).tour(c, c + (sg, 0, 0), [(-.01, r * 1.12), (.016, r * 1.1), (.012, r * .97)], 14)
            E.m('interieur', 1).tour(c, c + (sg, 0, 0), [(.002, r), (.002, 0)], 14)


def porte_glissante(E, x, z0, z1, y0, y1, un=False):
    for sg in ((1,) if un else (1, -1)):
        P = [(z0, y0), (z0, y1), (z1, y1), (z1, y0)]
        E.p('caisse', 'chassis', 1).tube([(sg * (x + .004), y, z) for z, y in P], .010, 4, ferme=True)
        E.m('acier', 0).tube([(sg * (x + .02), y1 + .05, z0 + .1), (sg * (x + .02), y1 + .05, z1 - abs(z0 - z1) * .9)], .012, 5)
        E.m('chrome', 0).boite((sg * (x + .02), (y0 + y1) / 2, z0 - .12), (.02, .03, .14), .005)


def places(E, S, pilotes=2):
    for k, s in enumerate(S[:pilotes]):
        poste(E, s, 1 if k == 0 else 0)
    for s in S[pilotes:]:
        q.siege(E, s, .40, .45, mat='bache', pied=.25)


def avion(c):
    E = Engin(c['id'])
    i = c['id']
    L, env, h = c['dim']
    R = c['rayon']
    m = sum(c['essieux']) / 2
    av = m + c['avant']
    w = c['voie'] / 2
    Z = lambda d: av - d
    s = c['sieges'][0]
    mo.roues(E, c, 'lisse', 'tole', R * .5, False, .52)
    e2 = env / 2
    def tuyere(z, y, r):
        E.p('caisse', 'acier', 1).tour((0, y, z + .02), (0, y, z - 9), [(-.5, r * 1.02), (0, r), (.12, r * .9), (.10, r * .8), (-.6, r * .7), (-.6, 0)], 20)
    def cockpit(z0, y0, lg, hh, ww, mont=(.35,)):
        P = [(z0, y0, .03, ww * .25), (z0 - lg * .18, y0 + .02, hh * .55, ww * .8), (z0 - lg * .38, y0 + .05, hh * .92, ww), (z0 - lg * .62, y0 + .08, hh, ww), (z0 - lg * .82, y0 + .10, hh * .92, ww * .95), (z0 - lg, y0 + .12, hh * .7, ww * .8)]
        verriere(E, P, 13, [z0 - lg * k for k in mont])
        poste(E, (0, y0 - .28, z0 - lg * .72))
        E.p('interieur', 'interieur', 1).boite((0, y0 - .55, z0 - lg * .55), (ww * 1.8, .04, lg), 0)
    def entree(z, y, r):
        E.p('caisse', 'acier', 1).tour((0, y, z), (0, y, z - 9), [(.02, r * 1.0), (0, r * .97), (.06, r * .90), (.9, r * .86), (.9, 0)], 24)
    if i == 'mig21_bis':
        fuselage(E, [(Z(.55), 1.38, 2.32, .47), (Z(2.0), 1.18, 2.42, .60), (Z(4.0), 1.12, 2.52, .64), (Z(5.6), 1.10, 2.95, .66, 2.2), (Z(8.5), 1.10, 2.85, .66, 2.2), (Z(11.0), 1.12, 2.72, .66), (Z(13.2), 1.25, 2.50, .60)], 24, bout=False)
        entree(Z(.55), 1.85, .47)
        E.p('caisse', 'chassis', 1).tour((0, 1.85, Z(-.35)), (0, 1.85, -99), [(0, 0), (.9, .24), (1.6, .30)], 18)
        E.m('acier', 1).cyl((0, 2.45, Z(1.8)), (0, 2.42, Z(-1.2)), .025, .012, 6)
        cockpit(Z(2.75), 2.38, 1.95, .62, .42, (.32,))
        aile(E, .55, Z(5.5), 5.4, e2, Z(10.4), .30, 1.85, 1.75, .045)
        aile(E, .5, Z(11.3), 1.8, 1.86, Z(12.9), .75, 1.75, 1.75, .045)
        aile(E, 2.45, Z(9.7), 3.9, 4.0, Z(12.9), 1.35, 0, 0, .05, vertical=True)
        aile(E, 1.25, Z(9.7), 2.4, .80, Z(10.8), 1.4, 0, 0, .05, vertical=True)
        tuyere(Z(13.2), 1.88, .48)
        for sg in (1, -1):
            E.p('caisse', 'marquage', 1).tour((sg * 2.3, 1.45, Z(6.6)), (sg * 2.3, 1.45, -99), [(0, 0), (.12, .06), (2.6, .065), (2.6, 0)], 10)
        etoile(E, .67, 2.0, Z(12.0), .32)
        flancs_plats(E, 'C340' if False else '64', .655, 2.05, Z(3.8), .5, 'feu_rouge')
        yn, ym = 1.25, 1.75
    elif i in ('mig23_mf', 'su22'):
        su = i == 'su22'
        if su:
            fuselage(E, [(Z(1.2), 1.72, 2.62, .46), (Z(3.0), 1.52, 2.80, .64), (Z(5.0), 1.45, 2.90, .74), (Z(7.0), 1.42, 3.20, .78, 2.2), (Z(12.0), 1.42, 3.10, .78, 2.2), (Z(17.2), 1.62, 2.92, .62)], 24, bout=False)
            entree(Z(1.2), 2.17, .46)
            E.p('caisse', 'chassis', 1).tour((0, 2.17, Z(.35)), (0, 2.17, -99), [(0, 0), (.8, .22), (1.6, .28)], 18)
            E.m('acier', 1).cyl((.12, 2.70, Z(1.8)), (.12, 2.68, Z(-.0)), .025, .012, 6)
            cockpit(Z(4.3), 2.72, 2.15, .66, .45, (.32,))
            y0 = 2.0
            aile(E, .7, Z(6.6), 5.6, 3.4, Z(9.4), 3.0, y0, y0, .055)
            aile(E, 3.35, Z(9.6), 2.6, e2, Z(10.9), 1.1, y0, y0 - .1, .055)
            aile(E, .6, Z(14.8), 1.9, 2.3, Z(16.6), 1.0, 1.95, 1.95, .05)
            aile(E, 2.9, Z(12.9), 4.4, 5.0, Z(16.8), 1.6, 0, 0, .05, vertical=True)
            tuyere(Z(17.2), 2.27, .52)
            nacelle(E, 2.1, 1.45, Z(7.4), 2.8, .24)
            etoile(E, .77, 2.45, Z(15.2), .34)
            flancs_plats(E, '07', .77, 2.55, Z(6.2), .5, 'feu_orange')
        else:
            fuselage(E, [(Z(0), 1.88, 1.92, .02), (Z(1.2), 1.62, 2.24, .30), (Z(3.0), 1.42, 2.62, .52), (Z(5.2), 1.38, 2.95, .60), (Z(6.4), 1.38, 3.05, .66, 2.4), (Z(11.0), 1.35, 3.00, .74, 2.6), (Z(15.4), 1.52, 2.72, .60)], 24, bout=False)
            for sg in (1, -1):
                E.p('caisse', 'peinture', 2).poser(np.concatenate([[(sg * x, y, z) for x, y in ((.60, 1.55), (1.12, 1.55), (1.12, 2.62), (.60, 2.62))] for z in (Z(5.1), Z(8.2), Z(11.0))]) - [(0, 0, 0)] * 8 + [(0, 0, 0)] * 4 if False else [(sg * x, y, z) for z, k in ((Z(5.1), 1), (Z(8.2), 1), (Z(11.0), .72)) for x, y in ((.58, 1.55), (1.12 * k, 1.60), (1.12 * k, 2.58), (.58, 2.62))], [(a + b, a + (b + 1) % 4, a + 4 + (b + 1) % 4, a + 4 + b) for a in (0, 4) for b in range(4)], ref=(sg * .85, 2.1, Z(8)))
                E.m('chassis', 1).boite((sg * .86, 2.09, Z(5.16)), (.44, .92, .02), 0)
            cockpit(Z(3.35), 2.52, 2.05, .60, .42, (.34,))
            y0 = 2.55
            aile(E, .7, Z(6.6), 4.6, 2.0, Z(8.2), 2.6, y0, y0 - .05, .055)
            aile(E, 1.95, Z(8.3), 2.3, e2, Z(10.2), .95, y0 - .05, y0 - .25, .06)
            aile(E, .6, Z(12.8), 2.4, 2.87, Z(15.6), .9, 2.05, 2.0, .05)
            aile(E, 2.9, Z(10.4), 5.0, 4.8, Z(14.8), 1.6, 0, 0, .05, vertical=True)
            aile(E, 1.45, Z(12.4), 2.4, .85, Z(13.6), 1.2, 0, 0, .05, vertical=True)
            tuyere(Z(15.4), 2.12, .52)
            etoile(E, .72, 2.35, Z(13.4), .34)
            flancs_plats(E, '21', .64, 2.35, Z(4.6), .45, 'feu_orange')
        yn, ym = 1.5, 1.8
    elif i in ('mirage_f1', 'cheetah'):
        ch = i == 'cheetah'
        fuselage(E, [(Z(0), 1.72, 1.76, .02), (Z(1.4), 1.48, 2.10, .30), (Z(3.0), 1.32, 2.42, .48), (Z(5.0), 1.25, 2.75, .56), (Z(6.2), 1.22, 2.82, .62, 2.3), (Z(9.0), 1.22, 2.78, .70, 2.4), (Z(12.0), 1.28, 2.62, .66), (Z(14.6), 1.42, 2.45, .54)], 24, bout=False)
        for sg in (1, -1):                                             # entrées d'air en demi-lune
            G = [[(sg * (.44 * k0 + .46 * k * math.cos(a)), 1.98 + .56 * k * math.sin(a), z) for a in np.linspace(-math.pi / 2, math.pi / 2, 9)] for z, k, k0 in ((Z(4.75), .92, 1), (Z(5.0), .98, 1), (Z(6.5), 1, 1.05), (Z(8.5), .92, 1.05), (Z(10.5), .5, 1.1))]
            E.p('caisse', 'peinture', 2).nappe(G, ref=(0, 1.98, Z(7)))
            E.m('chassis', 1).poser(G[0], [tuple(range(9))], ref=(0, 1.98, Z(7)))
            E.m('acier', 1).tour((sg * .50, 1.98, Z(4.95)), (sg * .50, 1.98, Z(4.0)), [(0, .30), (.55, 0)], 12)
        cockpit(Z(3.05), 2.36, 2.0, .60, .42, (.34,))
        if ch:
            aile(E, .6, Z(5.7), 7.2, e2, Z(12.4), .45, 1.55, 1.42, .045)
            aile(E, .85, Z(5.0), 1.15, 1.75, Z(5.9), .40, 2.25, 2.28, .05)
            aile(E, 2.5, Z(9.8), 4.2, 4.4, Z(13.6), 1.0, 0, 0, .05, vertical=True)
        else:
            aile(E, .6, Z(6.4), 3.5, e2, Z(10.2), 1.05, 2.45, 2.20, .055)
            aile(E, .5, Z(12.2), 1.9, 2.25, Z(14.0), .8, 1.70, 1.70, .05)
            aile(E, 2.5, Z(10.6), 3.8, 4.4, Z(13.6), 1.2, 0, 0, .05, vertical=True)
            for sg in (1, -1):
                E.p('caisse', 'peinture', 1).plaque([(Z(12.0), 1.40), (Z(13.8), 1.45), (Z(13.6), .95), (Z(12.7), .95)], .04, 0, sg * .42, .01)
        tuyere(Z(14.6), 1.94, .47)
        nacelle(E, 2.2, 1.12 if ch else 1.65, Z(8.2), 2.4, .22)
        etoile(E, .72, 2.2, Z(11.2), .30, sorte='orange')
        flancs_plats(E, '842' if ch else '216', .60, 2.05, Z(13.4), .32, 'marquage')
        yn, ym = 1.35, 1.5
    elif i in ('impala_mk2', 'fiat_g91'):
        g = i == 'fiat_g91'
        k = L / 10.67
        if g:
            fuselage(E, [(Z(.35), 1.15, 1.85, .30), (Z(1.4), .92, 2.05, .46), (Z(3.0), .85, 2.35, .54), (Z(5.0), .85, 2.45, .56), (Z(7.5), .92, 2.30, .54), (Z(9.8), 1.15, 1.95, .38)], 22, bout=False)
            fuselage(E, [(Z(0), 1.72, 1.80, .06), (Z(.5), 1.60, 1.98, .22), (Z(1.6), 1.6, 2.15, .34)], 28)
            entree(Z(.38), 1.42, .33)
            cockpit(Z(2.0), 2.10, 1.75, .58, .38, (.38,))
            aile(E, .5, Z(3.6), 2.35, e2, Z(6.1), 1.15, 1.15, 1.35, .07)
            aile(E, .35, Z(8.0), 1.2, 1.65, Z(8.9), .6, 2.0, 2.0, .06)
            aile(E, 2.1, Z(6.9), 2.5, 3.95, Z(8.9), .9, 0, 0, .06, vertical=True)
            tuyere(Z(9.8), 1.55, .34)
            nacelle(E, 2.0, .85, Z(3.9), 1.5, .17)
            etoile(E, .55, 1.75, Z(7.0), .27, sorte='orange')
            flancs_plats(E, '5404', .53, 1.75, Z(8.3), .24, 'marquage')
        else:
            fuselage(E, [(Z(0), 1.38, 1.44, .05), (Z(.8), 1.08, 1.75, .36), (Z(2.4), .90, 2.02, .50), (Z(4.6), .85, 2.32, .54), (Z(6.5), .90, 2.25, .53), (Z(8.6), 1.15, 2.05, .38), (Z(9.8), 1.35, 1.92, .28)], 22, bout=False)
            for sg in (1, -1):
                E.p('caisse', 'chassis', 1).tour((sg * .58, 1.55, Z(4.05)), (sg * .52, 1.55, -99), [(0, .16), (.02, .19), (.6, .2), (1.4, .10), (1.5, 0)], 12)
            cockpit(Z(2.35), 1.95, 2.0, .62, .42, (.34,))
            aile(E, .45, Z(4.35), 2.25, e2 - .3, Z(5.0), 1.25, 1.15, 1.42, .11)
            for sg in (1, -1):
                E.p('caisse', 'peinture2', 2).tour((sg * (e2 - .18), 1.42, Z(3.9)), (sg * (e2 - .18), 1.42, -99), [(0, 0), (.25, .13), (.7, .20), (1.6, .20), (2.4, .10), (2.7, 0)], 14)
            aile(E, .2, Z(8.9), 1.15, 2.05, Z(9.2), .7, 2.35, 2.35, .08)
            aile(E, 1.9, Z(7.8), 2.3, 3.72, Z(9.2), 1.0, 0, 0, .08, vertical=True)
            tuyere(Z(9.8), 1.62, .26)
            nacelle(E, 1.7, .92, Z(4.4), 1.5, .16)
            nacelle(E, 2.6, 1.02, Z(4.4), 1.4, .13, paniers=False)
            etoile(E, .54, 1.62, Z(7.2), .27, sorte='orange')
            flancs_plats(E, '1042', .46, 1.62, Z(8.3), .24, 'marquage')
        yn, ym = 1.0, 1.15
    else:                                                               # Hercules et An-26
        h_ = i == 'c130_hercules'
        if h_:
            fuselage(E, [(Z(0), 1.35, 2.05, .30), (Z(.8), .85, 3.0, 1.15), (Z(2.2), .55, 4.15, 1.85, 2.2), (Z(3.6), .45, 4.55, 2.10, 2.3), (Z(18.0), .45, 4.55, 2.10, 2.3), (Z(22.0), 1.7, 4.55, 1.55, 2.2), (Z(27.0), 3.4, 4.65, .75), (Z(29.8), 4.1, 4.75, .25)], 28)
            ya, moteurs, ry_, pales, rh = 4.75, ((4.95, 0), (10.2, 0)), .62, 4, 2.05
            aile(E, .5, Z(9.9), 4.9, e2, Z(11.6), 2.4, ya, ya + .55, .13)
            aile(E, .4, Z(25.6), 3.9, 8.0, Z(27.0), 2.0, 5.0, 5.0, .11)
            aile(E, 4.4, Z(22.6), 6.4, 11.55, Z(27.1), 2.5, 0, 0, .11, vertical=True)
            zm = Z(8.3)
        else:
            fuselage(E, [(Z(0), 1.55, 2.0, .25), (Z(.8), 1.05, 2.85, .95), (Z(2.4), .75, 3.55, 1.40), (Z(4.0), .72, 3.65, 1.45), (Z(14.0), .72, 3.65, 1.45), (Z(18.0), 1.7, 3.65, 1.1), (Z(22.0), 2.7, 3.75, .55), (Z(23.8), 3.2, 3.7, .2)], 26)
            ya, moteurs, ry_, pales, rh = 3.75, ((4.35, 0),), .60, 4, 1.95
            aile(E, .4, Z(8.6), 3.5, e2, Z(10.4), 1.15, ya, ya - .15, .13)
            aile(E, .3, Z(20.2), 2.4, 5.0, Z(21.4), 1.2, 3.85, 4.35, .11)
            aile(E, 3.5, Z(17.6), 5.2, 8.5, Z(21.6), 1.9, 0, 0, .11, vertical=True)
            zm = Z(6.9)
        n = 0
        for x, _ in moteurs:
            for sg in (1, -1):
                y = ya - .15 + .02 * x
                fuselage(E, [(zm, y - ry_ * .7, y + ry_ * .7, ry_ * .7), (zm - .7, y - ry_, y + ry_ * .9, ry_), (zm - 2.6, y - ry_ * 1.1, y + ry_ * .8, ry_ * .9), (zm - 5.2, y - ry_ * .5, y + ry_ * .6, ry_ * .45)], 28, x=sg * x)
                E.p('caisse', 'chassis', 1).boite((sg * x, y - ry_ * .55, zm + .03), (ry_ * 1.0, .18, .08), .03)
                if n < 4:
                    q.helice(E, 'helice%d' % n, (sg * x, y, zm + .25), (0, 0, 1), pales, rh, .42, .7, .10, .28)
                n += 1
        vit = []
        for k in range(5):
            a = (k - 2) * .42
            rr = (1.55 if h_ else 1.18)
            vit.append(((rr * math.sin(a), (3.25 if h_ else 2.75), Z(1.55 if h_ else 1.35) - .55 * (1 - math.cos(a)) * 2), (.32, .26)))
        vitres_nez(E, vit, (0, .55, 1))
        hublots(E, (2.11 if h_ else 1.455), [Z(6 + 3.0 * k) for k in range(4 if h_ else 3)], 2.6 if h_ else 2.4, .18)
        for sg in (1, -1):                                             # nacelles de train
            if h_:
                z = c['z'][1]
                fuselage(E, [(z + 3.0, .8, 1.3, .15), (z + 2.0, .45, 1.9, .5, 2.6), (z - 2.0, .45, 1.9, .5, 2.6), (z - 3.0, .8, 1.4, .15)], 24, x=sg * 2.05)
        porte_glissante(E, 2.11 if h_ else 1.46, Z(4.6), Z(5.6), .8, 2.6, un=True)
        places(E, c['sieges'][:1], 1)
        etoile(E, 2.06 if h_ else 1.30, 3.0 if h_ else 2.6, Z(19.0 if h_ else 16.0), .5, sorte='orange' if h_ else 'rouge')
        flancs_plats(E, '403' if h_ else 'T-245', 1.25 if h_ else .85, 3.55 if h_ else 3.0, Z(24) if h_ else Z(20), .55, 'marquage')
        yn, ym = .9, 1.4
    train_roue(E, c, 0, c['z'][0], yn + .2)
    for sg in (1, -1):
        z = c['z'][1]
        if i in ('c130_hercules',):
            E.p('caisse', 'jante', 1).cyl((sg * w, 1.4, z), (sg * w, R, z), .12, n=10)
        else:
            train_roue(E, c, sg * w, z, (ym if i != 'an26_transport' else 3.4))
            E.p('caisse', 'peinture', 1).plaque([(z + .3, ym - .05), (z + .3, R + .35), (z - .3, R + .35), (z - .3, ym - .05)], .02, 0, sg * (w + .16), .005)
    for sg, cg, mm in ((1, 'g', 'feu_rouge'), (-1, 'd', 'feu_orange')):
        p = V(sg * (e2 - .05), ym + .3, m)
        E.pivot('fe_' + cg, p)
    p = V(0, R + .55, c['z'][0] + .12)
    E.p('ph_g', 'phare', 1).tour(p, p + (0, 0, 1), [(-.06, .03), (0, .09), (.02, .05), (.025, 0)], 12)
    E.pivot('ph_g', p)
    return E


# --- bateaux ---
def carene(E, L, l, P, mat='peinture', ref_y=0.0, pont=True, mat_pont='peinture2'):
    """P : [(z, y quille, y bouchain, demi-largeur bouchain, y livet, demi-largeur livet)]."""
    G = np.array([[(wl, yl, z), (wl * .5 + wb * .5, (yl + yb) / 2, z), (wb, yb, z), (wb * .5, yb * .4 + yq * .6, z), (0, yq, z)] for z, yq, yb, wb, yl, wl in P])
    G = np.concatenate([G, G[:, -2::-1] * (-1, 1, 1)], 1)
    ref = V(0, G[:, :, 1].max(), G[:, :, 2].mean())
    E.p('caisse', mat, 2).nappe(G, ref=ref)
    E.poser(G[0 if G[0, 0, 2] < G[-1, 0, 2] else -1], [tuple(range(9))], ref=ref)
    if pont:
        D = np.stack([G[:, 0], G[:, 0] * (0, 1, 1), G[:, -1]], 1)
        E.m(mat_pont, 2).nappe(D, ref=ref - (0, 50, 0))
    return G


def garde_corps(E, P, h=.95, pas=1.6, niv=1, sym=True):
    P = np.array(P, float)
    E.p('caisse', 'peinture2', niv)
    for k in (.5, 1):
        E.tube(P + (0, h * k, 0), .018, 4, sym=sym)
    s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]
    for t in np.arange(0, s[-1], pas):
        p = V(*[np.interp(t, s, P[:, j]) for j in range(3)])
        E.m('peinture2', 0).cyl(p, p + (0, h, 0), .016, n=4, sym=sym)


def bloc(E, z0, z1, x, y0, y1, incl=0.0, mat='peinture2', fen=0, sym=True, retrait=.0):
    """Superstructure : volume à pans inclinés, rangée de hublots carrés."""
    S = [(x, y0, z0), (x, y0, z1), (-x, y0, z1), (-x, y0, z0), (x - retrait, y1, z0 - incl), (x - retrait, y1, z1 + incl * .3), (-x + retrait, y1, z1 + incl * .3), (-x + retrait, y1, z0 - incl)]
    E.p('caisse', mat, 2).poser(S, [(0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], plein=True)
    if fen:
        y = y1 - (y1 - y0) * .32
        hh = min(.32, (y1 - y0) * .18)
        k = (y - y0) / (y1 - y0)
        zf = z0 - incl * k + .012
        for a in range(fen):
            xx = (x - retrait * k) * (1 - (2 * a + 1) / fen)
            E.p('v_pb', 'verre', 1).rect((xx, y, zf), ((x - retrait) / fen * .8, 0, 0), (0, hh, -incl / max(.1, y1 - y0) * hh), uv=False)
        E.pivot('v_pb', (0, y, zf))
        nf = max(1, int((z0 - z1) / 1.3))
        for a in range(nf):
            z = z0 - (z0 - z1) * (a + .5) / nf
            for sg, cg in ((1, 'g'), (-1, 'd')):
                E.p('v_' + cg, 'verre', 1).rect((sg * (x - retrait * k + .012), y, z), (0, 0, -sg * .34), (0, hh * .9, 0), uv=False)
                E.pivot('v_' + cg, (sg * x, y, z))


def mat_treillis(E, z, y0, y1, a=.7, b=.25, radar=True):
    E.p('caisse', 'peinture2', 1)
    for sx in (1, -1):
        for sz in (1, -1):
            E.cyl((sx * a / 2, y0, z + sz * a / 2), (sx * b / 2, y1, z + sz * b / 2), .05, n=5)
    n = 6
    for k in range(n):
        f, g = k / n, (k + 1) / n
        r0, r1, h0, h1 = (a + (b - a) * f) / 2, (a + (b - a) * g) / 2, y0 + (y1 - y0) * f, y0 + (y1 - y0) * g
        for s in (1, -1):
            E.m('peinture2', 0).cyl((r0, h0, z + s * r0), (-r1, h1, z + s * r1), .025, n=4)
            E.cyl((s * r0, h0, z + r0), (s * r1, h1, z - r1), .025, n=4)
    if radar:
        E.p('gyro', 'chassis', 1).boite((0, y1 + .25, z), (2.2, .32, .22), .05)
        E.cyl((0, y1, z), (0, y1 + .2, z), .08, n=8)
        E.pivot('gyro', (0, y1 + .25, z), (0, 1, 0))
    for sx in (.9, -.9):
        E.p('caisse', 'acier', 0).cyl((sx, y0 + (y1 - y0) * .7, z), (sx * 1.1, y1 + 2.0, z - .3), .012, n=4)


def affut_naval(E, z, y, r, t):
    if t == 76:
        E.p('tourelle', 'peinture', 2).tour((0, y, z), (0, y + 9, z), [(0, r), (.2, r), (.9, r * .92), (1.5, r * .6), (1.6, 0)], 20)
        q.canon(E, (0, y + .9, z + r * .7), 3.6, .11, .055, frein='multi', masque=(.6, .8, .5, 0))
    else:
        E.p('tourelle', 'peinture', 2).tour((0, y, z), (0, y + 9, z), [(0, r), (.6, r), (1.0, r * .75), (1.2, r * .3), (1.22, 0)], 18)
        for a in (-.22, .22):
            q.canon(E, (a, y + .62, z + r * .7), 1.7, .05, .03, manchon=(.0, .8, .06))
    E.pivot('tourelle', (0, y, z), (0, 1, 0))
    E.pivot('canon', (0, y + (.9 if t == 76 else .62), z + r * .6), (1, 0, 0))


def bateau(c):
    E = Engin(c['id'])
    i = c['id']
    L, l, h = c['dim']
    a, b = L / 2, l / 2
    s = c['sieges'][0]
    if i == 'zodiac_rhib':
        r = .24
        P = [(b - r, .42, -a + .1), (b - r, .42, a * .35), (b - r - .12, .46, a * .62), (b * .45, .56, a * .86), (0, .62, a - r)]
        E.p('caisse', 'bache', 2).tube(np.array(P + [(-x, y, z) for x, y, z in P[-2::-1]]), r, 12)
        for sg in (1, -1):
            E.tour((sg * (b - r), .42, -a + .1), (sg * (b - r), .42, -99), [(0, r), (.25, r * .4), (.28, 0)], 12)
            E.m('garniture', 0).tube([(sg * (b - .02), .5, z) for z in np.linspace(-a + .3, a * .5, 8)], .012, 5)
            E.m('bache', 2)
        carene(E, L, l, [(-a + .15, -.02, .16, .55, .30, .62), (0, -.06, .14, .58, .30, .66), (a * .6, .0, .20, .42, .36, .50), (a * .92, .30, .38, .05, .44, .06)], 'peinture2', mat_pont='bois')
        E.m('chassis', 1).boite((0, .55, -a + .18), (1.15, .55, .05), .01)
        hors_bord(E, 0, .52, -a - .02)
        for z in (-.6, .4):
            E.p('caisse', 'bois', 1).boite((0, .55, z), (1.3, .04, .26), .008)
        E.p('caisse', 'chassis', 1).boite((0, .78, .04), (.50, .92, .34), .03)
        E.boite((0, 1.20, .03), (.46, .10, .30), .03, tourne=q.rx(.35))
        q.volant(E, (0, s[1] + .20, s[2] + .40), .16, .5, colonne=False)
        E.p('volant', 'acier', 0).cyl((0, s[1] + .20, s[2] + .40), V(0, s[1] + .20, s[2] + .40) + V(0, -.48, .88) * .10, .016, n=12)
        E.p('caisse', 'feu_rouge', 1).boite((-.38, .42, -a + .55), (.3, .28, .42), .04)
    elif i == 'pirogue_motor':
        P = [(-a, .30, .44, .10, .72, .30), (-a * .7, .06, .24, .36, .60, .56), (0, 0, .20, .46, .58, .69), (a * .7, .08, .28, .30, .66, .46), (a, .55, .72, .02, .95, .06)]
        G = carene(E, L, l, P, 'bois', pont=False)
        E.m('bois', 2).nappe(G * (.93, 1, .99) + (0, .02, 0), ref=(0, 9, 0))
        E.m('peinture', 1).tube(G[:, 0] + (0, .01, 0), .03, 6)
        E.tube(G[:, -1] + (0, .01, 0), .03, 6)
        for z in np.linspace(-a * .7, a * .6, 6):
            x = np.interp(z, [p[0] for p in P], [p[5] for p in P])
            E.m('bois', 1).boite((0, .50, z), (2 * x * .95, .035, .20), .006)
        for k, sg in ((0, 1), (1, -1)):                                 # frise peinte
            for z in np.linspace(-a * .5, a * .5, 9):
                x = np.interp(z, [p[0] for p in P], [p[5] for p in P])
                E.m('peinture2' if int(z * 3) % 2 else 'peinture', 0).boite((sg * (x - .025), .48, z), (.02, .12, .42), .004, tourne=q.rz(-sg * .3))
        hors_bord(E, 0, .55, -a + .05, .8)
        E.p('caisse', 'feu_rouge', 1).boite((.22, .30, -a * .62), (.24, .30, .34), .04)
    elif i == 'landing_craft_lcm':
        P = [(-a, .35, .55, b * .85, 1.95, b), (-a * .6, .10, .35, b * .92, 1.95, b), (a * .7, .10, .35, b * .92, 2.05, b), (a * .97, .75, .85, b * .85, 2.3, b * .95)]
        G = carene(E, L, l, P, pont=False)
        x = b - .42
        z0, z1 = a * .95, -a * .30
        E.p('caisse', 'chassis', 2).boite((0, .62, (z0 + z1) / 2), (2 * x, .06, z0 - z1), 0)
        E.m('peinture', 2).boite((x + .20, 1.35, (z0 + z1) / 2), (.42, 1.45, z0 - z1), .02, sym=True)
        E.boite((0, 1.25, (z1 - a) / 2), (2 * b - .06, 1.45, a + z1), .02)
        E.p('coffre', 'peinture', 2).boite((0, 1.55, a - .05), (2 * x + .3, 2.0, .10), .02, tourne=q.rx(-.10))
        for k in range(6):
            E.m('acier', 1).boite((0, .75 + .3 * k, a + .02 + .0), (2 * x, .04, .05), .005)
        E.pivot('coffre', (0, .65, a - .15), (1, 0, 0))
        bloc(E, z1 - 2.2, z1 - 4.4, .85, 1.95, 4.0, .08, 'peinture', 3)
        mat_treillis(E, z1 - 3.4, 4.0, 5.4, .3, .1)
        garde_corps(E, [(b - .1, 1.98, z1 - .3), (b - .1, 1.98, -a + .3), (0, 1.98, -a + .3)], .9)
        for sg in (1, -1):
            for k in range(5):
                E.p('caisse', 'pneu', 1).tour((sg * (b + .02), 1.45, a * .7 - 2.9 * k), (sg * 99, 1.45, a * .7 - 2.9 * k), [(0, .22), (.02, .38), (.14, .38), (.16, .22), (.02, .22)], 14)
        flancs_plats(E, 'LDM 402', b + .0, 1.62, -a * .62, .5)
    elif i == 'fishing_trawler':
        P = [(-a, 1.0, 1.35, b * .6, 3.0, b * .82), (-a * .75, .35, .85, b * .8, 2.8, b * .97), (0, .1, .7, b * .85, 2.7, b), (a * .5, .15, .9, b * .6, 3.1, b * .88), (a * .85, .7, 1.6, b * .2, 4.0, b * .5), (a, 1.8, 2.8, .05, 4.6, .12)]
        P = [(z, y0 - 1.5, y1 - 1.5, w0, y2 - 1.2, w1) for z, y0, y1, w0, y2, w1 in P]
        G = carene(E, L, l, P, mat_pont='bois')
        for g in (G[:, 0], G[:, -1]):
            E.m('peinture2', 1).tube(g + (0, .06, 0), .09, 6)
            E.m('peinture', 1).nappe([g, g + (0, .75, 0)], ref=(0, 1, 0))
        bloc(E, -a * .15, -a * .72, b * .52, 1.5, 3.8, .10, 'peinture2', 0)
        bloc(E, -a * .22, -a * .52, b * .42, 3.8, 5.8, .16, 'peinture2', 4)
        mat_treillis(E, -a * .45, 5.8, 9.0, .5, .15)
        z = a * .35
        E.p('caisse', 'peinture', 2).cyl((0, 1.6, z), (0, 8.4, z), .14, .09, 10)
        for sg in (1, -1):
            E.cyl((0, 2.2, z), (sg * 1.4, 6.2, z - 4.6), .08, .05, 8)
            E.m('acier', 0).cyl((0, 8.2, z), (sg * 1.4, 6.2, z - 4.6), .012, n=4)
            E.cyl((0, 8.2, z), (sg * b * .8, 1.9, z - .5), .012, n=4)
            E.m('peinture', 2).tube([(sg * b * .72, 1.8, -a * .86), (sg * b * .72, 4.2, -a * .9), (0, 4.4, -a * .9)], .10, 8)
        E.m('acier', 0).cyl((0, 8.2, z), (0, 3.3, a * .97), .012, n=4)
        E.m('acier', 1).cyl((-1.1, 2.1, a * .08), (1.1, 2.1, a * .08), .38, n=14)
        g = np.random.default_rng(4)
        for k in range(9):
            E.m(('bois', 'bache', 'garniture')[k % 3], 1).boite((g.uniform(-1.6, 1.6), 1.85, g.uniform(a * .12, a * .55)), (.7, .45, .5), .04 if k % 3 == 0 else .16, tourne=q.ry(g.uniform(0, 3)))
        E.m('acier', 0).tube([(0, 1.7, -a * .82), (.5, 1.75, -a * .78), (-.4, 1.8, -a * .74), (.2, 1.85, -a * .8)], .16, 6)
        flancs_plats(E, 'SEA HARVEST', b * .93, .95, a * .25, .55)
    else:
        osa, cor = i == 'patrol_osa2', i == 'corvette_joao_coutinho'
        f = {'corvette_joao_coutinho': 2.9, 'patrol_minister': 2.5, 'patrol_osa2': 2.0}[i]
        t = -f * .55
        P = [(-a, t * .35, .0, b * .75, f * .72, b * .88), (-a * .6, t * .9, -.1, b * .82, f * .70, b * .98), (0, t, -.1, b * .82, f * .78, b), (a * .4, t, .15, b * .55, f * .95, b * .86), (a * .75, t * .85, .7, b * .20, f * 1.15, b * .5), (a, f * .3, f * .8, .06, f * 1.35, .12)]
        carene(E, L, l, P)
        yp = f * .78
        if cor:
            bloc(E, a * .30, -a * .45, b * .78, yp - .1, yp + 2.6, .2, 'peinture', 0)
            bloc(E, a * .24, -a * .02, b * .66, yp + 2.6, yp + 5.0, .35, 'peinture', 9)
            bloc(E, a * .16, a * .02, b * .45, yp + 5.0, yp + 6.6, .3, 'peinture', 5)
            E.p('caisse', 'peinture', 2).tour((0, yp + 2.6, -a * .22), (0, 99, -a * .24), [(0, 1.7), (3.2, 1.4), (3.25, 1.3), (2.9, 1.2), (2.9, 0)], 16)
            mat_treillis(E, a * .02, yp + 5.0, yp + 13.0, 1.6, .5)
            affut_naval(E, a * .52, f * 1.02, 1.7, 76)
            E.p('caisse', 'peinture', 1).tour((0, f * .72, -a * .62), (0, 99, -a * .62), [(0, 1.2), (.8, 1.1), (1.5, .7), (1.5, 0)], 14)
            for x in (-.25, .25):
                E.m('chassis', 1).cyl((x, f * .72 + 1.1, -a * .62 - .8), (x, f * .72 + 1.7, -a * .62 - 3.2), .06, .04, 8)
            for sg in (1, -1):
                E.m('peinture2', 1).tour((sg * b * .74, yp + 3.2, -a * .30), (sg * b * .74, yp + 3.2, -99), [(0, .1), (.6, .55), (4.4, .55), (5.2, .1)], 10)
        elif osa:
            bloc(E, a * .30, -a * .28, b * .42, yp - .1, yp + 2.0, .5, 'peinture', 0, retrait=.2)
            bloc(E, a * .22, a * .0, b * .36, yp + 2.0, yp + 3.6, .5, 'peinture', 5, retrait=.2)
            mat_treillis(E, a * .02, yp + 3.6, yp + 8.0, 1.0, .3)
            for sg in (1, -1):
                for z in (-a * .05, -a * .52):                          # conteneurs de missiles
                    E.p('caisse', 'peinture', 2).tour((sg * b * .66, yp + 1.25, z + 3.0), (sg * b * .66, yp + .7, -99), [(0, 0), (.02, .88), (6.4, .88), (6.45, 0)], 14)
                    E.m('chassis', 1).boite((sg * b * .66, yp + .35, z), (.8, .7, 3.6), .05)
            affut_naval(E, a * .52, f * 1.0, .95, 30)
            E.p('caisse', 'peinture', 1).tour((0, yp, -a * .66), (0, 99, -a * .66), [(0, .95), (.6, .95), (1.0, .7), (1.2, .28), (1.22, 0)], 16)
            for x in (-.22, .22):
                E.m('chassis', 1).cyl((x, yp + .6, -a * .66 - .7), (x, yp + .75, -a * .66 - 2.3), .05, .03, 8)
        else:
            bloc(E, a * .28, -a * .30, b * .70, yp - .1, yp + 2.3, .4, 'peinture', 0, retrait=.15)
            bloc(E, a * .22, -a * .05, b * .58, yp + 2.3, yp + 4.5, .5, 'peinture', 8, retrait=.1)
            mat_treillis(E, a * .02, yp + 4.5, yp + 10.5, 1.4, .4)
            affut_naval(E, a * .50, f * 1.0, 1.6, 76)
            for k in range(3):                                         # rampes de missiles obliques
                for sg in (1, -1):
                    z = -a * .42 - 2.6 * k
                    E.p('caisse', 'peinture', 2).boite((sg * .6, yp + .95, z), (3.4, .85, .85), .06, tourne=q.rz(sg * .28))
        garde_corps(E, [(b * .96, yp - .08, a * .30), (b * .97, yp - .1, 0), (b * .95, f * .70, -a * .6), (b * .85, f * .72, -a + .2), (0, f * .72, -a + .2)], 1.0, 2.4)
        flancs_plats(E, {'corvette_joao_coutinho': 'F475', 'patrol_minister': 'P1563', 'patrol_osa2': '972'}[i], b * .72 if False else b * .80, f * .45, a * .52, f * .42)
        E.p('caisse', 'acier', 1).tour((.0, f * 1.18, a * .82), (0, 99, a * .82), [(0, .35), (.5, .3), (.55, 0)], 12)
    z = a * .95 if i not in ('zodiac_rhib', 'pirogue_motor') else a * .9
    for sg, cg, mm in ((1, 'g', 'feu_rouge'), (-1, 'd', 'feu_orange')):
        E.p('fe_' + cg, mm, 0).boite((sg * b * .2, {'zodiac_rhib': .85, 'pirogue_motor': .95}.get(i, h * .38), {'zodiac_rhib': a - .4, 'pirogue_motor': a - .3}.get(i, a * .1)), (.06, .06, .08), .015)
        E.pivot('fe_' + cg, (sg * b * .2, 1, z))
    return E


def hors_bord(E, x, y, z, k=1.0):
    E.p('caisse', 'peinture2', 1).boite((x, y + .42 * k, z - .16), (.26 * k, .34 * k, .46 * k), .06)
    E.m('chassis', 1).boite((x, y + .20 * k, z - .16), (.22 * k, .12 * k, .38 * k), .03)
    E.boite((x, y - .28 * k, z - .20), (.08 * k, .85 * k, .20 * k), .02)
    E.tour((x, y - .66 * k, z - .02), (x, y - .66 * k, z - 9), [(0, 0), (.08, .06), (.36, .06), (.42, .03)], 10)
    q.helice(E, 'helice0', (x, y - .66 * k, z - .46), (0, 0, 1), 3, .15 * k, .09, .6, .1, .03, 'laiton' if False else 'acier')
    E.p('caisse', 'chassis', 0).tube([(x, y + .28 * k, z + .05), (x + .05, y + .34 * k, z + .55)], .018, 6)


# --- artillerie ---
def fleche_affut(E, z0, z1, x0, x1, y0, y1, h=.16, w=.12, bev=True):
    for sg in (1, -1):
        a, b = V(sg * x0, y0, z0), V(sg * x1, y1, z1)
        d = b - a
        n = np.linalg.norm(d)
        t = d / n
        u = np.cross((0, 1, 0), t)
        u /= np.linalg.norm(u)
        M = np.stack([u, np.cross(t, u), t], 1)
        E.p('caisse', 'peinture', 2).boite((a + b) / 2, (w, h, n), .015, tourne=M)
        E.m('acier', 1).boite(b + t * .1 - (0, .12, 0), (.36, .42, .08), .01, tourne=M)
        E.m('chassis', 0).tube([b - t * .5 + (0, h, 0), b - t * .3 + (0, h + .12, 0), b - t * .1 + (0, h, 0)], .014, 5)


def affut(c):
    E = Engin(c['id'])
    i = c['id']
    L, l, h = c['dim']
    R = c['rayon']
    m = (sum(c['essieux']) / len(c['essieux'])) if c['essieux'] else 0
    av = m + c['avant']
    x = c['voie'] / 2
    if c['essieux']:
        mo.roues(E, c, 'terrain' if i != 'zsu_23_2' else 'route', 'camion', R * .5, False, .55, boulons=6)
    if i == 'mortar_81mm':
        E.p('caisse', 'fonte', 2).tour((0, 0, -.42), (0, 9, -.42), [(0, .26), (.03, .26), (.05, .20), (.06, .06), (.11, .05), (.11, 0)], 20)
        for k in range(6):
            a = math.pi * k / 3
            E.m('fonte', 1).boite((.13 * math.cos(a), .055, -.42 + .13 * math.sin(a)), (.2, .03, .02), .004, tourne=q.ry(-a))
        p, d = V(0, .10, -.42), V(0, .82, .57)
        q0 = p + d * 0
        E.p('canon', 'peinture', 2).tour(p, p + d, [(0, 0), (0, .035), (.03, .045), (.06, .045), (.07, .052), (1.24, .049), (1.25, .046), (1.25, .041), (1.0, .040), (1.0, 0)], 16)
        E.pivot('canon', p, (1, 0, 0))
        E.pivot('tourelle', p, (0, 1, 0))
        c0 = p + d * .88
        for sg in (1, -1):
            E.p('tourelle', 'peinture', 1).tube([c0 + (sg * .05, -.02, .02), (sg * .30, .02, .52)], .018, 7)
            E.m('acier', 0).tour((sg * .30, 0, .52), (sg * .30, 9, .52), [(0, .06), (.02, .06), (.03, .02)], 10)
        E.m('acier', 1).cyl(c0 + (-.16, -.05, .06), c0 + (.16, -.05, .06), .022, n=8)
        E.m('peinture', 1).tour(c0 - d * .04, c0 + d, [(0, .07), (.09, .07)], 14)
        E.m('chassis', 0).boite(c0 + (.11, .03, .02), (.06, .12, .07), .012)
        for k in range(5):
            E.p('caisse', 'peinture', 1).tour((.45 + .11 * k, .07, -.25), (.45 + .11 * k, .07, 99), [(0, .02), (.12, .02), (.16, .04), (.32, .04), (.42, .012), (.43, 0)], 10)
        E.p('caisse', 'bois', 1).boite((.68, .10, -.62), (.62, .20, .35), .01)
        return E
    z = c['z'][0]
    E.p('caisse', 'chassis', 1).cyl((x - .08, R, z), (-x + .08, R, z), .06, n=10)
    if i == 'zsu_23_2':
        for sg in (1, -1):
            E.p('caisse', 'peinture', 1).tube([(sg * x, R, z), (sg * .55, .45, z)], .06, 8)
            E.m('peinture', 2).tube([(sg * .55, .42, .55), (sg * .55, .42, -.65), (0, .40, -1.05)], .06, 8)
        E.tube([(.55, .42, .55), (0, .40, 1.05), (-.55, .42, .55)], .06, 8)
        E.tube([(0, .40, 1.0), (0, .42, av)], .05, 8)
        for p in ((0, 1.02), (.62, -.70), (-.62, -.70)):
            E.m('acier', 1).cyl((p[0], .0, p[1]), (p[0], .42, p[1]), .035, n=8)
            E.tour((p[0], 0, p[1]), (p[0], 9, p[1]), [(0, .15), (.03, .14), (.05, .04)], 14)
        E.p('tourelle', 'peinture', 2).tour((0, .46, -.05), (0, 9, -.05), [(0, .50), (.08, .50), (.12, .42), (.30, .30)], 20)
        E.boite((.27, .95, -.05), (.05, .50, .42), .01, sym=True)
        q.siege(E, (.62, .72, -.38), .36, .30, pied=.0)
        q.siege(E, (-.62, .72, -.38), .36, .30, pied=.0)
        P = E.L.pop('interieur')
        for S, k in ((P, 0),):
            t = E.L['tourelle']
            d = t[5]
            t[0] += P[0]
            t[1] += [tuple(d + a for a in f) for f in P[1]]
            t[2] += P[2]
            t[3] += P[3]
            t[4] += P[4]
            t[5] += P[5]
        for sg in (1, -1):
            E.p('tourelle', 'chassis', 0).tour((sg * .42, .98, -.12), (sg * 9, .98, -.12), [(0, .11), (.015, .12), (.03, .11)], 16)
            E.p('canon', 'peinture', 1).boite((sg * .44, 1.12, .05), (.22, .34, .46), .02)
        E.pivot('tourelle', (0, .5, -.05), (0, 1, 0))
        for sg in (1, -1):
            q.canon(E, (sg * .14, 1.12, .30), 1.95, .035, .024, manchon=(.88, .22, .045))
            E.p('canon', 'acier', 1).boite((sg * .14, 1.12, -.02), (.13, .17, .75), .012)
        E.pivot('canon', (0, 1.10, -.02), (1, 0, 0))
        viseur(E, (.42, 1.30, .02))
        return E
    G = {'d30_122mm': (4.05, .085, .068, .95), 'g5_155mm': (6.6, .15, .095, 1.35), 'm46_130mm': (7.2, .12, .078, 1.35)}[i]
    lc, r0, r1, y = G
    zc = z + (.15 if i != 'd30_122mm' else 0)
    if i == 'd30_122mm':
        E.p('caisse', 'peinture', 2).tour((0, .12, z), (0, 9, z), [(0, .45), (.10, .50), (.28, .40), (.50, .32)], 20)
        for a in (0, 2.094, 4.189):
            d = V(math.sin(a), 0, math.cos(a))
            M = q.ry(a)
            E.boite(V(0, .30, z) + d * 1.05, (.16, .18, 1.85), .02, tourne=M)
            E.m('acier', 1).boite(V(0, .16, z) + d * 1.95, (.30, .34, .06), .01, tourne=M)
            E.m('peinture', 2)
    else:
        fleche_affut(E, z - .3, av - L + .25, .30, .62, y - .55, .32, .30, .22)
        E.p('caisse', 'peinture', 2).boite((0, y - .50, z), (.75, .34, .8), .04)
        if i == 'g5_155mm':
            E.m('chassis', 1).boite((0, .62, z + 1.0), (.9, .5, .9), .05)
            E.m('acier', 1).tour((0, .10, z + .45), (0, 9, z + .45), [(0, .75), (.05, .75), (.10, .3), (.4, .2)], 20)
    E.p('tourelle', 'peinture', 2).boite((.24, y - .12, zc), (.10, .62, .75), .02, sym=True)
    E.boite((0, y - .38, zc), (.6, .10, .7), .02)
    if i != 'g5_155mm':                                                # bouclier
        for sg in (1, -1):
            E.poser([(sg * .20, y - .55, zc + .55), (sg * .92, y - .60, zc + .30), (sg * .92, y + .30, zc + .20), (sg * .70, y + .52, zc + .22), (sg * .20, y + .48, zc + .42)], [(0, 1, 2, 3, 4)], ref=(0, y, zc - 5))
            E.poser([(sg * .20, y - .55, zc + .535), (sg * .92, y - .60, zc + .285), (sg * .92, y + .30, zc + .185), (sg * .70, y + .52, zc + .205), (sg * .20, y + .48, zc + .405)], [(0, 1, 2, 3, 4)], ref=(0, y, zc + 5))
    for sg in (1, -1):
        E.m('chassis', 0).tour((sg * .36, y - .05, zc - .12), (sg * 9, y - .05, zc - .12), [(0, .13), (.015, .145), (.03, .13)], 18)
    E.m('chassis', 1).boite((.40, y + .18, zc + .08), (.10, .22, .12), .015)
    E.pivot('tourelle', (0, y - .4, zc), (0, 1, 0))
    q.canon(E, (0, y, zc - .55), lc, r0, r1, frein={'d30_122mm': 'multi', 'g5_155mm': 'double', 'm46_130mm': 'multi'}[i])
    E.p('canon', 'peinture', 2).boite((0, y, zc - .72), (r0 * 3.4, r0 * 3.2, .55), .02)
    E.m('acier', 1).boite((0, y, zc - 1.02), (r0 * 2.0, r0 * 2.6, .10), .01)
    for sg in (1, -1):
        E.m('chrome', 1).cyl((sg * .10, y + r0 * 1.9, zc - .4), (sg * .10, y + r0 * 1.9, zc + 1.15), .045, n=10)
        E.m('peinture', 1).cyl((sg * .10, y + r0 * 1.9, zc - .5), (sg * .10, y + r0 * 1.9, zc + .7), .062, n=12)
    E.boite((0, y - r0 * 1.5, zc + .3), (.24, .10, 2.0), .02)
    E.pivot('canon', (0, y, zc), (1, 0, 0))
    q.siege(E, (.62, y - .28, zc - .62), .34, .22, pied=0)
    return E


def viseur(E, p):
    p = V(*p)
    E.p('canon', 'chassis', 0).tour(p, p + (0, 0, 1), [(0, .055), (.01, .06), (.02, .055)], 14)
    E.tube([p + (-.05, 0, .01), p + (.05, 0, .01)], .003, 4)
    E.tube([p + (0, -.05, .01), p + (0, .05, .01)], .003, 4)
    E.tube([p + (0, -.05, .01), p + (-.12, -.14, 0)], .008, 5)


# --- remorques ---
def remorque(c):
    E = Engin(c['id'])
    i = c['id']
    L, l, h = c['dim']
    R = c['rayon']
    m = sum(c['essieux']) / len(c['essieux'])
    av = m + c['avant']
    ar = av - L
    b = l / 2
    lourd = R > .4
    mo.roues(E, c, 'camion' if lourd and 'm105' not in i else 'terrain' if lourd else 'route', 'camion' if lourd else 'trous', R * .55, False, .56, jumelees='flatbed' in i or 'fuel' in i, boulons=8)
    for z in c['z']:
        q.essieu(E, z, c['voie'], R, False, True, camion=lourd)
    yp = {'trailer_cargo_light': .62, 'trailer_fuel_tank': 1.02, 'trailer_flatbed': 1.12, 'trailer_m105_tarp': 1.10}[i]
    z0 = {'trailer_cargo_light': av - .95, 'trailer_fuel_tank': av - 1.15, 'trailer_flatbed': av - 1.3, 'trailer_m105_tarp': av - 1.15}[i]
    q.longerons(E, z0 + .05, ar + .05, .40, yp - .14, .14 if not lourd else .2, 2, 5)
    for sg in (1, -1):
        E.p('caisse', 'chassis', 2).tube([(sg * .40, yp - .14, z0), (sg * .06, R + .14, av - .12)], .04 if not lourd else .06, 6)
    E.m('acier', 1).tour((0, R + .14, av - .02), (0, 9, av - .02), [(-.03, .04), (-.03, .09), (.03, .09), (.03, .04), (-.03, .04)], 16)
    E.m('chassis', 1).cyl((0, .06, av - .75), (0, R + .3, av - .75), .035, n=8)
    E.tour((0, .06, av - .75), (0, 9, av - .75), [(-.05, .10), (-.03, .11), (.0, .04)], 12)
    if i == 'trailer_cargo_light':
        mo.ridelles(E, z0 - .02, ar + .04, b - .24 if False else b - .02, yp, .42, 'peinture', 3, 'bois', 2)
        for sg in (1, -1):
            E.p('caisse')
        mo.aile(E.p('caisse'), c['voie'] / 2 + .11, c['z'][0], R * 1.2, R, .24, a0=.05, a1=math.pi - .05, bombe=0)
    elif i == 'trailer_flatbed':
        E.p('caisse', 'bois', 2).boite((0, yp, (z0 + ar) / 2), (l, .06, z0 - ar), .004)
        E.m('chassis', 1).boite((b - .02, yp - .05, (z0 + ar) / 2), (.05, .16, z0 - ar), .006, sym=True)
        E.boite((0, yp + .28, z0 - .03), (l, .6, .05), .01)
        for k in range(9):
            for sg in (1, -1):
                E.m('acier', 0).tour((sg * (b + .01), yp - .05, z0 - .5 - k * 1.2), (sg * 9, yp - .05, z0 - .5 - k * 1.2), [(0, .05), (.03, .05), (.03, .03)], 8)
        for sg in (1, -1):
            E.p('coffre', 'chassis', 2).boite((sg * .85, yp + .45, ar + .06), (.65, 1.0, .07), .01)
            E.p('caisse')
        E.pivot('coffre', (0, yp, ar), (1, 0, 0))
    elif i == 'trailer_fuel_tank':
        mo.citerne(E, z0 - .05, ar + .15, b - .14, yp + .62, .62, 'peinture')
        flancs_plats(E, 'GASÓLEO', b - .135, yp + .62, (z0 + ar) / 2, .28, 'marquage')
    else:
        mo.ridelles(E, z0 - .02, ar + .04, b - .03, yp, .48, 'peinture', 4, 'bois', 2)
        mo.bache(E, z0 - .03, ar + .06, b - .05, yp + .50, h, 4)
        mo.aile(E.p('caisse'), c['voie'] / 2 + .16, c['z'][0], R * 1.12, R, .30, a0=.2, a1=math.pi - .2, bombe=0)
    for sg, cg in ((1, 'g'), (-1, 'd')):
        E.p('fe_' + cg, 'feu_rouge', 1).boite((sg * (b - .25), yp - .14, ar + .02), (.16, .09, .05), .012)
        E.pivot('fe_' + cg, (sg * (b - .25), yp - .14, ar + .02))
    E.p('caisse', 'plaque', 1).rect((0, yp - .14, ar - .02), (-.24, 0, 0), (0, .055, 0))
    return E
