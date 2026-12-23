# Habitacles : sièges à cannelures, planches de bord par famille, volants, boîte de vitesses, pédales, contre-portes.
# D'après photos et brochures : Peugeot 504 (planche moussée, bandeau d'aluminium, trois cadrans, console), Land Rover série III (bourrelet, tablette, combiné devant le conducteur, sièges noirs à fines cannelures). Les postes soviétiques et des camions sont DÉDUITS de la famille.
import contextlib
import math

import numpy as np

import planches
from tole import V

FAMILLES = {  # identifiant → famille de poste ; à défaut, d'après le style de la recette
    'moderne': ('taxi_peugeot_504', 'police_peugeot_504', 'ambulance_peugeot_504', 'peugeot_504_pickup', 'taxi_peugeot_505', 'taxi_corolla_e70', 'datsun_120y', 'renault_12', 'vip_mercedes_w123', 'gbaka_hiace', 'nissan_urvan', 'mazda_e2000', 'mitsubishi_pajero_mk1', 'toyota_technical', 'lada_niva', 'nissan_patrol_160', 'gbaka_mb508d', 'police_van_mb508d', 'kamaz_5320', 'peugeot_j9'),
    'classique': ('peugeot_404', 'vw_beetle', 'vw_combi_t2', 'renault_4_f6', 'citroen_2cv_van', 'peugeot_j7', 'renault_estafette'),
    'tout_terrain': ('land_rover_s3', 'police_landrover', 'ambulance_landrover', 'toyota_landcruiser_j40', 'jeep_cj7', 'jeep_wrangler_yj', 'mercedes_g_w460'),
    'sovietique': ('uaz_469', 'ambulance_uaz452', 'gaz_66', 'ural_4320', 'bm21_grad', 'zil_130', 'samil_20', 'samil_50', 'unimog_u1300')}


def famille(i, style):
    for f, L in FAMILLES.items():
        if i in L:
            return f
    return {'4x4': 'tout_terrain', 'camion': 'camion', 'bus': 'camion'}.get(style, 'moderne' if style == 'berline' else 'classique')


@contextlib.contextmanager
def uni(E):
    """Couleur unie : les faces posées ici visent un seul point de leur matière (plastique teinté, sans motif de cabochon)."""
    p = E.poser
    def poser(S, F, ref=None, uv=None, **k):
        F = list(F)
        p(S, F, ref=ref, uv=[[(.5, .5)] * len(f) for f in F], **k)
    E.poser = poser
    try:
        yield
    finally:
        del E.poser


def rx(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[1, 0, 0], [0, c, -s], [0, s, c]])


# --- sièges -----------------------------------------------------------------
def coussin(E, M, c, w, L, H, mat, bord, pas=.036, centre=.66, creux=.006, niv=1, n_s=0, galbe=.018, joues=.012):
    """Coussin rembourré : panneau central à cannelures cousues, boudins lisses, bords roulés, passepoil. Repère M : x largeur, y épaisseur (dessus), z longueur."""
    R = min(.042, H * .48)
    zone = centre * w / 2
    nf = max(2, int(round(2 * zone / pas))) if creux else 0
    X = list(np.linspace(-w / 2 + R, -zone, 3)[:-1])
    if nf:
        X += [-zone + 2 * zone * (i + f) / nf for i in range(nf) for f in (0, .12, .5, .88)]
    else:
        X += list(np.linspace(-zone, zone, 7)[:-1])
    X += list(np.linspace(zone, w / 2 - R, 3))
    X = np.array(X)
    ang = np.linspace(0, math.pi / 2, 5)[1:]
    S = L * np.r_[0, .018, .05, .10, np.linspace(.18, .82, 4 + n_s), .90, .95, .982, 1]
    G, zon = [], None
    for s in S:
        d = min(s, L - s)
        e = R - math.sqrt(max(0, R * R - max(0, R - d) ** 2))        # bord roulé
        t = 2 * s / L - 1
        a = np.clip(d / (.12 * L) - .35, 0, 1)
        haut = []
        for x in X:
            h = H / 2 - e + galbe * (1 - (2 * x / w) ** 2) * (1 - t ** 4) * a
            if abs(x) <= zone + 1e-6:
                u = (x + zone) / (2 * zone) * nf if nf else .5
                h += a * (creux * (abs(math.sin(math.pi * u)) ** .55 - 1) - joues * .5) - .012 * math.exp(-((x / (w * .22)) ** 2 + ((t + .15) / .5) ** 2))   # tassé par l'usage
            else:
                h += joues * a * math.sin(math.pi * min(1, (w / 2 - abs(x)) / (w / 2 - zone)))
            haut.append((x, h, s))
        x1, y1 = w / 2 - R, H / 2 - R
        kx = max(0.0, x1 + R - e)
        cote_d = [(min(kx, x1 + R * math.sin(b) - e * math.sin(b)), H / 2 - e - R * (1 - math.cos(b)), s) for b in ang]
        cote_g = [(-x, y, z) for x, y, z in cote_d[::-1]]
        bas = -H / 2 + e
        G.append(haut + cote_d + [(kx * .985, bas + .004, s), (0, bas, s), (-kx * .985, bas + .004, s)] + cote_g)
    G = np.array(G)
    n, m = G.shape[:2]
    P = np.asarray(c, float) + G.reshape(-1, 3) @ np.asarray(M).T
    F, mt = [], []
    nx = len(X)
    for i in range(n - 1):
        for j in range(m):
            F.append((i * m + j, i * m + (j + 1) % m, (i + 1) * m + (j + 1) % m, (i + 1) * m + j))
            mt.append(mat if j < nx - 1 and abs(X[j] + X[j + 1]) / 2 < zone and 2 <= i < n - 3 else bord)
    F += [tuple(range(m)), tuple(range((n - 1) * m, n * m))[::-1]]
    mt += [bord, bord]
    E.m(bord, niv).poser(P, F, plein=True, mat=mt)
    if creux:                                                         # passepoil cousu autour du panneau
        jx = [int(np.argmin(abs(X - k * zone))) for k in (-1, 1)]
        for j in jx:
            E.m(bord, 0).tube(P.reshape(n, m, 3)[3:n - 3, j] + np.asarray(M)[:, 1] * .003, .0032, 4)


