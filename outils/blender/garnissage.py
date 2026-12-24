"""L'habitacle comme il est construit : plancher et tunnel, sièges sur glissières, console posée sur le tunnel, leviers ancrés, pédales pendues au tablier, garnitures de portière, ceintures.
Règle : toute pièce touche ce qui la porte. Formes relevées sur les photos d'intérieur des brochures (504 berline et familiale, 1983)."""
import math

import numpy as np
import commandes  # noqa: E402
from mathutils.bvhtree import BVHTree

import habitacles as hb
from tole import MATIERES

V = hb.V


def lisse(t):
    t = min(1.0, max(0.0, t))
    return t * t * (3 - 2 * t)


# ---------------------------------------------------------------------------------------------- sièges
def rembourre(E, R, o, L, W, T, mat, dos, face=lambda v: 0.0, joue=lambda v: .02, tuyau=.036, creux=.006, r=.032, niv=1, fin=True, passepoil='plastique', centre=.62):
    """Coussin galbé : R = (travers, longueur, dehors) ; W et T, demi-largeur et épaisseur selon v ; tuyaux cousus en long entre deux bourrelets, passepoil sur l'arête, flancs et dos lisses."""
    R = np.stack(R, 1)
    q = [k * math.pi / 2 / (4 if fin else 2) for k in range(5 if fin else 3)]
    st = [(r - r * math.sin(a), r * (1 - math.cos(a))) for a in q[::-1]] + [(s, 0.0) for s in ([r + .014] if fin else []) + list(np.linspace(r, L - r, 13 if fin else 5)[1:-1]) + ([L - r - .014] if fin else [])] + [(L - r + r * math.sin(a), r * (1 - math.cos(a))) for a in q]
    rr = .016
    F, D, A = [], [], []
    for i, (s, ins) in enumerate(st):
        v = s / L
        w, t, f, j = W(v) - ins * .9, T(v), face(v) - ins, joue(v) * lisse(min(s, L - s) / .07)
        xc = centre * w
        n = max(2, round(2 * centre * W(.5) / tuyau))
        c = creux * lisse(min(s, L - s) / .05)
        H = []
        for k in range(n):                                            # tuyaux
            for a in ((0, .12, .5, .88) if fin else (0, .5)):
                H.append((-xc + 2 * xc * (k + a) / n, f - c * (1 - math.sin(math.pi * a) ** .5)))
        H.append((xc, f - c))
        B = [(xc + (w - rr - xc) * a, f + j * math.sin(math.pi * min(1, a * .92)) ** .8 - .35 * rr * a ** 3) for a in ((.14, .34, .56, .78, 1) if fin else (.5, 1))]
        B += [(w - rr + rr * math.sin(a), f - .35 * rr - rr * (1 - math.cos(a))) for a in ((.5, 1.0, math.pi / 2) if fin else (math.pi / 2,))]
        H = [(-x, h) for x, h in B[::-1]] + H + B
        h1 = B[-1][1]
        b = -t + ins
        if i in (0, len(st) - 1):                                     # bouts : dessus et dessous se rejoignent
            m = (f + b) / 2
            H = [(x, m) for x, _ in H]
            h1 = b = m
        U = [(w, h1), (w + .002, h1 + (b - h1) * .12), (w + .003, h1 + (b - h1) * .45), (w, h1 + (b - h1) * .80), (w - .005, h1 + (b - h1) * .95), (w - .016, b), (w - .030, b), (w - .045, b), (w * .5, b), (0, b)]
        U = U + [(-x, h) for x, h in U[-2::-1]]
        P = lambda x, h: o + R @ V(x, s, h)
        F.append([P(*p) for p in H])
        D.append([P(*p) for p in U])
        A.append((P(-w - .001, h1), P(w + .001, h1)))
    c = o + R @ V(0, L / 2, -T(.5) * .5)
    E.p('interieur', mat, niv).nappe(np.array(F), ref=c, fin=False)
    E.m(dos, niv).nappe(np.array(D), ref=c, fin=False)
    if passepoil and fin:
        g, d = [a for a, _ in A[1:-1]], [b for _, b in A[1:-1]]
        E.m(passepoil, 0).tube(g + d[::-1], .0028, 5, ferme=True)


def siege(E, p, large=.48, dossier=.58, incl=.26, mat='skai', tete=False, pied=.16, sens=1, ep=.13, niv=1):
    """Siège dont le point de hanche est p ; pied : jour entre l'armature et le plancher."""
    x, y, z = p
    f = getattr(E, 'famille', '')
    mil = mat == 'bache' or f in ('sovietique', 'tout_terrain')
    m = 'bache' if mat == 'bache' else 'mousse' if mil and mat == 'skai' else mat
    k_ = max(1, round(large / .54)) if large > .62 else 1             # banquette : places cousues côte à côte
    fin = niv > 0 and large >= .43 and not getattr(E, 'sieges_simples', False)
    s = float(sens)
    X = V(1, 0, 0)
    av = V(0, math.sin(.11), s * math.cos(.11))                       # assise relevée vers les genoux
    dv = V(0, math.cos(incl), -s * math.sin(incl))
    La, Ld = min(.52, .90 * dossier + .02), dossier
    o0, o1 = V(x, y - .078, z - s * .165), V(x, y - .105, z - s * .105)
    lp = large / k_
    cr = 0.0 if mil else .0065
    for i in range(k_):
        dx = V(-large / 2 + lp * (i + .5), 0, 0)
        w = lp / 2 - (.001 if k_ > 1 else 0)
        rembourre(E, (X, av, np.array([0, av[2] * s, -av[1] * s])), o0 + dx, La, lambda v: w * (1 - (.05 * v ** 3 if k_ == 1 else 0)), lambda v: ep - .02 * v, m, m,
                  lambda v: .012 * math.sin(math.pi * v) + .010 * lisse((v - .45) / .35), lambda v: (.020 if not mil else .004) if k_ == 1 else .008, creux=cr, niv=niv, fin=fin)
        rembourre(E, (X, dv, np.array([0, -dv[2] * s, dv[1] * s]) * 1.0), o1 + dx, Ld, lambda v: w * ((1 - .20 * lisse((v - .40) / .60)) if k_ == 1 else 1), lambda v: .115 - .045 * v, m, m,
                  lambda v: .016 * math.exp(-((v - .30) / .22) ** 2), lambda v: (.026 * (1 - .75 * v) if not mil else .004) if k_ == 1 else .008, creux=cr, niv=niv, fin=fin)
    n = np.array([0, -dv[2] * s, dv[1] * s])
    if tete:
        t = o1 + dv * (Ld + .045) - n * .005
        rembourre(E, (X, dv, n), t, .17, lambda v: .125 * (1 - .25 * abs(2 * v - 1) ** 3), lambda v: .075, m, m, joue=lambda v: 0.0, creux=0, niv=niv, fin=fin, passepoil=None)
        E.p('interieur', 'chrome', 0)
        for k in (-.055, .055):
            E.tube([o1 + dv * (Ld - .03) + (k, 0, 0) - n * .038, t + dv * .04 + (k, 0, 0) - n * .038], .006, 8)
    sol = y - .165 - pied
    b = o0 + av * (La / 2) - V(0, ep - .004, 0)                        # dessous de l'assise
    if k_ > 1 or not pied:                                            # banquette : caisson jusqu'au plancher
        if pied:
            E.p('interieur', 'moquette' if not mil else 'plastique', 1).boite((x, (sol + b[1] + .02) / 2, b[2] - s * .01), (large * .97, b[1] + .03 - sol, La * .82), .012)
        return
    h = large / 2
    E.p('interieur', 'plastique', 1).boite(b + (0, .010, 0), (large * .93, .040, La * .90), .010, tourne=hb.rx(-s * .11))       # cuvette
    yr = sol + .012
    for k in (-1, 1):                                                 # glissières boulonnées au plancher, chariot, équerres
        xr = x + k * (h - .055)
        E.p('interieur', 'acier', 0).boite((xr, yr, z + s * .09), (.034, .022, .50), .003)
        E.m('plastique', 0).boite((xr, yr + .016, z + s * .09), (.020, .014, .44), .003)
        for e in (-.15, .15):
            c = b + av * e
            E.m('plastique', 0).nappe([[(xr + a, yr + .018, z + s * .09 + s * e * 1.1 + d) for a, d in ((-.009, -.03), (.009, -.03), (.009, .03), (-.009, .03), (-.009, -.03))],
                                       [(xr + a, c[1] + .002, c[2] + d) for a, d in ((-.009, -.05), (.009, -.05), (.009, .05), (-.009, .05), (-.009, -.05))]], ref=(xr, (yr + c[1]) / 2, z + s * .09 + s * e * 1.05), fin=False)
    f0 = b + av * (La * .40)                                          # barre de réglage sous l'avant de l'assise
    E.m('acier', 0).tube([(x - h + .055, yr + .02, f0[2] - s * .10), (x - h + .055, yr + .035, f0[2] + s * .02), (x + h - .055, yr + .035, f0[2] + s * .02), (x + h - .055, yr + .02, f0[2] - s * .10)], .0055, 6)
    if not mil:                                                       # articulation du dossier : flasque de chaque côté, levier vers la portière
        c = V(x, y - .115, z - s * .130)
        for k in (-1, 1):
            q = c + V(k * (h - .010), 0, 0)
            E.m('plastique', 0).tour(q, q + (k, 0, 0), [(0, .046), (.014, .045), (.019, .040), (.021, 0)], 20)
        k = 1 if x > 0 else -1
        q = c + V(k * (h + .010), 0, 0)
        E.boite(q + (k * .006, .010, s * .055), (.012, .020, .11), .005, tourne=hb.rx(-s * .18))


