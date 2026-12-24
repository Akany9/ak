# Postes de pilotage : le fuselage est réellement ouvert sous la verrière et derrière les vitres, la cuve est fermée, siège éjectable, planche inclinée, banquettes, manche, palonnier.
# Aiguilles et disques animables par le jeu : a_vit, a_alt, a_var, a_tr, a_temp, a_ess (aiguilles), a_cap (rose des caps qui tourne), a_hor (sphère de l'horizon, tournée par le roulis).
# Dispositions DÉDUITES du principe commun aux avions de l'époque (T de base au centre, moteur à droite, armement en haut) ; aucune n'est le relevé exact d'un appareil.
import math

import equipement as q
import habitacles as hb
import numpy as np
from mathutils.bvhtree import BVHTree
from tole import V


def enveloppe(P):
    """Enveloppe convexe d'un nuage plan, sens direct."""
    P = sorted({(round(float(a), 5), round(float(b), 5)) for a, b in P})
    def moitie(L):
        R = []
        for p in L:
            while len(R) > 1 and (R[-1][0] - R[-2][0]) * (p[1] - R[-2][1]) - (R[-1][1] - R[-2][1]) * (p[0] - R[-2][0]) <= 1e-9:
                R.pop()
            R.append(p)
        return R[:-1]
    return moitie(P) + moitie(P[::-1])


def trouer(E, contour, o, u, v, prof, pieces=('caisse',), mats=None, chutes=None, tri=None):
    """Retire de la peau ce qui tombe dans le prisme convexe (contour dans le plan o, u, v ; prof : bornes selon u × v). Les faces à cheval sont recoupées sur le contour."""
    o, u, v = V(*o), V(*u), V(*v)
    n = np.cross(u, v)
    C = np.array(enveloppe(contour))
    A, B = C, np.roll(C, -1, 0)
    N2 = np.stack([-(B - A)[:, 1], (B - A)[:, 0]], 1)                  # vers l'intérieur
    N2 /= np.maximum(np.linalg.norm(N2, axis=1, keepdims=True), 1e-9)
    lo, hi = C.min(0), C.max(0)
    plans = list(zip(A, N2)) + ([(V(0, 0, prof[0]), V(0, 0, 1)), (V(0, 0, prof[1]), V(0, 0, -1))] if tri is not None else [])      # avec tri : les faces à cheval sont aussi tranchées en profondeur
    k = 0
    for nom in pieces:
        if nom not in E.L:
            continue
        L = E.L[nom]
        S = np.concatenate(L[0])
        Q = np.stack([(S - o) @ u, (S - o) @ v, (S - o) @ n], 1)
        F, Mt, Nv, U, neuf = [], [], [], [], []
        for kf, (f, m, nv, uv) in enumerate(zip(*L[1:5])):
            q_ = Q[list(f)]
            if tri is not None and not tri[nom][kf] or (mats and m not in mats) or not (prof[0] < q_[:, 2].mean() < prof[1] if tri is None else q_[:, 2].max() > prof[0] and q_[:, 2].min() < prof[1]) or (q_[:, :2].max(0) < lo).any() or (q_[:, :2].min(0) > hi).any():
                F.append(f), Mt.append(m), Nv.append(nv), U.append(uv)
                continue
            reste = [(S[i], Q[i], None if uv is None else np.asarray(uv[j], float)) for j, i in enumerate(f)]
            dehors = []
            for a, nn in plans:
                if len(reste) < 3:
                    break
                d = [float((p[1][:len(a)] - a) @ nn) for p in reste]
                de, ex = [], []
                for i in range(len(reste)):
                    p, r, dp, dr = reste[i], reste[i - 1], d[i], d[i - 1]
                    if (dp > 0) != (dr > 0):
                        t = dr / (dr - dp)
                        x = tuple(None if g is None else g + (h - g) * t for g, h in zip(r, p))
                        de.append(x), ex.append(x)
                    (de if dp > 0 else ex).append(p)
                if len(ex) > 2:
                    dehors.append(ex)
                reste = de
            if len(reste) < 3:
                F.append(f), Mt.append(m), Nv.append(nv), U.append(uv)
                continue
            k += 1
            if chutes is not None:                                    # ce qui est retiré, pour refermer derrière
                chutes.append((nom, m, nv, [p[0] for p in reste]))
            for g in dehors:
                b = L[5] + len(neuf)
                neuf += [p[0] for p in g]
                F.append(tuple(range(b, b + len(g)))), Mt.append(m), Nv.append(nv), U.append(None if uv is None else [p[2] for p in g])
        L[0][:] = [np.concatenate([S, np.array(neuf)]) if neuf else S]
        L[1][:], L[2][:], L[3][:], L[4][:] = F, Mt, Nv, U
        L[5] += len(neuf)
    return k