def siege(E, p, large=0.48, dossier=0.58, incl=0.28, mat='skai', tete=False, pied=0.16, sens=1, ep=0.13, niv=1):
    """Siège dont le point d'assise (hanche) est p : assise et dossier rembourrés, glissières, molette, passepoils ; toile sur tubes pour les engins militaires."""
    x, y, z = p
    mil = mat == 'bache' or getattr(E, 'famille', '') == 'sovietique'
    noir = getattr(E, 'famille', '') == 'tout_terrain'
    m = 'bache' if mat == 'bache' else 'mousse' if noir or mil and mat == 'skai' else mat
    b = m
    Q = np.diag([1.0, 1.0, float(sens)])
    M = rx(-sens * 0.10) @ Q
    D = rx(sens * -incl) @ Q
    E.p('interieur', m, niv)
    simple = niv == 0 or large < .40
    k_ = max(1, round(large / .56)) if large > .62 else 1             # banquette : places cousues côte à côte
    lp = large / k_
    prof = min(.50, .95 * dossier)
    for i in range(k_):
        xi = x - large / 2 + lp * (i + .5)
        coussin(E, M, V(xi, y - 0.10, z + sens * 0.13) + M @ V(0, 0, -prof / 2), lp - (.004 if k_ > 1 else 0), prof, ep, m, b, creux=0 if mil or simple else .007, niv=niv, pas=.030 if noir else .042, galbe=.020 if not mil else .008, joues=.016 if not mil else .004)
        B = D @ np.array([[1, 0, 0], [0, 0, 1], [0, 1, 0]], float)     # épaisseur vers l'avant, longueur vers le haut
        coussin(E, B, V(xi, y - 0.06, z - sens * 0.10) + D @ V(0, .02, -ep / 2), lp - (.004 if k_ > 1 else 0), dossier - .02, ep * .85, m, b, creux=0 if mil or simple else .007, niv=niv, pas=.030 if noir else .042, galbe=.012, joues=.018 if not mil else .004)
    if tete:
        B = D @ np.array([[1, 0, 0], [0, 0, 1], [0, 1, 0]], float)
        o = V(x, y - 0.06, z - sens * 0.10)
        coussin(E, B, o + D @ V(0, dossier + .055, -ep / 2), large * .55, .16, .075, m, b, creux=0, niv=1, galbe=.010, joues=0)
        E.m('chrome', 0)
        for k in (-.07, .07):
            E.cyl(o + D @ V(k, dossier - .02, -ep / 2), o + D @ V(k, dossier + .08, -ep / 2), .006, n=8)
    if mil or noir:                                                   # armature en tube derrière le dossier
        o = V(x, y - 0.06, z - sens * 0.10)
        h = large / 2 - .03
        E.m('peinture' if mil else 'chassis', 1).tube([o + D @ V(a, b_, -ep - .004) for a, b_ in ((-h, -.10), (-h, dossier - .06), (-h + .05, dossier - .01), (h - .05, dossier - .01), (h, dossier - .06), (h, -.10))], .011, 7)
    if pied:
        E.m('chassis', 1).boite(V(x, y - .10 - ep / 2 - .018, z + sens * .13), (large * .90, .035, prof * .88), .006)
        E.m('chassis', 0)
        for k in (-0.36, 0.36):                                       # glissières : rail en U, patin, crans
            E.boite((x + k * large, y - 0.165 - pied, z + sens * 0.12), (0.040, 0.014, 0.50), 0.003)
            for f in (-.17, .17):
                E.boite((x + k * large, y - 0.165 - pied / 2, z + sens * (0.12 + f)), (0.022, pied, 0.045), 0.004)
        E.m('acier', 0).tube([(x - .12, y - .17, z + sens * .34), (x - .12, y - .185, z + sens * .40), (x + .12, y - .185, z + sens * .40), (x + .12, y - .17, z + sens * .34)], .005, 6)
        if not mil and large < .62:                                   # articulation et molette d'inclinaison
            for sg in (1, -1):
                q = V(x + sg * (large / 2 + .002), y - .075, z - sens * .13)
                E.m('plastique', 0).tour(q, q + (sg, 0, 0), [(0, .042), (.012, .040), (.016, .034), (.030, .030), (.034, .022), (.034, 0)], 16)


