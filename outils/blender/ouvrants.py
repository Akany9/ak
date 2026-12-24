"""Ouvrants : portières, portes coulissantes, coffres, hayons, ridelles, capots, écoutilles et verrières. Charnières lues sur le maillage, courses propres à chaque modèle."""
import math

import numpy as np
from mathutils.bvhtree import BVHTree

from tole import MATIERES

NOMS = ('capot', 'coffre', 'porte_avg', 'porte_avd', 'porte_arg', 'porte_ard')
# portes latérales coulissantes des fourgons (Combi, Hiace, E2000, Urvan, J7 et J9 : faits de série ; Estafette : portière du conducteur)
GLISSE = {'vw_combi_t2': ('porte_ard',), 'gbaka_hiace': ('porte_ard',), 'mazda_e2000': ('porte_ard',), 'nissan_urvan': ('porte_ard',), 'peugeot_j7': ('porte_avg', 'porte_avd', 'porte_ard'), 'peugeot_j9': ('porte_ard',), 'renault_estafette': ('porte_avg', 'porte_ard'), 'sa330_puma': ('porte_arg', 'porte_ard'), 'mi8_hip': ('porte_arg',), 'mi24_hind': ()}
TRAPPES = {'kamaz_5320': (1.625, .60, .065), 'samil_20': (1.62, .55, .065), 'samil_50': (1.66, .55, .065), 'gaz_66': (1.59, .50, .08), 'renault_estafette': (.98, .40, .10), 'peugeot_j7': (1.12, .40, .07), 'gbaka_hiace': (.98, .45, .08), 'nissan_urvan': (.98, .45, .08), 'mazda_e2000': (.98, .45, .08)}      # hauteur du centre, demi-largeur, demi-hauteur
COURSE = {'capot': 58, 'coffre': 78, 'porte': 66}


def bornes(E, nom):
    P = np.concatenate(E.L[nom][0])[sorted({int(i) for f in E.L[nom][1] for i in f})]
    return P.min(0), P.max(0)


def decouper(E, nom, contour, o, u, v, prof, de=('caisse',), pivot=None, axe=None, fond=.0, course=None, dehors=None, doublure='chassis', ep=.022, mats=None, parent=None, joint=True, mat_fond='chassis'):
    """Découpe un ouvrant dans la tôle déjà posée : contour convexe [(a, b)…] dans le plan (o, u, v), normale u × v vers l'extérieur, entre prof[0] (dedans, négatif) et prof[1].
    Les faces à cheval sont tranchées ; le panneau reçoit une doublure et un chant, l'ouverture un encadrement et, si fond > 0, un puits sombre."""
    o, u, v = (np.array(q, float) for q in (o, u, v))
    u, v = u / np.linalg.norm(u), v / np.linalg.norm(v)
    n = np.cross(u, v)
    n /= np.linalg.norm(n)
    C = np.array(contour, float)
    if np.sum(C[:, 0] * np.roll(C[:, 1], -1) - np.roll(C[:, 0], -1) * C[:, 1]) < 0:
        C = C[::-1]
    N = np.roll(C, -1, 0) - C
    N = np.stack([-N[:, 1], N[:, 0]], 1) / np.linalg.norm(N, axis=1)[:, None]      # normales rentrantes
    B = np.stack([u, v, n], 1)
    pris, haut = 0, []
    for piece in de:
        if piece not in E.L:
            continue
        L = E.L[piece]
        S = np.concatenate(L[0])
        Q = (S - o) @ B
        neuf, G = [[], [], [], [], [], 0], [[], [], [], [], [], 0]

        def mettre(D, P, U, k):
            D[1].append(tuple(range(D[5], D[5] + len(P))))
            D[0].append(np.array([p[:3] for p in P]))
            D[5] += len(P)
            D[2].append(L[2][k])
            D[3].append(L[3][k])
            D[4].append([tuple(p[3:5]) for p in P] if U else None)
        for k, f in enumerate(L[1]):
            q = Q[list(f)]
            U = L[4][k]
            d = (q[:, :2][:, None, :] - C[None]) * N[None]
            d = d.sum(-1)                                             # sommets × côtés
            if (d < 1e-5).all(0).any() or q[:, 2].min() < prof[0] or q[:, 2].max() > prof[1] or (mats and MATIERES[L[2][k]] not in mats):
                f2 = tuple(range(neuf[5], neuf[5] + len(f)))
                neuf[0].append(S[list(f)])
                neuf[1].append(f2)
                neuf[5] += len(f)
                neuf[2].append(L[2][k])
                neuf[3].append(L[3][k])
                neuf[4].append(U)
                continue
            P = [np.r_[S[i], U[j] if U else (0, 0)] for j, i in enumerate(f)]
            for e in range(len(C)):                                   # tranche côté par côté : dehors reste, dedans continue
                g = [float(((p[:3] - o) @ B[:, :2] - C[e]) @ N[e]) for p in P]
                if min(g) > -1e-6:
                    continue
                A_, R_ = [], []
                for i in range(len(P)):
                    p, q_, a, b = P[i], P[(i + 1) % len(P)], g[i], g[(i + 1) % len(P)]
                    (A_ if a >= 0 else R_).append(p)
                    if a * b < 0:
                        m = p + (q_ - p) * (a / (a - b))
                        A_.append(m)
                        R_.append(m)
                if len(R_) > 2:
                    mettre(neuf, R_, U, k)
                P = A_
                if len(P) < 3:
                    break
            if len(P) > 2:
                mettre(G, P, U, k)
                pris += 1
                if MATIERES[L[2][k]].startswith('peinture'):
                    haut.append(k)
        E.L[piece] = neuf
        if G[1]:
            D = E.L.setdefault(nom, [[], [], [], [], [], 0])
            for P, F in zip(G[0], G[1]):
                D[0].append(P)
                D[1].append(tuple(i - F[0] + D[5] for i in F))
                D[5] += len(P)
            for i in (2, 3, 4):
                D[i] += G[i]
    if not pris:
        raise ValueError('ouvrant vide : ' + nom)
    # surface du panneau, relevée au rayon : contre-panneau, chant, encadrement
    D = E.L[nom]
    S = np.concatenate(D[0])
    A = BVHTree.FromPolygons(S.tolist(), [tuple(f) for f in D[1]])

    def h(a, b):
        for k in (1, .985, .95, .85, .5):
            g = A.ray_cast((o + u * a * k + v * b * k + n * (prof[1] + .01)).tolist(), (-n).tolist())[0]
            if g is not None:
                return float((np.array(g) - o) @ n)
        g = A.find_nearest((o + u * a + v * b).tolist())[0]           # au-dessus d'un jour de la tôle : hauteur du point le plus proche
        return float((np.array(g) - o) @ n) if g is not None else 0.
    T = np.concatenate([[C[i] + (C[(i + 1) % len(C)] - C[i]) * t for t in np.linspace(0, 1, 9 if len(C) < 8 else 3)[:-1]] for i in range(len(C))])
    m = (C.min(0) + C.max(0)) / 2
    pt_ = lambda a, b, d: o + u * a + v * b + n * d
    bord = [h(*(m + (q - m) * .99)) for q in T]
    boucle = lambda k, dz: [pt_(*(m + (q - m) * k), b + dz) for q, b in zip(T, bord)]
    ref = pt_(*m, float(np.mean(bord)) + .5)
    ferme = lambda X: np.array([list(q) + [q[0]] for q in X])
    E.p(nom, 'peinture', 1).nappe(ferme([boucle(.998, .0), boucle(.998, -ep)]), ref=pt_(*m, float(np.mean(bord)) - .01), fin=False)
    rangs = []
    for k in (.998, .97, .94, .87, .80, .70, .60, .45, .30, .001):
        rangs.append([pt_(*(m + (q - m) * k), h(*(m + (q - m) * min(k, .985))) - ep) for q in T])
    if doublure:
        E.m(doublure, 1).nappe(ferme(rangs), ref=ref, fin=False)
    if joint:
        E.p(parent or de[0], 'ebonite', 1).nappe(ferme([boucle(1.0, .0005), boucle(1.0, -.03), boucle(.965, -.032)]), ref=pt_(*m, float(np.mean(bord)) - 9), fin=False)
    if fond:
        X = [boucle(1.0, -.004), boucle(1.0, -fond * .5), boucle(1.0, -fond), boucle(.5, -fond), boucle(.001, -fond)]
        E.p(parent or de[0], mat_fond, 0).nappe(ferme(X), ref=pt_(*m, -fond * 9), fin=False)
    if pivot is not None:
        E.pivot(nom, tuple(pivot), tuple(axe))
    if course:
        E.courses_ = dict(getattr(E, 'courses_', {}), **{nom: course})
    if dehors is not None:
        E.dehors_ = dict(getattr(E, 'dehors_', {}), **{nom: dehors})
    if parent and parent != 'caisse':
        E.parents_ = dict(getattr(E, 'parents_', {}), **{nom: parent})