def prisme(E, P, d):
    """Plaque épaisse de contour quelconque convexe."""
    P = np.array(P, float)
    n = len(P)
    S = np.concatenate([P, P + V(*d)])
    E.poser(S, [tuple(range(n)), tuple(range(n, 2 * n))] + [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)], ref=S.mean(0))


def disque(E, piece, c, r, M, case, niv=0):
    """Disque imprimé qui tourne (rose des caps, sphère d'horizon)."""
    x0, y0, x1, y1 = hb.AVION[case]
    T = np.linspace(0, 2 * math.pi, 32, endpoint=False)
    E.p(piece, 'cadran3', niv).poser([c + M @ V(-r * math.cos(t), r * math.sin(t), 0) for t in T], [tuple(range(32))], ref=c - M @ V(0, 0, -1),
                                     uv=[[((x0 + x1) / 2 + (x1 - x0) * .5 * math.cos(t), (y0 + y1) / 2 + (y1 - y0) * .5 * math.sin(t)) for t in T]])
    E.pivot(piece, c, M @ V(0, 0, -1))


def image(E, c, l, h, M, case):
    x0, y0, x1, y1 = hb.AVION[case]
    E.p('interieur', 'cadran3', 0).poser([c + M @ V(-i * l / 2, j * h / 2, 0) for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1))], [(0, 1, 2, 3)], ref=c - M @ V(0, 0, -1), uv=[[(x0, y0), (x1, y0), (x1, y1), (x0, y1)]])


def instruments(E, f, incl, L, vifs=True):
    """L : [(a, b, r, sorte)] dans le plan de la planche ; f(a, b, h) donne le point."""
    M = hb.rx(incl)
    n = M @ V(0, 0, -1)
    X = M @ V(-1, 0, 0)
    Y = M @ V(0, 1, 0)
    if not hasattr(E, 'courses'):
        E.courses = {}
    for a, b, r, s in L:
        c = f(a, b, 0)
        piece = {'vit': 'a_vit', 'alt': 'a_alt', 'var': 'a_var', 'tr': 'a_tr', 'temp': 'a_temp', 'ess': 'a_ess'}.get(s)
        piece = piece if vifs and piece not in E.L else None
        if s in ('hor', 'cap'):
            p = ('a_hor' if s == 'hor' else 'a_cap')
            hb.cadran(E, c, r, incl, None, face='av_noir', jonc='plastique')
            disque(E, p if vifs and p not in E.L else 'interieur', c + n * .004, r * .98, M, 'av_' + s)
            if s == 'hor':                                            # maquette fixe
                for g in (1, -1):
                    E.p('interieur', 'feu_orange', 0).boite(c + n * .009 + X * g * r * .42, (r * .46, r * .07, .002), .0004, tourne=M)
                E.boite(c + n * .009, (r * .10, r * .10, .002), .0004, tourne=M)
            else:
                E.p('interieur', 'marquage', 0).poser([c + n * .009 + Y * r * .96 + X * r * .09, c + n * .009 + Y * r * .96 - X * r * .09, c + n * .009 + Y * r * .72], [(0, 1, 2)], ref=c)
        elif s in ('rwr', 'radar', 'alarme'):
            if s == 'alarme':
                E.p('interieur', 'plastique', 0).boite(c, (r * 2.1, r * 1.5, .012), .002, tourne=M)
                image(E, c + n * .0066, r * 2.0, r * 1.4, M, 'av_alarme')
            else:
                hb.cadran(E, c, r, incl, None, face='av_' + s, jonc='plastique')
        else:
            a0, et = {'alt': (0, 2 * math.pi), 'var': (-math.pi / 2, math.pi)}.get(s, (-2.2, 4.4))
            hb.cadran(E, c, r, incl, piece, a0, face='av_' + s, jonc='plastique')
            if s == 'alt' and piece:
                E.courses[piece] = (a0, et, 1000)
            elif s in ('vit', 'tr', 'temp', 'ess', 'var') and piece:
                E.courses[piece] = (a0, et, {'vit': 2400, 'tr': 110, 'temp': 900, 'ess': 1, 'var': 1}[s])
        for g, h in ((1, 1), (1, -1), (-1, 1), (-1, -1)):             # quatre vis par instrument
            if r > .03:
                p = c + X * g * r * .93 + Y * h * r * .93
                E.p('interieur', 'acier', 0).tour(p, p + n, [(0, .0042), (.0018, .0038), (.002, 0)], 6)