# --- volants ----------------------------------------------------------------
def volant(E, centre, r=0.20, incl=0.55, n=44, branches=2, mat='plastique', colonne=True, fin=None):
    """Volant : l'axe de rotation est celui de la colonne ; incl : angle du plan par rapport à la verticale."""
    f = getattr(E, 'famille', '')
    c = V(*centre)
    ax = V(0, math.sin(incl), -math.cos(incl))                       # vers le conducteur
    M = rx(incl)
    g = lambda a, b, h=0.0: c + M @ V(a, b, 0) + ax * h
    n = 60
    fin_ = f in ('classique', 'camion', 'sovietique')
    ej = .0105 if fin_ else .0145
    peau = 'ebonite' if fin_ or f == 'tout_terrain' else 'gaine'
    genre = getattr(E, 'volant_', None)
    if genre:
        peau, ej = planches.JANTE[genre]
        fin_ = peau == 'ebonite'
    if mat == 'plastique' and f in ('moderne', ''):
        mat = 'mousse'
    N_, K = 96, 14                                                    # jante : tore dont l'image se déroule, huit fois sur le tour
    G, uvs = [], [[[(8 * (i + a) / N_, (j + b) / K) for a, b in ((0, 0), (0, 1), (1, 1), (1, 0))] for j in range(K)] for i in range(N_)]
    for i in range(N_):
        t = 2 * math.pi * i / N_
        for j in range(K):
            q = 2 * math.pi * j / K
            e = ej * (1 + (.045 * math.cos(24 * t) * max(0, -math.cos(q)) if not fin_ else 0))
            G.append(g((r + e * math.cos(q)) * math.cos(t), (r + e * math.cos(q)) * math.sin(t), e * 1.08 * math.sin(q)))
    F = [(i * K + j, i * K + (j + 1) % K, (i + 1) % N_ * K + (j + 1) % K, (i + 1) % N_ * K + j) for i in range(N_) for j in range(K)]
    E.p('volant', peau, 1).poser(G, F, plein=True, uv=[q for L_ in uvs for q in L_])
    def large_(a0, a1, w0, w1, h0, h1, m, nv=1):                      # branche plate, bombée en travers
        G = []
        for t in np.linspace(0, 1, 6):
            p, w, h = V(*a0) + (V(*a1) - V(*a0)) * t, w0 + (w1 - w0) * t, h0 + (h1 - h0) * t * t
            d = (V(*a1) - V(*a0))
            d = V(-d[1], d[0]) / math.hypot(*d)
            G.append([g(*(p + d * w * k), h + e) for k, e in ((-1, -.006), (-.92, .001), (-.4, .005), (.4, .005), (.92, .001), (1, -.006))])
        E.m(m, nv).nappe(G, ref=c - ax, fin=False)
        E.nappe([[q[0] - ax * .002, q[-1] - ax * .002] for q in G], ref=c + ax, fin=False)
    rb = r - ej * .6
    if genre:
        E.emb_volant = (planches.branches(E, genre, g, c, ax, r, rb, M), M)
    elif f in ('moderne', ''):                                          # moyeu trapézoïdal nervuré, deux larges branches tombantes
        for s in (1, -1):
            large_((s * .05, -.012), (s * rb * .975, -rb * .16), .040, .030, .012, .0, mat)
            for k in range(5):
                e = -.024 + .012 * k
                E.m(mat, 0).tube([g(s * (.090 + (rb * .92 - .090) * t), -.016 - rb * .13 * t + e * (1 - .22 * t), .0185 - .012 * t * t) for t in (0, .4, .8)], .0016, 4)
        T = [(-.078, .046), (.078, .046), (.056, -.052), (-.056, -.052)]
        cg = np.mean(T, 0)
        A = [[g(*(cg + (V(*q) - cg) * k), h) for q in T + T[:1]] for k, h in ((1.0, .0), (1.0, .018), (.94, .025), (.5, .0275), (0.01, .028))]
        E.m(mat, 1).nappe(np.array(A), ref=c - ax * .2, fin=False)
        for k in range(8):
            y_ = .034 - .0105 * k
            w = np.interp(y_, (-.052, .046), (.056, .078)) - .010
            if abs(y_ + .003) > .017:
                E.m(mat, 0).tube([g(-w, y_, .0265), g(0, y_, .0285), g(w, y_, .0265)], .0016, 4)
        E.emb_volant = (g(0, -.002, .0285), M)
    elif f == 'classique':                                            # deux rayons fins, demi-cercle d'avertisseur chromé
        for s in (1, -1):
            for e in (-.007, .007):
                E.m('chrome', 1).tube([g(s * .03, e, .012), g(s * r * .5, e * .8, .008), g(s * rb, e * .5, 0)], .0038, 7)
        E.m('chrome', 0).tube([g(r * .62 * math.cos(t), r * .62 * math.sin(t), .016) for t in np.linspace(math.pi, 2 * math.pi, 17)], .0036, 7)
        E.m(mat, 1).tour(c - ax * .012, c + ax, [(0, .038), (.014, .040), (.026, .034), (.032, .020), (.033, 0)], 24)
        E.m('chrome', 0).tour(c + ax * .016, c + ax, [(0, .030), (.004, .029), (.0045, .026)], 24)
    else:                                                             # trois ou quatre branches d'acier, gros bouton d'avertisseur
        for a in np.radians((-14, 194, -58, -122) if f == 'camion' else (-12, 192, -90)):        # moitié haute libre : c'est la fenêtre des cadrans
            u = V(math.cos(a), math.sin(a))
            if f == 'tout_terrain':
                large_(u * .034, u * rb, .017, .013, .010, .0, mat)
            else:
                for e in (-.008, .008):
                    d = V(-u[1], u[0]) * e
                    E.m(mat, 1).tube([g(*(u * .03 + d), .012), g(*(u * r * .55 + d), .006), g(*(u * rb + d * .6), 0)], .0048, 7)
        E.m(mat, 1).tour(c - ax * .015, c + ax, [(0, .046), (.016, .048), (.028, .043), (.031, .034), (.031, .030)], 28)
        E.tour(c + ax * .012, c + ax, [(0, .028), (.020, .028), (.026, .022), (.028, 0)], 24)
        E.emb_volant = (g(0, 0, .0265), M)
    E.pivot('volant', c, ax)
    if colonne:
        pied = V(*fin) if fin is not None else c - ax * 0.42
        E.p('interieur', 'plastique', 1).cyl(c - ax * 0.03, pied, 0.022, 0.026, 12)
        E.tour(c - ax * .025, c - ax, [(0, .030), (.010, .038), (.100, .040), (.125, .034), (.130, .024)], 24)       # coquille de colonne
        for s, h, m in ((1, .0, 'plastique'), (-1, .0, 'plastique')):                                               # commodos coudés, bout strié
            o = c - ax * .055
            lc = min(1, (r / .20) ** 2)
            L_ = [o + M @ V(s * .035, 0, 0), o + M @ V(s * .10 * lc, .010, 0) + ax * .008, o + M @ V(s * .150 * lc, .014, 0) + ax * .012]
            E.m(m, 0).tube(L_, [.0055, .0048, .0052], 7)
            E.tour(L_[-1], L_[-1] + (L_[-1] - L_[-2]), [(-.030, .006), (-.028, .0085), (.004, .0085), (.008, .005), (.009, 0)], 10)
        k = c - ax * .085 + M @ V(-.046, -.020, 0)                    # antivol et clé
        d = M @ V(-1, -.3, 0)
        E.m('chrome', 0).tour(k, k + d, [(0, .015), (.016, .015), (.018, .011), (.018, 0)], 14)
        E.m('acier', 0).boite(k + d * .034, (.026, .020, .0025), .001)


# --- cadrans ----------------------------------------------------------------
CASES = {'vitesse': (0, .5, .5, 1), 'tours': (.5, .5, 1, 1), 'essence': (0, .25, .25, .5), 'temperature': (.25, .25, .5, .5), 'charge': (.5, .25, .75, .5), 'huile': (.75, .25, 1, .5), 'essence_ru': (0, 0, .25, .25), 'temperature_ru': (.25, 0, .5, .25), 'huile_ru': (.5, 0, .75, .25), 'horloge': (.75, 0, 1, .25)}


def cadran(E, c, r, incl, piece, a0=-2.2, long=0.82, couleur='marquage', face=None, jonc='chrome'):
    """Compteur : cuvette profonde, face graduée (planche de cadrans), aiguille à part avec son axe et sa position de repos, moyeu."""
    c = V(*c)
    M = rx(incl)
    n = M @ V(0, 0, -1)
    face = face or ('vitesse' if piece == 'a_vit' else 'tours' if piece == 'a_tr' else 'essence' if piece == 'a_ess' else 'temperature' if piece == 'a_temp' else 'charge')
    if getattr(E, 'famille', '') == 'sovietique' and face + '_ru' in CASES:
        face += '_ru'
    E.p('interieur', 'plastique', 0).tour(c, c + n, [(0.0, r), (0.014, r * 1.02)], 40)
    E.m(jonc, 0).tour(c, c + n, [(0.012, r * 1.02), (0.0165, r * 1.05), (0.0165, r * 1.10), (0.012, r * 1.14), (0.0, r * 1.15)], 40)
    x0, y0, x1, y1 = CASES.get(face) or planches.CASES2.get(face) or planches.CASES3[face]
    T = np.linspace(0, 2 * math.pi, 24, endpoint=False)               # disque : une seule face, image dans sa case
    P = [c + n * .0015 + M @ V(-r * math.cos(t), r * math.sin(t), 0) for t in T]
    E.m('cadran' if face in CASES else 'cadran2' if face in planches.CASES2 else 'symboles', 0).poser(P, [tuple(range(24))], ref=c - n, uv=[[((x0 + x1) / 2 + (x1 - x0) * .5 * math.cos(t), (y0 + y1) / 2 + (y1 - y0) * .5 * math.sin(t)) for t in T]])
    if piece:
        u = M @ V(-math.sin(a0), math.cos(a0), 0)
        w = np.cross(n, u)
        o = c + n * .006
        E.p(piece, couleur, 0).poser([o - u * r * .20 - w * r * .045, o - u * r * .20 + w * r * .045, o + w * r * .030, o + u * r * long + w * r * .008, o + u * r * long - w * r * .008, o - w * r * .030], [(0, 1, 2, 3, 4, 5)], ref=c - n)
        E.pivot(piece, o, n)
        E.p('interieur', 'plastique', 0).tour(o - n * .001, o + n, [(0, r * .13), (.003, r * .12), (.0045, r * .07), (.005, 0)], 12)


