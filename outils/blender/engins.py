# Aéronefs, bateaux, pièces d'artillerie, remorques. Fuselages lissés sur les profils relevés (z depuis le nez, dessus, dessous) ; voilures en plan : corde, flèche, dièdre.
import math

import numpy as np
import cockpits
import equipement as q
import modeles as mo
from tole import Engin, V, douce, M


def fuselage(E, P, n=44, mat='peinture', carre=2.0, piece='caisse', bout=True, garder=None, x=0.0, rond=False):
    """P : [(z, y bas, y haut, demi-largeur, exposant)] ; sections superelliptiques lissées."""
    if rond:
        n = max(n, 56)
    P = np.array([(*p, carre) if len(p) == 4 else p for p in P], float)
    o = P[:, 0].argsort()
    A = P[o]
    if rond:                                                          # nez en ogive : quart d'ellipse entre la pointe et le premier couple
        a, b = A[-1], A[-2]
        cy = (a[1] + a[2]) / 2
        N_ = []
        for t in (.84, .70, .57, .45, .35, .27, .20, .14, .095, .06, .035, .018, .007, .001):
            k = math.sqrt(1 - (1 - t) ** 2)
            N_.append((a[0] + (b[0] - a[0]) * t, cy + (b[1] - cy) * k, cy + (b[2] - cy) * k, b[3] * k, 2 + (b[4] - 2) * t))
        A = np.concatenate([A[:-1], N_])
    zs = []
    for a, b in zip(A[:, 0], A[1:, 0]):
        k = max(1, int(round((b - a) / (.07 if rond and a > A[-1, 0] - 2.2 else max(.12, (A[-1, 0] - A[0, 0]) / 70)))))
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
    prof = [(0, 0), (.006, .24), (.025, .50), (.07, .78), (.15, .96), (.30, 1), (.48, .88), (.70, .55), (.86, .27), (1, .03), (.86, -.17), (.70, -.35), (.48, -.52), (.30, -.60), (.15, -.56), (.07, -.44), (.025, -.28), (.006, -.13)]
    G = []
    for u in np.linspace(0, 1, 9):
        x, z, c, y = x0 + (x1 - x0) * u, z0 + (z1 - z0) * u, c0 + (c1 - c0) * u, y0 + (y1 - y0) * u
        e = ep * c * (1 if u < 1 else .6)
        G.append([((e * b * .8, x, z - c * a) if vertical else (x, y + e * b, z - c * a)) for a, b in prof])
    G = np.array(G)
    E.p(piece, mat, 2)
    n = len(prof)
    F = [(i * n + j, i * n + (j + 1) % n, (i + 1) * n + (j + 1) % n, (i + 1) * n + j) for i in range(len(G) - 1) for j in range(n)] + [tuple((len(G) - 1) * n + j for j in range(n)), tuple(range(n))[::-1]]
    E.poser(G.reshape(-1, 3), F, plein=True, sym=sym and not vertical)
    # charnières des gouvernes : trait en creux figuré par un jonc sombre
    a, b = G[0], G[-1]
    k = lambda g, t: g[7] * (1 - t) + g[9] * t
    E.m('chassis', 0).tube([k(a, .1) + (0, .002, 0) if not vertical else k(a, .1), k(b, .1)], .008, 4, sym=sym and not vertical)
    return G


def train_roue(E, c, x, z, y1, dessus=None, jambes=1, avant=False, fourche=False, piece='caisse'):
    """Jambe de train, compas, fût ; la roue elle-même est posée par le moteur. piece : jambe qui se replie (avions), son pivot en haut."""
    if piece != 'caisse':
        E.pivots[piece] = (x, y1, z)
    R = c['rayon']
    S = np.concatenate(E.L['roue_av'][0])
    a, b = float(S[:, 0].min()), float(S[:, 0].max())                  # flancs du pneu
    e = .05 * R / .33
    if x == 0 and not c.get('voie_av'):                                # roulette unique : fourche à deux bras autour du pneu
        t = max(b, -a) + .030
        E.p(piece, 'jante', 1).cyl((0, y1, z + .04), (0, 2 * R + .10, z + .02), e, n=10)
        E.m('chrome', 1).cyl((0, 2 * R + .16, z + .02), (0, 2 * R + .03, z + .015), e * .75, n=10)
        E.m('jante', 1).boite((0, 2 * R + .045, z), (2 * t + .03, .05, .10), .015)
        for s in (1, -1):
            E.tube([(s * t, 2 * R + .04, z), (s * t, R * 1.4, z - .02), (s * t, R, z)], .020, 8)
        E.m('chrome', 1).cyl((-t - .02, R, z), (t + .02, R, z), .022, n=10)
        return
    if x:                                                             # train principal : la jambe descend à côté de la roue, la fusée la porte
        x -= math.copysign(-a + e + .02, x)
        E.p(piece, 'fonte', 1).cyl((x, R, z), (x + math.copysign(-a + e + .05, x), R, z), .040 * R / .33, n=10)
    else:
        w = c['voie_av'] / 2
        E.p(piece, 'chrome', 1).cyl((-w - .02, R, z), (w + .02, R, z), .030, n=10)
    E.p(piece, 'jante', 1).cyl((x, y1, z + .04), (x, R + .12, z), e, n=10)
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


PIED = {'pylone': .26, 'rail': .20, 'rail2': .20, 'ub16': .22, 'ub32': .22, 'matra': .22}      # hauteur du pylône sous l'aile, m, DÉCLARÉ


def emports(E, c, ailes=(), poutre=None):
    """Pylônes aux abscisses de la fiche, plantés dans l'intrados réel de l'aile. Le jeu y accroche la charge : rien n'est figé dans le maillage. poutre (y, z) : râtelier tubulaire, sans aile."""
    E.emports_ = []
    for mun, sorte, n, x, *_ in c.get('emports') or []:
        if poutre:
            y, z, lg = poutre[0], poutre[1], .9
        else:
            G = next(g for g in ailes if g[0][:, 0].mean() - .02 <= x <= g[-1][:, 0].mean() + .12)
            X = [s[:, 0].mean() for s in G]
            k = min(range(len(G) - 1), key=lambda j: abs((X[j] + X[j + 1]) / 2 - x))
            u = min(1, max(0, (x - X[k]) / (X[k + 1] - X[k])))
            S = G[k] * (1 - u) + G[k + 1] * u                         # profil de l'aile à cette abscisse
            ba, bf = S[:, 2].max(), S[:, 2].min()
            z = ba - .36 * (ba - bf)
            bas = S[S[:, 1] < S[0, 1]]
            y, lg = float(bas[np.argmin(abs(bas[:, 2] - z)), 1]), min(1.5, .55 * (ba - bf))
        if sorte == 'bout':                                           # rail au saumon
            y = float(S[0, 1])
            for sg in (1, -1):
                E.p('caisse', 'jante', 1).boite((sg * (x + .03), y, z), (.09, .08, 1.7), .015)
            E.emports_.append([mun, sorte, n, round(x + .075, 3), round(y, 3), round(z, 3)])
            continue
        h = PIED[sorte]
        for sg in (1, -1):
            a, b = z + lg * .5, z - lg * .5
            E.p('caisse', 'peinture', 1).plaque([(a - .16, y + .05), (a, y - h * .75), (a - .06, y - h + .03), (b + .06, y - h + .03), (b, y - h * .6), (b + .10, y + .05)], .062, 0, sg * x, .018)
            E.m('jante', 1).boite((sg * x, y - h + .02, z), (.09, .04, min(1.1, lg * .8)), .010)                         # poutre d'accrochage
            if sorte == 'pylone':
                for d in (.22, -.22):                                 # quatre bras de calage
                    E.m('acier', 0).tube([(sg * x - .13, y - h - .035, z + d), (sg * x - .04, y - h + .02, z + d), (sg * x + .04, y - h + .02, z + d), (sg * x + .13, y - h - .035, z + d)], .012, 6)
            if sorte == 'rail2':
                E.m('jante', 1).boite((sg * x, y - h - .01, z), (.40, .05, .34), .012)
        E.emports_.append([mun, sorte, n, round(x, 3), round(y - h, 3), round(z, 3)])


def canons_bord(E, k, P, r=.016, lg=.55):
    """Canons fixes : bouches qui sortent d'un carénage. P : bouches côté gauche, doublées à droite ; rangées pour le jeu (arme k)."""
    B = []
    for x, y, z in P:
        for sg in (1, -1):
            E.p('caisse', 'acier', 1).tour((sg * x, y, z - lg), (sg * x, y, 99), [(0, r * 1.5), (lg * .6, r * 1.5), (lg * .62, r), (lg, r), (lg, r * .62), (lg - .10, r * .55), (lg - .10, 0)], 14)
            E.m('chassis', 1).tour((sg * x, y, z - lg * 1.05), (sg * x, y, 99), [(0, r * 2.4), (lg * .42, r * 2.2), (lg * .45, r * 1.5)], 14)
            B.append([round(sg * x, 3), round(y, 3), round(z, 3)])
    E.bouches_ = {**getattr(E, 'bouches_', {}), k: B}