def interrupteurs(E, o, U, W, n, m, pas=.032, garde=()):
    """Rangées de basculeurs à collerette ; garde : indices sous capot rouge."""
    N = np.cross(U, W)
    N = N / np.linalg.norm(N)
    for i in range(n):
        for j in range(m):
            p = o + U * (i - (n - 1) / 2) * pas + W * (j - (m - 1) / 2) * pas
            E.p('interieur', 'acier', 0).tour(p, p + N, [(0, .0055), (.003, .0055), (.004, .003)], 8)
            E.tube([p, p + N * .012 + W * .005 * (1 if (i * 7 + j * 3) % 3 else -1)], .0018, 6)
            if (i, j) in garde:
                E.m('feu_rouge', 0).boite(p + N * .009, (.013, .017, .020), .002, tourne=np.stack([U, N, np.cross(U, N)], 1))


def siege_ejectable(E, s, sol, haut):
    """Baquet, dossier, parachute, repose-tête, poignées de mise à feu, harnais, deux rails."""
    x, y, z = s
    E.p('interieur', 'jante', 1)
    for g in (1, -1):                                                 # flancs du baquet
        prisme(E, [(x + g * .235, y - .10, z + .26), (x + g * .235, y + .12, z + .24), (x + g * .235, y + .30, z - .08), (x + g * .235, y + .62, z - .17), (x + g * .235, y + .62, z - .24), (x + g * .235, y - .10, z - .19)], (-g * .014, 0, 0))
        E.m('acier', 1).boite((x + g * .16, (sol + y + haut) / 2, z - .275), (.035, y + haut - sol, .045), .006)
        E.m('jante', 1)
    E.boite((x, y - .09, z + .04), (.46, .025, .46), .006)
    E.boite((x, y + .30, z - .215), (.46, .80, .03), .006)
    for g in (1, -1):                                                 # pieds jusqu'au plancher
        E.m('acier', 0).tube([(x + g * .17, y - .09, z + .18), (x + g * .17, sol, z + .10)], .014, 8)
    def coussin(c, l, h, e, M, mat='bache', n=4):                     # coussin capitonné
        for k in range(n):
            b = (k + .5) / n - .5
            E.p('interieur', mat, 1).boite(V(*c) + M @ V(0, b * h, 0), (l, h / n - .004, e), min(.022, e * .4), tourne=M)
    coussin((x, y - .045, z + .05), .41, .42, .065, hb.rx(math.pi / 2 - .06), 'bache', 3)
    coussin((x, y + .24, z - .165), .40, .48, .065, hb.rx(-.10), 'bache', 4)
    E.m('bache', 1).boite((x, y + .56, z - .20), (.38, .17, .11), .03)                                 # parachute plié
    E.m('skai', 1).boite((x, y + .76, z - .185), (.25, .19, .085), .03)                                 # repose-tête
    E.m('jante', 1).boite((x, y + .74, z - .245), (.30, .30, .05), .012)
    for g in (1, -1):                                                 # poignée haute, bretelles
        E.m('feu_orange', 0).tube([(x + g * .055, y + .86, z - .20), (x + g * .055, y + .87, z - .135), (x + g * .02, y + .855, z - .115), (x, y + .853, z - .113)], .008, 8)
        S = [V(x + g * .075, y + .55, z - .142), V(x + g * .085, y + .40, z - .118), V(x + g * .08, y + .22, z - .105), V(x + g * .045, y + .03, z - .03), V(x + g * .02, y + .00, z + .03)]
        E.m('mousse', 0).nappe(np.array([[p + V(-.021, 0, 0), p + V(.021, 0, 0)] for p in S]), ref=(x, y + .3, z - .4), fin=False)
    E.m('acier', 0).boite((x, y - .002, z + .035), (.055, .012, .05), .005)
    E.m('feu_orange', 0).tube([(x + .05, y - .02, z + .275), (x + .045, y + .035, z + .30), (x - .045, y + .035, z + .30), (x - .05, y - .02, z + .275)], .008, 8)      # poignée basse