def rectangle(a, b, r=.03, n=4):
    """Contour rectangulaire aux coins ronds, demi-largeurs a et b."""
    P = []
    for x, y, t in ((a - r, b - r, 0), (-a + r, b - r, 90), (-a + r, -b + r, 180), (a - r, -b + r, 270)):
        P += [(x + r * math.cos(math.radians(t + 90 * k / n)), y + r * math.sin(math.radians(t + 90 * k / n))) for k in range(n + 1)]
    return P


def emporter(E, c):
    """Ce qui est vissé sur un ouvrant s'ouvre avec lui : roue de secours, jerrican, plaque, poignées, marques. Seules les pièces détachées dont l'emprise tient dans la sienne sont transférées."""
    if c['genre'] != 'roues':
        return
    for nom in NOMS:
        if nom not in E.L or nom not in E.pivots or 'caisse' not in E.L or nom.startswith('porte'):
            continue
        a, b = bornes(E, nom)
        L = E.L['caisse']
        S = np.concatenate(L[0])
        A = BVHTree.FromPolygons(np.concatenate(E.L[nom][0]).tolist(), [tuple(int(i) for i in f) for f in E.L[nom][1]])
        lots = composantes(len(S), L[1])
        G = set()
        feux = [S[sorted({int(i) for k in K for i in L[1][k]})].mean(0) for K in lots if MATIERES[L[2][next(iter(K))]] in ('feu_orange', 'feu_rouge')]
        debout = nom == 'coffre' and (b[1] - a[1]) > .30 or nom == 'capot' and b[1] - a[1] > 2 * (b[2] - a[2])
        for K in lots:
            P = S[sorted({int(i) for k in K for i in L[1][k]})]
            p, q = P.min(0), P.max(0)
            m = (p + q) / 2
            if MATIERES[L[2][next(iter(K))]] == 'ebonite' and q[0] - p[0] > (b[0] - a[0]) * .5:      # le joint reste sur la feuillure
                continue
            if debout and abs(m[0]) > .45 and any(np.linalg.norm(m - f_) < .08 for f_ in feux):      # les feux d'angle restent sur la caisse
                continue
            if q[0] - p[0] > (b[0] - a[0]) * .9 or p[0] < a[0] - .02 or q[0] > b[0] + .02:
                continue
            if debout:
                if p[1] < a[1] - .03 or q[1] > b[1] + .03 or q[2] > b[2] + .02:
                    continue
                g = A.ray_cast((float(m[0]), float(m[1]), float(q[2] + .30)), (0, 0, -1))[0]
                g = g or A.ray_cast((float(m[0]), float(m[1]), float(p[2] - 1)), (0, 0, 1))[0]
                if g is None or m[2] > g[2] + .02 or q[2] < g[2] - .22:
                    continue
            else:
                if p[2] < a[2] - .02 or q[2] > b[2] + .02:
                    continue
                g = A.ray_cast((float(m[0]), float(b[1] + 1), float(m[2])), (0, -1, 0))[0]
                if g is None or m[1] < g[1] - .004 or p[1] > g[1] + .22:
                    continue
            G.update(K)
        if G:
            transferer(E, 'caisse', nom, G)
        if 'secours' in E.L and 'secours' in E.pivots:
            m = np.array(E.pivots['secours'])
            if a[0] - .1 < m[0] < b[0] + .1 and (nom == 'coffre' or not debout) and (debout and a[1] < m[1] < b[1] and m[2] < b[2] or not debout and a[2] < m[2] < b[2] and m[1] > a[1]):
                E.suit['secours'] = nom


def bornes_de(E, piece, mat=None):
    P = np.concatenate([np.concatenate(E.L[piece][0])[list(f)] for f, m in zip(E.L[piece][1], E.L[piece][2]) if mat is None or MATIERES[m] == mat])
    return P.min(0), P.max(0)


def arme_de_toit(E):
    """La mitrailleuse de tourelle ne repose pas sur un couvercle : si elle en surplombe un, elle avance avec son pied jusqu'au bord de l'écoutille, et le pied descend jusqu'au toit."""
    L = E.L['mg_']
    S = np.concatenate(L[0])
    a, b = S.min(0), S.max(0)
    dz = 0.
    for p, n, r, piece in getattr(E, 'ecoutilles', ()):
        if piece == 'tourelle' and a[0] < p[0] + r * 1.12 and b[0] > p[0] - r * 1.12 and a[2] < p[2] + r * 1.12 and b[2] > p[2] - r and abs(a[1] - p[1]) < .6:
            dz = max(dz, float(p[2] + r * 1.16 + .03 - a[2]))
    L[0] = [np.asarray(T, float) + (0, 0, dz) for T in L[0]]
    S = S + (0, 0, dz)
    pied = S[S[:, 1] < a[1] + .02].mean(0)
    B = BVHTree.FromPolygons(np.concatenate(E.L['tourelle'][0]).tolist(), [tuple(int(i) for i in f) for f in E.L['tourelle'][1]])
    g = B.ray_cast((float(pied[0]), float(a[1] + .03), float(pied[2])), (0, -1, 0), 1.2)[0]
    if g is not None and dz:
        E.p('mg_', 'chassis', 1).tour(g, (g[0], g[1] + 9, g[2]), [(-.01, 0), (-.01, .055), (.015, .055), (.03, .026), (float(a[1] - g[1]) + .05, .022), (float(a[1] - g[1]) + .05, 0)], 16)


