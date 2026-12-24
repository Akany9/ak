"""Commandes que la main actionne : chacune devient une pièce à part, avec son axe et sa course, que le jeu anime. Elles sont notées pendant le modelage (debut, fin) et détachées à la toute fin (detacher) : la planche et les portières se construisent comme avant.
Rangs : les mêmes que `enum Bouton` de coeur/include/g1/vehicules.hpp."""
import numpy as np

NOMS = ['cle', 'feux', 'route', 'cligno', 'essuie', 'lave', 'starter', 'allume', 'detresse', 'lunette', 'brouillard', 'ventilateur', 'vitesse', 'frein'] + [q + '_' + p for q in ('glace', 'tire', 'poig') for p in ('avg', 'avd', 'arg', 'ard')]
RANG0 = 93                                                            # première pièce libre de tole.PIECES


def debut(E):
    return {n: L[5] for n, L in E.L.items()}


def fin(E, avant, nom, genre, p, axe, course):
    """genre 'r' : tourne de `course` rad autour de (p, axe) ; 'g' : coulisse de `course` m."""
    if nom not in NOMS or nom in E.__dict__.setdefault('gestes_', {}):
        return
    n = E.piece
    S = np.concatenate(E.L[n][0])[avant.get(n, 0):] if n in E.L else ()
    if len(S):
        x = np.array(axe, float)
        E.gestes_[nom] = (n, genre, np.array(p, float), x / np.linalg.norm(x), float(course), S.min(0), S.max(0))


def composantes(S, F):
    """Morceaux d'un seul tenant, sommets confondus à 0,1 mm près."""
    _, k = np.unique(np.round(S * 1e4).astype(np.int64), axis=0, return_inverse=True)
    k = k.ravel()
    R = np.arange(k.max() + 1 if len(k) else 0)

    def r(i):
        while R[i] != i:
            R[i] = R[R[i]]
            i = R[i]
        return i
    for f in F:
        a = r(k[f[0]])
        for i in f[1:]:
            b = r(k[i])
            if a != b:
                R[b] = a
    C = {}
    for j, f in enumerate(F):
        C.setdefault(r(k[f[0]]), []).append(j)
    return C.values()


def detacher(E):
    """Rend {nom: (genre, pivot, axe, course, centre, pièce porteuse)} ; ce qui n'a pas été retrouvé entier reste fondu dans sa pièce."""
    T, porteuses = {}, {}
    for nom, g in getattr(E, 'gestes_', {}).items():
        porteuses.setdefault(g[0], []).append((nom, g))
    for n, lot in porteuses.items():
        if n not in E.L or not E.L[n][1]:
            continue
        L = E.L[n]
        S = np.concatenate(L[0])
        boites = [(K, S[I].min(0), S[I].max(0)) for K in composantes(S, L[1]) for I in [sorted({i for j in K for i in L[1][j]})]]
        pris = set()
        for nom, (_, genre, p, x, course, a, b) in lot:
            tol = np.array((.05 if nom[:4] in ('glac', 'tire') else .02 if nom[:4] == 'poig' else .006, .006, .006))
            K = [j for q, u, v in boites if (u > a - tol).all() and (v < b + tol).all() for j in q if j not in pris]
            if not K:
                continue
            I = np.array(sorted({i for j in K for i in L[1][j]}))
            if (S[I].max(0) - S[I].min(0) < .55 * (b - a) - .002).any():       # il en manque une partie : on ne détache pas un morceau de poignée
                continue
            pris |= set(K)
            rang = {int(i): k for k, i in enumerate(I)}
            c = (S[I].min(0) + S[I].max(0)) / 2
            d = c - (a + b) / 2                                       # la garniture a pu glisser vers l'intérieur : l'axe la suit
            E.L['b_' + nom] = [[S[I].copy()], [tuple(rang[int(i)] for i in L[1][j]) for j in K], *([q[j] for j in K] for q in L[2:5]), len(I)]
            E.pivot('b_' + nom, p + d, x)
            T[nom] = (genre, p + d, x, course, c, n)
        if pris:
            R = [j for j in range(len(L[1])) if j not in pris]
            U = sorted({int(i) for j in R for i in L[1][j]})
            rang = {i: k for k, i in enumerate(U)}
            E.L[n] = [[S[U]], [tuple(rang[int(i)] for i in L[1][j]) for j in R], *([q[j] for j in R] for q in L[2:5]), len(U)]
    E.commandes_ = T
    return T