# --- boîte de vitesses, pédales ---------------------------------------------
def pommeau(E, p, axe, grille, r=.021, mat='plastique'):
    """Boule et sa grille de vitesses gravée en blanc."""
    p, axe = V(*p), V(*axe) / np.linalg.norm(axe)
    E.p('interieur', mat, 0).tour(p, p + axe, [(-.022, .008), (-.016, .011), (-.008, r * .86), (.004, r), (.014, r * .90), (.020, r * .68), (.0215, r * .60), (.0215, 0)], 20)
    if grille:
        X, Y = V(-1, 0, 0), np.cross(V(-1, 0, 0), axe) * -1
        o = p + axe * .0218
        h = r * .34
        L = [[(-h, 0), (h, 0)]] + [[(k * h, -h), (k * h, h)] for k in (-1, 0, 1)]
        for a, b in L:
            E.m('marquage', 0).tube([o + X * a[0] + Y * a[1], o + X * b[0] + Y * b[1]], .0009, 4)


def soufflet(E, p, axe, r0, r1, h, plis=5, mat='mousse'):
    """Soufflet en accordéon : plis réguliers qui se resserrent vers le haut, platine vissée."""
    p, axe = V(*p), V(*axe) / np.linalg.norm(axe)
    P = [(0, r0 * 1.18), (.006, r0 * 1.18), (.008, r0)]
    for k in range(plis):
        a, b = (k + .15) / plis, (k + .60) / plis
        ra, rb = r0 + (r1 - r0) * a, r0 + (r1 - r0) * b
        P += [(.008 + h * a, ra * 1.06), (.008 + h * (a + .20 / plis), ra * 1.08), (.008 + h * b, rb * .82), (.008 + h * (b + .12 / plis), rb * .82)]
    P += [(.008 + h, r1), (.012 + h, 0)]
    E.p('interieur', mat, 1).tour(p, p + axe, P, 20)
    for k in range(4):
        t = math.pi / 4 + math.pi / 2 * k
        q = p + V(r0 * 1.09 * math.cos(t), .006, r0 * 1.09 * math.sin(t))
        E.m('acier', 0).tour(q, q + axe, [(0, .0045), (.0025, .004), (.003, 0)], 8)


def levier(E, x, y, z, h=0.30):
    """Levier de vitesses coudé, soufflet, pommeau gravé ; en tout-terrain, leviers de boîte de transfert à boules rouge et jaune."""
    f = getattr(E, 'famille', '')
    E.p('interieur', 'mousse' if f == 'moderne' else 'chassis', 1).boite((x, y + .020, z + .02), (.19, .055, .30), .022)      # capot de boîte
    A = V(0, 1, -.16)
    b = V(x, y + .045, z + .02)
    soufflet(E, b, A, .052, .015, .075)
    P = [b + (0, .05, -.008), b + (0, h * .45, -.050), b + (0, h * .80, -.085), b + (0, h * .95, -.095)]
    E.m('chrome' if f != 'moderne' else 'plastique', 1).tube(P, [.0085, .0075, .0065, .006], 9)
    pommeau(E, P[-1] + (0, .012, -.002), A, True)
    if f in ('tout_terrain', 'sovietique', 'camion'):
        for k, (dx, m, hh) in enumerate(((-.085, 'feu_rouge', .24), (-.135, 'feu_orange', .17)) if f != 'camion' else ((-.095, 'feu_rouge', .18),)):
            q = V(x + dx, y + .02, z - .02 + .03 * k)
            soufflet(E, q, V(0, 1, -.1), .026, .009, .035, 3)
            E.m('chassis', 0).tube([q + (0, .03, 0), q + (0, hh * .8, -.02), q + (0, hh, -.026)], .006, 8)
            with uni(E):
                pommeau(E, q + (0, hh + .008, -.027), V(0, 1, -.1), False, .017, m)


def pedalier(E, x, y, z, haut, camion=False):
    """Trois pédales pendantes : bras coudé, patin de caoutchouc strié ; l'accélérateur long et étroit."""
    for k, (dx, w, l) in enumerate(((.10, .055, .055), (0.0, .060, .055), (-.115, .042, .15))):
        p = V(x + dx, y + (.03 if k < 2 else .0), z)
        T = rx(-.55 if k < 2 else -.75)
        E.p('interieur', 'mousse', 0).boite(p, (w, l, .014), .004, tourne=T)
        for j in range(4 if k < 2 else 8):
            E.boite(p + T @ V(0, (-.5 + (j + .5) / (4 if k < 2 else 8)) * l * .86, -.0085), (w * .84, .0045, .004), .0012, tourne=T)
        E.m('chassis', 0).tube([p + T @ V(0, 0, .010), p + (0, .06, .055), (x + dx, haut, z + .10)], .0075, 7)


