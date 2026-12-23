"""L'habitacle comme il est construit : plancher et tunnel, sièges sur glissières, console posée sur le tunnel, leviers ancrés, pédales pendues au tablier, garnitures de portière, ceintures.
Règle : toute pièce touche ce qui la porte. Formes relevées sur les photos d'intérieur des brochures (504 berline et familiale, 1983)."""
import math

import numpy as np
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
def hauteur_tunnel(E, z):
    """Dessus du tunnel de transmission (au-dessus du plancher) à l'abscisse z."""
    if not getattr(E, 'tunnel_', None):
        return 0.0
    h, _, zt, za = E.tunnel_
    return h * (1 + .45 * lisse((z - (zt - .42)) / .40))


def plancher(E, c, hanche, fond, tunnel, large):
    """Tunnel moquetté de la boîte au pont, tapis de caoutchouc et talonnière ; tunnel : (hauteur, largeur) ou None."""
    z, y, _, prof = E.planche_
    zt, so = z + max(prof, .14) - .004, E.sol_ - .006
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
    zt, so = z + max(prof, .14), E.sol_ - .006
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


def pedalier(E, x, haut, camion=False):
    """Embrayage et frein pendus au tablier, bras coudés sur un axe commun ; accélérateur articulé au plancher."""
    z, y, _, prof = E.planche_
    zt, so = z + max(prof, .14), E.sol_ - .006
    a = V(x, min(haut, so + .46), zt - .05)
    E.p('interieur', 'acier', 0).cyl(a + (.125, 0, 0), a - (.055, 0, 0), .009, n=10)
    for k in (.13, -.058):                                            # platine de l'axe, vissée au tablier
        E.boite(a + (k, .0, .027), (.005, .07, .060), .001)
    T = hb.rx(-.42)
    for dx in (.095, -.012):
        p = V(x + dx, so + .165, zt - .165)
        E.m('chassis', 0).tube([a + (dx, 0, 0), a + (dx, -.09, -.012), a + (dx, -.17, -.045), p + (0, .060, .012), p + T @ V(0, 0, .009)], [.0085, .0085, .0085, .0080, .0075], 8)
        E.m('acier', 0).boite(p + T @ V(0, 0, .006), (.058, .052, .005), .002, tourne=T)
        E.m('ebonite', 0).boite(p, (.062, .056, .010), .004, tourne=T)
        for j in range(5):
            E.boite(p + T @ V(0, -.018 + .009 * j, -.006), (.050, .0036, .003), .001, tourne=T)
    b, t = V(x - .125, so + .010, zt - .150), V(x - .125, so + .175, zt - .075)        # accélérateur : du plancher vers le tablier
    d = t - b
    A = hb.rx(math.atan2(d[2], d[1]))
    E.m('acier', 0).cyl(b + (.030, 0, 0), b - (.030, 0, 0), .006, n=8)
    E.m('ebonite', 0).boite((b + t) / 2, (.050, float(np.linalg.norm(d)), .011), .004, tourne=A)
    for j in range(11):
        E.boite((b + t) / 2 + A @ V(0, -.074 + .0148 * j, -.0065), (.040, .0045, .003), .001, tourne=A)
    E.m('chassis', 0).tube([t - d * .25 + (0, 0, .004), (t[0], t[1] - .02, zt - .02), (t[0], t[1] + .03, zt + .005)], .005, 6)
    if not camion:                                                    # repose-pied, contre le passage de roue
        E.m('ebonite', 0).boite((x + .185, so + .085, zt - .115), (.055, .15, .012), .004, tourne=hb.rx(-.75))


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
    E.m('chrome' if f != 'moderne' else 'acier', 1).tube(P, [.0085, .0078, .0068, .0062], 10)
    hb.pommeau(E, P[-1] + (0, .012, -.002), A, True)


def frein_main(E, hanche, x=0.0):
    """Entre les sièges, sur le tunnel : platine, lumière, levier, poignée et bouton de verrouillage."""
    z = hanche[2] - .09
    co = getattr(E, 'console_', None)
    if co and co[2] < z + .20:
        return
    y = E.sol_ - .006 + hauteur_tunnel(E, z)
    E.p('interieur', 'plastique', 1).boite((x, y + .012, z + .02), (.066, .045, .17), .012)
    b, d = V(x, y + .022, z - .03), V(0, math.sin(.30), math.cos(.30))
    E.m('acier', 0).tube([b, b + d * .17], .0085, 8)
    p = b + d * .15
    E.m('ebonite', 0).tour(p, p + d, [(0, .010), (.004, .0145), (.03, .0155), (.05, .0145), (.07, .0155), (.09, .0145), (.12, .0155), (.135, .0135), (.138, .007)], 14)
    E.m('chrome', 0).tour(p + d * .136, p + d, [(0, .0065), (.012, .0065), (.0145, .004), (.0145, 0)], 10)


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
    A = [(A[0][0], so)] + A + [(A[-1][0], so)]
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


