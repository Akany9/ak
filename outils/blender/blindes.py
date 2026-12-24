# Coques blindées, plaque par plaque : sommets nommés, tôles planes soudées bord à bord, arêtes arrondies. Proportions et découpe des volumes relevées à l'œil sur des photos et sur les images publiques
# de modèles Sketchfab (docs/ASSETS_SOURCES.md) ; aucun maillage copié. d : distance derrière le nez ; X : demi-caisse gauche, l'autre moitié est son miroir.
import math

import bmesh
import equipement as q
import numpy as np
from tole import V, rect2


def toles(E, P, F, zav=0.0, b=.012, seg=2, piece='caisse', mat='peinture', niv=2):
    """P : {nom: (x, y, d)} ; F : ["a b c d", …], une prime pour le côté droit ; les plaques d'un seul côté sont doublées en miroir."""
    m = bmesh.new()
    S, vues = {}, set()

    def som(n):
        if n not in S:
            x, y, d = P[n.rstrip("'")]
            if abs(x) < 1e-6:
                n = n.rstrip("'")
                if n in S:
                    return S[n]
            S[n] = m.verts.new((-x if n.endswith("'") else x, y, zav - d))
        return S[n]
    for f in F:
        a = f.split()
        cotes_ = [a]
        if not any(n.endswith("'") for n in a) and any(abs(P[n][0]) > 1e-6 for n in a):
            cotes_.append([n + "'" for n in a][::-1])
        for c in cotes_:
            v = []
            for n in c:
                s = som(n)
                if s not in v:
                    v.append(s)
            k = frozenset(id(s) for s in v)
            if len(v) > 2 and k not in vues:
                vues.add(k)
                m.faces.new(v)
    bmesh.ops.triangulate(m, faces=[f for f in m.faces if len(f.verts) > 4 or f.calc_area() > 0 and max(abs((v.co - f.calc_center_median()).dot(f.normal)) for v in f.verts) > .004])
    bmesh.ops.recalc_face_normals(m, faces=m.faces)
    if m.calc_volume(signed=True) < 0:
        bmesh.ops.reverse_faces(m, faces=m.faces)
    if b:
        A = [e for e in m.edges if len(e.link_faces) == 2 and e.calc_face_angle(0) > math.radians(7)]
        bmesh.ops.bevel(m, geom=A, offset=b, segments=seg, profile=.5, affect='EDGES', clamp_overlap=True)
    m.verts.index_update()
    E.p(piece, mat, niv).poser([tuple(v.co) for v in m.verts], [tuple(v.index for v in f.verts) for f in m.faces])
    m.free()


def flanc_bas(E, B, ys, rentre, zs, R, zav, jeu=.10, pente=.38, mat='peinture'):
    """Bas de caisse sous la ceinture B = [(x, y, d)], échancré en trapèze autour des roues ; ys : bas du bavolet, rentre : retrait en bas."""
    B = np.array(B, float)
    D = zav - np.array(zs)
    h, l = 2 * R + jeu, R + jeu
    bas = lambda d: max([ys] + [min(h, ys + (l + pente * (h - R) - abs(d - w)) / pente * 1.0) for w in D if abs(d - w) < l + pente * (h - R)])
    K = set(B[:, 2])
    for w in D:
        for s in (-1, 1):
            e = l + pente * (h - R)
            K |= {w + s * e, w + s * (e - pente * (h - ys))}
    K = sorted(k for k in K if B[0, 2] <= k <= B[-1, 2])
    G = []
    for d in K:
        x, y = np.interp(d, B[:, 2], B[:, 0]), np.interp(d, B[:, 2], B[:, 1])
        yb = min(bas(d), y - .02)
        G.append([(x, y, zav - d), (x - rentre * (y - yb) / max(.01, y - ys), yb, zav - d)])
    for a, b in zip(G, G[1:]):
        E.p('caisse', mat, 2).nappe([a, b], ref=(0, a[0][1], (a[0][2] + b[0][2]) / 2), sym=True, fin=False)
        E.m('chassis', 1).nappe([[(x - .02, y, z) for x, y, z in a], [(x - .02, y, z) for x, y, z in b]], ref=(9, a[0][1], (a[0][2] + b[0][2]) / 2), sym=True, fin=False)
        E.m('chassis', 1).tube([a[1], b[1]], .012, 5, sym=True)       # rive ourlée


def baquet(E, xi, xs, y0, y1, d0, d1, zav, plafond):
    """Coque basse entre les roues et plafond des passages de roue."""
    toles(E, {'a': (xi, y1, d0), 'b': (xi, y1, d1), 'c': (xi, y0, d1), 'd': (xi, y0, d0)}, ["a b b' a'", "a b c d", "d c c' d'", "a d d' a'", "b c c' b'"], zav, .02, 2, mat='chassis')
    E.p('caisse', 'chassis', 1).nappe([[(xi - .02, plafond, zav - d0), (xi - .02, plafond, zav - d1)], [(xs, plafond, zav - d0), (xs, plafond, zav - d1)]], ref=(xi, 9, 0), sym=True, fin=False)


def plan(a, b, c):
    """Repère (u, v, n) d'une tôle : a → b écriture, c au-dessus."""
    a, b, c = V(*a), V(*b), V(*c)
    u = (b - a) / np.linalg.norm(b - a)
    v = c - a - u * np.dot(c - a, u)
    v /= np.linalg.norm(v)
    return u, v, np.cross(u, v)


def carreau(E, o, u, v, a, b, piece='v_pb', bord=.045, trou=True, essuie=False, volet=False):
    """Vitre blindée : trou dans la plaque, cadre boulonné en saillie, verre épais verdâtre, balai et volet d'acier relevé."""
    o, u, v = V(*o), V(*u), V(*v)
    n = np.cross(u, v)
    M = np.stack([u, v, n], 1)
    if trou:
        E.percer([rect2(-a, a, -b, b, .03)], o, u, v, prof=.05, ep=(-.10, .10), fond=False)
    E.p('caisse', 'peinture', 1)
    for s in (1, -1):
        E.boite(o + v * s * (b + bord * .4) + n * .012, (2 * a + 2 * bord, bord, .034), .007, tourne=M)
        E.boite(o + u * s * (a + bord * .4) + n * .012, (bord, 2 * b, .034), .007, tourne=M)
    for s in (1, -1):
        for t in np.linspace(-1, 1, max(3, int(a / .07))):
            E.m('acier', 0).tour(o + v * s * (b + bord * .4) + u * t * a + n * .028, o + v * s * (b + bord * .4) + u * t * a + n, [(0, .008), (.005, .007), (.006, 0)], 6)
    if piece not in E.pivots:
        E.pivot(piece, o)
    E.p(piece, 'verre', 2).rect(o + n * .004, u * a, v * b)
    if essuie:
        E.p('caisse', 'chassis', 0).tube([o - v * (b + .03) + u * a * .2 + n * .04, o + u * a * .35 + n * .035], .006, 5)
        E.boite(o + u * a * .35 + n * .022, (.012, b * 1.5, .012), .002, tourne=M)
    if volet:
        w = v * .25 + n
        w /= np.linalg.norm(w)
        E.p('caisse', 'peinture', 1).boite(o + v * (b + .06) + w * b * .9 + n * .02, (2 * a + .06, .014, 1.8 * b), .005, tourne=np.stack([u, np.cross(w, u), w], 1))


def capot_plat(E, o, u, v, a, b, ep=.018, piece='caisse', charnieres=2, poignee=True):
    """Trappe boulonnée posée sur une plaque : couvercle, charnières au bord haut, poignée."""
    o, u, v = V(*o), V(*u), V(*v)
    n = np.cross(u, v)
    M = np.stack([u, v, n], 1)
    E.p(piece, 'peinture', 1).boite(o + n * ep * .5, (2 * a, 2 * b, ep), .006, tourne=M)
    for k in range(charnieres):
        t = (-.6 + 1.2 * k / max(1, charnieres - 1)) * a
        E.m('peinture', 0).cyl(o + v * (b + .005) + u * (t - .045) + n * ep, o + v * (b + .005) + u * (t + .045) + n * ep, .014, n=8)
    if poignee:
        e = o - v * b * .62 + n * ep
        E.m('acier', 0).tube([e - u * .06, e - u * .055 + n * .03, e + u * .055 + n * .03, e + u * .06], .007, 6)


def optique(E, p, r=.085, garde=True, n=(0, 0, 1), piece='caisse'):
    """Phare cylindrique sur platine, sous arceaux de protection."""
    p, n = V(*p), V(*n) / np.linalg.norm(n)
    E.p(piece, 'peinture', 1).tour(p - n * .13, p + n, [(0, r * .35), (.02, r * .8), (.07, r), (.13, r), (.145, r * .92)], 16)
    E.m('phare', 1).tour(p + n * .008, p + n, [(0, r * .90), (.02, r * .55), (.024, 0)], 14)
    E.m('peinture', 0).cyl(p - n * .06, p - n * .06 - (0, r + .05, 0), .018, n=8)
    if garde:
        k = r + .035
        for dx in (-k * .75, 0, k * .75):
            E.m('peinture', 0).tube([p + (dx, -k - .02, -.10), p + (dx, -k, .10), p + (dx, k * .2, .13), p + (dx, k, .06), p + (dx, k, -.12)], .008, 6)
        E.tube([p + (-k, 0, -.10), p + (-k, 0, .115), p + (k, 0, .115), p + (k, 0, -.10)], .008, 6)


def antenne(E, p, h=2.0, piece='caisse', penche=.10):
    p = V(*p)
    E.p(piece, 'chassis', 0).tour(p, p + (0, 1, 0), [(0, .035), (.02, .035), (.03, .022), (.11, .018), (.16, .008)], 10)
    E.tube([p + (0, .14, 0), p + (0, h * .5, -penche * .2 * h), p + (0, h, -penche * h)], [.006, .004, .002], 5)


def fumigenes(E, p, sg, n=2, piece='tourelle', r=.04):
    p = V(*p)
    for k in range(n):
        o = p + (sg * .02 * k, .0, -.105 * k)
        d = V(sg * .45, .42, .79)
        E.p(piece, 'peinture', 0).tour(o - d * .08, o + d, [(0, 0), (0, r * .8), (.03, r), (.22, r), (.22, r * .84), (.10, r * .8), (.10, 0)], 12)
        E.boite(o - d * .03 - (sg * .05, .03, 0), (.10, .05, .05), .008)


def crochet(E, p, s=.05):
    p = V(*p)
    E.p('caisse', 'acier', 0).boite(p, (.10, .11, .03), .006)
    E.tube([p + (0, s, .01), p + (0, s, .07), p + (0, 0, .10), p + (0, -s, .07), p + (0, -s * .9, .04)], .014, 7)


def coffre_tole(E, c, d, nerv=3, piece='caisse', sym=False, tourne=None):
    """Coffre extérieur embouti : couvercle débordant, nervures, grenouillères."""
    c, d = V(*c), V(*d)
    for sg in ((1, -1) if sym else (1,)):
        o = c * (sg, 1, 1)
        s = 1 if o[0] > 0 else -1
        E.p(piece, 'peinture', 1).boite(o, d, .012)
        E.boite(o + (0, d[1] / 2, 0), (d[0] + .02, .03, d[2] + .02), .006)
        for k in range(nerv):
            E.m('peinture', 0).boite(o + (s * d[0] / 2, -d[1] * .34 + d[1] * .58 * k / max(1, nerv - 1), 0), (.016, .03, d[2] * .84), .006)
        for t in (-.28, .28):
            E.m('acier', 0).boite(o + (s * (d[0] / 2 + .012), d[1] * .40, t * d[2]), (.016, .08, .035), .003)