def affiner(P, pas=.09):
    """Sections de verrière resserrées par interpolation lisse (z décroissant)."""
    P = np.array(P, float)
    A = P[P[:, 0].argsort()]
    zs = np.unique(np.concatenate([np.linspace(a, b, max(2, int((b - a) / pas) + 1)) for a, b in zip(A[:, 0], A[1:, 0])]).round(5))
    return np.stack([zs] + [douce(A[:, [0, i]], zs) for i in (1, 2, 3)], 1)[::-1]


def verriere(E, P, n=12, montants=(), base=0.0, mat='verre', ouvre=None):
    """Verrière bulle : [(z, y base, hauteur, demi-largeur)], arceaux aux z donnés. ouvre = (pièce, charnière 'ar' ou 'd' ou 'g', degrés) : tout ce qui suit le premier arceau s'ouvre, le pare-brise reste."""
    P = np.array(P, float)
    if ouvre:
        nom, ch, deg = ouvre
        z_ = montants[0]
        o = P[:, 0].argsort()
        Pm = np.array([z_] + [np.interp(z_, P[o, 0], P[o, i]) for i in (1, 2, 3)])
        av, ar = np.concatenate([P[P[:, 0] > z_ + .01], [Pm]]), np.concatenate([[Pm - (.045, 0, 0, 0)], P[P[:, 0] < z_ - .01]])
        verriere(E, av, n, montants[:1])
        verre, tole = E.L.pop('v_pb'), E.L['caisse']
        E.L['caisse'] = [[], [], [], [], [], 0]
        verriere(E, ar, n, (ar[0, 0] - .02,) + tuple(montants[1:]) + (ar[-1, 0] + .01,))
        lon = np.linspace(0, 1, 9)
        for sg in (1, -1) if ch == 'ar' else (1,) if ch == 'd' else (-1,):      # bas de verrière : longeron doublé, verrou
            E.p('caisse', 'chassis', 0).tube([(sg * (np.interp(t, np.linspace(0, 1, len(ar)), ar[:, 3]) - .03), np.interp(t, np.linspace(0, 1, len(ar)), ar[:, 1]) + .012, ar[0, 0] + (ar[-1, 0] - ar[0, 0]) * t) for t in lon], .012, 5)
        E.L[nom], E.L['caisse'] = E.L['caisse'], tole
        E.L[{'porte_avg': 'v_avg', 'porte_avd': 'v_avd'}[nom]], E.L['v_pb'] = E.L.pop('v_pb'), verre
        E.suit_ = dict(getattr(E, 'suit_', {}), **{'v_' + nom[6:]: nom})
        a, b = ar[0], ar[-1]
        if ch == 'ar':                                                # articulation arrière, au-dessus de l'arête dorsale s'il y en a une
            dos = max((peau_(E, k)(0, b[0] - .12) for k in range(len(E.formes)) if E.formes[k](b[0] - .12)[0] < b[1] + b[2]), default=b[1])
            y_ = max(b[1] + .03, min(dos + .02, b[1] + b[2]))
            E.pivot(nom, (0, y_ + (a[1] - y_) * (.15 if E.id == 'su22' else .5), b[0] - .03), (1, 0, 0))
        else:                                                         # charnière latérale : au point haut du longeron
            k_ = -1 if ch == 'd' else 1                               # axe horizontal, les arceaux restent dans leur plan ; il passe au point bas du longeron, qui s'écarte donc de la cuve
            E.pivot(nom, (k_ * (ar[:, 3].max() + .02), min(a[1], b[1]) + .10, (a[0] + b[0]) / 2), (0, 0, 1))
        E.courses_ = dict(getattr(E, 'courses_', {}), **{nom: deg})
        E.dehors_ = dict(getattr(E, 'dehors_', {}), **{nom: (0, 1, 0)})
        return
    G = np.array([[(w * math.cos(a), yb + h * math.sin(a) ** .85, z) for a in np.linspace(0, math.pi, n)] for z, yb, h, w in P])
    ref = V(0, P[:, 1].mean() - .3, P[:, 0].mean())
    E.p('v_pb', mat, 2).nappe(G, ref=ref)
    E.pivot('v_pb', ref)
    o = P[:, 0].argsort()
    for z in montants:
        yb, h, w = (float(np.interp(z, P[o, 0], P[o, i])) for i in (1, 2, 3))
        E.p('caisse', 'peinture', 1).tube([(w * 1.01 * math.cos(a), yb + h * 1.01 * math.sin(a) ** .85, z) for a in np.linspace(0, math.pi, n)], .022, 5)
    E.p('caisse', 'peinture', 1).tube([(w, yb, z) for z, yb, h, w in P], .022, 5, sym=True)


def peau(E):
    """y du dessus du fuselage principal, en (x, z)."""
    def haut(x, z):
        a, b, w, e = E.formes[0](z)
        return (a + b) / 2 + (b - a) / 2 * max(0.0, 1 - min(1, abs(x) / max(w, 1e-3)) ** e) ** (1 / e)
    return haut


def peau_(E, k):
    """Même chose pour le fuselage k."""
    f = E.formes[k]
    def haut(x, z):
        a, b, w, e = f(z)
        return (a + b) / 2 + (b - a) / 2 * max(0.0, 1 - min(1, abs(x) / max(w, 1e-3)) ** e) ** (1 / e)
    return haut