def ajouter(E, c):
    if 'mg_' in E.L:
        arme_de_toit(E)
    ajouter_(E, c)
    if 'mg_' in E.L:
        transferer(E, 'mg_', 'tourelle', set(range(len(E.L['mg_'][1]))))
        del E.L['mg_']


def ajouter_(E, c):
    """Ouvrants que les recettes ne découpent pas : écoutilles et portes de blindés, portes de soute, rampes, trappes moteur, portes arrière de fourgonnettes."""
    i = c['id']
    libres = [n for n in ('porte_avg', 'porte_avd', 'porte_arg', 'porte_ard', 'coffre', 'capot') if n not in E.L]

    def panneau(nom, o, u, v, a, b, prof=(-.10, .12), r=.03, ch='d', fond=.35, deg=95, de=('caisse',), **k):
        """Rectangle a × b autour de o ; charnière sur le bord h(aut), b(as), g ou d du plan (u, v)."""
        o, u, v = np.array(o, float), np.array(u, float), np.array(v, float)
        u, v = u / np.linalg.norm(u), v / np.linalg.norm(v)
        n = np.cross(u, v)
        q = {'h': (o + v * b, u), 'b': (o - v * b, u), 'd': (o + u * a, v), 'g': (o - u * a, v)}[ch]
        k.setdefault('dehors', tuple(n))
        if nom in libres:
            libres.remove(nom)
        decouper(E, nom, rectangle(a, b, min(r, a * .9, b * .9)), o, u, v, prof, de, q[0], q[1], fond, deg, **k)

    def tourne(sg, t):                                                # flanc incliné de t : u vers l'arrière ou l'avant, v vers le haut, normale dehors
        return (0, 0, -sg), (-sg * math.sin(t), math.cos(t), 0)
    m = sum(c['essieux']) / max(1, len(c['essieux']))
    zav, zar, moy = m + c['avant'], m + c['avant'] - c['dim'][0], 0.
    X = c['dim'][1] / 2
    if hasattr(E, 'caisson_'):                                        # fourgonnettes tôlées, caisses de camion : deux battants arrière
        z1, x, y0, y1, fond = E.caisson_
        for sg, nom in ((1, 'porte_arg'), (-1, 'porte_ard')):
            if nom not in E.L:
                panneau(nom, (sg * x * .49, (y0 + y1) / 2, z1 - .01), (-1, 0, 0), (0, 1, 0), x * .475, (y1 - y0 - .09) / 2, (-.06, .10), .03, 'g' if sg > 0 else 'd', fond, 100)
    for nom, o, u, v, a, b, k in getattr(E, 'portes_', ()):             # blindés : portes relevées par blindes.py
        panneau(nom, o, u, v, a, b, **k)
    if c['genre'] in ('helico', 'avion') and i != 'alouette_3':       # la cabine garnie s'ouvre avec la porte
        import cockpits
        panneau_ = panneau

        def panneau(nom, o, u, v, a, b, *r, **k):
            panneau_(nom, o, u, v, a, b, *r, **k)
            cockpits.trouer(E, [(x, y) for x, y in rectangle(a, b, .05)], o, u, v, (-1.2 if nom == 'coffre' else -.42, .12), ('interieur',), {MATIERES.index('garniture')} | ({MATIERES.index('chassis')} if nom == 'coffre' else set()))
            U_, W_, O_ = np.array(u, float), np.array(v, float), np.array(o, float)
            if not nom.startswith('porte'):
                return
            for p, sg, aa, bb in getattr(E, 'baies_', ()):            # la vitre comprise dans la porte part avec elle, le contre-panneau est percé
                if p[0] * o[0] > 0 and abs((p - O_) @ U_) < a - aa * .5 and abs((p - O_) @ W_) < b:
                    import engins
                    cockpits.trouer(E, engins.coin_rond(aa, bb, min(aa, bb) * .36), p, (0, 0, -sg), (0, 1, 0), (-.14, .008), (nom,), {MATIERES.index('chassis')})
                    cockpits.trouer(E, engins.coin_rond(aa + .05, bb + .05, .08), p, (0, 0, -sg), (0, 1, 0), (-.22, .02), ('interieur',), {MATIERES.index('plastique')})
            vg = 'v_g' if o[0] > 0 else 'v_d'
            if vg in E.L:
                S_ = np.concatenate(E.L[vg][0])
                K = [k_ for k_, f in enumerate(E.L[vg][1]) if abs((S_[list(f)].mean(0) - O_) @ U_) < a and abs((S_[list(f)].mean(0) - O_) @ W_) < b]
                if K:
                    ici = 'v_' + nom[6:]
                    transferer(E, vg, ici, K)
                    E.pivot(ici, tuple(O_))
                    E.suit_ = dict(getattr(E, 'suit_', {}), **{ici: nom})
    if c['genre'] == 'helico':
        nez = m + c['avant']
        for sg, cg in ((1, 'g'), (-1, 'd')):
            u, v = (0, 0, -sg), (0, 1, 0)
            if i == 'sa330_puma':
                panneau('porte_ar' + cg, (sg * .91, 1.635, nez - 4.275), u, v, .70, .88, (-.55, .06), .08, fond=0)
            elif i == 'mi8_hip' and sg > 0:
                panneau('porte_ar' + cg, (1.255, 1.60, nez - 2.75), u, v, .39, .82, (-.60, .06), .08, fond=0)
            elif i == 'mi24_hind':
                panneau('porte_ar' + cg, (sg * .86, 1.85, nez - 4.62), u, v, .53, .86, (-.45, .06), .06, 'h', 0, 88)      # le vrai s'ouvre en deux volets, haut et bas : ici un seul, relevé, qui dégage les paniers
            elif i == 'alouette_3':
                if sg > 0 and 'tourelle' in E.L:                       # côté mitrailleuse : porte déposée, l'ouverture reste libre
                    continue
                T_, n_, f_ = [], 0, []
                for q_ in ('caisse', 'v_pb'):
                    T_.append(np.concatenate(E.L[q_][0]))
                    f_ += [tuple(int(k_) + n_ for k_ in f) for f in E.L[q_][1]]
                    n_ += len(T_[-1])
                B_ = BVHTree.FromPolygons(np.concatenate(T_).tolist(), f_)
                P_ = [B_.ray_cast((sg * 3., 1.35 + b_, nez - 1.72 - a_), (-sg, 0, 0))[0] for a_, b_ in rectangle(.355, .635, .09, 6)]      # huisserie : tube continu autour de la porte
                E.p('caisse', 'peinture', 1).tube([np.array(p_) for p_ in P_ if p_ is not None and abs(p_[0]) > .30], .015, 8, ferme=True)
                panneau('porte_av' + cg, (sg * .72, 1.35, nez - 1.72), u, v, .34, .62, (-.60, .16), .08, 'd' if sg < 0 else 'g', 0, 75, de=('caisse', 'v_pb'), doublure=None)
                S_ = np.concatenate(E.L['porte_av' + cg][0])
                K = []
                for k, f in enumerate(E.L['porte_av' + cg][1]):        # le plancher et le dos de la cabine restent à bord
                    Q = S_[list(f)]
                    n_ = np.cross(Q[1] - Q[0], Q[2] - Q[0])
                    if abs(Q[:, 0]).min() < .60 and (abs(n_[1]) > .8 * np.linalg.norm(n_) or abs(n_[2]) > .8 * np.linalg.norm(n_)):
                        K.append(k)
                if K:
                    transferer(E, 'porte_av' + cg, 'caisse', K)
        if i == 'mi24_hind':                                          # pilote : portière droite à charnière avant, avec sa part de vitre (la verrière basculerait dans les entrées d'air)
            o_, z_ = (-.62, 2.17, nez - 2.835), {MATIERES.index(k) for k in ('jante', 'plastique', 'ebonite', 'garniture', 'chassis')}
            panneau_('porte_avg', o_, (0, 0, 1), (0, 1, 0), .20, .36, (-.40, .16), .05, 'd', 0, 80, de=('caisse', 'v_pb'), doublure=None)
            cockpits.trouer(E, rectangle(.19, .35, .05), o_, (0, 0, 1), (0, 1, 0), (-.30, .16), ('interieur',), z_)
    elif c['genre'] == 'avion' and i in ('an26_transport', 'c130_hercules'):
        h_, nez = i == 'c130_hercules', m + c['avant']
        panneau('porte_arg', (2.10 if h_ else 1.45, 1.7, nez - 5.1), (0, 0, -1), (0, 1, 0), .48, .88, (-.85, .08), .08, 'g', 0)
        # rampe de soute, dans le dessous relevé de la pointe arrière : charnière à l'avant
        (za, ya), (zb, yb), l_ = ((18.3, .50), (22.0, 1.70), 1.15) if h_ else ((14.3, .76), (18.0, 1.70), .80)
        d = np.array((0, yb - ya, -(zb - za)))
        panneau('coffre', (0, (ya + yb) / 2, nez - (za + zb) / 2), (1, 0, 0), -d, l_, float(np.linalg.norm(d)) / 2 * .94, (-.9, .5), .10, 'h', 0, 34 if h_ else 38)
    def au_rayon(o, d):
        L = E.L['caisse']
        g = BVHTree.FromPolygons(np.concatenate(L[0]).tolist(), [tuple(int(k) for k in f) for f, m_ in zip(L[1], L[2]) if MATIERES[m_].startswith('peinture')]).ray_cast(o, d)
        return None if g[0] is None or np.dot(np.array(g[0]) * (0, 0, 1) - (0, 0, m), (0, 0, d[2])) > 0 else (np.array(g[0]), np.array(g[1]))      # jamais la face d'en face, vue de l'intérieur

    def facade(nom, y, a, b, ar=False, **k):                          # trappe en façade ou à l'arrière, posée au rayon, dans le plan local de la tôle
        s_ = -1 if ar else 1
        g = au_rayon((.12, y, s_ * 30.), (0, 0, -s_))
        q_ = au_rayon((.12, y - b * .7, s_ * 30.), (0, 0, -s_)), au_rayon((.12, y + b * .7, s_ * 30.), (0, 0, -s_))
        if g is None or None in q_:
            raise ValueError('façade introuvable : ' + i)
        v = q_[1][0] - q_[0][0]
        v[0] = 0
        panneau(nom, (0, y, float(g[0][2])), (s_, 0, 0), v, a, b, k.pop('prof', (-.16, .07)), .04, 'h', k.pop('fond', .4), 80, **k)
    if i == 'vw_combi_t2':                                            # moteur arrière : capot sous le hayon
        facade('capot', .738, .47, .182, True, prof=(-.045, .07), fond=.30, mats={'peinture', 'peinture2', 'plaque', 'plastique', 'chrome', 'marquage'})
        import cockpits
        o_ = np.array(E.pivots['capot'], float) - (0, .182, 0)        # garnissage et tôles internes ouverts derrière le capot
        cockpits.trouer(E, rectangle(.46, .172, .03), o_, (-1, 0, 0), (0, 1, 0), (-.30, .02), ('caisse', 'interieur'), {MATIERES.index('garniture')})
    elif i.startswith('bus_'):
        facade('capot', .92, .55, .24, True, prof=(-.09, .07), mats={'peinture', 'peinture2', 'plaque', 'plastique', 'chrome', 'marquage'})
        g = au_rayon((9., .68, 1.2), (-1, 0, 0))
        if g is not None:
            panneau('coffre', g[0], (0, 0, -1), (0, 1, 0), .53, .16, (-.10, .06), .03, 'h', .7, 100)
    elif i in ('kamaz_5320', 'samil_20', 'samil_50', 'gaz_66', 'renault_estafette', 'peugeot_j7', 'gbaka_hiace', 'nissan_urvan', 'mazda_e2000'):       # cabine avancée : trappe de service (eau, liquide de frein) sous le pare-brise
        y, a, b = TRAPPES[i]
        facade('capot', y, a, b, fond=.13, prof=(-.028, .07), mat_fond='peinture')
        o_ = np.array(E.pivots['capot'], float)                       # niche de service : vase d'expansion, bocal de frein, lave-glace, chacun sur sa tablette
        y0_, zf = y - b + .012, float(np.concatenate(E.L['capot'][0])[:, 2].min()) - .055
        for x_, l_, m_ in ((-.52, .17, 'plastique'), (.02, .12, 'interieur'), (.50, .20, 'plastique')):
            hh_ = min(.11, b * 1.35)
            E.p('caisse', m_, 1).boite((x_ * a, y0_ + hh_ / 2, zf), (l_, hh_, .07), .012)
            E.m('ebonite', 1).cyl((x_ * a, y0_ + hh_ - .002, zf), (x_ * a, y0_ + hh_ + .016, zf), .022, n=12)
    elif i == 'recovery_tow_truck':
        g = au_rayon((9., c['rayon'] * 2 + .48, zar + 1.6), (-1, 0, 0))
        panneau('coffre', g[0], (0, 0, -1), (0, 1, 0), .55, .19, (-.06, .06), .02, 'b', .36, 95)
    elif i == 'firetruck_mb':
        g = au_rayon((9., 1.25, zar + 1.2), (-1, 0, 0))
        panneau('coffre', (g[0][0], 1.70, zar + .70), (0, 0, -1), (0, 1, 0), .42, .40, (-.06, .06), .02, 'h', .5, 100)
    if getattr(E, 'ecoutilles', None):
        for (p, n, r, piece) in E.ecoutilles:
            N = [q for q in libres if q.startswith('porte') or c['genre'] == 'chenilles' and q != 'capot']
            if not N or (i in ('fuel_tanker_truck', 'trailer_fuel_tank') and len(N) < 2):
                break
            n = np.array(n, float)
            u = np.array((1., 0, 0))
            v = np.cross(n, u)
            t = np.linspace(0, 2 * math.pi, 41)[:-1]
            libres.remove(N[0])
            d = degagement(E, np.array(p, float), r, piece)
            decouper(E, N[0], np.stack([np.cos(t), np.sin(t)], 1) * r * 1.095, p, u, v, (-.10, .13), (piece,), np.array(p) + d * r * 1.14 + (0, .03, 0), (d[2], 0, -d[0]), .45, 100, dehors=(0, 1, 0), parent=piece)
            L, P = E.L[N[0]], np.concatenate(E.L[N[0]][0])              # le ciel de tourelle découpé sous le couvercle ne s'ouvre pas avec lui
            K = [k for k, f in enumerate(L[1]) if P[list(f)][:, 1].mean() > p[1] - .035]
            E.L[N[0]] = [L[0], *([x[k] for k in K] for x in L[1:5]), L[5]]
            for de_ in ('caisse', 'tourelle'):                        # ce qui est vissé sur le couvercle, même à cheval sur son bord, part avec lui
                if de_ in E.L:
                    P, G = np.concatenate(E.L[de_][0]), set()
                    pres = [k for k, f in enumerate(E.L[de_][1]) if np.hypot(*(P[f[0]] - p)[[0, 2]]) < r * 1.6 and abs(P[f[0]][1] - p[1]) < .30]
                    idx = {i: j for j, i in enumerate(sorted({int(i) for k in pres for i in E.L[de_][1][k]}))}
                    I = np.array(list(idx), int)
                    for K in composantes(len(idx), [tuple(idx[int(i)] for i in E.L[de_][1][k]) for k in pres]):
                        Q = P[I[sorted({idx[int(i)] for k in K for i in E.L[de_][1][pres[k]]})]]
                        a, b = Q.min(0), Q.max(0)
                        if (b - a).max() < min(.40, r * 1.5) and np.hypot(*((a + b) / 2 - p)[[0, 2]]) < r * .98 and b[1] > p[1] + .01 and a[1] > p[1] - .10:
                            G.update(pres[k] for k in K)
                    if G:
                        transferer(E, de_, N[0], G)