def manche(E, p, sol, h=.42, av=0.0):
    x, y, z = p
    hb.soufflet(E, (x, sol, z), (0, 1, 0), .055, .020, .09)
    E.p('interieur', 'acier', 1).tube([(x, sol + .07, z), (x, sol + h * .55, z + .02 + av), (x, sol + h - .05, z - .03 + av)], .013, 12)
    g = V(x, sol + h, z - .035 + av)
    E.m('ebonite', 1).tour(g - (0, .055, 0), g + (0, 1, -.16), [(0, .012), (.004, .018), (.02, .0165), (.035, .018), (.055, .0165), (.075, .019), (.10, .021), (.115, .017), (.120, 0)], 20)
    E.m('feu_rouge', 0).tour(g + (.008, .058, -.012), g + (.008, 9, -.012), [(0, .005), (.006, .0045), (.007, 0)], 10)
    E.m('chrome', 0).tour(g + (-.010, .056, -.014), g + (-.010, 9, -.014), [(0, .004), (.008, .0035), (.012, .005), (.014, 0)], 10)
    E.m('acier', 0).tube([g + (0, .035, .020), g + (0, .025, .036), g + (0, .000, .030)], .004, 8)      # détente


def palonnier(E, x, sol, z):
    for g in (1, -1):
        c = V(x + g * .105, sol + .13, z)
        M = hb.rx(-.35)
        E.p('interieur', 'acier', 1).boite(c, (.10, .13, .012), .004, tourne=M)
        for k in range(4):
            E.m('ebonite', 0).boite(c + M @ V(0, -.045 + .03 * k, -.008), (.085, .008, .006), .002, tourne=M)
        E.m('acier', 0).tube([c + (0, -.05, .01), (c[0], sol + .03, z + .10)], .010, 8)
        E.boite((c[0], sol + .012, z + .06), (.05, .02, .22), .004)


def banquette(E, x, l, y, sol, z0, z1, cote, chasse=True):
    """Banquette latérale : caisson fermé, platines vissées, manette des gaz à gauche, radio à droite."""
    c = V(x, (y + sol) / 2, (z0 + z1) / 2)
    E.p('interieur', 'jante', 1).boite(c, (l, y - sol, z1 - z0), .008)
    n = 4
    U, W = V(1, 0, 0) * -1, V(0, 0, 1)
    for k in range(n):
        z = z0 + (z1 - z0) * (k + .5) / n
        p = V(x, y + .003, z)
        E.p('interieur', 'plastique', 0).boite(p, (l - .014, .006, (z1 - z0) / n - .008), .0015)
        for a in (1, -1):
            for b in (1, -1):
                v = p + (a * (l / 2 - .012), .003, b * ((z1 - z0) / n / 2 - .010))
                E.m('acier', 0).tour(v, v + (0, 1, 0), [(0, .003), (.0012, .0026), (.0014, 0)], 6)
        p = p + (0, .003, 0)
        if cote > 0 and k == n - 2 and chasse:                        # manette des gaz dans son secteur
            E.m('chassis', 0).boite(p + (0, .012, 0), (.030, .024, .11), .008)
            E.m('acier', 0).tube([p + (0, .015, -.01), p + (0, .085, .015)], .007, 8)
            E.m('ebonite', 1).tour(p + (-.045, .095, .018), p + (9, .095, .018), [(0, 0), (.001, .014), (.01, .019), (.05, .0175), (.085, .019), (.093, .013), (.094, 0)], 18)
            E.m('feu_rouge', 0).tour(p + (-.02, .110, .012), p + (-.02, 9, .012), [(0, .005), (.006, .004), (.007, 0)], 8)
        elif k % 3 == 0:
            interrupteurs(E, p, U, W, max(2, int(l / .034) - 1), 2, .032, ((0, 1),))
        else:                                                         # boutons rotatifs et fenêtre de fréquence
            for a in (-1, 1):
                b = p + (a * l * .24, 0, -.02)
                E.m('ebonite', 0).tour(b, b + (0, 1, 0), [(0, .013), (.004, .013), (.005, .010), (.015, .009), (.016, 0)], 16)
            E.m('chassis', 0).boite(p + (0, .001, .025), (l * .5, .004, .018), .001)


def flanc(E, k=0):
    """Demi-largeur intérieure du fuselage k à (z, y), sous `marge` de garnissage."""
    def large(zz, yy, marge=.035):
        a, b, l, e = E.formes[k](zz)
        return l * max(0.0, 1 - min(1, abs(yy - (a + b) / 2) / max((b - a) / 2, 1e-3)) ** e) ** (1 / e) - marge
    return large


