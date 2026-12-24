# Cohérence mécanique, mesurée sur le maillage : chaque pièce tient à quelque chose dans l'ensemble qui la porte, chaque moyeu rejoint son essieu, chaque ouvrant s'arrête avant de heurter la tôle.
import math
import numpy as np
from mathutils.bvhtree import BVHTree
import ouvrants
from tole import M, MATIERES

CONTACT = .006                                                       # au-delà de 6 mm, une pièce flotte
SEULES = ('a_', 'maillon', 'rotor', 'anticouple', 'helice', 'roue', 'galet', 'barbotin', 'poulie', 'gyro', 'pli_', 'v_pav', 'v_par', 'b_')
VITRES = (M['verre'], M['marquage'])


def porteur(E, nom):
    """L'ensemble rigide dont la pièce fait partie : portière, capot, coffre, tourelle, canon, volant, sinon la caisse. None : organe tournant, jugé à part."""
    p = getattr(E, 'parents_', {})
    for _ in range(3):
        nom = E.suit.get(nom, nom)
    if nom.startswith(SEULES):
        return None
    if nom == 'logo_v':
        return 'volant'
    if nom.startswith('porte_') or nom in ('capot', 'coffre'):
        return nom if nom in E.pivots else 'fixe'
    return nom if nom in ('tourelle', 'canon', 'volant', 'fourche') else 'tourelle' if p.get(nom) == 'tourelle' else 'fixe'