def degagement(E, p, r, piece):
    """De quel côté rabattre une écoutille : arrière, dehors, dedans ou avant, selon ce que le couvercle rencontre en s'ouvrant (mitrailleuse, tourelle, épiscopes)."""
    S, F, b = [], [], 0
    for n in E.L:
        if n in ('caisse', 'tourelle', 'canon', 'secours', 'mg_') and (piece != 'tourelle' or n != 'secours'):
            S.append(np.concatenate(E.L[n][0]))
            F += [tuple(int(i) + b for i in f) for f in E.L[n][1]]
            b += len(S[-1])
    B = BVHTree.FromPolygons(np.concatenate(S).tolist(), F)
    s = 1. if p[0] >= 0 else -1.
    N = []
    for k, d in enumerate(((0, 0, -1.), (s, 0, 0.), (-s, 0, 0.), (0, 0, 1.))):
        d = np.array(d)
        x, o, n = np.cross((0, 1., 0), d), p + d * r * 1.08 + (0, .03, 0), 0
        for a in (30, 60, 100):
            w = -d * math.cos(math.radians(a)) + np.array((0, 1., 0)) * math.sin(math.radians(a))
            for t in np.linspace(-.85, .85, 9):                       # cordes du couvercle, lancées depuis la charnière
                l0, l1 = r * 1.1 * (1 - math.sqrt(1 - t * t)), r * 1.1 * (1 + math.sqrt(1 - t * t))
                g = B.ray_cast((o + x * t * r * 1.1 + w * max(l0, .10)).tolist(), w.tolist(), l1 - max(l0, .10))
                n += g[0] is not None
        N.append((n + k * .5, k, d))
    return min(N, key=lambda q: q[:2])[2]