def base(c):
    L, l, h = c['dim']
    m = sum(c['essieux']) / len(c['essieux'])
    return L, l / 2, h, c['rayon'], m + c['avant'], [m - e for e in c['essieux']]


# --- Ratel : nez en coin, glacis long, cabine vitrée à trois faces, flancs en losange ---
def ratel(E, c):
    L, X, h, R, zav, zs = base(c)
    P = dict(n=(1.06, 1.38, 0), m=(.96, .86, .34), f=(.60, .64, .80), c=(X, 1.42, 1.30), w0=(.66, 1.66, 1.42), w1=(.56, 2.12, 1.86), s=(1.10, 1.62, 1.66), t=(.90, 2.16, 2.22), e=(X, 1.42, 6.72), r=(.94, 2.16, 6.72), g=(1.14, 1.42, 7.17), k=(.88, 2.08, 7.17), j=(1.02, .88, 6.95), f2=(.60, .64, 6.80), cb=(.99, 1.22, .60), jb=(1.02, 1.36, 6.85))
    toles(E, P, ["n n' m' m", "m m' f' f", "n w0 w0' n'", "n c s w0", "w0 s t w1", "w0 w1 w1' w0'", "w1 t t' w1'", "s c e r t", "t r r' t'", "e g k r", "r k k' r'", "g g' k' k", "g j j' g'", "f f' f2' f2", "j f2 f2' j'", "n m cb c", "m f f2 j jb cb", "c cb jb e", "e jb j g"], zav, .012)
    flanc_bas(E, [(X, 1.42, 1.30), (X, 1.42, 6.72)], .84, .10, zs, R, zav, .10, .45)
    baquet(E, .60, X - .03, .58, 1.30, .85, 6.75, zav, 1.36)
    pt3 = lambda n, sg=1: V(P[n][0] * sg, P[n][1], zav - P[n][2])
    # pare-brise en deux glaces, vitres latérales de cabine
    u, v, n = plan(pt3('w0', -1), pt3('w0'), pt3('w1', -1))
    mil = (pt3('w0') + pt3('w0', -1) + pt3('w1') + pt3('w1', -1)) / 4
    if n[2] < 0:
        u, n = -u, -n
    for s in (1, -1):
        carreau(E, mil + u * s * .295 + n * .004, u, v, .235, .205, essuie=True)
        A, B, C_, D = pt3('s', s), pt3('w0', s), pt3('t', s), pt3('w1', s)
        us, vs, ns = plan(B, A, D) if s > 0 else plan(A, B, C_)
        mi = (A + B + C_ + D) / 4
        carreau(E, mi + ns * .012, us, vs, .165, .165, 'v_g' if s > 0 else 'v_d')
    # glacis : trappe de treuil, renfort de bord, poignées ; face avant : phares encastrés, crochets, plaque de remorquage
    u, v, n = plan(pt3('n', -1), pt3('n'), pt3('w0', -1))
    if n[1] < 0:
        u, n = -u, -n
    g = (pt3('n') + pt3('n', -1) + pt3('w0') + pt3('w0', -1)) / 4
    capot_plat(E, g + v * .10, u, v, .46, .34)
    for s in (1, -1):
        capot_plat(E, g + u * s * .70 - v * .12 + n * .004, u, v, .14, .26, charnieres=2, poignee=False)
        E.p('caisse', 'peinture', 0).tube([(s * 1.03, 1.40, zav - .10), (s * 1.03, 1.52, zav - .12), (s * 1.12, 1.56, zav - .42), (s * 1.12, 1.44, zav - .44)], .012, 6)
        optique(E, (s * .86, 1.17, zav - .06), .085, True, (0, 0, 1))
        E.p('caisse', 'feu_orange', 0).tour((s * 1.0, 1.20, zav - .10), (s * 1.0, 1.20, zav + 9), [(0, .035), (.03, .032), (.04, 0)], 10)
        crochet(E, (s * .42, 1.0, zav - .22))
        # rétroviseur sur long bras
        E.p('caisse', 'acier', 0).tube([(s * 1.08, 1.56, zav - .95), (s * 1.24, 1.62, zav - .80), (s * 1.26, 1.98, zav - .80)], .012, 6)
        E.m('chassis', 0).boite((s * 1.27, 1.86, zav - .79), (.17, .28, .03), .01)
        E.m('chrome', 0).rect((s * 1.27, 1.86, zav - .807), (-.07, 0, 0), (0, .12, 0))
        # hublots de tir de l'équipage, sous visière
        a, b = pt3('c', s), pt3('e', s)
        us, vs, ns = plan(b, a, pt3('r', s)) if s > 0 else plan(a, b, pt3('t', s))
        for k in range(3):
            d = 3.28 + .78 * k
            t = .62
            o = V(s * (X + (.94 - X) * t), 1.42 + .74 * t, zav - d)
            carreau(E, o, us, vs, .15, .09, 'v_g' if s > 0 else 'v_d', .035, trou=False)
            E.p('caisse', 'chassis', 0).tour(o - vs * .20 + ns * .002, o - vs * .20 + ns, [(0, .055), (.03, .04), (.035, 0)], 10)
        for d in (4.95, 5.9):                                          # coffres de toit au bord, marchepied, poignées
            E.p('caisse', 'peinture', 0).tube([(s * 1.06, 1.94, zav - d), (s * 1.12, 1.98, zav - d), (s * 1.12, 1.98, zav - d - .40), (s * 1.06, 1.94, zav - d - .40)], .011, 6)
        E.p('caisse', 'peinture', 1).boite((s * 1.12, .62, zav - 2.62), (.26, .03, .70), .006)
        for z in (2.35, 2.90):
            E.m('acier', 0).tube([(s * 1.02, .90, zav - z), (s * 1.20, .62, zav - z)], .012, 6)
        capot_plat(E, (s * .50, 2.165, zav - 5.4), (1, 0, 0), (0, 0, -1), .40, .82, .035)
        q.periscope(E, (s * .50, 2.24, zav - 4.45))
    q.roue_secours(E, (0, 2.20, zav - 6.35), (0, 1, 0))
    E.m('peinture', 0).boite((0, 2.19, zav - 6.35), (.5, .06, .5), .01)
    E.p('caisse', 'echappement', 1).tube([(-1.08, 1.95, zav - 6.6), (-1.16, 2.26, zav - 6.75), (-1.16, 2.30, zav - 7.15)], .055, 9)
    E.p('caisse', 'peinture', 1).boite((0, 1.70, zav - 7.18), (1.30, .55, .04), .01)
    E.percer([rect2(-.58, .58, -.235 + .08 * k, -.190 + .08 * k, .006) for k in range(6)], (0, 1.70, zav - 7.20), (-1, 0, 0), (0, 1, 0), prof=.02, ep=(-.03, .03), recul=.022)
    zt, y = zav - 2.95, 2.16
    q90 = c['id'] == 'ratel_90'
    k = 1.10 if q90 else 1.0
    T = dict(a=(.40 * k, y + .04, -.92 * k), b=(.44 * k, y + .24, -.90 * k), c=(.34 * k, y + .50, -.70 * k), d=(.74 * k, y + .04, -.34), e=(.82 * k, y + .24, -.30), f=(.58 * k, y + .58, -.22), g=(.74 * k, y + .04, .50), h=(.82 * k, y + .24, .52), i=(.60 * k, y + .62, .42), j=(.40 * k, y + .06, .98 * k), l=(.46 * k, y + .26, 1.04 * k), m=(.38 * k, y + .58, .88 * k))
    toles(E, {k: (a, b, -d) for k, (a, b, d) in T.items()}, ["a a' b' b", "b b' c' c", "a b e d", "b c f e", "d e h g", "e f i h", "g h l j", "h i m l", "j l l' j'", "l m m' l'", "c c' f' f", "f f' i' i", "i i' m' m", "a d d' a'", "d g g' d'", "g j j' g'"], zt, .018, 3, 'tourelle')
    q.couronne(E, y + .02, zt, .66)
    E.pivot('tourelle', (0, y, zt), (0, 1, 0))
    for s, r in ((.28, .25), (-.30, .23)):
        E.p('tourelle', 'peinture', 1).cyl((s, y + .58, zt - .20), (s, y + .66, zt - .20), r + .05, r + .03, 18)
        q.ecoutille(E, (s, y + .655, zt - .20), r, piece='tourelle')
        for a in (-.9, 0, .9):
            q.periscope(E, (s + (r + .06) * math.sin(a), y + .66, zt - .20 + (r + .06) * math.cos(a)), 'tourelle')
    for s in (1, -1):
        fumigenes(E, (s * .84 * k, y + .36, zt - .32), s, 2)
        E.p('tourelle', 'chassis', 0).boite((s * .795 * k, y + .27, zt + .02), (.03, .14, .20), .006)
    coffre_tole(E, (0, y + .30, zt - 1.16 * k), (.80, .34, .26), 2, 'tourelle')
    antenne(E, (.62, y + .52, zt - .62), 1.9, 'tourelle')
    antenne(E, (-.62, y + .52, zt - .62), 1.9, 'tourelle')
    zc = zt + .86 * k
    if q90:
        q.canon(E, (0, y + .28, zc), 2.35, .080, .056, frein='double', masque=(.50, .38, .30, .02))
    else:
        q.canon(E, (0, y + .28, zc), 2.0, .030, .020, frein='multi', manchon=(.0, .35, .048), masque=(.46, .34, .28, .02))
        E.p('canon', 'acier', 1).cyl((-.15, y + .28, zc), (-.15, y + .28, zc + .55), .013, n=8)
    E.pivot('canon', (0, y + .28, zt + .74), (1, 0, 0))
    E.p('mg_', 'chassis', 0).cyl((.28, y + .66, zt + .06), (.28, y + .87, zt - .10), .016, n=8)
    q.mitrailleuse(E, (.28, y + .92, zt - .02), .62, .011, 'tourelle')
    p = (X + .94) / 2
    t = math.atan2(X - .94, .74)
    E.portes_ = [('porte_avg' if s > 0 else 'porte_avd', (s * (p + .012), 1.80, zav - 2.52), (0, 0, -s), (-s * math.sin(t), math.cos(t), 0), .27, .33, dict(ch='d' if s < 0 else 'g', fond=.5)) for s in (1, -1)] + [('capot', (0, 1.70, zav - 7.20), (-1, 0, 0), (0, 1, 0), .655, .28, dict(ch='h', fond=.5, deg=80, prof=(-.10, .10)))]
    E.numero_ = ('C32', 1.205, 1.62, zav - 6.0, .17)