# ---------------------------------------------------------------------------------------------- plancher
def tablier(E):
    """Abscisse du tablier : cloison entre l'habitacle et le moteur, à une jambe du siège."""
    return getattr(E, 'tablier_', None) or E.planche_[0] + max(E.planche_[3], .14)


def hauteur_tunnel(E, z):
    """Dessus du tunnel de transmission (au-dessus du plancher) à l'abscisse z."""
    if not getattr(E, 'tunnel_', None):
        return 0.0
    h, _, zt, za = E.tunnel_
    return h * (1 + .45 * lisse((z - (zt - .42)) / .40)) + max(0, .235 - h * 1.45) * lisse((z - (zt - .34)) / .26)     # au tablier, il coiffe la cloche d'embrayage


def plancher(E, c, hanche, fond, tunnel, large):
    """Tunnel moquetté de la boîte au pont, tapis de caoutchouc et talonnière ; tunnel : (hauteur, largeur) ou None."""
    z, y, _, prof = E.planche_
    zt, so = tablier(E) - .004, E.sol_ - .006
    m = 'moquette' if E.famille in ('moderne', 'classique') else 'plastique'
    E.tunnel_ = None
    if tunnel:
        h, l = tunnel
        E.tunnel_ = (h, l, zt, fond)
        G = []
        for zz in np.linspace(zt, fond, 11):
            H, w = hauteur_tunnel(E, zz), l * (1 + .30 * lisse((zz - (zt - .42)) / .40)) / 2
            G.append([(w * (1.25 if abs(a) == 1 else 1) * math.copysign(abs(a) ** .8, a), so + H * (1 - abs(a) ** 2.6), zz) for a in (-1, -.93, -.8, -.6, -.3, 0, .3, .6, .8, .93, 1)])
        E.p('interieur', m, 1).nappe(np.array(G), ref=(0, so - .5, (zt + fond) / 2), fin=False)
    for x in {round(float(s[0]), 2) for s in c['sieges'][:2] if abs(s[2] - hanche[2]) < .3}:          # tapis
        w = .19
        z0, z1 = hanche[2] + .36, zt - .15
        if z1 - z0 < .18:
            continue
        E.p('interieur', 'ebonite', 0).boite((x + math.copysign(.03, x), so + .006, (z0 + z1) / 2), (2 * w, .010, z1 - z0), .004)
        for k in range(9):
            E.boite((x + math.copysign(.03, x) - w * .84 + w * 1.68 * k / 8, so + .012, (z0 + z1) / 2), (.010, .004, (z1 - z0) * .90), .001)


def capot_moteur(E, z0, y1, l=.70):
    """Capot intérieur capitonné, du tablier à l'arrière du bloc : seulement si le moteur entre dans la cabine."""
    z, _, _, prof = E.planche_
    zt, so = tablier(E), E.sol_ - .006
    if z0 > zt - .06 or y1 < so + .05:
        return
    r, G = .06, []
    w = l / 2
    for zz, k in [(zt, 0)] + [(z0 + r * (1 - math.cos(a)) , r * (1 - math.sin(a))) for a in (math.pi / 2, 1.1, .7, .3, 0)]:
        H = y1 - so - k
        C = [(-w * 1.05, 0), (-w * 1.02, H * .5), (-w, H - r)] + [(-w + r * (1 - math.cos(a)), H - r * (1 - math.sin(a))) for a in (.4, .8, 1.2, math.pi / 2)]
        C += [(0, H + .012)] + [(-x, h) for x, h in C[::-1]]
        G.append([(x, so + h, zz) for x, h in C])
    G = [[(x, max(yy, so), zz) for x, yy, zz in g] for g in G]
    E.p('interieur', 'mousse', 1).nappe(np.array(G), ref=(0, so, (zt + z0) / 2), fin=False)
    E.poser(G[-1], [tuple(range(len(G[-1])))], ref=(0, (so + y1) / 2, zt))
    for s in (1, -1):                                                 # sauterelles
        q = V(s * w * 1.02, so + .10, (zt + z0) / 2 - .05)
        E.m('acier', 0).boite(q, (.014, .07, .030), .003)
        E.boite(q + (s * .008, .025, 0), (.008, .020, .040), .002)


CUISSE, JAMBE = .445, .430                                            # conducteur d'1,75 m : hanche-genou, genou-cheville


def portee(hanche, sol, genou=128):
    """Abscisse du patin de frein : la cheville tombe là où le genou s'ouvre de l'angle voulu."""
    d = math.sqrt(CUISSE ** 2 + JAMBE ** 2 - 2 * CUISSE * JAMBE * math.cos(math.radians(genou)))
    return hanche[2] + math.sqrt(max(.01, d * d - (hanche[1] - sol - .09) ** 2)) + .09


def pedalier(E, x, haut, camion=False, mur=None, sol=None, hanche=None):
    """Embrayage et frein pendus à une chaise vissée au tablier, bras coudés sur un axe commun ; accélérateur articulé au plancher. Profondeur réglée sur la jambe du conducteur."""
    zt, so = tablier(E) if mur is None else mur, E.sol_ - .006 if sol is None else sol
    h = E.hanche_ if hanche is None else hanche
    zp = min(zt - .105, portee(h, so))
    za = zp + .115                                                    # axe des bras
    a = V(x, min(haut, so + .46), za)
    E.p('interieur', 'acier', 0).cyl(a + (.125, 0, 0), a - (.055, 0, 0), .009, n=10)
    for k in (.13, -.058):                                            # joues de la chaise, jusqu'au tablier
        E.boite((a[0] + k, a[1], (za - .014 + zt) / 2), (.005, .07, zt - za + .014), .001)
    if zt - za > .10:
        E.boite((a[0] + .036, a[1] + .033, (za + zt) / 2), (.193, .005, zt - za), .001)
    T = hb.rx(-.42)
    for dx in (.095, -.012):
        p = V(x + dx, so + .165, zp)
        E.m('chassis', 0).tube([a + (dx, 0, 0), a + (dx, -.09, -.012), a + (dx, -.17, -.045), p + (0, .060, .012), p + T @ V(0, 0, .009)], [.0085, .0085, .0085, .0080, .0075], 8)
        E.m('acier', 0).boite(p + T @ V(0, 0, .006), (.058, .052, .005), .002, tourne=T)
        E.m('ebonite', 0).boite(p, (.062, .056, .010), .004, tourne=T)
        for j in range(5):
            E.boite(p + T @ V(0, -.018 + .009 * j, -.006), (.050, .0036, .003), .001, tourne=T)
    b, t = V(x - .125, so + .010, zp + .015), V(x - .125, so + .175, zp + .090)        # accélérateur : du plancher vers le tablier
    d = t - b
    A = hb.rx(math.atan2(d[2], d[1]))
    E.m('acier', 0).cyl(b + (.030, 0, 0), b - (.030, 0, 0), .006, n=8)
    E.m('ebonite', 0).boite((b + t) / 2, (.050, float(np.linalg.norm(d)), .011), .004, tourne=A)
    for j in range(11):
        E.boite((b + t) / 2 + A @ V(0, -.074 + .0148 * j, -.0065), (.040, .0045, .003), .001, tourne=A)
    E.m('chassis', 0).tube([t - d * .25 + (0, 0, .004), (t[0], t[1] - .02, max(t[2] + .004, zt - .02)), (t[0], t[1] + .03, max(t[2] + .008, zt + .005))], .005, 6)
    if not camion:                                                    # repose-pied, contre le passage de roue
        E.m('ebonite', 0).boite((x + .185, so + .085, zp + .05), (.055, .15, .012), .004, tourne=hb.rx(-.75))
        if zt - zp > .14:
            E.m('acier', 0).tube([(x + .185, so + .085, zp + .056), (x + .185, so + .085, zt)], .007, 6)