def fiche(E):
    r = lambda v, k: [round(float(q), k) for q in v]
    return {n: [g, r(p, 3), r(x, 4), round(q, 3), r(c, 3), m] for n, (g, p, x, q, c, m) in getattr(E, 'commandes_', {}).items()}


def prise(L, piv, axes, deux_roues):
    """Où le conducteur pose les mains, repère du véhicule. MESURÉ sur le maillage.
    Volant : [centre du boudin, axe vers lui, rayon à l'âme du boudin, rayon du boudin, angle de prise au-dessus de l'horizontale]. L'angle est le plus proche de 12° (mains à 9 h et quart) où aucune branche ne gêne les doigts.
    Guidon : [milieu de la poignée gauche, axe nul, son x, rayon de la poignée, 0], puis {direction de la poignée vers le bout, pivot et axe de la fourche}."""
    import numpy as np
    from tole import MATIERES
    f = lambda n: L[n][0][np.unique([i for q in L[n][1] for i in q])]
    if deux_roues:
        n = next((n for n in ('fourche', 'guidon') if n in L), None)
        if not n:
            return None, None
        V, F, M = L[n][0], L[n][1], np.asarray(L[n][2])
        c = np.array([V[list(q)].mean(0) for q in F])
        haut = c[:, 1] > c[:, 1].max() - .45
        bout = haut & (c[:, 0] > c[haut][:, 0].max() - .16)
        for mat in ('ebonite', 'plastique'):                          # la gomme ; au vélo, du plastique
            k = np.flatnonzero(bout & (M == MATIERES.index(mat)))
            if len(k):
                break
        P = V[np.unique([i for q in k for i in F[q]])].astype(float)
        P = P[P[:, 0] > P[:, 0].max() - .115]
        for _ in range(3):                                            # axe de la poignée, câble et collerettes écartés
            o = (P.min(0) + P.max(0)) / 2
            d = np.linalg.svd(P - P.mean(0))[2][0]
            d = d if d[0] > 0 else -d
            o = P.mean(0) + d * ((o - P.mean(0)) @ d)
            q = P - o
            r = np.linalg.norm(q - (q @ d)[:, None] * d, axis=1)
            P = P[np.abs(r - np.median(r)) < .012]
        r4 = lambda v: [round(float(x), 4) for x in v]
        a = np.asarray(axes[n], float)
        return r4(o) + [0.0, 0.0, 0.0, round(float(o[0]), 4), round(float(np.median(r)), 4), 0.0], r4(d) + r4(piv[n]) + r4(a if a[1] > 0 else -a)
    if 'volant' not in L or 'volant' not in piv:
        return None, None
    c, a = np.asarray(piv['volant'], float), np.asarray(axes['volant'], float)
    a = a / np.linalg.norm(a)
    a = a if a[2] < 0 else -a
    d = f('volant') - c
    h = d @ a
    r = np.linalg.norm(d - h[:, None] * a, axis=1)
    haut = np.array([0, 1, 0]) - a * a[1]
    haut /= np.linalg.norm(haut)
    cote = np.cross(haut, a)
    cote = cote if cote[0] > 0 else -cote
    ang = np.arctan2(d @ haut, d @ cote)
    R = float(np.percentile(r, 99.5))
    H, E = [], []
    for k in range(72):                                               # section du boudin, tous les 5° : le reste est branche
        s = (np.abs((ang - np.radians(k * 5) + np.pi) % (2 * np.pi) - np.pi) < np.radians(5)) & (r > R - .050)
        if s.sum() > 5:
            H.append((h[s].min(), h[s].max()))
            E.append(r[s])
    rt = float(np.median([(b - a_) / 2 for a_, b in H]))
    m = c + a * float(np.median([(b + a_) / 2 for a_, b in H]))
    ray = ang[(r > R * .5) & (r < R - 2 * rt - .012)]                 # branches
    def libre(x):
        y = np.radians(x)
        return min((float(np.degrees(np.abs((ray - z + np.pi) % (2 * np.pi) - np.pi).min())) for z in (y, np.pi - y)), default=90.0) if len(ray) else 90.0
    x = max(range(0, 56, 2), key=lambda x: min(libre(x), 16.0) - .12 * abs(x - 12))
    return [round(float(v), 3) for v in (*m, *a, R - rt, rt, np.radians(x))], None