# --- Casspir : capot étroit en museau, cabine vitrée, caisse haute sur coque en V, ailes et coffres suspendus dehors ---
def casspir(E, c):
    L, X, h, R, zav, zs = base(c)
    H, xb = h, 1.12
    P = dict(a=(.50, 1.02, .20), b=(.50, 1.66, .12), c=(.40, 1.74, .16), e=(.50, .92, 1.45), g=(1.00, 1.94, 1.50), g0=(.60, 1.98, 1.44), h=(1.02, 1.60, 1.62), i=(.92, 2.62, 1.76), j=(.62, H - .06, 1.88), k=(xb, 1.62, 2.10), l=(1.10, 2.56, 2.15), m=(.80, H, 2.20), n=(xb, 1.62, 6.82), o=(1.10, 2.56, 6.82), p=(.80, H, 6.80), v0=(.20, .98, 1.75), v1=(.20, .98, 6.62))
    toles(E, P, ["a a' b' b", "b b' c' c", "a b g h", "b c g0 g", "c c' g0' g0", "a h e", "a e e' a'", "g g0 g0' g' i' i", "i i' j' j", "h g i l k", "i j m l", "j j' m' m", "k l o n", "l m p o", "m m' p' p", "n o p p' o' n'", "n n' v1' v1", "k n v1 v0", "h k v0 e", "e v0 v0' e'", "v0 v1 v1' v0'"], zav, .012)
    pt3 = lambda n, sg=1: V(P[n][0] * sg, P[n][1], zav - P[n][2])
    # calandre à lames horizontales dans un cadre
    E.percer([rect2(-.40, .40, -.25 + .062 * k, -.215 + .062 * k, .008) for k in range(9)], (0, 1.34, zav - .16), (1, 0, 0), (0, 1, 0), prof=.025, ep=(-.08, .08), recul=.05)
    for k in range(9):
        E.p('caisse', 'peinture', 0).boite((0, 1.34 - .25 + .062 * k + .045, zav - .145), (.84, .010, .05), .003, tourne=q.rx(-.35))
    for s in (1, -1):
        E.p('caisse', 'peinture', 1).boite((s * .455, 1.34, zav - .14), (.05, .66, .06), .01)
    E.boite((0, 1.68, zav - .12), (.96, .05, .06), .01)
    # pare-brise en deux glaces, portières pleines à vitre, longues vitres de caisse
    u, v, n = plan(pt3('g', -1), pt3('g'), pt3('i', -1))
    if n[2] < 0:
        u, n = -u, -n
    mil = (pt3('g') + pt3('g', -1) + pt3('i') + pt3('i', -1)) / 4
    for s in (1, -1):
        carreau(E, mil + u * s * .43 + n * .004, u, v, .37, .25, essuie=True)
        nv, up = 'v_g' if s > 0 else 'v_d', V(-s * (xb - 1.10) / .94, 1, 0) / math.hypot((xb - 1.10) / .94, 1)
        us = V(0, 0, -s)
        X_ = lambda y: s * (xb + (1.10 - xb) * (y - 1.62) / .94 + .002)
        carreau(E, (X_(2.22), 2.22, zav - 2.55), us, up, .27, .21, nv)
        for k in range(4):
            d = 3.42 + .84 * k
            carreau(E, (X_(2.24), 2.24, zav - d), us, up, .33, .16, nv)
            E.p('caisse', 'chassis', 0).tour((X_(1.92), 1.92, zav - d), (X_(1.92) + s, 1.92, zav - d), [(0, .05), (.03, .036), (.034, 0)], 10)
        capot_plat(E, (X_(1.80), 1.80, zav - 2.55), us, up, .26, .12, poignee=True)
        E.p('caisse', 'peinture', 0).tube([(s * .98, H - .08, zav - 2.5), (s * 1.0, H + .02, zav - 2.55), (s * 1.0, H + .02, zav - 6.5), (s * .98, H - .08, zav - 6.55)], .014, 6)
        # ailes avant suspendues, bavette, feux en caissons sur le bas du capot
        for z, a0, a1 in ((zs[0], .15, math.pi - .35), (zs[1], .20, math.pi - .20)):
            G = [[(s * x, R + (R + .17) * math.sin(a) + dy, z + (R + .20) * math.cos(a)) for a in np.linspace(a0, a1, 15)] for x, dy in ((.62, 0), (X - .03, 0), (X, -.035))]
            E.p('caisse', 'peinture', 2).nappe(G, ref=(s * .9, R, z))
            E.m('chassis', 1).nappe([[(x, y - .012, w) for x, y, w in g] for g in G], ref=(s * .9, 9, z))
            for a in (.7, 1.6, 2.4):
                E.m('chassis', 0).tube([(s * .45, 1.15, z + .3 * math.cos(a)), (s * .85, R + (R + .15) * math.sin(a), z + (R + .18) * math.cos(a))], .018, 6)
        E.p('caisse', 'peinture', 1).boite((s * .70, 1.16, zav - .22), (.30, .26, .24), .02)
        optique(E, (s * .66, 1.17, zav - .08), .09, False)
        E.p('caisse', 'feu_orange', 0).tour((s * .80, 1.20, zav - .10), (s * .80, 1.20, zav + 9), [(0, .03), (.03, .028), (.036, 0)], 10)
        coffre_tole(E, (s * .90, 1.20, zav - 3.35), (.42, .42, .95), 2)
        q.reservoir(E, .88, 1.16, zav - 4.45 + .0, .22, .85, s)
        E.p('caisse', 'acier', 0).tube([(s * 1.06, 1.60, zav - 1.75), (s * 1.24, 1.72, zav - 1.62), (s * 1.24, 2.20, zav - 1.62)], .013, 6)      # rétroviseur
        E.m('chassis', 0).boite((s * 1.25, 2.05, zav - 1.60), (.18, .32, .035), .01)
        E.m('chrome', 0).rect((s * 1.25, 2.05, zav - 1.62), (-.075, 0, 0), (0, .14, 0))
        for k in range(3):                                             # échelons
            E.p('caisse', 'acier', 0).tube([(s * 1.12, .75 + .30 * k, zav - 2.40), (s * 1.19, .73 + .30 * k, zav - 2.40), (s * 1.19, .73 + .30 * k, zav - 2.72), (s * 1.12, .75 + .30 * k, zav - 2.72)], .013, 6)
        E.m('acier', 0).tube([(s * 1.02, 1.62, zav - 2.40), (s * 1.12, .72, zav - 2.40)], .012, 6)
        E.tube([(s * 1.02, 1.62, zav - 2.72), (s * 1.12, .72, zav - 2.72)], .012, 6)
    # pare-chocs en ailes de mouette
    B = [(0, 0), (.62, 0), (1.20, -.22)]
    G = [[(x, y, zav + .10 + dz) for x, dz in ([(-a, b) for a, b in B[:0:-1]] + B)] for y in (.78, 1.0)]
    toles(E, dict(a=(0, .78, -.12), b=(0, 1.0, -.12), c=(.62, .78, -.12), d=(.62, 1.0, -.12), e=(1.20, .82, .12), f=(1.20, .98, .12), g=(1.20, .82, .22), h=(1.20, .98, .22), i=(.62, .78, .02), j=(.62, 1.0, .02), k=(0, .78, .02), l=(0, 1.0, .02)), ["a b d c", "c d f e", "e f h g", "g h j i", "i j l k", "b d j l", "d f h j", "a c i k", "c e g i"], zav, .012, 2, 'pc_av')
    E.pivot('pc_av', (0, .9, zav))
    for s in (1, -1):
        crochet(E, (s * .40, .86, zav + .13))
        E.p('caisse', 'chassis', 1).boite((s * .40, .90, zav - .4), (.10, .18, 1.0), .01)
    E.p('caisse', 'chassis', 2).boite((0, .80, 0), (.62, .16, L - 1.5), .03)      # longerons sous le V
    E.boite((0, 1.0, zav - L + .22), (1.9, .10, .30), .01)
    for s in (1, -1):
        for k in range(2):
            E.p('caisse', 'acier', 0).boite((s * .45, .62 + .22 * k, zav - L + .12), (.34, .02, .16), .004)
        for d in (-.15, .15):                                          # montants des marches, soudés sous la traverse
            E.boite((s * .45 + d, .80, zav - L + .20), (.022, .38, .03), .004)
            for k in range(2):
                E.boite((s * .45 + d, .605 + .22 * k, zav - L + .13), (.022, .03, .15), .003)
    # toit : tourelleau, écoutilles longues, roue de secours et bidons à l'arrière
    zt, y = zav - 2.95, H
    E.p('tourelle', 'peinture', 1).tour((0, y, zt), (0, 9, zt), [(0, .50), (.05, .50), (.06, .44), (.02, .42)], 24)
    for s in (1, -1):
        E.boite((s * .23, y + .32, zt + .40), (.40, .46, .016), .004, tourne=q.ry(s * .22))
    E.pivot('tourelle', (0, y, zt), (0, 1, 0))
    q.mitrailleuse(E, (0, y + .36, zt + .40), .80, .014)
    E.pivot('canon', (0, y + .34, zt + .25), (1, 0, 0))
    for s in (1, -1):
        capot_plat(E, (s * .36, y + .012, zav - 4.72), (1, 0, 0), (0, 0, -1), .33, .78, .03, charnieres=3)
    q.roue_secours(E, (0, y + .03, zav - 6.18), (0, 1, 0))             # DÉDUIT : à plat sur le toit, les battants arrière restent libres
    antenne(E, (.86, y - .04, zav - 2.35), 1.8)
    antenne(E, (-.86, y - .04, zav - 2.35), 1.8)
    for s in (1, -1):
        E.p('caisse', 'peinture', 1).boite((s * .53, 1.90, zav - 6.835), (.96, 1.20, .05), .012)
        carreau(E, (s * .53, 2.24, zav - 6.865), (-1, 0, 0), (0, 1, 0), .30, .17, 'v_arg' if s > 0 else 'v_ard', .04, trou=False)
        E.suit_ = dict(getattr(E, 'suit_', {}), **({'v_arg': 'porte_arg'} if s > 0 else {'v_ard': 'porte_ard'}))
        E.p('caisse', 'acier', 0).tube([(s * .12, 1.75, zav - 6.87), (s * .12, 1.75, zav - 6.93), (s * .12, 2.0, zav - 6.93), (s * .12, 2.0, zav - 6.87)], .012, 6)
    uc, vc, nc = plan(pt3('c', -1), pt3('c'), pt3('g0', -1))
    if nc[1] < 0:
        uc = -uc
    oc = (pt3('c') + pt3('c', -1) + pt3('g0') + pt3('g0', -1)) / 4
    E.portes_ = [('porte_arg' if s > 0 else 'porte_ard', (s * .53, 1.90, zav - 6.86), (-1, 0, 0), (0, 1, 0), .48, .60, dict(ch='g' if s > 0 else 'd', fond=0, prof=(-.09, .10), r=.02)) for s in (1, -1)] + [('capot', oc, uc, vc, .37, .56, dict(ch='h', fond=.35, deg=62, prof=(-.05, .05)))]
    E.numero_ = ('ZT2', xb + .005, 1.74, zav - 6.2, .13)