def composantes(n, F):
    pere = list(range(n))

    def tete(i):
        while pere[i] != i:
            pere[i] = pere[pere[i]]
            i = pere[i]
        return i
    for f in F:
        for i in f[1:]:
            pere[tete(int(i))] = tete(int(f[0]))
    lots = {}
    for k, f in enumerate(F):
        lots.setdefault(tete(int(f[0])), []).append(k)
    return list(lots.values())


def transferer(E, de, vers, K):
    L, D = E.L[de], E.L.setdefault(vers, [[], [], [], [], [], 0])
    S = np.concatenate(L[0])
    d = D[5]
    D[0].append(S.copy())
    D[5] += len(S)
    D[1] += [tuple(int(i) + d for i in L[1][k]) for k in sorted(K)]
    for i in (2, 3, 4):
        D[i] += [L[i][k] for k in sorted(K)]
    R = [k for k in range(len(L[1])) if k not in K]
    E.L[de] = [[S]] + [[L[i][k] for k in R] for i in (1, 2, 3, 4)] + [len(S)]


def solidariser(E, c):
    """Chaque vitre latérale suit la portière qui la porte ; la lunette suit le hayon. E.suit : pièce -> ouvrant qui l'emmène."""
    E.suit = {}
    for cg in 'gd':
        nom = 'v_' + cg
        P_ = [p for p in ('av', 'ar') if 'porte_' + p + cg in E.L and 'porte_' + p + cg in E.pivots and abs(E.axes['porte_' + p + cg][1]) > .5 and not getattr(E, 'parents_', {}).get('porte_' + p + cg)]    # une écoutille n'emmène aucune vitre
        if nom not in E.L or not P_ or c['genre'] != 'roues':
            continue
        S, F, m, niv, uv = np.concatenate(E.L[nom][0]), *E.L[nom][1:5]
        lots = composantes(len(S), F)
        dest = [nom] * len(F)
        for K in lots:
            z = S[sorted({int(i) for k in K for i in F[k]})][:, 2]
            z = (z.min() + z.max()) / 2
            for p in P_:
                a, b = bornes(E, 'porte_' + p + cg)
                if a[2] < z < b[2]:
                    for k in K:
                        dest[k] = 'v_' + p + cg
                    break
        for d in set(dest) - {nom}:
            K = [k for k in range(len(F)) if dest[k] == d]
            E.L[d] = [[S.copy()], [F[k] for k in K], [m[k] for k in K], [niv[k] for k in K], [uv[k] for k in K], len(S)]
            E.suit[d] = 'porte_' + d[2:]
        K = [k for k in range(len(F)) if dest[k] == nom]
        if K:
            E.L[nom] = [[S], [F[k] for k in K], [m[k] for k in K], [niv[k] for k in K], [uv[k] for k in K], len(S)]
        else:
            del E.L[nom]
    if 'v_lun' in E.L and 'coffre' in E.L and 'coffre' in E.pivots:
        a, b = bornes(E, 'coffre')
        q, r = bornes(E, 'v_lun')
        if a[1] < q[1] and b[1] > r[1] - .02:
            E.suit['v_lun'] = 'coffre'
    emporter(E, c)
    if 'logo' in E.L and 'logo' in E.pivots:                          # l'écusson suit la tôle qui le porte
        m, d_ = E.pivots['logo'], {}
        for nom in ('caisse', 'capot', 'coffre'):
            if nom in E.L:
                g = BVHTree.FromPolygons(np.concatenate(E.L[nom][0]).tolist(), [tuple(int(i) for i in f) for f in E.L[nom][1]]).find_nearest([float(q) for q in m])
                d_[nom] = g[3]
        q = min(d_, key=d_.get)
        if q != 'caisse' and q in E.pivots:
            E.suit['logo'] = q
    if c['id'] in DEUX_BATTANTS and 'coffre' in E.L and 'porte_arg' not in E.L and abs(E.axes['coffre'][1]) > .5:
        deux_battants(E)
    E.suit.update(getattr(E, 'suit_', {}))


