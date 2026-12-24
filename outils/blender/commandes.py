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
    """Où le conducteur pose les mains, repère du véhicule : [centre, axe vers lui, rayon de la jante] ; guidon : axe nul, rayon = demi-écart des poignées. MESURÉ sur le maillage."""
    import numpy as np
    f = lambda n: L[n][0][np.unique([i for q in L[n][1] for i in q])]
    if deux_roues:
        G = [f(n) for n in ('fourche', 'guidon') if n in L]
        if not G:
            return None
        P = np.concatenate(G); P = P[P[:, 1] > P[:, 1].max() - .30]; x = np.abs(P[:, 0]).max(); B = P[np.abs(P[:, 0]) > x - .09]
        return [0.0] + [round(float(v), 3) for v in np.median(B, 0)[1:]] + [0.0, 0.0, 0.0, round(float(x - .06), 3)]
    if 'volant' not in L or 'volant' not in piv:
        return None
    c, a = np.asarray(piv['volant'], float), np.asarray(axes['volant'], float); a = a / np.linalg.norm(a); a = a if a[2] < 0 else -a
    d = f('volant') - c; h = d @ a; r = np.linalg.norm(d - h[:, None] * a, axis=1); R = float(np.percentile(r, 99)); jante = r > R - .03; m = c + a * float(np.median(h[jante]))
    return [round(float(v), 3) for v in (*m, *a, R - .012)]