# --- planches de bord ---------------------------------------------------------
def _balai(E, profil, large, z, y, mat, niv=1, plan=.05, n=15, chute=.012):
    """Profil (dz, dy) balayé sur la largeur ; la planche s'incurve vers l'avant aux deux bouts, joues fermées."""
    U = np.sin(np.linspace(-math.pi / 2, math.pi / 2, n))
    G = np.array([[(u * large / 2, y + dy - chute * u ** 4, z + dz + plan * abs(u) ** 4 * (1 if dz < .12 else .3)) for dz, dy in profil] for u in U])
    E.m(mat, niv).nappe(G, ref=(0, y - .1, z + .16), fin=False)
    for k in (0, -1):
        E.poser(G[k], [tuple(range(len(profil)))], ref=G[len(U) // 2].mean(0))
    return lambda x, dz=0.0: z + dz + plan * abs(2 * x / large) ** 4


def aerateur(E, p, l, h, n=5, M=None, droit=False):
    """Bouche d'air : cadre, fond noir, volets inclinés logés dedans."""
    p = V(*p)
    M = M if M is not None else np.eye(3)
    E.p('interieur', 'plastique', 0)
    for s in (1, -1):
        E.boite(p + M @ V(s * (l / 2 - .003), 0, 0), (.006, h, .024), .002, tourne=M)
        E.boite(p + M @ V(0, s * (h / 2 - .003), 0), (l - .010, .006, .024), .002, tourne=M)
    E.boite(p + M @ V(0, 0, .014), (l, h, .004), .001, tourne=M)
    for k in range(n):
        q = -.5 + (k + 1) / (n + 1)
        if droit:
            E.boite(p + M @ V(q * (l - .012), 0, .001), (.0022, h - .012, .016), .0006, tourne=M)
        else:
            E.boite(p + M @ V(0, q * (h - .012), .001), (l - .012, .0022, .016), .0006, tourne=M @ rx(.35))


def autoradio(E, p, M=None, face='chrome'):
    """Lecteur de cassettes de 1987. Pièces que le jeu anime : radio_ecran (éclairé en marche), radio_aig (glisse de 72 mm, de 87 à 108 MHz), radio_1 à radio_5 (la touche du canal s'enfonce de 3 mm), radio_vol (marche et volume, tourne)."""
    p = V(*p)
    M = M if M is not None else np.eye(3)
    n = M @ V(0, 0, -1)
    def B(x, y, d, m, h=.0, b=.001, piece='interieur'):               # x vers la droite du conducteur
        E.p(piece, m, 0).boite(p + M @ V(-x, y, 0) + n * h, d, b, tourne=M)
    B(0, 0, (.184, .054, .020), face, -.004)
    B(0, 0, (.178, .048, .020), 'plastique', .0)
    B(0, .0135, (.096, .0125, .004), 'chassis', .0105)                # trappe à cassette
    B(0, .0135, (.090, .0012, .005), 'chrome', .0115)
    B(0, -.0015, (.098, .0125, .004), 'chassis', .0100)
    x0, y0, x1, y1 = planches.CASES2['radio']                         # cadran de fréquences
    q = [p + M @ V(-a * .046, -.0015 + b * .0050, 0) + n * .0124 for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    E.p('radio_ecran', 'cadran2', 0).poser(q, [(0, 1, 2, 3)], ref=p - n, uv=[[(x0, y0), (x1, y0), (x1, y1), (x0, y1)]])
    E.pivot('radio_ecran', p + n * .0124, n)
    with uni(E):
        B(-.036, -.0015, (.0014, .0100, .0012), 'feu_rouge', .0132, .0002, 'radio_aig')
    E.pivot('radio_aig', p + M @ V(.036, -.0015, 0) + n * .0132, M @ V(-1, 0, 0))
    for k in range(5):
        B(-.038 + .019 * k, -.0165, (.0165, .0095, .010), 'chrome', .012, .0014, 'radio_%d' % (k + 1))
        B(-.038 + .019 * k, -.0165, (.0075, .0012, .0008), 'chassis', .0172, .0001, 'radio_%d' % (k + 1))
        E.pivot('radio_%d' % (k + 1), p + M @ V(.038 - .019 * k, -.0165, 0) + n * .012, n)
    for s in (1, -1):
        o = p + M @ V(s * .070, 0, 0) + n * .010                      # à gauche marche et volume, à droite recherche
        E.p('interieur', 'chrome', 0).tour(o, o + n, [(0, .0155), (.003, .015), (.004, .0125)], 20)
        nom = 'radio_vol' if s > 0 else 'interieur'
        E.p(nom, 'plastique', 0).tour(o, o + n, [(.003, .0128), (.012, .0122), (.013, .0105), (.016, .010), (.018, .008), (.0182, 0)], 24)
        E.m('marquage', 0).boite(o + n * .0184 + M @ V(0, .0045, 0), (.0014, .006, .0006), .0001, tourne=M)
        if s > 0:
            E.pivot('radio_vol', o, n)


def bouton(E, p, r=.009, mat='plastique', h=.016):
    p = V(*p)
    with uni(E) if mat.startswith('feu') else contextlib.nullcontext():
        E.p('interieur', mat, 0).tour(p, p + (0, .08, -1), [(0, r * .55), (h * .45, r * .55), (h * .5, r * .9), (h * .6, r), (h, r * .92), (h * 1.12, r * .6), (h * 1.15, 0)], 14)


def bascule(E, p, mat='acier'):
    """Interrupteur à levier : écrou, tige, boule."""
    p = V(*p)
    E.p('interieur', 'acier', 0).tour(p, p + (0, 0, -1), [(0, .0075), (.004, .0075), (.005, .005), (.006, 0)], 6)
    E.m(mat, 0).tour(p + (0, 0, -.004), p + (0, -.012, -.022), [(0, .0020), (.014, .0024), (.018, .0036), (.021, .0024), (.022, 0)], 8)


def plaquette(E, p, l, h, lignes=3):
    """Plaque de consignes en aluminium rivetée, lignes gravées."""
    p = V(*p)
    E.p('interieur', 'jante', 0).boite(p, (l, h, .0025), .0008)
    for k in range(lignes):
        E.m('chassis', 0).boite(p + (.04 * l * (k % 2), h * (.28 - .56 * k / max(1, lignes - 1)), -.0013), (l * (.74 - .12 * (k % 2)), h * .07, .0006), .0002)
    for a in (-1, 1):
        for b in (-1, 1):
            q = p + (a * l * .45, b * h * .40, 0)
            E.m('acier', 0).tour(q, q + (0, 0, -1), [(.001, .0025), (.0025, .002), (.003, 0)], 6)


def instruments(E, x, yc, z, incl, k=1.0, fond='jante', grand=.17, tr=True):
    """Combiné : deux grands cadrans, essence et température entre eux, témoins ; témoin de réserve à part."""
    r = .046 * k
    M = rx(incl)
    n = M @ V(0, 0, -1)
    o = V(x, yc, z)
    pt = lambda a, b, h=0.0: o + M @ V(a, b, 0) + n * h
    E.p('interieur', fond, 1).boite(pt(0, 0, -.006), (.320 * k, .106 * k, .010), .004, tourne=M)
    cadran(E, pt(.098 * k, .002), r, incl, 'a_vit')
    cadran(E, pt(-.098 * k, .002), r, incl, 'a_tr' if tr else None, face=None if tr else 'horloge')
    cadran(E, pt(0, .027 * k), .0235 * k, incl, 'a_ess', -.9)
    cadran(E, pt(0, -.030 * k), .0235 * k, incl, 'a_temp', -.9)
    q = pt(.035 * k, -.0015 * k, .001)                                   # réserve : seul témoin dont le jeu commande l'éclat
    E.p('t_res', 'feu_orange', 0).tour(q, q + n, [(0, .0045), (.002, .0040), (.003, 0)], 10)
    E.pivot('t_res', q)
    for j, m in enumerate(('feu_rouge', 'phare', 'feu_rouge')):
        q = pt((-.035, .036, -.036)[j] * k, (-.0015, -.049, -.049)[j] * k, .001)
        E.p('interieur', m, 0).tour(q, q + n, [(0, .0045), (.002, .0040), (.003, 0)], 10)


def planche(E, z, y, large, hanche, prof=0.30, haut=0.20, style='bois', cote=1, radio=True, simple=False, volant_=True, rv=0.20, incl=0.50, branches=2):
    """Planche de bord : z de sa face tournée vers les sièges, y de son dessus ; hanche : point d'assise du conducteur."""
    f = getattr(E, 'famille', '') or 'classique'
    x = hanche[0]
    radio = E.radio_ = bool(getattr(E, 'autoradio', radio))
    E.planche_ = (z, y, large, prof)
    # le regard du conducteur vers le centre du combiné traverse le volant entre le moyeu et le haut de la jante ; au besoin le combiné monte (lv) plutôt que le volant ne descende sur les cuisses
    dy, dz = {'moderne': (-.052, -.030), 'classique': (-.060, -.025), 'tout_terrain': (-.056, -.072)}.get(f, (-.080, -.010))
    mod = planches.MODELES.get(E.id) or (planches.SOV if f in ('camion', 'sovietique') else None)
    E.inventaire, E.preuve = [], planches.PREUVES.get(mod['f'].__name__) if mod else None
    if mod:
        dy, dz = mod['c']
        E.volant_ = mod['volant']
    E.courses = {'a_vit': (-2.2, 4.4, 180), 'a_tr': (-2.2, 4.4, 60), 'a_ess': (-.9, 1.8, 1), 'a_temp': (-.9, 1.8, 1)}
    oy, oz = hanche[1] + .64, hanche[2] - .03
    if E.id in ('citroen_2cv_van', 'chaimite', 'vw_beetle'):                       # cabines étroites : volant plus petit, un peu vers le milieu
        rv -= .022
        x -= math.copysign(.048 if E.id != 'chaimite' else .050, x)
    b_, zv = .56 * rv, min(z - .17, z - (.080 if E.id != 'citroen_2cv_van' else .110) - math.sin(incl) * (rv + .015))     # le haut de la jante reste à une main du combiné
    t_ = min(.92, (zv + math.sin(incl) * b_ - oz) / (z + dz - oz))
    yv, bas_ = oy + (y + dy - oy) * t_ - math.cos(incl) * b_, hanche[1] + max(.13 + (rv - .02) * math.cos(incl) * .35, .050 + rv * math.cos(incl))     # et le bas, au-dessus des cuisses
    lv = min(.15, max(0, (bas_ - yv) / t_))
    E.vise = (yv - hanche[1], lv)
    yv = max(yv + lv * t_, bas_ - .02)
    pente = max(0, (oy - y - dy - lv) / (z + dz - oz))                # plongée du regard : la casquette s'ouvre d'autant
    gauche = 1 if x >= 0 else -1
    bout = large / 2
    pas_ = -gauche * bout * .52                                       # milieu de la partie passager
    E.p('interieur')
    if mod:
        zf = planches.corps(E, mod, large, z, y, prof)
        P = planches.Poste(E, x, y, z, zf, gauche, bout, lv, pente, dy, dz)
        P.id, P.radio_ = E.id, E.radio_
        P.sol = min(hanche[1] - .22, y - .30)
        if hanche[1] - getattr(E, 'sol_', -9) < .80:
            P.sol = min(P.sol, E.sol_ - .02)
        mod['f'](P)
    elif f == 'moderne':
        dessus = [(prof, -.030), (prof * .55, -.002), (.05, .006), (.012, .004), (-.010, -.006), (-.018, -.020), (-.014, -.034), (.004, -.040)]
        zf = _balai(E, dessus, large, z, y, 'mousse')
        _balai(E, [(.004, -.040), (.008, -.046), (.010, -.098), (-.004, -.104), (-.008, -.116), (-.004, -.134), (.030, -.160), (.055, -haut)], large, z, y, 'plastique')
        a, b = x - gauche * .185, -gauche * (bout - .055)              # bandeau d'aluminium strié, coupé à la boîte à gants
        g0 = -gauche * .16
        for u, v in ((a, g0 + gauche * .004), (g0, b)):
            X = np.linspace(u, v, 6)
            for dy, h, m, e in ((-.071, .040, 'jante', .0), (-.058, .0035, 'plastique', .0035), (-.084, .0035, 'plastique', .0035)):
                E.p('interieur', m, 0 if e else 1).nappe([[(q, y + dy + h * k, zf(q, .006 - e - (.002 if abs(k) < .5 else 0))) for k in (-.5, -.42, .42, .5)] for q in X], ref=(0, y, z + .4), fin=False)
        s = V(-gauche * (bout * .46), y - .071, zf(bout * .46, .004))   # serrure
        E.m('chrome', 0).tour(s, s + (0, 0, -1), [(0, .013), (.006, .013), (.008, .010), (.008, 0)], 16)
        E.m('plastique', 0).boite(s + (0, 0, -.009), (.002, .010, .002), .0004)
        H = []                                                        # casquette du combiné
        for t in np.linspace(0, math.pi, 13):
            c_, s_ = math.copysign(abs(math.cos(t)) ** .5, math.cos(t)), math.sin(t) ** .42
            H.append([(x + .190 * c_ * k, y + lv - .110 + ((.130 + .05 * pente) * k) * s_, z + dz) for dz, k in ((.05 + lv, 1.0), (-.040, 1.02), (-.047, 1.0), (-.045, .955), (.0, .945))])
        E.p('interieur', 'mousse', 1).nappe(np.array(H), ref=(x, y + lv - .09, z), fin=False)
        E.m('plastique', 1).boite((x, y + lv - .114, z - .018), (.385, .016, .058), .005)
        if lv > .01:                                                  # combiné surélevé : son socle
            E.boite((x, y - .114 + lv / 2, z + .012), (.375, lv + .01, .06), .006)
        instruments(E, x, y + lv - .052, z - .022, .12)
        aerateur(E, (0, y + .006, z + .085), .19, .045, 11, rx(math.pi / 2 - .06), True)
        for s in (1, -1):                                             # aérateurs de bout, orientables
            q = V(s * (bout - .07), y - .072 if s != gauche else y - .125, zf(bout - .07, .002 if s != gauche else -.002))
            if abs(q[0] - x) > .22 or s != gauche:
                E.p('interieur', 'plastique', 0).tour(q, q + (0, 0, -1), [(0, .034), (.006, .034), (.008, .030), (.004, .028), (.004, 0)], 20)
                for k in (-.014, 0, .014):
                    E.boite(q + (0, k, -.008), (.050, .002, .010), .0006, tourne=rx(.3))
        yc = y - .150                                                 # commandes d'air, cendrier, autoradio, console
        E.p('interieur', 'plastique', 1).boite((0, yc, z + .006), (.30, .058, .045), .008)
        for s in (-1, 1):
            for k in (-.012, .004):
                E.m('chassis', 0).boite((s * .098, yc + k, z - .0172), (.076, .0045, .002), .0005)
                E.m('chrome', 0).boite((s * .098 + .018 * (1 if k > 0 else -1), yc + k, z - .022), (.007, .013, .012), .002)
        E.m('chrome', 0).boite((0, yc, z - .018), (.075, .034, .006), .0025)
        E.boite((0, yc + .010, z - .024), (.055, .004, .008), .0015)
        zc, h0 = z + .075, y - .182
        sol = min(hanche[1] - .22, h0 - .16)
        if hanche[1] - getattr(E, 'sol_', -9) < .80:
            sol = min(sol, E.sol_ - .02)
        E.m('plastique', 1).nappe([[(s * w, yy, zz) for w, yy, zz in ((.115, h0, z + .008), (.105, h0 - .075, z + .012), (.085, (h0 + sol) / 2 - .02, z - .015), (.080, sol + .035, z - .105))] for s in (-1, -.94, 0, .94, 1)], ref=(0, h0 - .1, z + .3), fin=False)
        for s in (1, -1):
            E.nappe([[(s * .115, h0, z + .008), (s * .115, h0, z + .16)], [(s * .105, h0 - .075, z + .012), (s * .105, h0 - .075, z + .16)], [(s * .085, (h0 + sol) / 2 - .02, z - .015), (s * .085, (h0 + sol) / 2 - .02, z + .16)], [(s * .080, sol + .035, z - .105), (s * .080, sol + .035, z + .16)]], ref=(0, h0 - .1, z + .06), fin=False)
        if radio:
            autoradio(E, (0, h0 - .036, z + .006), rx(.05))
        for k in range(4):
            bouton(E, (-.06 + .04 * k, h0 - .088, z + .004), .0075)
    elif f == 'classique':                                            # tôle peinte, bourrelet mince, petit combiné, tablette vide-poches
        zf = _balai(E, [(prof, -.02), (prof * .5, 0), (.03, .004), (-.006, -.004), (-.012, -.018), (-.004, -.032)], large, z, y, 'mousse', plan=.03)
        _balai(E, [(-.002, -.030), (.0, -.036), (.0, -.125), (.012, -.140), (.05, -.150)], large, z, y, 'peinture', plan=.03)
        H = [[(x + .165 * math.copysign(abs(math.cos(t)) ** .55, math.cos(t)) * k, y + lv - .115 + (.122 + .05 * pente) * math.sin(t) ** .5 * k, z + dz) for dz, k in ((.05 + lv, 1), (-.036, 1.02), (-.042, 1), (-.040, .95), (.0, .94))] for t in np.linspace(0, math.pi, 13)]
        E.p('interieur', 'plastique', 1).nappe(np.array(H), ref=(x, y + lv - .09, z), fin=False)
        E.boite((x, y + lv / 2 - .118, z - .012), (.335, .014 + lv, .052), .005)
        instruments(E, x, y + lv - .060, z - .020, .10, .86, 'chrome')
        E.p('interieur', 'jante', 0).nappe([[(q, y - .055 + k * .012, zf(q, -.003)) for k in (-1, 1)] for q in np.linspace(x - gauche * .18, -gauche * (bout - .05), 6)], ref=(0, y, z + .4), fin=False)
        E.m('peinture', 1).boite((pas_, y - .094, zf(pas_, -.001)), (.30, .052, .008), .004)
        E.m('chrome', 0).boite((pas_, y - .078, zf(pas_, -.010)), (.045, .009, .012), .003)
        if radio:
            autoradio(E, (0, y - .092, z - .004))
        for k in range(5):
            bouton(E, (x + (k - 2) * .045, y - .135, z + .0), .0085, 'plastique' if k != 1 else 'feu_rouge')
        E.p('interieur', 'plastique', 1).nappe([[(q, y - .215 + d, z + e) for d, e in ((.030, .0), (.0, .006), (-.002, .10), (.004, .17))] for q in np.linspace(-gauche * (bout - .03), x - gauche * .20, 5)], ref=(0, y - 1, z), fin=False)
        E.nappe([[(q, y - .222 + d, z + e) for d, e in ((.037, -.003), (.0, .0), (-.002, .17))] for q in np.linspace(-gauche * (bout - .03), x - gauche * .20, 5)], ref=(0, y + 1, z), fin=False)
        aerateur(E, (-gauche * (bout - .10), y - .175, z + .03), .10, .035, 4)
    elif f == 'tout_terrain':                                         # Land Rover : bourrelet supérieur, longue tablette, combiné en caisson, chauffage au tablier
        R = .030
        T = np.linspace(-.6, math.pi + .9, 12)
        zf = _balai(E, [(.045 + R * 1.5 * math.cos(t), -.018 + R * math.sin(t)) for t in T], large, z, y, 'mousse', plan=.0, chute=0)
        _balai(E, [(.05, -.040), (.052, -.115), (.0, -.120), (-.055, -.121), (-.062, -.113), (-.066, -.118), (-.060, -.130), (.05, -.134), (.09, -haut)], large, z, y, 'plastique', plan=.0, chute=0)
        _balai(E, [(-.050, -.106), (-.064, -.100), (-.076, -.108), (-.076, -.128), (-.062, -.138), (-.050, -.134)], large * .985, z, y, 'mousse', plan=.0, chute=0)
        E.p('interieur', 'plastique', 1).boite((x, y + lv / 2 - .058, z + .005), (.36, .125 + lv, .135), .016)
        P = planches.Poste(E, x, y, z, lambda q, dz=0.0: z + dz, gauche, bout, lv, pente, dy, dz)     # Series III : deux grands cadrans, jauges et témoins à gauche, vitesse à droite
        P.combine(.10, -.004)
        P.fond(.330, .112)
        P.ess_temp(-.078, 0, .050)
        P.cadran(.078, 0, .050, 'a_vit')
        P.temoin(0, .034, 'huile', .013)
        P.temoin(0, .012, 'route', .013)
        P.temoin(0, -.012, 'batterie', .013)
        P.reserve(0, -.034, .013)
        P.bouton(-.10, -.138, 'feux', h=.052)
        P.bouton(.10, -.138, 'essuie', h=.052)
        P.note('chauffage, poignée du passager')
        o = V(pas_, y - .062, z + .045)                                # poignée du passager
        E.m('chassis', 1).tube([o + (.13, 0, 0), o + (.12, .004, -.050), (o[0] + .10, o[1] + .006, o[2] - .062), (o[0] - .10, o[1] + .006, o[2] - .062), o + (-.12, .004, -.050), o + (-.13, 0, 0)], .009, 9)
        for s in (.13, -.13):
            E.m('acier', 0).tour(o + (s, 0, .003), o + (s, 0, -1), [(0, .018), (.004, .018), (.006, .011)], 12)
        E.m('chassis', 1).boite((pas_, y - haut - .02, z + .12), (.26, .17, .15), .014)       # chauffage Smiths et sa gaine
        aerateur(E, (pas_, y - haut - .02, z + .040), .18, .075, 6)
        E.m('chassis', 0).tube([(pas_ + gauche * .13, y - haut, z + .12), (0, y - haut + .02, z + .14), (x - gauche * .16, y - haut + .01, z + .13)], .020, 9)
        if radio:
            autoradio(E, (0, y - .165, z - .035))
    if volant_:
        volant(E, (x, yv, zv), rv, incl, branches=branches, fin=(x, min(yv - .06, y - haut * 0.8), z + 0.12))
    pedalier(E, x, hanche[1] - .17, z + min(.17, max(prof, .14) - .06), y - haut + .02, f in ('camion', 'sovietique'))


# --- raccord au pare-brise ---
def tablette(E):
    """Du dos de la planche au bas du pare-brise : tablette moussée, tôlée sur les engins militaires."""
    if not hasattr(E, 'planche_') or 'v_pb' not in E.L:
        return
    z, y, large, prof = E.planche_
    P = np.concatenate(E.L['v_pb'][0])
    G = []
    for u in np.linspace(-1, 1, 13):
        xp = u * np.abs(P[:, 0]).max() * .985
        q = P[np.abs(P[:, 0] - xp) < .16]
        if not len(q):
            return
        b = q[q[:, 1].argmin()]
        zb, yb = b[2], b[1]
        a = V(u * large / 2, y - .030 - .010 * u ** 4, z + prof * .8)
        if zb < a[2] - .02:
            a = V(u * large / 2, y - .012, min(z + .06, zb - .03))
        f = V(xp, yb - .022, zb - .012)
        G.append([a, a + (f - a) * (.45, .30 if yb > y + .05 else .5, .55), a + (f - a) * (.85, .8, .88), f])
    if hasattr(E, 'sol_'):                                            # tablier et repose-pieds : rien ne laisse voir le dehors sous la planche
        zt, so, w = z + max(prof, .14), E.sol_ - .006, large / 2 * 1.02
        E.p('interieur', 'moquette' if E.famille in ('moderne', 'classique') else 'plastique', 1).nappe([[(u * w, y - .05, zt), (u * w, so + .22, zt), (u * w, so + .06, zt - .05), (u * w, so, zt - .14), (u * w, so, E.hanche_[2] - .10)] for u in np.linspace(-1, 1, 7)], ref=(0, y - .2, zt + 9), fin=False)
        for sg in (1, -1):
            E.nappe([[(sg * w, y - .05, zt), (sg * w, y - .05, z + .02)], [(sg * w, so, zt), (sg * w, so, z + .02)]], ref=(sg * 9, y, z), fin=False)
    m = 'peinture' if E.famille in ('sovietique', 'camion') else 'mousse'
    E.p('interieur', m, 1).nappe(np.array(G), ref=(0, y - 3, z), fin=False)


# --- contre-portes ------------------------------------------------------------
def contre_portes(E, c, S):
    """Garniture des portières avant et arrière : accoudoir, poignée de tirage, manivelle de vitre, commande d'ouverture, vide-poches, haut-parleur."""
    f = getattr(E, 'famille', '')
    if not f or not c['sieges']:
        return
    h = c['sieges'][0]
    tablette(E)
    for ar in (False, True):
        for sg, cg in ((1, 'g'), (-1, 'd')):
            nom = 'porte_' + ('ar' if ar else 'av') + cg
            if nom not in E.L:
                continue
            P = np.concatenate(E.L[nom][0])
            z0, z1 = P[:, 2].min(), P[:, 2].max()
            zm = (z0 + z1) / 2
            if z1 - z0 > 1.6:
                continue
            def mur(z, y):                                            # face intérieure de la portière
                g = S.rayon((sg * .20, y, z), (sg, 0, 0))
                k = 0
                while g is not None and not g[2].startswith('porte') and k < 4:
                    g = S.rayon(g[0] + V(sg * .004, 0, 0), (sg, 0, 0))
                    k += 1
                return g[0][0] if g is not None and g[2] == nom else None
            y = h[1] + .02
            x0 = mur(zm, y)
            if x0 is None:
                continue
            px = lambda z, yy: (mur(z, yy) or x0)
            E.p(nom)
            tole = f in ('sovietique', 'camion', 'tout_terrain')
            lz = min(.36, (z1 - z0) * .42)
            if not tole:                                              # accoudoir moussé, relevé en poignée vers l'avant
                C = [(zm - lz * .62, .0, .045), (zm - lz * .55, .002, .062), (zm, .004, .066), (zm + lz * .35, .030, .060), (zm + lz * .62, .085, .045), (zm + lz * .70, .105, .020)]
                G = []
                for z, dy, e in C:
                    x_ = px(z, y + dy)
                    G.append([(x_ + sg * .004, y + dy + .024, z), (x_ - sg * e * .8, y + dy + .022, z), (x_ - sg * e, y + dy + .008, z), (x_ - sg * e, y + dy - .012, z), (x_ - sg * e * .7, y + dy - .030, z), (x_ + sg * .004, y + dy - .036, z)])
                E.m('mousse', 1).nappe(np.array(G), ref=(x0 + sg * .02, y, zm), fin=False)
                E.poser(G[0], [tuple(range(6))], ref=(x0, y, zm))
                yb = y - .20                                          # bande de moquette, vide-poches
                if mur(zm, yb) is not None:
                    E.m('plastique', 1).nappe([[(px(z, yb) - sg * e, yb + d, z) for d, e in ((.06, .004), (.055, .040), (-.045, .034), (-.055, .002))] for z in np.linspace(zm - lz * .5, zm + lz * .9, 5)], ref=(x0 + sg * .1, yb, zm), fin=False)
                    q = V(px(zm + lz * .78, yb + .02) - sg * .004, yb + .02, zm + lz * .55)
                for k in range(4):                                    # cannelures horizontales du panneau
                    yy = y + .06 + .028 * k
                    L = [V(px(z, yy) - sg * .002, yy, z) for z in np.linspace(z0 + .10, z1 - .10, 6) if mur(z, yy) is not None]
                    if len(L) > 3:
                        E.m('skai' if f == 'moderne' else 'garniture', 0).tube(L, .0045, 4)
            else:
                yy = y + .10
                for z in (zm - .10, zm + .10):
                    q = V(px(z, yy), yy, z)
                    E.m('acier', 0).tour(q, q + (-sg, 0, 0), [(0, .014), (.004, .013), (.006, .008)], 10)
                x_ = px(zm, yy)
                E.m('chassis', 1).tube([(x_, yy, zm - .10), (x_ - sg * .038, yy, zm - .085), (x_ - sg * .038, yy, zm + .085), (x_, yy, zm + .10)], .008, 8)
            q = V(px(zm + lz * .15, y - .075), y - .075, zm + lz * .25)     # manivelle
            if E.famille not in ('tout_terrain',) or c['id'] not in ('land_rover_s3', 'police_landrover', 'ambulance_landrover'):
                d = V(-sg, 0, 0)
                E.m('plastique' if not tole else 'chassis', 0).tour(q, q + d, [(0, .024), (.006, .024), (.012, .014), (.030, .012), (.034, 0)], 16)
                E.m('chrome' if f != 'sovietique' else 'acier', 0).tube([q + d * .026, q + d * .034 + (0, -.030, -.028), q + d * .036 + (0, -.052, -.048)], [.0075, .0060, .0060], 8)
                e = q + d * .036 + V(0, -.052, -.048)
                E.m('plastique', 0).tour(e, e + d, [(0, .008), (.004, .012), (.020, .013), (.028, .010), (.030, 0)], 12)
            q = V(px(zm + lz * .70, y + .15), y + .15, zm + lz * .55)        # commande d'ouverture et sa coquille
            E.m('chrome' if f != 'sovietique' else 'acier', 0).boite(q - (sg * .004, 0, 0), (.008, .040, .085), .003)
            E.m('plastique', 0).boite(q - (sg * .007, 0, 0), (.006, .030, .072), .003)
            E.m('chrome', 0).boite(q - (sg * .014, 0, .006), (.007, .012, .060), .003)