def ouvrir_poste(E, P, c, k, zs, bas, armement, montants, ouvre, planche=True):
    """Verrière posée exactement sur la peau, fuselage ouvert dessous, poste complet. bas : hanches sous la lèvre ; le siège du catalogue est mis à la vraie place."""
    P = affiner(P)
    o = P[:, 0].argsort()
    H = peau(E)
    P = np.array([(z, H(w * .985, z) - .004, max(.02, y + h - H(w * .985, z) + .004), w) for z, y, h, w in P])
    w = lambda z: float(np.interp(z, P[o, 0], P[o, 3])) - .012
    toit = min(float(np.interp(z, P[o, 0], P[o, 1] + P[o, 2])) for z in (zs - .14, zs - .26))
    s = (0.0, min(H(w(zs), zs) - bas, toit - .96), zs)                # le repose-tête et la poignée tiennent sous la verrière
    E.sieges_ = {**getattr(E, 'sieges_', {}), k: [round(float(v), 3) for v in s]}
    c['sieges'][k] = list(E.sieges_[k])
    E.toit_ = float((P[:, 1] + P[:, 2]).max()) + .05
    cockpits.chasse(E, H, w, s, float(P[:, 0].min()), armement, planche_=planche)
    verriere(E, P, 21, montants, ouvre=ouvre)
    z, l = float(P[0, 0]), float(P[0, 3])
    E.p('caisse', 'peinture', 1).tube([(x, H(x, z) + .006, z) for x in np.linspace(l, -l, 13)], .022, 8)      # pied du pare-brise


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
    """Cocarde : retenue ici, décalquée sur la tôle finie par details.volant_ (étoile rouge, ou anneaux)."""
    E.cocardes_ = getattr(E, 'cocardes_', []) + [(sg, y, z, r, sorte) for sg in ((1, -1) if sym else (1,))]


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
        G = [(nez - .06, .70, .12, .20), (nez - .10, .71, .22, .33), (nez - .18, .74, .38, .46), (nez - .30, .78, .55, .57), (nez - .50, .84, .77, .67), (nez - .75, .90, .95, .74), (nez - 1.35, .98, 1.12, .79), (nez - 2.0, 1.0, 1.14, .79), (nez - 2.6, 1.02, 1.05, .76)]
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
            E.m('jante', 1).tube([(sg * .42, 1.05, c['z'][1] + 1.38), (sg * w, R + .05, c['z'][1])], .03, 12)      # triangle avant sur la cabine, jambe à amortisseur sous la poutre
            E.tube([(sg * .20, 1.38, c['z'][1] + .12), (sg * w, R + .05, c['z'][1])], .035, 12)
            E.tube([(sg * .20, 1.38, c['z'][1] + .12), (sg * w * .55, (1.38 + R) / 2 + .03, c['z'][1] + .05)], .048, 12)
        train_roue(E, c, 0, c['z'][0], .7)
        E.p('caisse', 'acier', 1).tube([(0, 1.70, nez - 7.9), (.0, 1.05, nez - 8.0), (0, .98, nez - 8.3)], .015, 5)
        S[:] = [[x_, 1.12, z_] for x_, z_ in ((.36, nez - 1.36), (-.36, nez - 1.36), (.48, nez - 2.20), (.16, nez - 2.20), (-.16, nez - 2.20), (-.48, nez - 2.20))]      # deux devant, quatre sur la banquette
        E.sieges_ = dict(enumerate(S))
        H = peau_(E, 1)
        w_ = lambda z: float(np.interp(z, [g[0] for g in G[::-1]], [g[3] for g in G[::-1]])) - .05
        Zs = np.linspace(nez - 2.50, nez - .55, 19)
        cockpits.cuve(E, H, w_, Zs, .66, cockpits.flanc(E, 1), 'interieur')
        for zz, d in ((nez - 2.50, 1), (nez - .55, -1)):
            E.p('interieur', 'interieur', 1).poser([(-w_(zz), .66, zz), (w_(zz), .66, zz), (w_(zz), H(w_(zz), zz), zz), (-w_(zz), H(w_(zz), zz), zz)], [(0, 1, 2, 3)], ref=(0, .9, zz - d))
        G = [(z_, H(w0_ * .985, z_) - .004, y_ + h_ - H(w0_ * .985, z_) + .004, w0_) for z_, y_, h_, w0_ in ((g_[0], g_[1], g_[2], min(g_[3], E.formes[1](g_[0])[2] * .955)) for g_ in affiner(G))]      # le verre descend jusqu'à la peau
        verriere(E, G, 29, (nez - .75, nez - 1.42, nez - 2.05, nez - 2.58))
        z_, y_, h_, w0_ = G[0]
        E.p('caisse', 'peinture', 1).tube([(x_, H(x_, z_) + .008, z_) for x_ in np.linspace(w0_, -w0_, 13)], .022, 10)      # pied de bulle
        z_, y_, h_, w0_ = G[-1]
        a_, b_, wf_, ef_ = E.formes[0](nez - 2.57)
        col = []
        for t in np.linspace(0, math.pi, 29):                         # collerette : de l'arceau arrière au couple du fuselage
            p_ = V(w0_ * math.cos(t), y_ + h_ * math.sin(t) ** .85, z_)
            q_ = V(wf_ * math.copysign(abs(math.cos(t)) ** (2 / ef_), math.cos(t)), max(y_, (a_ + b_) / 2 + (b_ - a_) / 2 * math.sin(t) ** (2 / ef_)), nez - 2.57)
            col.append([p_ + V(math.cos(t), math.sin(t), 0) * .006, (p_ + q_) / 2 + V(math.cos(t), math.sin(t), 0) * .012, q_ + V(0, 0, -.03)])
        E.p('caisse', 'peinture', 2).nappe(np.array(col), ref=(0, 1.3, nez - 2.6), fin=False)
        E.p('caisse', 'peinture', 1).tube([(0, .74, nez - .06), (0, 1.33, nez - .30), (0, 1.86, nez - .75), (0, 2.11, nez - 1.35), (0, 2.15, nez - 2.0)], .02, 5)
        cockpits.cabine(E, S[:2], .66, plafond=False, k=1, demi=.50)
        E.p('interieur', 'jante', 1).boite((0, .86, S[2][2] + .02), (1.24, .38, .40), .02)                      # banquette arrière sur son coffre
        for k in range(3):
            E.m('bache', 1).boite(((k - 1) * .44, 1.095, S[2][2] + .03), (.42, .075, .44), .025)
            E.boite(((k - 1) * .44, 1.40, S[2][2] - .20), (.42, .50, .07), .025, tourne=q.rx(-.10))
        # canon de 20 mm latéral
        q.canon(E, (.95, 1.05, nez - 1.9), 1.6, .028, .018, manchon=(.0, .3, .04))
        E.p('canon', 'chassis', 1).boite((.95, 1.03, nez - 2.15), (.14, .18, .7), .02)
        E.p('tourelle', 'fonte', 1).cyl((.95, .66, nez - 2.0), (.95, .98, nez - 2.0), .045, .035, 12)
        E.m('jante', 1).boite((.95, 1.0, nez - 2.0), (.20, .05, .16), .012)
        E.pivot('tourelle', (.95, .9, nez - 2.0), (0, 1, 0))
        E.pivot('canon', (.95, 1.05, nez - 2.0), (1, 0, 0))
        E.p('tourelle', 'chassis', 1).cyl((.9, .55, nez - 2.0), (.9, 1.0, nez - 2.0), .05, n=8)
        E.pivot('tourelle', (.9, .8, nez - 2.0), (0, 1, 0))
        etoile(E, .64, 1.45, nez - 3.15, .17, sorte='orange')
    elif i == 'sa330_puma':
        nez = Z(0)
        fuselage(E, [(nez, 1.25, 1.55, .12, 2), (nez - .25, .85, 1.95, .55, 2.3), (nez - .9, .62, 2.40, .85, 2.7), (nez - 1.9, .55, 3.05, .90, 3.6), (nez - 2.5, .55, 3.10, .90, 3.8), (nez - 7.2, .55, 3.10, .90, 3.8), (nez - 8.4, .95, 3.10, .80, 3.0), (nez - 9.6, 1.75, 3.12, .50, 2.4), (nez - 13.0, 2.25, 3.10, .24, 2.2), (nez - 13.6, 2.35, 3.10, .16, 2.2)], 40, rond=True)
        fuselage(E, [(nez - 2.3, 3.0, 3.35, .30, 2.4), (nez - 2.9, 3.0, 3.72, .66, 2.8), (nez - 4.2, 3.0, 3.95, .70, 3), (nez - 5.6, 3.0, 4.10, .60, 2.6), (nez - 7.6, 3.0, 3.70, .45, 2.4), (nez - 8.8, 3.0, 3.15, .25, 2.2)], 16)
        for sg in (1, -1):
            E.p('caisse', 'chassis', 1).tour((sg * .34, 3.45, nez - 2.55), (sg * .34, 3.45, nez + 9), [(-.4, .2), (.05, .26), (.08, .22), (-.1, .16), (-.12, 0)], 16)
            E.m('acier', 1).cyl((sg * .45, 3.62, nez - 5.2), (sg * .85, 3.70, nez - 5.45), .22, .24, 14)
        cockpits.habiller(E, nez - .50, nez - 7.4, .98, fond=(False, True))
        for sg in (1, -1):
            pare_brise(E, sg, nez, .060, .53, 1.93, 2.50)
            quart(E, sg, nez - 1.30, 2.12, .185, .34)
            vitres_nez(E, [((sg * .52, 1.22, nez - .40), (.20, .17))], (0, -.25, 1))
        baies(E, .905, [(nez - 1.92, 2.08, .27, .36)], (nez, 0))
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
        places(E, S, 2, .98)
        bancs(E, c, [(sg * .24, nez - 3.35 - .50 * k) for k in range(8) for sg in (1, -1)], .98, 'axe')
        etoile(E, .50, 2.42, nez - 9.6, .28, sorte='orange')
        flancs_plats(E, '137', .32, 2.72, nez - 11.6, .30, 'marquage')
    elif i == 'mi8_hip':
        nez = Z(0)
        fuselage(E, [(nez, 1.35, 1.75, .15, 2), (nez - 1.1, .55, 2.85, 1.10, 2.4), (nez - 2.2, .48, 3.05, 1.25, 2.6), (nez - 8.2, .48, 3.05, 1.25, 2.6), (nez - 9.6, .85, 3.05, 1.0, 2.4), (nez - 11.0, 1.95, 3.05, .55, 2.1), (nez - 16.0, 2.55, 3.10, .26, 2), (nez - 17.0, 2.7, 3.2, .18, 2)], 40, rond=True)
        fuselage(E, [(nez - 2.4, 2.9, 3.55, .55, 2.5), (nez - 3.2, 2.9, 3.85, .80, 2.8), (nez - 5.5, 2.9, 3.95, .75, 2.8), (nez - 7.8, 2.9, 3.6, .5, 2.4), (nez - 9.2, 2.9, 3.1, .25, 2.2)], 16)
        for sg in (1, -1):
            E.p('caisse', 'chassis', 1).tour((sg * .36, 3.40, nez - 2.35), (sg * .36, 3.40, nez + 9), [(-.4, .2), (.03, .30), (.06, .27), (-.05, .2), (-.02, .06), (.1, 0)], 16)
            E.m('acier', 1).cyl((sg * .55, 3.42, nez - 4.9), (sg * 1.0, 3.45, nez - 5.0), .20, .22, 14)
            fz = c['z'][1]
            E.p('caisse', 'peinture', 2).tour((sg * 1.42, 1.15, fz + 2.6), (sg * 1.42, 1.15, -99), [(0, .05), (.15, .25), (.4, .33), (2.4, .33), (2.8, .2), (2.9, 0)], 14)
        for sg in (1, -1):                                             # râtelier : deux poutres, contrefiches, pylônes
            for d in (.32, -.32):
                E.p('caisse', 'jante', 1).tube([(sg * 1.18, 1.92, fz + 1.35 + d), (sg * 2.72, 1.80, fz + 1.35 + d)], .035, 12)
                E.tube([(sg * 1.20, 2.50, fz + 1.35 + d), (sg * 2.20, 1.86, fz + 1.35 + d)], .024, 10)
            E.tube([(sg * 2.70, 1.80, fz + 1.70), (sg * 2.70, 1.80, fz + 1.00)], .030, 10)
        emports(E, c, poutre=(1.84, fz + 1.35))
        cockpits.habiller(E, nez - .28, nez - 8.3, 1.18, fond=(False, True))
        for sg in (1, -1):
            pare_brise(E, sg, nez, .060, .60, 1.90, 2.50)
            quart(E, sg, nez - .92, 2.10, .15, .34)
            vitres_nez(E, [((sg * .40, 1.36, nez - .16), (.29, .23))], (0, -.10, 1))
        baies(E, 1.23, [(nez - 1.55, 2.05, .40, .40)], (nez, 0))
        baies(E, 1.25, [(nez - 2.75, 2.05, .19, .19)], (nez, 0))
        hublots(E, 1.255, [nez - 3.75 - .95 * k for k in range(5)], 2.05, .20)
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
        places(E, S, 2, 1.18)
        bancs(E, c, [(sg * .90, nez - 3.45 - .465 * k) for k in range(len(S) // 2 - 1) for sg in (1, -1)], 1.18, 'mur')
        etoile(E, .50, 2.55, nez - 10.9, .33)
        flancs_plats(E, '45', 1.0, 2.4, nez - 9.3, .42, 'feu_orange')
    else:                                                               # Mi-24
        nez = Z(0)
        fuselage(E, [(nez, 1.45, 1.75, .12, 2), (nez - .4, 1.05, 1.95, .48, 2.4), (nez - 1.5, .85, 2.10, .62, 3), (nez - 3.0, .80, 2.35, .74, 3), (nez - 4.0, .80, 2.95, .85, 3.4), (nez - 7.4, .80, 2.98, .85, 3.4), (nez - 8.6, 1.05, 2.98, .72, 2.8), (nez - 10.2, 1.75, 2.98, .48, 2.4), (nez - 14.2, 2.35, 2.98, .22, 2.1), (nez - 15.6, 2.5, 3.05, .14, 2)], 40, rond=True)
        fuselage(E, [(nez - 2.9, 2.75, 3.15, .45, 2.5), (nez - 3.4, 2.75, 3.60, .72, 2.8), (nez - 6.0, 2.75, 3.75, .70, 2.8), (nez - 8.6, 2.75, 3.45, .42, 2.4), (nez - 10.4, 2.75, 2.98, .2, 2.2)], 16)
        # deux verrières en tandem
        def bulle(z0, y0, hh, ww, lg, o_, n_):
            P = [(z0 + .02, y0, .05, ww * .35), (z0 - lg * .18, y0 + .02, hh * .62, ww * .8), (z0 - lg * .42, y0 + .05, hh * .96, ww), (z0 - lg * .72, y0 + .08, hh, ww), (z0 - lg, y0 + .10, hh * .72, ww * .85)]
            ouvrir_poste(E, P, c, n_, z0 - lg * .70, .28, 'est', (z0 - lg * .42, z0 - lg * .72), o_)
        bulle(nez - 1.95, 2.12, .64, .56, 1.55, None, 0)      # portière droite : ouvrants.py ; pilote derrière, plus haut ; tireur devant
        bulle(nez - .55, 1.88, .62, .52, 1.45, ('porte_avd', 'd', 80), 1)
        for sg in (1, -1):
            E.p('caisse', 'chassis', 1).tour((sg * .38, 3.32, nez - 2.85), (sg * .38, 3.32, nez + 9), [(-.4, .2), (.03, .28), (.06, .25), (-.05, .2), (-.02, .07), (.1, 0)], 16)
            E.m('acier', 1).cyl((sg * .5, 3.32, nez - 5.3), (sg * .98, 3.36, nez - 5.4), .19, .21, 14)
        cockpits.habiller(E, nez - 3.95, nez - 7.3, 1.22)
        bancs(E, c, [(sg * .24, nez - 4.35 - .60 * k) for k in range(4) for sg in (1, -1)], 1.22, 'axe')
        baies(E, .86, [(nez - 4.35 - .72 * k, 2.35, .24, .19) for k in range(4)], (nez, 0))
        # moignons : pylônes seuls, le jeu y accroche paniers et missiles
        emports(E, c, [aile(E, .7, nez - 5.7, 1.45, 3.25, nez - 6.05, .95, 2.30, 1.55, .12)])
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
        etoile(E, .62, 2.35, nez - 9.0, .33)
        flancs_plats(E, '32', .78, 2.45, nez - 7.85, .42, 'feu_orange')
    for sg, cg, m in ((1, 'g', 'feu_rouge'), (-1, 'd', 'feu_orange')):
        p = V(sg * (E.fus(0)[2] + .02 if hasattr(E, 'fus') else .8), 1.6 if i != 'alouette_3' else 1.0, 0)
        from mathutils.bvhtree import BVHTree
        L_ = E.L['caisse']
        B_ = BVHTree.FromPolygons(np.concatenate(L_[0]).tolist(), [tuple(int(k) for k in f) for f in L_[1]])
        for y_, z_ in ((1.75, c['z'][1] + .4), (1.4, c['z'][1] + .4), (1.4, c['z'][1] + 1.2)):      # feu vissé sur le flanc
            g = B_.ray_cast((sg * 9., y_, z_), (-sg, 0, 0))[0]
            if g is not None and g[0] * sg > .2:
                p = V(g[0] + sg * .02, y_, z_)
                break
        E.p('fe_' + cg, m, 1).boite(p, (.05, .05, .08), .015)
        E.pivot('fe_' + cg, p)
    p = V(0, E_bas(E, c['z'][0] + .6), c['z'][0] + .6)
    E.p('ph_g', 'phare', 1).tour(p, p + (0, -.6, 1), [(-.02, .10), (.04, .09), (.07, .04), (.075, 0)], 12)
    E.pivot('ph_g', p)
    return E


def E_bas(E, z):
    return max(.45, E.fus(z)[0])


def coin_rond(a, b, r, n=6, trap=0.0):
    """Contour de baie : demi-largeurs a et b, coins de rayon r ; trap > 0 rétrécit le haut."""
    r = min(r, a * .98, b * .98)
    P = [(cx + r * math.cos(t), cy + r * math.sin(t)) for cx, cy, t0 in ((a - r, b - r, 0), (r - a, b - r, 90), (r - a, r - b, 180), (a - r, r - b, 270)) for t in np.radians(np.linspace(t0, t0 + 90, n + 1))]
    P = [p for p, q_ in zip(P, P[1:] + P[:1]) if math.hypot(p[0] - q_[0], p[1] - q_[1]) > 1e-5]
    return [(x * (1 - trap * (y / b * .5 + .5)), y) for x, y in P]


def vitrage(E, piece, c, u, v, contour, tole=False):
    """Vitre sertie dans la tôle. contour convexe dans le plan (c, u, v), u × v vers le dehors. La tôle et le garnissage sont percés ; le verre, galbé comme la peau, est en retrait et passe
    derrière le bord du trou ; un joint de caoutchouc à deux lèvres recouvre à la fois la tôle et le verre ; un tableau ferme la baie jusqu'au garnissage. tole : encadrement peint riveté."""
    from mathutils.bvhtree import BVHTree
    c, u, v = V(*c), V(*u), V(*v)
    n = np.cross(u, v)
    if not hasattr(E, 'nue_'):                                        # la peau telle qu'elle était avant le premier trou
        L = E.L['caisse']
        F = [tuple(int(i) for i in f) for f, m in zip(L[1], L[2]) if m in (M['peinture'], M['peinture2'])]
        E.nue_ = BVHTree.FromPolygons(np.concatenate(L[0]).tolist(), F)
    def sur(x, y):
        """Point de la peau au droit de (x, y), et sa normale."""
        g = E.nue_.ray_cast((c + u * x + v * y + n * 1.2).tolist(), (-n).tolist(), 3.0)
        if g[0] is None:
            return c + u * x + v * y, n
        m = V(*g[1])
        return V(*g[0]), m if m @ n > 0 else -m
    # contour serré, longueur régulière
    C = []
    P = [V(*p) for p in contour]
    for p, q_ in zip(P, P[1:] + P[:1]):
        k = max(1, int(np.linalg.norm(q_ - p) / .045))
        C += [p + (q_ - p) * i / k for i in range(k)]
    C = np.array(C)
    t = np.roll(C, -1, 0) - np.roll(C, 1, 0)
    t /= np.maximum(np.linalg.norm(t, axis=1, keepdims=True), 1e-9)
    N2 = np.stack([t[:, 1], -t[:, 0]], 1)
    if ((C - C.mean(0)) * N2).sum() < 0:
        N2 = -N2
    B = [sur(*p) for p in C]
    S0 = np.array([p for p, _ in B])
    Nn = np.array([m for _, m in B])
    Nn = (Nn + np.roll(Nn, 1, 0) + np.roll(Nn, -1, 0) + np.roll(Nn, 2, 0) + np.roll(Nn, -2, 0))
    Nn /= np.linalg.norm(Nn, axis=1, keepdims=True)
    De = N2[:, :1] * u + N2[:, 1:] * v                                # vers l'extérieur du contour, couché sur la peau
    De = De - (De * Nn).sum(1, keepdims=True) * Nn
    De /= np.linalg.norm(De, axis=1, keepdims=True)
    h = (S0 - c) @ n
    cockpits.trouer(E, [tuple(p) for p in C], c, u, v, (float(h.min()) - .13, float(h.max()) + .06), ('caisse', 'interieur'), {M[k] for k in ('peinture', 'peinture2', 'garniture')})
    anneau = lambda prof: np.array([[S0[i] + De[i] * d + Nn[i] * e for d, e in prof] for i in list(range(len(C))) + [0]])
    ref = S0.mean(0)
    # verre : bord 10 mm derrière la tôle, 14 mm au-delà du trou
    G = [S0 + De * .014 - Nn * .010]
    m = C.mean(0)
    for k in (.80, .55, .28, .001):
        R = [sur(*(m + (p - m) * k)) for p in C]
        G.append(np.array([p - q_ * .010 for p, q_ in R]))
    G = np.array(G)
    G = np.concatenate([G, G[:, :1]], 1)
    E.p(piece, 'verre', 2).nappe(G, ref=ref - n, fin=False)
    if piece not in E.pivots:
        E.pivot(piece, tuple(ref))
    E.p('caisse', 'ebonite', 1).nappe(anneau([(.019, .0005), (.017, .0055), (.009, .0085), (.001, .0070), (-.006, .0075), (-.013, .0030), (-.016, -.0085), (-.010, -.0165), (.012, -.0165)]), ref=ref - n, fin=False)      # joint
    E.p('caisse', 'plastique', 1).nappe(anneau([(.002, -.0165), (.004, -.040), (.004, -.082)]), ref=ref + n * 9, fin=False)      # tableau
    E.p('interieur', 'plastique', 0).nappe(anneau([(.003, -.086), (.003, -.092), (.030, -.092), (.032, -.078)]), ref=ref + n * 9, fin=False)      # encadrement côté cabine
    if tole:
        E.p('caisse', 'peinture', 1).nappe(anneau([(.018, .0012), (.019, .0040), (.050, .0040), (.052, .0004)]), ref=ref - n, fin=False)
        for i in range(0, len(C), 2):
            p = S0[i] + De[i] * .035 + Nn[i] * .0040
            E.m('peinture', 0).tour(p, p + Nn[i], [(0, .0045), (.0012, .0036), (.0018, 0)], 6)


def vitres_nez(E, L, n):
    """Pare-brise du nez. L : [((x, y, z), contour ou (a, b))] ; chaque panneau est orienté selon la peau à cet endroit."""
    from mathutils.bvhtree import BVHTree
    f = E.formes[0]
    for (x, y, z), K in L:
        def dedans(p):
            a, b, w, e = f(p[2])
            return (abs(p[0]) / max(w, 1e-3)) ** e + (abs(p[1] - (a + b) / 2) / max((b - a) / 2, 1e-3)) ** e
        nn = V(x * 1.1, n[1], n[2])
        nn /= np.linalg.norm(nn)
        p = V(x, y, z)
        t = 2.5
        while t > -2.5 and dedans(p + nn * t) >= 1:
            t -= .01
        c = p + nn * t
        g = V(*[dedans(c + d) - dedans(c - d) for d in np.eye(3) * .06])      # normale vraie de la peau
        g /= np.linalg.norm(g)
        u = np.cross((0, 1, 0), g)
        u /= np.linalg.norm(u)
        vitrage(E, 'v_pb', c, u, np.cross(g, u), coin_rond(*K, .07) if not isinstance(K[0], (tuple, list)) else K, tole=True)


def pare_brise(E, sg, nez, x0, x1, y0, y1):
    """Une moitié de pare-brise, dessinée de face : montant central commun, bord extérieur qui se resserre vers le haut."""
    c = V(sg * (x0 + x1) / 2, (y0 + y1) / 2, nez - .6)
    a, b = (x1 - x0) / 2, (y1 - y0) / 2
    K = [((x * sg - max(0, x * sg / a) * .10 * a * (y / b + 1)) * sg, y) for x, y in coin_rond(a, b, .06)]
    vitrage(E, 'v_pb', c, (1, 0, 0), (0, 1, 0), K, tole=True)


def quart(E, sg, z, y, a, b):
    """Glace latérale avant, dessinée de profil."""
    K = coin_rond(a, b, .06, trap=.12)
    vitrage(E, 'v_pb', (sg * bord(E, z, y), y, z), (0, 0, -sg), (0, 1, 0), K, tole=True)


def baies(E, x, L, _):
    for z, y, a, b in L:
        for sg, cg in ((1, 'g'), (-1, 'd')):
            E.baies_ = getattr(E, 'baies_', []) + [(V(sg * bord(E, z, y), y, z), sg, a, b)]
            vitrage(E, 'v_' + cg, E.baies_[-1][0], (0, 0, -sg), (0, 1, 0), coin_rond(a, b, min(a, b) * .36))


def hublots(E, x, Zs, y, r):
    for z in Zs:
        for sg, cg in ((1, 'g'), (-1, 'd')):
            vitrage(E, 'v_' + cg, (sg * bord(E, z, y), y, z), (0, 0, -sg), (0, 1, 0), [(r * math.cos(t), r * math.sin(t)) for t in np.linspace(0, 2 * math.pi, 28, endpoint=False)])


def porte_glissante(E, x, z0, z1, y0, y1, un=False):
    for sg in ((1,) if un else (1, -1)):
        for y in (y1 + .05,):                                         # glissière posée sur la peau (le cadre et la poignée viennent avec l'ouvrant)
            G = [(sg * (bord(E, z, y) + .014), y, z) for z in np.linspace(z0 + .05, z1 - abs(z0 - z1) * .9, 14)]
            E.p('caisse', 'acier', 0).tube(G, .012, 10)
            for g in G[1::4]:
                E.boite((g[0] - sg * .008, y, g[2]), (.022, .034, .05), .004)


def bancs(E, c, L, sol, dos):
    """Bancs de troupe : L = [(x, z)] ; dos = 'mur' (assis le long des flancs) ou 'axe' (dos à dos au milieu). Met les sièges du catalogue à leur vraie place."""
    y = sol + .42
    S = c['sieges']
    S[2:] = [[x, y, z] for x, z in L]
    E.sieges_ = dict(enumerate(S))
    for x, z in L:
        sg = (1 if x > 0 else -1) * (1 if dos == 'mur' else -1)
        E.p('interieur', 'bache', 1).boite((x, y - .02, z), (.42, .04, .46), .014)
        E.boite((x + sg * .205, y + .30, z), (.035, .52, .45), .014)
        E.m('acier', 0)
        for d in (-.21, .21):
            E.tube([(x - sg * .19, sol, z + d), (x - sg * .19, y - .03, z + d), (x + sg * .20, y - .03, z + d), (x + sg * .21, y + .56, z + d)], .012, 8)
        E.m('mousse', 0)
        for d in (-.10, .10):                                         # sangles
            E.boite((x + sg * .18, y + .28, z + d), (.008, .46, .035), .002)
        E.boite((x + sg * .02, y + .006, z), (.045, .008, .44), .002)


def places(E, S, pilotes=2, sol=None, voilure=False):
    cockpits.cabine(E, S[:pilotes], sol, voilure)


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
        P = [(z0, y0, .03, ww * .25), (z0 - lg * .18, y0 + .02, hh * .55, ww * .8), (z0 - lg * .38, y0 + .05, hh * .92, ww), (z0 - lg * .62, y0 + .08, hh, ww), (z0 - lg * .82, y0 + .10, hh * .92, ww * .95), (z0 - lg, y0 + .12, hh * .70, ww * .80)]
        zs_ = z0 - lg * .70
        ouvrir_poste(E, P, c, 0, zs_, .28, 'est' if i in ('mig21_bis', 'mig23_mf', 'su22') else 'ouest', [z0 - lg * k for k in mont], ('porte_avg', 'd' if i in ('mig21_bis', 'impala_mk2') else 'ar', 78 if i in ('mig21_bis', 'impala_mk2') else 42))      # charnières : MiG-21bis et MB-326 basculent à droite, les autres vers l'arrière
    def entree(z, y, r):
        E.p('caisse', 'acier', 1).tour((0, y, z), (0, y, z - 9), [(.02, r * 1.0), (0, r * .97), (.06, r * .90), (.9, r * .86), (.9, 0)], 40)
    if i == 'mig21_bis':
        fuselage(E, [(Z(.55), 1.38, 2.32, .47), (Z(2.0), 1.18, 2.42, .60), (Z(4.0), 1.12, 2.50, .65), (Z(8.5), 1.10, 2.52, .67), (Z(11.0), 1.12, 2.52, .66), (Z(13.2), 1.25, 2.50, .60)], 40, bout=False)
        fuselage(E, [(Z(4.72), 2.20, 2.93, .33, 2.3), (Z(5.4), 2.15, 2.96, .34, 2.4), (Z(8.0), 2.10, 2.88, .30, 2.4), (Z(10.6), 2.10, 2.74, .20, 2.2), (Z(12.6), 2.20, 2.55, .08)], 30)      # épine dorsale, dans le fil de la verrière
        entree(Z(.55), 1.85, .47)
        E.p('caisse', 'chassis', 1).tour((0, 1.85, Z(-.35)), (0, 1.85, -99), [(0, 0), (.9, .24), (1.6, .30)], 18)
        E.m('acier', 1).cyl((0, 2.45, Z(1.8)), (0, 2.42, Z(-1.2)), .025, .012, 6)
        cockpit(Z(2.75), 2.38, 1.95, .62, .42, (.32,))
        emports(E, c, [aile(E, .55, Z(5.5), 5.4, e2, Z(10.4), .30, 1.85, 1.75, .045)])
        canons_bord(E, 0, [(.028, 1.03, Z(5.6))], .015, .7)
        aile(E, .5, Z(11.3), 1.8, 1.86, Z(12.9), .75, 1.75, 1.75, .045)
        aile(E, 2.45, Z(9.7), 3.9, 4.0, Z(12.9), 1.35, 0, 0, .05, vertical=True)
        aile(E, 1.25, Z(9.7), 2.4, .80, Z(10.8), 1.4, 0, 0, .05, vertical=True)
        tuyere(Z(13.2), 1.88, .48)
        etoile(E, .67, 2.0, Z(12.0), .32)
        flancs_plats(E, 'C340' if False else '64', .655, 2.05, Z(3.8), .5, 'feu_rouge')
        yn, ym = 1.25, 1.75
    elif i in ('mig23_mf', 'su22'):
        su = i == 'su22'
        if su:
            fuselage(E, [(Z(1.2), 1.72, 2.62, .46), (Z(3.0), 1.52, 2.80, .64), (Z(5.0), 1.45, 2.88, .75), (Z(12.0), 1.42, 2.94, .79), (Z(17.2), 1.62, 2.92, .62)], 40, bout=False)
            fuselage(E, [(Z(6.47), 2.45, 3.27, .36, 2.3), (Z(7.4), 2.40, 3.28, .36, 2.4), (Z(11.0), 2.40, 3.18, .30, 2.4), (Z(14.6), 2.45, 3.00, .12)], 30)
            entree(Z(1.2), 2.17, .46)
            E.p('caisse', 'chassis', 1).tour((0, 2.17, Z(.35)), (0, 2.17, -99), [(0, 0), (.8, .22), (1.6, .28)], 18)
            E.m('acier', 1).cyl((.12, 2.70, Z(1.8)), (.12, 2.68, Z(-.0)), .025, .012, 6)
            cockpit(Z(4.3), 2.72, 2.15, .66, .45, (.32,))
            y0 = 2.0
            emports(E, c, [aile(E, .7, Z(6.6), 5.6, 3.4, Z(9.4), 3.0, y0, y0, .055), aile(E, 3.35, Z(9.6), 2.6, e2, Z(10.9), 1.1, y0, y0 - .1, .055)])
            canons_bord(E, 0, [(.86, y0, Z(6.0))], .019, 1.1)
            aile(E, .6, Z(14.8), 1.9, 2.3, Z(16.6), 1.0, 1.95, 1.95, .05)
            aile(E, 2.9, Z(12.9), 4.4, 5.0, Z(16.8), 1.6, 0, 0, .05, vertical=True)
            tuyere(Z(17.2), 2.27, .52)
            etoile(E, .77, 2.45, Z(15.2), .34)
            flancs_plats(E, '07', .77, 2.55, Z(6.2), .5, 'feu_orange')
        else:
            fuselage(E, [(Z(0), 1.88, 1.92, .02), (Z(1.2), 1.62, 2.24, .30), (Z(3.0), 1.42, 2.62, .52), (Z(5.2), 1.38, 2.95, .60), (Z(6.4), 1.38, 3.05, .66, 2.4), (Z(11.0), 1.35, 3.00, .74, 2.6), (Z(15.4), 1.52, 2.72, .60)], 40, bout=False)
            for sg in (1, -1):
                E.p('caisse', 'peinture', 2).poser(np.concatenate([[(sg * x, y, z) for x, y in ((.60, 1.55), (1.12, 1.55), (1.12, 2.62), (.60, 2.62))] for z in (Z(5.1), Z(8.2), Z(11.0))]) - [(0, 0, 0)] * 8 + [(0, 0, 0)] * 4 if False else [(sg * x, y, z) for z, k in ((Z(5.1), 1), (Z(8.2), 1), (Z(11.0), .72)) for x, y in ((.58, 1.55), (1.12 * k, 1.60), (1.12 * k, 2.58), (.58, 2.62))], [(a + b, a + (b + 1) % 4, a + 4 + (b + 1) % 4, a + 4 + b) for a in (0, 4) for b in range(4)], ref=(sg * .85, 2.1, Z(8)))
                E.m('chassis', 1).boite((sg * .86, 2.09, Z(5.16)), (.44, .92, .02), 0)
            cockpit(Z(3.35), 2.52, 2.05, .60, .42, (.34,))
            y0 = 2.55
            emports(E, c, [aile(E, .7, Z(6.6), 4.6, 2.0, Z(8.2), 2.6, y0, y0 - .05, .055), aile(E, 1.95, Z(8.3), 2.3, e2, Z(10.2), .95, y0 - .05, y0 - .25, .06)])
            canons_bord(E, 0, [(.028, 1.30, Z(6.4))], .015, .7)
            aile(E, .6, Z(12.8), 2.4, 2.87, Z(15.6), .9, 2.05, 2.0, .05)
            aile(E, 2.9, Z(10.4), 5.0, 4.8, Z(14.8), 1.6, 0, 0, .05, vertical=True)
            aile(E, 1.45, Z(12.4), 2.4, .85, Z(13.6), 1.2, 0, 0, .05, vertical=True)
            tuyere(Z(15.4), 2.12, .52)
            etoile(E, .72, 2.35, Z(13.4), .34)
            flancs_plats(E, '21', .64, 2.35, Z(4.6), .45, 'feu_orange')
        yn, ym = 1.5, 1.8
    elif i in ('mirage_f1', 'cheetah'):
        ch = i == 'cheetah'
        fuselage(E, [(Z(0), 1.72, 1.76, .02), (Z(1.4), 1.48, 2.10, .30), (Z(3.0), 1.32, 2.42, .48), (Z(5.0), 1.25, 2.75, .56), (Z(6.2), 1.22, 2.82, .62, 2.3), (Z(9.0), 1.22, 2.78, .70, 2.4), (Z(12.0), 1.28, 2.62, .66), (Z(14.6), 1.42, 2.45, .54)], 40, bout=False)
        for sg in (1, -1):                                             # entrées d'air en demi-lune
            G = [[(sg * (.44 * k0 + .46 * k * math.cos(a)), 1.98 + .56 * k * math.sin(a), z) for a in np.linspace(-math.pi / 2, math.pi / 2, 9)] for z, k, k0 in ((Z(4.75), .92, 1), (Z(5.0), .98, 1), (Z(6.5), 1, 1.05), (Z(8.5), .92, 1.05), (Z(10.5), .5, 1.1))]
            E.p('caisse', 'peinture', 2).nappe(G, ref=(0, 1.98, Z(7)))
            E.m('chassis', 1).poser(G[0], [tuple(range(9))], ref=(0, 1.98, Z(7)))
            E.m('acier', 1).tour((sg * .50, 1.98, Z(4.95)), (sg * .50, 1.98, Z(4.0)), [(0, .30), (.55, 0)], 12)
        cockpit(Z(3.05), 2.36, 2.0, .60, .42, (.34,))
        if ch:
            emports(E, c, [aile(E, .6, Z(5.7), 7.2, e2, Z(12.4), .45, 1.55, 1.42, .045)])
            aile(E, .85, Z(5.0), 1.15, 1.75, Z(5.9), .40, 2.25, 2.28, .05)
            aile(E, 2.5, Z(9.8), 4.2, 4.4, Z(13.6), 1.0, 0, 0, .05, vertical=True)
        else:
            emports(E, c, [aile(E, .6, Z(6.4), 3.5, e2, Z(10.2), 1.05, 2.45, 2.20, .055)])
            aile(E, .5, Z(12.2), 1.9, 2.25, Z(14.0), .8, 1.70, 1.70, .05)
            aile(E, 2.5, Z(10.6), 3.8, 4.4, Z(13.6), 1.2, 0, 0, .05, vertical=True)
            for sg in (1, -1):
                E.p('caisse', 'peinture', 1).plaque([(Z(12.0), 1.40), (Z(13.8), 1.45), (Z(13.6), .95), (Z(12.7), .95)], .04, 0, sg * .42, .01)
        tuyere(Z(14.6), 1.94, .47)
        canons_bord(E, 0, [(.36, 1.27, Z(5.0))], .018, .8)
        etoile(E, .72, 2.2, Z(11.2), .30, sorte='orange')
        flancs_plats(E, '842' if ch else '216', .60, 2.05, Z(13.4), .32, 'marquage')
        yn, ym = 1.35, 1.5
    elif i in ('impala_mk2', 'fiat_g91'):
        g = i == 'fiat_g91'
        k = L / 10.67
        if g:
            fuselage(E, [(Z(.35), 1.15, 1.85, .30), (Z(1.4), .92, 2.05, .46), (Z(3.0), .85, 2.35, .54), (Z(5.0), .85, 2.45, .56), (Z(7.5), .92, 2.30, .54), (Z(9.8), 1.15, 1.95, .38)], 40, bout=False)
            fuselage(E, [(Z(0), 1.72, 1.80, .06), (Z(.5), 1.60, 1.98, .22), (Z(1.6), 1.6, 2.15, .34)], 40)
            entree(Z(.38), 1.42, .33)
            cockpit(Z(2.0), 2.10, 1.75, .58, .38, (.38,))
            emports(E, c, [aile(E, .5, Z(3.6), 2.35, e2, Z(6.1), 1.15, 1.15, 1.35, .07)])
            canons_bord(E, 0, [(bord(E, Z(1.75), y) - .012, y, Z(1.35)) for y in (1.36, 1.54)], .011, .5)
            aile(E, .35, Z(8.0), 1.2, 1.65, Z(8.9), .6, 2.0, 2.0, .06)
            aile(E, 2.1, Z(6.9), 2.5, 3.95, Z(8.9), .9, 0, 0, .06, vertical=True)
            tuyere(Z(9.8), 1.55, .34)
            etoile(E, .55, 1.75, Z(7.0), .27, sorte='orange')
            flancs_plats(E, '5404', .53, 1.75, Z(8.3), .24, 'marquage')
        else:
            fuselage(E, [(Z(0), 1.38, 1.44, .05), (Z(.8), 1.08, 1.75, .36), (Z(2.4), .90, 2.02, .50), (Z(4.6), .85, 2.32, .54), (Z(6.5), .90, 2.25, .53), (Z(8.6), 1.15, 2.05, .38), (Z(9.8), 1.35, 1.92, .28)], 40, bout=False)
            for sg in (1, -1):
                E.p('caisse', 'chassis', 1).tour((sg * .58, 1.55, Z(4.05)), (sg * .52, 1.55, -99), [(0, .16), (.02, .19), (.6, .2), (1.4, .10), (1.5, 0)], 12)
            cockpit(Z(2.35), 1.95, 2.0, .62, .42, (.34,))
            emports(E, c, [aile(E, .45, Z(4.35), 2.25, e2 - .3, Z(5.0), 1.25, 1.15, 1.42, .11)])
            canons_bord(E, 0, [(bord(E, Z(2.1), 1.18) - .02, 1.18, Z(1.45))], .018, .7)
            for sg in (1, -1):
                E.p('caisse', 'peinture2', 2).tour((sg * (e2 - .18), 1.42, Z(3.9)), (sg * (e2 - .18), 1.42, -99), [(0, 0), (.25, .13), (.7, .20), (1.6, .20), (2.4, .10), (2.7, 0)], 14)
            aile(E, .2, Z(8.9), 1.15, 2.05, Z(9.2), .7, 2.35, 2.35, .08)
            aile(E, 1.9, Z(7.8), 2.3, 3.72, Z(9.2), 1.0, 0, 0, .08, vertical=True)
            tuyere(Z(9.8), 1.62, .26)
            etoile(E, .54, 1.62, Z(7.2), .27, sorte='orange')
            flancs_plats(E, '1042', .46, 1.62, Z(8.3), .24, 'marquage')
        yn, ym = 1.0, 1.15
    else:                                                               # Hercules et An-26
        h_ = i == 'c130_hercules'
        if h_:
            fuselage(E, [(Z(0), 1.35, 2.05, .30), (Z(2.2), .55, 4.15, 1.85, 2.2), (Z(3.6), .45, 4.55, 2.10, 2.3), (Z(18.0), .45, 4.55, 2.10, 2.3), (Z(22.0), 1.7, 4.55, 1.55, 2.2), (Z(27.0), 3.4, 4.65, .75), (Z(29.8), 4.1, 4.75, .25)], 40, rond=True)
            ya, moteurs, ry_, pales, rh = 4.75, ((4.95, 0), (10.2, 0)), .62, 4, 2.05
            aile(E, .5, Z(9.9), 4.9, e2, Z(11.6), 2.4, ya, ya + .55, .13)
            aile(E, .4, Z(25.6), 3.9, 8.0, Z(27.0), 2.0, 5.0, 5.0, .11)
            aile(E, 4.4, Z(22.6), 6.4, 11.55, Z(27.1), 2.5, 0, 0, .11, vertical=True)
            zm = Z(8.3)
        else:
            fuselage(E, [(Z(0), 1.55, 2.0, .25), (Z(2.4), .75, 3.55, 1.40), (Z(4.0), .72, 3.65, 1.45), (Z(14.0), .72, 3.65, 1.45), (Z(18.0), 1.7, 3.65, 1.1), (Z(22.0), 2.7, 3.75, .55), (Z(23.8), 3.2, 3.7, .2)], 40, rond=True)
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
        # cinq glaces réparties à pas égal le long de la peau, à hauteur constante
        yv, av_, bv_, jeu_ = (3.30, .40, .33, .13) if h_ else (2.72, .31, .27, .12)
        L_ = [(bord(E, z_, yv), z_) for z_ in np.arange(Z(.02), Z(4.0), -.01) if E.fus(z_)[1] > yv + .01]
        L_ = [(0., L_[0][1])] + L_
        arc = np.concatenate([[0], np.cumsum([math.dist(p_, r_) for p_, r_ in zip(L_, L_[1:])])])
        vit = []
        for k in range(-2, 3):
            s_ = abs(k) * (2 * av_ + jeu_)
            x_, z_ = (float(np.interp(s_, arc, [p_[j_] for p_ in L_])) for j_ in (0, 1))
            vit.append(((math.copysign(x_, k), yv, z_), (av_, bv_)))
        S = [[x_, 2.60 if h_ else 2.10, Z(2.75 if h_ else 2.35)] for x_ in ((.62, -.62) if h_ else (.48, -.48))]      # commandant à gauche, copilote à droite
        c['sieges'][:] = S
        E.sieges_ = dict(enumerate(S))
        cockpits.habiller(E, Z(.75 if h_ else .70), Z(18.0 if h_ else 14.0), 1.22 if h_ else 1.18, fond=(False, False))
        for sg in (1, -1):                                             # banquettes de toile le long de la soute
            x_ = 1.72 if h_ else 1.06
            y_ = (1.22 if h_ else 1.18) + .42
            for k_ in range(9 if h_ else 6):
                z_ = Z(6.6 + 1.15 * k_)
                E.p('interieur', 'bache', 1).boite((sg * x_, y_, z_), (.42, .035, 1.05), .012)
                E.boite((sg * (x_ + .20), y_ + .34, z_), (.03, .55, 1.05), .012)
                for d_ in (-.5, .5):
                    E.m('acier', 0).tube([(sg * (x_ - .19), y_ - .42, z_ + d_), (sg * (x_ - .19), y_, z_ + d_), (sg * (x_ + .2), y_, z_ + d_)], .013, 8)
                E.m('interieur', 0)
        vitres_nez(E, vit, (0, .55, 1))
        hublots(E, (2.11 if h_ else 1.455), [Z(6 + 3.0 * k) for k in range(4 if h_ else 3)], 2.6 if h_ else 2.4, .18)
        for sg in (1, -1):                                             # nacelles de train
            if h_:
                z = c['z'][1]
                fuselage(E, [(z + 3.0, .8, 1.3, .15), (z + 2.0, .45, 1.9, .5, 2.6), (z - 2.0, .45, 1.9, .5, 2.6), (z - 3.0, .8, 1.4, .15)], 24, x=sg * 2.05)
        places(E, S, 2, 2.60 - .46 if h_ else 2.10 - .46, True)
        etoile(E, 2.06 if h_ else 1.30, 3.0 if h_ else 2.6, Z(19.0 if h_ else 16.0), .5, sorte='orange' if h_ else 'rouge')
        flancs_plats(E, '403' if h_ else 'T-245', 1.25 if h_ else .85, 3.55 if h_ else 3.0, Z(24) if h_ else Z(20), .55, 'marquage')
        yn, ym = .9, 1.4
    train_roue(E, c, 0, c['z'][0], yn + .2, piece='jambe_av')
    for sg in (1, -1):
        z, jb = c['z'][1], 'jambe_g' if sg > 0 else 'jambe_d'
        if i in ('c130_hercules',):
            E.p(jb, 'jante', 1).cyl((sg * w, 1.4, z), (sg * w, R, z), .12, n=10)
            E.pivots[jb] = (sg * w, 1.4, z)
        else:
            train_roue(E, c, sg * w, z, (ym if i != 'an26_transport' else 3.4), piece=jb)
            E.p(jb, 'peinture', 1).plaque([(z + .3, ym - .05), (z + .3, R + .35), (z - .3, R + .35), (z - .3, ym - .05)], .02, 0, sg * (w + float(np.concatenate(E.L['roue_av'][0])[:, 0].max()) + .035), .005)
            E.p(jb, 'jante', 0).cyl((sg * (w - .10), R + .42, z), (sg * (w + float(np.concatenate(E.L['roue_av'][0])[:, 0].max()) + .035), max(R * 2 + .06, R + .42), z), .018, n=6)      # biellette de trappe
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
    P = np.array(P, float)                                            # lignes d'eau lissées entre les couples donnés, couple resserré vers l'étrave
    P = P[P[:, 0].argsort()]
    t = 1 - (1 - np.linspace(0, 1, 34)) ** 1.35
    z_ = P[0, 0] + (P[-1, 0] - P[0, 0]) * t
    P = np.stack([z_] + [douce(P[:, [0, k]], z_) for k in range(1, 6)], 1)
    G = np.array([[(wb + (wl - wb) * f + (wl - wb) * -.10 * math.sin(math.pi * f), yb + (yl - yb) * f, z) for f in (1, .8, .6, .4, .2)] + [(wb, yb, z), (wb * .66, yb * .60 + yq * .40, z), (wb * .33, yb * .27 + yq * .73, z), (0, yq, z)] for z, yq, yb, wb, yl, wl in P])
    G = np.concatenate([G, G[:, -2::-1] * (-1, 1, 1)], 1)
    ref = V(0, G[:, :, 1].max(), G[:, :, 2].mean())
    E.p('caisse', mat, 2).nappe(G, ref=ref)
    for k in (0, -1):                                                 # tableau arrière ; étrave pincée et fermée, sauf barge
        if k and P[-1, 5] > .6:
            continue
        E.poser(G[k], [tuple(range(G.shape[1]))], ref=ref)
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
    if not fen:
        armer(E, z0, z1, x, y0, y1, incl, mat)
    if fen:
        y = y1 - (y1 - y0) * .32
        hh = min(.32, (y1 - y0) * .18)
        k = (y - y0) / (y1 - y0)
        zf = z0 - incl * k + .012
        for a in range(fen):
            xx = (x - retrait * k) * (1 - (2 * a + 1) / fen)
            hublot(E, (xx, y, zf - .012), (1, 0, 0), (0, 1, -incl / max(.1, y1 - y0)), (x - retrait) / fen * .8, hh, mat)
            E.p('v_pb', 'verre', 1).rect((xx, y, zf), ((x - retrait) / fen * .8, 0, 0), (0, hh, -incl / max(.1, y1 - y0) * hh), uv=False)
        E.pivot('v_pb', (0, y, zf))
        nf = max(1, int((z0 - z1) / 1.3))
        for a in range(nf):
            z = z0 - (z0 - z1) * (a + .5) / nf
            for sg, cg in ((1, 'g'), (-1, 'd')):
                hublot(E, (sg * (x - retrait * k), y, z), (0, 0, -sg), (-sg * retrait / max(.1, y1 - y0), 1, 0), .34, hh * .9, mat)
                E.p('v_' + cg, 'verre', 1).rect((sg * (x - retrait * k + .012), y, z), (0, 0, -sg * .34), (0, hh * .9, 0), uv=False)
                E.pivot('v_' + cg, (sg * x, y, z))


def armer(E, z0, z1, x, y0, y1, incl, mat):
    """Équipement d'un bloc de superstructure : portes étanches, hublots ronds, manches à air, échelle, main courante, cornière de toit."""
    H, L = y1 - y0, z0 - z1
    if H < 1.5 or L < 2.2:
        return
    for sg in (1, -1):
        for z in ([z1 + L * .22] + ([z0 - L * .28] if L > 7 else [])):
            h, w = min(1.75, H * .82), .66
            c = V(sg * (x + .012), y0 + .12 + h / 2, z)
            E.p('caisse', mat, 1).boite(c, (.05, h, w), .10)
            E.m('chassis', 0).boite(c - (sg * .012, 0, 0), (.03, h + .05, w + .05), .10)
            for dy in (-.36, .36):                                    # crémones
                for dz in (-.40, .40):
                    E.m('acier', 0).boite(c + (sg * .035, dy * h, dz * w), (.022, .035, .13), .006)
            E.tube([c + (sg * .025, -.14, w * .36), c + (sg * .075, -.12, w * .36), c + (sg * .075, .12, w * .36), c + (sg * .025, .14, w * .36)], .011, 8)
        n = int((L - 2.4) / 1.7)
        for k in range(n):                                            # hublots cerclés
            z = z1 + L * .22 + .95 + (L * .78 - 1.6) * (k + .5) / max(1, n)
            if L > 7 and abs(z - (z0 - L * .28)) < .65:
                continue
            o = V(sg * x, y0 + H * .60, z)
            E.m('chrome', 1).tour(o, o + (sg, 0, 0), [(0, .19), (.030, .19), (.036, .165), (.022, .150)], 28)
            E.m('verre', 1).tour(o, o + (sg, 0, 0), [(.016, .152), (.017, 0)], 28)
        E.m(mat, 0).tube([(sg * (x - .02), y0 + H * .93, z0 - incl * .9 - .15), (sg * (x + .05), y0 + H * .93, z0 - incl * .9 - .2), (sg * (x + .05), y0 + H * .93, z1 + .2), (sg * (x - .02), y0 + H * .93, z1 + .15)], .016, 9)
        for k in range(2 if L > 5 else 1):                            # manches à air
            o = V(sg * x * .62, y1, z1 + L * (.16 + .22 * k))
            E.m(mat, 1).tube([o, o + (0, .32, 0), o + (0, .46, .05), o + (0, .50, .18)], [.085, .085, .10, .14], 18)
            E.m('chassis', 0).tour(o + (0, .50, .175), o + (0, .50, 9), [(0, .125), (.002, 0)], 18)
    zb = z1 - .05                                                     # échelle au dos du bloc
    for sg in (.17, -.17):
        E.m('acier', 0).tube([(x * .55 + sg, y0, zb), (x * .55 + sg, y1 + .25, zb), (x * .55 + sg, y1 + .25, zb + .35), (x * .55 + sg, y1, zb + .35)], .014, 9)
    for k in range(int(H / .28)):
        E.cyl((x * .55 - .17, y0 + .2 + .28 * k, zb), (x * .55 + .17, y0 + .2 + .28 * k, zb), .010, n=8)


def hublot(E, o, u, v, a, b, mat):
    """Cadre d'une vitre de timonerie : quatre fers posés sur la tôle, qui serrent le verre."""
    o, u, v = (np.array(q_, float) for q_ in (o, u, v))
    u, v = u / np.linalg.norm(u), v / np.linalg.norm(v)
    M = np.stack([u, v, np.cross(u, v)], 1)
    E.p('caisse', mat, 0)
    for s in (1, -1):
        E.boite(o + v * s * (b + .015) + M[:, 2] * .012, (2 * a + .10, .05, .032), .006, tourne=M)
        E.boite(o + u * s * (a + .015) + M[:, 2] * .012, (.05, 2 * b, .032), .006, tourne=M)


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
    E.p('caisse', 'peinture2', 0).cyl((-.98, y0 + (y1 - y0) * .7 + .02, z), (.98, y0 + (y1 - y0) * .7 + .02, z), .028, n=6)      # vergue des antennes, bras sur le treillis
    for sz in (1, -1):
        E.cyl((0, y0 + (y1 - y0) * .7 + .02, z), (0, y0 + (y1 - y0) * .7 + .02, z + sz * a / 2), .028, n=6)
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
        E.dehors_ = dict(getattr(E, 'dehors_', {}), coffre=(0, 0, 1))    # la rampe s'abat vers l'avant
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
        o = V(sg * b * .2, {'zodiac_rhib': .85, 'pirogue_motor': .95}.get(i, h * .38), {'zodiac_rhib': a - .4, 'pirogue_motor': a - .3}.get(i, a * .1))
        if h > 3 or i == 'landing_craft_lcm':                          # feux de route vissés sur la tôle : timonerie ou bordé, à l'aplomb
            from mathutils.bvhtree import BVHTree
            L_ = E.L['caisse']
            B_ = BVHTree.FromPolygons(np.concatenate(L_[0]).tolist(), [tuple(int(k) for k in f) for f in L_[1]])
            for zz in (o[2], o[2] - .8, o[2] - 1.6, o[2] + 1., -a * .3, -a * .5):
                g = B_.ray_cast((sg * 40., float(o[1]), float(zz)), (-sg, 0, 0))[0]
                if g is not None and g[0] * sg > .3:
                    o = V(g[0] + sg * .026, o[1], zz)
                    break
        E.p('fe_' + cg, mm, 0).boite(o, (.06, .06, .08), .015)
        E.pivot('fe_' + cg, o)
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
        E.p('caisse', 'chassis', 1).boite((sg * (b + .05) / 2, yp - .14, ar + .055), (b - .02 - .30, .07, .05), .008)      # traverse porte-feux, sur le longeron
    E.p('caisse', 'plaque', 1).rect((0, yp - .14, ar - .02), (-.24, 0, 0), (0, .055, 0))
    return E