# --- Eland 90 et AML : museau étroit entre deux ailes rondes, tôle de désensablement percée, coffres nervurés, tourelle à deux places ---
def eland(E, c):
    L, X, h, R, zav, zs = base(c)
    a60, el = c['id'] == 'aml_60', c['id'].startswith('eland')
    D = zav - np.array(zs)
    P = dict(a=(.44, .92, .02), b=(.42, .60, .16), c=(.50, .40, .62), d=(.50, 1.06, .16), e=(.50, 1.30, 1.02), f=(.74, 1.30, 1.36), g=(.74, 1.36, 1.55), h=(.74, 1.36, 2.62), i=(.74, 1.18, L - .10), j=(.74, .74, L - .02), k=(.50, .42, L - .60), l=(.74, .62, 1.36), m=(.50, .62, 1.10), n=(.74, .62, L - .30))
    toles(E, P, ["a a' b' b", "b b' c' c", "a d d' a'", "d e e' d'", "e f g g' f' e'", "g h h' g'", "h i i' h'", "i j j' i'", "a b c m e d", "m e f l", "f l n j i h g", "c c' k' k", "j n k k' n' j'", "c m l n k"], zav, .012)
    for s in (1, -1):
        # aile avant ronde évasée, posée en porte-à-faux
        z = zs[0]
        A = np.linspace(-.10, math.pi * .86, 19)
        r = R + .10
        G = [[(s * x, R + (r + e) * math.sin(a) * (1.0 if a < 1.7 else 1.0), z + (r + e) * math.cos(a)) for a in A] for x, e in ((.50, .0), (.72, .035), (X - .06, .03), (X, .0), (X, -.045))]
        E.p('caisse', 'peinture', 2).nappe(G, ref=(s * .7, R, z))
        E.m('chassis', 1).nappe([[(x, y - .012 * math.sin(a), w - .012 * math.cos(a)) for (x, y, w), a in zip(g, A)] for g in G[:4]], ref=(s * .7, R + 9, z + 2))
        for w in (.34, .55):                                           # nervures de l'aile
            E.p('caisse', 'peinture', 0).tube([(s * (X - w * .6 + .02), R + (r + .034) * math.sin(a), z + (r + .034) * math.cos(a)) for a in A[2:16]], .010, 6)
        # aile arrière en caisson, dessus incliné
        d = D[1]
        Q = dict(a=(.72, 1.22, d - R - .12), b=(X, 1.16, d - R - .10), c=(X, 1.22, d - .20), e=(.72, 1.30, d - .20), f=(X, 1.10, d + R * .90), g=(.72, 1.18, d + R * .90), h=(X, .86, d + R + .14), i=(.72, .86, d + R + .14), j=(X, 1.09, d - .28), k=(X, 1.08, d + .30), l=(X, .72, d - R - .10), m=(.72, .72, d - R - .12), n=(X, .84, d + R + .10))
        toles(E, {k: (v[0], v[1], v[2]) for k, v in Q.items()}, ["a b c e", "e c f g", "g f h i", "b l j c", "c j k f", "f k n h", "a b l m"], zav, .010) if s > 0 else None
        # tôle de désensablement percée, phare sur l'aile, crochet, rétroviseur
        optique(E, (s * .62, 1.12, zav - .34), .075, True)
        crochet(E, (s * .26, .72, zav - .06))
        E.p('caisse', 'feu_orange', 0).tour((s * .80, 1.18, zav - .30), (s * .80, 1.18, zav + 9), [(0, .032), (.03, .03), (.04, 0)], 10)
        E.p('caisse', 'acier', 0).tube([(s * .62, 1.06, zav - .55), (s * .92, 1.30, zav - .50), (s * .92, 1.44, zav - .50)], .009, 6)
        E.m('chassis', 0).tour((s * .92, 1.50, zav - .49), (s * .92, 1.50, zav + 9), [(-.02, .02), (0, .075), (.012, .078), (.016, .07)], 14)
        E.m('chrome', 0).tour((s * .92, 1.50, zav - .495), (s * .92, 1.50, zav - 9), [(0, .068), (.001, 0)], 14)
    u, v, n = V(1, 0, 0), V(0, .62, -.785), V(0, .785, .62)
    o = V(0, 1.02, zav - .03)
    E.p('caisse', 'peinture2' if False else 'peinture', 1).boite(o + n * .02, (1.62, .30, .014), .004, tourne=np.stack([u, v, n], 1))
    E.percer([[(x + .028 * math.cos(t), y + .028 * math.sin(t)) for t in np.linspace(0, 2 * math.pi, 9)[:-1]] for x in np.linspace(-.72, .72, 13) for y in (-.09, 0, .09)], o + n * .028, u, v, prof=.012, ep=(-.012, .012), recul=.014)
    for y in (-.145, .145):
        E.p('caisse', 'peinture', 0).boite(o + n * .034 + v * y, (1.62, .016, .03), .004, tourne=np.stack([u, v, n], 1))
    # poste du pilote : volet et trois épiscopes au pied de la tourelle, porte-outils
    capot_plat(E, (0, 1.265, zav - .84), (1, 0, 0), (0, .27, -.963), .25, .17, .03)
    for s in (0, .20, -.20):
        q.periscope(E, (s, 1.36, zav - 1.03 - abs(s) * .3))
    # flancs : porte entre les roues, coffre nervuré, roue de secours à gauche (AML) ou deux coffres (Eland)
    m0, m1 = D[0] + R + .16, D[1] - R - .16
    dm = (m0 + m1) / 2
    for s in (1, -1):
        E.p('caisse', 'chassis', 1).boite((s * .80, .56, zav - dm), (.34, .03, m1 - m0 + .1), .006)
    coffre_tole(E, (-.87, .90, zav - (m0 + .50 + m1) / 2), (.24, .58, m1 - m0 - .56), 5)          # derrière la porte de droite, hors de son débattement
    if el:
        coffre_tole(E, (.87, .84, zav - m1 + .17), (.24, .54, .30), 5)
    else:
        q.roue_secours(E, (.745, 1.0, zav - m1 + .10), (1, 0, 0))
    E.percer([rect2(-.42, .42, -.018 + .085 * k, .018 + .085 * k, .006) for k in range(6)], (0, 1.32, zav - 2.86), (1, 0, 0), (0, -.16, -1), prof=.025, ep=(-.10, .12), recul=.05)
    for s in (1, -1):
        E.p('caisse', 'echappement', 1).tube([(s * .66, 1.26, zav - 2.95), (s * .70, 1.36, zav - 3.05), (s * .70, 1.30, zav - 3.55), (s * .72, 1.20, zav - 3.85)], [.025, .055, .055, .022], 9)
    zt, y = zav - 1.98, 1.38
    if a60:                                                            # HE 60-7 : tourelle basse et ouverte, volets rabattus
        T = dict(a=(.34, y, -.72), b=(.40, y + .16, -.72), c=(.36, y + .36, -.60), d=(.62, y, -.30), e=(.68, y + .16, -.28), f=(.56, y + .42, -.22), g=(.62, y, .42), h=(.68, y + .16, .44), i=(.56, y + .42, .36), j=(.36, y, .80), l=(.42, y + .16, .84), m=(.36, y + .36, .72))
    else:
        T = dict(a=(.30, y, -.78), b=(.36, y + .18, -.86), c=(.28, y + .44, -.62), d=(.62, y, -.36), e=(.72, y + .20, -.34), f=(.52, y + .54, -.24), g=(.62, y, .44), h=(.72, y + .20, .52), i=(.54, y + .56, .40), j=(.40, y + .02, .82), l=(.50, y + .22, 1.02), m=(.42, y + .52, .90))
    toles(E, {k: (a, b, -d) for k, (a, b, d) in T.items()}, ["a a' b' b", "b b' c' c", "a b e d", "b c f e", "d e h g", "e f i h", "g h l j", "h i m l", "j l l' j'", "l m m' l'", "c c' f' f", "f f' i' i", "i i' m' m", "a d d' a'", "d g g' d'", "g j j' g'"], zt, .016, 3, 'tourelle')
    q.couronne(E, y + .01, zt, .56)
    E.pivot('tourelle', (0, y, zt), (0, 1, 0))
    yt = y + (.42 if a60 else .555)
    for s, r in ((.26, .22), (-.27, .20)):
        E.p('tourelle', 'peinture', 1).cyl((s, yt - .04, zt - .14), (s, yt + .035, zt - .14), r * 1.15 + .035, r * 1.15 + .022, 18)
        q.ecoutille(E, (s, yt + .03, zt - .14), r, piece='tourelle')
        for a in (-.9, 0, .9):
            q.periscope(E, (s + (r * 1.15 + .075) * math.sin(a), yt + .02, zt - .14 + (r * 1.15 + .085) * math.cos(a)), 'tourelle')
    if a60:
        q.canon(E, (.10, y + .22, zt + .66), .70, .066, .055, masque=(.46, .30, .26, .16))
        q.mitrailleuse(E, (-.14, y + .22, zt + .74), .66, .012, bande=False, poignees=False, boite=0)
        E.p('canon', 'acier', 1).cyl((-.22, y + .22, zt + .70), (-.22, y + .22, zt + 1.36), .012, n=8)
    else:
        q.canon(E, (0, y + .26, zt + .78), 2.2, .078, .056, frein='double', masque=(.44, .32, .30, .24))
        E.p('canon', 'acier', 1).cyl((-.17, y + .24, zt + .80), (-.17, y + .24, zt + 1.25), .013, n=8)
    E.pivot('canon', (0, y + .25, zt + .66), (1, 0, 0))
    for s in (1, -1):
        fumigenes(E, (s * .66, y + .30, zt - .42), s, 2)
        E.p('tourelle', 'peinture', 0).tube([(s * .66, y + .32, zt + .28), (s * .72, y + .34, zt + .26), (s * .72, y + .34, zt - .10), (s * .66, y + .32, zt - .12)], .010, 6)
    coffre_tole(E, (0, y + .26, zt + (.96 if a60 else 1.10) * -1), (.62, .28, .20), 2, 'tourelle')
    optique(E, (-.50, yt + .06, zt + .22), .07, False, piece='tourelle')
    antenne(E, (-.42, yt - .05, zt - .52), 1.7, 'tourelle')
    if el:
        antenne(E, (.42, yt - .05, zt - .52), 1.7, 'tourelle')
        E.p('mg_', 'chassis', 0).cyl((0, yt - .02, zt + .44), (0, yt + .15, zt + .42), .016, n=8)      # affût en avant des écoutilles
        q.mitrailleuse(E, (0, yt + .20, zt + .44), .62, .011, 'tourelle')
    E.portes_ = [('porte_avg', (.742, .96, zav - m0 - .26), (0, 0, -1), (0, 1, 0), .22, .30, dict(ch='g', fond=.4, prof=(-.05, .05), de=('caisse',)))] + [('porte_avd', (-.742, .96, zav - m0 - .02 - .22), (0, 0, 1), (0, 1, 0), .20, .30, dict(ch='d', fond=.4, prof=(-.05, .05)))]
    E.numero_ = ('11B' if el else '7', .685, y + .385, zt + .10, .13, 'tourelle')