DEUX_BATTANTS = ('peugeot_j7', 'peugeot_j9', 'police_peugeot_j9', 'ambulance_uaz452', 'gbaka_mb508d', 'citroen_2cv_van')


def deux_battants(E):
    """Grande porte arrière fendue au milieu : le battant droit reste 'coffre', le gauche devient 'porte_arg' ; chacun reçoit son montant central."""
    a, b = bornes(E, 'coffre')
    for de, vers in (('coffre', 'porte_arg'), ('v_lun', 'v_arg')):
        if de not in E.L:
            continue
        L = E.L[de]
        S = np.concatenate(L[0])
        N = {0: [[], [], [], [], [], 0], 1: [[], [], [], [], [], 0]}

        def mettre(D, P, U, k):
            D[0].append(np.array([p[:3] for p in P]))
            D[1].append(tuple(range(D[5], D[5] + len(P))))
            D[5] += len(P)
            D[2].append(L[2][k])
            D[3].append(L[3][k])
            D[4].append([tuple(p[3:5]) for p in P] if U else None)
        for K in composantes(len(S), L[1]):
            Q = S[sorted({int(i) for k in K for i in L[1][k]})]
            entier = np.ptp(Q[:, 0]) < .42                            # plaque, poignée, feu : reste d'un seul tenant
            for k in K:
                U = L[4][k]
                P = [np.r_[S[int(i)], U[j] if U else (0, 0)] for j, i in enumerate(L[1][k])]
                x = [p[0] for p in P]
                if entier or min(x) >= 0 or max(x) <= 0:
                    mettre(N[int((Q[:, 0].mean() if entier else sum(x)) > 0)], P, U, k)
                    continue
                for g in (0, 1):
                    s, R = (1 if g else -1), []
                    for i, p in enumerate(P):
                        q = P[(i + 1) % len(P)]
                        if p[0] * s >= 0:
                            R.append(p)
                        if p[0] * q[0] < 0:
                            R.append(p + (q - p) * (p[0] / (p[0] - q[0])))
                    if len(R) > 2:
                        mettre(N[g], R, U, k)
        E.L[de], E.L[vers] = N[0], N[1]
    p = np.array(E.pivots['coffre'], float)
    E.pivot('coffre', (-abs(p[0]), p[1], p[2]), (0, 1, 0))
    E.pivot('porte_arg', (abs(p[0]), p[1], p[2]), (0, 1, 0))
    if 'v_arg' in E.L:
        E.pivot('v_arg', E.pivots['v_lun'])
        E.suit['v_arg'] = 'porte_arg'
    E.courses_ = dict(getattr(E, 'courses_', None) or {}, porte_arg=105)
    E.dehors_ = dict(getattr(E, 'dehors_', {}), porte_arg=(0, 0, -1))
    # montants centraux, posés sur le dos relevé au rayon
    for nom, s in (('coffre', -1), ('porte_arg', 1)):
        P = np.concatenate(E.L[nom][0])
        B = BVHTree.FromPolygons(P.tolist(), [tuple(f) for f in E.L[nom][1]])
        G = []
        for y in np.linspace(a[1] + .03, b[1] - .03, 24):
            g = B.ray_cast((s * .02, float(y), float(a[2] - 1)), (0, 0, 1))[0]
            G.append((y, g[2] if g is not None else None))
        G = [q for q in G if q[1] is not None]
        ys, zs = np.array([q[0] for q in G]), np.array([q[1] for q in G])
        Y = np.linspace(a[1] + .015, b[1] - .015, 20)
        Z = np.interp(Y, ys, zs)
        for x0, x1 in ((.003, .055),):
            R = [[(s * x0, y, z + .035) for y, z in zip(Y, Z)], [(s * x0, y, z - .004) for y, z in zip(Y, Z)], [(s * x1, y, z - .004) for y, z in zip(Y, Z)], [(s * x1, y, z + .035) for y, z in zip(Y, Z)], [(s * x0, y, z + .035) for y, z in zip(Y, Z)]]
            E.p(nom, 'peinture', 1).nappe(np.array(R), ref=(s * (x0 + x1) / 2, float(Y.mean()), float(Z.mean()) + .015), fin=False)


def table(E, c):
    """{ouvrant: (genre, pivot, axe, course)} ; genre 'r' : rotation en radians, le signe ouvre vers l'extérieur ; 'g' : glisse en mètres vers l'arrière, après 7 cm de déboîtement."""
    T = {}
    for nom in NOMS:
        if nom not in E.L or not E.L[nom][1] or nom not in E.pivots:
            continue
        a, b = bornes(E, nom)
        m = (a + b) / 2
        sg = 1 if m[0] > 0 else -1
        if nom in GLISSE.get(c['id'], ()):
            T[nom] = ('g', (float(sg), 0., 0.), (0., 0., -1.), round(float(min(1.05, (b - a)[2] * .92)), 3))
            continue
        p, x = np.array(E.pivots[nom], float), np.array(E.axes[nom], float)
        x = x / np.linalg.norm(x)
        dehors = np.array({'capot': (0, 1, 0), 'coffre': (0, 1, 0) if m[1] <= p[1] + .02 or abs(m[2] - p[2]) > .25 else (0, 0, -1)}.get(nom, (sg, 0, 0)), float)
        if nom == 'coffre' and (abs(x[1]) > .5 or p[1] - m[1] > .25):   # battant, ou hayon pendu à ses charnières de toit
            dehors = np.array((0, 0, -1.))
        deg = getattr(E, 'courses_', {}).get(nom) or COURSE[nom[:5] if nom.startswith('porte') else nom]
        if nom == 'coffre' and abs(x[1]) > .5:
            deg = 105
        elif nom == 'coffre' and p[1] - m[1] > .25:
            deg = 84                                                  # hayon levé, à peine au-dessus de l'horizontale
        elif nom == 'coffre' and dehors[2] < 0:
            deg = 92                                                  # ridelle ou abattant qui tombe
        if nom in getattr(E, 'dehors_', {}):
            dehors = np.array(E.dehors_[nom], float)
        s = 1 if np.dot(np.cross(x, m - p), dehors) >= 0 else -1
        T[nom] = ('r', tuple(round(float(v), 4) for v in p), tuple(round(float(v) * s, 4) for v in x), round(math.radians(deg), 3))
    return T