def fosse(E, x, hanche):
    """Blindés : cale-pied d'acier larmé, petite cloison et pédalier au bout des jambes du pilote."""
    so = hanche[1] - .36
    zp = portee(hanche, so)
    zt = zp + .20
    E.p('interieur', 'acier', 1).boite((x, so - .008, zp - .14), (.52, .014, .66), .004)
    E.m('peinture', 1).boite((x, so + .27, zt + .006), (.50, .56, .010), .004)
    for s in (.24, -.24):
        E.m('acier', 0).boite((x + s, so + .10, zt - .04), (.006, .20, .08), .002)
    pedalier(E, x, so + .46, True, zt, so, hanche)


def console(E, y, z, sol, hauteur=.12, l=.21, mat='plastique', arriere=None):
    """Console en L : façade qui descend de la planche, arrondi, plateau posé sur le tunnel jusqu'au levier ; flancs jusqu'à la moquette."""
    zl = E.hanche_[2] + .315                                          # axe du levier de vitesses
    ht = max(hauteur_tunnel(E, zl), .10)
    yp = min(E.sol_ + ht + .055, y - hauteur - .03)
    za = min(zl - .115, z - .12) if arriere is None else arriere
    r = min(.05, (y - yp) * .4)
    P = [(y, z + .004), (y - hauteur, z - .006), (yp + r, z - .022)]
    P += [(yp + r * (1 - math.sin(t)), z - .022 - r * (1 - math.cos(t))) for t in (.4, .8, 1.2, math.pi / 2)] + [((yp), (z + za) / 2 - .02), (yp, za + .03)]
    P += [(yp - .012, za + .006), (yp - .035, za)]
    w = l / 2
    e = .010
    G = [[(s * (w - e * (1 - math.sin(a))), yy - (e * (1 - math.cos(a)) if k > 3 else 0), zz + (e * (1 - math.cos(a)) if k <= 3 else 0)) for s, a in ((-1, math.pi / 2), (-1, .8), (-1, 0), (0, 0), (1, 0), (1, .8), (1, math.pi / 2))] for k, (yy, zz) in enumerate(P)]
    E.p('interieur', mat, 1).nappe(np.array(G), ref=(0, sol - .1, z + .25), fin=False)
    for s in (1, -1):                                                 # flancs, évasés vers le plancher
        E.nappe([[(s * w, yy - (e if k > 3 else 0), zz + (e if k <= 3 else 0)), (s * w * 1.03, sol, min(z + .10, zz + .004 if zz < z - .03 else z + .10))] for k, (yy, zz) in enumerate(P)], ref=(0, sol, z - .1), fin=False)
    E.nappe([[(s * w, yp - .035, za), (s * w * 1.03, sol, za + .004)] for s in (-1, 0, 1)], ref=(0, sol, za + .3), fin=False)
    E.console_ = (yp, l, za)


def levier(E, x, sol, z, hanche):
    """Levier de vitesses : sort de la console ou du tunnel par un soufflet cerclé ; la boule arrive sous la main."""
    f = E.famille
    co = getattr(E, 'console_', None)
    yb = co[0] if co else sol + hauteur_tunnel(E, z) * (1 if abs(x) < .06 else 0) - .004
    A = V(0, 1, -.20)
    b = V(x, yb, z)
    if co:                                                            # cadre et soufflet de skaï plissé
        w = min(.062, co[1] / 2 - .022)
        for sx, sz, lx, lz in ((0, 1, 2 * w + .016, .010), (0, -1, 2 * w + .016, .010), (1, 0, .010, 2 * w), (-1, 0, .010, 2 * w)):
            E.p('interieur', 'plastique', 0).boite(b + (sx * (w + .003), .002, sz * (w + .003)), (lx, .010, lz), .003)
        G = []
        for t, k in ((0, 1), (.10, .97), (.22, .80), (.34, .74), (.46, .58), (.58, .52), (.72, .36), (.84, .28), (1, .115)):
            c = b + A * (.085 * t)
            G.append([c + V(w * k * math.copysign(abs(math.cos(a)) ** (.35 + .65 * t), math.cos(a)), 0, w * k * math.copysign(abs(math.sin(a)) ** (.35 + .65 * t), math.sin(a))) for a in np.linspace(0, 2 * math.pi, 25)])
        E.m('mousse', 1).nappe(np.array(G), ref=b + (0, .03, 0), fin=False)
    else:                                                             # collerette vissée, soufflet de caoutchouc
        E.p('interieur', 'acier', 0).tour(b, b + (0, 1, 0), [(-.03, .070), (.006, .070), (.009, .064), (.009, .050)], 28)
        for a in range(6):
            q = b + V(.060 * math.cos(a * math.pi / 3), .008, .060 * math.sin(a * math.pi / 3))
            E.tour(q, q + (0, 1, 0), [(0, .005), (.003, .0045), (.004, 0)], 8)
        hb.soufflet(E, b + (0, .006, 0), A, .050, .013, .080)
    yk = max(yb + .20, hanche[1] + (.05 if f != 'camion' else .10))    # pommeau à hauteur de main
    H = yk - yb
    P = [b + A * .05, b + A * (H * .5), b + A * (H * .85) + (0, 0, -.006), b + A * H + (0, 0, -.012)]
    b_ = commandes.debut(E)
    E.m('chrome' if f != 'moderne' else 'acier', 1).tube(P, [.0085, .0078, .0068, .0062], 10)
    hb.pommeau(E, P[-1] + (0, .012, -.002), A, True)
    commandes.fin(E, b_, 'vitesse', 'r', b, (1, 0, 0), .22)


def frein_main(E, hanche, x=0.0):
    """Entre les sièges, sur le tunnel : platine, lumière, levier, poignée et bouton de verrouillage."""
    z = hanche[2] - .09
    co = getattr(E, 'console_', None)
    if co and co[2] < z + .20:
        return
    y = E.sol_ - .006 + hauteur_tunnel(E, z)
    E.p('interieur', 'plastique', 1).boite((x, y + .012, z + .02), (.066, .045, .17), .012)
    b, d = V(x, y + .022, z - .03), V(0, math.sin(.30), math.cos(.30))
    b_ = commandes.debut(E)
    E.m('acier', 0).tube([b, b + d * .17], .0085, 8)
    p = b + d * .15
    E.m('ebonite', 0).tour(p, p + d, [(0, .010), (.004, .0145), (.03, .0155), (.05, .0145), (.07, .0155), (.09, .0145), (.12, .0155), (.135, .0135), (.138, .007)], 14)
    E.m('chrome', 0).tour(p + d * .136, p + d, [(0, .0065), (.012, .0065), (.0145, .004), (.0145, 0)], 10)
    commandes.fin(E, b_, 'frein', 'r', b, (-1, 0, 0), .42)


def ceinture(E, S, hanche, z_b, large=.48, montant=None):
    """Boucle sur sa tige entre les sièges ; sangle du renvoi de montant au point bas ; z_b : montant central."""
    zm = montant or (lambda yy: z_b)
    for sg in (1, -1):
        x, y = abs(hanche[0]), hanche[1]
        q = V(sg * (x - large / 2 - .022), E.sol_, hanche[2] - .12)
        t = V(q[0], y - .055, hanche[2] - .045)
        E.p('interieur', 'plastique', 0).tube([q, (q + t) / 2 + (0, 0, -.004), t], .0075, 7)
        d = hb.rx(.35)
        E.boite(t + (0, .022, .006), (.022, .072, .040), .006, tourne=d)
        E.m('feu_rouge', 0).boite(t + (0, .056, .018), (.010, .010, .028), .002, tourne=d)
        P = []
        for yy in (y + .60, y + .30, y + .02, y - .18):
            g = S.rayon((sg * .20, yy, zm(yy)), (sg, 0, 0))
            k = 0
            while g is not None and g[2] == 'interieur' and k < 60:    # à travers le siège, jusqu'au montant
                g, k = S.rayon(g[0] + V(sg * .002, 0, 0), (sg, 0, 0)), k + 1
            if g is None:
                return
            P.append(V(g[0][0] - sg * .012, yy, zm(yy)))
        P[0] = P[0] + (0, 0, 0)
        E.m('acier', 0).tube([P[0] + (0, .004, -.028), P[0] + (-sg * .010, .012, 0), P[0] + (0, .004, .028)], .004, 6)           # renvoi
        E.m('ebonite', 0).nappe([[p + (0, 0, k * .023) for k in (-1, -.3, .3, 1)] for p in P], ref=P[1] + (sg * .3, 0, 0), fin=False)
        E.m('plastique', 0).boite(P[-1] + (sg * .004, -.045, 0), (.045, .11, .075), .008)                                       # enrouleur


