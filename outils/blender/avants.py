# Faces avant en tôles planes (4×4, camions à capot) : ailes, capot, calandre et joues sont des pièces séparées, cotées sur les plans. Hauteurs en mètres réels, d depuis le pare-chocs.
import math

import equipement as q
import numpy as np
from tole import V, rect2, rond2

QUART = np.linspace(0, math.pi / 2, 7)


def _section(x, yb, y, r, creux=0.0, haut=0.0):
    """Coupe en travers, de la joue droite à la joue gauche : joue droite, congé r, dessus bombé de `haut` ; creux : fruit de la joue."""
    G = [(x - creux, yb), (x - creux * .4, yb + (y - r - yb) * .5), (x, y - r)]
    G += [(x - r + r * math.cos(t), y - r + r * math.sin(t)) for t in QUART[1:]]
    xt = x - r
    G += [(xt * u, y + haut * (1 - u * u)) for u in (.8, .55, .28, 0)]
    return np.array(G + [(-a, b) for a, b in G[-2::-1]])[::-1]


def capot(E, C, dn, dc, xn, xc, yn, yc, r=.05, rn=.05, rf=.05, haut=.03, ym=None, joues=None, nervure=0.0, courbe=.6, face=True, mat='peinture'):
    """Capot, ses joues et son nez. xn, xc : demi-largeurs au nez et à l'auvent ; yn, yc : hauteurs du bord ; joues : bas des joues (None : capot posé sur des ailes) ; rf : arrondi du nez."""
    D = np.r_[np.linspace(dn + rf, dc, 9)]
    def coupe(d, e=0.0):
        t = np.clip((d - dn) / (dc - dn), 0, 1)
        x, y = xn + (xc - xn) * t, yn + (yc - yn) * t ** courbe
        rr = rn + (r - rn) * t
        rr = max(rr - e * .3, .008)
        yb = joues if joues is not None else y - e - rr - .035
        P = _section(max(x - e, .05), yb, y - e, rr, haut=haut)
        if nervure:
            P[:, 1] += nervure * np.clip(1 - np.abs(np.abs(P[:, 0]) / x - .55) / .12, 0, 1)
        return P
    f = lambda d, e, av: np.c_[coupe(d, e), np.full(len(coupe(d)), float(C.z(d)) + av)]
    corps = np.array([f(d, 0, 0) for d in D])
    nez = np.array([f(dn + rf, rf * (1 - math.cos(t)), rf * math.sin(t)) for t in QUART])
    n = corps.shape[1]
    k = 2 if joues is not None else 0                                   # le capot s'arrête au bas du congé, les joues restent
    ref = V(0, (joues or yn - .3) - .1, float(C.z((dn + dc) / 2)))
    E.p('capot', mat, 2).nappe(corps[:, k:n - k], ref=ref, jeu=.003, retour=.018)
    E.m('chassis', 1).doublure(corps[:, k:n - k], .015, ref, 'chassis')
    p = corps[-1, n // 2]
    E.pivot('capot', p, (1, 0, 0))
    if k:
        for a, b in ((0, k + 1), (n - k - 1, n)):
            E.p('caisse', mat, 2).nappe(corps[:, a:b], ref=ref)
            E.m('chassis', 1).nappe(corps[:, a:b] * (.985, 1, 1), ref=ref + (V(9, 0, 0) if corps[0, a, 0] < 0 else V(-9, 0, 0)))
    piece = 'caisse' if k else 'capot'
    E.p(piece, mat, 2).nappe(nez, ref=ref)
    g = nez[-1]
    m = n // 2 + 1
    if face:
        E.nappe(np.array([g[:m], g[::-1][:m]]), ref=ref)
    return dict(z=float(g[0, 2]), x=xn - rf, y0=float(g[:, 1].min()), y1=float(g[:, 1].max()))


def joue_moteur(E, C, dn, dc, x, y0, y1):
    """Doublure d'aile tôlée, visible capot ouvert et par le passage de roue."""
    z0, z1 = float(C.z(dn)), float(C.z(dc))
    for ref in ((9, 0, 0), (-9, 0, 0)):
        E.p('caisse', 'chassis', 1).nappe([[(x, y0, z0), (x, y1, z0)], [(x, y0, z1), (x, y1, z1)]], ref=ref, sym=True)


def aile_dalle(E, C, c, dn, dc, xi, X, ya, yb, yav, rc=.05, rh=.03, passage=1.2, retrait=.0, rond_av=0.0, ya1=None, levre=.012):
    """Aile caisse : flanc plan, face avant plane, arête adoucie, arche de roue découpée. xi : bord intérieur, X : flanc, ya/ya1 : dessus à l'avant et à l'auvent, yb : bas derrière la roue, yav : bas devant, rc : rayon en plan, rh : rayon du dessus."""
    z0, z1 = float(C.z(dn)), float(C.z(dc))
    zr, R = C.zess[0], c['rayon']
    Ra = R * passage
    ya1 = ya if ya1 is None else ya1
    Z = [z1] + [zr + Ra * math.cos(t) for t in np.linspace(math.pi, 0, 19)]
    Z = [z for z in Z if z1 <= z < z0 - rc - .004] + [z0 - rc]
    P = [(X, z, 1.0, 0.0) for z in sorted(Z)]
    P += [(X - rc + rc * math.cos(t), z0 - rc + rc * math.sin(t), math.cos(t), math.sin(t)) for t in QUART[1:]]
    P += [(xi + (X - rc - xi) * u, z0, 0.0, 1.0) for u in (.66, .33, 0)]
    def arche(z):
        return R + math.sqrt(max(0, Ra * Ra - (z - zr) ** 2)) if abs(z - zr) < Ra else (yb if z < zr else yav)
    G, I = [], []
    for x, z, nx, nz in P:
        y = ya1 + (ya - ya1) * np.clip((z - z1) / (z0 - z1), 0, 1)
        b = min(max(arche(z) if nx > .99 else yav, yb if z < zr else yav), y - rh - .01)
        L = [(x, b + (y - rh - b) * u, z) for u in (0, .3, .65, 1)]
        L += [(x - nx * rh * (1 - math.cos(t)), y - rh + rh * math.sin(t) - rond_av * max(0, nz) * 0, z - nz * rh * (1 - math.cos(t))) for t in QUART[1:]]
        a = L[-1]
        L += [(a[0] + (xi - a[0]) * u, y, a[2]) for u in (.5, 1)]
        G.append(L)
    G = np.array(G)
    ref = V((xi + X) / 2, yb - .2, (z0 + z1) / 2)
    E.p('caisse', 'peinture', 2).nappe(G, ref=ref, sym=True)
    H = G[:, :5] - np.array([[(nx * .012, 0, nz * .012)] for _, _, nx, nz in P])
    E.m('chassis', 1).nappe(H, ref=ref + (0, 0, 0), sym=True)
    H = H[::-1]
    # puits : de l'arche vers l'intérieur, lèvre roulée
    k = [i for i, (x, z, nx, _) in enumerate(P) if nx > .99 and abs(z - zr) <= Ra + 1e-6]
    A = G[k, 0]
    E.m('peinture', 1).nappe(np.stack([A + (levre, .018, 0), A + (levre, 0, 0), A - (.02, 0, 0)]), ref=(X, 9, zr), sym=True)
    E.m('chassis', 1).nappe(np.stack([A - (.02, 0, 0), np.c_[np.full(len(A), xi + .02), A[:, 1] + .01, A[:, 2]]]), ref=(X, 9, zr), sym=True)
    # flanc intérieur au droit de la calandre
    if retrait:
        E.m('peinture', 2).nappe([[(xi, yav, z0), (xi, ya - rh, z0), (xi, ya, z0 - rh)], [(xi, yav, z0 - retrait), (xi, ya - rh, z0 - retrait), (xi, ya, z0 - retrait)]], ref=(X, ya / 2, z0 - retrait / 2), sym=True)
    return z0


def optique(E, x, y, z, r, piece='ph_', mat='phare', cercle='chrome', cuve=.012, sym=True, visiere=0.0):
    """Projecteur rond, cercle rapporté et vis ; sym : une paire."""
    for sg, cg in ((1, 'g'), (-1, 'd')) if sym else ((1, 'g'),):
        p = V(sg * x, y, z)
        E.percer([rond2(r * 1.17)], p, (1, 0, 0), (0, 1, 0), prof=.03, ep=(-.16, .16), fond=False)
        h0, h1 = E.hauteurs                                           # jamais noyée : le cercle se pose sur le bord le plus avancé du trou
        p = p + (0, 0, max(0.0, h1 - cuve))
        E.p('caisse', cercle, 1).tour(p - (0, 0, .02), p + (0, 0, 1), [(min(0, h0 - h1) - .03, r * 1.20), (.02 + cuve * .5, r * 1.20), (.024 + cuve, r * 1.13), (.020 + cuve, r * 1.0), (.014, r * .98)], 28)
        pn = piece + cg if piece.endswith('_') else piece
        E.p(pn, mat, 2).tour(p - (0, 0, .02), p + (0, 0, 1), [(.018 + cuve, r * 1.0), (.026 + cuve, r * .80), (.032 + cuve, r * .5), (.034 + cuve, r * .2), (.034 + cuve, 0)], 28)
        if piece.endswith('_') and pn not in E.pivots:
            E.pivot(pn, p)


def grille(E, x, y0, y1, z, n=8, mat='plastique', fond='chassis', vertical=False, cadre=None, ep=.012, prof=.02, bord=.022):
    """Calandre plane : fond sombre, barreaux à section vraie, cadre."""
    E.percer([rect2(-x, x, y0, y1, .010)], (0, 0, z), (1, 0, 0), (0, 1, 0), prof=.045, ep=(-.10, .06), recul=.05)
    E.p('caisse')
    for k in range(n):                                                # lames logées dans l'ouverture, chant avant sous le nu de la tôle
        if vertical:
            E.m(mat, 1).boite((-x + 2 * x * (k + 1) / (n + 1), (y0 + y1) / 2, z - .022), (ep * .6, y1 - y0, .030), .002)
        else:
            E.m(mat, 1).boite((0, y0 + (y1 - y0) * (k + 1) / (n + 1), z - .022), (2 * x, ep * .6, .030), .002)
    E.cal = (0, (y0 + y1) / 2, z, (y1 - y0) / 2)
    if cadre:
        for b in (y0 - bord / 2, y1 + bord / 2):
            E.m(cadre, 1).boite((0, b, z + .003), (2 * x + 2 * bord, bord, .010), .003)
        E.boite((x + bord / 2, (y0 + y1) / 2, z + .003), (bord, y1 - y0, .010), .003, sym=True)


def parechocs(E, z, y, l, h=.15, ep=.055, mat='jante', bouts=.05, blanc=0.0):
    """Profilé en U : âme plane, ailes repliées, bouts arrondis, boulons."""
    X = np.r_[-l / 2, -l / 2 + bouts * .3, -l / 2 + bouts, np.linspace(-l / 2 + .2, l / 2 - .2, 5), l / 2 - bouts, l / 2 - bouts * .3, l / 2]
    f = lambda x: -ep * .8 * max(0, (abs(x) - l / 2 + bouts) / bouts) ** 2
    S = [(-.5, -ep), (-.5, -.012), (-.47, -.003), (-.44, 0), (.44, 0), (.47, -.003), (.5, -.012), (.5, -ep)]
    E.p('pc_av', mat, 2).nappe([[(x, y + a * h, z + b + f(x)) for a, b in S] for x in X], ref=(0, y, z - .5))
    E.m('chassis', 1).nappe([[(x * .995, y + a * h, z - .016 + f(x)) for a in (-.46, .46)] for x in X], ref=(0, y, z + 9))
    for x in (.30, .36):
        E.m('acier', 0).tour((x, y, z - .002), (x, y, 99), [(0, .014), (.010, .013), (.011, 0)], 6, sym=True)
    if blanc:                                                         # bouts peints, conduite de nuit en convoi
        for sg in (1, -1):
            E.p('pc_av', 'marquage', 1).nappe([[(sg * x, y + a * h, z + b + f(x) + .0015) for a, b in S] for x in np.linspace(l / 2 - blanc, l / 2 - .002, 7)], ref=(0, y, z - .5))
    E.pivot('pc_av', (0, y, z - ep))


def charnieres(E, C, porte, x, d, ys):
    for y in ys:
        for sg, cg in ((1, 'g'), (-1, 'd')):
            z = float(C.z(d))
            E.p('porte_' + porte + cg, 'peinture', 0).boite((sg * (x + .008), y, z - .06), (.012, .045, .12), .004)
            E.p('caisse', 'peinture', 0).cyl((sg * (x + .012), y - .028, z), (sg * (x + .012), y + .028, z), .010, n=8)


def grillage(E, f, x, y0, y1, nx, ny, mat='chassis', fond='chassis', r=.0035):
    """Treillis de calandre posé sur la face f(x, y, saillie) ; fond noir derrière. y0, y1 : fonctions de x ou nombres."""
    a, b = (y0 if callable(y0) else lambda _: y0), (y1 if callable(y1) else lambda _: y1)
    X = np.linspace(-x, x, 13)
    ym = (a(0) + b(0)) / 2
    haut_, bas_ = [(u, b(u) - ym) for u in X[::-1]], [(u, a(u) - ym) for u in X]
    E.percer([bas_ + haut_], f(0, ym, 0), (1, 0, 0), (0, 1, 0), prof=.035, ep=(-.16, .08), recul=.05)
    E.p('caisse')
    for k in range(ny):
        v = (k + .5) / ny
        E.m(mat, 0).tube([f(u, a(u) + (b(u) - a(u)) * v, -.010) for u in X], r, 3)
    for u in np.linspace(-x, x, nx + 2)[1:-1]:
        E.m(mat, 0).tube([f(u, a(u), -.012), f(u, b(u), -.012)], r, 3)
    E.cal = (0, ym, float(f(0, ym, 0)[2]), (b(0) - a(0)) / 2)


def nez_large(E, C, c, dc, style='1113'):
    """Mercedes à capot court, relevé sur photographie de face (phares pris pour échelle : 1,56 m d'entraxe) : face large galbée, phares dans la calandre en amande, deux ouïes sur le capot, ailes étroites à bourrelet.
    ZIL-130, d'après photographie et vue trois faces : masque clair sur toute la largeur, trois rangs de fentes, clignotants au-dessus des phares."""
    zil = style == 'zil'
    ys, yb = (1.36, .80) if zil else (1.27, .78)
    R, zr, X = c['rayon'], C.zess[0], c['dim'][1] / 2
    z0, z1, xc, rc, r = float(C.z(.13)), float(C.z(dc)), X - .13, .30, .07
    Ra = R * 1.20
    fz = lambda x: z0 - .10 * (abs(x) / xc) ** 2.4
    ye = lambda z: ys + (float(C.epaule(dc)) - .05 - ys) * np.clip((z0 - z) / (z0 - z1), 0, 1) ** .8       # arête du capot
    H = [(xc, z, 1.0, 0.0) for z in np.r_[np.linspace(z1, max(z1, zr - Ra - .01), 3)[:3 if z1 < zr - Ra - .02 else 1], [q for q in zr + Ra * np.cos(np.linspace(math.pi, 0, 17)) if q > z1 + .01]] if z < fz(xc) - rc - .01]
    H += [(xc - rc + rc * math.cos(t), fz(xc) - rc + rc * math.sin(t), math.cos(t), math.sin(t)) for t in np.linspace(0, math.pi / 2, 9)]
    H += [(x, fz(x) - (fz(xc - rc) - fz(xc)) * 0, 0.0, 1.0) for x in np.linspace(xc - rc, 0, 7)[1:]]
    arche = lambda z: R + math.sqrt(max(0, Ra * Ra - (z - zr) ** 2)) if abs(z - zr) < Ra else .80
    G = []
    for x, z, nx, nz in H:
        y = float(ye(z))
        b = min(arche(z) if nx > .99 else yb, y - r - .02)
        L = [(x, b + (y - r - b) * u, z) for u in (0, .33, .66, 1)]
        G.append(L + [(x - nx * r * (1 - math.cos(t)), y - r + r * math.sin(t), z - nz * r * (1 - math.cos(t))) for t in QUART[1:]])
    G = np.array(G)
    ref = V(0, 1.0, (z0 + z1) / 2)
    E.p('caisse', 'peinture', 2).nappe(G, ref=ref, sym=True)
    E.m('chassis', 1).nappe(G[:, :4] * (.975, 1, 1) - (0, 0, .015), ref=ref * (1, 1, 1) + (9, 0, 0), sym=True)
    J = G[:, -1]
    U = np.linspace(-1, 1, 15)
    def dome(i, u):
        x, y, z = J[i]
        t = float(np.clip((z0 - z) / (z0 - z1), 0, 1))
        h = (.24 if zil else .30) * t ** .55 * (1 - .75 * t) + .05 * t
        return V(x * u, y + .004 + h * (1 - abs(u) ** 2.6), z - .02 * (1 - t) * (1 - u * u))
    D = np.array([[dome(i, u) for u in U] for i in range(len(J))])
    E.p('capot', 'peinture', 2).nappe(D, ref=ref, jeu=.003, retour=.016)
    E.m('chassis', 1).doublure(D, .015, ref, 'chassis')
    E.pivot('capot', D[0, 7], (1, 0, 0))
    def sur(x, t):                                                    # point du capot à l'abscisse x, au rang t (0 : cloison)
        i = t * (len(J) - 1)
        a, b = int(i), min(int(i) + 1, len(J) - 1)
        p = [dome(k, np.clip(x / max(J[k, 0], .05), -1, 1)) for k in (a, b)]
        return p[0] + (p[1] - p[0]) * (i - a)
    T = [] if zil else [t for t in np.linspace(.3, .97, 160) if 1.36 < sur(.33, t)[1] < 1.47]
    if T:                                                             # deux ouïes de cinq lames
        for sg in (1, -1):
            for t in [min(T, key=lambda t: abs(sur(.33, t)[1] - y)) for y in np.linspace(T and 1.365, 1.465, 5)]:
                o, a_, b_ = sur(sg * .335, t), sur(sg * .335 + .15, t), sur(sg * .335 - .15, t)
                w = sur(sg * .335, max(t - .03, 0)) - sur(sg * .335, min(t + .03, 1))
                E.percer([rect2(-.225, .225, -.006, .006, .006)], o, a_ - b_, w, prof=.014, ep=(-.09, .09), pieces=['capot'], recul=.03)
    # calandre en amande, treillis, barre et étoile
    f2 = lambda x, y, h: V(x, y, (fz(x) if abs(x) < xc - rc else min(fz(x), fz(xc) - rc + math.sqrt(max(0, rc * rc - (abs(x) - xc + rc) ** 2)) + (fz(xc - rc) - fz(xc)))) + h)
    if zil:
        Xm = np.sin(np.linspace(-math.pi / 2, math.pi / 2, 31)) * (xc - .035)
        M = [[f2(x, y, h) for y, h in ((.80, .004), (.812, .016), (.95, .020), (1.10, .022), (1.24, .020), (1.325, .016), (1.34, .004))] for x in Xm]
        E.p('caisse', 'peinture2', 2).nappe(M, ref=ref)
        F_ = []
        for y, l, h, arc in ((1.272, .48, .056, .020), (1.185, .60, .046, .008), (1.105, .60, .046, .0), (1.012, .48, .062, -.022)):
            for k in range(8 if l > .6 else 2):                       # fentes, montants de la couleur du masque
                n_ = 8 if l > .6 else 2
                u0, u1 = -l + 2 * l * k / n_ + .014, -l + 2 * l * (k + 1) / n_ - .014
                u = np.linspace(u0, u1, 5 if n_ == 8 else 13)
                g = lambda x: y + arc * (1 - (x / l) ** 2) - arc
                F_.append([(x, g(x) - h / 2 - 1.1) for x in u] + [(x, g(x) + h / 2 - 1.1) for x in u[::-1]])
        E.percer(F_, f2(0, 1.1, 0), (1, 0, 0), (0, 1, 0), prof=.03, ep=(-.16, .06), recul=.06)
        E.cal = (0, 1.15, float(f2(0, 1.15, .024)[2]), .2)
        optique(E, .80, .985, fz(.80) + .030, .098, cercle='chassis')
        optique(E, .79, 1.19, fz(.79) + .022, .052, 'caisse', 'feu_orange', 'chassis')
    f = lambda x, y, h: V(x, y, fz(x) + h)
    if not zil:
        yc, xl = 1.005, .955
        hh = lambda x: .165 * max(0, 1 - (abs(x) / xl) ** 4.5) ** .5
        A = np.sin(np.linspace(-math.pi / 2, math.pi / 2, 41)) * xl
        E.p('caisse', 'chrome', 1).tube([f2(x, yc + hh(x), .006) for x in A] + [f2(x, yc - hh(x), .006) for x in A[::-1][1:-1]], .011, 6, ferme=True)
        grillage(E, f, .60, lambda x: yc - hh(x) + .012, lambda x: yc + hh(x) - .012, 34, 11, 'jante')
        for sg in (1, -1):
            E.p('caisse', 'chrome', 1).tube([f(sg * .605, yc - hh(.6) + .01, .010), f(sg * .605, yc + hh(.6) - .01, .010)], .007, 5)
            E.tube([f(sg * .15, yc, .020), f(sg * .55, yc, .018)], .010, 6)
        o = f(0, yc, .022)
        E.p('logo', 'chrome', 1).tour(o - (0, 0, .012), o + (0, 0, 1), [(0, .128), (.012, .140), (.024, .140), (.026, .128), (.018, .124), (0, .124)], 34)
        for a in (math.pi / 2, math.pi / 2 + 2.0944, math.pi / 2 - 2.0944):
            E.tube([o, o + (math.cos(a) * .125, math.sin(a) * .125, .003)], .010, 5)
        E.pivot('logo', o)
        optique(E, .775, yc, fz(.775) - .012, .108)
    # ailes étroites, bourrelet noir au raccord
    B = [(xc + .006, R + Ra * math.sin(t), zr + Ra * math.cos(t)) for t in np.linspace(.12, math.pi - .05, 25)]
    for sg in (1, -1):
        E.p('caisse', 'plastique', 0).tube([(sg * a, b + .05, e) for a, b, e in B], .010, 5)
        E.m('feu_orange', 1).boite((sg * (X - .06), 1.27, zr + Ra * .55), (.08, .075, .10), .02)
        E.m('chassis', 0).boite((sg * (X - .06), 1.225, zr + Ra * .55), (.07, .03, .08), .008)
    return Ra


def nez_uaz(E, C, c, dc, yw):
    """UAZ-469, d'après deux photographies : capot sur toute la largeur, face en retrait sous sa lèvre, phares aux extrémités, deux bandes grillagées, ailes basses bombées, bouts de pare-chocs blancs."""
    X = c['dim'][1] / 2
    ya = yw - .16
    z = aile_dalle(E, C, c, .12, dc + .01, .70, X, ya, float(C.bas(dc)), .64, rc=.13, rh=.10, passage=1.20, ya1=yw - .05, levre=.022)
    n = capot(E, C, .10, dc - .01, .725, X * .88, yw - .085, yw + .010, r=.05, rn=.055, rf=.06, haut=.045, joues=ya - .10, courbe=.8, face=False)
    yl = n['y1'] - .05
    E.p('capot', 'peinture', 2).nappe([[(x, yl - .005 - (.045 if abs(x) > .69 else 0) * 0, z + .012), (x, yl + .03, z + .016)] for x in np.linspace(-.70, .70, 9)], ref=(0, yl, z - 3))
    zf = z - .035
    E.p('caisse', 'peinture', 2).rect((0, (.62 + yl) / 2 + .01, zf), (.725, 0, 0), (0, (yl - .62) / 2 + .03, 0), uv=False)
    f = lambda x, y, h: V(x, y, zf + h)
    ym = yl - .115                                                    # axe des phares
    for a, b in ((ym + .018, ym + .092), (ym - .092, ym - .018)):     # deux bandes, cadre arrondi
        grillage(E, f, .385, a, b, 40, 4, 'chassis')
        E.p('caisse', 'peinture', 1).tube([f(x, y, .006) for x, y in ((-.385, a), (.385, a), (.40, a + .015), (.40, b - .015), (.385, b), (-.385, b), (-.40, b - .015), (-.40, a + .015))], .011, 6, ferme=True)
    E.percer([rect2(-.3175 + .17 * k, -.1925 + .17 * k, -.013, .013, .012) for k in range(4)], f(0, ym - .155, 0), (1, 0, 0), (0, 1, 0), prof=.02, recul=.05)
    E.cal = (0, ym + .055, zf, .04)
    optique(E, .545, ym, zf + .006, .092, cercle='chassis')
    for sg in (1, -1):
        E.p('caisse', 'chassis', 0).cyl((sg * .58, ym - .185, zf - .01), (sg * .58, ym - .185, zf + .02), .055, n=16)
        E.m('feu_orange', 1).tour((sg * .58, ym - .185, zf + .018), (sg * .58, ym - .185, 99), [(0, .048), (.020, .044), (.034, .026), (.038, 0)], 16)
        E.m('feu_orange', 1).cyl((sg * (X - .02), yw - .10, float(C.z(dc - .10))), (sg * (X + .022), yw - .10, float(C.z(dc - .10))), .028, n=14)
        E.p('capot', 'chassis', 0).boite((sg * .52, yw - .02, float(C.z(dc * .45))), (.02, .02, .10), .004)
    joue_moteur(E, C, .30, dc, .52, .55, ya - .05)
    return z