def pose(t, u):
    """Matrice et déplacement d'un ouvrant ouvert à la fraction u."""
    g, p, x, q = t
    if g == 'g':
        d = min(1, u / .15) * .07
        return np.eye(3), np.array(p) * d + np.array(x) * q * max(0, u - .10) / .90
    a, (i, j, k) = q * u, x
    K = np.array([[0, -k, j], [k, 0, -i], [-j, i, 0]])
    R = np.eye(3) + math.sin(a) * K + (1 - math.cos(a)) * K @ K
    p = np.array(p)
    return R, p - R @ p


def pose_pli(t, m, u):
    """Second vantail d'une porte pliante : porté par le premier à l'articulation m, il tourne du double en sens contraire, et son bord reste contre la caisse."""
    R, o = pose(t, u)
    a, (i, j, k) = -2 * t[3] * u, t[2]
    K = np.array([[0, -k, j], [k, 0, -i], [-j, i, 0]])
    Q, m = np.eye(3) + math.sin(a) * K + (1 - math.cos(a)) * K @ K, np.array(m)
    return R @ Q, R @ (m - Q @ m) + o


def fiche(E, c):
    """Ce que le cœur du jeu lit : {ouvrant: [genre, pivot ou sens du déboîtement, axe ou sens de la glisse, course, poignée, 1 si porté par la tourelle]}."""
    F = {}
    for nom, (g, p, x, q) in table(E, c).items():
        a, b = bornes(E, nom)
        m = (a + b) / 2
        if g == 'g':
            w = np.array((a[0] if p[0] < 0 else b[0], m[1], b[2] - .10))
        else:                                                         # la poignée est au bord opposé à la charnière
            P = np.concatenate(E.L[nom][0])[sorted({int(i) for f in E.L[nom][1] for i in f})]
            d = P - np.array(p)
            d -= np.outer(d @ np.array(x), np.array(x))
            r = np.linalg.norm(d, axis=1)
            w = P[r > r.max() * .93].mean(0)
        F[nom] = [g, [round(float(v), 3) for v in p], [round(float(v), 4) for v in x], q, [round(float(v), 3) for v in w], int(getattr(E, 'parents_', {}).get(nom) == 'tourelle')]
    return F


def doubler_portes(E):
    """Portières de fourgon : la contre-tôle est la peau extérieure décalée vers l'intérieur, chant fermé. Elle suit donc le passage de roue et l'encadrement sans se froisser."""
    p_, g_ = (MATIERES.index(k) for k in ('peinture', 'garniture'))
    for nom in ('porte_avg', 'porte_avd', 'porte_arg', 'porte_ard'):
        if nom not in E.L or nom not in E.pivots or abs(E.axes.get(nom, (0, 0, 0))[1]) < .5:
            continue
        L = E.L[nom]
        S = np.concatenate(L[0])
        a, b = S.min(0), S.max(0)
        if b[0] - a[0] > b[2] - a[2]:                                 # battant arrière : déjà plan
            continue
        sg = 1 if a[0] + b[0] > 0 else -1
        F = [tuple(int(i) for i in f) for f in L[1]]
        A = BVHTree.FromPolygons(S.tolist(), F)
        dehors = []
        for k, f in enumerate(F):
            if L[2][k] != p_ or L[3][k] < 1:
                continue
            P = S[list(f)]
            n = np.cross(P[1:-1] - P[0], P[2:] - P[0]).sum(0)
            l = float(np.linalg.norm(n))
            if l < 1e-9 or n[0] * sg / l < .35:
                continue
            m = P.mean(0)
            g = A.ray_cast((m + (sg * .5, 0, 0)).tolist(), (-sg, 0, 0))
            if g[0] is not None and abs(g[0][0] - m[0]) < .012:
                dehors.append(k)
        if len(dehors) < 8:
            continue
        prof = []
        for k in range(len(F)):
            if L[2][k] == g_:
                m = S[list(F[k])].mean(0)
                g = A.ray_cast((m[0] + sg * .5, m[1], m[2]), (-sg, 0, 0))
                if g[0] is not None and .008 < abs(g[0][0] - m[0]) < .08:
                    prof.append(abs(g[0][0] - m[0]))
        if not prof:
            continue
        e = float(np.clip(np.median(prof), .014, .05))
        garde = [k for k in range(len(F)) if L[2][k] != g_]
        D = [[S], [F[k] for k in garde], [L[2][k] for k in garde], [L[3][k] for k in garde], [L[4][k] for k in garde], len(S)]
        q = np.unique(np.round(S * 2500).astype(np.int64), axis=0, return_inverse=True)[1].ravel()
        N = {}
        bords = {}
        for k in dehors:
            f = F[k]
            P = S[list(f)]
            n = np.cross(P[1:-1] - P[0], P[2:] - P[0]).sum(0)
            for i, j in zip(f, f[1:] + f[:1]):
                N[q[i]] = N.get(q[i], 0) + n
                c = (min(q[i], q[j]), max(q[i], q[j]))
                bords[c] = None if c in bords else (i, j)
        rep, V_ = {}, []
        for k in dehors:
            for i in F[k]:
                if q[i] not in rep:
                    n = N[q[i]] / max(1e-12, np.linalg.norm(N[q[i]]))
                    rep[q[i]] = len(S) + len(V_)
                    V_.append(S[i] - n * e)
        for k in dehors:
            f = tuple(rep[q[i]] for i in F[k][::-1])
            if len(set(f)) > 2:
                D[1].append(f)
                D[2].append(p_)
                D[3].append(1)
                D[4].append(None)
        for v in bords.values():
            if v:
                i, j = v
                c = np.cross(S[j] - S[i], N[q[i]])                    # 1,2 mm devant l'ancien chant
                c = c / max(1e-12, np.linalg.norm(c)) * .0012
                o_ = len(S) + len(V_)
                V_ += [S[j] + c, S[i] + c, V_[rep[q[i]] - len(S)] + c, V_[rep[q[j]] - len(S)] + c]
                D[1].append((o_, o_ + 1, o_ + 2, o_ + 3))
                D[2].append(p_)
                D[3].append(1)
                D[4].append(None)
        D[0].append(np.array(V_))
        D[5] += len(V_)
        E.L[nom] = D