# ---------------------------------------------------------------------------------------------- arrière de l'habitacle
def largeur(E, B, noms, y, z, defaut):
    """Demi-largeur libre à la hauteur y, au droit de z : première tôle qui n'est ni un organe ni le châssis."""
    o, m = [.02, y, z], defaut
    for _ in range(40):
        p, n, i, d = B.ray_cast(tuple(o), (1, 0, 0), 2.0)
        if p is None:
            return defaut
        if noms[i] not in ('chassis', 'fonte', 'acier', 'rouille', 'echappement'):
            return float(p[0])
        o[0] = p[0] + .002
    return m


def arbre(E, bon):
    P, F, N, b = [], [], [], 0
    for n, q in E.L.items():
        if n.startswith(('roue', 'v_', 'maillon')) or not q[1]:
            continue
        P.append(np.concatenate(q[0]))
        for f, m in zip(q[1], q[2]):
            if bon(n, MATIERES[m]):
                F.append(tuple(int(i) + b for i in f))
                N.append(MATIERES[m])
        b += len(P[-1])
    return (BVHTree.FromPolygons(np.concatenate(P).tolist(), F), N) if F else (None, N)


def passages(E, C, c, xi, Ra, m, zc):
    """Passages de roues habillés : un caisson fermé, du plancher à la tôle du flanc ; plus de tôle brute dans l'habitacle."""
    B, N = arbre(E, lambda n, k: n in ('caisse', 'porte_arg', 'porte_ard') and k in ('peinture', 'peinture2', 'garniture', 'plastique', 'interieur'))
    R, so = c['rayon'], E.sol_ - .02
    if B is None or so > R + Ra - .03:
        return
    n = 2.0 if E.famille in ('moderne', 'classique') else 5.0          # arrondi moquetté, ou coffre de tôle carré des tout-terrain
    T = np.linspace(0, math.pi, 21)
    A = [(zc + (Ra + .03) * math.copysign(abs(math.cos(t)) ** (2 / n), math.cos(t)), max(so, R + Ra * math.sin(t) ** (2 / n))) for t in T]
    A = [(A[0][0] + .07, so + .023), (A[0][0], so + .023)] + A + [(A[-1][0], so + .023), (A[-1][0] - .07, so + .023)]     # avec un pied rabattu sur le plancher
    r = .025
    for sg in (1, -1):
        G = []
        for z, y in A:
            w = max(xi + .06, largeur(E, B, N, max(y, so + .12), z, C.w * .97) - .004)
            G.append([(sg * x, y - dy, z + (zc - z) * dz) for x, dy, dz in ((w, 0, 0), ((w + xi) / 2, 0, 0), (xi + r, 0, 0), (xi + r * .3, r * .3, .02), (xi, r, .06))])
        G = np.array(G)
        G[:, :, 1] = np.maximum(G[:, :, 1], so)
        E.p('interieur', m, 1).nappe(G, ref=(sg * 2, R - .3, zc), fin=False)
        S = [tuple(p) for p in G[:, -1]]
        E.poser(S + [(sg * xi, so, zc)], [(i, i + 1, len(S)) for i in range(len(S) - 1)], ref=(sg * 2, R, zc))


def bas_de_caisse(E, C, c, Ra):
    """Garniture de seuil : du bord du plancher à la tôle du flanc, d'un bout à l'autre ; interrompue aux passages de roues."""
    B, N = arbre(E, lambda n, k: n in ('caisse', 'porte_avg', 'porte_avd', 'porte_arg', 'porte_ard') and k in ('peinture', 'peinture2', 'garniture', 'plastique', 'interieur'))
    if B is None:
        return
    so, z0, z1 = E.sol_ - .004, tablier(E) - .02, C.zav - C.fin + .06
    Z = sorted({*np.linspace(z0, z1, 41).tolist(), *(w + k * (Ra - .01) for w in C.zess for k in (1, -1) if z1 < w + k * Ra < z0)}, reverse=True)      # s'arrête juste au bord des caissons de roue
    libre = lambda z: all(abs(z - w) > Ra - .015 for w in C.zess) or so > c['rayon'] + Ra
    m = 'moquette' if E.famille in ('moderne', 'classique') and not C.r.get('caisson') else 'plastique'
    G = []
    for z in Z:
        w = [largeur(E, B, N, so + h, float(z), C.w * .95) - .003 for h in (.075, .035)]
        G.append([(w[0], so + .080, z), (w[0] - .010, so + .084, z), (min(w) - .028, so + .030, z), (min(w) - .11, so, z)])
    G = np.array(G)
    bon = lambda i, j: libre(Z[i]) and libre(Z[i + 1]) and abs(G[i, 0, 0] - G[i + 1, 0, 0]) < .30
    if any(bon(i, 0) for i in range(len(Z) - 1)):
        for sg in (1, -1):
            E.p('interieur', m, 1).nappe(G * (sg, 1, 1), ref=(sg * 3, so - 1.5, 0), fin=False, garder=bon)


def arriere(E, c):
    """Fond de l'habitacle : passages de roues habillés et, sur les berlines, cloison du coffre derrière la banquette et plage sous la lunette.
    Le coffre reste derrière sa cloison, on ne le voit plus des places."""
    if not hasattr(E, 'arriere_'):
        return
    C, style, malle = E.arriere_
    R, zc = c['rayon'], C.zess[1]
    fond = C.zav - C.fin
    tt = E.famille not in ('moderne', 'classique')
    m = 'peinture' if tt or C.r.get('caisson') else 'moquette'
    xi = c['voie'] / 2 - .215
    bas_de_caisse(E, C, c, R + .10)
    if C.zess[0] - R - .10 < E.planche_[0] - .05 and style == 'utilitaire':                     # cabine avancée : on est assis sur les roues avant
        passages(E, C, c, xi, R + .10, 'plastique', C.zess[0])
    if zc - R < fond + .1:
        return
    h = min(c['sieges'], key=lambda s: s[2])
    passages(E, C, c, xi, R + .10, m, zc)
    if not malle:
        return
    Bs, _ = arbre(E, lambda n, k: n == 'interieur' and k in ('skai', 'mousse', 'bache'))
    Bc, Nc = arbre(E, lambda n, k: n in ('caisse', 'porte_arg', 'porte_ard'))
    l = [V(*C.flun(u, 0.0)) for u in np.linspace(.03, .97, 13)]          # pied de la lunette
    ys, so = l[6][1] - .012, E.sol_ - .02
    def dos(y):                                                       # dos de la banquette à cette hauteur
        L = [Bs.ray_cast((x, y, h[2] - .75), (0, 0, 1), .75)[0] for x in (.12, .30, .45)]
        L = [p[2] for p in L if p is not None]
        return min(L) if L else None
    yb = h[1] + .02
    z0, z1 = dos(yb), dos(h[1] + .30)
    if z0 is None or z1 is None:
        return
    k = (z1 - z0) / (h[1] + .30 - yb)
    zd = lambda y: min(z0, z0 + k * (y - yb)) - .012
    U = np.linspace(-1, 1, 13)
    Y = np.linspace(so, ys, 9)
    larg = lambda y, z: largeur(E, Bc, Nc, y, z, C.w * .95) - .006
    G = [[(u * larg(max(float(y), so + .10), zd(y)), y, zd(y)) for u in U] for y in Y]
    E.p('interieur', 'moquette', 1).nappe(np.array(G), ref=(0, h[1], h[2] - 3), fin=False)              # face habitacle
    E.m('chassis', 0).nappe(np.array(G) - (0, 0, .012), ref=(0, h[1], h[2] + 3), fin=False)             # tôle, côté coffre
    G = []
    zt = zd(ys)
    for t in np.linspace(0, 1, 7):
        w = larg(ys - .05, zt + (l[6][2] - zt) * t * .9)
        G.append([(u * w, ys + .004 * math.sin(math.pi * t), zt + (l[i][2] + .012 - zt) * t) for i, u in enumerate(U)])
    G = np.array(G)
    E.p('interieur', 'mousse', 1).nappe(G, ref=(0, ys - 3, zt), fin=False)
    E.m('chassis', 0).nappe(G - (0, .012, 0), ref=(0, ys + 3, zt), fin=False)
    E.m('mousse', 0).boite((0, ys - .004, zt + .004), (2 * larg(ys - .05, zt) - .01, .022, .022), .008)     # bourrelet, au ras du dossier
    if E.famille == 'moderne':                                        # grilles de haut-parleur, une de chaque côté
        for sg in (1, -1):
            o = V(sg * .42, ys + .006, (zt + l[6][2]) / 2)
            if zt - l[6][2] > .22:
                E.m('plastique', 0).tour(o, o + (0, 1, 0), [(0, .070), (.006, .068), (.008, .060), (.005, .055), (.005, 0)], 24)