class Lot:
    """Les faces d'un ensemble, rangées par morceaux d'un seul tenant."""
    def __init__(s, E, noms):
        s.E, s.noms, P, s.F, s.face, b = E, noms, [], [], [], 0
        s.base = {}
        for n in noms:
            S = np.concatenate(E.L[n][0])
            s.base[n] = b
            P.append(S)
            s.F += [tuple(int(i) + b for i in f) for f in E.L[n][1]]
            s.face += [(n, k) for k in range(len(E.L[n][1]))]
            b += len(S)
        s.P = np.concatenate(P).astype(float)
        p = list(range(b))

        def t(i):
            while p[i] != i:
                p[i] = p[p[i]]
                i = p[i]
            return i
        for f in s.F:
            a = t(f[0])
            for i in f[1:]:
                p[t(i)] = a
        K, vus = {}, sorted({i for f in s.F for i in f})
        for i, k in zip(vus, map(tuple, (s.P[vus] / .0008).round().astype(int).tolist())):
            if k in K:
                p[t(i)] = t(K[k])
            else:
                K[k] = i
        s.co = [t(f[0]) for f in s.F]
        s.pere = {k: k for k in s.co}
        s.arbre()
        for a, b_ in s.B.overlap(s.B):
            s.unir(s.co[a], s.co[b_])

    def arbre(s):
        s.B = BVHTree.FromPolygons(s.P.tolist(), s.F)

    def tete(s, i):
        while s.pere[i] != i:
            s.pere[i] = s.pere[s.pere[i]]
            i = s.pere[i]
        return i

    def unir(s, a, b):
        s.pere[s.tete(a)] = s.tete(b)

    def groupes(s):
        G = {}
        for j, k in enumerate(s.co):
            G.setdefault(s.tete(k), []).append(j)
        return G

    def ecart(s, r, J, d=.6, pas=(.006, .02, .06, .2)):
        """Écart au plus proche voisin, et couples de points en regard : [(distance, ici, là, morceau)], du plus proche au plus lointain."""
        I = sorted({i for j in J for i in s.F[j]})
        Q = s.P[I[::max(1, len(I) // 160)]]
        if len(J) < 400:
            Q = np.concatenate([Q, [s.P[list(s.F[j])].mean(0) for j in J[::max(1, len(J) // 80)]]])
        for q in (*pas, d):
            R = []
            for a in Q:
                m = None
                for p, n, j, e in s.B.find_nearest_range(a.tolist(), q):
                    if e is not None and (m is None or e < m[0]) and s.tete(s.co[j]) != r:
                        m = (e, a, np.array(p), s.co[j])
                if m:
                    R.append(m)
            if R:
                return sorted(R, key=lambda x: x[0])
        return []


def patte(E, piece, a, b, r, interieur):
    """Entretoise boulonnée de a vers b, noyée de 3 mm à chaque bout, embase du côté de la structure."""
    a, b = np.array(a, float), np.array(b, float)
    d = np.linalg.norm(b - a)
    u = (b - a) / max(d, 1e-9)
    E.p(piece, 'plastique' if interieur else 'chassis', 0).cyl(a - u * .003, b + u * .003, r, n=8)
    if d > .02 and not interieur:
        E.tour(b - u * .005, b + u, [(0, 0), (0, r * 2.1), (.007, r * 2.1), (.007, 0)], 8)


def rattacher(E, c):
    """Petites pièces plaquées au contact, grandes tenues par des pattes, moyeux reliés. Rend ce qui reste sans attache."""
    if not hasattr(E, 'suit'):
        E.suit = {}
    reste, U = [], {}
    if c['z'] and c['voie'] and c['genre'] in ('roues', 'remorque', 'canon', 'artillerie') or c['z'] and c['voie'] and 'roue_av' in E.L:
        moyeux(E, c)
    for n in E.L:
        q = porteur(E, n)
        if q and E.L[n][1]:
            U.setdefault(q, []).append(n)
    for q, noms in U.items():
        for tour in range(5):
            s = Lot(E, noms)
            G = s.groupes()
            for _ in range(6):                                         # contacts à moins de 6 mm, de proche en proche
                n0 = len(G)
                for r, J in sorted(G.items(), key=lambda x: len(x[1])):
                    r = s.tete(r)
                    R = s.ecart(r, J, CONTACT, (CONTACT,)) if n0 > 1 else []
                    if R:
                        s.unir(r, R[0][3])
                G = s.groupes()
                if len(G) == n0:
                    break
            if len(G) < 2:
                break
            aire = {r: float(np.prod(np.sort(np.ptp(s.P[sorted({i for j in J for i in s.F[j]})], axis=0))[1:])) * (len(J) ** .25) for r, J in G.items()}
            corps, O, libre = max(aire, key=aire.get), [], []
            for r, J in G.items():
                if r != corps:
                    R = s.ecart(r, J)
                    (O if R else libre).append((R[0][0] if R else 9, r, J, R))
            pris, fait = set(), 0
            for e, r, J, R in sorted(O, key=lambda x: x[0]):
                v = s.tete(R[0][3])
                if e <= CONTACT:
                    s.unir(r, v)
                    continue
                if r in pris or v in pris or s.tete(r) != r:
                    continue
                n = s.face[J[0]][0]
                I = sorted({i for j in J for i in s.F[j]})
                t = float(np.ptp(s.P[I], axis=0).max())
                vitre = all(E.L[s.face[j][0]][2][s.face[j][1]] in VITRES for j in J)
                dedans = n in ('interieur', 'volant') or n.startswith('radio')
                fixe_ = {s.face[j][0] for j in J}
                if vitre and e > .12:
                    continue
                bouge = not any(m in E.pivots and m not in U and m not in ('logo',) and m != q for m in fixe_)
                if bouge and (vitre or (t < .40 and e <= .045) or (dedans and t < .8 and e <= .10)):
                    w = R[0][2] - R[0][1]
                    w = w * (1 + .0012 / max(e, 1e-6))
                    for m in fixe_:                                    # déplacement dans les tableaux d'origine
                        K = np.array([i - s.base[m] for i in I if s.base[m] <= i < s.base[m] + E.L[m][5]], int)
                        d = 0
                        for k, T in enumerate(E.L[m][0]):
                            w_ = K[(K >= d) & (K < d + len(T))] - d
                            if len(w_):
                                T = np.array(T, float)
                                T[w_] += w
                                E.L[m][0][k] = T
                            d += len(T)
                elif not vitre and e <= .45:
                    C = [R[0]]
                    for x in R[1:]:
                        if x[0] > e * 1.35 + .012 or len(C) > 3:
                            break
                        if min(np.linalg.norm(x[1] - y[1]) for y in C) > max(.16, t * .3):
                            C.append(x)
                    for x in C:
                        patte(E, n, x[1], x[2], min(.022, .004 + .010 * t), dedans)
                else:
                    continue
                pris |= {r, v}
                fait += 1
            if not fait:
                G = s.groupes()
                corps = s.tete(corps)
                for r, J in G.items():
                    if r != corps:
                        I = sorted({i for j in J for i in s.F[j]})
                        reste.append((q, s.face[J[0]][0], MATIERES[E.L[s.face[J[0]][0]][2][s.face[J[0]][1]]], len(J), s.P[I].mean(0).round(2).tolist(), np.ptp(s.P[I], axis=0).round(3).tolist()))
                break
    return reste


def moyeux(E, c):
    """Fusée et tambour entre le voile de la roue et la pièce de suspension la plus proche, quand rien ne les relie."""
    N = [n for n in E.L if porteur(E, n) == 'fixe' and n not in ('interieur',) and not n.startswith(('v_', 'radio', 'logo'))]
    P, F, b = [], [], 0
    for n in N:
        S = np.concatenate(E.L[n][0])
        P.append(S)
        F += [tuple(int(i) + b for i in f) for f in E.L[n][1]]
        b += len(S)
    if not F:
        return
    P = np.concatenate(P)
    B = BVHTree.FromPolygons(P.tolist(), F)
    for k, z in enumerate(c['z']):
        n = 'roue_av' if k == 0 or 'roue_ar' not in E.L else 'roue_ar'
        if n not in E.L:
            continue
        S, R = np.concatenate(E.L[n][0]), c['rayon']
        w = c['voie_av' if k == 0 and 'voie_av' in c else 'voie'] / 2
        if (w < .5 and c['genre'] in ('avion', 'helico')) or 'jambe_g' in E.pivots:      # roulette avant, train rentrant : l'axe est sur la jambe, un moyeu sur la coque resterait en l'air
            continue
        o = np.array([w, R, z])
        F_ = E.L[n][1]
        T = BVHTree.FromPolygons((S + o).tolist(), [tuple(int(i) for i in f) for f in F_])
        t = [F[j] for _, j in T.overlap(B)]
        if t and any(np.hypot(*(P[list(f)].mean(0)[1:] - o[1:])) < R * .5 for f in t):
            continue
        r = np.hypot(S[:, 1], S[:, 2])
        h = S[(r < R * .45) & (r > R * .02)]
        xi = float(h[:, 0].min()) if len(h) else 0.0                   # face intérieure du voile
        a = o + (xi + .012, 0, 0)
        q = B.ray_cast((a - (.02, 0, 0)).tolist(), (-1, 0, 0), c['voie'])
        x = q[0][0] - .015 if q[0] is not None and q[0][0] > .02 else .0
        E.p('caisse', 'fonte', 1).cyl(a, (max(x, a[0] - .16), R, z), R * .17, n=14, sym=True)
        E.m('chassis', 1).cyl((a[0] - .03, R, z), (x, R, z), R * .085, n=10, sym=True)


def eventail(F):
    """Triangles en éventail et face d'origine."""
    T = [(f[0], f[k], f[k + 1], i) for i, f in enumerate(F) for k in range(1, len(f) - 1)]
    T = np.array(T, int).reshape(-1, 4)
    return T[:, :3], T[:, 3]


def segments(A, B):
    """Triangles croisés deux à deux : bouts du segment commun et masque des vrais croisements (ni coplanaires, ni simple frôlement)."""
    na, nb = np.cross(A[:, 1] - A[:, 0], A[:, 2] - A[:, 0]), np.cross(B[:, 1] - B[:, 0], B[:, 2] - B[:, 0])
    d = np.cross(na, nb)
    l = np.linalg.norm(d, axis=1)
    bon = l > .05 * np.linalg.norm(na, axis=1) * np.linalg.norm(nb, axis=1) + 1e-14
    d /= np.maximum(l, 1e-14)[:, None]

    def coupe(X, o, n):
        h = np.einsum('ijk,ik->ij', X - o[:, None], n)
        lo, hi, q0 = np.full(len(X), np.inf), np.full(len(X), -np.inf), np.zeros((len(X), 3))
        for i in range(3):
            k = (i + 1) % 3
            m = (h[:, i] > 0) != (h[:, k] > 0)
            u = np.where(m, h[:, i] / np.where(m, h[:, i] - h[:, k], 1), 0)
            q = X[:, i] + (X[:, k] - X[:, i]) * u[:, None]
            s = np.einsum('ij,ij->i', q, d)
            lo, hi = np.where(m & (s < lo), s, lo), np.where(m & (s > hi), s, hi)
            q0 = np.where(m[:, None], q - s[:, None] * d, q0)
        return lo, hi, q0
    a0, a1, o = coupe(A, B[:, 0], nb)
    b0, b1, _ = coupe(B, A[:, 0], na)
    u, v = np.maximum(a0, b0), np.minimum(a1, b1)
    bon &= np.isfinite(u) & np.isfinite(v)
    u, v = np.where(bon, u, 0), np.where(bon, v, 0)
    bon &= v - u > 1e-4
    return o + d * u[:, None], o + d * v[:, None], bon


SOUPLES = {M[n] for n in ('garniture', 'moquette', 'plastique', 'interieur', 'mousse', 'skai', 'chassis', 'caoutchouc', 'ebonite') if n in M}


LIBRES = {M[n] for n in ('bache', 'marquage') if n in M}               # toile qu'on déboutonne, inscriptions


def jumeaux(P):
    """Numéro commun aux sommets confondus : on les déplace ensemble."""
    k = (P / .0008).round().astype(np.int64)
    return np.unique(k[:, 0] * 73856093 ^ k[:, 1] * 19349663 ^ k[:, 2] * 83492791, return_inverse=True)[1]


def degager(P, F, mm, Qf, Ff, mf, nf, chocs, arbre, Tf, plein, dehors):
    """Recule de 8 en 8 mm, 13 cm au plus, les garnitures et doublures prises dans le débattement : celles du panneau vers son milieu, celles de la caisse vers l'intérieur."""
    if not len(P):
        return
    J, Jf, m = jumeaux(P), jumeaux(Qf), (P.min(0) + P.max(0)) / 2
    for _ in range(16):
        A, B = set(), set()
        for deg in (15, 25, 40, 60):
            if deg > plein + 5:
                break
            for j, a in {q[2:] for q in chocs(deg)}:
                if mm[a] in SOUPLES:
                    A.add(a)
                elif (mf[j] in SOUPLES or nf[j] == 'interieur') and not nf[j].startswith(('pc_', 'tourelle')):
                    B.add(j)
        if not A and not B:
            break
        if A:
            A = np.isin(J, J[sorted({i for a in A for i in F[a]})])
            d = m - P[A]
            d -= np.outer(d @ dehors, dehors)
            P[A] += d / np.maximum(np.linalg.norm(d, axis=1), .02)[:, None] * .008
        if B:
            Qf[np.isin(Jf, Jf[sorted({i for j in B for i in Ff[j]})])] -= dehors * .008
            arbre[0] = BVHTree.FromPolygons(Qf[Tf[0]].tolist(), Tf[1])
    # ce qui résiste : petits bouts de garniture cachés dans la feuillure, supprimés
    A, B = set(), set()
    for deg in (15, 20, 30, 45):
        for j, a in {q[2:] for q in chocs(deg)} if deg <= plein + 5 else ():
            if mm[a] in SOUPLES:
                A.add(a)
            elif mf[j] in SOUPLES and nf[j] in ('caisse', 'interieur'):
                B.add(j)
    aire = lambda X, G, K: sum(np.linalg.norm(np.cross(X[G[k][1]] - X[G[k][0]], X[G[k][2]] - X[G[k][0]])) for k in K)
    return (A if aire(P, F, A) < .12 else set()), (B if aire(Qf, Ff, B) < .12 else set())


def degarnir(E):
    """Verrières mobiles : ce qui en est noyé sous le dos du fuselage n'existe pas, et empêcherait l'ouverture."""
    S, F = np.concatenate(E.L['caisse'][0]), [f for f, m in zip(E.L['caisse'][1], E.L['caisse'][2]) if MATIERES[m].startswith('peinture')]
    B = BVHTree.FromPolygons(S.tolist(), [tuple(int(i) for i in f) for f in F])
    for n in ('porte_avg', 'porte_avd', 'v_avg', 'v_avd'):
        t = E.suit.get(n, n)
        if n not in E.L or t not in E.axes or abs(E.axes[t][1]) > .5:
            continue
        L = E.L[n]
        P = np.concatenate(L[0])
        K = []
        for k, f in enumerate(L[1]):
            p = P[list(f)].mean(0) + (0, .004, 0)
            if B.ray_cast(p.tolist(), (0, 1, 0), 3.)[0] is None or B.ray_cast(p.tolist(), (.8 if p[0] > 0 else -.8, .6, 0), 3.)[0] is None:
                K.append(k)
        if len(K) > .3 * len(L[1]):
            E.L[n] = [L[0], *([x[k] for k in K] for x in L[1:5]), L[5]]


def oter(E, noms, K):
    """Supprime les faces de rangs K, comptés à travers les pièces nommées dans l'ordre."""
    b, K = 0, set(int(k) for k in K)
    for n in noms:
        L = E.L[n]
        m = len(L[1])
        if any(b <= k < b + m for k in K):
            G = [k for k in range(m) if k + b not in K]
            E.L[n] = [L[0], *([x[k] for k in G] for x in L[1:5]), L[5]]
        b += m


def pare_chocs(E):
    """Une porte arrière passe au-dessus du pare-chocs : s'il la croise, on le descend, 12 cm au plus."""
    if 'pc_ar' not in E.L:
        return
    S = np.concatenate(E.L['pc_ar'][0])
    u = sorted({int(i) for f in E.L['pc_ar'][1] for i in f})
    a, b = S[u].min(0), S[u].max(0)
    d = 0
    for n in ('porte_arg', 'porte_ard', 'coffre'):
        if n in E.L and n in E.pivots and n in E.axes:
            P = np.concatenate(E.L[n][0])
            P = P[sorted({int(i) for f in E.L[n][1] for i in f})]
            P = P[(P[:, 2] < b[2] + .25) & (P[:, 0] > a[0]) & (P[:, 0] < b[0])]
            if len(P) and a[1] < P[:, 1].min() < b[1] + .012:
                d = max(d, b[1] + .012 - P[:, 1].min())
    if 0 < d <= .12:
        E.L['pc_ar'][0] = [np.asarray(T, float) - (0, d, 0) for T in E.L['pc_ar'][0]]


def courses(E, c):
    """Mesure la course libre de chaque ouvrant : on l'ouvre de 5 en 5 degrés jusqu'au premier choc franc (les 15 premiers degrés dégagent la feuillure), puis on rend 3 degrés."""
    E.courses_ = dict(getattr(E, 'courses_', None) or {})
    if c['genre'] in ('avion', 'helico'):
        degarnir(E)
    E.butees_ = {}
    if c['genre'] == 'roues':
        pare_chocs(E)
    for nom, t in ouvrants.table(E, c).items():
        if t[0] != 'r':
            continue
        mob = [n for n in E.L if n == nom or E.suit.get(n) == nom]
        P, F, b = [], [], 0
        mob_m = []
        for n in mob:
            S = np.concatenate(E.L[n][0])
            P.append(S)
            F += [tuple(int(i) + b for i in f) for f in E.L[n][1]]
            mob_m += E.L[n][2]
            b += len(S)
        P, p, x = np.concatenate(P), np.array(t[1]), np.array(t[2])
        tour = getattr(E, 'parents_', {}).get(nom) == 'tourelle'
        Pf, Ff, qui, mat, b = [], [], [], [], 0
        for n in E.L:
            if n in mob or n.startswith(SEULES) or nom + n in ('porte_argporte_ard', 'porte_ardporte_arg') or (tour and porteur(E, n) != 'tourelle') or (not tour and porteur(E, n) in ('canon',)):
                continue
            S = np.concatenate(E.L[n][0])
            Pf.append(S)
            Ff += [tuple(int(i) + b for i in f) for f in E.L[n][1]]
            qui += [n] * len(E.L[n][1])
            mat += E.L[n][2]
            b += len(S)
        if not Ff:
            continue
        Qf = np.concatenate(Pf)
        T = [P @ R.T + o for R, o in (ouvrants.pose(t, u) for u in np.linspace(0, 1, 9))]
        bas, haut = np.min([q.min(0) for q in T], 0) - .1, np.max([q.max(0) for q in T], 0) + .1     # volume balayé : le reste ne compte pas
        plat, deb = np.array([i for f in Ff for i in f]), np.cumsum([0] + [len(f) for f in Ff[:-1]])
        lo, hi = np.minimum.reduceat(Qf[plat], deb), np.maximum.reduceat(Qf[plat], deb)
        K = np.nonzero(((hi > bas) & (lo < haut)).all(1))[0]
        if not len(K):
            continue
        Ff, qui_, mat = [Ff[k] for k in K], [qui[k] for k in K], [mat[k] for k in K]
        (Tm, Om), (Tf, Of) = eventail(F), eventail(Ff)
        utiles, Tc = np.unique(Tf, return_inverse=True)
        Tc = Tc.reshape(-1, 3).tolist()
        arbre = [BVHTree.FromPolygons(Qf[utiles].tolist(), Tc)]
        garde = .17 if nom == 'capot' else .15 if nom.startswith('porte') and c['genre'] == 'roues' and abs(x[1]) > .5 else .12     # l'épaisseur de la porte tourne dans sa feuillure

        def chocs(deg):
            R, o = ouvrants.pose(t, min(1, deg / plein))
            Q = P @ R.T + o
            O = np.array(BVHTree.FromPolygons(Q.tolist(), Tm.tolist()).overlap(arbre[0]), int).reshape(-1, 2)
            if not len(O):
                return []
            g, h, bon = segments(Q[Tm[O[:, 0]]], Qf[Tf[O[:, 1]]])
            m = (g + h) / 2
            w = m - p
            bon &= np.linalg.norm(w - np.outer(w @ x, x), axis=1) > garde
            bon &= np.array([mat[Of[k]] not in LIBRES and mob_m[Om[l]] not in LIBRES for l, k in O], bool)
            C = [(float(np.linalg.norm(h[k] - g[k])), m[k], int(Of[O[k, 1]]), int(Om[O[k, 0]])) for k in np.nonzero(bon)[0]]
            return C
        plein, n = math.degrees(t[3]), None
        d = np.cross(x, (P.min(0) + P.max(0)) / 2 - p)                 # sens dans lequel le panneau part
        d /= max(1e-9, np.linalg.norm(d))
        P0, Q0 = P.copy(), Qf.copy()
        fixes = [n_ for n_ in E.L if n_ in set(qui)]
        nettoyer = c['genre'] in ('roues', 'remorque') and not E.parents_.get(nom) if hasattr(E, 'parents_') else c['genre'] == 'roues'
        if nettoyer:
            otes = degager(P, F, mob_m, Qf, Ff, mat, qui_, chocs, arbre, (utiles, Tc), plein, d) or (set(), set())
            for noms, X, X0 in ((mob, P, P0), (fixes, Qf, Q0)):
                b = 0
                for n_ in noms:
                    l = sum(len(T) for T in E.L[n_][0])
                    if np.abs(X[b:b + l] - X0[b:b + l]).max(initial=0) > 1e-6:
                        E.L[n_][0] = [X[b:b + l].copy()]
                    b += l
            oter(E, mob, sorted(otes[0]))
            oter(E, fixes, sorted(K[j] for j in otes[1]))
            fini = lambda C: [q for q in C if q[3] not in otes[0] and q[2] not in otes[1]]
        else:
            fini = list
        for deg in np.arange(15, plein + 4.9, 5):
            C = fini(chocs(deg))
            if sum(q[0] for q in C) > .10:                              # plus de 10 cm de tôle qui se croise
                n = deg
                l, m, j, a = max(C, key=lambda q: q[0])
                E.butees_[nom] = (float(deg - 5), qui_[j], MATIERES[mat[j]], m.round(2).tolist(), round(sum(q[0] for q in C), 2), MATIERES[mob_m[a]])
                break
        if n is not None and n - 3 >= 35:                              # en dessous, ce n'est pas une butée mais une faute de forme : à reprendre à la main
            E.courses_[nom] = float(n - 3)


def au_sol(E, c):
    """Une rampe ou un abattant s'arrête au sol : la course est réduite jusqu'à ce que rien ne descende sous 1 cm."""
    for nom, t in ouvrants.table(E, c).items():
        if t[0] != 'r':
            continue
        P = np.concatenate([np.concatenate(E.L[n][0])[sorted({int(i) for f in E.L[n][1] for i in f})] for n in E.L if n == nom or E.suit.get(n) == nom])
        if P[:, 1].min() < .01:
            continue
        plein = math.degrees(t[3])
        for u in np.linspace(1, .1, 46):
            R, o = ouvrants.pose(t, u)
            if (P @ R.T + o)[:, 1].min() >= .01:
                break
        if u < 1:
            E.courses_[nom] = round(plein * float(u), 1)


def passages_de_roues(E, c, jeu=.035, lateral=.03):
    """Rien ne traverse un pneu : tout ce qui entre dans son volume (plus un jeu) est découpé, puis refermé par un passage de roue, joue et voûte, qui rejoint exactement la découpe.
    Une petite pièce prise de côté (ressort, butée, bras) est repoussée vers l'axe. Rend le nombre de faces découpées."""
    import cockpits
    if c['genre'] not in ('roues', 'remorque') or not c['z']:
        return 0
    total = 0
    for k, z in enumerate(c['z']):
        nr = 'roue_av' if k == 0 else 'roue_ar'
        voie = c['voie_av' if k == 0 and 'voie_av' in c else 'voie']
        if nr not in E.L or not voie:
            continue
        W = np.concatenate(E.L[nr][0])
        r = np.hypot(W[:, 1], W[:, 2])
        W = W[r > r.max() * .85]
        rm, x0, x1 = float(r.max()), float(W[:, 0].min() + voie / 2), float(W[:, 0].max() + voie / 2)
        Rt, xj, o = rm + jeu, x0 - lateral, np.array((0., c['rayon'], z))
        for sg in (1, -1):
            tri = {}
            for n in ('caisse', 'interieur'):
                if n not in E.L:
                    continue
                L = E.L[n]
                S = np.concatenate(L[0])
                L[0][:] = [S]
                tri[n] = np.zeros(len(L[1]), bool)
                J = jumeaux(S)
                for K in ouvrants.composantes(int(J.max()) + 1, [tuple(int(J[i]) for i in f) for f in L[1]]):
                    I = np.array(sorted({int(i) for q in K for i in L[1][q]}))
                    P = S[I] * (sg, 1, 1)
                    d = np.hypot(P[:, 1] - o[1], P[:, 2] - z)
                    if P[:, 0].max() < x0 or P[:, 0].min() > x1 or P[:, 1].min() > o[1] + Rt or P[:, 2].min() > z + Rt or P[:, 2].max() < z - Rt:
                        continue
                    if d.max() < rm * .60 or d.max() < rm * .85 and np.ptp(P[:, 1]) > .3 * rm and math.hypot(float((P[:, 1].max() + P[:, 1].min()) / 2 - o[1]), float((P[:, 2].max() + P[:, 2].min()) / 2 - z)) < rm * .25:
                        continue                                      # moyeu, tambour, fusée, essieu : dans la jante
                    larg, q = np.ptp(P[:, 0]), P[:, 0].max() - xj
                    if P[:, 0].min() > .05 and larg < .20 and 0 < q < .28 and P[:, 0].mean() < x0 + .5 * (x1 - x0) and len(K) < 400 and np.ptp(P[:, 2]) < 2.9 * rm and MATIERES[L[2][K[0]]] != 'marquage':
                        S[I, 0] -= sg * q
                        continue
                    tri[n][K] = True
            if not any(t.any() for t in tri.values()):
                continue
            chutes = []
            C = [(Rt * math.cos(t), Rt * math.sin(t)) for t in np.linspace(0, 2 * math.pi, 48, endpoint=False)]
            total += cockpits.trouer(E, C, o, (0, 0, sg), (0, 1, 0), (-x1 - .02, -xj), tuple(tri), None, chutes, tri)
            fermer(E, chutes, sg, o, Rt, xj)
            dessous(E, sg, o, Rt, xj)
    if getattr(E, 'C_', None) and not E.C_.r.get('cabine') and 'interieur' in E.L:           # aucune moquette sous le bas de caisse
        C, L = E.C_, E.L['interieur']
        S = np.concatenate(L[0])
        I = np.array(sorted({int(i) for f, m in zip(L[1], L[2]) if MATIERES[m] == 'moquette' for i in f}), int)
        if len(I):
            y = np.array([float(C.bas(C.dz(q))) for q in S[I, 2]]) + .015
            S[I, 1] = np.where(np.abs(S[I, 0]) > .30, np.maximum(S[I, 1], y + .01), S[I, 1])
        L[0][:] = [S]
    return total


def dessous(E, sg, o, Rt, xj):
    """Tôle de plancher vue de dessous : elle joint le passage de roue aux côtés de la caisse, devant, derrière et vers l'axe."""
    C = getattr(E, 'C_', None)
    if C is None:
        return
    S = np.concatenate(E.L['caisse'][0])
    B = BVHTree.FromPolygons(S.tolist(), [tuple(int(i) for i in f) for f in E.L['caisse'][1]])
    Y = [g[0][1] for a in (-1, 1) for x in (.30, .42) for g in [B.ray_cast((sg * (xj - x), -1., o[2] + a * (Rt + .12)), (0, 1, 0), 2.6)] if g[0] is not None and g[0][1] > .15]
    if not Y:
        return
    y0 = float(np.median(Y)) + .005
    if not o[1] - .30 < y0 < o[1] + Rt * .9:
        return
    c_ = math.sqrt(max(0., Rt ** 2 - (y0 - o[1]) ** 2))
    a_ = math.asin(max(-1., min(1., (y0 - o[1]) / Rt)))
    G = [(sg * (xj - .002), o[1] + Rt * math.sin(t), o[2] + Rt * math.cos(t)) for t in np.linspace(a_, math.pi - a_, 30)]
    E.p('caisse', 'chassis', 1).poser(np.array(G), [tuple(range(len(G)))], ref=(0, o[1], o[2]))      # joue pleine, derrière celle de la découpe
    for x0, a, b in ((xj - .32, -c_, c_), (None, c_, c_ + .62), (None, -c_ - .62, -c_)):
        G = []
        for t in np.linspace(a, b, 7):
            z = o[2] + t
            d = float(C.dz(z))
            if not .02 < d < float(C.r['roues'][2] if 'roues' in C.r else 9e9) - .02:
                continue
            y = max(y0, float(C.bas(d)) + .012)
            if x0 is not None:
                X = (x0, xj)
            else:
                X = (xj - .32, float(C.flanc(d, y + .02)) - .012)
            G.append([(sg * x, y, z) for x in X])
        if len(G) > 1:
            E.p('caisse', 'chassis', 1).nappe(np.array(G), ref=(0, 9, o[2]), fin=False)


def fermer(E, chutes, sg, o, Rt, xj):
    """Joue et voûte du passage de roue, taillées dans ce que la découpe a retiré ; tôle côté roue, garniture côté habitacle, 4 mm derrière."""
    N_, pas = 48, 2 * math.pi / 48
    for nom in ('caisse', 'interieur'):
        joue, voute, sol, e = [], {}, None, .004 if nom == 'interieur' else 0.
        for n_, m, nv, P in chutes:
            P = np.array(P)
            if n_ != nom or MATIERES[m] in ('marquage', 'acier', 'fonte', 'chrome', 'ebonite', 'verre') or len(P) < 3:
                continue
            N = np.cross(P[1:-1] - P[0], P[2:] - P[0]).sum(0)
            l = float(np.linalg.norm(N))
            if l < 1e-9:
                continue
            r = np.hypot(P[:, 1] - o[1], P[:, 2] - o[2])
            if abs(N[0]) > .30 * l:                                   # flanc : sa projection fait la joue, ses bords posés sur le cercle portent la voûte
                joue.append((m, [(p[1], p[2]) for p in P]))
                for p, q, a, b in zip(P, np.roll(P, -1, 0), r, np.roll(r, -1)):
                    if min(a, b) > Rt * .985:
                        t = math.atan2((p[1] + q[1]) / 2 - o[1], (p[2] + q[2]) / 2 - o[2])
                        i = int(t % (2 * math.pi) / pas) % N_
                        voute[i] = max(voute.get(i, (0,))[0], float(p[0] * sg), float(q[0] * sg)), m
            elif abs(N[1]) > .7 * l and np.ptp(P[:, 0]) > .04 and P[:, 1].max() < o[1] + Rt * .97:      # plancher : la voûte part de lui
                y, x = float(P[:, 1].mean()), float((P[:, 0] * sg).max())
                sol = (min(sol[0], y), max(sol[1], x), m) if sol else (y, x, m)
        if sol:
            y, x, m = sol
            T = [i for i in range(N_) if o[1] + Rt * math.sin((i + .5) * pas) > y - .01 and math.sin((i + .5) * pas) > -.6]
            for i in T:
                voute[i] = max(voute.get(i, (0,))[0], x), m
            t = sorted({((i + 12) % N_) + k for i in T for k in (0, 1)})
            if len(t) > 2:
                joue.append((m, [(max(y - .01, o[1] + (Rt + e) * math.sin((q - 12) * pas)), o[2] + (Rt + e) * math.cos((q - 12) * pas)) for q in t]))
        mat = lambda m: MATIERES[m] if MATIERES[m] in ('moquette', 'garniture', 'peinture', 'plastique') else 'chassis'
        for m, P in joue:
            E.p(nom, mat(m), 1).poser(np.array([(sg * (xj - e), y, z) for y, z in P]), [tuple(range(len(P)))], ref=(sg * 9, o[1], o[2]) if e else (0, o[1], o[2]))
        for i, (x, m) in voute.items():
            if x < xj + .004:
                continue
            G = np.array([[(sg * u, o[1] + (Rt + e) * math.sin(t), o[2] + (Rt + e) * math.cos(t)) for t in (i * pas, (i + 1) * pas)] for u in (xj - e, x)])
            c_ = np.array((sg * (xj + x) / 2, o[1], o[2]))
            E.p(nom, mat(m), 1).nappe(G, ref=tuple(c_) if e else tuple(c_ + 20 * (G.reshape(-1, 3).mean(0) - c_)), fin=False)


def rentrer(E):
    """Rien de l'habitacle ne traverse la tôle : un sommet de garniture passé dehors revient 8 mm derrière la peau. Rend le nombre de sommets repris."""
    P, F = [], []
    b = 0
    for n, L in E.L.items():
        if n in E.pivots and not n.startswith(('porte_', 'coffre', 'capot')) and n != 'caisse' or n in ('interieur',):
            continue
        S = np.concatenate(L[0]) if L[0] else np.zeros((0, 3))
        K = [k for k in range(len(L[1])) if L[2][k] in PEAU]
        if K:
            P.append(S)
            F += [tuple(int(i) + b for i in L[1][k]) for k in K]
            b += len(S)
    if not F or 'interieur' not in E.L:
        return 0
    P = np.concatenate(P)
    B = BVHTree.FromPolygons(P.tolist(), F)
    z0, z1 = float(P[:, 2].min()) + .7, float(P[:, 2].max()) - .7
    if z0 >= z1:
        return 0
    n = 0
    for nom in ('interieur', 'caisse', 'coffre'):
        if nom not in E.L:
            continue
        L = E.L[nom]
        S = np.concatenate(L[0])
        for i in sorted({int(i) for k in range(len(L[1])) if nom == 'interieur' or L[2][k] in SOUPLES_ for i in L[1][k]}):
            p = S[i]
            d = np.array([-p[0], 0, min(max(p[2], z0), z1) - p[2]])
            l = float(np.linalg.norm(d))
            if l < .3:
                continue
            d /= l
            g = B.ray_cast((p + d * 1e-4).tolist(), d.tolist(), .34 if nom == "interieur" else .16)
            if g[0] is not None and float(np.dot(g[1], d)) < -.25:
                S[i] = np.array(g[0]) + d * .008
                n += 1
        L[0][:] = [S]
    return n


PEAU = {M[k] for k in ('peinture', 'peinture2')}
SOUPLES_ = {M[k] for k in ('garniture', 'moquette', 'interieur', 'skai')}


def nettoyer(E):
    """Dernier passage : faces écrasées, faces en double (même place, à .2 mm) et sommets que plus rien n'utilise. Rend (écrasées, doubles, sommets retirés)."""
    a = b = c = 0
    for nom, L in E.L.items():
        if not L[1]:
            continue
        S = np.concatenate(L[0])
        q = np.unique(np.round(S / 2e-4).astype(np.int64), axis=0, return_inverse=True)[1].ravel()
        vus, G = set(), []
        for k in range(len(L[1]) - 1, -1, -1):                        # la dernière posée gagne : c'est elle qui habille
            f = [int(i) for i in L[1][k]]
            w = [int(q[i]) for i in f]
            t = frozenset(w)
            if len(t) > 2:
                P = S[f]
                n = np.cross(P[1:-1] - P[0], P[2:] - P[0]).sum(0)
            if len(t) < 3 or float(n @ n) < 1e-16:
                a += 1
                continue
            if t in vus:
                b += 1
                continue
            vus.add(t)
            G.append(k)
        G = G[::-1]
        util = np.zeros(len(S), bool)
        for k in G:
            util[[int(i) for i in L[1][k]]] = True
        c += int((~util).sum())
        neuf = np.cumsum(util) - 1
        L[0][:] = [S[util]]
        L[1][:] = [tuple(int(neuf[int(i)]) for i in L[1][k]) for k in G]
        for j in (2, 3, 4):
            L[j][:] = [L[j][k] for k in G]
        L[5] = int(util.sum())
    return a, b, c