def arriere(E, c):
    """Fond de l'habitacle : passages de roues habillés et, sur les berlines, cloison du coffre derrière la banquette et plage sous la lunette.
    Le coffre reste derrière sa cloison, on ne le voit plus des places."""
    if not hasattr(E, 'arriere_'):
        return
    C, style, malle = E.arriere_
    R, zc = c['rayon'], C.zess[1]
    fond = C.zav - C.fin
    tt = E.famille not in ('moderne', 'classique')
    m = 'peinture' if tt else 'moquette'
    xi = c['voie'] / 2 - .215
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
def contre_porte(E, nom, sg, mur, z0, z1, y0, y1, y_ac, chrome=True, avant=True):
    """Panneau complet plaqué sur la tôle : bandeau moussé sous la vitre, champ cannelé, accoudoir venu du panneau avec jonc et creux de tirage, bas moquetté et vide-poches ; coquille d'ouverture et manivelle."""
    Z = np.linspace(z0, z1, 17)
    yb, yc = y0 + (y1 - y0) * .24, y1 - .085
    Y = []                                                            # hauteur, épaisseur, matière : 0 bas, 1 champ, 2 bandeau
    for a in (0, .01, .5, .97, 1):
        Y.append((y0 + (yb - y0) * a, .016 if 0 < a < 1 else .004, 0))
    n = max(4, round((yc - yb) / .032))
    for k in range(n):
        for a in (0, .15, .5, .85):
            Y.append((yb + (yc - yb) * (k + a) / n, .010 + .007 * math.sin(math.pi * a) ** .5, 1))
    Y.append((yc, .010, 1))
    for a, e in ((0, .010), (.06, .024), (.35, .032), (.75, .032), (.94, .024), (1, .006)):
        Y.append((yc + (y1 - yc) * a, e, 2))
    T = {}

    def x_(z, y):
        k = (round(z, 3), round(y, 2))
        if k not in T:
            T[k] = mur(z, y)
        return T[k]
    base = [x_(z, (y0 + y1) / 2) for z in Z]
    if sum(b is not None for b in base) < 9:
        return False
    moy = float(np.median([b for b in base if b is not None]))
    G = {0: [], 1: [], 2: []}
    prec = None
    for i, z in enumerate(Z):
        bord = 0 if i in (0, len(Z) - 1) else 1
        C = {0: [], 1: [], 2: []}
        for y, e, m in Y:
            b = x_(z, y)
            b = moy if b is None or abs(b - moy) > .12 else b
            C[m].append((b - sg * (e * bord + .001), y, z))
        for m in C:
            G[m].append(C[m])
    ref = (moy + sg * .5, (y0 + y1) / 2, (z0 + z1) / 2)
    X = lambda z, y: (lambda b: moy if b is None or abs(b - moy) > .12 else b)(x_(z, y))
    for m, mat in ((0, 'moquette'), (1, 'skai'), (2, 'mousse')):
        E.p(nom, mat, 1).nappe(np.array(G[m]), ref=ref, fin=False)
    E.m('chrome' if chrome else 'plastique', 0).tube([V(X(z, yc) - sg * .013, yc, z) for z in Z[1:-1]], .0035, 6)
    # accoudoir : naît du panneau, s'épaissit, puis remonte en poignée ; les deux bouts meurent dans le panneau
    L = z1 - z0
    za, zb = z0 + L * .20, z0 + L * .80
    A, J = [], []
    for t in np.linspace(0, 1, 17):
        z = za + (zb - za) * t
        e = .062 * min(1, lisse(t / .16)) * min(1, lisse((1 - t) / .14)) + .004
        dy = .075 * lisse((t - .62) / .34)
        h = .030 - .010 * lisse((t - .55) / .3)
        c = X(z, y_ac + dy) + sg * .002
        A.append([(c, y_ac + dy + h, z), (c - sg * e * .78, y_ac + dy + h * .95, z), (c - sg * e * .97, y_ac + dy + h * .55, z), (c - sg * e, y_ac + dy, z), (c - sg * e * .92, y_ac + dy - h * .6, z), (c - sg * e * .55, y_ac + dy - h, z), (c, y_ac + dy - h * 1.25, z)])
        J.append(V(c - sg * (e + .0005), y_ac + dy - .004, z))
    E.m('mousse', 1).nappe(np.array(A), ref=(moy + sg * .02, y_ac, (za + zb) / 2), fin=False)
    if chrome:
        E.m('chrome', 0).tube(J[1:-1], .0030, 6)
    # vide-poches moulé au bas de la portière
    yp = y0 + (yb - y0) * .55
    if avant:
        B = []
        for t in np.linspace(0, 1, 9):
            z = z0 + L * (.30 + .55 * t)
            e = .050 * min(1, lisse(min(t, 1 - t) / .12)) + .010
            c = X(z, yp)
            B.append([(c - sg * .016, yp + .070, z), (c - sg * e, yp + .070, z), (c - sg * (e + .003), yp + .064, z), (c - sg * e, yp - .02, z), (c - sg * e * .7, yp - .050, z), (c - sg * .012, yp - .055, z)])
        E.m('plastique', 1).nappe(np.array(B), ref=(moy + sg * .02, yp, (z0 + z1) / 2), fin=False)
        E.m('ebonite', 0).nappe([[(b[1][0] + sg * .004, b[0][1] + .0005, b[0][2]), (b[0][0], b[0][1] + .0005, b[0][2])] for b in B[1:-1]], ref=(moy, yp - 1, zm_(z0, z1)), fin=False)
    # coquille d'ouverture : cuvette encastrée, palette chromée
    z, y = z0 + L * .66, yc - .045
    c, d = V(X(z, y) - sg * .015, y, z), V(-sg, 0, 0)
    E.m('chrome', 0)
    for dy, dz, a, b in ((.024, 0, .006, .096), (-.024, 0, .006, .096), (0, .045, .048, .006), (0, -.045, .048, .006)):
        E.boite(c + d * .003 + (0, dy, dz), (.010, a, b), .002)
    E.m('ebonite', 0).boite(c + d * .001, (.004, .044, .086), .001)
    E.m('chrome', 0).boite(c + d * .006 + (0, 0, .008), (.006, .018, .066), .0025)
    # manivelle de lève-vitre : platine contre le champ, bras, boule
    z, y = z0 + L * .80, y_ac - .035
    c = V(X(z, y) - sg * .013, y, z)
    E.m('plastique', 0).tour(c, c + d, [(0, .026), (.005, .025), (.007, .016), (.020, .013), (.026, .012), (.027, 0)], 20)
    e = c + d * .030 + V(0, -.045, -.055)
    E.m('chrome', 0).tube([c + d * .020, c + d * .028 + V(0, -.012, -.015), e], [.0085, .0070, .0060], 8)
    E.m('plastique', 0).tour(e - d * .004, e + d, [(0, .008), (.006, .012), (.020, .0135), (.030, .011), (.033, 0)], 14)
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
    A = c - ax * .028
    L = min(.24, max(.12, float(np.linalg.norm(A - fin)) * .8))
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
        E.tube(P, [.0055, .0048, .0052], 8)
        E.tour(P[-1], P[-1] + (P[-1] - P[-2]), [(-.034, .0055), (-.030, .0085), (.004, .0088), (.008, .006), (.009, 0)], 12)
    k = A - ax * (L * .42) + M @ V(-.040, -.012, 0)                    # antivol : barillet logé dans la coquille, clé en place
    q = M @ V(-1, -.12, 0) + ax * .35
    q = q / np.linalg.norm(q)
    E.m('plastique', 0).tour(k, k + q, [(0, .019), (.012, .0185), (.015, .016)], 18)
    E.m('chrome', 0).tour(k, k + q, [(.012, .0145), (.017, .014), (.018, .010), (.018, 0)], 18)
    w = np.cross(q, M @ V(0, 1, 0))
    B = np.stack([q, M @ V(0, 1, 0), w / np.linalg.norm(w)], 1)
    E.m('acier', 0).boite(k + q * .026, (.018, .008, .002), .0005, tourne=B)
    E.m('ebonite', 0).boite(k + q * .044, (.022, .022, .006), .002, tourne=B)