# ---------------------------------------------------------------------------------------------- portières
def paroi(mur, sg, z0, z1, y0, y1):
    """Face intérieure d'une portière : galbe lissé X(z, y), médiane, repère des normales, bords avant et arrière rang par rang, mi-hauteur."""
    lire = {}

    def x_(z, y):
        k = (round(float(z), 3), round(float(y), 3))
        if k not in lire:
            lire[k] = mur(*k)
        return lire[k]
    ym = (y0 + y1) / 2
    base = [b for b in (x_(z, ym) for z in np.linspace(z0 + .03, z1 - .03, 15)) if b is not None]
    if len(base) < 9:
        return None
    moy = float(np.median(base))
    ok = lambda b: b is not None and abs(b - moy) < .12
    # galbe lissé de la portière : la tôle mesurée a des ressauts (doublures, renforts), pas le panneau
    Q = np.array([(z, y, b) for z in np.linspace(z0 + .02, z1 - .02, 21) for y in np.linspace(y0 + .01, y1 - .002, 17) for b in (x_(z, y),) if ok(b)])
    zm, dz, dy_ = (z0 + z1) / 2, (z1 - z0) / 2, (y1 - y0) / 2
    base_ = lambda z, y: np.stack([np.ones_like(z), z, y, z * z, y * y, z * y, y ** 3], -1)
    A_, w = base_((Q[:, 0] - zm) / dz, (Q[:, 1] - ym) / dy_), np.ones(len(Q))
    for _ in range(6):                                                # moindres carrés robustes
        coef = np.linalg.lstsq(A_ * w[:, None], Q[:, 2] * w, rcond=None)[0]
        e = (A_ @ coef - Q[:, 2]) * sg                                  # > 0 : la tôle dépasse vers l'intérieur
        w = 1 / (1 + (e / .006) ** 2)
    recul = min(.012, max(0, float(np.percentile(e, 92))))
    c_ = [float(q) for q in coef]

    def X(z, y):
        a, b = (float(z) - zm) / dz, (float(y) - ym) / dy_
        return c_[0] + c_[1] * a + c_[2] * b + c_[3] * a * a + c_[4] * b * b + c_[5] * a * b + c_[6] * b ** 3 - sg * recul
    ref = (moy + sg * .5, ym, (z0 + z1) / 2)
    # découpe réelle de la portière, rang par rang : passage de roue, montant penché
    H = np.linspace(y0, y1, 25)
    bords = []
    for y in H:
        q = [z for z in np.linspace(z0 + .006, z1 - .006, 49) if ok(x_(z, y))]
        bords.append((min(q), max(q)) if len(q) > 8 else (z0 + .006, z1 - .006))
    bords = np.array(bords)
    d0, d1 = (lambda y: float(np.interp(y, H, bords[:, 0]))), (lambda y: float(np.interp(y, H, bords[:, 1])))
    return X, moy, ref, d0, d1, ym


def rentrer(E, piece, sg, xm, z0, z1, y0, y1):
    """Sommets des tôles peintes couchées, d'une boîte donnée, ramenés au moins à |x| = xm(z)."""
    L = E.L[piece]
    P = np.concatenate(L[0])
    S = set()
    for f, m in zip(L[1], L[2]):
        if MATIERES[m] != 'peinture':
            continue
        q = P[list(f)]
        c = q.mean(0)
        if not (z0 < c[2] < z1 and y0 < c[1] < y1 and 0 < xm(c[2]) - sg * c[0] < .14):
            continue
        n = np.cross(q[1] - q[0], q[2] - q[0])
        if abs(n[1]) > .6 * np.linalg.norm(n):
            S.update(int(i) for i in f)
    for i in S:
        if sg * P[i, 0] < xm(P[i, 2]):
            P[i, 0] = sg * xm(P[i, 2])
    if S:
        L[0][:] = [P]