# --- BTR-60PB : proue de bateau, flancs en losange, huit roues, tourelle tronconique ---
def btr60(E, c):
    L, X, h, R, zav, zs = base(c)
    P = dict(n=(.98, 1.34, 0), m=(.70, .74, .62), f=(.62, .56, 1.05), s=(X - .02, 1.30, 1.18), w0=(.96, 1.58, 1.16), w1=(.84, 1.94, 1.72), e=(X - .02, 1.30, 6.10), r=(.92, 1.98, 5.70), x=(1.14, 1.28, L - .02), y=(.76, 1.58, L - .12), q=(.98, .92, L - .25), f2=(.62, .58, L - .80), cb=(.92, 1.20, 1.10), jb=(.92, 1.20, L - .9))
    toles(E, P, ["n n' m' m", "m m' f' f", "n w0 w0' n'", "n s w0", "w0 w1 w1' w0'", "w0 s w1", "s e r w1", "w1 r r' w1'", "r e x y", "r y y' r'", "x y y' x'", "x q q' x'", "q f2 f2' q'", "f f2 f2' f'", "n m cb s", "m f f2 q jb cb", "s cb jb e", "e jb q x"], zav, .012)
    flanc_bas(E, [(X - .02, 1.30, 1.18), (X - .02, 1.30, 6.10)], .92, .08, zs, R, zav, .06, .35)
    baquet(E, .62, X - .05, .50, 1.18, 1.0, L - .8, zav, 1.25)
    pt3 = lambda n, sg=1: V(P[n][0] * sg, P[n][1], zav - P[n][2])
    u, v, n = plan(pt3('w0', -1), pt3('w0'), pt3('w1', -1))
    if n[2] < 0:
        u, n = -u, -n
    mil = (pt3('w0') + pt3('w0', -1) + pt3('w1') + pt3('w1', -1)) / 4
    for s in (1, -1):
        carreau(E, mil + u * s * .45 + n * .004, u, v, .24, .135, bord=.04, trou=True, volet=True)
        us = V(0, 0, -s)
        A = pt3('s', s), pt3('w1', s), pt3('r', s), pt3('e', s)
        vs = (A[2] + A[1] - A[0] - A[3]) * (1, 1, 0)
        vs /= np.linalg.norm(vs)
        ns = np.cross(us, vs)
        b0 = V(s * (X - .02), 1.30, 0)
        for d, k in ((2.45, 0), (3.05, 0), (4.95, 1)):                 # hublots de tir en goutte
            o = b0 + vs * .46 + V(0, 0, zav - d)
            E.p('caisse', 'peinture', 1).tour(o, o + ns, [(0, .13), (.018, .125), (.022, .10), (.030, .06), (.034, 0)], 18)
            E.m('peinture', 0).cyl(o + vs * .13 + ns * .016 - us * .05, o + vs * .13 + ns * .016 + us * .05, .013, n=8)
        for d0, d1 in ((1.95, 2.85), (3.05, 3.95), (4.5, 5.3)):
            o = b0 + vs * .16 + ns * .002
            E.p('caisse', 'peinture', 0).tube([o + V(0, 0, zav - d0), o + ns * .055 + V(0, 0, zav - d0 - .03), o + ns * .055 + V(0, 0, zav - d1 + .03), o + V(0, 0, zav - d1)], .012, 6)
        # bourrelet de ceinture, phares et projecteurs sur potence, pare-brise d'eau, silencieux couchés
        E.p('caisse', 'peinture', 1).boite((s * (X - .005), 1.30, zav - 3.64), (.035, .055, 4.9), .010)
        optique(E, (s * 1.02, 1.56, zav - .92), .085, True)
        E.p('caisse', 'acier', 0).tube([(s * 1.10, 1.42, zav - .98), (s * 1.24, 1.60, zav - .90), (s * 1.24, 1.92, zav - .90), (s * 1.12, 1.92, zav - 1.02), (s * 1.12, 1.50, zav - 1.10)], .011, 6)
        E.p('caisse', 'echappement', 1).tour((s * .98, 1.80, zav - 5.85), (s * 1.02, 1.62, zav - 9.8), [(0, 0), (0, .10), (.03, .115), (1.05, .115), (1.08, .10), (1.08, 0)], 16)
        E.m('acier', 0)
        for d in (6.1, 6.65):
            E.boite((s * 1.0, 1.74, zav - d), (.27, .27, .025), .005)
        crochet(E, (s * .52, 1.05, zav - .22))
        q.ecoutille(E, (s * .46, 1.985, zav - 2.06), .28)
        for a in (-.7, 0, .7):
            q.periscope(E, (s * .46 + .33 * math.sin(a), 2.0, zav - 2.15 + .33 * math.cos(a)))
        capot_plat(E, (s * .46, 1.99, zav - 5.05), (1, 0, 0), (0, 0, -1), .36, .40, .03)
        E.p('caisse', 'feu_rouge', 0).tour((s * 1.02, 1.22, zav - L + .04), (s * 1.02, 1.22, zav - 99), [(0, .035), (.03, .03), (.036, 0)], 10)
    uc, vc, nc = plan(pt3('n', -1), pt3('n'), pt3('w0', -1))
    if nc[1] < 0:
        uc, nc = -uc, -nc
    g = (pt3('n') + pt3('n', -1) + pt3('w0') + pt3('w0', -1)) / 4
    capot_plat(E, g + uc * .40 + vc * .15, uc, vc, .20, .20, .02)
    E.p('caisse', 'peinture', 1).tour(g - uc * .30 + vc * .1, g - uc * .30 + vc * .1 + nc, [(0, .12), (.02, .115), (.03, .08), (.032, 0)], 18)
    E.p('caisse', 'peinture', 1).tube([(-1.02, 1.12, zav - .02), (-.70, 1.02, zav + .10), (.70, 1.02, zav + .10), (1.02, 1.12, zav - .02)], .028, 8)     # barre de proue
    E.percer([rect2(-.55, .55, -.03 + .10 * k, .03 + .10 * k, .008) for k in range(6)], (0, 1.86, zav - 6.05), (1, 0, 0), (0, -.22, -1), prof=.03, ep=(-.18, .20), recul=.06)
    q.roue_secours(E, (0, 1.80, zav - 6.62), (0, .964, -.267))
    zt, y = zav - 2.95, 1.97
    E.p('tourelle', 'peinture', 2).tour((0, y, zt), (0, 9, zt), [(0, .66), (.05, .66), (.08, .63), (.35, .40), (.37, .37), (.375, 0)], 32)
    E.pivot('tourelle', (0, y, zt), (0, 1, 0))
    q.canon(E, (0, y + .19, zt + .46), 1.35, .034, .022, manchon=(.04, .78, .040), masque=(.32, .24, .24, 0))
    E.p('canon', 'acier', 1).cyl((-.12, y + .19, zt + .46), (-.12, y + .19, zt + 1.10), .014, n=8)
    E.pivot('canon', (0, y + .19, zt + .4), (1, 0, 0))
    optique(E, (.34, y + .36, zt + .28), .07, False, piece='tourelle')
    antenne(E, (.70, 1.98, zav - 4.2), 2.0)
    t = math.atan2(X - .02 - .88, .66)
    E.portes_ = [('porte_avg' if s > 0 else 'porte_avd', V(s * (X - .02), 1.30, zav - 4.05) + V(-s * math.sin(t), math.cos(t), 0) * .36, (0, 0, -s), (-s * math.sin(t), math.cos(t), 0), .34, .27, dict(ch='d' if s < 0 else 'g', fond=.5, prof=(-.08, .06))) for s in (1, -1)]
    E.numero_ = ('084', X - .10, 1.50, zav - 5.6, .20)


# --- Chaimite : proue en étrave, avant très incliné, flancs hauts en losange ---
def chaimite(E, c):
    L, X, h, R, zav, zs = base(c)
    P = dict(n=(.60, 1.24, 0), m=(.52, .82, .38), f=(.50, .52, .92), s=(X - .02, 1.14, 1.30), w0=(.66, 1.50, 1.18), w1=(.60, 1.86, 1.72), e=(X - .02, 1.14, 4.75), r=(.70, 1.88, 4.55), x=(.94, 1.20, L - .03), y=(.62, 1.80, L - .14), q=(.74, .84, L - .22), f2=(.50, .52, L - .72), cb=(.70, 1.04, 1.25), jb=(.70, 1.04, L - .8))
    toles(E, P, ["n n' m' m", "m m' f' f", "n w0 w0' n'", "n s w0", "w0 w1 w1' w0'", "w0 s w1", "s e r w1", "w1 r r' w1'", "r e x y", "r y y' r'", "x y y' x'", "x q q' x'", "q f2 f2' q'", "f f2 f2' f'", "n m cb s", "m f f2 q jb cb", "s cb jb e", "e jb q x"], zav, .012)
    flanc_bas(E, [(X - .02, 1.14, 1.30), (X - .02, 1.14, 4.75)], .72, .14, zs, R, zav, .10, .45)
    baquet(E, .50, X - .05, .46, 1.02, .9, L - .7, zav, 1.10)
    pt3 = lambda n, sg=1: V(P[n][0] * sg, P[n][1], zav - P[n][2])
    u, v, n = plan(pt3('w0', -1), pt3('w0'), pt3('w1', -1))
    if n[2] < 0:
        u, n = -u, -n
    mil = (pt3('w0') + pt3('w0', -1) + pt3('w1') + pt3('w1', -1)) / 4
    for s in (1, -1):
        carreau(E, mil + u * s * .33 + v * .06 + n * .004, u, v, .20, .085, bord=.04)
        us = V(0, 0, -s)
        vs = V(-s * (X - .02 - .65), .73, 0)
        vs /= np.linalg.norm(vs)
        ns = np.cross(us, vs)
        b0 = V(s * (X - .02), 1.14, 0)
        for d in (1.85, 3.45, 4.15):
            o = b0 + vs * .56 + V(0, 0, zav - d)
            carreau(E, o, us, vs, .10, .055, 'v_g' if s > 0 else 'v_d', .03, trou=False)
            E.p('caisse', 'chassis', 0).tour(o - vs * .16, o - vs * .16 + ns, [(0, .05), (.03, .036), (.034, 0)], 10)
        optique(E, (s * .74, 1.36, zav - .42), .085, True)
        E.p('caisse', 'acier', 0).tube([(s * .84, 1.30, zav - .80), (s * 1.10, 1.48, zav - .72), (s * 1.10, 1.70, zav - .72)], .010, 6)
        E.m('chassis', 0).tour((s * 1.10, 1.77, zav - .71), (s * 1.10, 1.77, zav + 9), [(-.02, .02), (0, .085), (.012, .088), (.016, .08)], 14)
        E.m('chrome', 0).tour((s * 1.10, 1.77, zav - .715), (s * 1.10, 1.77, zav - 9), [(0, .078), (.001, 0)], 14)
        crochet(E, (s * .32, 1.0, zav - .16))
        E.p('caisse', 'peinture', 0).tube([(s * .72, 1.86, zav - 2.0), (s * .76, 1.93, zav - 2.05), (s * .76, 1.93, zav - 4.3), (s * .72, 1.86, zav - 4.35)], .012, 6)
        E.p('caisse', 'feu_rouge', 0).tour((s * .84, 1.30, zav - L + .04), (s * .84, 1.30, zav - 99), [(0, .035), (.03, .03), (.036, 0)], 10)
    q.ecoutille(E, (.36, 1.885, zav - 2.02), .22)
    capot_plat(E, (-.20, 1.89, zav - 4.0), (1, 0, 0), (0, 0, -1), .30, .32, .03)
    E.percer([rect2(-.30, .30, -.022 + .075 * k, .022 + .075 * k, .006) for k in range(6)], (.22, 1.87, zav - 4.72), (1, 0, 0), (0, -.08, -1), prof=.025, ep=(-.12, .12), recul=.05)
    E.p('caisse', 'echappement', 1).tour((-1.0, 1.42, zav - 4.0), (-1.0, 1.42, zav - 99), [(0, 0), (0, .06), (.03, .085), (.80, .085), (.83, .05), (1.2, .04)], 14)
    zt, y = zav - 2.72, 1.885
    T = [(math.sin(a), math.cos(a)) for a in np.linspace(0, 2 * math.pi, 9)[:-1] + math.pi / 8]
    E.p('tourelle', 'peinture', 2).tour((0, y, zt), (0, 9, zt), [(0, .52), (.06, .52), (.09, .50), (.30, .36), (.33, .33), (.335, 0)], 8, phase=math.pi / 8)
    q.couronne(E, y, zt, .54)
    q.ecoutille(E, (0, y + .325, zt - .06), .20, piece='tourelle')
    for a in (-1.2, -.4, .4, 1.2):
        q.periscope(E, (.30 * math.sin(a), y + .33, zt - .03 + .30 * math.cos(a)), 'tourelle')
    E.pivot('tourelle', (0, y, zt), (0, 1, 0))
    E.p('canon', 'peinture', 1).boite((0, y + .16, zt + .42), (.36, .20, .16), .02)
    for x in (.09, -.09):
        q.mitrailleuse(E, (x, y + .16, zt + .46), .62, .012, bande=False, poignees=False, boite=0)
    E.pivot('canon', (0, y + .16, zt + .38), (1, 0, 0))
    antenne(E, (-.56, 1.87, zav - 4.45), 1.8)
    t = math.atan2(X - .02 - .65, .73)
    E.portes_ = [('porte_avg' if s > 0 else 'porte_avd', V(s * (X - .02), 1.14, zav - 2.68) + V(-s * math.sin(t), math.cos(t), 0) * .37, (0, 0, -s), (-s * math.sin(t), math.cos(t), 0), .33, .31, dict(ch='d' if s < 0 else 'g', fond=.5, prof=(-.08, .06))) for s in (1, -1)]
    E.numero_ = ('MG-41', X - .16, 1.40, zav - 3.80, .13)