def montants_centraux(E):
    """Entre deux portières qui se touchent, la caisse garde son montant : tôle peinte du seuil au pavillon, relevée sur la face intérieure des portes, pied évasé, joints, charnières de la porte arrière et gâche de la porte avant. Rend les côtés faits."""
    faits = []
    for cg, sg in (('g', 1), ('d', -1)):
        av, ar = 'porte_av' + cg, 'porte_ar' + cg
        if any(n not in E.L or not E.L[n][1] or n not in E.pivots for n in (av, ar)):
            continue
        A, B = (BVHTree.FromPolygons(np.concatenate(E.L[n][0]).tolist(), [tuple(int(i) for i in f) for f in E.L[n][1]]) for n in (av, ar))
        (a0, a1), (b0, b1) = bornes(E, av), bornes(E, ar)
        if (b0[0] + b1[0]) * sg < .6 or a0[2] - b1[2] > .10 or b1[2] - b0[2] < .3:       # porte arrière au dos, ou tôle déjà présente entre les deux
            continue
        x9 = max(abs(a0[0]), abs(a1[0])) + .3
        L = []
        for y in np.linspace(max(a0[1], b0[1]) + .02, min(a1[1], b1[1]) - .012, 40):
            y = float(y)
            m = float(a0[2] + b1[2]) / 2
            T = lambda bvh, z: bvh.ray_cast((sg * x9, y, float(z)), (-sg, 0, 0), .3 + .75 * x9)[0]
            za = [z for z in np.arange(m - .20, m + .20, .004) if T(A, z) is not None]
            zb = [z for z in np.arange(m - .20, m + .20, .004) if T(B, z) is not None]
            if not za or not zb:
                continue
            j = (min(za) + max(zb)) / 2
            de = max(abs(T(A, min(za) + .006 if T(A, min(za) + .006) is not None else min(za))[0]), abs(T(B, max(zb))[0]))
            pr = []                                                   # épaisseur des portes à cet endroit : vue de l'intérieur
            for bvh, z in ((A, min(za) + .02), (B, max(zb) - .02)):
                g = bvh.ray_cast((sg * max(.05, de - .13), y, float(z)), (sg, 0, 0), .16)[0]
                if g is not None:
                    pr.append(de - abs(g[0]))
            L.append((y, j, de, float(np.clip(max(pr) if pr else .03, .022, .055))))
        if len(L) < 12:
            continue
        L = np.array(L)
        Y, k = L[:, 0], np.ones(7) / 7
        lisse = lambda q: np.convolve(np.pad(q, 3, mode='edge'), k, 'valid')
        J, D, P = lisse(L[:, 1]), L[:, 2], lisse(np.maximum.reduce([np.roll(L[:, 3], i) for i in (-1, 0, 1)]))
        h = (Y - Y[0]) / (Y[-1] - Y[0])
        w = np.interp(h, (0, .07, .20, .52, .66, 1), (.105, .070, .056, .050, .033, .036))       # demi-largeur : s'évase au seuil, s'affine entre les vitres
        e = np.interp(h, (0, .5, 1), (.085, .070, .045))
        X = np.minimum(D - P - .004, np.interp(Y, Y, lisse(D)) - .026)
        Y = np.r_[Y[0] - .05, Y[1:-1], min(Y[-1] + .04, float(max(a1[1], b1[1])) - .004)]                    # le pied descend dans le seuil, la tête entre dans le brancard
        R = [[(sg * (x - q * ee), y, j + s * ww) for x, y, j, ww, ee in zip(X, Y, J, w, e)] for q, s in ((1, 1), (.12, 1), (0, .86), (0, -.86), (.12, -1), (1, -1), (1, 1))]
        ref = (sg * float((X - e / 2).mean()), float(Y.mean()), float(J.mean()))
        E.p('caisse', 'peinture', 1).nappe(np.array(R), ref=ref, fin=False)
        for s in (1, -1):                                             # joint d'encadrement sur chaque arête
            R = [[(sg * (x + dx), y, j + s * (ww * .80 + dz)) for x, y, j, ww in zip(X, Y, J, w)] for dx, dz in ((-.002, -.007), (.0035, -.004), (.0035, .003), (-.002, .006))]
            E.p('caisse', 'ebonite', 1).nappe(np.array(R), ref=(ref[0] - sg * .2, ref[1], ref[2]), fin=False)
        f = lambda t: (float(np.interp(t, h, X)), float(np.interp(t, h, Y)), float(np.interp(t, h, J)), float(np.interp(t, h, w)))
        for t in (.16, .47):                                          # charnières de la porte arrière
            x, y, j, ww = f(t)
            E.p('caisse', 'peinture', 0).boite((sg * (x + .004), y, j - ww * .55), (.012, .060, .030), .003)
        x, y, j, ww = f(.42)                                          # gâche de la porte avant : platine et doigt
        E.p('caisse', 'chrome', 0).boite((sg * (x + .002), y, j + ww * .45), (.006, .050, .030), .002)
        E.p('caisse', 'chrome', 0).boite((sg * (x + .009), y, j + ww * .45), (.014, .012, .012), .002)
        # bas de caisse : il porte le pied du montant, d'une baie à l'autre, derrière le bas des portes ; il s'arrête où le passage de roue remonte
        bas, Q = max(a0[1], b0[1]), []
        for z in np.linspace(float(b0[2]) + .03, float(a1[2]) - .03, 60):
            T = lambda y: next((g for g in (bvh.ray_cast((sg * x9, y, float(z)), (-sg, 0, 0), .3 + .75 * x9)[0] for bvh in (A, B)) if g is not None), None)
            if abs(z - J[0]) > .05 and T(bas + .035) is None:
                if z > J[0]:
                    break
                Q = []
                continue
            g = T(bas + .10) or T(bas + .06)
            if g is not None:
                Q.append((float(z), abs(g[0])))
        if len(Q) > 12:
            Q = np.array(Q)
            xs = np.convolve(np.pad(np.minimum(Q[:, 1], np.interp(Q[:, 0], [J[0] - .1, J[0] + .1], [9, 9])), 3, mode='edge'), k, 'valid') - max(.045, float(P[:6].max()) + .006)
            y0, y1 = bas + .008, bas + .115
            C_ = [(0, y0 + .02), (0, y1 - .02), (-.02, y1), (-.13, y1), (-.13, y0), (-.03, y0), (0, y0 + .02)]
            R = np.array([[(sg * (x + dx), y, z) for z, x in zip(Q[:, 0], xs)] for dx, y in C_])
            E.p('caisse', 'peinture', 1).nappe(R, ref=(sg * float(xs.mean() - .06), (y0 + y1) / 2, float(Q[:, 0].mean())), fin=False)
            for z, x, i in ((Q[0, 0], xs[0], 1), (Q[-1, 0], xs[-1], -1)):      # bouts fermés
                E.p('caisse', 'peinture', 1).boite((sg * (x - .066), (y0 + y1) / 2, float(z)), (.12, y1 - y0 - .012, .006), .002)
        faits.append(cg)
    return faits