def cuve(E, haut, w, Zs, sol, large, mat='jante'):
    """Ouvre la peau selon le contour de la verrière et ferme la cuve : lèvre, flancs nervurés, plancher. Rend la hauteur de la lèvre à chaque station."""
    ys = np.array([haut(w(zz), zz) for zz in Zs])
    # peau ouverte
    trouer(E, [(zz, sg * w(zz)) for zz in Zs for sg in (1, -1)], (0, 0, 0), (0, 0, 1), (1, 0, 0), (min(ys) - .20, getattr(E, 'toit_', max(ys) + .45)))
    # cuve : lèvre, flancs, plancher
    for sg in (1, -1):
        G = []
        for zz, yy in zip(Zs, ys):
            l = [(w(zz) + .004, yy + .004), (w(zz) - .012, yy - .004), (w(zz) - .014, yy - .030)]
            for t in np.linspace(.12, .92, 6):
                yv = yy + (sol - yy) * t
                l.append((min(w(zz) - .014 + .05 * t, large(zz, yv)), yv))
            l += [(l[-1][0] - .03, sol), (0, sol)]
            G.append([(sg * a, b, zz) for a, b in l])
        E.p('interieur', mat, 1).nappe(np.array(G), ref=(sg * 9, sol - 9, Zs[len(Zs) // 2]), fin=False)
        E.p('interieur', 'plastique', 0).tube([(sg * (w(zz) - .008), yy + .004, zz) for zz, yy in zip(Zs, ys)], .009, 8)      # joint de verrière
        for k in range((len(Zs) - 2) // 3):                               # faisceaux et nervures de flanc
            i = 2 + 3 * k
            yy = ys[i] - .05
            E.m('jante', 0).tube([(sg * (min(w(Zs[i]) - .014 + .05 * t, large(Zs[i], yy + (sol - yy) * t)) - .006), yy + (sol - yy) * t, Zs[i]) for t in (0, .3, .6, .9)], .008, 6)
        E.m('ebonite', 0).tube([(sg * (min(w(zz) + .005, large(zz, ys[i] - .16)) - .014), ys[i] - .16, zz) for i, zz in enumerate(Zs[1:-1], 1)], .007, 8)
    return ys


def chasse(E, haut, w, s, zr, armement='ouest', avant=None, planche_=True):
    """Poste monoplace. haut(x, z) : y de la peau ; w(z) : demi-largeur de la verrière ; s : hanches du pilote ; zr : fin de la verrière."""
    x0, y, z = s
    f = lambda zz: E.formes[0](zz)
    zp = z + .64                                                      # planche de bord
    za, zb = max(z - .34, zr + .02), zp + .10
    Zs = np.linspace(za, zb, 15)
    sol = max(y - .30, max(f(zz)[0] for zz in np.linspace(za, zp + .40, 6)) + .05)
    large = flanc(E)
    ys = cuve(E, haut, w, Zs, sol, large)
    def cloison(zz, yh, mat='jante'):
        i = int(np.argmin(abs(Zs - zz)))
        P = [(sg * min(w(Zs[i]) + .03, large(Zs[i], yv)), yv, zz) for sg in (1, -1) for yv in (np.linspace(sol, yh, 6) if sg > 0 else np.linspace(yh, sol, 6))]
        E.p('interieur', mat, 1).poser(P, [tuple(range(12))], ref=(0, y, zz + (1 if zz > z else -1)))
    cloison(za, ys[0] + .0)
    zt = zp + .10
    while zt < zp + .50 and large(zt + .04, sol + .30) > .16 and f(zt + .04)[1] > sol + .38:
        zt += .04
    n = 7                                                             # tunnel des pieds sous le capotage
    G = [[(sg * a, b, zz) for sg, a, b in [(1, min(.26, large(zz, sol + .28)), sol + .30), (1, min(.27, large(zz, sol + .15)), sol + .15), (1, min(.25, large(zz, sol + .02)), sol), (-1, min(.25, large(zz, sol + .02)), sol), (-1, min(.27, large(zz, sol + .15)), sol + .15), (-1, min(.26, large(zz, sol + .28)), sol + .30)]] for zz in np.linspace(zb, zt, n)]
    E.p('interieur', 'jante', 1).nappe(np.array(G), ref=(0, sol - 9, zb), fin=False)
    E.poser(G[-1], [tuple(range(6))], ref=(0, sol, zt + 1))
    palonnier(E, 0, sol, min(zt - .16, zp + .22))
    if planche_:
        planche(E, haut, w, y, zp, sol, armement)
    lb = max(.09, min(w(z), large(z, y)) - .245)
    for sg in (1, -1):
        x = sg * (.245 + lb / 2)
        banquette(E, x, lb, y + .06, sol, z - .16, zp - .10, sg)
    siege_ejectable(E, s, sol, .84)
    manche(E, (0, y, z + .34), sol, .46)
    return sol


def planche(E, haut, w, y, zp, sol, armement='ouest'):
    """Planche inclinée au contour arrondi, casquette, viseur, instruments."""
    incl = .16
    M = hb.rx(incl)
    yh = haut(w(zp), zp)
    l, H = 2 * w(zp) - .05, .44
    c0 = V(0, yh + .06 - H / 2, zp)
    f = lambda a, b, h=0.0: c0 + M @ V(-a, b, -.010 - h)
    P = [(-l / 2, -H / 2 + .06), (-l / 2, H * .20)] + [(-(l / 2) * math.cos(t) ** .7, H * .20 + H * .30 * math.sin(t) ** .8) for t in np.linspace(.15, math.pi / 2, 7)]
    P = P + [(-a, b) for a, b in P[:-1][::-1]]
    P = P[::-1] + [(-l / 2 + .07, -H / 2)] + [(l / 2 - .07, -H / 2)]
    P = enveloppe(P)
    E.p('interieur', 'plastique', 1)
    prisme(E, [c0 + M @ V(-a, b, -.010) for a, b in P], M @ V(0, 0, .02))
    A = [(-(l / 2 + .012) * math.copysign(abs(math.cos(t)) ** .7, math.cos(t)), H * .12 + H * .40 * abs(math.sin(t)) ** .8) for t in np.linspace(0, math.pi, 21)]
    E.p('interieur', 'mousse', 1).nappe(np.array([[c0 + M @ V(-a * k, b * (1 if k <= 1 else 1.02), 0) + V(0, dy, dz) for dz, k, dy in ((-.075, 1.0, .004), (-.080, 1.03, .010), (-.06, 1.04, .014), (.06, 1.0, .006), (.10, .97, .004))] + [V(-a * k, haut(-a * k, zp + dz) + .003, zp + dz) for dz, k in ((.13, .95), (.17, .90))] for a, b in A]), ref=c0 - (0, .1, -.05), fin=False)
    r = min(.040, l / 2 / 5.6)
    e = r * 2.42
    G = [(-e, .100, r, 'vit'), (0, .100, r * 1.12, 'hor'), (e, .100, r, 'alt'), (-e, .100 - e, r, 'g' if armement == 'ouest' else 'mach'), (0, .100 - e * 1.03, r, 'cap'), (e, .100 - e, r, 'var'),
         (-e * 1.88, .055, r * .78, 'mach' if armement == 'ouest' else 'g'), (e * 1.88, .055, r * .82, 'tr'), (e * 1.88, .055 - e * .90, r * .78, 'temp'), (-e * 1.88, .055 - e * .90, r * .78, 'rwr'),
         (-e * .95, .100 - e * 1.92, r * .74, 'ess'), (e * .95, .100 - e * 1.92, r * .74, 'huile'), (-e * 1.80, .055 - e * 1.72, r * .66, 'montre'), (e * 1.80, .055 - e * 1.72, r * .85, 'alarme')]
    instruments(E, f, incl, G)
    U, W = M @ V(-1, 0, 0), M @ V(0, 1, 0)
    interrupteurs(E, f(0, .100 - e * 2.10, .001), U, W, 4, 2, .026, ((3, 1),))
    # viseur : socle, optique, glace inclinée
    v = V(0, yh + .06 + H * .22, zp - .02)
    E.p('interieur', 'plastique', 1).boite(v + (0, .015, .02), (.12, .055, .16), .012)
    E.m('acier', 1).tour(v + (0, .040, .035), v + (0, 9, .035), [(0, .034), (.014, .034), (.016, .029), (.010, .026)], 24)
    E.m('verre', 0).tour(v + (0, .049, .035), v + (0, 9, .035), [(0, .026), (.004, 0)], 24)
    g = V(0, v[1] + .105, v[2] + .055)
    for sg in (1, -1):
        E.m('plastique', 0).tube([v + (sg * .046, .035, .005), g + (sg * .046, .050, .035)], .004, 6)
    if g[1] + .05 < yh + .60:
        E.m('verre', 0).boite(g, (.085, .115, .005), .001, tourne=hb.rx(.60))


def cabine(E, S, sol, voilure=False, plafond=True, console=True, k=0, demi=None):
    """Poste à deux : planche large, casquette, console centrale, plafonnier d'interrupteurs, volants ou manches et pas collectif. S : hanches des pilotes."""
    forme = k
    f = lambda zz: E.formes[forme](zz)
    xs = max(abs(p[0]) for p in S)
    y, z = S[0][1], S[0][2]
    zp = z + .74
    def large(zz, yy):
        a, b, l, e = f(zz)
        return l * max(0.0, 1 - min(1, abs(yy - (a + b) / 2) / max((b - a) / 2, 1e-3)) ** e) ** (1 / e) - .05
    incl, H = .14, .40
    M = hb.rx(incl)
    yh = y + (.40 if demi is None else .30)
    l = 2 * (demi or min(xs + .42, large(zp + .05, yh - H / 2), large(zp + .05, yh)))
    c0 = V(0, yh - H / 2, zp)
    g = lambda a, b, h=0.0: c0 + M @ V(-a, b, -.012 - h)
    E.p('interieur', 'plastique', 1).boite(c0, (l, H, .024), .010, tourne=M)
    X = np.linspace(-1, 1, 21)
    if demi is not None:                                              # bulle vitrée : la planche est portée par un pied central
        E.boite((0, (sol + yh - H * .6) / 2, zp + .06), (.30, yh - H * .6 - sol, .16), .03)
    E.m('mousse', 1).nappe(np.array([[(u * l / 2 * k, yh + .015 - .02 * abs(u) ** 4 + dy, zp + dz - .02 * abs(u) ** 3) for dz, dy, k in ((-.105, -.006, 1.0), (-.115, .004, 1.01), (-.10, .013, 1.01), (.05, .010, .98), (.22, -.03, .85))] for u in X]), ref=c0 - (0, .1, 0), fin=False)
    r = .040
    T = ((-.10, .10, r, 'vit'), (0, .10, r * 1.1, 'hor'), (.10, .10, r, 'alt'), (-.10, 0, r, 'couple' if not voilure else 'mach'), (0, 0, r, 'cap'), (.10, 0, r, 'var'))
    xs_ = min(xs, l / 2 - .16)
    for k, sg in enumerate((1, -1) if xs_ > .30 or demi is None else (1,)):                                  # gauche du véhicule = +x : pilote de gauche d'abord
        instruments(E, lambda a, b, h=0.0, sg=sg: g(a - sg * xs_, b, h), incl, T, vifs=k == 0)
    if xs_ > .28:
        n = min(9 if voilure else 5, max(2, int((2 * xs_ - .30) / .075)))
        L = [((i - (n - 1) / 2) * .074, .11 - .078 * j, .030, ('tr', 'temp', 'huile')[j] if (i + j) % 4 or j else 'ess') for i in range(n) for j in range(3)]
        L[0] = (*L[0][:3], 'tr')
        L[-1] = (*L[-1][:3], 'ess')
        instruments(E, g, incl, L)
    instruments(E, g, incl, [(0, -.145, .045, 'alarme')])
    if console:
        lc = max(.16, min(.34, 2 * xs - .56))
        E.p('interieur', 'jante', 1).boite((0, (sol + y + .02) / 2, z + .40), (lc, y + .02 - sol, .66), .015)
        for k in range(4):
            p = V(0, y + .024, z + .15 + .15 * k)
            E.m('plastique', 0).boite(p, (lc - .02, .008, .14), .002)
            if k == 2:
                for a in np.linspace(-1, 1, 4 if voilure else 2):     # manettes
                    b = p + (a * lc * .30, 0, 0)
                    E.m('acier', 0).tube([b, b + (0, .11, .03)], .006, 8)
                    E.m('ebonite', 0).tour(b + (-.018, .115, .031), b + (9, .115, .031), [(0, 0), (.001, .012), (.018, .014), (.035, .012), (.036, 0)], 14)
            else:
                interrupteurs(E, p + (0, .004, 0), V(-1, 0, 0), V(0, 0, 1), max(3, int(lc / .034) - 1), 3, .032)
    for p in S:
        x, y_, z_ = p
        E.p('interieur', 'jante', 1).boite((x, (sol + y_ - .13) / 2, z_ + .02), (.34, max(.04, y_ - .13 - sol), .34), .02)
        for k in range(3):
            E.m('bache', 1).boite((x, y_ - .055, z_ - .10 + .15 * k), (.44, .085, .145), .03)
        for k in range(4):
            E.boite((x, y_ + .07 + .14 * k, z_ - .20 - .018 * k), (.42, .135, .08), .03)
        E.m('jante', 1).boite((x, y_ + .27, z_ - .27), (.45, .66, .02), .008, tourne=hb.rx(-.13))
        E.m('skai', 1).boite((x, y_ + .70, z_ - .285), (.25, .15, .07), .025)
        E.m('acier', 0).tube([(x + sg * .08, y_ + d, z_ - .285) for sg, d in ((1, .55), (1, .70))], .007, 8)
        E.tube([(x - .08, y_ + .55, z_ - .285), (x - .08, y_ + .70, z_ - .285)], .007, 8)
        for sg in (1, -1):                                            # accoudoirs, sangles
            E.m('skai', 0).boite((x + sg * .245, y_ + .17, z_ - .02), (.05, .04, .30), .015)
            E.m('acier', 0).tube([(x + sg * .235, y_ + .15, z_ - .10), (x + sg * .225, y_ - .02, z_ - .17)], .009, 8)
            E.m('mousse', 0).nappe(np.array([[V(x + sg * a - .02, b, c), V(x + sg * a + .02, b, c)] for a, b, c in ((.07, y_ + .60, z_ - .225), (.08, y_ + .40, z_ - .195), (.075, y_ + .15, z_ - .155), (.03, y_ + .01, z_ + .0))]), ref=(x, y_ + .3, z_ - 1), fin=False)
        if voilure:                                                   # colonne et volant en cornes
            c = V(x, y_ + .20, z_ + .50)
            E.m('acier', 1).tube([(x, sol, z_ + .60), (x, y_ + .10, z_ + .61), c + (0, 0, .06), c], .020, 12)
            E.m('ebonite', 1).tube([c + (a, b, 0) for a, b in ((-.17, .13), (-.175, .05), (-.15, -.01), (-.06, -.02), (.06, -.02), (.15, -.01), (.175, .05), (.17, .13))], .013, 12)
            E.boite(c + (0, -.015, 0), (.10, .06, .045), .015)
        else:                                                         # cyclique entre les genoux, collectif à gauche du siège
            manche(E, (x, y_, z_ + .36), sol, max(.42, y_ + .20 - sol))
            b = V(x + .285, sol + .10, z_ - .18)
            t = V(x + .285, y_ + .10, z_ + .22)
            E.m('acier', 1).tube([b, t], .013, 10)
            E.m('ebonite', 1).tube([t - (t - b) * .28, t], .019, 14)
            E.m('plastique', 0).boite(t + (0, .012, .02), (.05, .05, .07), .012)
        palonnier(E, x, sol, min(z_ + .86, zp + .10))
    if plafond:
        a, b, lw, e = f(z + .10)
        yt = b - .16
        E.p('interieur', 'plastique', 1).boite((0, yt, z + .16), (.36, .05, .46), .012)
        interrupteurs(E, V(0, yt - .026, z + .18), V(1, 0, 0), V(0, 0, 1), 8, 9, .040, ((0, 0), (7, 0)))


def habiller(E, z0, z1, sol, mat='garniture', marge=.045, fond=(True, True), ouvert=False):
    """Garnissage de cabine : nappe à `marge` sous la peau, plancher larmé, cloisons aux deux bouts. À appeler avant de percer les vitres."""
    f = E.formes[0]
    Z = np.linspace(z0, z1, max(8, int(abs(z1 - z0) / .30)))
    G = []
    for zz in Z:
        a, b, w, e = f(zz)
        h, c = (b - a) / 2 - marge, (a + b) / 2
        w = w - marge
        s0 = max(-.97, min(.6, (sol - c) / max(h, 1e-3)))
        t0 = math.asin(math.copysign(abs(s0) ** (e / 2), s0))
        G.append([(w * math.copysign(abs(math.cos(t)) ** (2 / e), math.cos(t)), c + h * math.copysign(abs(math.sin(t)) ** (2 / e), math.sin(t)), zz) for t in np.linspace(t0, math.pi - t0, 40)])
    G = np.array(G)
    m = (G[:, :, 1].mean(), (z0 + z1) / 2)
    E.p('interieur', mat, 2).nappe(G, ref=(0, m[0], m[1]), fin=False)
    E.p('interieur', 'chassis', 1).nappe(np.stack([G[:, 0], G[:, -1]], 1), ref=(0, sol - 9, m[1]), fin=False)
    for i, k in ((0, fond[0]), (-1, fond[1])):
        if k:
            E.p('interieur', mat, 1).poser(G[i], [tuple(range(len(G[i])))], ref=(0, m[0], 2 * G[i][0][2] - m[1]))
    return G