# --- chenillés ---
def garde_boue(E, x0, x1, y, d0, d1, zav, bec=.42, chute=.30, ep=.012, nerv=9):
    """Aile de char : tôle plate raidie de nervures, bec avant arrondi qui plonge devant la poulie, bavette arrière, rive tombée."""
    A = np.linspace(0, 1, 8)
    P = [(d0 + bec * (1 - math.sin(a * math.pi / 2)) - 0, y - chute * (1 - math.cos(a * math.pi / 2))) for a in A[::-1]] + [(d0 + bec, y), (d1 - .12, y), (d1 - .02, y - .05), (d1, y - .16)]
    P = [P[0]] + [b for a, b in zip(P, P[1:]) if math.dist(a, b) > 1e-4]
    E.p('caisse', 'peinture', 2).nappe([[(x, b, zav - a) for a, b in P] for x in (x0, x1)], ref=((x0 + x1) / 2, y - 3, 0), sym=True, fin=False)
    E.nappe([[(x1, b, zav - a) for a, b in P], [(x1 + .006, b - .055, zav - a) for a, b in P]], ref=(0, y, 0), sym=True, fin=False)
    E.m('chassis', 1).nappe([[(x, b - ep, zav - a) for a, b in P] for x in (x0, x1 - .004)], ref=((x0 + x1) / 2, y + 3, 0), sym=True, fin=False)
    for d in np.linspace(d0 + bec + .1, d1 - .3, nerv):
        E.m('peinture', 0).boite(((x0 + x1) / 2, y + .008, zav - d), (x1 - x0, .016, .022), .005, sym=True)
        E.boite((x1 - .02, y - .05, zav - d), (.02, .09, .03), .004, sym=True)


def fut(E, c, r, l, piece='caisse'):
    """Bidon de 200 L couché en travers : cerclages, bonde, sangles et berceau."""
    c = V(*c)
    P = [(0, 0), (.012, r * .93), (0, r * .97), (0, r)]
    for t in (.30, .66):
        P += [(l * t - .02, r), (l * t, r + .014), (l * t + .02, r)]
    P += [(l, r), (l, r * .97), (l - .012, r * .93), (l, 0)]
    E.p(piece, 'peinture', 1).tour(c - (l / 2, 0, 0), c + (1, 0, 0), P, 26)
    for x in (-.26, .26):
        E.m('chassis', 0).tour(c + (x * l - .02, 0, 0), c + (9, 0, 0), [(0, r + .003), (0, r + .008), (.04, r + .008), (.04, r + .003)], 26)
        E.boite(c + (x * l, -r * .75, r * .75 + .06), (.05, r * .7, .10), .01)


def dome(E, zt, y, P, piece='tourelle', n=40, m=9, p=2.5):
    """Tourelle coulée : plan en œuf donné par P = (demi-largeur, avant, arrière, hauteur), carapace lisse, base rentrée, plats de coulée."""
    w, a, r, h = P
    G = []
    for t in np.r_[-.16, np.linspace(0, 1, m) * math.pi / 2]:
        k = max(0.0, math.cos(t)) ** (2 / p) if t >= 0 else .93
        yy = math.sin(t) ** .92 * h if t >= 0 else -.07
        av = .16 * (yy / h) if t >= 0 else 0                           # le dôme recule en montant
        G.append([(w * k * math.sin(f) * (1 - .10 * max(0, math.cos(f)) ** 2), y + yy, zt - av * (1 - k) + (a if math.cos(f) > 0 else r) * k * math.cos(f)) for f in np.linspace(0, 2 * math.pi, n, endpoint=False)])
    E.p(piece, 'peinture', 2).nappe(G, ferme=(False, True), ref=(0, y, zt))
    E.pivot(piece, (0, y - .06, zt), (0, 1, 0))
    q.couronne(E, y - .06, zt, w * .86)


def coupole(E, p, r, h=.16, epi=5, piece='tourelle'):
    p = V(*p)
    E.p(piece, 'peinture', 1).tour(p, p + (0, 1, 0), [(-.10, r * 1.15 + .075), (0, r * 1.15 + .065), (h * .35, r * 1.15 + .05), (h * .9, r * 1.15 + .035), (h, r * 1.15 + .022), (h, 0)], 24)
    q.ecoutille(E, p + (0, h - .005, 0), r, piece=piece)
    for k in range(epi):
        a = (k - (epi - 1) / 2) * .62
        q.periscope(E, p + (math.sin(a) * (r * 1.15 + .085), h * .82, math.cos(a) * (r * 1.15 + .085)), piece)


def dchk(E, p, piece='tourelle'):
    """DChKM de 12,7 sur couronne : berceau, bouclier, tube à ailettes, caisse à bande."""
    p = V(*p)
    piece = 'mg_' if piece == 'tourelle' else piece
    E.p(piece, 'chassis', 1).tour(p - (0, .24, .10), p + (0, 9, -.10), [(0, .06), (.05, .035), (.22, .03), (.23, 0)], 12)
    E.boite(p + (0, -.04, -.02), (.07, .05, .62), .008)
    q.mitrailleuse(E, p + (0, .05, .02), 1.05, .017, piece)
    E.p(piece, 'peinture', 0).cyl(p + (-.06, .12, -.20), p + (-.06, .12, .04), .03, n=10)


def t5x(E, c):
    L, X, h, R, zav, zs = base(c)
    x, t55 = c['voie'] / 2, c['id'] == 't55'
    q.train(E, x, .56, R, zs, zav - .42, .62, .26, zav - L + .48, .66, .29, style='etoile', double=True, pas=.137)
    xc = x - .32
    P = dict(n=(xc, .98, .14), a=(xc, 1.44, 1.05), b=(xc, .43, .80), n2=(xc, .90, .16), r=(xc, 1.42, L - 1.55), s=(xc, 1.30, L - .24), t=(xc, .86, L - .10), u=(xc, .45, L - .52))
    toles(E, P, ["n n' n2' n2", "n2 n2' b' b", "n a a' n'", "a r r' a'", "r s s' r'", "s t t' s'", "t u u' t'", "b b' u' u", "n n2 b u t s r a"], zav, .016, 3)
    E.p('caisse', 'peinture', 2).tour((0, 1.40, 0.05 + (.30 if t55 else .05)), (0, 9, 0.05 + (.30 if t55 else .05)), [(0, 1.16), (.035, 1.16), (.045, 1.13), (.046, 0)], 40)       # anneau de tourelle qui déborde sur les ailes
    garde_boue(E, xc, X, 1.06, .02, L - .02, zav)
    for s in (1, -1):                                                  # caissons, réservoirs plats sanglés, phares sous arceaux
        for d, l in ((1.35, .70), (2.25, .80), (3.30, .95)):
            if s > 0:
                E.p('caisse', 'peinture', 1).boite((s * (x + .10), 1.165, zav - d - l / 2), (.42, .20, l * .94), .03)
                for t in (-.3, .3):
                    E.m('chassis', 0).boite((s * (x + .10), 1.17, zav - d - l / 2 + t * l), (.436, .206, .025), .004)
                E.m('peinture', 0).tour((s * (x + .10), 1.265, zav - d - l * .3), (s * (x + .10), 9, zav - d - l * .3), [(0, .05), (.02, .05), (.026, .035), (.028, 0)], 14)
            else:
                coffre_tole(E, (s * (x + .10), 1.17, zav - d - l / 2), (.42, .20, l * .92), 1)
        E.p('caisse', 'peinture', 0).boite((s * (x + .10), 1.085, zav - 1.0), (.40, .03, .22), .006)
    optique(E, (.62, 1.36, zav - .62), .09, True)
    optique(E, (.40, 1.38, zav - .66), .075, True)
    for s in (1, -1):
        crochet(E, (s * .58, .96, zav - .16))
        E.p('caisse', 'feu_rouge', 0).tour((s * 1.35, 1.14, zav - L + .10), (s * 1.35, 1.14, -99), [(0, .035), (.03, .03), (.036, 0)], 10)
        fut(E, (s * .46, 1.36, zav - L - .16), .27, .80)
    u, v, n = plan((-1, .98, zav - .14), (1, .98, zav - .14), (0, 1.44, zav - 1.05))
    o = V(0, 1.30, zav - .77)
    E.p('caisse', 'peinture', 1).boite(o + n * .06, (1.9, .012, .12), .004, tourne=np.stack([u, v, n], 1))      # pare-éclats en V
    for k in range(3):                                                 # maillons de rechange au glacis
        E.m('fonte', 0).boite(V(-.45 + .02, 1.10, zav - .38) + u * (.15 * k) + n * .035, (.135, .30, .05), .012, tourne=np.stack([u, v, n], 1))
    zt = .05 + (.30 if t55 else .05)
    E.percer([rect2(-.80 + .82 * b_, -.02 + .82 * b_, -.026 + .085 * a, .026 + .085 * a, .006) for a in range(9) for b_ in (0, 1)], (0, 1.42, zav - L + 1.50), (1, 0, 0), (0, -.092, -1), prof=.03, ep=(-.10, .12), recul=.07)
    capot_plat(E, (.44, 1.43, zav - L + 2.05), (1, 0, 0), (0, 0, -1), .34, .28, .025)
    capot_plat(E, (-.44, 1.43, zav - L + 2.05), (1, 0, 0), (0, 0, -1), .34, .28, .025)
    q.ecoutille(E, (.62, 1.435, zav - 1.38), .25)
    for a in (-.16, .16):
        q.periscope(E, (.62 + a, 1.47, zav - 1.07))
    # tourelle coulée
    w, av, ar, ht = (1.10, 1.22, 1.18, .74) if t55 else (1.14, 1.20, 1.22, .72)
    y = 1.50
    dome(E, zt, y, (w, av, ar, ht))
    yt = y + ht * .90
    coupole(E, (.46, yt, zt - .22), .29)
    coupole(E, (-.46, yt, zt - .16), .27, .12)
    dchk(E, (-.46, yt + .30, zt + .52))
    lc = 5.35 if t55 else 5.3
    yc = 1.80
    q.canon(E, (0, yc, zt + .98), lc, .108, .078, evac=(.90, .40, .115) if t55 else (.60, .50, .125), masque=None)
    E.p('canon', 'bache', 1).tour((0, yc, zt + .72), (0, yc, zt + 9), [(0, .34), (.14, .33), (.22, .26), (.30, .25), (.36, .17), (.44, .165), (.50, .118), (.56, .118)], 22)       # manchette de toile plissée
    E.m('acier', 1).cyl((-.34, yc + .02, zt + .78), (-.34, yc + .02, zt + 1.16), .018, n=8)
    E.pivot('canon', (0, yc, zt + .8), (1, 0, 0))
    E.p('canon', 'chassis', 1).cyl((-.44, yc + .16, zt + .70), (-.44, yc + .34, zt + .92), .025, n=8)
    optique(E, (-.46, yc + .40, zt + .98), .16, False, piece='canon')     # projecteur infrarouge Luna, solidaire du canon
    optique(E, (.46, yt + .20, zt + .22), .075, False, piece='tourelle')
    for s in (1, -1):
        for a0 in (.55, 1.30, 2.0):                                    # mains courantes soudées, suivant la coulée
            Q = [(s * w * 1.0 * k * math.sin(a), y + .30 + dy, zt + (av if math.cos(a) > 0 else ar) * k * math.cos(a)) for a, k, dy in ((a0, .93, 0), (a0, 1.02, .02), (a0 + .22, 1.02, .02), (a0 + .40, 1.02, .02), (a0 + .40, .93, 0))]
            E.p('tourelle', 'peinture', 0).tube(Q, .013, 7)
    E.p('tourelle', 'peinture', 1).tour((-.30, 1.90, zt - ar * .82), (-.30, 1.98, zt - 9), [(0, .10), (.10, .10), (.12, .08), (.20, .08), (.21, 0)], 14)
    E.p('tourelle', 'bache', 1).tour((-.72, y + .16, zt - ar * .98), (9, y + .16, zt - ar * .98), [(0, 0), (.01, .10), (.25, .115), (1.15, .115), (1.42, .10), (1.44, 0)], 16)        # bâche de camouflage roulée
    antenne(E, (.72, y + ht * .72, zt - .52), 2.2, 'tourelle')
    E.numero_ = ('213' if t55 else '407', w + .02, y + .26, zt - .10, .22, 'tourelle')