def porte_tole(E, nom, sg, mur, z0, z1, y0, y1, y_ac, camion=False, glace=True, avant=True):
    """Portière d'utilitaire, de camion ou de tout-terrain : caisson de tôle peinte embouti, trappe vissée (ou panneau de vinyle sur les camions), barre de tirage, serrure apparente à palette, manivelle, sangle d'arrêt."""
    p_ = paroi(mur, sg, z0, z1, y0, y1)
    if not p_:
        return False
    X, moy, ref, d0, d1, ym = p_
    d = V(-sg, 0, 0)
    w, h = z1 - z0, y1 - y0
    rr = lambda q, a, b, r: min(q[0] - a[0], b[0] - q[0], q[1] - a[1], b[1] - q[1]) if (min(q[0] - a[0], b[0] - q[0]) > r or min(q[1] - a[1], b[1] - q[1]) > r) else r - math.hypot(r - min(q[0] - a[0], b[0] - q[0]), r - min(q[1] - a[1], b[1] - q[1]))
    ma, mb = .055, .060
    def relief(z, y):                                                 # cadre plein sur le tour, champ embouti en creux de 16 mm, deux nervures de raidissement
        k = rr((z, y), (d0(y) + ma, y0 + mb), (d1(y) - ma, y1 - .125), .06)
        return .022 - .016 * lisse(k / .016)
    zs = lambda y: np.unique(np.concatenate([[0, .02 / w], np.linspace(ma / w - .006, (ma + .065) / w, 9), np.linspace(.18, .82, 7), 1 - np.linspace(ma / w - .006, (ma + .065) / w, 9), [1 - .02 / w, 1]]))
    ys = np.unique(np.concatenate([[y0 + .004, y0 + .02], np.linspace(y0 + mb - .004, y0 + mb + .065, 9), np.linspace(y0 + mb + .10, y1 - .25, 5), np.linspace(y1 - .195, y1 - .120, 9), [y1 - .06, y1 - .015, y1 - .002]]))
    G = []
    for y in ys:
        L_ = []
        for u in zs(y):
            z = d0(y) + (d1(y) - d0(y)) * u
            e = relief(z, y) * min(1, .25 + min(u, 1 - u) * w / .012, .25 + (y - y0) / .012)
            L_.append((X(z, y) - sg * e, y, z))
        G.append(L_)
    G = np.array(G)
    E.p(nom, 'peinture', 2).nappe(G, ref=ref, fin=False)
    PB = BVHTree.FromPolygons(G.reshape(-1, 3).tolist(), [(i * G.shape[1] + k, i * G.shape[1] + k + 1, (i + 1) * G.shape[1] + k + 1, (i + 1) * G.shape[1] + k) for i in range(G.shape[0] - 1) for k in range(G.shape[1] - 1)])

    def S(z, y):
        q = PB.ray_cast((moy - sg * .5, float(y), float(z)), (sg, 0, 0))[0]
        return q[0] if q is not None else X(z, y) - sg * .015
    vis = lambda z, y, x, r=.0065: E.tour(V(x, y, z), V(x, y, z) + d, [(0, r), (.0022, r * .95), (.0038, r * .5), (.0040, 0)], 10)
    # joint de portière
    J = [V(X(d1(y) - .008, y) - sg * .020, y, d1(y) - .008) for y in np.linspace(y1 - .01, y0 + .02, 11)] + [V(X(z, y0 + .010) - sg * .020, y0 + .010, z) for z in np.linspace(d1(y0) - .03, d0(y0) + .03, 7)] + [V(X(d0(y) + .008, y) - sg * .020, y, d0(y) + .008) for y in np.linspace(y0 + .02, y1 - .01, 11)]
    E.m('ebonite', 0).tube(J, .0070, 6)
    # trappe d'accès au mécanisme (tôle vissée) ou panneau de vinyle agrafé
    a, b = d0(ym) + ma + .055, d1(ym) - ma - .055
    ya, yb = y0 + mb + .045, y1 - .125 - .050
    if camion:
        yb = min(yb, ya + (yb - ya) * .74)
    P = []
    for ox, oy, t0 in ((b - .03, yb - .03, 0), (a + .03, yb - .03, 90), (a + .03, ya + .03, 180), (b - .03, ya + .03, 270)):
        P += [(ox + .03 * math.cos(math.radians(t0 + 90 * k / 4)), oy + .03 * math.sin(math.radians(t0 + 90 * k / 4))) for k in range(5)]
    cz, cy = (a + b) / 2, (ya + yb) / 2
    A = []
    for k, e in ((1.0, .0), (1.0, .0030), (.985, .0045), (.5, .0045), (.0005, .0045)):
        A.append([(S(cz + (z - cz) * k, cy + (y - cy) * k) - sg * e, cy + (y - cy) * k, cz + (z - cz) * k) for z, y in P + P[:1]])
    E.m('skai' if camion else 'peinture', 1).nappe(np.array(A), ref=ref, fin=False)
    E.m('acier', 0)
    for k in range(4):
        for y in (ya + .014, yb - .014):
            z = a + .030 + (b - a - .060) * k / 3
            vis(z, y, S(z, y) - sg * .0045)
    for z in (a + .014, b - .014):
        vis(z, cy, S(z, cy) - sg * .0045)
    # barre de tirage sur deux platines, posée sur la traverse haute
    yt, zt = y1 - .075, d0(ym) + w * .34
    for z in (zt - .105, zt + .105):
        x = S(z, yt)
        E.m('acier', 0).boite((x - sg * .0015, yt, z), (.004, .040, .032), .0012)
        vis(z, yt + .012, x - sg * .0035, .0045)
        vis(z, yt - .012, x - sg * .0035, .0045)
    x = S(zt, yt) - sg * .003
    E.m('chassis', 1).tube([(x, yt, zt - .105), (x - sg * .026, yt, zt - .102), (x - sg * .040, yt, zt - .086), (x - sg * .042, yt, zt - .05), (x - sg * .042, yt, zt + .05), (x - sg * .040, yt, zt + .086), (x - sg * .026, yt, zt + .102), (x, yt, zt + .105)], .0085, 10)
    # serrure : boîtier d'acier vissé à l'arrière, tringle et palette d'ouverture
    zl, yl = d0(yt) + .062, y1 - .165
    x = S(zl, yl)
    E.m('acier', 0).boite((x - sg * .009, yl, zl), (.020, .095, .070), .003)
    for dy, dz in ((.036, .024), (-.036, .024), (.036, -.024), (-.036, -.024)):
        vis(zl + dz, yl + dy, x - sg * .019, .0045)
    zo, yo = zl + .125, yl + .020
    xo = S(zo, yo)
    E.tube([(x - sg * .012, yo, zl + .030), (max(xo - sg * .012, x - sg * .012) if sg < 0 else min(xo - sg * .012, x - sg * .012), yo, zo)], .0035, 6)
    c = V(xo, yo, zo)
    E.m('chassis', 0).tour(c, c + d, [(0, .020), (.010, .019), (.014, .012), (.022, .011), (.023, 0)], 16)
    b_ = commandes.debut(E)
    E.m('chrome' if E.famille != 'sovietique' else 'acier', 0).tube([c + d * .020, c + d * .026 + V(0, -.004, .030), c + d * .024 + V(0, -.012, .085)], [.0075, .0065, .0072], 9)
    commandes.fin(E, b_, 'tire_' + nom[-3:], 'r', c, (-1, 0, 0), .5)
    if glace:                                                         # lève-glace à manivelle
        z, y = d0(ym) + w * .74, y1 - .215
        c = V(S(z, y), y, z)
        E.m('chassis', 0).tour(c, c + d, [(0, .025), (.004, .0245), (.007, .016), (.020, .0125), (.026, .0115), (.027, 0)], 18)
        e = c + d * .032 + V(0, -.058, -.050)
        b_ = commandes.debut(E)
        E.m('chrome' if E.famille != 'sovietique' else 'acier', 0).tube([c + d * .019, c + d * .030 + V(0, -.012, -.010), e], [.0090, .0072, .0062], 8)
        E.m('plastique', 0).tour(e - d * .004, e + d, [(0, .008), (.006, .012), (.018, .0135), (.028, .0115), (.034, 0)], 14)
        commandes.fin(E, b_, 'glace_' + nom[-3:], 'r', c, d, 22.)
    if avant:                                                         # sangle d'arrêt, côté charnières
        z, y = d1(ym) - .030, ym
        x = S(z, y)
        E.m('ebonite', 0).nappe([[(x - sg * q, y + dy, z + dz) for dy in (-.016, .016)] for q, dz in ((.001, -.045), (.004, -.02), (.016, .01), (.022, .05))], ref=(moy + sg * .3, y, z - .2), fin=False)
        E.m('acier', 0).boite((x - sg * .003, y, z - .036), (.004, .042, .018), .001)
    return True


CHAMPS = {'peugeot': 'h', 'mercedes': 'v', 'vip_mercedes': 'v', 'toyota': 'v', 'taxi_corolla': 'v', 'datsun': 'v', 'nissan': 'v', 'renault': 'h', 'vw_combi': 'h'}      # dessin du champ : 504 et 404 d'après photos, les autres déduits


def contre_porte(E, nom, sg, mur, z0, z1, y0, y1, y_ac, chrome=True, avant=True):
    """Intérieur de portière, dans l'ordre d'une vraie : tôle peinte et joint sur tout le tour, panneau rapporté aux coins arrondis, bandeau moussé et jonc sous la glace,
    champ cannelé, accoudoir venu du panneau, bas moquetté, vide-poches creux, haut-parleur, poignée en cuvette, manivelle, tirette. z0..y1 : bornes de la portière."""
    p_ = paroi(mur, sg, z0, z1, y0, y1)
    if not p_:
        return False
    X, moy, ref, d0, d1, ym = p_
    BP = BVHTree.FromPolygons(np.concatenate(E.L[nom][0]).tolist(), [tuple(int(k) for k in f) for f in E.L[nom][1]])
    # 1. tôle peinte de la portière et son joint : on les voit dépasser tout autour du panneau
    U = np.linspace(0, 1, 13)
    G = [[(X(d0(y) + (d1(y) - d0(y)) * u, y) - sg * .003, y, d0(y) + (d1(y) - d0(y)) * u) for u in U] for y in np.linspace(y0 + .004, y1 + .004, 13)]
    E.p(nom, 'peinture', 1).nappe(np.array(G), ref=ref, fin=False)
    yj = np.linspace(y0 + .016, y1 - .010, 15)
    J = [V(X(d1(y) - .010, y) - sg * .008, y, d1(y) - .010) for y in yj[::-1]] + [V(X(z, y0 + .012) - sg * .008, y0 + .012, z) for z in np.linspace(d1(y0 + .012) - .03, d0(y0 + .012) + .03, 9)] + [V(X(d0(y) + .010, y) - sg * .008, y, d0(y) + .010) for y in yj]
    E.m('ebonite', 0).tube(J, .0062, 6)
    # 2. panneau : bord roulé, coins ronds, trois matières
    ya, yh = y0 + .040, y1 - .006                                     # bas et haut du panneau
    yb, yc = ya + (yh - ya) * .25, yh - .098
    rc = min(.085, (yh - ya) * .22)

    def marge(y):
        m = .030
        for d, r in ((y - ya, rc), (yh - y, .022)):
            if d < r:
                m += r - math.sqrt(max(0, r * r - (r - d) ** 2))
        return m
    p0, p1 = (lambda y: max(d0(y), min(d0(y - .03), d0(y + .03))) + marge(y)), (lambda y: min(d1(y), max(d1(y - .03), d1(y + .03))) - marge(y))
    dessin = next((v for k, v in CHAMPS.items() if E.id.startswith(k) or k in E.id), 'l')
    w0 = p1(ym) - p0(ym)
    npl = max(8, round(w0 / .040))
    u_ = lambda w: [0, .004 / w, .012 / w] + list(np.arange(1, npl - 1 + 1e-6, .25) / npl if dessin == 'v' else np.linspace(.04, .96, 21)) + [1 - .012 / w, 1 - .004 / w, 1]
    US = u_(w0)

    def roule(u):                                                     # chant du panneau, sur 12 mm
        d = min(u, 1 - u) * w0
        return math.sqrt(max(0, 1 - (1 - min(1, d / .012)) ** 2))
    Y = []
    for a in (0, .004, .012, .05, (yb - ya) * .55, yb - ya - .006):
        Y.append((ya + a, .012 * math.sqrt(max(0, 1 - (1 - min(1, a / .012)) ** 2)), 0))
    Y.append((yb, .008, 0))
    Y += [(yb, .008, 1)]
    n = max(5, round((yc - yb) / .030))
    for k in range(n):
        for a in ((.0, .12, .5, .88) if dessin == 'h' else (.12, .88) if not k or k == n - 1 else (.5,)):
            y = yb + (yc - yb) * (k + a) / n
            Y.append((y, .010 + (.0075 * math.sin(math.pi * a) ** .6 if dessin == 'h' else .005 * min(1, (y - yb) / .02, (yc - y) / .02)), 1))
    Y += [(yc, .009, 1), (yc, .009, 2)]
    for a, e in ((.05, .020), (.14, .029), (.32, .035), (.60, .036), (.82, .031), (.93, .022), (1, .004)):      # bandeau moussé : un vrai bourrelet
        Y.append((yc + (yh - yc) * a, e, 2))
    G = {0: [], 1: [], 2: []}
    for y, e, m in Y:
        a, b = p0(y), p1(y)
        L_ = []
        for u in US:
            z, f = a + (b - a) * u, e
            if m == 1 and dessin == 'v' and 1 / npl - 1e-6 <= u <= 1 - 1 / npl + 1e-6:
                f = e + .0085 * abs(math.sin(math.pi * u * npl)) ** .5 * min(1, (y - yb) / .025, (yc - y) / .025)
            if m == 1 and dessin == 'l':                              # champ lisse, cadre soudé
                d = min((u - .06) * w0, (.94 - u) * w0, y - yb - .03, yc - .03 - y)
                f = e + (.004 if d > .006 else 0) - (.003 if abs(d) < .004 else 0)
            L_.append((X(z, y) - sg * (.004 + f * roule(u)), y, z))
        G[m].append(L_)
    P_, F_ = [], []
    for m, mat in ((0, 'moquette'), (1, 'skai'), (2, 'mousse')):
        g = np.array(G[m])
        E.m(mat, 1).nappe(g, ref=ref, fin=False)
        k, (a, b) = sum(len(q) for q in P_), g.shape[:2]
        P_.append(g.reshape(-1, 3))
        F_ += [(k + i * b + j, k + i * b + j + 1, k + i * b + b + j + 1, k + i * b + b + j) for i in range(a - 1) for j in range(b - 1)]
    PB = BVHTree.FromPolygons(np.concatenate(P_).tolist(), F_)

    def S(z, y, r=0):                                                 # peau du panneau : tout ce qui suit s'y appuie ; r : au plus saillant dans ce rayon
        q = [PB.ray_cast((moy - sg * .5, float(y + dy), float(z + dz)), (sg, 0, 0))[0] for dy, dz in (((0, 0),) if not r else ((0, 0), (r, 0), (-r, 0), (0, r), (0, -r)))]
        q = [v[0] for v in q if v is not None]
        return (min(q) if sg > 0 else max(q)) if q else X(z, y) - sg * .015
    Z = lambda y, a=.03, b=.97, n=15: [p0(y) + (p1(y) - p0(y)) * u for u in np.linspace(a, b, n)]
    E.m('chrome' if chrome else 'plastique', 0).tube([V(S(z, yc + .002) - sg * .001, yc, z) for z in Z(yc)], .0032, 6)
    E.m('ebonite', 0).tube([V(S(z, yb + .002) - sg * .001, yb, z) for z in Z(yb)], .0030, 5)
    # 3. appui de glace : tablette de bout en bout jusqu'au verre, jonc et lécheur ; elle coiffe l'épaule de tôle, si loin qu'elle rentre
    zz = np.linspace(d0(y1) + .006, d1(y1) - .006, 17)
    av_, haut = [], []
    for z in zz:
        b, m, t = X(z, y1 - .004), 0, y1
        for a in np.arange(.0, .13, .01):
            g = BP.ray_cast((b - sg * float(a), y1 + .05, float(z)), (0, -1, 0))[0]
            if g is not None and g[1] > y1 - .075:
                m, t = max(m, a + .010), max(t, g[1])
        av_.append(m)
        haut.append(t)
    lis = lambda q: np.convolve(np.pad([max(q[max(0, k - 1):k + 2]) for k in range(len(q))], 2, 'edge'), np.ones(5) / 5, 'valid')
    G = []
    for z, m, t in zip(zz, lis(av_), lis(haut)):
        b, m = X(z, y1 - .004), max(.010, m)
        G.append([(b - sg * (m - .004), y1 - .012, z), (b - sg * m, y1 - .004, z), (b - sg * (m - .001), t + .004, z), (b - sg * (m - .006), t + .008, z), (b + sg * .012, t + .008, z)])
    G = np.array(G)
    if avant:                                                         # l'épaule de caisse converge vers le pare-brise : ramenée sous la tablette, elle ne pointe plus dans l'habitacle
        rentrer(E, nom, sg, lambda z: sg * X(z, y1 - .04), (z0 + z1) / 2, z1 + .02, y1 - .13, y1 + .03)
        if 'v_pb' in E.L:                                             # entre portière et planche, le retour de pied de montant est gainé
            g = np.concatenate(E.L['v_pb'][0])
            g = g[(sg * g[:, 0] > sg * G[-1, 1, 0] - .12) & (g[:, 1] < g[:, 1].min() + .12)]
            L = E.L['caisse']
            P = np.concatenate(L[0])
            for i, (f, m) in enumerate(zip(L[1], L[2])):
                if MATIERES[m] == 'peinture' and len(g):
                    q = P[list(f)]
                    c = q.mean(0)
                    n = np.cross(q[1] - q[0], q[2] - q[0])
                    if z1 - .15 < c[2] < g[:, 2].max() - .02 and y1 - .13 < c[1] < y1 + .06 and -.14 < sg * (c[0] - G[-1, 1, 0]) < .045 and abs(n[1]) > .6 * np.linalg.norm(n):
                        L[2][i] = MATIERES.index('mousse')
    E.m('mousse', 1).nappe(G, ref=(moy + sg * .3, y1 - .3, ref[2]), fin=False)
    E.m('chrome' if chrome else 'ebonite', 0).tube([V(*q[1]) - V(sg * .001, 0, 0) for q in G], .0030, 6)
    E.m('ebonite', 0).tube([V(q[4][0], q[4][1] + .002, q[4][2]) for q in G], .0045, 5)
    zt = d0(y1) + (d1(y1) - d0(y1)) * .10                             # tirette de condamnation
    b = V(X(zt, y1 - .004) - sg * .001, float(np.interp(zt, zz, G[:, 4, 1])), zt)
    E.m('plastique', 0).tour(b, b + (0, 1, 0), [(0, .007), (.003, .0065), (.004, .0038), (.022, .0040), (.030, .0055), (.034, .0045), (.035, 0)], 12)
    # 4. accoudoir : massif, dessus plat, sort du panneau par un congé ; son nez se relève en poignée de tirage
    a, b = p0(y_ac), p1(y_ac)
    L = b - a
    za, zb = a + L * .10, a + L * .74
    A, J, plein = [], [], []
    for t in np.concatenate([.09 * (1 - np.cos(np.linspace(0, math.pi / 2, 8))), np.linspace(.13, .82, 15), 1 - .14 * (1 - np.cos(np.linspace(math.pi / 2, 0, 8)))]):
        z = za + (zb - za) * t
        m = math.sqrt(max(0, 1 - max(0, 1 - t / .09) ** 2)) * math.sqrt(max(0, 1 - max(0, 1 - (1 - t) / .14) ** 2))     # bouts en ogive
        e = .016 + .052 * m * (1 - .25 * lisse((t - .60) / .35))
        dy, h = .062 * lisse((t - .60) / .36), (.034 - .012 * lisse((t - .55) / .35)) * (.06 + .94 * m)
        y = y_ac + dy
        c = S(z, y, .024) + sg * .014
        r_ = [(0, 1.18), (.12, 1.04), (.40, 1.0), (.80, .98), (.95, .82), (1.0, .48), (1.0, -.10), (.93, -.55), (.72, -.92), (.38, -1.25), (.12, -1.62), (0, -1.95)]
        A.append([(c - sg * e * p, y + h * q, z) for p, q in r_])
        J.append(V(c - sg * (e + .0008), y + h * .18, z))
    E.m('mousse', 1).nappe(np.array(A), ref=(moy + sg * .06, y_ac, (za + zb) / 2), fin=False)
    if chrome:
        E.m('chrome', 0).tube(J[1:-1], .0028, 6)
    # 5. vide-poches : coque ouverte sur le dessus, fond sombre
    if avant:
        yp, hp = ya + .035, min(.115, (yb - ya) * .85)
        a, b = p0(yp + hp / 2), p1(yp + hp / 2)
        B, C_ = [], []
        for t in np.linspace(0, 1, 17):
            z = a + (b - a) * (.12 + .52 * t)
            e = .046 * min(1, lisse(min(t, 1 - t) / .10))
            c = S(z, yp + hp / 2, .02) + sg * .002
            B.append([(c - sg * e * .02, yp + hp, z), (c - sg * (e - .006) if e > .006 else c, yp + hp, z), (c - sg * e, yp + hp - .003, z), (c - sg * (e + .003), yp + hp - .014, z), (c - sg * e, yp + hp * .55, z), (c - sg * e * .90, yp + hp * .22, z), (c - sg * e * .60, yp + .006, z), (c, yp, z)])
        B = np.array(B)
        E.m('plastique', 1).nappe(B[:, 1:], ref=(moy + sg * .02, yp + hp / 2, (a + b) / 2), fin=False)
        E.nappe(np.stack([B[:, 1], B[:, 1] * (1, 0, 1) + (0, yp + .02, 0)], 1), ref=(moy - sg * .3, yp, (a + b) / 2), fin=False)      # paroi intérieure
        E.m('ebonite', 0).nappe(np.stack([B[:, 1] * (1, 0, 1) + (0, yp + .022, 0), B[:, 0] * (1, 0, 1) + (0, yp + .022, 0)], 1), ref=(moy, yp - 1, (a + b) / 2), fin=False)
        # 6. haut-parleur, à l'avant du bas de panneau
        rh = min(.062, (yb - ya) * .42)
        yq = ya + (yb - ya) * .52
        zq = p1(yq) - rh - .055
        o, d = V(S(zq, yq, rh) + sg * .001, yq, zq), V(-sg, 0, 0)
        if zq - rh > a + (b - a) * .66:
            E.m('plastique', 1).tour(o, o + d, [(0, rh + .006), (.005, rh + .005), (.008, rh), (.006, rh - .006), (.003, rh - .008)], 28)
            E.m('ebonite', 0).tour(o, o + d, [(.002, rh - .006), (.002, 0)], 28)
            E.m('plastique', 0)
            for k in range(-4, 5):
                y = k * rh * .19
                w = math.sqrt(max(0, (rh - .008) ** 2 - y * y))
                E.boite(o + d * .0045 + (0, y, 0), (.003, .0042, 2 * w), .0008)
    # 7. poignée d'ouverture : cuvette creusée dans le bandeau, cadre chromé, palette
    y = (yc + yh) / 2
    z = p0(y) + (p1(y) - p0(y)) * (.80 if avant else .84)
    c, d = V(S(z, y, .024), y, z), V(-sg, 0, 0)
    E.m('chrome' if chrome else 'plastique', 0)
    for dy, dz, a, b in ((.026, 0, .006, .108), (-.026, 0, .006, .108), (0, .051, .052, .006), (0, -.051, .052, .006)):
        E.boite(c + (0, dy, dz), (.007, a, b), .002)
    E.m('ebonite', 0).boite(c - d * .001, (.004, .048, .098), .001)
    b_ = commandes.debut(E)
    E.m('chrome', 0).boite(c + d * .0045 + (0, .002, .010), (.006, .020, .070), .0028)
    commandes.fin(E, b_, 'tire_' + nom[-3:], 'r', c + d * .004 + (0, .002, .044), (0, sg, 0), .38)
    # 8. manivelle : platine sur le champ, bras coudé, boule ; sous le nez de l'accoudoir
    y = min(y_ac - .012, yc - .10)
    z = p0(y) + (p1(y) - p0(y)) * .845
    c = V(S(z, y, .020), y, z)
    E.m('plastique', 0).tour(c, c + d, [(0, .027), (.004, .0265), (.007, .018), (.018, .0135), (.026, .012), (.027, 0)], 20)
    e = c + d * .032 + V(0, -.052, -.052)
    b_ = commandes.debut(E)
    E.m('chrome', 0).tube([c + d * .018, c + d * .029 + V(0, -.012, -.012), (c + e) / 2 + d * .016, e], [.0092, .0078, .0066, .0060], 8)
    E.m('plastique', 0).tour(e - d * .004, e + d, [(0, .008), (.006, .012), (.018, .0135), (.028, .0115), (.033, .006), (.034, 0)], 14)
    commandes.fin(E, b_, 'glace_' + nom[-3:], 'r', c, d, 22.)
    return True