def olifant(E, c):
    L, X, h, R, zav, zs = base(c)
    x = c['voie'] / 2
    q.train(E, x, .58, R, zs, zav - .50, .78, .33, zav - L + .62, .78, .33, style='etoile', double=True, pas=.137)
    xc = x - .34
    P = dict(n=(xc, 1.02, .12), m=(xc, .52, .95), a=(xc, 1.50, 1.45), b=(xc + .10, 1.56, 1.75), r=(xc + .10, 1.56, L - 1.95), s=(xc, 1.36, L - .30), t=(xc, .88, L - .12), u=(xc, .52, L - .70))
    toles(E, P, ["n n' m' m", "n a a' n'", "a b b' a'", "b r r' b'", "r s s' r'", "s t t' s'", "t u u' t'", "m m' u' u", "n m u t s r b a"], zav, .014, 2)
    garde_boue(E, xc, X, 1.22, .05, L - .02, zav, .50, .36)
    for s in (1, -1):
        for k in range(4):                                             # jupes : quatre plaques qui se recouvrent, bas découpé
            d0 = .95 + 1.42 * k
            E.p('caisse', 'peinture', 2).plaque([(zav - d0, 1.21), (zav - d0 - 1.40, 1.21), (zav - d0 - 1.40, .76 if k < 3 else .92), (zav - d0 - 1.30, .72 if k < 3 else .88), (zav - d0 - .10, .72 if k else .84), (zav - d0, .76 if k else .95)], .016, 0, s * (X + .008), .004)
            for t in (.18, .70, 1.22):
                E.m('acier', 0).tour((s * (X + .016), 1.15, zav - d0 - t), (s * 9, 1.15, zav - d0 - t), [(0, .017), (.012, .015), (.013, 0)], 6)
        for d, l in ((1.35, .80), (2.30, .95), (3.45, 1.10), (4.75, .90)):
            coffre_tole(E, (s * (x + .16), 1.36, zav - d - l / 2), (.42, .26, l * .94), 2)
        optique(E, (s * .62, 1.34, zav - .52), .085, True)
        optique(E, (s * .42, 1.35, zav - .55), .06, False)
        crochet(E, (s * .52, .92, zav - .22))
        E.p('caisse', 'feu_rouge', 0).tour((s * 1.3, 1.14, zav - L + .08), (s * 1.3, 1.14, -99), [(0, .035), (.03, .03), (.036, 0)], 10)
    u, v, n = plan((-1, 1.02, zav - .12), (1, 1.02, zav - .12), (0, 1.50, zav - 1.45))
    for k in range(4):
        E.p('caisse', 'fonte', 0).boite(V(-.24 + .16 * k, 1.20, zav - .62) + n * .04, (.145, .34, .05), .012, tourne=np.stack([u, v, n], 1))
    capot_plat(E, (-.58, 1.572, zav - 2.02), (1, 0, 0), (0, 0, 1), .17, .24, .035, poignee=False)
    capot_plat(E, (-.22, 1.572, zav - 2.02), (1, 0, 0), (0, 0, 1), .17, .24, .035, poignee=False)
    for a in (-.58, -.22):
        q.periscope(E, (a, 1.64, zav - 1.98))
    E.percer([rect2(-.86 + .88 * b_, -.02 + .88 * b_, -.026 + .09 * a, .026 + .09 * a, .006) for a in range(9) for b_ in (0, 1)], (0, 1.52, zav - L + 1.60), (1, 0, 0), (0, -.12, -1), prof=.03, ep=(-.12, .14), recul=.08)
    y, zt = 1.64, .15
    T = dict(a=(.56, y, -1.42), b=(.64, y + .24, -1.50), c=(.52, y + .66, -1.30), d=(1.02, y, -.85), e=(1.12, y + .24, -.85), f=(.80, y + .76, -.70), g=(1.06, y, .35), h=(1.16, y + .24, .40), i=(.84, y + .78, .25), j=(.70, y, 1.02), k=(.78, y + .24, 1.12), l=(.60, y + .68, .92), m=(.34, y + .02, 1.34), n=(.40, y + .25, 1.42), o=(.34, y + .60, 1.18))
    toles(E, {k: (a, b, -d) for k, (a, b, d) in T.items()}, ["a a' b' b", "b b' c' c", "a b e d", "b c f e", "d e h g", "e f i h", "g h k j", "h i l k", "j k n m", "k l o n", "m n n' m'", "n o o' n'", "c c' f' f", "f f' i' i", "i i' l' l", "l l' o' o", "a d d' a'", "d g g' d'", "g j j' g'", "j m m' j'"], zt, .045, 4, 'tourelle')
    q.couronne(E, y, zt, 1.02)
    E.pivot('tourelle', (0, y, zt), (0, 1, 0))
    coupole(E, (-.42, y + .75, zt - .28), .30, .20, 7)
    q.ecoutille(E, (.44, y + .775, zt - .30), .26, piece='tourelle')
    for s in (1, -1):                                                  # coffres de tourelle galbés, pots fumigènes
        for z, l in ((.05, .72), (-.75, .68)):
            coffre_tole(E, (s * (1.20 if z > 0 else 1.15), y + .32, zt + z - .02), (.26, .40, l), 2, 'tourelle')
        fumigenes(E, (s * .98, y + .44, zt + .92), s, 3)
    E.p('tourelle', 'peinture', 1).boite((0, y + .36, zt - 1.66), (1.10, .42, .34), .03)
    q.canon(E, (0, y + .33, zt + 1.36), 5.1, .125, .072, evac=(.56, .42, .125), masque=None)
    toles(E, dict(a=(.40, y + .06, -1.30), b=(.40, y + .60, -1.20), c=(.30, y + .12, -1.56), d=(.30, y + .54, -1.56)), ["a b b' a'", "a c d b", "c c' d' d", "b d d' b'", "a a' c' c"], zt, .05, 4, 'canon')
    E.p('canon', 'bache', 1).tour((0, y + .33, zt + 1.50), (0, y + .33, zt + 9), [(0, .22), (.08, .21), (.13, .17), (.20, .165), (.26, .128)], 20)
    E.pivot('canon', (0, y + .33, zt + 1.2), (1, 0, 0))
    q.mitrailleuse(E, (-.42, y + 1.12, zt - .12), .62, .012, 'tourelle')
    E.p('mg_', 'chassis', 0).cyl((-.42, y + .93, zt - .02), (-.42, y + 1.08, zt - .16), .016, n=8)
    antenne(E, (.62, y + .68, zt - 1.1), 2.2, 'tourelle')
    antenne(E, (-.62, y + .68, zt - 1.1), 2.2, 'tourelle')
    E.numero_ = ('32A', 1.34, y + .34, zt + .03, .17, 'tourelle')


def bmp1(E, c):
    L, X, h, R, zav, zs = base(c)
    x = c['voie'] / 2
    q.train(E, x, .30, R, zs, zav - 1.05, .72, .24, zav - L + .52, .72, .24, avant_moteur=True, style='nervures', double=False)
    xc = x - .18
    P = dict(n=(X - .20, 1.26, 0), n2=(X - .20, 1.20, .02), b=(xc - .1, .42, 1.42), nb=(xc, 1.16, .30), a=(X - .06, 1.30, 1.30), g=(.96, 1.62, 2.30), g0=(1.02, 1.54, 1.75), e=(X - .04, 1.30, L - .30), r=(1.00, 1.66, 3.0), s=(1.02, 1.64, L - .10), t=(X - .12, 1.26, L), u=(xc, .62, L - .12), v=(xc, .42, L - .55), c=(xc, 1.16, 1.42), e2=(xc, 1.16, L - .32), t2=(xc, 1.16, L - .02))
    toles(E, P, ["n n' n2' n2", "n2 n2' b' b", "n g0 g0' n'", "n a g0", "g0 g g' g0'", "g r r' g'", "a e s r g g0", "r s s' r'", "s t t' s'", "t t2 t2' t'", "t2 u u' t2'", "u v v' u'", "b b' v' v", "e t s", "b v u t2 c", "n n2 nb c a", "n2 b c nb", "a c t2 t e"], zav, .012)
    garde_boue(E, xc, X, 1.27, .95, L - .02, zav, .34, .30, nerv=0)
    u, v, n = plan((-1, 1.26, zav), (1, 1.26, zav), (0, 1.54, zav - 1.75))
    M = np.stack([u, v, n], 1)
    o = V(0, 1.26, zav)
    toles(E, dict(a=(X - .26, 1.275, .06), b=(X - .30, 1.375, .62), c=(X - .26, 1.255, .04), d=(X - .30, 1.350, .62)), ["a b b' a'", "a a' c' c", "b d d' b'", "a c d b", "c c' d' d"], zav, .006)      # volet brise-lames rabattu
    for k in range(9):                                                 # trappe moteur nervurée
        E.p('caisse', 'peinture', 0).boite(o + v * (.80 + .088 * k) + n * .022, (1.75, .020, .040), .006, tourne=M)
    capot_plat(E, o + v * 1.30 + n * .002, u, v, .92, .02, .006, charnieres=0, poignee=False)
    zt = zav - 3.32
    for s in (1, -1):
        optique(E, (s * 1.12, 1.44, zav - .55), .085, True)
        E.p('caisse', 'acier', 0).tube([(s * (X - .25), 1.32, zav - .85), (s * (X - .10), 1.62, zav - .80)], .010, 6)
        E.m('chassis', 0).boite((s * (X - .09), 1.70, zav - .79), (.15, .20, .03), .008)
        E.m('chrome', 0).rect((s * (X - .09), 1.70, zav - .807), (-.06, 0, 0), (0, .085, 0))
        us = V(0, 0, -s)
        vs = V(-s * (X - .04 - 1.01), .35, 0)
        vs /= np.linalg.norm(vs)
        ns = np.cross(us, vs)
        for k in range(4):                                             # meurtrières de l'infanterie et leurs épiscopes
            w = V(s * (X - .04), 1.30, zav - 4.05 - .60 * k) + vs * .24
            E.p('caisse', 'peinture', 1).tour(w, w + ns, [(0, .10), (.02, .095), (.03, .06), (.034, 0)], 16)
            q.periscope(E, (s * .96, 1.695, zav - 4.05 - .60 * k))
        crochet(E, (s * .55, .92, zav - .52))
        for d0, d1 in ((2.6, 3.2), (3.9, 4.8)):
            E.p('caisse', 'peinture', 0).tube([(s * 1.16, 1.54, zav - d0), (s * 1.21, 1.60, zav - d0 - .03), (s * 1.21, 1.60, zav - d1 + .03), (s * 1.16, 1.54, zav - d1)], .010, 6)
        E.p('caisse', 'peinture', 1).tour((s * .50, 1.06, zav - L + .02), (s * .50, 1.06, -99), [(0, .40), (0, .40)], 4) if False else None
        for b in range(2):
            q.ecoutille(E, (s * .44, 1.655, zav - 4.70 - .82 * b), .29)
        E.p('caisse', 'feu_rouge', 0).tour((s * 1.18, 1.36, zav - L + .04), (s * 1.18, 1.36, -99), [(0, .035), (.03, .03), (.036, 0)], 10)
    q.ecoutille(E, (.52, 1.64, zav - 2.62), .23)
    for a in (-.2, 0, .2):
        q.periscope(E, (.52 + a, 1.67, zav - 2.32))
    coupole(E, (.52, 1.66, zav - 3.28), .22, .10, 3, 'caisse') if False else None
    E.percer([rect2(-.28, .28, -.02 + .07 * k, .02 + .07 * k, .006) for k in range(6)], (-.62, 1.655, zav - 2.62), (1, 0, 0), (0, 0, -1), prof=.025, ep=(-.08, .08), recul=.05)
    y = 1.665
    E.p('tourelle', 'peinture', 2).tour((0, y, zt), (0, 9, zt), [(0, .82), (.05, .82), (.08, .80), (.34, .56), (.37, .52), (.375, 0)], 40)
    E.pivot('tourelle', (0, y, zt), (0, 1, 0))
    q.ecoutille(E, (.18, y + .372, zt - .10), .27, piece='tourelle')
    for a in (-1.0, -.35, .35, 1.0):
        q.periscope(E, (.10 + .47 * math.sin(a), y + .37, zt - .04 + .44 * math.cos(a)), 'tourelle')
    optique(E, (-.48, y + .32, zt + .42), .095, False, piece='tourelle')
    q.canon(E, (0, y + .20, zt + .62), 1.75, .062, .050, manchon=(.55, .30, .062), masque=(.30, .22, .24, .0))
    E.p('canon', 'acier', 1).cyl((-.13, y + .19, zt + .62), (-.13, y + .19, zt + 1.15), .013, n=8)
    E.pivot('canon', (0, y + .20, zt + .5), (1, 0, 0))
    E.p('canon', 'chassis', 0).boite((0, y + .34, zt + .72), (.05, .03, .85), .006)            # rail et missile Maliutka
    E.m('peinture', 1).tour((0, y + .42, zt + .34), (0, y + .42, zt + 9), [(0, .03), (.02, .058), (.62, .060), (.64, .062), (.84, .012), (.845, 0)], 16)
    for k in range(4):
        a = math.pi / 4 + k * math.pi / 2
        E.m('peinture', 0).boite((.11 * math.cos(a), y + .42 + .11 * math.sin(a), zt + .46), (.13, .008, .16), .002, tourne=q.rz(a))
    antenne(E, (-.92, 1.66, zav - 4.4), 2.0)
    E.portes_ = [('porte_arg' if s > 0 else 'porte_ard', (s * .50, .90, zav - L + .075), (-1, 0, 0), (0, .985, -.17), .43, .245, dict(ch='g' if s > 0 else 'd', fond=.9, prof=(-.08, .05), r=.03)) for s in (1, -1)]
    E.numero_ = ('132', .74, y + .20, zt - .10, .16, 'tourelle')