def zm_(a, b):
    return (a + b) / 2


def etendue(E, nom):
    """Bornes d'une pièce d'après ses seules faces (une nappe découpée garde des sommets sans face)."""
    P = np.concatenate(E.L[nom][0])[sorted({int(i) for f in E.L[nom][1] for i in f})]
    return P.min(0), P.max(0)


# ---------------------------------------------------------------------------------------------- colonne
def colonne(E, c, ax, M, fin, r):
    """Fourreau en deux coquilles, du moyeu au dessous de la planche ; commodos et antivol en sortent."""
    P = np.concatenate(E.L['volant'][0])[sorted({i for f in E.L['volant'][1] for i in f})]
    if np.linalg.norm(P.mean(0) - c) > np.linalg.norm(P.mean(0)):      # sommets rangés autour du pivot
        P = P + c
    d = P - c
    moyeu = np.linalg.norm(d - np.outer(d @ ax, ax), axis=1) < .045
    A = c + ax * (float((d[moyeu] @ ax).min()) - .005 if moyeu.any() else -.02)     # le fourreau commence à 5 mm du dos du moyeu
    face = (E.planche_[0] + .03 - A[2]) / max(.2, -ax[2]) if hasattr(E, 'planche_') else 0
    L = min(.34, max(.12, face, 0), max(.12, float(np.linalg.norm(A - fin)) * .95))    # et entre dans la planche ; plus incliné, il passe dessous
    d = (fin - A) / np.linalg.norm(fin - A)
    G = []
    for t, a, b in ((0, .024, .024), (.02, .034, .033), (.10, .040, .037), (.45, .046, .044), (1, .050, .056)):
        o = A - ax * (L * t)
        G.append([o + M @ V(a * math.copysign(abs(math.cos(q)) ** .6, math.cos(q)), b * math.copysign(abs(math.sin(q)) ** .6, math.sin(q)) - .010 * t, 0) for q in np.linspace(0, 2 * math.pi, 25)])
    E.p('interieur', 'plastique', 1).nappe(np.array(G), ref=A - ax * L / 2, fin=False)
    E.poser(G[-1][:-1], [tuple(range(24))], ref=A)
    for s in (1, -1):                                                 # joint des deux coquilles
        E.m('ebonite', 0).tube([A - ax * (L * t) + M @ V(s * (a + .0004), -.010 * t, 0) for t, a in ((.10, .040), (.45, .046), (1, .050))], .0012, 4)
    E.m('acier', 0).cyl(A - ax * (L * .95), fin, .019, .019, 12)
    lc = min(1, (r / .20) ** 2)
    for s in (1, -1):
        o = A - ax * .032
        P = [o + M @ V(s * .036, 0, 0), o + M @ V(s * .10 * lc, .010, 0) + ax * .006, o + M @ V(s * .150 * lc, .014, 0) + ax * .010]
        E.m('plastique', 0).tour(P[0], P[1], [(0, .013), (.010, .011), (.014, .006)], 12)
        b_ = commandes.debut(E)
        E.tube(P, [.0055, .0048, .0052], 8)
        E.tour(P[-1], P[-1] + (P[-1] - P[-2]), [(-.034, .0055), (-.030, .0085), (.004, .0088), (.008, .006), (.009, 0)], 12)
        commandes.fin(E, b_, 'cligno' if s > 0 else 'route' if 'essuie' in getattr(E, 'gestes_', {}) else 'essuie', 'r', o, ax, .14)
    k = A - ax * (L * .42) + M @ V(-.040, -.012, 0)                    # antivol : barillet logé dans la coquille, clé en place
    q = M @ V(-1, -.12, 0) + ax * .35
    q = q / np.linalg.norm(q)
    E.m('plastique', 0).tour(k, k + q, [(0, .019), (.012, .0185), (.015, .016)], 18)
    E.m('chrome', 0).tour(k, k + q, [(.012, .0145), (.017, .014), (.018, .010), (.018, 0)], 18)
    w = np.cross(q, M @ V(0, 1, 0))
    B = np.stack([q, M @ V(0, 1, 0), w / np.linalg.norm(w)], 1)
    b_ = commandes.debut(E)
    E.m('acier', 0).boite(k + q * .026, (.018, .008, .002), .0005, tourne=B)
    E.m('ebonite', 0).boite(k + q * .044, (.022, .022, .006), .002, tourne=B)
    commandes.fin(E, b_, 'cle', 'r', k, q, -1.2)