def shilka(E, c):
    L, X, h, R, zav, zs = base(c)
    x = c['voie'] / 2
    q.train(E, x, .36, R, zs, zav - .52, .58, .24, zav - L + .5, .62, .26, style='nervures', double=False)
    xc = x - .22
    P = dict(n=(xc, .98, .10), n2=(xc, .86, .10), b=(xc, .42, .72), a=(xc, 1.36, 1.60), e=(X - .08, 1.02, 1.00), f=(X - .20, 1.44, 1.72), g=(X - .20, 1.44, L - .55), hh=(X - .08, 1.02, L - .20), i=(xc + .1, 1.36, L - .10), k=(xc, .80, L - .04), v=(xc, .42, L - .42), n3=(xc, 1.02, .62), j=(xc, 1.02, L - .12), a2=(xc, 1.44, 1.72))
    toles(E, P, ["n n' n2' n2", "n2 n2' b' b", "n a a' n'", "a a2 a2' a'", "a a2 f", "n3 e f a", "n n3 a", "a2 f g g' f' a2'", "g i i' g'", "i k k' i'", "k v v' k'", "b b' v' v", "e hh g f", "g hh i", "hh j k i", "e n3 j hh", "n n2 b v k j n3"], zav, .012)
    garde_boue(E, xc, X, 1.00, .10, L - .04, zav, .36, .30)
    u, v, n = plan((-1, .98, zav - .10), (1, .98, zav - .10), (0, 1.36, zav - 1.60))
    M = np.stack([u, v, n], 1)
    o = V(0, .98, zav - .10)
    for s, w in ((1, .30), (-1, .34)):
        capot_plat(E, o + u * s * .46 + v * .88, u, v, w, .30, .03)
        optique(E, (s * .78, 1.20, zav - .42), .08, True)
        crochet(E, (s * .52, .84, zav - .06))
        coffre_tole(E, (s * (X - .22), 1.14, zav - .95), (.34, .24, .62), 2)
        for d in (2.2, 3.35, 4.5):
            us = V(0, 0, -s)
            vs = V(-s * .12, .42, 0) / math.hypot(.12, .42)
            capot_plat(E, V(s * (X - .14), 1.23, zav - d), us, vs, .34, .14, .02)
        E.p('caisse', 'feu_rouge', 0).tour((s * 1.25, 1.12, zav - L + .10), (s * 1.25, 1.12, -99), [(0, .035), (.03, .03), (.036, 0)], 10)
    E.p('caisse', 'peinture', 1).boite(o + v * .30 + n * .05, (2.0, .014, .11), .004, tourne=M)
    q.ecoutille(E, (.46, 1.435, zav - 1.98), .22)
    E.percer([rect2(-.80 + .82 * b_, -.02 + .82 * b_, -.024 + .08 * a, .024 + .08 * a, .006) for a in range(6) for b_ in (0, 1)], (0, 1.44, zav - L + 1.25), (1, 0, 0), (0, 0, -1), prof=.03, ep=(-.10, .10), recul=.07)
    y, zt = 1.50, -.18
    # tourelle : joues avant arrondies de part et d'autre du puits des quatre tubes, plateau large, arrière en pan coupé
    T = dict(a=(.42, y, 1.10), b=(.42, y + .20, 1.22), c=(.42, y + .60, .92), c2=(.42, y + .74, .55), d=(1.05, y, 1.02), e=(1.16, y + .20, 1.10), f=(1.00, y + .60, .80), f2=(.92, y + .74, .45), g=(1.36, y, .50), h=(1.52, y + .22, .52), i=(1.30, y + .64, .40), i2=(1.12, y + .76, .20), j=(1.36, y, -1.00), k=(1.52, y + .22, -1.02), l=(1.30, y + .66, -.95), l2=(1.12, y + .78, -.85), m=(1.00, y, -1.55), n=(1.12, y + .22, -1.66), o=(.92, y + .64, -1.50), o2=(.80, y + .76, -1.25), p=(.42, y, .25), q=(.42, y + .74, .25))
    toles(E, {k: (a, b, -d) for k, (a, b, d) in T.items()}, ["a b e d", "b c f e", "c c2 f2 f", "d e h g", "e f i h", "f f2 i2 i", "g h k j", "h i l k", "i i2 l2 l", "j k n m", "k l o n", "l l2 o2 o", "m n n' m'", "n o o' n'", "o o2 o2' o'", "c2 q i2 f2", "q q' i2' l2' o2' o2 l2 i2", "a p q c2 c b", "p p' q' q", "a d g j m m' j' g' d' a' p' p"], zt, .045, 4, 'tourelle')
    q.couronne(E, y, zt, 1.05)
    E.pivot('tourelle', (0, y, zt), (0, 1, 0))
    for s in (1, -1):
        capot_plat(E, (-.80, y + .765, zt - .22), (1, 0, 0), (0, 0, -1), .18, .34, .025, 'tourelle') if s < 0 else None
        E.p('tourelle', 'peinture', 0).tube([(s * 1.42, y + .44, zt + .20), (s * 1.50, y + .48, zt + .18), (s * 1.50, y + .48, zt - .60), (s * 1.42, y + .44, zt - .62)], .012, 6)
    coupole(E, (.62, y + .76, zt - .35), .26, .10, 5)
    optique(E, (.94, y + .92, zt + .10), .07, False, piece='tourelle')
    # antenne radar sur bras articulés : parabole pleine, nervures au dos
    pr = V(0, y + 1.42, zt - 1.22)
    E.p('tourelle', 'peinture', 1).tour(pr, pr + (0, .12, 1), [(-.16, 0), (-.16, .10), (-.12, .16), (-.06, .38), (.02, .50), (.05, .515), (.05, .50), (.0, .40), (-.03, .20), (-.035, 0)], 32)
    E.tour(pr + (0, 0, .04), pr + (0, .12, 1), [(-.06, .05), (.22, .035), (.24, .07), (.27, .07), (.28, 0)], 14)
    for a in np.linspace(0, 2 * math.pi, 9)[:-1]:
        E.m('peinture', 0).tube([pr + (.15 * math.cos(a), .15 * math.sin(a), -.13), pr + (.36 * math.cos(a), .36 * math.sin(a), -.075 + .03 * math.sin(a))], .010, 5)
    for s in (1, -1):
        E.p('tourelle', 'peinture', 1).tube([(s * .34, y + .74, zt - 1.05), (s * .34, y + 1.10, zt - 1.40), (s * .16, y + 1.40, zt - 1.36)], .032, 9)
    E.boite((0, y + .80, zt - 1.10), (.86, .12, .34), .03)
    # quatre tubes refroidis à l'eau, cache-flammes en entonnoir
    for a in (-.15, .15):
        for b in (0, .24):
            p = V(a, y + .24 + b, zt + .62)
            E.p('canon', 'chassis', 2).tour(p, p + (0, 0, 1), [(0, .050), (.62, .050), (.63, .038), (1.05, .036), (1.06, .024), (1.56, .021), (1.57, .034), (1.70, .046), (1.70, .036), (1.60, .016), (1.55, 0)], 16)
            for k in range(3):
                E.m('acier', 0).tour(p + (0, 0, .70 + .11 * k), p + (0, 0, 9), [(0, .040), (.004, .046), (.02, .046), (.024, .040)], 14)
    E.p('canon', 'peinture', 1).boite((0, y + .36, zt + .62), (.60, .56, .46), .05)
    E.m('chassis', 1).boite((0, y + .36, zt + 1.22), (.42, .36, .05), .012)
    E.pivot('canon', (0, y + .36, zt + .55), (1, 0, 0))
    antenne(E, (-.95, y + .74, zt - 1.0), 2.0, 'tourelle')
    E.numero_ = ('518', 1.50, y + .38, zt - .25, .18, 'tourelle')


CHARS = {'t55': t5x, 't62': t5x, 'olifant': olifant, 'bmp1': bmp1, 'shilka': shilka}
ROUES = {'ratel': ratel, 'casspir': casspir, 'eland': eland, 'aml': eland, 'btr60': btr60, 'chaimite': chaimite}
