# Les armes, pièce par pièce, aux cotes publiées (longueur totale, longueur du canon : table COTES, mm). Le reste des formes est DÉCLARÉ d'après les plans et photos publics.
import math
import chargeurs
from details_armes import detailler
from formes import Arme, conges, dome

COTES = {  # longueur totale, canon ; crosse déployée sauf mention
    'makarov': (161, 93), 'tt33': (195, 116), 'browning_hp': (197, 118), 'star_bm': (182, 99), 'm1911a1': (216, 127), 'p38': (216, 125), 'beretta_m9': (217, 125), 'webley_mk6': (286, 152),
    'akm': (880, 415), 'akms': (902, 415), 'type_56': (874, 414), 'ak74': (943, 415), 'vz_58': (845, 390), 'r4_galil': (1005, 460), 'r1_fal': (1090, 533), 'hk_g3a3': (1023, 450), 'm16a2': (1006, 508),
    'sks_45': (1020, 520), 'svd_dragunov': (1225, 620), 'm1_garand': (1100, 610), 'm1_carbine': (904, 457), 'bar_m1918': (1194, 610),
    'rpd': (1037, 520), 'pkm': (1173, 645), 'ss77': (1155, 550), 'mg42': (1220, 533), 'mg42_59': (1225, 565), 'm60': (1105, 560), 'dp28': (1270, 605), 'bren_mk2': (1158, 635),
    'uzi': (650, 260), 'fbp_m948': (807, 250), 'mat_49': (720, 228), 'skorpion_vz61': (517, 115), 'ppsh41': (843, 269), 'sten_mk2': (762, 196), 'mp40': (833, 251), 'thompson': (811, 267),
    'remington_870': (1060, 510), 'double_barrel_12ga': (1150, 711), 'sawed_off_12ga': (560, 300), 'm79': (731, 357),
    'hunting_bolt_308': (1110, 560), 'lee_enfield_no4': (1129, 640), 'smle_mk3': (1133, 640), 'kar98k': (1110, 600), 'gewehr_98': (1250, 740), 'mosin_m44': (1020, 520), 'mosin_m1891': (1306, 800), 'mosin_9130': (1232, 730),
    'rpg7': (950, 950), 'rpg_2': (950, 950), 'panzerfaust': (1045, 800), 'bazooka_m9': (1550, 1550), 'm72_law': (893, 893), 'carl_gustaf_m2': (1130, 1130), 'sa7_grail': (1440, 1440), 'm20_bazooka': (1524, 1524),
}


def lisser(P, fois=2):
    """Coins rabotés (Chaikin) d'une ligne ouverte."""
    for _ in range(fois):
        Q = [P[0]]
        for a, b in zip(P, P[1:]):
            Q += [(a[0] * 0.75 + b[0] * 0.25, a[1] * 0.75 + b[1] * 0.25), (a[0] * 0.25 + b[0] * 0.75, a[1] * 0.25 + b[1] * 0.75)]
        P = Q[:1] + Q[2:-2] + [P[-1]]
    return P


def detente(a, z, y, h, large=7.5):
    """Queue de détente courbe, plus épaisse en haut."""
    P = [(-4, 0), (-3.4, -0.25), (-2.2, -0.5), (0.4, -0.75), (4.6, -0.98), (6.4, -1.0), (6.6, -0.92), (3.8, -0.7), (2.4, -0.48), (2.6, -0.22), (4, 0)]
    c, a.conge = a.conge, False
    a.plaque([(z + u, y + v * h) for u, v in P], large, 0, 1.1)
    a.conge = c
    return a


def pontet(a, z0, z1, y0, prof=26, large=9):
    a.m('bruni').lame(lisser([(z0, y0), (z0 + 1, y0 - prof * 0.8), (z0 + 8, y0 - prof * 1.04), (z1 - 8, y0 - prof * 1.04), (z1 - 1, y0 - prof * 0.8), (z1, y0)]), large, 2.2)
    c = (z0 + z1) / 2
    return detente(a, c, y0 + 1, prof * 0.84)


def chargeur_courbe(a, z, y, h, prof, large, angle0, courbe, mat='bruni', nervures=3):
    """Chargeur en arc : profil balayé le long d'une ligne moyenne qui tourne."""
    a.dans('chargeur', mat)
    a.trajet = (chargeurs.arc(z, y, h, angle0, courbe), prof, large)
    av, ar, n = [], [], 9
    p, o = [z, y], math.radians(angle0)
    for i in range(n + 1):
        d = (math.sin(o), -math.cos(o))
        q = (math.cos(o), math.sin(o))
        av.append((p[0] + q[0] * prof / 2, p[1] + q[1] * prof / 2))
        ar.append((p[0] - q[0] * prof / 2, p[1] - q[1] * prof / 2))
        p = [p[0] + d[0] * h / n, p[1] + d[1] * h / n]
        o += math.radians(courbe) / n
    a.plaque(av + ar[::-1], large, 0, 2.2)
    e = lambda i, t: (av[i][0] * (1 - t) + ar[i][0] * t, av[i][1] * (1 - t) + ar[i][1] * t)
    for k in range(nervures):                                      # nervures embouties, larges, en relief des deux côtés
        t0, t1 = (k + 0.22) / nervures * 0.92 + 0.04, (k + 0.78) / nervures * 0.92 + 0.04
        a.plaque([e(i, t0) for i in range(2, n)] + [e(i, t1) for i in range(n - 1, 1, -1)], large + 2.6, 0, 1.2)
    a.plaque([(ar[i][0] - 2.2 * (i > 1), ar[i][1]) for i in range(n + 1)] + [e(i, 0.12) for i in range(n, -1, -1)], 9, 0, 1)      # arête dorsale
    b, c = av[-1], ar[-1]
    a.plaque([(c[0] - 2, c[1] + 1), (b[0] + 2, b[1] + 1), (b[0] + 1, b[1] - 5), (c[0] - 1, c[1] - 5)], large + 4, 0, 1.2)
    a.dans('corps')
    return a


def poignee(a, mat, z=0, y=22, h=92, prof=36, large=30, angle=14):
    s, c = math.sin(math.radians(angle)), math.cos(math.radians(angle))
    P = [(-prof / 2, 0), (-prof / 2 - 3, -14), (-prof / 2 + 1, -34), (-prof / 2 - 1, -h + 8), (-prof / 2 + 5, -h), (prof / 2 - 3, -h + 3), (prof / 2 - 2, -h * 0.6), (prof / 2 - 5, -h * 0.35), (prof / 2, 0)]
    return a.m(mat).plaque([(z + u * c + v * s, y + v * c - u * s) for u, v in P], large, 0, 9, 3)


def guidon(a, z, y, h=26, oreilles=True):
    """Guidon : embase en rampe, grain, oreilles galbées de part et d'autre."""
    a.m('bruni').plaque([(z - 12, y - 1), (z + 10, y - 1), (z + 8, y + h * 0.3), (z + 5, y + h * 0.45), (z - 5, y + h * 0.45), (z - 9, y + h * 0.3)], 13, 0, 1.4)
    a.barre((0, y + h * 0.4, z), (0, y + h, z), 1.4, 1.1, 10)
    if oreilles:
        for x in (-6, 6):
            a.plaque(lisser([(z - 7, y + h * 0.25), (z - 7, y + h * 0.7), (z - 5, y + h + 2), (z + 3, y + h + 3), (z + 6, y + h * 0.7), (z + 7, y + h * 0.25)], 1), 1.8, x, 0.5)
    return a


def anneau(a, nom, x, y, z, r=8):
    """Anneau de bretelle ; son centre est le point d'attache de la sangle."""
    a.m('bruni')
    t = [2 * math.pi * i / 10 for i in range(11)]
    a.tige([(x, y + r * 0.6 * math.sin(o), z + r * math.cos(o)) for o in t], 1.3, 6)
    a.points[nom] = (x, y, z)
    a.rayon_anneau = {**getattr(a, 'rayon_anneau', {}), nom: r}
    return a


def crosse_bois(a, z0, y0, butt, mat='noyer', h=62, chute=34, large=21, col=20, bride=True):
    """Crosse pleine avec sa plaque de couche ; z0 : raccord avec la boîte."""
    L = z0 - butt
    a.m(mat).fuseau(adoucir([(z0, y0, col, 15), (z0 - L * 0.16, y0 - 3, col - 1, 16), (z0 - L * 0.32, y0 - chute * 0.36, col + 3, 18), (z0 - L * 0.6, y0 - chute * 0.72, col + (h - col) * 0.38, large - 0.5), (butt + 7, y0 - chute, h * 0.98, large), (butt + 5, y0 - chute, h, large)]), 20, 2.6)
    if bride:
        a.m('bruni').fuseau([(butt + 5, y0 - chute, h + 0.5, large + 0.4), (butt + 1.5, y0 - chute, h + 0.5, large + 0.4), (butt, y0 - chute, h - 2, large - 1.5)], 20, 2.6)
    return a


def adoucir(S, pas=24.0):
    """Sections intermédiaires par interpolation cubique monotone (Fritsch-Carlson) : la crosse se galbe sans déborder du relevé ; les tronçons courts restent vifs."""
    n = len(S)
    if n < 3:
        return S
    h = [S[i + 1][0] - S[i][0] for i in range(n - 1)]
    K = []
    for c in range(1, len(S[0])):
        d = [(S[i + 1][c] - S[i][c]) / h[i] for i in range(n - 1)]
        K.append([d[0]] + [0.0 if d[i - 1] * d[i] <= 0 else 2 * d[i - 1] * d[i] / (d[i - 1] + d[i]) for i in range(1, n - 1)] + [d[-1]])
    Q = []
    for i in range(n - 1):
        k = max(1, min(4, math.ceil(abs(h[i]) / pas))) if abs(h[i]) > 16 else 1
        for j in range(k):
            t = j / k
            a, b, e, f = 2 * t ** 3 - 3 * t * t + 1, t ** 3 - 2 * t * t + t, 3 * t * t - 2 * t ** 3, t ** 3 - t * t
            Q.append((S[i][0] + h[i] * t,) + tuple(a * S[i][c + 1] + b * h[i] * m[i] + e * S[i + 1][c + 1] + f * h[i] * m[i + 1] for c, m in enumerate(K)))
    return Q + [S[-1]]


def taille(a, S, mat='noyer', cotes=20, carre=2.5):
    """Pièce de bois ou de plastique relevée sur un profil : [(z, haut, bas, demi-largeur), …]."""
    return a.m(mat).fuseau([(z, (h + b) / 2, (h - b) / 2, w) for z, h, b, w in adoucir(S)], cotes, carre)


def couche(a, z, haut, bas, w, ep=5):
    """Plaque de couche au bout de la crosse."""
    c, d = (haut + bas) / 2, (haut - bas) / 2
    return a.m('bruni').fuseau([(z, c, d + 0.5, w + 0.5), (z - ep + 1.5, c, d + 0.5, w + 0.5), (z - ep, c, d - 2, w - 1.5)], 20, 2.6)


# ---- armes de poing : z de la bouche = (longueur − arrière) ; dos et devant de la poignée relevés (z, y) de haut en bas
def pistolet(ident, h_canon=32, h_glissiere=22, large=24, dos=(), devant=(), garde=(20, 70, 26), plaquette='bakelite', arriere=42, mat='bruni', nu=0, bombe=(8, 2.4), cadre=14, stries=(8, 2.7), chien='ergot'):
    """nu : longueur de canon dégagé ; bombe : hauteur et exposant du dessus de la glissière ; cadre : recul du bout de la carcasse ; stries : nombre et pas."""
    L, C = COTES[ident]
    a = Arme(ident, bouche=(0, h_canon, L - arriere), ejection=(9, h_canon + 6, 34), chargeur=(0, -20, 2), lunette=(0, h_canon + 12, 0))
    b, m = -arriere, L - arriere
    ms = m - cadre if nu < 40 else m - nu - 2                        # bout de la carcasse
    y0, y1 = h_canon - h_glissiere * 0.5, h_canon + h_glissiere * 0.5
    w = large / 2
    a.course = min(48, C * 0.42)
    dos, devant = lisser(list(dos)), lisser(list(devant))
    a.m(mat).plaque([(b + 7, y0), (b + 1, y0 - 3)] + dos + devant[::-1] + [(garde[0] + 2, y0 - 12), (garde[1] - 2, y0 - 11), (ms - 9, y0 - 9.5), (ms - 1.5, y0 - 6), (ms, y0 - 2), (ms, y0)], large * 0.84, 0, 2.6)
    k = lambda P, y: next((p[0] + (q[0] - p[0]) * (y - p[1]) / (q[1] - p[1] or 1) for p, q in zip(P, P[1:]) if q[1] <= y <= p[1]), P[-1][0])
    ht = y0 - 9
    dedans = lambda P, d, b: [(k(P, ht) + d, ht)] + [(z + d, y) for z, y in P if ht - 2 > y > b + 3] + [(k(P, b) + d, b)]
    bas = min(y for _, y in dos)
    for x in (-1, 1):                                               # plaquettes, bord en retrait des sangles de la carcasse
        g = dedans(dos, 4.2, bas + 5) + dedans([(min(z, 17), y) for z, y in devant], -3.4, bas + 4)[::-1]
        a.plaquettes = g
        a.m(plaquette).plaque(lisser(g + g[:1], 1)[:-1], 8, x * (large * 0.42 + 0.6), 3.4, 5)
    z0, z1, p = garde
    a.m(mat).lame(lisser([(z0 - 3, y0 - 11 - p * 0.8), (z0 + 6, y0 - 11 - p * 1.03), (z1 - 18, y0 - 11 - p * 1.03), (z1 - 3, y0 - 11 - p * 0.84), (z1 + 1, y0 - 11 - p * 0.35), (z1 - 4, y0 - 8)], 3), 9.5, 3)
    c = z0 + (z1 - z0) * 0.5
    detente(a.m(mat), c + 2, y0 - 9, p * 0.84, 8)
    # glissière : flancs droits, dessus bombé, nez resserré
    S = dome(w, y0, y1 - bombe[0], y1, bombe[1])
    bout = m - nu if nu else m
    a.dans('culasse', mat).section(S, b, bout, 1.0, (0.93, 0.97), 0.10, 0, [(bout - 15, 1, 1)])
    a.creux(b - 2, m + 9, y0 - 0.4, y0 + 0.5, 3, w + 0.7).creux(b - 2, m + 9, y0 - 0.4, y0 + 0.5, 3, -w - 0.7)                          # joint avec la carcasse
    for i in range(stries[0]):                                      # stries d'armement
        for x in (-1, 1):
            a.creux(b + 7 + i * stries[1], b + 7 + (i + 0.5) * stries[1], y0 + 2.6, y1 - bombe[0] * 0.6, 2.2, x * (w + 0.35))
    if nu:                                                          # P38, Beretta : dessus ouvert, canon dégagé
        a.creux(24, bout + 9 if nu > 40 else bout - 26, y0 + 8.5, y1 + 9, large * 0.66)
        a.dans('corps', mat).canon(18, m, h_canon, 8.6 if nu > 40 else 7.6, 7.4 if nu > 40 else 7.0, 4.5, cotes=28)
        if nu > 40:
            a.tour([(bout + 1, 9), (bout + 2, 10.8), (bout + 9, 10.8), (bout + 12, 8.8)], h_canon).tour([(m - 14, 7.4), (m - 12.5, 9), (m - 2, 9), (m - 0.6, 7.6)], h_canon)
            a.trou((0, h_canon, m - 20), (0, h_canon, m + 5), 4.5)
    else:
        a.dans('culasse').trou((0, h_canon, m - 14), (0, h_canon, m + 5), 7.0, 22).dans('corps', 'acier_nu').canon(m - 26, m + (1.6 if ident != 'makarov' else 0.4), h_canon, 6.6, 6.4, 4.5, cotes=24)
        a.dans('culasse').creux(20, 50, h_canon + 1, y1 + 4, large * 0.72, large * 0.3)                                                 # fenêtre d'éjection, chambre au fond
        a.dans('corps', 'acier_nu').section(dome(w - 3.2, h_canon - 5, h_canon + 3, y1 - 1.4, 2.6), 23, 51, 0.6)
        a.m('noir').boite(20.5, 21.2, h_canon - 2, h_canon + 4, 9)
    a.dans('culasse', mat)
    if ident in ('m1911a1', 'star_bm'):                             # douille de canon et bouchon du ressort
        a.tour([(m - 3, 8.8), (m + 0.6, 8.8), (m + 1.2, 8)], h_canon, 0, 24).trou((0, h_canon, m - 14), (0, h_canon, m + 5), 6.7, 22)
        a.tour([(ms - 3, 6.4), (m - 1, 6.4), (m + 0.2, 5.4)], y0 + 3.4, 0, 20).trou((0, y0 + 3.4, m - 3), (0, y0 + 3.4, m + 5), 2.6)
    elif not nu:
        a.dans('corps').tour([(ms - 6, 4.6), (ms + 1.2, 4.6), (ms + 1.8, 3.8)], y0 - 3.4, 0, 16).dans('culasse')
        a.tour([(m - 9, 4.4), (m + 0.5, 4.4), (m + 0.9, 3.4)], y0 + 4, 0, 16)
    # organes de visée : hausse en queue d'aronde à cran, guidon en rampe
    a.m(mat).plaque([(b + 7, y1 - 1.6), (b + 19, y1 - 1.6), (b + 17.5, y1 + 2.2), (b + 13, y1 + 4), (b + 8.5, y1 + 4)], 14, 0, 0.7).creux(b + 5, b + 22, y1 + 1.6, y1 + 7, 3)
    zg = m - 16 if not nu or nu < 40 else m - 13
    if nu > 40:
        a.dans('corps')
    if 0 < nu < 40:
        zg = bout - 14
    g0 = h_canon + 6 if nu > 40 else y1 - 1.5
    a.plaque([(zg, g0), (zg + 12, g0), (zg + 10, y1 + 1.6), (zg + 7, y1 + 3.6), (zg + 4, y1 + 3.6)], 3, 0, 0.6)
    a.dans('corps')
    # chien
    if chien == 'anneau':
        a.m(mat).barre((-3.4, y0 + 13, b - 4), (3.4, y0 + 13, b - 4), 6, cotes=22).trou((-9, y0 + 13, b - 4), (9, y0 + 13, b - 4), 2.7)
        a.plaque([(b + 7, y0 - 2), (b - 4, y0 + 8), (b, y0 + 15), (b + 8, y0 + 8)], 6.6, 0, 0.8)
    elif chien:
        a.m(mat).plaque(lisser([(b + 8, y0 - 2), (b + 1, y0 + 7), (b - 7, y0 + 11.5), (b - 11, y0 + 14.5), (b - 11, y0 + 17.4), (b - 4, y0 + 17), (b + 3, y0 + 14), (b + 9, y0 + 5)], 1), 7.4, 0, 1.2)
    r0, r1, f0, f1 = k(dos, -14), k(dos, bas), k(devant, -14), k(devant, devant[-1][1])
    u, v = (r0 + f0 + 1) / 2, (r1 + f1 + 1) / 2                     # milieu du chargeur, en haut puis en bas
    q = max(chargeurs.LONG[chargeurs.ARMES[ident][0]] + 3.6, 0)
    e = q / 2 / math.cos(math.atan2(u - v, -12 - bas))
    a.trajet = (chargeurs.droit(u, -12, v, bas), q, large * 0.62)
    a.dans('chargeur', 'bruni').plaque([(u - e, -12), (v - e, bas), (v + e, bas), (u + e, -12)], large * 0.62, 0, 1)
    a.plaque([(r1 + 2, bas + 0.5), (r1 + 2, bas - 3.6), (f1 + 3.4, bas - 4.6), (f1 + 2.4, bas + 0.5)], large * 0.78, 0, 1.4)
    a.dans('corps', mat)
    if ident in ('m1911a1', 'star_bm'):                             # pédale de sûreté en queue de castor, dos de poignée strié
        if ident == 'm1911a1':
            a.plaque(lisser([(b + 6, y0 - 1), (b - 4, y0 - 0.5), (b - 9, y0 - 4), (b - 4, y0 - 8), (b + 9, y0 - 13), (b + 20, y0 - 24), (b + 26, y0 - 22), (b + 22, y0 - 4)], 1), 9, 0, 1.6)
        else:
            a.plaque([(b + 6, y0 - 1), (b - 5, y0 - 2), (b - 6, y0 - 5), (b + 12, y0 - 10)], 12, 0, 1.6)
        for q in range(7):
            v = bas + 8 + q * 3
            a.boite(k(dos, v) - 0.7, k(dos, v) + 3, v, v + 1.4, 9, 0, 0.3)
    z = k(dos, bas) + 2                                             # anneau de dragonne
    x = {'makarov': -large * 0.42, 'p38': -large * 0.42, 'tt33': -large * 0.42, 'browning_hp': -large * 0.42}.get(ident, 0)
    if x:
        a.tige([(x, bas + 9, z + 1), (x - 3.4, bas + 9, z), (x - 4, bas + 5, z - 0.5), (x - 3.4, bas + 1, z), (x, bas + 1, z + 1)], 1.2, 8)
    else:
        a.tige([(-4.5, bas + 2, z + 1), (-4.5, bas - 2, z - 4), (4.5, bas - 2, z - 4), (4.5, bas + 2, z + 1)], 1.3, 8)
    return a


def webley_mk6():
    L, C = COTES['webley_mk6']
    m, h = L - 62, 42
    a = Arme('webley_mk6', bouche=(0, h, m), ejection=(0, h, 30), chargeur=(0, h - 10, 38))
    a.verrou = 3
    zc, hb = m - C, h - 13
    octo = [(9.2 * math.cos(math.pi / 8 + math.pi / 4 * i), h + 9.2 * math.sin(math.pi / 8 + math.pi / 4 * i)) for i in range(8)]
    a.m('bruni').section(octo, zc - 2, m, 0.9, (0.9, 0.9)).trou((0, h, m - 25), (0, h, m + 4), 5.8, 20)                                    # canon octogonal
    a.plaque([(zc - 4, h - 2), (m - 26, h - 5), (m - 34, h - 12), (zc + 6, h - 25), (zc - 4, h - 27)], 12.5, 0, 4)                        # logement de l'extracteur
    a.plaque([(zc - 4, h + 6), (m - 2, h + 6), (m - 3, h + 11.4), (zc - 4, h + 12)], 6, 0, 0.8)                                            # bande de visée
    a.plaque([(zc + 6, h + 13), (-30, h + 14), (-36, h + 9), (-30, h + 6), (10, h + 9), (zc + 6, h + 8)], 15, 0, 2)                        # pontet supérieur
    a.plaque(lisser([(14, h + 10), (-24, h + 11), (-34, h + 4), (-39, h - 8), (-30, h - 30), (10, h - 40), (zc + 2, h - 38), (zc + 8, h - 28), (zc + 2, h - 35), (14, h - 35)], 1), 17, 0, 2.4)
    a.barre((-9.6, h - 29, zc + 1), (9.6, h - 29, zc + 1), 5.4, cotes=20)                                                                  # charnière
    a.dans('chargeur').tour([(17, 19.5), (18.2, 21.5), (zc - 7, 21.5), (zc - 4.5, 19)], hb, 0, 36)
    for k in range(6):
        o = math.pi / 3 * k
        a.trou((13 * math.cos(o), hb + 13 * math.sin(o), 30), (13 * math.cos(o), hb + 13 * math.sin(o), zc), 5.7, 16)
        o += math.pi / 6
        a.coupe(lambda s: s.tour([(33, 1), (37, 5), (zc, 5.4)], hb + 24.4 * math.sin(o), 24.4 * math.cos(o), 14))                         # cannelures
        a.creux(20.4, 24, hb + 20.4 * math.sin(o) - 1.6, hb + 20.4 * math.sin(o) + 1.6, 4, 20.4 * math.cos(o))
    P = lisser([(-34, h - 20), (-44, h - 34), (-42, h - 52), (-52, h - 84), (-64, h - 106), (-58, h - 116), (-28, h - 118), (-24, h - 104), (-18, h - 70), (-8, h - 44), (2, h - 34)], 1)
    a.dans('corps', 'bruni').plaque(P, 15, 0, 2)
    a.m('bakelite_quad').plaque([(z * 0.93 - 2.4, y * 0.96 + 0.3) for z, y in P[2:-2]], 29, 0, 8, 3)
    pontet(a, 2, 46, h - 37, 25, 8)
    a.m('bruni').plaque(lisser([(-28, h + 2), (-38, h + 8), (-50, h + 16), (-55, h + 20), (-54, h + 23), (-44, h + 21), (-34, h + 14), (-26, h + 12)], 1), 7.4, 0, 1.2)
    a.plaque([(m - 22, h + 10), (m - 4, h + 10), (m - 6, h + 19), (m - 10, h + 20)], 2.6, 0, 0.5).boite(-33, -24, h + 12, h + 18, 13, 0, 0.8).creux(-36, -20, h + 15.4, h + 20, 3)
    a.barre((-10, h + 4, -27), (10, h + 4, -27), 4, cotes=16)
    return anneau(a, 'anneau_ar', 0, h - 122, -48, 7)


# ---- famille Kalachnikov
def ak(ident, crosse='bois', garde='stratifie', chargeur='bruni', arc=(120, 6, 178, 50, 61), cache='pente', calibre=3.9, gal=False, butt=(57, -42)):
    L, C = COTES[ident]
    y = 62
    m = 697 if gal else 648 if cache == 'frein' else 585
    but = m - L
    a = Arme(ident, bouche=(0, y, m), ejection=(17, y + 4, 40), chargeur=(0, 15, 122), levier=(22, y + 2, 62), lunette=(-20, y + 34, 38))
    a.course = 95
    a.m('bruni').plaque([(-44, 24), (150, 24), (152, 40), (152, y + 8), (-42, y + 8), (-46, y - 8)], 31, 0, 1.6)                       # carter
    a.plaque([(-44, y + 7), (136, y + 7), (136, y + 25), (128, y + 28), (-26, y + 27), (-38, y + 20)], 33, 0, 9, 3)                      # couvercle
    for z in range(-14, 116, 17):
        a.boite(z, z + 5, y + 10, y + 28.4, 33.4, 0, 6)
    a.m('noir').boite(26, 78, y - 2, y + 9, 1, 15.6, 0.2)
    a.m('bruni').plaque([(-4, y - 7), (4, y - 2), (24, y - 3), (92, y - 13), (96, y - 18), (92, y - 23), (60, y - 21), (8, y - 19), (-3, y - 15)], 2.4, 17.2, 0.8)                                                 # sélecteur
    a.boite(150, 180, 36, y + 12, 26).plaque([(136, y + 10), (182, y + 10), (182, y + 30), (170, y + 34), (136, y + 26)], 20)              # bloc de hausse
    if not gal:
        a.plaque([(168, y + 32), (228, y + 29), (228, y + 32), (168, y + 38)], 13).boite(214, 224, y + 28, y + 38, 18)
    a.canon(150, m - (0 if cache else 2), y, 10, 7.4, calibre)
    zg, zh = 180, 380 if gal else 362 if cache == '' else 330                 # garde-main, relevé
    zz = 462 if gal else 446                                                # prise de gaz
    a.m(garde).fuseau([(zg, y - 12, 19, 18), (zg + 6, y - 13, 24, 23), (zg + 70, y - 14, 26, 24.5), (zh - 14, y - 12, 23.5, 22), (zh, y - 11, 18, 18)], 18, 2.8)
    a.fuseau([(zg + 34, y + 21, 11, 14), (zg + 38, y + 22, 12.5, 16), (zh - 16, y + 21, 12, 15.5), (zh - 12, y + 20, 10, 12)], 16, 2.6)
    a.m('noir')
    for z in range(zg + 52, zh - 40, 34):
        a.boite(z, z + 18, y + 18, y + 22, 33, 0, 1)
    a.m('bruni').tour([(176, 11), (zg + 40, 11)], y + 21).tour([(zh - 12, 10), (zz - 14, 10), (zz - 12, 8)], y + 20).boite(zh, zh + 12, y - 14, y + 24, 27)
    a.plaque([(zz - 14, y - 9), (zz + 14, y - 9), (zz + 14, y + 9), (zz - 2, y + 30), (zz - 22, y + 30), (zz - 22, y + 12)], 17)              # prise de gaz
    zf = zz - 4 if gal else m - 95 if cache == 'frein' else m - 28
    if gal:                                                         # guidon porté par la prise de gaz ; œilleton sur le couvercle
        a.plaque([(zf - 12, y + 24), (zf + 12, y + 24), (zf + 9, y + 60), (zf - 7, y + 60)], 15, 0, 2).tour([(zf - 6, 11), (zf + 6, 11)], y + 58).m('noir').tour([(zf - 6.4, 9), (zf + 6.4, 9)], y + 58).m('bruni')
        a.boite(-14, 12, y + 26, y + 40, 22, 0, 3).plaque([(-10, y + 38), (4, y + 38), (0, y + 58), (-8, y + 58)], 14, 0, 2)
    else:
        a.plaque([(zf - 13, y - 13), (zf + 13, y - 13), (zf + 11, y + 12), (zf + 6, y + 36), (zf - 7, y + 36), (zf - 10, y + 12)], 17).tour([(zf - 7, 9), (zf - 6, 10), (zf + 6, 10), (zf + 7, 9)], y + 42)
        a.m('noir').tour([(zf - 7.3, 8), (zf + 7.3, 8)], y + 42).m('bruni')
    a.barre((0, y + 34, zf), (0, y + 47, zf), 1.2, cotes=10).barre((0, y + 32, zf), (0, y + 37, zf), 2.6, cotes=14)
    if not gal:
        a.trou((-15, y + 25, zf), (15, y + 25, zf), 4.6).trou((0, y + 40, zf), (0, y + 60, zf), 3)                                    # porte-guidon évidé, passage de la clé
        a.plaque([(zf - 12, y - 11), (zf + 10, y - 11), (zf + 8, y - 20), (zf - 6, y - 20)], 9, 0, 1.2)                               # tenon de baïonnette
        a.creux(174, 230, y + 33.5, y + 40, 2.4).plaque([(210, y + 34), (222, y + 33), (222, y + 38.5), (210, y + 39.5)], 19, 0, 1.4)  # rainure et curseur de hausse
        for z in (zh + 22, zh + 34, zh + 46):                       # évents du tube d'emprunt
            for x in (-1, 1):
                a.trou((0, y + 20, z), (x * 14, y + 24, z), 2.3)
        a.barre((-10, y - 2, zz + 4), (10, y - 2, zz + 4), 2.6, cotes=12).tour([(zz + 14, 9.8), (zz + 18, 9.8), (zz + 24, 8)], y)
        a.tour([(m - 26, 2), (m - 25, 3.2), (m - 15, 3.2), (m - 14, 2)], y - 14, 0, 12)                                                 # tête de baguette
    a.boite(zh - 1, zh + 13, y - 17, y + 6, 30, 0, 3).plaque([(zh + 2, y + 4), (zh + 10, y + 4), (zh + 22, y - 2), (zh + 20, y - 6), (zh + 4, y - 4)], 3, 15.4, 0.8)   # embouchoir et son verrou
    a.plaque([(-48, y - 6), (-40, y - 6), (-40, y + 24), (-46, y + 22)], 29, 0, 3).plaque([(-52, y + 10), (-42, y + 8), (-42, y + 18), (-50, y + 18)], 12, 0, 2)          # tenon arrière, poussoir du couvercle
    a.m('acier_nu').tour([(zh, 2), (m - 18, 2)], y - 14, 0, 6)                                                                          # baguette
    a.m('bruni')
    if cache == 'pente':
        a.plaque([(m - 24, y - 10), (m - 10, y - 10), (m + 2, y - 7), (m - 8, y + 10), (m - 24, y + 10)], 19, 0, 7, 3)
    elif cache == 'frein':
        a.tour([(m - 82, 11), (m - 80, 12.5), (m - 26, 12.5), (m - 24, 9), (m - 16, 9), (m - 14, 12.5), (m, 12.5)], y)
    elif cache == 'cage':
        a.canon(m - 44, m, y, 11, 11, 6)
        a.m('noir')
        for k in range(5):
            o = math.pi * 2 * k / 5
            a.boite(m - 34, m - 8, y + 10 * math.sin(o), y + 11.4 * math.sin(o) + 0.1, 3, 11 * math.cos(o), 0.2)
    if crosse == 'bois':
        h, b = butt
        t = lambda k: (h * k + 56 * (1 - k), b * k + 24 * (1 - k))
        taille(a, [(-42, 58, 24, 15), (-75, 54, 21, 16), (-110, 53, 13, 17), (-190, t(0.72)[0], t(0.6)[1], 19), (but + 6, h, b, 20)], garde, carre=2.7)
        couche(a, but + 6, h, b, 20)
    elif crosse == 'pliante':                                       # AKMS : deux longerons d'acier
        for x in (-1, 1):
            a.m('bruni').plaque([(-32, 30), (-26, 42), (but + 22, y - 34), (but + 16, y - 48)], 4, x * 19, 1)
        a.plaque([(but, y - 92), (but + 9, y - 96), (but + 22, y - 40), (but + 16, y - 12), (but, y - 10)], 38, 0, 5)
    else:                                                           # Galil : tubes repliables
        for h0, h1 in ((y - 6, y - 8), (y - 34, y - 100)):
            a.m('bruni').tige([(0, h0, -40), (0, h0, -80), (0, h1, but + 12)], 7.5 if h0 > 40 else 6)
        a.m('polymere').plaque([(but, y - 116), (but + 13, y - 112), (but + 15, y + 2), (but, y + 4)], 30, 0, 5)
        a.m('bruni').plaque([(-44, 26), (-56, 26), (-56, y + 6), (-44, y + 6)], 26)
    poignee(a, 'bakelite' if garde in ('stratifie',) else 'polymere' if gal else garde, 2, 26, 104, 37, 29, 21)
    pontet(a, 20, 76, 24, 34)
    a.m('bruni').lame([(76, 16), (84, 4), (80, -4)], 14, 2.5)
    a.dans('culasse').boite(26, 78, y - 1, y + 8.4, 12, 9.5, 1).m('acier_nu').barre((15, y + 2, 62), (34, y + 4, 60), 4.5, 5.5)
    if gal:
        a.barre((30, y + 2, 60), (32, y + 24, 58), 4, 4.5)
    z, o, hc, courbe, prof = arc
    chargeur_courbe(a, z, 32, hc, prof, 25, o, courbe, chargeur, 3)
    if gal:                                                          # bipied replié et poignée de transport
        a.m('bruni').tige([(0, y + 28, 128), (14, y + 44, 136), (14, y + 46, 200), (0, y + 30, 206)], 4)
        for x in (-9, 9):
            a.tige([(x, y - 14, zz), (x, y - 44, zg + 20)], 4)
    anneau(a, 'anneau_av', -16, y - 14, zz if not gal else zh + 6, 9)
    return anneau(a, 'anneau_ar', -14, y - 30 if crosse != 'bois' else butt[1] + 8, but + 62 if crosse == 'bois' else -48, 9)


def vz_58():
    L, C = COTES['vz_58']
    y, but = 60, -280
    m = but + L
    a = Arme('vz_58', bouche=(0, y, m), ejection=(8, y + 20, 62), chargeur=(0, 14, 122), levier=(20, y + 10, 82), lunette=(-20, y + 28, 42))
    a.course = 90
    a.m('phosphate').plaque([(-44, 28), (166, 26), (170, 40), (170, y + 16), (-30, y + 16), (-46, y + 6)], 31, 0, 2).plaque([(-46, y + 6), (150, y + 12), (150, y + 31), (-36, y + 31), (-46, y + 22)], 28, 0, 6)
    a.canon(160, m, y, 9.5, 7.2).tour([(m - 62, 9), (m - 60, 10), (m - 2, 10), (m, 8)], y).tour([(170, 8), (330, 8)], y + 20)
    a.m('bakelite').fuseau([(172, y - 12, 18, 20), (178, y - 12, 22, 22), (310, y - 9, 18, 20), (318, y - 8, 15, 16)], 18, 3).fuseau([(172, y + 20, 13, 15), (318, y + 19, 12, 14)], 16, 2.6)
    a.m('phosphate').boite(162, 192, y + 10, y + 31, 24).plaque([(318, y - 22), (336, y - 22), (352, y - 8), (350, y + 16), (334, y + 32), (318, y + 32)], 20)
    a.m('bruni').plaque([(m - 34, y - 11), (m - 8, y - 11), (m - 8, y + 11), (m - 16, y + 24), (m - 14, y + 46), (m - 28, y + 46), (m - 30, y + 22), (m - 62, y + 8)], 17)
    a.m('bruni').plaque([(118, y + 26), (176, y + 28), (176, y + 33), (118, y + 37)], 14)
    taille(a, [(-40, 74, 34, 14), (-80, 66, 22, 16), (-130, 59, 0, 17), (-190, 49, -42, 18), (-230, 42, -62, 19), (but + 6, 36, -72, 19)], 'bakelite', carre=2.7)
    couche(a, but + 6, 36, -72, 19)
    a.m('bakelite').plaque([(-22, 30), (28, 30), (22, 6), (8, -18), (8, -56), (-34, -56), (-22, -20)], 28, 0, 8, 3)
    pontet(a, 32, 82, 28, 29)
    a.dans('culasse', 'acier_nu').plaque([(38, y + 15), (100, y + 15), (100, y + 25), (38, y + 25)], 29, 0, 4).barre((10, y + 16, 86), (32, y + 18, 86), 4)
    chargeur_courbe(a, 120, 32, 196, 60, 25, 10, 50, 'phosphate', 1)
    anneau(a, 'anneau_av', -14, y - 8, 340)
    return anneau(a, 'anneau_ar', -12, -34, but + 96)


# ---- fusils de combat occidentaux
def r1_fal():
    L, C = COTES['r1_fal']
    y, but = 66, -320
    m = but + L
    a = Arme('r1_fal', bouche=(0, y, m), ejection=(17, y, 74), chargeur=(0, 10, 152), levier=(-18, y + 14, 160), lunette=(0, y + 26, 60))
    a.course = 90
    a.m('phosphate').plaque([(-54, 34), (-14, 18), (20, 11), (104, 11), (118, 28), (196, 30), (200, y - 10), (200, y + 14), (-38, y + 10), (-56, y - 10)], 30, 0, 2).plaque([(-46, y + 6), (160, y + 13), (160, y + 26), (-24, y + 22), (-44, y + 14)], 26, 0, 8, 3)
    a.m('noir').boite(52, 112, y - 10, y + 8, 1, 14.8, 0.3)
    a.m('phosphate').canon(196, m - 2, y, 11, 8, 3.9).tour([(200, 8), (500, 8), (512, 5)], y + 22).plaque([(196, y - 34), (240, y - 30), (240, y + 26), (196, y + 26)], 28, 0, 3)
    a.tour([(m - 92, 9), (m - 90, 11), (m - 4, 11), (m, 9)], y)
    a.m('noir')
    for k in range(3):
        a.boite(m - 70 + k * 20, m - 60 + k * 20, y - 3, y + 3, 22.4, 0, 1)
    taille(a, [(240, y + 25, y - 26, 20), (248, y + 28, y - 29, 23), (478, y + 29, y - 18, 20), (486, y + 26, y - 12, 16)], 'olive', carre=3.2)
    a.m('noir')
    for z in range(300, 450, 48):
        a.boite(z, z + 26, y + 14, y + 20, 45.2 - (z - 240) * 0.024, 0, 2)
    a.m('phosphate').boite(486, 510, y - 14, y + 30, 20)
    guidon(a, 500, y + 26, 20)
    a.m('phosphate').plaque([(-42, y + 18), (-26, y + 18), (-26, y + 36), (-38, y + 36)], 16)
    a.m('olive').tige([(16, y + 22, 150), (19, y + 10, 160), (19, y + 8, 236), (15, y + 18, 246)], 5)                                        # poignée de transport rabattue
    taille(a, [(-52, 58, 30, 14), (-90, 60, 24, 16), (-130, 60, 6, 17), (-200, 59, -26, 19), (but + 6, 57, -62, 21)], 'olive', carre=2.7)
    couche(a, but + 6, 57, -62, 21)
    a.m('olive').plaque([(-14, 20), (38, 14), (26, -14), (4, -66), (-12, -78), (-54, -56), (-46, -42), (-24, -4)], 31, 0, 9, 3)
    pontet(a, 40, 98, 12, 32)
    a.m('noir').boite(92, 196, y - 1, y + 4, 1, -14.8, 0.2)
    a.dans('culasse', 'acier_nu').boite(52, 112, y - 9, y + 7, 10, 9.6, 1).barre((-15, y + 12, 158), (-30, y + 12, 158), 6)
    a.trajet = (chargeurs.droit(157, 36, 156.6, -81), 73.5, 25)
    a.dans('chargeur', 'phosphate').plaque([(118, 36), (196, 36), (194.5, -84), (119, -96)], 25, 0, 2).plaque([(117, -94), (196.5, -82), (196.5, -88), (117, -101)], 28, 0, 1)
    a.dans('corps')
    anneau(a, 'anneau_av', -12, y - 22, 498)
    return anneau(a, 'anneau_ar', 0, y - 112, but + 58)


def hk_g3a3():
    L, C = COTES['hk_g3a3']
    y, but = 64, -300
    m = but + L
    a = Arme('hk_g3a3', bouche=(0, y, m), ejection=(17, y + 1, 120), chargeur=(0, 14, 165), levier=(-20, y + 24, 270), lunette=(0, y + 34, 60))
    a.course = 80
    a.m('phosphate').plaque([(-62, 38), (200, 30), (204, y + 8), (-62, y + 8)], 32, 0, 3).plaque([(-62, y + 4), (206, y + 4), (206, y + 27), (-62, y + 27)], 34, 0, 9, 3)
    a.tour([(200, 11), (524, 11), (528, 9)], y + 23)
    a.plaque([(-40, y - 22), (196, y - 24), (196, y - 18), (-40, y - 16)], 36, 0, 1.5)                                                    # nervure emboutie
    a.m('noir').boite(85, 158, y - 7, y + 9, 1, 16.8, 0.3)
    a.m('phosphate').canon(202, m - 2, y, 9.5, 8, 3.9).tour([(m - 82, 10), (m - 78, 11), (m - 2, 11), (m, 9)], y)
    a.m('noir')
    for k in range(4):
        a.boite(m - 58 + k * 12, m - 52 + k * 12, y - 4, y + 4, 22.4, 0, 0.6)
    taille(a, [(210, y + 14, y - 30, 20), (218, y + 18, y - 34, 24), (500, y + 16, y - 26, 21), (510, y + 10, y - 22, 17)], 'polymere', carre=3.2)
    a.m('noir')
    for z in range(286, 480, 38):
        a.boite(z, z + 22, y - 10, y - 1, 47.2 - (z - 220) * 0.022, 0, 3)
    a.m('phosphate').boite(510, 540, y - 30, y + 34, 22).tour([(526, 14), (548, 14)], y + 46).m('noir').tour([(525.6, 11), (548.4, 11)], y + 46).m('bruni').barre((0, y + 34, 537), (0, y + 47, 537), 1.5)
    a.tour([(-52, 13), (-32, 13)], y + 38).boite(-56, -24, y + 24, y + 34, 14)
    taille(a, [(-54, 92, 34, 18), (-84, 86, 30, 19), (-130, 72, 14, 19), (-190, 66, -6, 19), (-250, 70, -28, 20), (but + 6, 76, -40, 20)], 'polymere', carre=3)
    a.m('noir').fuseau([(but + 6, 18, 58, 20), (but, 18, 57, 19)], 20, 3)
    a.m('polymere').plaque([(-56, 40), (84, 38), (102, -4), (20, -6), (-14, 6), (-44, 24)], 28)
    a.m('polymere').plaque([(-16, 10), (22, -2), (16, -24), (4, -82), (-36, -72), (-44, -62), (-26, -18)], 31, 0, 8, 3)
    pontet(a, 20, 82, -4, 32)
    a.dans('culasse', 'acier_nu').boite(86, 156, y - 6, y + 8, 10, 11.4, 1)
    a.dans('corps').m('bruni').barre((-10, y + 25, 272), (-44, y + 27, 272), 6)
    a.trajet = (chargeurs.droit(158, 34, 169, -79), 73.5, 25)
    a.dans('chargeur', 'phosphate').plaque([(120, 34), (196, 34), (206, -82), (134, -94)], 25, 0, 2).plaque([(132, -92), (208, -80), (209, -86), (132, -99)], 28, 0, 1)
    a.dans('corps')
    anneau(a, 'anneau_av', -16, y - 2, 520)
    return anneau(a, 'anneau_ar', -19, y - 6, but + 30)


def m16a2():
    L, C = COTES['m16a2']
    y, but = 66, -262
    m = but + L
    a = Arme('m16a2', bouche=(0, y, m), ejection=(15, y, 64), chargeur=(0, 22, 104), levier=(0, y + 16, -30), lunette=(0, y + 52, 40))
    a.course = 70
    a.m('phosphate').plaque([(-42, 30), (76, 30), (76, 8), (140, 8), (148, y - 12), (148, y + 18), (-42, y + 18), (-52, y - 6)], 25, 0, 2).tour([(-64, 14), (-40, 15)], y - 2)
    a.plaque([(-34, y + 16), (-30, y + 58), (30, y + 58), (44, y + 46), (116, y + 44), (124, y + 16), (108, y + 16), (100, y + 34), (6, y + 34), (-4, y + 16)], 14, 0, 2)
    a.m('noir').boite(42, 92, y - 8, y + 8, 1, 12.4, 0.3)
    a.m('polymere').fuseau([(148, y + 2, 26, 26), (160, y + 2, 31, 31), (440, y + 2, 24, 24), (446, y + 2, 18, 18)], 20, 2.2)
    for z in range(168, 436, 11):
        r = 31 - (z - 160) * 0.026
        a.tour([(z, r - 1), (z + 1.4, r + 2.2), (z + 5, r + 2.2), (z + 6.4, r - 1)], y + 2, 0, 28)
    a.m('phosphate').canon(440, m - 2, y, 9.5, 8.5, 2.8).tour([(m - 42, 10), (m - 40, 11), (m - 3, 11), (m, 10)], y)
    a.plaque([(452, y - 10), (490, y - 10), (482, y + 14), (470, y + 59), (462, y + 59), (452, y + 14)], 10, 0, 2)
    a.m('polymere').plaque([(-60, y + 14), (but + 6, y + 12), (but, y + 4), (but, y - 112), (but + 8, y - 118), (but + 34, y - 104), (-60, y - 26)], 34, 0, 9, 3)
    poignee(a, 'poly_quad', -6, 30, 94, 36, 28, 22)
    pontet(a, 18, 76, 29, 24)
    a.dans('culasse', 'phosphate').boite(42, 94, y - 7, y + 7, 8, 8.8, 1).dans('corps').m('phosphate').boite(-52, -34, y + 18, y + 24, 34)
    chargeur_courbe(a, 104, 24, 168, 60, 22, 4, 14, 'phosphate', 2)
    anneau(a, 'anneau_av', 0, y - 18, 466)
    return anneau(a, 'anneau_ar', 0, y - 112, but + 40)


# ---- fusils à crosse pleine : verrou, SKS, Garand…
def equiper(a, i, y, m, zb, lb):
    """Ce qui distingue chaque fusil : arrière du verrou, guides de lame-chargeur, embouchoir, baguette, tenon, baïonnette, tringle."""
    mos, ma = i[:5] == 'mosin', i in ('kar98k', 'gewehr_98')
    if mos:                                                         # noix de percuteur moletée, crête du verrou
        a.crante((0, y + 2, -58), (0, y + 2, -46), 10.5, 26, 0.7).tour([(-47, 7), (-38, 7)], y + 2, 0, 20).plaque([(-14, y + 8), (30, y + 8), (30, y + 14), (-14, y + 14)], 8, 0, 1.6)
    elif ma:                                                        # noix, drapeau de sûreté, long extracteur
        a.tour([(-56, 5.4), (-54, 7), (-42, 8.4)], y + 2, 0, 20).plaque(lisser([(-46, y + 8), (-34, y + 8), (-33, y + 21), (-38, y + 25), (-45, y + 23)], 1), 4, 0, 0.8).barre((-1, y + 20, -39), (12, y + 21, -39), 3.6, 2.8, 12)
        a.m('bruni').plaque([(20, y + 1), (99, y + 1), (99, y + 7), (20, y + 7)], 3, 9.6, 1)
    elif i in ('lee_enfield_no4', 'smle_mk3'):
        a.tour([(-60, 6.5), (-58, 8.4), (-44, 8.4)], y + 2, 0, 20).plaque([(-60, y + 4), (-47, y + 4), (-47, y + 13), (-58, y + 15)], 9, 0, 1.4)
    elif i == 'hunting_bolt_308':
        a.tour([(-52, 4), (-50, 8.6), (-42, 10)], y + 2, 0, 24).dans('corps', 'bruni').plaque([(134, y + 14), (156, y + 12), (154, y + 21), (150, y + 26), (146, y + 26), (138, y + 19)], 12, 0, 1.2).creux(140, 160, y + 23.4, y + 30, 2.4)
    a.dans('corps', 'bruni')
    if mos or ma or i in ('lee_enfield_no4', 'smle_mk3'):           # guides de lame-chargeur
        for x in (-1, 1):
            a.plaque([(8, y + 9), (22, y + 9), (22, y + 21), (18, y + 23), (11, y + 23)], 4, x * 11.4, 0.8)
    if mos:
        a.plaque([(4, y - 6), (46, y - 6), (40, y + 4), (8, y + 4)], 3, -16.6, 0.8)                                                        # arrêtoir de culasse
        a.m('acier_nu').tour([(zb - 8, 2.8), (m - 34, 2.8), (m - 33, 4), (m - 22, 4), (m - 21, 2.6)], y - 15, 0, 14)                      # baguette
        for x in (-1, 1):
            a.m('laiton').plaque([(zb - 15, y - 1), (zb - 11, y - 1), (zb - 11, y + 12), (zb - 15, y + 12)], 1.4, x * 11.5, 0.3)
        a.m('bruni')
        if i == 'mosin_m44':                                        # baïonnette pliante, couchée sur le flanc droit
            a.plaque([(m - 48, y - 12), (m - 20, y - 12), (m - 22, y + 9), (m - 44, y + 9)], 22, 0, 3).barre((8, y - 2, m - 34), (22, y - 2, m - 34), 7, cotes=20)
            a.m('acier_nu').tige([(18, y - 2, m - 34), (18, y - 5, m - 80), (18, y - 9, m - 200), (18, y - 12, m - 395)], 3.6, 4).barre((18, y - 12, m - 395), (18, y - 12.6, m - 412), 3, 0.8, 8)
            a.m('bruni').tour([(m - 54, 10.4), (m - 50, 11.4), (m - 42, 11.4)], y - 2, 0, 20)
    elif ma:
        a.m('acier_nu').tour([(zb - 8, 2.8), (m - 26, 2.8), (m - 25, 3.8), (m - 14, 3.8)], y - 15, 0, 14)
        a.m('bruni').plaque([(zb + 8, y - 11), (zb + 44, y - 11), (zb + 44, y - 17), (zb + 40, y - 21), (zb + 8, y - 21)], 9, 0, 1.4)     # tenon de baïonnette
        a.plaque([(zb - 24, y - 26), (zb - 4, y - 24), (zb - 4, y - 20), (zb - 24, y - 21)], 8, 0, 1)
        if i == 'kar98k':                                           # évidement du bois sous le levier, collier en H
            a.coupe(lambda s: s.barre((17, y - 26, 4), (40, y - 30, 4), 12, 15, 20))
            a.plaque([(zb - 40, y - 1), (zb - 4, y - 1), (zb - 4, y + 5), (zb - 40, y + 5)], 32, 0, 1.4)
        for x in (-1, 1):                                           # rainures de prise le long du fût
            a.coupe(lambda s: s.tige([(x * 24.6, y - 17, lb - 24), (x * 24, y - 16, lb), (x * 22.4, y - 14, lb + 60), (x * 22.6, y - 13, lb + 100)], 3.8, 12))
    elif i in ('lee_enfield_no4', 'smle_mk3'):
        a.fuseau([(-60, 11.5, 18.4, 17.8), (-58, 12, 19, 18.4), (-44, 17, 20.4, 18.4), (-42, 17.6, 19.8, 17.8)], 24, 2.6)                      # douille de crosse
        a.plaque([(4, y + 8), (24, y + 8), (22, y + 18), (16, y + 21), (8, y + 21)], 30, 0, 4).creux(0, 30, y + 15.5, y + 26, 12)             # pont à lame-chargeur
        if i == 'smle_mk3':                                         # embouchoir plat, grandes ailes, tenon rond
            a.fuseau([(zb - 34, y - 5, 18.5, 17), (zb - 32, y - 5, 20, 18.4), (zb + 1, y - 6, 20, 18.4), (zb + 3, y - 6, 18.5, 17)], 24, 3.2).tour([(zb - 6, 7.6), (m - 5, 7.6), (m - 3, 6.4)], y - 17, 0, 22)
            for x in (-1, 1):
                a.plaque(lisser([(zb - 30, y + 6), (zb - 26, y + 30), (zb - 16, y + 34), (zb - 6, y + 30), (zb, y + 6)], 1), 2.6, x * 14.5, 0.7)
        else:                                                       # œilleton rabattable
            a.plaque([(-14, y + 10), (0, y + 10), (0, y + 20), (-14, y + 22)], 22, 0, 2).plaque([(-14, y + 18), (-10, y + 18), (-10, y + 38), (-14, y + 38)], 17, 0, 0.8).trou((0, y + 30, -20), (0, y + 30, -4), 3.4)
            a.crante((8, y + 32, -12), (14, y + 32, -12), 4, 14).plaque([(zb + 13, y - 9), (zb + 26, y - 8), (zb + 26, y + 8), (zb + 13, y + 9)], 17, 0, 5)
    elif i == 'm1_garand':
        a.m('phosphate').tour([(m - 118, 8), (m - 114, 11), (m - 30, 11), (m - 26, 9), (m - 14, 9), (m - 12, 5)], y - 17, 0, 24)            # cylindre des gaz
        a.fuseau([(m - 112, y - 6, 20, 12.4), (m - 92, y - 6, 20, 12.4)], 20, 2.6).plaque([(m - 46, y - 10), (m - 20, y - 10), (m - 20, y + 10), (m - 46, y + 10)], 20, 0, 5)
        a.plaque([(m - 60, y - 27), (m - 40, y - 27), (m - 40, y - 33), (m - 56, y - 33)], 9, 0, 1.2)
        a.tige([(17, y + 6, 92), (20, y - 6, 128), (16, y - 14, 170), (12, y - 17, 210), (9, y - 18, m - 114)], 4.4, 12).plaque([(66, y + 2), (128, y - 8), (128, y + 2), (100, y + 12), (66, y + 12)], 5, 18, 1.4)   # tringle de manœuvre
        a.plaque([(-6, y + 6), (24, y + 6), (22, y + 19), (12, y + 27), (0, y + 25)], 26, 0, 3).creux(-10, 14, y + 19, y + 34, 12).plaque([(2, y + 17), (7, y + 17), (7, y + 33), (2, y + 33)], 11, 0, 1).trou((0, y + 27.5, -4), (0, y + 27.5, 12), 1.8)
        for x in (-1, 1):
            a.crante((x * 13, y + 18, 6), (x * 21, y + 18, 6), 7.4, 20, 0.7)
    elif i == 'm1_carbine':
        a.tige([(16, y + 4, 90), (19, y - 4, 124), (13, y - 12, 170)], 4.2, 12).plaque([(76, y + 2), (128, y - 7), (128, y + 1), (104, y + 10), (76, y + 10)], 5, 17, 1.4)
        a.plaque([(-8, y + 8), (12, y + 8), (10, y + 17), (-6, y + 17)], 18, 0, 1.6).plaque([(-3, y + 15), (2, y + 15), (2, y + 29), (-3, y + 29)], 11, 0, 1).trou((0, y + 24, -9), (0, y + 24, 8), 1.8).crante((8, y + 13, 1), (15, y + 13, 1), 5, 16)
        a.barre((8, y - 14, zb + 4), (16, y - 14, zb + 4), 3.4, cotes=14)
    a.m('bruni')


def fusil(ident, but=-330, y=52, mat='noyer', bout_bois=60, dessus=True, verrou=True, coude=True, magasin='plat', bagues=(0.55, 0.8), calibre=4, longue_boite=150, levier_z=8, semi=False, guidon_h=24, butt=(12, -106), pistolet_=True, garde=(-6, 58, 38), guidon_z=20, mire='ailes', hausse_=True):
    """Monture d'un seul tenant : crosse, col demi‑pistolet, fût ; butt : haut et bas de la plaque de couche ; bout_bois : canon nu devant le bois."""
    L, C = COTES[ident]
    m = but + L
    zb = m - bout_bois
    a = Arme(ident, bouche=(0, y, m), ejection=(13, y + 6, 70), chargeur=(0, y - 40, 95), levier=(26, y - 10, levier_z), lunette=(0, y + 30, 60))
    a.course = 95 if verrou else 70
    a.verrou = 1 if verrou else 0
    h, b = butt
    k = 1 if pistolet_ else 0.55
    D = but + 6
    taille(a, [(D, h, b, 21), (D + 70, h + 7, b + 30, 20.5), (-170, h * 0.4 + 14, b * 0.52, 19), (-128, h * 0.2 + 17, b * 0.30 - 12 * k, 17.5), (-104, h * 0.1 + 18, b * 0.24 - 10 * k, 17), (-84, 21, b * 0.1 - 8 * k, 16.5), (-60, 28, -8 * k + 2, 16.5), (-36, y - 12, 0, 17), (0, y - 4, 4, 20), (30, y - 2, 6, 22), (150, y, 8, 23.5), (240, y + 6, y - 32, 21), (zb - 10, y + 7, y - 21, 16), (zb, y + 4, y - 18, 13)], mat)
    couche(a, D, h, b, 21, 6)
    if dessus:
        a.m(mat).fuseau([(longue_boite + 28, y + 7, 11, 13), (longue_boite + 34, y + 8, 12, 14.5), (zb - 16, y + 5, 9.5, 12), (zb - 12, y + 4, 7, 9)], 16, 2.3)
    a.m('bruni').tour([(-24, 12), (-20, 15.5), (longue_boite, 16), (longue_boite + 6, 14.5), (longue_boite + 26, 12)], y).canon(longue_boite, m, y, 11.5, 7.6, calibre)
    a.boite(14, 112, y - 17, y - 1, 33, 0, 5)
    a.creux(24, 102, y + 2, y + 24, 24).creux(30, 96, y - 2, y + 3, 15)                                                                  # couloir du verrou, bouche du magasin
    for f in bagues:
        z = longue_boite + (zb - longue_boite) * f
        e = 1 + 0.6 * (1 - f)
        a.m('bruni').fuseau([(z, y - 5, 19 + 2.6 * e, 19 + 2.6 * e), (z + 14, y - 5, 18.6 + 2.2 * e, 18.6 + 2.2 * e)], 20, 2.4)
    a.fuseau([(zb - 4, y - 6, 16, 15), (zb + 10, y - 5, 15, 13), (zb + 13, y - 3, 11, 10)], 18, 2.4)
    zg = m - guidon_z
    if mire == 'tunnel':                                            # guidon sous tunnel
        a.m('bruni').plaque([(zg - 14, y + 5), (zg + 12, y + 5), (zg + 9, y + 12), (zg - 10, y + 12)], 11, 0, 1.4).plaque([(zg - 5, y + 10), (zg + 5, y + 10), (zg + 1, y + guidon_h), (zg - 1, y + guidon_h)], 1.8, 0, 0.3)
        a.tour([(zg - 10, 9.4), (zg - 9, 10), (zg + 9, 10), (zg + 10, 9.4)], y + 19, 0, 28).trou((0, y + 19, zg - 15), (0, y + 19, zg + 15), 8.4, 24)
    elif mire == 'globe':                                           # guidon annulaire des Mosin
        a.m('bruni').plaque([(zg - 13, y + 5), (zg + 11, y + 5), (zg + 7, y + 13), (zg - 7, y + 13)], 10, 0, 1.4)
        a.tour([(zg - 6, 7), (zg - 5, 7.8), (zg + 5, 7.8), (zg + 6, 7)], y + 20, 0, 26).trou((0, y + 20, zg - 12), (0, y + 20, zg + 12), 6.3, 22).barre((0, y + 13, zg), (0, y + 20.6, zg), 0.9, cotes=10)
    elif mire == 'lame':
        a.m('bruni').plaque([(zg - 14, y + 5), (zg + 10, y + 5), (zg + 7, y + 11), (zg - 9, y + 11)], 10, 0, 1.4).plaque([(zg - 7, y + 10), (zg + 5, y + 10), (zg + 2, y + guidon_h + 5), (zg - 1, y + guidon_h + 5)], 2, 0, 0.3)
    else:                                                           # ailes de protection galbées
        a.m('bruni').plaque([(zg - 13, y + 5), (zg + 11, y + 5), (zg + 8, y + 12), (zg - 9, y + 12)], 20, 0, 1.6).plaque([(zg - 4, y + 10), (zg + 4, y + 10), (zg + 1, y + guidon_h), (zg - 1, y + guidon_h)], 1.8, 0, 0.3)
        for x in (-1, 1):
            a.plaque(lisser([(zg - 8, y + 8), (zg - 7, y + guidon_h - 3), (zg - 2, y + guidon_h + 4), (zg + 4, y + guidon_h + 3), (zg + 7, y + guidon_h - 5), (zg + 8, y + 8)], 1), 2, x * 9, 0.6)
    if hausse_:                                                     # planchette sur rampes, curseur à poussoirs
        h0 = longue_boite + 24
        a.m('bruni').plaque(lisser([(h0, y + 9), (h0 + 2, y + 20), (h0 + 14, y + 24), (h0 + 40, y + 20), (h0 + 74, y + 17), (h0 + 78, y + 9)], 1), 14, 0, 1.4)
        a.lame([(h0 + 2, y + 26.5), (h0 + 40, y + 23), (h0 + 76, y + 19.5)], 10.5, 2.4).plaque([(h0 + 44, y + 19), (h0 + 54, y + 18.4), (h0 + 54, y + 25), (h0 + 44, y + 26)], 17, 0, 1.4).plaque([(h0 - 1, y + 22), (h0 + 4, y + 22), (h0 + 4, y + 30.5), (h0 - 1, y + 30.5)], 13, 0, 0.6).creux(h0 - 4, h0 + 8, y + 28.6, y + 34, 2.2)
    pontet(a, garde[0], garde[1], 6, garde[2], 12)
    if magasin == 'plat':
        a.dans('chargeur', 'bruni').plaque([(52, 9), (142, 10), (140, 3), (54, 2)], 26, 0, 1.4)
    elif magasin == 'saillant':                                     # Mosin : magasin en ligne
        a.dans('chargeur', 'bruni').plaque([(56, 12), (140, 12), (134, -18), (96, -28), (62, -14)], 16, 0, 1.6)
    elif magasin == 'dix':                                          # Lee‑Enfield : boîte amovible de dix coups
        a.dans('chargeur', 'bruni').plaque([(56, 14), (142, 14), (146, -24), (62, -42)], 23, 0, 2)
    a.dans('culasse', 'acier_nu')
    if verrou:
        a.tour([(-42, 7), (-38, 10), (-18, 10), (-16, 9.6), (18, 9.6), (19, 9.2), (98, 9.2), (99, 8), (103, 8)], y + 2, 0, 24)
        p = (30, y - 22, levier_z + 2) if coude else (44, y - 2, levier_z)
        a.barre((6, y, levier_z), (19, y - 6 if coude else y - 1, levier_z), 5, 4.5).barre((19, y - 6 if coude else y - 1, levier_z), p, 4.8, 4).tour([(p[2] - 9 * math.cos(q * math.pi / 8), max(0.4, 9 * math.sin(q * math.pi / 8))) for q in range(9)], p[1] - 2, p[0] + 2, 18)
        a.points['levier'] = (p[0] + 2, p[1] - 2, p[2])
        equiper(a, ident, y, m, zb, longue_boite)
    else:
        a.fuseau([(16, y + 9, 8, 9.5), (102, y + 9, 8, 9.5)], 16, 3).barre((8, y + 8, 92), (30, y + 10, 92), 4.5)
        a.points['levier'] = (28, y + 10, 92)
    a.dans('corps')
    if not verrou:
        equiper(a, ident, y, m, zb, longue_boite)
    anneau(a, 'anneau_av', 0, y - 38, longue_boite + (zb - longue_boite) * (bagues[0] if bagues else 0.6) + 6, 11)
    return anneau(a, 'anneau_ar', 0, b + 0.3 * -b - 8, but + 95, 11)


def sks_45():
    a = fusil('sks_45', -330, 52, 'stratifie', 190, False, False, hausse_=False, guidon_h=35, magasin='', bagues=(), longue_boite=150, butt=(28, -82), garde=(-2, 52, 34))
    m = a.points['bouche'][2]
    a.dans('chargeur', 'bruni').plaque([(74, 14), (154, 16), (148, -6), (118, -24), (84, -8)], 22, 0, 2)
    a.dans('corps').m('bruni').plaque([(-44, 46), (150, 46), (150, 78), (-34, 78), (-44, 70)], 31, 0, 6).m('noir').boite(20, 104, 56, 79, 17.6, 6, 1)
    a.m('bruni').plaque([(150, 60), (212, 60), (212, 82), (204, 90), (160, 88), (150, 78)], 20)
    taille(a, [(214, 86, 60, 14), (222, 88, 60, 15.5), (350, 85, 58, 13.5), (356, 83, 60, 11)], 'stratifie', 16, 2.4)
    a.m('bruni').tour([(356, 9), (500, 9)], 73).plaque([(478, 40), (516, 40), (516, 62), (504, 84), (478, 84)], 18)
    a.m('acier_nu').plaque([(m - 50, 26), (m - 320, 24), (m - 330, 28), (m - 320, 34), (m - 50, 35)], 9, 0, 3.4)   # baïonnette repliée
    a.m('bruni').plaque([(m - 128, 44), (m - 112, 44), (m - 114, -2), (m - 126, -2)], 12, 0, 3)
    return a


def svd_dragunov():
    L, C = COTES['svd_dragunov']
    y, but = 62, -300
    m = but + L
    a = Arme('svd_dragunov', bouche=(0, y, m), ejection=(17, y + 4, 82), chargeur=(0, 14, 172), levier=(22, y + 4, 104), lunette=(-20, y + 34, 80))
    a.course = 95
    a.m('bruni').plaque([(-18, 26), (212, 28), (216, y + 8), (-18, y + 8)], 29, 0, 1.6).plaque([(-18, y + 6), (200, y + 6), (200, y + 22), (-10, y + 24)], 31, 0, 9, 3)
    a.m('noir').boite(64, 118, y - 2, y + 9, 1, 14.6, 0.2)
    a.m('bruni').boite(206, 240, 40, y + 26, 24).plaque([(246, y + 22), (310, y + 24), (310, y + 28), (246, y + 36)], 14).canon(210, m - 2, y, 11, 7.8, 4).tour([(m - 76, 8), (m - 74, 10.5), (m - 2, 10.5), (m, 8)], y)
    a.m('noir')
    for k in range(5):
        o = 2 * math.pi * k / 5
        a.boite(m - 62, m - 16, y + 9.6 * math.sin(o) - 1, y + 9.6 * math.sin(o) + 1.6, 3, 9.6 * math.cos(o), 0.4)
    taille(a, [(240, 84, 36, 22), (248, 87, 33, 25), (400, 87, 37, 23), (548, 84, 43, 19), (556, 80, 48, 15)], 'stratifie', carre=3)
    a.m('noir')
    for z in range(292, 530, 40):
        a.boite(z, z + 24, y - 2, y + 6, 49.4 - (z - 240) * 0.04, 0, 1.5)
    a.m('bruni').plaque([(556, y - 14), (584, y - 14), (612, y - 6), (612, y + 8), (594, y + 30), (556, y + 30)], 18).tour([(240, 8), (580, 8)], y + 20)
    guidon(a, m - 103, y + 4, 40)
    a.m('bruni').boite(m - 114, m - 92, y - 13, y + 8, 14)
    s = 'stratifie'                                                  # crosse à jour
    a.m(s).plaque([(-16, y - 2), (-14, 30), (-60, 30), (but + 30, 28), (but + 6, 26), (but + 6, 54), (-60, 58)], 26, 0, 8, 3)
    a.plaque([(-34, 32), (0, 28), (-14, -40), (-26, -62), (-48, -58), (-60, -30)], 28, 0, 8, 3)
    a.plaque([(-34, -28), (-46, -52), (but + 6, -61), (but + 6, -36), (-130, -36)], 26, 0, 7, 3).plaque([(but + 6, -58), (but + 36, -54), (but + 36, 32), (but + 6, 32)], 26, 0, 6)
    a.m('noir').plaque([(but, -62), (but + 7, -62), (but + 7, 55), (but, 55)], 30, 0, 3)
    a.m('cuir').fuseau([(-222, 56, 12, 13), (-214, 60, 14, 16), (-118, 60, 14, 16), (-108, 56, 10, 13)], 16, 2.6)
    pontet(a, 8, 72, 27, 38)
    a.dans('culasse', 'acier_nu').boite(64, 118, y - 1, y + 8, 11, 9.4, 1).barre((14, y + 4, 104), (33, y + 5, 102), 4.5, 5.5)
    chargeur_courbe(a, 170, 30, 90, 80, 24, 4, 8, 'bruni', 3)
    anneau(a, 'anneau_av', -13, y - 16, 566)
    return anneau(a, 'anneau_ar', 0, -58, but + 50)


# ---- mitrailleuses
def bipied(a, z, y, long=230, ecart=26, mat='bruni', replie=True):
    a.m(mat).tour([(z - 8, 15), (z + 12, 15)], y)
    for x in (-1, 1):
        if replie:
            a.tige([(x * 9, y - 14, z), (x * ecart * 0.55, y - 22, z - long)], 5).boite(z - long - 10, z - long + 6, y - 30, y - 16, 12, x * ecart * 0.55)
        else:
            a.tige([(x * 9, y - 14, z), (x * ecart * 4, y - long, z + 20)], 5)
    return a


def bande(a, x0, y0, z, n=9, cal=6):
    """Bande de cartouches sortant par la gauche ou la droite vers la boîte."""
    for i in range(n):
        o = i / n * 1.35
        x, y = x0 + math.copysign(1, x0) * (i * 11 * math.cos(o)), y0 - i * 13 * math.sin(o)
        a.m('laiton').tour([(z - 30, cal), (z + 8, cal), (z + 14, cal * 0.68), (z + 20, cal * 0.66)], y, x, 8).m('bruni').tour([(z - 18, cal + 0.9), (z - 8, cal + 0.9)], y, x, 8)
    return a


def rpd():
    L, C = COTES['rpd']
    y, but = 62, -285
    m = but + L
    a = Arme('rpd', bouche=(0, y, m), ejection=(0, 24, 90), chargeur=(0, -10, 172), levier=(20, y - 12, 120))
    a.m('bruni').plaque([(-56, 24), (244, 22), (248, y + 8), (-40, y + 10), (-58, y - 6)], 34, 0, 2).plaque([(118, y + 6), (240, y + 6), (236, y + 26), (206, y + 38), (126, y + 40)], 46, 0, 6)
    a.canon(230, m - 2, y, 13, 8.5, 3.9).tour([(250, 10), (540, 9)], y - 22).tour([(m - 40, 11), (m, 11)], y).plaque([(490, y - 36), (546, y - 36), (546, y - 10), (520, y + 10), (490, y + 10)], 18)
    taille(a, [(252, y + 14, y - 30, 21), (262, y + 18, y - 44, 25), (300, y + 14, y - 34, 23), (346, y + 14, y - 34, 23), (360, y + 22, y - 44, 24), (366, y + 14, y - 34, 18)], 'stratifie', carre=2.7)
    guidon(a, m - 20, y + 6, 46)
    bipied(a, m - 50, y, 260)
    taille(a, [(-54, 58, 26, 14), (-90, 46, 14, 16), (-126, 36, -2, 17), (-150, 32, -28, 18), (-166, 30, -72, 20), (-200, 28, -84, 21), (but + 6, 24, -94, 22)], 'stratifie', carre=2.8)
    couche(a, but + 6, 24, -94, 22)
    poignee(a, 'stratifie', -12, 26, 112, 38, 30, 8)
    pontet(a, 14, 72, 24, 32)
    a.dans('culasse', 'acier_nu').barre((15, y - 12, 120), (42, y - 12, 120), 6)
    a.dans('chargeur', 'olive').tour([(140, 76), (143, 81), (201, 81), (204, 76)], -66, 0, 28).tour([(137, 24), (207, 24)], -66, 0, 18).boite(146, 198, 4, 26, 40, 0, 3)
    a.course = 80
    bande(a, -26, y + 4, 172, 4)
    a.dans('corps')
    anneau(a, 'anneau_av', -20, y - 34, 500)
    return anneau(a, 'anneau_ar', 0, -84, but + 80)


def pkm():
    L, C = COTES['pkm']
    y, but = 66, -310
    m = but + L
    a = Arme('pkm', bouche=(0, y, m), ejection=(-20, y + 4, 90), chargeur=(0, -20, 140), levier=(22, y - 14, 130))
    a.course = 80
    a.m('bruni').plaque([(-80, 32), (0, 28), (250, 28), (256, y + 14), (-70, y + 14), (-84, y)], 38, 0, 2).plaque([(-46, y + 12), (170, y + 12), (170, y + 40), (120, y + 44), (-20, y + 40), (-40, y + 30)], 48, 0, 6)
    a.plaque([(150, y + 10), (256, y + 10), (248, y + 40), (214, y + 66), (166, y + 74), (150, y + 60)], 52, 0, 6)                         # couloir d'alimentation, hausse
    a.canon(240, m - 2, y, 13, 8.5, 4).tour([(m - 60, 9), (m - 40, 12), (m, 14)], y).tour([(250, 9), (590, 9)], y - 24).plaque([(556, y - 36), (584, y - 36), (606, y - 8), (606, y + 12), (572, y + 12), (556, y - 6)], 20)
    for k in range(9):
        a.tour([(272 + k * 26, 13.4), (280 + k * 26, 13.4)], y)
    guidon(a, m - 113, y + 6, 54)
    a.m('stratifie').tige([(0, y + 14, 236), (0, y + 58, 226), (0, y + 74, 176), (0, y + 70, 160)], 8)
    bipied(a, m - 340, y - 22, 240, mat='bruni')
    s = 'stratifie'                                                  # crosse à jour
    a.m(s).plaque([(-78, 86), (-78, 60), (-150, 62), (-268, 64), (but + 14, 40), (but + 6, 92), (-160, 90)], 34, 0, 8, 3)
    a.plaque([(-78, 64), (-78, 30), (-104, 6), (-124, -10), (-158, -8), (-176, 22), (-166, 40), (-140, 64)], 34, 0, 8, 3)
    a.plaque([(-160, 40), (-164, 18), (-238, 14), (but + 28, -8), (but + 6, -6), (but + 4, 60), (but + 40, 62), (but + 48, 40)], 34, 0, 8, 3)
    a.m('noir').plaque([(but, -10), (but + 7, -10), (but + 7, 92), (but, 92)], 36, 0, 3)
    poignee(a, 'bakelite', -6, 30, 96, 36, 30, 14)
    pontet(a, 40, 102, 26, 32)
    a.dans('culasse', 'acier_nu').barre((18, y - 14, 130), (46, y - 14, 128), 6)
    a.dans('chargeur', 'olive').boite(84, 214, -92, 26, 66, 14, 4).m('bruni').boite(80, 218, 14, 20, 70, 14, 1)
    bande(a, 28, y + 14, 180, 5, 6.2)
    a.dans('corps')
    anneau(a, 'anneau_av', -18, y - 30, 572)
    return anneau(a, 'anneau_ar', -16, 0, but + 40)


def ss77():
    L, C = COTES['ss77']
    y, but = 66, -300
    m = but + L
    a = Arme('ss77', bouche=(0, y, m), ejection=(18, y - 20, 90), chargeur=(-30, -20, 130), levier=(22, y - 14, 130))
    a.course = 90
    a.m('phosphate').plaque([(-50, 30), (250, 30), (256, y + 12), (-46, y + 12)], 42, 0, 2).plaque([(-10, y + 10), (220, y + 10), (214, y + 34), (4, y + 32)], 54, 0, 5)
    a.canon(250, m - 2, y, 15, 10, 4).tour([(m - 54, 11), (m - 50, 13), (m, 13)], y).tour([(256, 9), (620, 9)], y - 26).boite(600, 636, y - 38, y + 12, 22)
    for k in range(12):
        a.tour([(276 + k * 20, 16), (284 + k * 20, 16)], y)
    a.m('polymere').tige([(0, y + 14, 262), (0, y + 58, 268), (0, y + 58, 370), (0, y + 16, 376)], 8)
    guidon(a, m - 80, y + 8, 36)
    bipied(a, 640, y - 24, 270, mat='phosphate')
    a.m('polymere').plaque([(-50, y + 10), (-50, 24), (but + 30, y - 96), (but, y - 96), (but, y + 8)], 36, 0, 9, 3)
    poignee(a, 'poly_quad', -6, 30, 98, 38, 32, 16)
    pontet(a, 20, 84, 29)
    a.dans('culasse', 'acier_nu').barre((20, y - 14, 130), (48, y - 14, 128), 6)
    a.dans('chargeur', 'toile').boite(78, 186, -110, 22, 70, -20, 6)
    bande(a, -30, y + 12, 130, 5, 6.2)
    a.dans('corps')
    anneau(a, 'anneau_av', -18, y - 30, 612)
    return anneau(a, 'anneau_ar', -17, y - 50, but + 40)


def plaque_m60(a):
    """Bloc de détente, sous le boîtier : relevé sur FM 23-67."""
    a.m('phosphate').plaque([(-34, 32), (92, 32), (86, 8), (30, 4), (-6, 12), (-34, 22)], 30, 0, 3)


def mg(ident):
    L, C = COTES[ident]
    y, but = 78, -420
    m = but + L
    a = Arme(ident, bouche=(0, y, m), ejection=(0, 28, 120), chargeur=(-60, y - 20, 160), levier=(26, y - 10, 190))
    a.course = 90
    a.m('phosphate').plaque([(-190, y - 28), (-60, y - 36), (60, y - 40), (240, y - 28), (246, y + 22), (-150, y + 20), (-190, y + 8)], 46, 0, 7, 3).plaque([(30, y + 20), (206, y + 20), (200, y + 36), (120, y + 44), (44, y + 38)], 62, 0, 6)
    a.plaque([(240, y - 28), (m - 70, y - 24), (m - 66, y + 20), (240, y + 24)], 44, 0, 8, 3)                                                # manchon ajouré
    a.m('noir')
    for z in range(262, int(m) - 128, 66):                          # trois rangées de lumières oblongues, canon visible dedans
        for h, l in ((y - 15, 48), (y - 1, 48), (y + 13, 40)):
            a.coupe(lambda s: [s.plaque(conges([(z, h - 4.6), (z + l, h - 4.6), (z + l, h + 4.6), (z, h + 4.6)], 4.4, 25), 16, x * 22, 0) for x in (-1, 1)])
    a.creux(250, m - 84, y - 18, y + 16, 34)
    a.apres.append(lambda a: a.m('acier_nu').tour([(232, 10.5), (m - 78, 9.6)], y, 0, 24))
    a.m('phosphate').canon(m - 80, m - 30, y, 12, 11, 5).tour([(m - 66, 21), (m - 40, 21), (m - 34, 14), (m - 12, 17), (m, 21)], y)
    a.plaque([(270, y + 22), (356, y + 22), (350, y + 42), (280, y + 48)], 18)                                                              # hausse
    guidon(a, m - 130, y + 20, 38)
    bipied(a, m - 150, y - 24, 260)
    taille(a, [(-186, y + 12, y - 30, 18), (-240, y + 10, y - 32, 17), (-300, y + 14, y - 48, 18), (-350, y + 20, y - 92, 19), (-390, y + 26, y - 118, 20), (but + 4, y + 26, y - 122, 20), (but, y + 22, y - 116, 18)], 'bakelite' if ident == 'mg42' else 'polymere', carre=2.8)
    a.m('bakelite' if ident == 'mg42' else 'polymere').plaque([(-18, 42), (18, 42), (4, -10), (-14, -64), (-34, -70), (-54, -62), (-34, -10)], 30, 0, 9, 3)
    pontet(a, 14, 80, 42, 38)
    a.dans('culasse', 'acier_nu').barre((20, y - 10, 190), (54, y - 14, 190), 6)
    a.dans('chargeur', 'olive').barre((-106, y - 24, 160), (-36, y - 24, 160), 62, cotes=26).m('bruni').barre((-110, y - 24, 160), (-104, y - 24, 160), 24)
    a.dans('corps')
    anneau(a, 'anneau_av', -22, y - 18, m - 190)
    return anneau(a, 'anneau_ar', 0, y - 82, but + 90)


def m60():
    L, C = COTES['m60']
    y, but = 66, -315
    m = but + L
    a = Arme('m60', bouche=(0, y, m), ejection=(20, y - 10, 90), chargeur=(-40, -10, 130), levier=(24, y - 14, 150))
    a.course = 90
    a.m('phosphate').plaque([(-190, 30), (120, 30), (130, y + 14), (-190, y + 18)], 40, 0, 2).plaque([(-180, y + 16), (90, y + 16), (90, y + 40), (40, y + 54), (-30, y + 50), (-170, y + 46)], 52, 0, 6)
    a.canon(120, m - 2, y, 14, 9.5, 4).tour([(m - 82, 10), (m - 78, 12), (m, 12)], y).tour([(406, 13), (640, 13), (646, 8)], y - 30).boite(640, 670, y - 42, y + 12, 22)
    taille(a, [(118, 98, 10, 28), (128, 102, 2, 33), (396, 98, 4, 31), (406, 92, 12, 24)], 'polymere', carre=3)
    a.m('noir')
    for z in range(140, 390, 22):
        a.boite(z, z + 9, 8, 52, 66.6 - (z - 128) * 0.016, 0, 2)
    a.m('phosphate').plaque([(m - 142, y + 8), (m - 112, y + 8), (m - 110, y + 80), (m - 118, y + 84)], 12)
    a.plaque([(38, y + 48), (54, y + 48), (54, y + 82), (44, y + 88)], 18)
    a.tige([(10, y + 14, 110), (26, y + 44, 120), (26, y + 48, 200), (10, y + 26, 214)], 5)
    for x in (-1, 1):                                               # bipied replié le long du canon
        a.plaque([(m - 372, y - 24), (m - 130, y - 20), (m - 130, y + 6), (m - 372, y + 4)], 5, x * 17, 1.5)
    taille(a, [(-186, 84, 34, 19), (-206, 104, 18, 20), (-250, 110, 0, 21), (but + 6, 112, -18, 22), (but, 110, -16, 20)], 'polymere', carre=3)
    a.m('phosphate').plaque([(but, 108), (but + 8, 108), (but + 14, 142), (but + 4, 142)], 30)
    poignee(a, 'poly_quad', 2, 32, 96, 38, 32, 14)
    plaque_m60(a)
    pontet(a, 34, 86, 6, 28)
    a.dans('culasse', 'acier_nu').barre((20, y - 14, 150), (48, y - 14, 150), 6)
    a.dans('chargeur', 'toile').boite(68, 176, -86, 22, 60, -34, 6)
    bande(a, -30, y + 12, 120, 5, 6.2)
    a.dans('corps')
    anneau(a, 'anneau_av', -20, y - 36, 420)
    return anneau(a, 'anneau_ar', -19, y - 40, but + 40)


def dp28():
    L, C = COTES['dp28']
    y, but = 60, -300
    m = but + L
    a = Arme('dp28', bouche=(0, y, m), ejection=(0, 26, 230), chargeur=(0, y + 30, 285), levier=(20, y - 12, 290))
    a.course = 80
    a.m('bruni').plaque([(-40, 28), (380, 24), (386, y + 16), (-30, y + 16)], 34, 0, 3).canon(380, m - 2, y, 14, 9, 4).tour([(386, 18), (690, 18)], y, 0, 20)
    a.m('noir')
    for z in range(410, 670, 46):
        a.boite(z, z + 30, y - 4, y + 5, 36.4, 0, 3)
    a.m('bruni').tour([(m - 70, 10), (m - 10, 15), (m, 16)], y).tour([(390, 8), (700, 8)], y - 26).boite(46, 70, y + 14, y + 48, 18)
    guidon(a, 672, y + 16, 36)
    bipied(a, 600, y - 4, 230)
    taille(a, [(-36, y + 8, 22, 15), (-80, y - 2, 10, 16), (-110, y - 4, -18, 17), (-140, y - 2, -22, 18), (-170, y, -34, 20), (-200, y, -72, 21), (-240, y - 2, -78, 21), (but + 6, y + 2, -54, 21)], 'noyer', carre=2.6)
    couche(a, but + 6, y + 2, -54, 21)
    pontet(a, 6, 72, 27, 40)
    a.dans('culasse', 'acier_nu').barre((16, y - 12, 290), (40, y - 12, 290), 6)
    a.dans('chargeur', 'bruni').barre((0, y + 20, 285), (0, y + 42, 285), 130, 126, 40).barre((0, y + 42, 285), (0, y + 50, 285), 60, 52, 30)
    a.dans('corps')
    anneau(a, 'anneau_av', -18, y - 20, 500)
    return anneau(a, 'anneau_ar', 0, -30, but + 160)


def bren_mk2():
    L, C = COTES['bren_mk2']
    y, but = 92, -410
    m = but + L
    a = Arme('bren_mk2', bouche=(0, y, m), ejection=(0, 20, 110), chargeur=(0, y + 20, 98), levier=(20, y - 10, 190))
    a.course = 80
    a.m('phosphate').plaque([(-130, y - 34), (-60, y - 66), (330, y - 72), (340, y - 26), (330, y + 14), (-60, y + 14), (-130, y - 2)], 34, 0, 4, 3).canon(330, m - 2, y, 15, 9, 4).tour([(m - 110, 10), (m - 60, 11), (m, 19)], y).tour([(330, 14), (450, 13), (454, 9)], y - 46).boite(440, 470, y - 58, y + 14, 24)
    a.m('noyer').tige([(26, y + 48, 210), (26, y + 40, 320)], 11)
    a.m('phosphate').tige([(0, y + 10, 330), (12, y + 36, 320), (26, y + 40, 306)], 6)
    guidon(a, m - 60, y + 8, 34)
    a.m('phosphate').boite(-30, 40, y + 12, y + 24, 20)
    bipied(a, 492, y - 40, 250, mat='phosphate')
    taille(a, [(-126, y - 4, y - 40, 16), (-170, y - 10, y - 62, 18), (-230, y - 6, y - 92, 20), (-300, y - 6, y - 118, 21), (but + 6, y - 10, y - 150, 22)], 'noyer', carre=2.6)
    couche(a, but + 6, y - 10, y - 150, 22)
    a.m('noyer').plaque([(-16, 26), (28, 24), (22, -20), (10, -86), (-28, -92), (-42, -80), (-24, -20)], 30, 0, 9, 3)
    pontet(a, 22, 78, 24, 38)
    a.dans('culasse', 'acier_nu').barre((16, y - 10, 190), (40, y - 10, 190), 6)
    T = [(p[0], 2 * (y + 8) - p[1], -p[2]) for p in chargeurs.arc(100, y + 8, 186, 4, 34)]
    a.trajet = (T, 82, 27)
    g = lambda s, q: (lambda p: (p[0] + q * math.cos(p[2]), p[1] + q * math.sin(p[2])))(chargeurs.sur(T, s))
    a.dans('chargeur', 'bruni').plaque([g(186 * k / 9, 41) for k in range(10)] + [g(186 * k / 9, -41) for k in range(9, -1, -1)], 27, 0, 2.4).plaque([g(183, 43), g(190, 43), g(190, -43), g(183, -43)], 31, 0, 1.4)
    for q in (-26, 0, 26):                                          # nervures
        a.plaque([g(20 + 154 * k / 9, q + 7) for k in range(10)] + [g(20 + 154 * k / 9, q - 7) for k in range(9, -1, -1)], 29.4, 0, 1)
    a.dans('corps')
    anneau(a, 'anneau_av', -18, y - 40, 456)
    return anneau(a, 'anneau_ar', 0, y - 128, but + 90)


def bar_m1918():
    L, C = COTES['bar_m1918']
    y, but = 58, -300
    m = but + L
    a = Arme('bar_m1918', bouche=(0, y, m), ejection=(17, y, 90), chargeur=(0, 4, 128), levier=(-18, y - 6, 140))
    a.course = 90
    a.m('phosphate').plaque([(-60, 36), (-40, 14), (222, 6), (226, y + 14), (120, y + 26), (60, y + 24), (-20, y + 20), (-60, y - 4)], 36, 0, 3).canon(222, m - 2, y, 13, 8.5, 3.9).tour([(400, 9), (680, 9), (684, 6)], y - 27).boite(640, 664, y - 38, y + 10, 18).tour([(m - 50, 11), (m, 11)], y)
    taille(a, [(226, 52, 6, 24), (236, 56, 2, 28), (386, 52, 4, 25), (394, 46, 10, 20)], 'noyer', carre=3)
    guidon(a, m - 118, y + 6, 42)
    a.m('phosphate').boite(-12, 34, y + 18, y + 32, 20)
    bipied(a, m - 78, y, 270, mat='phosphate')
    taille(a, [(-54, 44, 14, 16), (-84, 30, -12, 16.5), (-108, 34, -30, 17), (-140, 40, -32, 18), (-200, 45, -56, 20), (but + 6, 48, -88, 21)], 'noyer')
    couche(a, but + 6, 48, -88, 21)
    pontet(a, 0, 70, 14, 26)
    a.dans('culasse', 'acier_nu').boite(60, 116, y - 6, y + 10, 10, 13, 1)
    a.trajet = (chargeurs.droit(134, 18, 134, -36), 88, 24)
    a.dans('chargeur', 'phosphate').plaque([(90, 18), (178, 18), (178, -34), (90, -38)], 24, 0, 2)
    a.dans('corps')
    anneau(a, 'anneau_av', -20, y - 44, 380)
    return anneau(a, 'anneau_ar', 0, -58, but + 130)


# ---- pistolets-mitrailleurs
def uzi():
    y, but = 58, -360
    m = but + 650
    a = Arme('uzi', bouche=(0, y, m), ejection=(17, y + 4, 54), chargeur=(0, -60, 0), levier=(0, y + 34, 100))
    a.course = 60
    a.m('phosphate').plaque([(-151, y - 22), (196, y - 22), (196, y + 22), (190, y + 28), (-146, y + 28), (-151, y + 22)], 38, 0, 4).plaque([(-140, y - 40), (66, y - 40), (72, y - 20), (-150, y - 20)], 27, 0, 3)
    for z in (-120, -50, 20):
        a.plaque([(z, y - 3), (z + 60, y - 3), (z + 60, y + 1), (z, y + 1)], 41, 0, 1.5).plaque([(z, y + 5), (z + 60, y + 5), (z + 60, y + 9), (z, y + 9)], 41, 0, 1.5).plaque([(z, y + 13), (z + 60, y + 13), (z + 60, y + 17), (z, y + 17)], 41, 0, 1.5)
    a.m('noir').boite(26, 76, y - 4, y + 16, 1, 18.6, 0.4)
    a.m('phosphate').canon(196, m, y, 11, 8, 4.6).tour([(196, 17), (216, 17), (226, 13)], y)
    a.m('polymere').plaque([(78, y - 20), (194, y - 22), (194, y + 14), (84, y + 14)], 44, 0, 8, 3)
    a.m('phosphate')
    for z in (-128, 176):
        for x in (-10, 10):
            a.plaque([(z - 18, y + 24), (z + 18, y + 24), (z + 14, y + 44), (z + 4, y + 53), (z - 6, y + 52), (z - 15, y + 42)], 2.4, x, 0.6)
    a.plaque([(-26, y - 36), (20, y - 36), (16, y - 126), (-24, y - 126)], 27, 0, 2)
    for x in (-1, 1):
        a.m('polymere').plaque([(-28, y - 40), (20, y - 40), (16, y - 118), (-26, y - 118), (-32, y - 70)], 4, x * 15.4, 1.8)
    pontet(a, 20, 78, y - 38, 34)
    a.m('phosphate').tige([(12, y - 24, -146), (12, y - 26, -250), (12, y - 34, but + 6)], 5).tige([(-12, y - 24, -146), (-12, y - 50, -250), (-12, y - 70, but + 6)], 5).plaque([(but, y - 90), (but + 8, y - 90), (but + 8, y + 2), (but, y + 2)], 32, 0, 2)
    a.dans('culasse', 'phosphate').boite(26, 78, y - 3, y + 15, 9, 13.8, 1).barre((0, y + 24, 100), (0, y + 46, 100), 10)
    a.trajet = (chargeurs.droit(-2, y - 40, -5, y - 174), 34, 20)
    a.dans('chargeur', 'bruni').plaque([(-19, y - 40), (15, y - 40), (12, y - 174), (-22, y - 174)], 20, 0, 1.4).plaque([(-24, y - 172), (14, y - 172), (14, y - 178), (-24, y - 178)], 25)
    a.dans('corps')
    a.points['chargeur'] = (0, y - 120, 0)
    anneau(a, 'anneau_av', -20, y + 12, 180)
    return anneau(a, 'anneau_ar', -20, y + 8, -140)


def tubulaire(ident, but, y=56, r=18, z0=-60, z1=230, manchon=0, puits=140, large_puits=26, hc=210, prof=34, crosse='tiges', poignee_mat='bakelite', mat='phosphate', replie=False, puits_gauche=False, puits_bas=78):
    """PM à carter tubulaire : FBP, MAT‑49, Sten, MP40."""
    L, C = COTES[ident]
    m = but + L
    a = Arme(ident, bouche=(0, y, m), ejection=(r, y + 3, puits), chargeur=(0, y - 50, puits), levier=(r + 4, y + 6, 100))
    a.course = 80
    a.m(mat).tour([(z0 - 6, r - 5), (z0, r), (z1, r), (z1 + 3, r - 3)], y, 0, 24)
    a.m('noir').boite(puits - 24, puits + 24, y - 4, y + 12, 1, r - 0.6, 0.4).boite(20, puits - 28, y + 6, y + 10, 1.4, r - 1.6, 0.2)
    a.m(mat).canon(z1 - 5, m, y, 10, 8, 4.6)
    if manchon:
        a.tour([(z1, r - 1), (z1 + manchon, r - 1), (z1 + manchon + 2, r - 6)], y, 0, 20)
        a.m('noir')
        for z in range(int(z1) + 14, int(z1) + manchon - 12, 24):
            for x, h in ((1, 0), (-1, 0), (0, 1)):
                a.boite(z, z + 12, y + (h * (r - 1)) - 5 + (0 if not h else 4.6), y + (h * (r - 1)) + 5 - (0 if not h else 4.6), 2 if x else 10, x * (r - 1), 0.4)
    a.m(mat)
    if puits_gauche:
        a.barre((-r - 34, y, puits), (r - 4, y, puits), 24, cotes=20)
        a.trajet = (chargeurs.droit(puits, 0, puits, -200), 34, 22)
        a.dans('chargeur', 'bruni').boite(puits - 17, puits + 17, y - 11, y + 11, 200, -r - 118, 1.5).dans('corps')
        a.cote = (-r - 18, y)                                        # bouche du chargeur couché : x, y
        a.points['chargeur'] = (-r - 40, y, puits)
    else:
        a.plaque([(puits - prof / 2 - 5, y - 8), (puits + prof / 2 + 5, y - 8), (puits + prof / 2 + 4, y - puits_bas), (puits - prof / 2 - 4, y - puits_bas)], large_puits, 0, 3)
        a.trajet = (chargeurs.droit(puits, y - 40, puits, y - 40 - hc), prof, large_puits - 7)
        a.dans('chargeur', 'bruni').plaque([(puits - prof / 2, y - 40), (puits + prof / 2, y - 40), (puits + prof / 2, y - 40 - hc), (puits - prof / 2, y - 40 - hc)], large_puits - 7, 0, 1.6).plaque([(puits - prof / 2 - 3, y - 38 - hc), (puits + prof / 2 + 3, y - 38 - hc), (puits + prof / 2 + 3, y - 44 - hc), (puits - prof / 2 - 3, y - 44 - hc)], large_puits - 2, 0, 1).dans('corps')
    guidon(a, (z1 + manchon - 10) if manchon else m - 22, y + (r - 2 if manchon else 6), 24)
    a.m(mat).plaque([(-4, y + r - 2), (14, y + r - 2), (10, y + r + 14), (0, y + r + 14)], 14)
    if crosse == 'tiges':
        for x in (-1, 1):
            a.m(mat).tige([(x * 17, y - 14, 60), (x * 17, y - 14, but + 10), (x * 16, y - 30, but + 2), (x * 16, y - 100, but + 2)], 4.4)
        a.barre((-16, y - 98, but + 2), (16, y - 98, but + 2), 4.4).barre((-16, y - 30, but + 2), (16, y - 30, but + 2), 4.4)
    elif crosse == 'mp40':
        for x in (-1, 1):
            a.m(mat).plaque([(z0 + 10, y - 16), (z0 + 10, y - 28), (but + 10, y - 40), (but + 10, y - 30)], 4, x * 13)
        a.plaque([(but, y - 82), (but + 10, y - 84), (but + 14, y - 24), (but, y - 20)], 34, 0, 4)
    else:                                                           # Sten : tube et plaque
        a.m(mat).tige([(0, y - 6, z0 + 4), (0, y - 14, z0 - 60), (0, y - 34, but + 8)], 9).tige([(0, y - 34, but + 40), (0, y - 100, but + 8)], 6).plaque([(but, y - 112), (but + 6, y - 112), (but + 6, y + 6), (but, y + 6)], 36, 0, 2)
    if crosse != 'sten':
        a.m(mat).plaque([(-28, y - r + 6), (96, y - r + 6), (96, y - 38), (-24, y - 38)], 24, 0, 3)
        poignee(a, poignee_mat, -4, y - 36, 92, 36, 28, 14)
    else:
        a.m(mat).plaque([(-30, y - r + 6), (84, y - r + 6), (84, y - 40), (-24, y - 40)], 20, 0, 3)
    pontet(a, 20, 80, y - 37)
    a.dans('culasse', 'acier_nu').boite(puits - 24, puits + 24, y - 3, y + 11, 8, r - 5, 1).barre((r - 4, y + 8, 100), (r + 20, y + 10, 100), 5)
    a.dans('corps')
    anneau(a, 'anneau_av', -r - 3, y - 2, z1 - 10)
    return anneau(a, 'anneau_ar', -r - 3, y - 6, z0 + 14)


def mat_49():
    """Carter embouti à section carrée, puits de chargeur formant poignée avant (rabattable), relevé."""
    L, C = COTES['mat_49']
    y, but = 58, -240
    m = but + L
    a = Arme('mat_49', bouche=(0, y, m), ejection=(17, y + 4, 120), chargeur=(0, y - 60, 196), levier=(-20, y + 6, 160))
    a.course = 80
    a.m('phosphate').plaque([(-54, y - 28), (222, y - 28), (224, y + 20), (216, y + 26), (-50, y + 26), (-56, y + 18)], 38, 0, 4, 3).plaque([(-46, y - 40), (150, y - 40), (150, y - 26), (-50, y - 26)], 26)
    a.m('noir').boite(26, 142, y - 1, y + 12, 1, -18.7, 0.3).m('phosphate').boite(-17, -14, y - 27, y + 25.5, 39, 0, 0.5)                      # rainure du levier d'armement, joint du bouchon
    a.m('noir').boite(96, 146, y - 4, y + 12, 1, 18.7, 0.3)
    a.m('phosphate').canon(220, m, y, 10, 8, 4.6).tour([(222, 14), (386, 14), (390, 10)], y, 0, 18)
    a.m('noir')
    for z in range(240, 380, 30):
        for x in (-1, 1):
            a.barre((x * 13, y, z), (x * 14.3, y, z), 5)
        a.barre((0, y + 13, z), (0, y + 14.3, z), 5)
    guidon(a, m - 16, y + 6, 26)
    a.m('phosphate').plaque([(2, y + 25), (28, y + 25), (20, y + 34), (16, y + 42), (12, y + 34)], 14)
    a.plaque([(170, y - 26), (222, y - 26), (220, y - 120), (174, y - 120)], 32, 0, 3)                                                    # puits poignée avant
    for x in (-1, 1):
        for h in range(4):
            a.boite(180, 214, y - 108 + h * 18, y - 102 + h * 18, 1.6, x * 16.4, 0.5)
    a.trajet = (chargeurs.droit(196, y - 60, 196, y - 230), 36, 20)
    a.dans('chargeur', 'bruni').plaque([(178, y - 60), (214, y - 60), (214, y - 230), (178, y - 230)], 20, 0, 1.6).plaque([(175, y - 228), (217, y - 228), (217, y - 234), (175, y - 234)], 25, 0, 1).dans('corps')
    a.m('bakelite').plaque([(-22, y - 36), (22, y - 36), (10, -30), (-10, -84), (-30, -94), (-60, -84), (-52, -50), (-32, -10)], 29, 0, 8, 3)
    pontet(a, 20, 84, y - 38, 34)
    for x in (-1, 1):
        a.m('phosphate').tige([(x * 17, y - 22, 60), (x * 17, y - 22, but + 10), (x * 16, y - 34, but + 3), (x * 16, y - 128, but + 6)], 4.4)
    a.barre((-16, y - 126, but + 6), (16, y - 126, but + 6), 4.4).barre((-16, y - 34, but + 3), (16, y - 34, but + 3), 4.4)
    a.dans('culasse', 'acier_nu').boite(96, 146, y - 3, y + 11, 8, 14, 1).m('phosphate').boite(146, 176, y - 2, y + 10, 8, -21, 2)
    a.dans('corps')
    anneau(a, 'anneau_av', -18, y - 6, 384)
    return anneau(a, 'anneau_ar', -20, y + 4, -44)


def fbp_m948():
    L, C = COTES['fbp_m948']
    y, but = 56, -310
    m = but + L
    a = tubulaire('fbp_m948', but, y, 20, -58, 262, 0, 238, 28, 200, 37, puits_bas=88)
    a.m('phosphate').tour([(258, 22), (262, 23), (300, 23), (320, 15), (396, 11), (398, 8)], y, 0, 22).boite(330, 362, y - 22, y - 8, 14, 0, 2)
    a.plaque([(-62, y + 6), (-60, y + 24), (-80, y + 30), (-92, y + 10), (-84, y + 4), (-74, y + 18)], 20, 0, 2)                          # tête d'armement
    a.plaque([(60, y - 14), (222, y - 14), (222, y - 22), (170, y - 24), (110, y - 44), (60, y - 40)], 26, 0, 3)
    return a


def mp40():
    y, but = 56, -270
    m = but + COTES['mp40'][0]
    a = Arme('mp40', bouche=(0, y, m), ejection=(19, y + 3, 262), chargeur=(0, y - 50, 280), levier=(-22, y + 6, 150))
    a.course = 80
    a.m('bruni').tour([(-68, 8), (-64, 17), (-52, 20), (366, 20), (372, 14)], y, 0, 24).canon(366, m, y, 12, 8, 4.6).tour([(360, 17), (378, 17), (396, 11)], y)
    a.m('noir').boite(240, 300, y - 2, y + 13, 1, 18.6, 0.4).boite(40, 200, y + 6, y + 10, 1.4, -18.4, 0.2)
    a.m('bakelite').plaque([(-62, y - 12), (240, y - 10), (240, y - 34), (180, y - 40), (70, y - 44), (-56, y - 46), (-72, y - 30)], 34, 0, 7, 3)
    a.m('bruni').boite(300, 470, y - 18, y - 12, 9, 0, 2).plaque([(462, y - 26), (478, y - 26), (478, y - 6), (462, y - 6)], 10)
    a.plaque([(254, y - 6), (308, y - 6), (308, y - 72), (252, y - 72)], 30, 0, 3)                                                        # puits du chargeur
    a.trajet = (chargeurs.droit(280, y - 40, 280, y - 256), 34, 21)
    a.dans('chargeur', 'bruni').plaque([(263, y - 40), (297, y - 40), (297, y - 256), (263, y - 256)], 21, 0, 1.6).plaque([(260, y - 254), (300, y - 254), (300, y - 260), (260, y - 260)], 26, 0, 1).dans('corps')
    guidon(a, m - 26, y + 6, 28)
    a.m('bruni').boite(96, 132, y + 18, y + 32, 16)
    a.m('bakelite').plaque([(-28, y - 42), (22, y - 42), (12, y - 70), (-34, y - 146), (-48, y - 152), (-74, y - 138), (-64, y - 116), (-34, y - 70)], 30, 0, 8, 3)
    a.m('bakelite').plaque([(-50, y - 43), (90, y - 42), (80, y - 54), (-34, y - 56)], 32, 0, 5)                      # le boîtier descend plus bas que le tube (document)
    pontet(a, 8, 66, y - 54, 34)
    for x in (-1, 1):
        a.m('bruni').plaque([(-44, y - 22), (-44, y - 34), (but + 10, y - 52), (but + 10, y - 42)], 4, x * 13)
    a.plaque([(but, y - 104), (but + 10, y - 106), (but + 14, y - 36), (but, y - 32)], 34, 0, 4).barre((-15, y - 28, -48), (15, y - 28, -48), 12)
    a.dans('culasse', 'acier_nu').boite(240, 300, y - 1, y + 12, 8, 13, 1).barre((-14, y + 8, 150), (-42, y + 10, 150), 5)
    a.dans('corps')
    anneau(a, 'anneau_av', -21, y - 2, 350)
    return anneau(a, 'anneau_ar', -18, y - 30, -50)


def skorpion_vz61():
    y, but = 44, -285
    m = but + 517
    a = Arme('skorpion_vz61', bouche=(0, y, m), ejection=(0, y + 18, 90), chargeur=(0, 0, 100), levier=(18, y + 6, 156))
    a.course = 40
    a.m('bruni').plaque([(-30, y - 32), (120, y - 24), (168, y - 14), (172, y + 8), (162, y + 18), (-28, y + 18), (-34, y)], 26, 0, 3).canon(162, m, y, 8.5, 6, 4).tour([(168, 9), (186, 9), (190, 7)], y)
    for z in (4, 150):
        a.plaque([(z - 8, y + 16), (z + 8, y + 16), (z + 4, y + 30), (z - 4, y + 30)], 14, 0, 1.5)
    a.m('noir').boite(74, 114, y + 17, y + 18.4, 12, 0, 0.2)
    a.m('noyer').plaque([(-18, y - 28), (20, y - 28), (14, y - 60), (12, y - 122), (-26, y - 126), (-30, y - 110), (-20, y - 60)], 28, 0, 8, 3)
    pontet(a, 20, 74, y - 26, 26)
    a.m('bruni')                                                     # crosse en fil d'acier
    for x in (-1, 1):
        a.tige([(x * 15, y - 10, -28), (x * 15, y - 62, but + 60), (x * 14, y - 58, but + 40), (x * 13, y - 16, but + 26), (x * 12, y - 10, but + 12), (x * 12, y - 22, but + 4), (x * 12, y - 60, but + 5)], 3.4)
    a.barre((-13, y - 60, but + 5), (13, y - 60, but + 5), 3.4).barre((-14, y - 16, but + 26), (14, y - 16, but + 26), 3.4)
    a.dans('culasse', 'acier_nu').barre((-13, y + 6, 156), (-22, y + 6, 156), 6).barre((13, y + 6, 156), (22, y + 6, 156), 6)
    chargeur_courbe(a, 98, y - 18, 106, 28, 15, 4, 26, 'bruni', 0)
    anneau(a, 'anneau_av', -14, y + 6, 150, 6)
    return anneau(a, 'anneau_ar', -14, y + 6, -22, 6)


def ppsh41():
    L, C = COTES['ppsh41']
    y, but = 54, -285
    m = but + L
    a = Arme('ppsh41', bouche=(0, y, m), ejection=(0, y + 20, 150), chargeur=(0, 0, 214), levier=(20, y + 4, 130))
    a.course = 80
    taille(a, [(214, y - 6, y - 40, 17), (206, y - 4, y - 44, 21), (60, y - 4, y - 46, 21), (0, y - 4, y - 48, 20), (-36, 32, 0, 17), (-66, 20, -22, 17), (-96, 14, -44, 17.5), (-120, 12, -46, 18), (-180, 8, -64, 20), (but + 6, 2, -100, 21)])
    couche(a, but + 6, 2, -100, 21)
    a.m('bruni').plaque([(-22, y - 14), (246, y - 14), (246, y + 16), (40, y + 18), (36, y + 30), (-10, y + 30), (-20, y + 18)], 36, 0, 8, 3).plaque([(244, y - 16), (m - 8, y - 14), (m, y - 12), (m - 30, y + 17), (244, y + 18)], 34, 0, 5, 3)
    a.m('noir')
    for z in range(262, int(m) - 60, 44):
        a.coupe(lambda s: s.plaque(conges([(z, y - 5), (z + 33, y - 5), (z + 33, y + 6), (z, y + 6)], 5.2, 25), 60, 0, 0))
    a.boite(126, 174, y + 15, y + 18.4, 14, 0, 0.3).boite(m - 38, m - 16, y + 2, y + 17, 12, 0, 3)
    a.m('bruni').canon(m - 60, m - 12, y, 8, 7.5, 3.9)
    guidon(a, m - 73, y + 14, 26)
    a.boite(82, 98, y + 17, y + 36, 14)
    pontet(a, 12, 92, y - 46, 42)
    a.dans('culasse', 'acier_nu').barre((16, y + 4, 130), (40, y + 6, 130), 5)
    a.trajet = (chargeurs.droit(216, y - 6, 216, y - 44), 39.5, 26)
    a.dans('chargeur', 'bruni').barre((-24, y - 90, 216), (24, y - 90, 216), 78, cotes=32).barre((-27, y - 90, 216), (27, y - 90, 216), 26, cotes=18).boite(196.3, 235.7, y - 36, y - 6, 26)
    a.points['chargeur'] = (0, y - 60, 216)
    a.dans('corps').m('bruni').boite(190, 242, y - 40, y - 10, 33, 0, 2)
    anneau(a, 'anneau_av', -18, y - 14, 276)
    return anneau(a, 'anneau_ar', 0, -72, but + 90)


def thompson():
    L, C = COTES['thompson']
    y, but = 56, -320
    m = but + L
    a = Arme('thompson', bouche=(0, y, m), ejection=(18, y + 4, 100), chargeur=(0, 4, 124), levier=(20, y + 4, 160))
    a.course = 80
    a.m('bruni').plaque([(-50, y - 22), (222, y - 22), (222, y + 18), (-50, y + 18)], 36, 0, 3).plaque([(-20, y - 20), (150, y - 20), (150, y - 42), (-20, y - 40)], 24).canon(220, m, y, 12, 9, 5.8).tour([(230, 16), (238, 16)], y)
    a.m('noyer').fuseau([(222, y - 20, 17, 17), (230, y - 20, 21, 21), (370, y - 18, 18, 18), (378, y - 18, 13, 13)], 18, 2.8)
    crosse_bois(a, -30, y - 30, but, 'noyer', 58, 36, 20, 20)
    poignee(a, 'noyer', -4, y - 38, 94, 38, 30, 16)
    pontet(a, 22, 82, y - 41)
    guidon(a, m - 14, y + 7, 28, False)
    a.boite(-40, -26, y + 18, y + 34, 14)
    a.dans('culasse', 'acier_nu').boite(80, 128, y - 4, y + 12, 8, 15, 1).barre((16, y + 4, 160), (36, y + 4, 160), 5)
    a.trajet = (chargeurs.droit(125, y - 30, 125, y - 172), 42, 20)
    a.dans('chargeur', 'bruni').plaque([(104, y - 30), (146, y - 30), (146, y - 172), (104, y - 172)], 20, 0, 1.6)
    a.dans('corps')
    anneau(a, 'anneau_av', -18, y - 34, 300)
    return anneau(a, 'anneau_ar', 0, y - 122, but + 90)


# ---- fusils de chasse, lance-grenades
def remington_870():
    L, C = COTES['remington_870']
    y, but = 58, -345
    m = but + L
    a = Arme('remington_870', bouche=(0, y, m), ejection=(16, y, 80), chargeur=(0, y - 30, 110), levier=(0, y - 26, 330))
    a.verrou, a.course = 2, 95
    a.m('bruni').plaque([(-50, y - 34), (150, y - 34), (156, y - 6), (156, y + 14), (0, y + 16), (-44, y - 4)], 33, 0, 4, 3).canon(150, m, y, 14, 11, 9.2).tour([(156, 13), (m - 120, 13), (m - 110, 11)], y - 27)
    a.m('noir').boite(54, 112, y - 8, y + 10, 1, 16.2, 0.4)
    taille(a, [(-44, 56, 24, 15), (-66, 50, 10, 16), (-92, 36, -18, 17), (-112, 30, -34, 17), (-140, 30, -34, 18), (-220, 26, -66, 20), (but + 14, 20, -108, 21)])
    a.m('noir').fuseau([(but + 14, -44, 64.5, 21.4), (but, -45, 65, 20.6)], 20, 2.6)
    pontet(a, 6, 66, y - 33)
    a.m('laiton').tour([(m - 10, 0.5), (m - 9, 2.4), (m - 6, 2.4), (m - 5, 0.5)], y + 13)
    a.dans('culasse', 'acier_nu').boite(54, 112, y - 7, y + 9, 10, 11, 1).m('noyer').fuseau([(250, y - 27, 17, 17), (258, y - 28, 22, 21), (410, y - 28, 22, 21), (418, y - 27, 17, 17)], 18, 2.6)
    a.dans('corps')
    anneau(a, 'anneau_av', 0, y - 46, m - 116, 9)
    return anneau(a, 'anneau_ar', 0, y - 120, but + 70, 9)


def juxtapose(ident, but, scie=False):
    L, C = COTES[ident]
    y, m = 56, but + COTES[ident][0]
    a = Arme(ident, bouche=(0, y, m), ejection=(0, y + 10, m - C), chargeur=(0, y, m - C), levier=(0, y + 16, 20))
    a.verrou = 3
    a.dans('culasse', 'bruni')                                       # canons basculants
    for x in (-10.6, 10.6):
        a.m('bruni').canon(m - C, m, y, 13.5, 10.8, 9.2, x)
    a.boite(m - C, m - 4, y + 7, y + 11, 8, 0, 1).boite(m - C, m - 6, y - 12, y - 8, 8, 0, 1)
    a.m('noyer').fuseau([(m - C + 20, y - 17, 13, 17), (m - C + 30, y - 19, 17, 21), (m - C + 200, y - 16, 14, 20), (m - C + 214, y - 13, 8, 14)], 18, 2.6)
    a.dans('corps', 'acier_nu').plaque([(m - C, y - 34), (m - C + 8, y - 20), (m - C, y - 12), (m - C, y + 14), (m - C - 12, y + 17), (-50, y - 2), (-50, y - 24), (0, y - 32)], 40, 0, 7, 3)
    for x in (-10, 10):
        a.m('bruni').plaque([(-2, y + 12), (-14, y + 26), (-9, y + 28), (6, y + 14)], 6, x)
    a.lame([(18, y - 30), (24, y - 40), (22, y - 50)], 5, 2.6).lame([(36, y - 30), (42, y - 40), (40, y - 50)], 5, 2.6)
    pontet(a, 4, 74, y - 31, 28)
    if scie:
        a.m('noyer').fuseau([(-46, y - 14, 18, 17), (-80, y - 24, 18, 17), (but + 30, y - 58, 21, 17), (but, y - 78, 20, 16)], 18, 2.4)
    else:
        crosse_bois(a, -46, y - 14, but, 'noyer', 62, 42, 20, 18)
        anneau(a, 'anneau_ar', 0, y - 118, but + 90, 9)
        anneau(a.dans('culasse'), 'anneau_av', 0, y - 16, m - C + 300, 9).dans('corps')
    return a


def m79():
    L, C = COTES['m79']
    y, but = 62, -340
    m = but + L
    a = Arme('m79', bouche=(0, y, m), ejection=(0, y + 10, m - C), chargeur=(0, y, m - C), levier=(0, y + 20, 10))
    a.verrou = 3
    a.dans('culasse', 'olive').canon(m - C, m, y, 27, 24, 20.5, 0, 24).m('noyer').fuseau([(m - C + 24, y - 24, 20, 22), (m - C + 34, y - 26, 24, 26), (m - C + 200, y - 24, 20, 24), (m - C + 210, y - 22, 14, 18)], 18, 2.6)
    a.m('bruni').boite(m - C + 120, m - C + 220, y + 24, y + 30, 22).lame([(m - C + 128, y + 30), (m - C + 124, y + 84), (m - C + 128, y + 90)], 24, 3).boite(m - 16, m - 8, y + 22, y + 36, 6)
    a.dans('corps', 'bruni').plaque([(m - C, y - 40), (m - C, y + 24), (m - C - 16, y + 26), (-50, y - 4), (-50, y - 32)], 38, 0, 6, 3)
    pontet(a, 0, 70, y - 38, 28)
    crosse_bois(a, -46, y - 22, but, 'noyer', 62, 36, 22, 20)
    a.m('noir').boite(but - 12, but + 1, y - 120, y + 2, 38, 0, 5)
    anneau(a.dans('culasse'), 'anneau_av', 0, y - 30, m - C + 226, 10).dans('corps')
    return anneau(a, 'anneau_ar', 0, y - 118, but + 80, 10)


# ---- lance-roquettes : tube porté sur l'épaule, la poignée à l'origine
def ogive(a, z, y, r, tube, long, mat='olive', coiffe=30):
    """Grenade à charge creuse : cylindre arrière, cône, pointe piézo."""
    return a.m(mat).tour([(z - 4, tube), (z + 6, tube), (z + long * 0.25, r * 0.92), (z + long * 0.32, r), (z + long * 0.5, r), (z + long * 0.86, r * 0.3), (z + long * 0.88, r * 0.24)], y, 0, 24).m('bruni').tour([(z + long * 0.88, r * 0.24), (z + long * 0.97, r * 0.2), (z + long, r * 0.08)], y, 0, 14)


def rpg7():
    y, ar = 74, -740
    m = ar + 950
    a = Arme('rpg7', bouche=(0, y, m), ejection=(0, y, ar), chargeur=(0, y, m), lunette=(-30, y + 10, -20), tuyere=(0, y, ar))
    a.m('olive').canon(-170, m, y, 23, 23, 20, 0, 24).tour([(-180, 26), (-120, 26), (-116, 23)], y, 0, 24).tour([(-560, 27), (-420, 27), (-416, 30), (-404, 30)], y, 0, 24).tour([(ar, 45), (ar + 5, 47), (ar + 14, 45), (ar + 40, 38), (ar + 110, 28), (ar + 150, 25), (-550, 27)], y, 0, 24)
    a.m('noir').tour([(ar - 0.3, 41), (ar + 8, 40)], y, 0, 20).tour([(-572, 31), (-552, 31)], y, 0, 22)
    a.m('noyer').fuseau([(-410, y, 28, 28), (-402, y, 33, 33), (-340, y, 36, 36), (-190, y, 36, 36), (-180, y, 32, 32)], 22, 2.05)
    a.m('bruni').plaque([(-30, y - 20), (60, y - 20), (58, y - 38), (30, y - 46), (-28, y - 40)], 22)
    a.m('noyer').plaque([(-18, y - 40), (18, y - 40), (14, y - 60), (16, y - 146), (10, y - 152), (-20, y - 152), (-24, y - 144), (-16, y - 60)], 30, 0, 8, 3)
    pontet(a, 18, 66, y - 38, 34)
    a.m('noyer').plaque([(-162, y - 24), (-120, y - 24), (-126, y - 44), (-124, y - 124), (-156, y - 124), (-158, y - 44)], 28, 0, 8, 3)
    guidon(a, m - 30, y + 20, 30)
    a.m('bruni').plaque([(m - 34, y + 48), (m - 28, y + 48), (m - 28, y + 78), (m - 34, y + 78)], 8)
    a.boite(-124, -78, y + 20, y + 44, 20, 0, 2).plaque([(-110, y + 42), (-104, y + 42), (-104, y + 88), (-110, y + 88)], 16).plaque([(-50, y - 6), (16, y - 6), (16, y + 14), (-50, y + 14)], 8, -27)
    a.dans('chargeur')
    ogive(a, m, y, 42.5, 20, 330)
    a.dans('corps')
    anneau(a, 'anneau_av', -26, y - 14, m - 96, 9)
    return anneau(a, 'anneau_ar', -26, y - 14, -430, 9)


def rpg_2():
    y, ar = 62, -560
    m = ar + 950
    a = Arme('rpg_2', bouche=(0, y, m), ejection=(0, y, ar), chargeur=(0, y, m), tuyere=(0, y, ar))
    a.m('bruni').canon(ar, m, y, 22, 22, 20, 0, 24).tour([(ar, 23.5), (ar + 14, 23.5)], y, 0, 24).m('noir').tour([(ar - 0.3, 19), (ar + 8, 19)], y, 0, 18)
    a.m('noyer').fuseau([(-330, y, 25, 25), (-324, y, 30, 30), (-90, y, 30, 30), (-84, y, 25, 25)], 22, 2.1)
    a.m('bruni').plaque([(-26, y - 19), (66, y - 19), (66, y - 36), (-26, y - 34)], 18)
    poignee(a, 'noyer', -4, y - 32, 90, 34, 28, 12)
    pontet(a, 18, 66, y - 35)
    guidon(a, m - 40, y + 20, 30)
    a.m('bruni').boite(60, 74, y + 20, y + 56, 14)
    a.dans('chargeur')
    ogive(a, m, y, 40, 20, 300)
    a.dans('corps')
    anneau(a, 'anneau_av', -24, y - 12, m - 60, 9)
    return anneau(a, 'anneau_ar', -24, y - 12, -350, 9)


def panzerfaust():
    y, ar = 66, -480
    a = Arme('panzerfaust', bouche=(0, y, 320), ejection=(0, y, ar), chargeur=(0, y, 320), tuyere=(0, y, ar))
    a.m('olive').canon(ar, 320, y, 22, 22, 20, 0, 24).m('noir').tour([(ar - 0.3, 19), (ar + 8, 19)], y, 0, 18)
    a.m('bruni').boite(120, 200, y + 21, y + 32, 14).lame([(196, y + 32), (206, y + 100), (204, y + 108)], 14, 2.4).m('olive').boite(-30, 40, y - 32, y - 20, 14)
    a.dans('chargeur', 'olive').tour([(316, 24), (330, 24), (370, 74.5), (430, 74.5), (500, 40), (540, 28), (545, 8)], y, 0, 28)
    a.dans('corps').points.update(anneau_av=(0, y - 24, 200), anneau_ar=(0, y - 24, -300))
    return a


def tube(ident, r, ar, y=70, mat='olive', evase=0, couvre=None, crosse=True, poignees=((0, 0),)):
    L, _ = COTES[ident]
    m = ar + L
    a = Arme(ident, bouche=(0, y, m), ejection=(0, y, ar), chargeur=(0, y, ar), tuyere=(0, y, ar), lunette=(-r - 6, y + 10, 30))
    a.m(mat).canon(ar + (evase and 60), m, y, r, r, r - 3, 0, 28).tour([(m - 18, r + 3), (m - 2, r + 3)], y, 0, 28)
    a.tour([(ar, r + 4 + evase), (ar + 6, r + 4 + evase), (ar + 60, r)] if evase else [(ar, r + 3), (ar + 16, r + 3)], y, 0, 28).m('noir').tour([(ar - 0.4, r - 1 + evase * 0.8), (ar + 6, r - 1)], y, 0, 24)
    for z, _ in poignees:
        poignee(a, 'poly_quad' if mat != 'olive' else 'bakelite', z - 4, y - r - 10, 92, 36, 30, 10)
    a.m(mat).boite(-26, 80, y - r - 16, y - r + 4, 22, 0, 3)
    pontet(a, 20, 74, y - r - 14)
    anneau(a, 'anneau_av', -r - 3, y - 6, m - 90, 9)
    return anneau(a, 'anneau_ar', -r - 3, y - 6, ar + 110, 9)


def bazooka(ident, r, ar):
    a = tube(ident, r, ar, 60 + r, 'olive')
    y = 60 + r
    m = a.points['bouche'][2]
    a.m('bruni').tige([(0, y - r, ar + 320), (0, y - r - 90, ar + 300), (0, y - r - 96, ar + 210), (0, y - r, ar + 190)], 5)                  # crosse d'épaule
    a.m('olive').tour([(m - 14, r + 14), (m - 10, r + 18), (m, r + 24), (m + 1, r + 12)], y, 0, 28).boite(-10, 40, y - 10, y + 24, 26, -r - 12, 4).tour([(-14, 10), (60, 10)], y + 20, -r - 14)
    a.tour([(ar + 740, r + 4), (ar + 790, r + 4)], y, 0, 28)
    return a


def m72_law():
    """Tube télescopique déployé ; pas de poignée pistolet : la barre de détente est sur le dessus, relevé."""
    y, ar = 34, -475
    m = ar + 893
    a = Arme('m72_law', bouche=(0, y, m), ejection=(0, y, ar), chargeur=(0, y, ar), tuyere=(0, y, ar), lunette=(0, y + 60, 60), levier=(0, y + 44, -70))
    a.m('olive').canon(ar + 4, m, y, 36, 36, 33, 0, 28).tour([(-150, 36.5), (-146, 41), (m - 6, 41), (m, 38)], y, 0, 28).tour([(ar, 40), (ar + 14, 40), (ar + 16, 36)], y, 0, 28)
    a.m('noir').tour([(ar - 0.4, 34), (ar + 6, 33)], y, 0, 24)
    a.m('olive').boite(ar + 12, ar + 122, y + 36, y + 74, 30, 0, 3)                                                                       # couvercle arrière rabattu
    a.boite(-120, 100, y + 36, y + 52, 26, 0, 4).plaque([(-96, y + 50), (-40, y + 50), (-30, y + 58), (-86, y + 62)], 18)                       # platine, barre de détente
    a.boite(100, m - 40, y + 38, y + 45, 16, 0, 2)
    a.m('bruni').plaque([(-124, y + 48), (-112, y + 48), (-110, y + 106), (-126, y + 106)], 24, 0, 2).plaque([(m - 60, y + 44), (m - 54, y + 44), (m - 48, y + 96), (m - 58, y + 96)], 22, 0, 1)
    a.m('noir').tour([(-164, 42.5), (-142, 42.5)], y, 0, 24)
    a.m('toile').lame([(-250, y - 38), (-216, y - 62), (-176, y - 66), (-152, y - 40)], 24, 3)
    anneau(a, 'anneau_av', -40, y - 10, m - 60, 9)
    return anneau(a, 'anneau_ar', -40, y - 10, ar + 60, 9)


def carl_gustaf_m2():
    y, ar = 86, -560
    m = ar + 1130
    a = Arme('carl_gustaf_m2', bouche=(0, y, m), ejection=(0, y, ar), chargeur=(0, y, ar), tuyere=(0, y, ar), lunette=(-60, y + 30, 40))
    a.m('olive').canon(ar + 240, m, y, 48, 46, 42, 0, 30).tour([(ar + 170, 38), (ar + 180, 52), (ar + 250, 54), (ar + 262, 48)], y, 0, 30).tour([(ar, 74), (ar + 6, 76), (ar + 100, 52), (ar + 170, 38)], y, 0, 30).m('noir').tour([(ar - 0.4, 70), (ar + 8, 68)], y, 0, 26)
    a.m('olive').tour([(m - 24, 51), (m, 51)], y, 0, 30)
    a.m('bruni').boite(-60, 110, y - 62, y - 44, 24, 0, 3)
    poignee(a, 'poly_quad', -4, y - 58, 92, 36, 30, 10)
    poignee(a, 'poly_quad', 128, y - 56, 92, 34, 30, 4)
    pontet(a, 20, 74, y - 61)
    a.m('noir').plaque([(-220, y - 46), (-130, y - 46), (-140, y - 84), (-210, y - 84)], 52, 0, 8, 3)
    a.m('bruni').boite(10, 70, y + 8, y + 40, 14, -54, 2).tour([(-30, 16), (110, 16), (112, 13)], y + 46, -66, 18).m('verre').tour([(111, 12), (113, 12)], y + 46, -66, 16)
    a.m('olive').tige([(0, y + 46, 200), (0, y + 82, 206), (0, y + 82, 300), (0, y + 46, 306)], 7)
    anneau(a, 'anneau_av', -50, y - 20, m - 80, 10)
    return anneau(a, 'anneau_ar', -44, y - 20, ar + 190, 10)


def sa7_grail():
    a = tube('sa7_grail', 36, -820, 80, 'olive')
    a.m('olive').tour([(520, 42), (524, 45), (606, 45), (612, 40)], 80, 0, 28).tour([(-816, 42), (-700, 42), (-694, 37)], 80, 0, 28)
    a.m('bruni').boite(70, 250, 8, 44, 40, 0, 6).tour([(236, 26), (330, 26), (338, 20)], 24, 0, 20)                                   # poignée de tir et pile thermique
    return a.m('bruni').plaque([(80, 116), (86, 116), (86, 160), (80, 160)], 24, -20).plaque([(300, 116), (306, 116), (306, 156), (300, 156)], 20, -20)


# ---- optiques : origine au point « lunette » de l'arme
def lentilles(a, z0, r0, z1, r1, y):
    """Oculaire (arrière) et objectif : bombés, en retrait dans leur monture."""
    a.m('verre').tour([(z0 + 3.2, r0), (z0 + 2.2, r0 * 0.7), (z0 + 1.8, r0 * 0.2)], y, 0, 28).tour([(z1 - 5, r1), (z1 - 3.6, r1 * 0.7), (z1 - 3.1, r1 * 0.2)], y, 0, 32)
    return a


def monture(a, z0, z1, y, r, dehors, recul, mat='bruni'):
    """Bague creuse : dehors [(z, rayon), …] ; r : rayon intérieur ; recul : profondeur du logement de la lentille aux deux bouts."""
    a.m(mat).tour(dehors, y, 0, 36)
    b, m = a.bm['corps'], a.mat
    a.bm['corps'], a.mat = a.coupes['corps'], 'noir'
    a.tour([(z1 - recul, r), (z1 + 9, r)], y, 0, 32) if z1 else None
    a.tour([(z0 - 9, r), (z0 + recul, r)], y, 0, 32) if z0 else None
    a.bm['corps'], a.mat = b, m
    return a


def tourelle(a, base, bout, r, mat='bruni', graduee=True):
    """Tambour de réglage : embase, molette, disque gradué, vis au centre ; base et bout en (x, y, z)."""
    p = lambda k: tuple(u + (v - u) * k for u, v in zip(base, bout))
    a.m(mat).barre(p(0), p(0.4), r * 0.82, cotes=28).crante(p(0.4), p(0.82), r, 30, 0.6).barre(p(0.82), p(0.95), r * 0.86, cotes=28)
    a.barre(p(0.95), p(1.0), r * 0.34, cotes=16)
    if graduee:
        a.m('marquage').barre(p(0.33), p(0.37), r * 0.835, cotes=28)
    return a.m(mat)


def pso_1():
    """PSO-1 (4 × 24) : longueurs relevées sur le profil du SVD, FM 100-2-3 p. 196 ; 375 mm avec œilleton et pare-soleil."""
    a, y = Arme('opt_pso1'), 46
    a.m('caoutchouc').tour([(-188, 25), (-184, 27), (-180, 24.5), (-176, 25.5), (-172, 22.5), (-168, 24), (-164, 21.5), (-160, 23), (-154, 22.5)], y, 0, 32)
    monture(a, -188, 0, y, 18.5, [(-158, 21.5), (-150, 22.5), (-112, 21), (-84, 17.5), (-54, 13.5), (-46, 12.5), (4, 12.5)], 26)
    a.m('bruni').plaque([(-4, y - 24), (92, y - 24), (96, y - 17), (96, y + 18), (90, y + 23), (0, y + 23), (-4, y + 17)], 46, 0, 5)                                # boîtier des réglages
    monture(a, 0, 187, y, 17.5, [(94, 15), (140, 15.5), (144, 19), (150, 20.5), (184, 20.5), (187, 19.5)], 15)
    a.m('bruni').tour([(152, 21.2), (155, 21.2)], y, 0, 36).tour([(174, 21.2), (178, 21.2)], y, 0, 36)
    lentilles(a, -168, 18, 176, 17, y)
    tourelle(a, (0, y + 22, 46), (0, y + 43, 46), 17)
    tourelle(a, (22, y, 46), (40, y, 46), 15)
    a.m('bruni').barre((-22, y - 6, 74), (-31, y - 6, 74), 9, cotes=24).crante((-31, y - 6, 74), (-37, y - 6, 74), 10, 20)                                      # logement de la pile du réticule éclairé
    a.boite(8, 26, y - 24.8, y - 18, 30).m('bruni').plaque([(-22, -10), (112, -10), (108, y - 22), (70, y - 22), (60, 6), (18, 6), (8, y - 22), (-18, y - 22)], 13, 6, 2)      # pied : deux montants
    a.plaque([(-30, -30), (118, -30), (118, -8), (-30, -8)], 10, 10, 1.6).plaque([(-30, -32), (118, -32), (118, -26), (-30, -26)], 17, 6, 1)                       # glissière en queue d'aronde
    a.crante((16, -18, 26), (24, -18, 26), 9, 18).plaque([(18, -24), (62, -21), (66, -17), (62, -13), (18, -12)], 4, 24, 1.4)                                         # levier de serrage
    for z in (-20, 104):
        a.barre((14, -19, z), (17.5, -19, z), 4, cotes=16)
    return a


def pgo_7():
    """PGO-7 (2,7 ×), lunette prismatique du RPG-7 : proportions d'après OPFOR WEG 1999 p. 18 et l'usage public. DÉCLARÉ."""
    a, y = Arme('opt_pgo7'), 40
    a.m('caoutchouc').tour([(-84, 24), (-80, 27), (-75, 23), (-70, 25), (-65, 21), (-60, 23), (-52, 20)], y + 8, 0, 32)
    monture(a, -84, 0, y + 8, 14, [(-56, 18.5), (-50, 19), (-28, 18), (-24, 16)], 30)
    a.m('olive').plaque([(-30, y - 14), (52, y - 24), (66, y - 20), (66, y + 12), (54, y + 22), (-14, y + 30), (-30, y + 26)], 44, 0, 6)
    monture(a, 0, 86, y - 4, 14.5, [(62, 18), (72, 18), (76, 16.5), (86, 16.5)], 12, 'olive')
    lentilles(a, -62, 13.5, 78, 14, y)
    tourelle(a, (0, y + 24, 14), (0, y + 40, 14), 12)
    tourelle(a, (21, y + 2, 14), (35, y + 2, 14), 12)
    a.m('bruni').barre((-20, y - 8, 36), (-30, y - 8, 36), 8, cotes=24).crante((-30, y - 8, 36), (-36, y - 8, 36), 9, 18)
    a.plaque([(-26, y - 18), (58, y - 24), (50, 4), (-18, 4)], 12, 4, 2).plaque([(-34, -14), (60, -14), (60, 6), (-34, 6)], 10, 9, 1.6)
    a.crante((14, -4, 14), (21, -4, 14), 8, 16).plaque([(8, -9), (44, -7), (47, -3), (44, 1), (8, 2)], 4, 21, 1.2)
    a.m('caoutchouc').plaque([(-54, y + 25), (-22, y + 32), (-22, y + 35), (-56, y + 28)], 22, 0, 1)                                                                 # appui du front
    return a


def suit():
    """SUIT L2A1 / Trilux (4 ×) : boîtier trapu coudé, prisme en bas, longueur 188 mm publiée. DÉCLARÉ."""
    a, y = Arme('opt_suit'), 44
    a.m('caoutchouc').tour([(-94, 23), (-90, 26), (-85, 22), (-80, 25), (-75, 21), (-70, 23.5), (-60, 20.5)], y, 0, 32)
    monture(a, -94, 0, y, 15, [(-64, 18.5), (-46, 18), (-40, 16)], 30, 'phosphate')
    a.m('phosphate').plaque([(-44, y - 17), (-30, y - 26), (36, y - 26), (48, y - 18), (48, y + 14), (36, y + 21), (-34, y + 19), (-44, y + 14)], 42, 0, 6)
    monture(a, 0, 94, y - 3, 17.5, [(44, 19), (52, 20), (90, 20), (94, 19)], 16, 'phosphate')
    lentilles(a, -72, 14.5, 84, 17, y)
    a.m('phosphate').plaque([(-28, y - 24), (32, y - 24), (22, 12), (-14, 12)], 18, 0, 3).barre((-20, 14, 26), (20, 14, 26), 5, cotes=20)                               # pivot des deux portées
    a.plaque([(-70, -8), (64, -8), (64, 4), (34, 14), (-34, 14), (-70, 4)], 28, 0, 3)
    tourelle(a, (0, y + 18, -10), (0, y + 30, -10), 8, 'phosphate')
    a.m('bruni').crante((20, y - 4, 10), (27, y - 4, 10), 9, 20).plaque([(-46, 2), (-20, 6), (-16, 20), (-24, 22), (-32, 10), (-48, 8)], 5, 17, 1.2)                      # capsule au tritium, levier de portée
    return a


def lunette(ident, long, tube, objectif, oculaire, mat='bruni', cone=46, oeilleton=False, y=34, tourelles=(11, 13)):
    """Lunette classique à tube : bonnette, cônes, bagues de montage à vis, tambours à capuchon."""
    a = Arme(ident)
    z0, z1 = -long / 2, long / 2
    P = [(z0, oculaire - 1), (z0 + 2, oculaire), (z0 + 34, oculaire), (z0 + 34 + cone * 0.6, tube), (z1 - 40 - cone, tube), (z1 - 40, objectif), (z1 - 1.5, objectif), (z1, objectif - 1)]
    a.m(mat).tour(P, y, 0, 40)
    b, m = a.bm['corps'], a.mat
    a.bm['corps'], a.mat = a.coupes['corps'], 'noir'
    a.tour([(z1 - 14, objectif - 2.4), (z1 + 6, objectif - 2.4)], y, 0, 32).tour([(z0 - 6, oculaire - 2.6), (z0 + 12, oculaire - 2.6)], y, 0, 32)
    a.bm['corps'], a.mat = b, m
    lentilles(a, z0 + 5, oculaire - 2.8, z1 - 6, objectif - 2.6, y)
    a.m(mat).crante((0, y, z0 + 10), (0, y, z0 + 24), oculaire + 1.3, 44, 0.6).tour([(z1 - 44, objectif + 0.8), (z1 - 41, objectif + 0.8)], y, 0, 40)
    c = (z0 + 34 + cone * 0.6 + z1 - 40 - cone) / 2
    a.fuseau([(c - 17, y, tube + 3.5, tube + 3.5), (c - 14, y, tube + 5, tube + 5), (c + 14, y, tube + 5, tube + 5), (c + 17, y, tube + 3.5, tube + 3.5)], 28, 3.4)           # selle des tambours
    for d in ((0, 1), (1, 0)):
        p = lambda k: (d[0] * k, y + d[1] * k, c)
        tourelle(a, p(tube + 3), p(tube + 3 + tourelles[1]), tourelles[0], mat)
    for z in (c - 46, c + 46):                                      # colliers fendus, quatre vis, embase
        a.m(mat).tour([(z - 8, tube + 2.8), (z - 7.4, tube + 3.4), (z + 7.4, tube + 3.4), (z + 8, tube + 2.8)], y, 0, 36).boite(z - 8, z + 8, y - 2.6, y + 2.6, 2 * tube + 17, 0, 0.8)
        for x in (-1, 1):
            for w in (-4.2, 4.2):
                a.m('acier_nu').barre((x * (tube + 6), y + 2.4, z + w), (x * (tube + 6), y + 4.2, z + w), 1.9, cotes=12)
        a.m(mat).plaque([(z - 8, y - tube - 1), (z + 8, y - tube - 1), (z + 10, 0), (z - 10, 0)], 15, 0, 1.4).plaque([(z - 12, -5), (z + 12, -5), (z + 12, 3), (z - 12, 3)], 24, 0, 1.4)
        a.crante((11, -1, z), (17, -1, z), 5.5, 14)
    if oeilleton:
        a.m('caoutchouc').tour([(z0 - 26, oculaire + 6), (z0 - 23, oculaire + 7), (z0 - 18, oculaire + 3), (z0 - 13, oculaire + 4.5), (z0 - 8, oculaire + 1.5), (z0 + 5, oculaire + 1.2)], y, 0, 32)
        b, m = a.bm['corps'], a.mat
        a.bm['corps'], a.mat = a.coupes['corps'], 'noir'
        a.tour([(z0 - 34, oculaire + 1), (z0 + 1, oculaire - 2.6)], y, 0, 32)
        a.bm['corps'], a.mat = b, m
    return a


def allumeur(a, z, cuillere, large=13, anneau_=(13, 6), mat='olive', bouchon=(24, 20)):
    """Bouchon allumeur à cuillère (M213, M204A2) : corps, charnière, percuteur, goupille fendue et anneau. z : assise ; cuillere : [(z, y), …]."""
    h, l = bouchon
    a.m('acier_nu').tour([(z - 9, 9.5), (z - 0.5, 9.5)], 0, 0, 24).tour([(z - 1, 12.4), (z + 2, 12.4)], 0, 0, 28)
    a.plaque([(z + 1, -l / 2), (z + 1, l / 2), (z + h * 0.55, l / 2 + 1), (z + h - 2, l / 2 - 3), (z + h - 2, -l / 2 + 1), (z + h * 0.5, -l / 2 - 0.5)], large + 3, 0, 2.2)
    a.barre((-large / 2 - 2.6, -l / 2 - 1.5, z + h - 3), (large / 2 + 2.6, -l / 2 - 1.5, z + h - 3), 3.1, cotes=18)                                                    # charnière
    a.m(mat).lame(lisser(cuillere, 2), large, 1.3)
    for x in (-1, 1):                                               # joues de la cuillère, autour du bouchon
        a.plaque([(z + h * 0.35, -l / 2 + 2), (z + h * 0.42, l / 2 + 2.5), (z + h - 0.5, l / 2 - 1), (z + h - 0.5, -l / 2)], 1.2, x * (large / 2 + 2.1), 0.4)
    g = z + h * 0.62
    a.m('acier_nu').barre((-large / 2 - 6, 1.5, g), (large / 2 + 5, 1.5, g), 1.35, cotes=12)
    for s in (-1, 1):
        a.tige([(large / 2 + 4, 1.5, g), (large / 2 + 7, 1.5 + 2.2 * s, g - 1), (large / 2 + 9.5, 1.5 + 4 * s, g - 3)], 0.75, 8)                                       # goupille fendue
    q, x = anneau_[0], -large / 2 - anneau_[1]
    t = [2 * math.pi * i / 32 for i in range(33)]
    a.tige([(x + 1.6 * math.sin(o), 1.5 + q * math.sin(o), g - q + q * math.cos(o)) for o in t], 1.15, 10)
    return a


def grenade_m67():
    """M67 : TM 43-0001-29 p. 2-15 : 2,5 pouces de diamètre, 3,53 pouces de haut avec l'allumeur M213."""
    a, R = Arme('grenade_m67', bouche=(0, 0, 58)), 31.75
    P = [(-R * math.cos(math.pi * k / 22), max(0.4, R * math.sin(math.pi * k / 22))) for k in range(23)]
    a.m('olive').tour([p for p in P if p[0] < 28.6] + [(29.5, 13.5), (34, 13.2)], 0, 0, 40).tour([(-1.1, R + 0.1), (-0.5, R + 0.55), (0.5, R + 0.55), (1.1, R + 0.1)], 0, 0, 40)          # cordon de soudure
    allumeur(a, 34, [(56, -13), (59, -11), (59, 8), (55, 15), (42, 20), (28, 27), (10, 33.5), (-8, 35.5), (-14, 34)])
    a.m('acier_nu').tige([(-9, 17, 44), (-9, 24, 41), (9, 24, 41), (9, 17, 44), (9, 14, 38), (0, 14, 36)], 0.9, 8)                                                         # agrafe de sûreté
    return a


def grenade_mk2():
    """Mk 2 : TM 43-0001-29 p. 2-19 : 2,25 pouces de diamètre, 4,5 pouces de haut avec l'allumeur M204A2 ; huit colonnes de pavés."""
    a = Arme('grenade_mk2', bouche=(0, 0, 63))
    P = [(-51, 15), (-49, 19), (-45, 22.5), (-34, 26.4), (-20, 28.4), (-6, 28.5), (6, 27), (15, 24.2), (20, 21.4), (24, 19.4), (30, 17), (36, 15), (38, 14.4)]
    a.m('olive').sculpte(P, 8, [-42, -28.5, -15, -1.5, 11], 3.0)
    for k in range(8):                                              # nervures du col
        o = math.pi / 4 * (k + 0.5)
        a.barre((math.cos(o) * 19.5, math.sin(o) * 19.5, 21), (math.cos(o) * 14.2, math.sin(o) * 14.2, 37), 1.6, 1.2, 10)
    a.tour([(-52, 10), (-51, 11.5), (-49, 11.5)], 0, 0, 28)
    return allumeur(a, 38, [(60, -13), (63, -11), (63, 9), (59, 17), (46, 23), (30, 27), (10, 32), (-10, 33), (-24, 30)], anneau_=(13, 11), bouchon=(25, 20))


def grenade_f1():
    """F-1 à allumeur UZRGM : 55 mm de diamètre, 117 mm de haut (cotes publiées) ; quadrillage de la fonte. Aucun plan officiel trouvé : DÉCLARÉ."""
    a = Arme('grenade_f1', bouche=(0, 0, 70))
    P = [(-47, 9), (-46, 12), (-42, 17), (-34, 22.4), (-22, 26.4), (-8, 27.5), (6, 26.6), (17, 23.6), (26, 18.6), (31, 14.6), (34, 12.6), (38, 12.2)]
    a.m('olive').sculpte(P, 8, [-37, -23, -8, 7, 20], 2.8)
    a.m('acier_nu').tour([(37, 11), (40, 11.6), (43, 11.6), (44, 9)], 0, 0, 28).tour([(43, 7.4), (66, 7.4), (69, 5.6), (70, 3)], 0, 0, 26).tour([(48, 8), (50, 8)], 0, 0, 26)
    a.m('phosphate').lame(lisser([(66, -8), (71.5, -6), (71.5, 6), (68, 12), (54, 14), (38, 18), (22, 27), (4, 31.5), (-14, 31)], 2), 11, 1.2)
    for x in (-1, 1):
        a.plaque([(58, -7), (58, 11), (70, 7), (70, -6)], 1.1, x * 6.2, 0.4)
    a.m('acier_nu').barre((-11, 1, 63), (11, 1, 63), 1.2, cotes=12)
    for s in (-1, 1):
        a.tige([(10, 1, 63), (13, 1 + 2 * s, 62), (15.5, 1 + 3.6 * s, 60)], 0.7, 8)
    t = [2 * math.pi * i / 32 for i in range(33)]
    return a.tige([(-12.5 + 1.5 * math.sin(o), 1 + 13 * math.sin(o), 50 + 13 * math.cos(o)) for o in t], 1.0, 10)


def grenade_m24():
    """Stielhandgranate 24 : TM-E 30-451 p. VII-95 (14 pouces de long) ; manche creux tourné, capuchon vissé au bout."""
    a = Arme('grenade_m24', bouche=(0, 0, 60))
    a.m('noyer').tour([(-268, 12.4), (-262, 13.6), (-240, 13), (-200, 11.4), (-150, 11), (-90, 11.6), (-40, 13), (-14, 13.6)], 0, 0, 32)
    a.m('bruni').crante((0, 0, -281), (0, 0, -270), 14.2, 30, 0.6).tour([(-283, 9), (-281, 13)], 0, 0, 32).tour([(-271, 13.4), (-266, 14)], 0, 0, 32)
    a.m('acier_nu').tour([(-20, 14.4), (-16, 15.4), (-6, 15.4), (-2, 17), (0, 19)], 0, 0, 32)
    a.m('olive').tour([(-2, 18), (0, 26), (1, 32.4), (3, 34.6), (5, 34.6), (6, 33.4), (66, 33.4), (67, 34.6), (70, 34.6), (72, 33), (72.6, 29), (71, 27), (71, 1)], 0, 0, 44)      # tête sertie aux deux bouts
    a.m('bruni').lame([(4, 35), (10, 36.4), (66, 36.4), (74, 35.6)], 9, 1.4).lame([(64, 36), (64, 42), (56, 44), (-34, 42), (-42, 39)], 9, 1.4)                                   # agrafe de ceinturon
    for z in (16, 54):
        for x in (-2.6, 2.6):
            a.m('acier_nu').barre((x, 36, z), (x, 38, z), 1.4, cotes=10)
    return a


def douille(ident, long, base, epaule, col, z_epaule=0.72, plastique=False):
    a = Arme(ident)
    h = long
    a.m('laiton')
    if plastique:
        a.m('bakelite').tour([(-h / 2 + 14, base - 0.2), (h / 2, base - 0.2), (h / 2, base - 1), (h / 2 - 8, base - 1)], 0, 0, 14).m('laiton').tour([(-h / 2, base + 1), (-h / 2 + 2, base + 1), (-h / 2 + 2.2, base), (-h / 2 + 15, base)], 0, 0, 14)
    else:
        a.tour([(-h / 2, base), (-h / 2 + 1.2, base), (-h / 2 + 1.6, base * 0.86), (-h / 2 + 2.6, base * 0.86), (-h / 2 + 3.2, base), (-h / 2 + h * z_epaule, epaule), (-h / 2 + h * (z_epaule + 0.08), col), (h / 2, col)], 0, 0, 14)
        a.m('noir').tour([(h / 2 - 5, col * 0.85), (h / 2 + 0.05, col * 0.85)], 0, 0, 10)
    return a.m('bruni').tour([(-h / 2 - 0.05, base * 0.45), (-h / 2 + 0.5, base * 0.45)], 0, 0, 10)


def boitier_droit(a, av, ar, haut, bas, large, n=3):
    """Emboutis d'un chargeur droit : n nervures en long et un bourrelet bas ; av, ar : z en haut puis en bas."""
    e = lambda t, u: ((av[0] * (1 - t) + ar[0] * t) * (1 - u) + (av[1] * (1 - t) + ar[1] * t) * u, haut * (1 - u) + bas * u)
    for k in range(n):
        t0, t1 = (k + 0.25) / n, (k + 0.75) / n
        a.plaque([e(t0, 0.12), e(t1, 0.12), e(t1, 0.86), e(t0, 0.86)], large + 2.2, 0, 1.0)
    return a


def selecteur(a, x, y, z, long, angle, r=5.5):
    """Bouton et patte de sélecteur ; x donne le flanc."""
    s, o = math.copysign(1, x), math.radians(angle)
    a.barre((x - s * 3, y, z), (x + s * 3.4, y, z), r, r * 0.9, 20)
    c, d = math.cos(o), math.sin(o)
    return a.plaque([(z - d * 3.4, y + c * 3.4), (z + c * long - d * 2, y + d * long + c * 2), (z + c * long + d * 2, y + d * long - c * 2), (z + d * 3.4, y - c * 3.4)], 3, x + s * 2.4, 0.8)


def affiner(a):
    """Pièces propres à chaque arme, observées sur photos : leviers, évents, cache-flammes, carcasses embouties."""
    f = AFFINER.get(a.id)
    if f:
        f(a.dans('corps', 'bruni'), a.points['bouche'][1], a.points['bouche'][2])
    return a.dans('corps')


def af_m16a2(a, y, m):
    a.m('phosphate').tour([(136, 17), (140, 24), (150, 32), (158, 33.5), (161, 33.5), (162, 30)], y + 2, 0, 32)                              # anneau en delta
    a.tour([(438, 20), (440, 24.5), (447, 24.5), (449, 21)], y + 2, 0, 28)
    a.barre((10, y + 8, -30), (22, y + 11, -38), 7.4, cotes=24).crante((21, y + 10.8, -37.4), (26, y + 12, -40.6), 7.6, 18, 0.7)              # pousse-culasse
    a.plaque([(24, y - 2), (40, y + 9), (40, y + 16), (24, y + 16)], 9, 14, 2)                                                               # déflecteur d'étuis
    a.plaque([(40, y - 14), (96, y - 14), (96, y - 9.5), (40, y - 9.5)], 3, 13.6, 0.8).barre((14.5, y - 10, 38), (14.5, y - 10, 98), 1.8, cotes=10)   # volet
    a.plaque([(76, 24), (142, 24), (144, 10), (74, 10)], 29, 0, 3).plaque([(78, y - 14), (92, y - 14), (92, y - 26), (78, y - 26)], 5, 13, 1.4)      # puits de chargeur, arrêtoir
    a.crante((12, y - 21, 85), (17, y - 21, 85), 4.6, 14)
    for z, v in ((-34, 36), (136, y - 20)):
        a.barre((-14.6, v, z), (14.6, v, z), 4, cotes=18)                                                                                    # goupilles de démontage
    selecteur(a, -14, 40, -8, 15, 0)
    a.plaque([(-58, y + 13.5), (-46, y + 13.5), (-42, y + 19), (-58, y + 19)], 40, 0, 2)                                                     # levier d'armement
    a.crante((8, y + 45, -14), (13, y + 45, -14), 7, 20).crante((0, y + 36.5, -16), (0, y + 41, -16), 9, 24)                                 # tambours de hausse A2
    a.plaque([(-24, y + 50), (-8, y + 50), (-8, y + 59), (-12, y + 61.5), (-20, y + 61.5), (-24, y + 59)], 3, 7.6, 0.8).plaque([(-24, y + 50), (-8, y + 50), (-8, y + 59), (-12, y + 61.5), (-20, y + 61.5), (-24, y + 59)], 3, -7.6, 0.8)
    a.creux(18, 88, y + 48, y + 64, 6)                                                                                                       # gouttière de la poignée
    for z in (456, 484):
        a.tour([(z - 5, 11.5), (z - 4, 13), (z + 4, 13), (z + 5, 11.5)], y, 0, 26)
    a.coupe(lambda s: s.plaque([(461, y + 17), (479, y + 17), (473, y + 36), (466, y + 36)], 30, 0, 0))                                      # base de guidon ajourée
    a.plaque([(470, y - 24), (494, y - 24), (494, y - 17), (490, y - 9), (470, y - 9)], 8, 0, 1.2)                                           # tenon de baïonnette
    a.fentes(m - 34, m - 6, y, 11, 5, 3.4, 6, phase=0.31).tour([(m - 48, 9), (m - 47, 11.6), (m - 43, 11.6)], y, 0, 6)
    a.m('noir').plaque([(-262, y + 6), (-255, y + 13.4), (-255, y - 118), (-262, y - 114)], 35.4, 0, 3)
    a.creux(-267, -259, y - 70, y - 40, 14)


def af_fal(a, y, m):
    a.m('phosphate')
    for x in (-1, 1):
        a.plaque([(-30, y - 6), (40, y - 4), (40, y + 1), (-30, y - 1)], 2.4, x * 15.2, 0.8).barre((x * 13, 30, 104), (x * 17, 30, 104), 5.4, cotes=20)
    a.plaque([(100, 34), (116, 34), (118, 12), (108, 4), (102, 14)], 10, 0, 2)                                                               # arrêtoir de chargeur
    a.barre((-15, y + 12, 158), (-22, y + 12, 158), 5, cotes=16).crante((-22, y + 12, 158), (-34, y + 12, 158), 8, 20)
    selecteur(a, -15.5, 24, 30, 17, 200)
    a.tour([(496, 9), (498, 13), (516, 13), (518, 11)], y + 22, 0, 26).tour([(518, 9), (530, 9), (532, 7)], y + 22, 0, 6)                     # bloc et bouchon des gaz
    a.crante((0, y, 512), (0, y, 519), 13.5, 26, 0.8).boite(500, 514, y - 6, y + 24, 14, 0, 3)
    a.tour([(m - 100, 9), (m - 98, 10.4), (m - 94, 10.4), (m - 93, 9)], y, 0, 24).fentes(m - 78, m - 48, y, 11, 6, 3.4, 5).fentes(m - 42, m - 8, y, 11, 6, 3.4, 5, phase=0.52)
    for z in range(-10, 140, 24):
        a.plaque([(z, y + 20), (z + 12, y + 20.6), (z + 12, y + 27.4), (z, y + 26.8)], 9, 0, 1)
    a.plaque([(-44, y + 34), (-28, y + 34), (-28, y + 45), (-31, y + 47), (-41, y + 47), (-44, y + 44)], 3, 7, 0.8).plaque([(-44, y + 34), (-28, y + 34), (-28, y + 45), (-31, y + 47), (-41, y + 47), (-44, y + 44)], 3, -7, 0.8)
    a.dans('chargeur', 'phosphate')
    boitier_droit(a, (124, 124), (192, 191), 30, -88, 25, 3)


def af_g3(a, y, m):
    a.m('phosphate')
    for x in (-1, 1):
        a.plaque([(-50, y + 10), (190, y + 10), (190, y + 15), (-50, y + 15)], 2.4, x * 17, 0.9)
        a.plaque([(168, y - 16), (198, y - 16), (198, 34), (172, 34)], 2.4, x * 16.6, 0.9)
    a.creux(236, 330, y + 21, y + 27, 8, -11).plaque([(262, y + 19), (282, y + 19), (282, y + 31), (262, y + 31)], 8, -11, 2)                 # rainure du levier d'armement
    a.crante((-28, y + 26, 272), (-46, y + 27, 272), 7, 18, 0.7)
    for z in (-46, 206):
        a.barre((-19, y - 26 if z < 0 else y - 12, z), (19, y - 26 if z < 0 else y - 12, z), 4.4, cotes=18)
    a.plaque([(196, 34), (210, 34), (208, 12), (200, 8)], 12, 0, 2)
    selecteur(a, -15.5, 32, -4, 18, 185)
    a.crante((0, y + 38, -56), (0, y + 38, -28), 14, 20, 1.0).barre((12, y + 38, -42), (17, y + 38, -42), 4, cotes=14)                         # tambour de hausse
    a.tour([(m - 88, 9), (m - 86, 12), (m - 80, 12), (m - 79, 10)], y, 0, 24).fentes(m - 62, m - 34, y, 11, 6, 3.4, 5).fentes(m - 30, m - 7, y, 11, 6, 3.4, 5, phase=0.52)
    a.tour([(546, 9.5), (548, 11), (562, 11), (564, 9)], y, 0, 24).tour([(524, 12), (544, 12), (547, 9)], y + 23, 0, 24)
    a.dans('chargeur', 'phosphate')
    boitier_droit(a, (126, 138), (192, 202), 28, -84, 25, 3)


def af_svd(a, y, m):
    a.m('bruni').fentes(m - 62, m - 16, y, 10.5, 5, 3.2, 5).tour([(m - 82, 8), (m - 80, 11.4), (m - 70, 11.4), (m - 69, 9)], y, 0, 22)
    a.barre((14, 40, -2), (18, 40, -2), 6.6, cotes=20).plaque([(-8, 42), (0, 36), (60, y - 1), (112, y - 4), (114, y - 9), (60, y - 9), (8, 32)], 2.6, 17, 0.8)   # sélecteur long
    a.plaque([(10, y - 18), (150, y - 16), (150, y - 11), (10, y - 13)], 4, -15.8, 1).plaque([(30, y - 24), (120, y - 24), (112, y - 8), (38, y - 8)], 3, -15.2, 1)   # rail de lunette
    a.boite(232, 250, 30, y + 25, 47, 0, 5).boite(550, 560, 44, y + 20, 38, 0, 5)
    a.crante((0, y + 12, 604), (0, y + 12, 618), 6.4, 16).tour([(m - 140, 8.6), (m - 138, 10.6), (m - 118, 10.6), (m - 116, 9)], y, 0, 22)
    a.creux(248, 306, y + 28, y + 40, 2.4)
    for z in (0, 40, 80, 120, 160):
        a.plaque([(z, y + 18), (z + 10, y + 18), (z + 10, y + 25), (z, y + 25.6)], 14, 0, 1.2)


def af_sks(a, y, m):
    a.m('bruni').creux(20, 104, 62, 80, 9, 13)
    a.plaque([(-6, 77), (14, 77), (14, 84), (-2, 84)], 20, 0, 1.6).creux(-10, 18, 81, 90, 12)                                              # guide de lame-chargeur
    a.barre((14, 58, -26), (19, 58, -26), 4.4, cotes=18).plaque([(152, 84), (212, 86), (212, 91), (152, 94)], 13, 0, 1).plaque([(182, 84), (194, 84), (194, 94), (182, 95)], 18, 0, 1.4)
    a.plaque([(200, 62), (214, 62), (214, 90), (200, 90)], 29, 0, 4).barre((9, 78, 206), (19, 78, 206), 4, cotes=14)
    a.barre((-9, 30, m - 120), (9, 30, m - 120), 5.6, cotes=20).crante((0, 35, m - 138), (0, 35, m - 126), 8, 18)
    a.m('acier_nu').barre((0, 29, m - 60), (0, 29, m - 330), 5.6, cotes=16)


def af_vz58(a, y, m):
    a.m('phosphate').plaque([(-30, y - 2), (112, y - 2), (112, y + 2), (-30, y + 2)], 33, 0, 1.4)
    selecteur(a, 16, 36, 26, 18, 160)
    a.plaque([(84, 28), (96, 28), (100, 6), (92, 2), (86, 12)], 9, 0, 1.6).barre((-17, 38, -28), (17, 38, -28), 4, cotes=18).barre((-17, 40, 158), (17, 40, 158), 4, cotes=18)
    a.plaque([(160, y - 24), (176, y - 24), (176, y + 14), (160, y + 14)], 40, 0, 5).creux(120, 172, y + 31, y + 42, 2.4).plaque([(146, y + 26), (156, y + 26), (156, y + 38), (146, y + 38)], 18, 0, 1.4)
    a.m('bruni').coupe(lambda s: s.plaque([(m - 27, y + 12), (m - 19, y + 12), (m - 20, y + 20), (m - 26, y + 20)], 30, 0, 0)).trou((0, y + 38, m - 40), (0, y + 38, m), 5)
    a.barre((0, y + 24, m - 21), (0, y + 41, m - 21), 1.2, cotes=10).tour([(m - 8, 9), (m - 7, 11), (m - 1, 11), (m, 9.4)], y, 0, 24)


def couvercle(a, z0, z1, y, large, n=3, mat='bruni'):
    """Couvercle d'alimentation : nervures en long, loquet arrière, charnière avant."""
    a.m(mat)
    for k in range(n):
        x = (k - (n - 1) / 2) * large / (n + 0.6)
        a.plaque([(z0, y - 3), (z1, y - 3), (z1 - 4, y + 2.4), (z0 + 4, y + 2.4)], large / (n * 2.4), x, 1.2)
    a.plaque([(z0 - 10, y - 12), (z0 + 6, y - 12), (z0 + 6, y - 2), (z0 - 10, y - 5)], large * 0.5, 0, 1.6)
    return a.barre((-large / 2 - 2, y - 14, z1 + 6), (large / 2 + 2, y - 14, z1 + 6), 5, cotes=18)


def patins(a, z, y, x, mat='bruni'):
    """Pieds de bipied repliés : patin à bêche, ressort d'écartement, pivot."""
    for s in (-1, 1):
        a.m(mat).plaque([(z - 16, y - 4), (z + 4, y - 4), (z + 6, y + 6), (z - 6, y + 14), (z - 16, y + 12)], 15, s * x, 2)
    return a


def rivets(a, P, large, r=2.6):
    for z, y in P:
        a.barre((-large / 2 - 1, y, z), (large / 2 + 1, y, z), r, cotes=12)
    return a


def af_rpd(a, y, m):
    couvercle(a, 132, 226, y + 40, 44)
    a.tour([(m - 44, 9), (m - 42, 12), (m - 22, 12), (m - 20, 10)], y, 0, 24).crante((0, y - 22, 540), (0, y - 22, 552), 8, 18)
    rivets(a, [(-40, 34), (0, 40), (110, 32), (230, 32)], 34)
    a.plaque([(-48, y + 8), (110, y + 8), (110, y + 14), (-44, y + 14)], 28, 0, 3).plaque([(-20, y - 14), (236, y - 14), (236, y - 9), (-20, y - 9)], 36.5, 0, 1)   # rail du levier
    a.plaque([(96, y + 12), (124, y + 14), (124, y + 40), (112, y + 42), (96, y + 24)], 20, 0, 3).plaque([(102, y + 38), (108, y + 38), (108, y + 56), (102, y + 56)], 16, 0, 0.8).creux(100, 110, y + 52, y + 60, 2.6)   # hausse
    a.creux(100, 230, 21, 23.5, 14)
    a.dans('chargeur', 'olive')
    for r in (34, 52, 70):                                          # rainures embouties du tambour
        for z, s in ((203.4, 1), (140.6, -1)):
            a.tour([(z - s, r - 2.4), (z + s * 1.2, r - 1.2), (z + s * 1.2, r + 1.2), (z - s, r + 2.4)], -66, 0, 36)
    a.m('bruni').plaque([(200, -40), (208, -40), (208, -10), (200, -6)], 14, 10, 1.4).tige([(-24, 24, 150), (-34, 6, 150), (-34, 6, 194), (-24, 24, 194)], 2.2, 8)


def af_pkm(a, y, m):
    a.fentes(m - 34, m - 6, y, 13.4, 5, 3.4, 6)
    a.plaque([(150, y + 60), (166, y + 73), (214, y + 65), (246, y + 40), (246, y + 44), (216, y + 69), (164, y + 78), (148, y + 64)], 20, 0, 1.2).creux(150, 164, y + 70, y + 86, 3)
    a.plaque([(176, y + 68), (194, y + 64), (196, y + 74), (178, y + 78)], 24, 0, 1.6)                                                      # curseur de hausse
    for x in (-1, 1):
        a.plaque([(-30, y + 20), (140, y + 20), (140, y + 26), (-30, y + 26)], 2.6, x * 24, 1).plaque([(-30, y + 30), (140, y + 30), (140, y + 35), (-30, y + 35)], 2.6, x * 23.6, 1)
    a.creux(152, 206, y - 6, y + 14, 14, -26).plaque([(146, y - 14), (212, y - 14), (212, y - 8), (146, y - 8)], 10, -24, 1.4)             # porte de sortie de bande
    rivets(a, [(-60, 40), (-20, 36), (60, 36), (150, 36), (236, 36), (236, y + 4), (20, y + 6)], 38, 3)
    a.crante((0, y - 24, 536), (0, y - 24, 552), 11.5, 22).tour([(552, 9.5), (556, 12), (586, 12), (588, 9)], y - 24, 0, 22)
    patins(a, m - 580, y - 46, 14)
    a.tour([(244, 14), (246, 17), (262, 17), (264, 14)], y, 0, 28).barre((-22, y + 6, 250), (22, y + 6, 250), 6, cotes=20)
    selecteur(a, -20, 48, 6, 18, 200)
    a.dans('chargeur', 'olive')
    for x in (-20, 48):
        a.plaque([(94, -80), (204, -80), (204, 6), (94, 6)], 3, x, 1.2).m('bruni').plaque([(136, -4), (162, -4), (162, 24), (136, 24)], 3, x, 1).m('olive')


def af_ss77(a, y, m):
    a.fentes(m - 40, m - 6, y, 13, 5, 3.4, 5).m('phosphate')
    couvercle(a, 6, 208, y + 34, 50, 3, 'phosphate')
    a.plaque([(-6, y + 32), (20, y + 32), (18, y + 40), (0, y + 40)], 22, 0, 1.4).plaque([(0, y + 38), (5, y + 38), (5, y + 56), (0, y + 56)], 18, 0, 0.8).trou((0, y + 50, -6), (0, y + 50, 10), 2.4)
    for x in (-1, 1):
        a.plaque([(-40, y - 18), (240, y - 18), (240, y - 12), (-40, y - 12)], 2.4, x * 21, 1)
    a.creux(96, 160, y - 4, y + 11, 14, -26)
    a.crante((0, y - 26, 636), (0, y - 26, 650), 11, 20).tour([(248, 15), (250, 19), (268, 19), (270, 15)], y, 0, 28)
    rivets(a, [(-34, 40), (30, 38), (110, 38), (230, 40)], 42, 3)
    patins(a, 372, y - 50, 14, 'phosphate')
    a.m('polymere')
    for k in range(6):
        a.plaque([(-90 - k * 24, y - 6), (-100 - k * 24, y - 6), (-104 - k * 24, y - 34 - k * 4), (-94 - k * 24, y - 34 - k * 4)], 38, 0, 1.2)
    a.m('noir').plaque([(-300, y + 6), (-293, y + 9.4), (-293, y - 97.4), (-300, y - 94)], 37.4, 0, 3)
    a.dans('chargeur', 'toile').plaque([(74, 0), (190, 0), (190, 24), (74, 24)], 74, -20, 5).m('bruni').barre((-20, 2, 188), (-20, 2, 192), 6, cotes=16)


def af_mg(a, y, m):
    a.m('phosphate')
    couvercle(a, 40, 200, y + 42, 58, 3, 'phosphate')
    a.tour([(m - 70, 23), (m - 68, 25), (m - 56, 25), (m - 54, 22)], y, 0, 32).crante((0, y, m - 56), (0, y, m - 44), 22.6, 24, 1.2)           # écrou du récupérateur de bouche
    a.tour([(m - 34, 13), (m - 30, 15), (m - 14, 18), (m - 1, 23), (m, 21)], y, 0, 32).trou((0, y, m - 14), (0, y, m + 4), 13, 24)
    for x in (-1, 1):
        a.plaque([(-180, y - 12), (236, y - 12), (236, y - 6), (-180, y - 6)], 3, x * 22.6, 1.2)
        a.plaque([(-150, y + 8), (24, y + 9), (24, y + 14), (-150, y + 13)], 2.4, x * 22.6, 1)
    a.plaque([(214, y - 30), (238, y - 30), (238, y + 22), (214, y + 22)], 50, 0, 3)                                                       # collier avant de boîte
    a.plaque([(252, y - 20), (m - 150, y - 18), (m - 150, y - 23), (252, y - 25)], 47, 0, 1.4)
    a.plaque([(276, y + 40), (352, y + 40), (352, y + 45), (280, y + 51)], 12, 0, 1).plaque([(306, y + 38), (320, y + 38), (320, y + 53), (306, y + 54)], 24, 0, 1.6).creux(268, 290, y + 46, y + 60, 2.6)
    a.barre((-24, y - 22, -176), (24, y - 22, -176), 5, cotes=18).crante((0, y - 40, -186), (0, y - 27, -186), 8, 16)
    rivets(a, [(-120, y - 24), (-60, y - 28), (110, y - 28), (200, y - 24)], 46, 3)
    a.barre((-18, 30, 2), (18, 30, 2), 4.6, cotes=16)
    patins(a, m - 414, y - 48, 14)
    a.m('noir').creux(118, 160, y - 40, y - 26, 16)
    a.dans('culasse', 'acier_nu').barre((50, y - 13.6, 190), (60, y - 14.6, 190), 9, 7, 18).dans('chargeur', 'olive')
    a.crante((-108, y - 24, 160), (-34, y - 24, 160), 63.4, 26, 1.6).m('bruni').tige([(-70, y + 36, 130), (-70, y + 50, 140), (-70, y + 50, 180), (-70, y + 36, 190)], 2.6, 8)


def af_m60(a, y, m):
    a.fentes(m - 70, m - 8, y, 12, 4, 3.2, 5, phase=0.6).m('phosphate')
    couvercle(a, -168, 84, y + 48, 48, 2, 'phosphate')
    a.tour([(m - 150, 10), (m - 148, 15), (m - 104, 15), (m - 102, 10)], y, 0, 26)              # embase de guidon ajourée
    a.crante((0, y - 30, 640), (0, y - 30, 652), 14, 24).crante((0, y - 30, 404), (0, y - 30, 414), 14.6, 24)
    for x in (-1, 1):
        a.plaque([(-180, y - 14), (110, y - 14), (110, y - 8), (-180, y - 8)], 2.6, x * 20, 1)
        a.plaque([(m - 366, y - 12), (m - 150, y - 9), (m - 150, y - 5), (m - 366, y - 8)], 3, x * 19.6, 1)
    a.creux(66, 122, y - 2, y + 13, 14, -22).creux(60, 120, y - 24, y - 8, 14, 22)
    a.plaque([(44, y + 60), (50, y + 60), (50, y + 88), (44, y + 88)], 26, 0, 1).trou((0, y + 81, 40), (0, y + 81, 54), 2.8)
    rivets(a, [(-170, 40), (-100, 38), (0, 40), (70, 40)], 40, 3)
    selecteur(a, -15, 20, -8, 16, 190, 5)
    a.m('polymere')
    for k in range(4):
        a.plaque([(150 + k * 60, 94), (184 + k * 60, 94), (184 + k * 60, 104), (150 + k * 60, 104)], 40, 0, 2)
    a.dans('chargeur', 'toile').plaque([(64, 4), (180, 4), (180, 24), (64, 24)], 64, -34, 5)


def af_dp(a, y, m):
    a.fentes(m - 40, m - 8, y, 15, 4, 3, 4).tour([(700, 10), (704, 12), (716, 12), (718, 9)], y - 26, 0, 22).tour([(386, 19), (388, 20.5), (398, 20.5), (400, 18)], y, 0, 28)
    a.creux(44, 60, y + 40, y + 54, 3).plaque([(76, y + 12), (150, y + 12), (150, y + 18), (76, y + 22)], 20, 0, 2)
    for x in (-1, 1):
        a.plaque([(-20, y - 14), (370, y - 16), (370, y - 11), (-20, y - 9)], 2.4, x * 17, 1)
    a.plaque([(-14, 30), (8, 26), (4, 2), (-10, 4)], 14, 0, 3)                                                                                # sûreté de poignée
    rivets(a, [(-20, 40), (90, 36), (230, 34), (360, 34)], 34, 3)
    patins(a, 372, y - 30, 14)
    a.dans('chargeur', 'bruni')
    for k in range(12):                                             # nervures rayonnantes du plateau
        o = math.pi / 6 * k
        c, d = math.cos(o), math.sin(o)
        a.tige([(c * 66, y + 43, 285 + d * 66), (c * 118, y + 41.4, 285 + d * 118), (c * 126, y + 36, 285 + d * 126)], 2.6, 8)
    a.barre((0, y + 47, 285), (0, y + 50.4, 285), 24, 20, 28)


def af_bren(a, y, m):
    a.m('phosphate')
    a.tour([(330, 16), (332, 20), (352, 20), (354, 16)], y, 0, 28).barre((14, y + 4, 342), (34, y - 8, 342), 5, 6, 16)                        # écrou de canon
    a.crante((0, y - 46, 466), (0, y - 46, 484), 12, 20)
    for x in (-1, 1):
        a.plaque([(-50, y - 26), (320, y - 28), (320, y - 22), (-50, y - 20)], 2.6, x * 17, 1).plaque([(-50, y - 56), (300, y - 60), (300, y - 55), (-50, y - 51)], 2.6, x * 17, 1)
    a.crante((-17, y + 4, -20), (-28, y + 4, -20), 15, 26, 0.9).plaque([(-30, y + 16), (-24, y + 16), (-24, y + 46), (-30, y + 46)], 14, -12, 1).trou((-12, y + 38, -36), (-12, y + 38, -18), 2.4)     # tambour de hausse décalé à gauche
    a.plaque([(56, y + 12), (142, y + 12), (142, y + 20), (56, y + 20)], 34, 0, 2).plaque([(40, y + 12), (56, y + 12), (56, y + 34), (48, y + 34)], 16, 0, 1.6)
    rivets(a, [(-40, y - 44), (120, y - 44), (240, y - 46), (310, y - 50)], 34, 3)
    patins(a, 242, y - 62, 14, 'phosphate')


def af_bar(a, y, m):
    a.m('phosphate').fentes(m - 42, m - 8, y, 11, 4, 3, 4)
    for x in (-1, 1):
        a.plaque([(-40, 20), (210, 14), (210, 20), (-40, 26)], 2.6, x * 18, 1)
    a.crante((0, y - 27, 684), (0, y - 27, 696), 9.4, 18).boite(222, 232, y - 40, y + 14, 32, 0, 4)
    a.plaque([(-10, y + 30), (30, y + 30), (26, y + 36), (-10, y + 38)], 14, 0, 1).plaque([(-14, y + 30), (-9, y + 30), (-9, y + 48), (-14, y + 48)], 16, 0, 0.8).trou((0, y + 42, -20), (0, y + 42, -4), 2.2)
    a.crante((9, y + 27, -6), (16, y + 27, -6), 5.4, 16).plaque([(86, 14), (100, 14), (96, -8), (88, -10)], 12, 0, 2)
    a.barre((-16, y - 6, 140), (-28, y - 6, 140), 5, cotes=16).barre((-27, y - 6, 140), (-35, y - 6, 140), 8, 7, 18)
    rivets(a, [(-30, 34), (30, 22), (84, 20), (190, 18)], 36, 3)
    selecteur(a, -18, 24, -6, 18, 200)
    patins(a, m - 352, y - 24, 14, 'phosphate')
    a.dans('chargeur', 'phosphate')
    boitier_droit(a, (93, 93), (175, 175), 6, -34, 24, 3)


def af_uzi(a, y, m):
    a.m('phosphate').crante((0, y, 198), (0, y, 214), 18.6, 22, 1.1).tour([(214, 15), (217, 15), (224, 11)], y, 0, 24)
    a.trou((0, y + 45, 160), (0, y + 45, 190), 4).trou((0, y + 45, -150), (0, y + 45, -110), 3)
    a.creux(88, 112, y + 24, y + 30, 9).creux(-90, 90, y + 26.5, y + 30, 5)
    a.plaque([(-34, y - 44), (-29, y - 44), (-27, y - 74), (-33, y - 74)], 13, 0, 1.4)                                                    # sûreté de poignée
    selecteur(a, -14, y - 32, -6, 16, 4, 4.6)
    for x in (-1, 1):
        a.barre((x * 12, y - 30, 40), (x * 16, y - 30, 40), 4, cotes=16)
        a.m('polymere')
        for k in range(6):
            a.plaque([(-24, y - 52 - k * 11), (14, y - 50 - k * 11), (14, y - 54 - k * 11), (-24, y - 56 - k * 11)], 2.4, x * 17.2, 0.8)
        for k in range(5):
            a.plaque([(92 + k * 20, y - 14), (102 + k * 20, y - 14), (102 + k * 20, y + 8), (92 + k * 20, y + 8)], 2.6, x * 22.2, 1)
        a.m('phosphate')
    a.barre((-14, y - 24, -148), (14, y - 24, -148), 7, cotes=20).barre((-14, y - 50, -250), (14, y - 26, -250), 3.4, cotes=14)
    a.plaque([(4, y - 128), (18, y - 126), (18, y - 118), (4, y - 118)], 14, 0, 1.4)
    a.dans('culasse', 'phosphate').crante((0, y + 36, 100), (0, y + 47, 100), 11, 22).creux(86, 114, y + 43, y + 50, 4)
    a.dans('chargeur', 'bruni')
    boitier_droit(a, (-18, -20), (12, 10), y - 128, y - 168, 20, 2)


def af_tube(a, y, m):
    """Pièces communes aux PM à carter tubulaire."""
    i = a.id
    r, z0, z1 = {'fbp_m948': (20, -58, 262), 'sten_mk2': (18, -90, 240), 'mp40': (20, -68, 366)}[i]
    if i == 'mp40':
        a.m('bruni')
        for x in (-1, 1):
            a.plaque([(252, y - 24), (310, y - 24), (310, y - 18), (252, y - 18)], 3, x * 15, 1).plaque([(258, y - 66), (304, y - 66), (304, y - 60), (258, y - 60)], 3, x * 15, 1)
            a.plaque([(-40, y - 26), (-256, y - 46), (-256, y - 49), (-40, y - 30)], 6, x * 13, 0.8)
        for k in range(8):                                           # rainures longitudinales du carter
            o = math.pi / 4 * k + 0.39
            a.tige([(20 * math.cos(o), y + 20 * math.sin(o), 176 if math.sin(o) > 0.2 and math.cos(o) < 0 else -40), (20 * math.cos(o), y + 20 * math.sin(o), 232)], 1.5, 6)
        a.tour([(-70, 9), (-68, 14), (-62, 18)], y, 0, 28).crante((0, y, 362), (0, y, 376), 18, 26, 0.9).tour([(m - 12, 8), (m - 11, 10.4), (m - 2, 10.4), (m, 8.6)], y, 0, 24)
        a.crante((-17, y - 28, -48), (17, y - 28, -48), 13, 24, 0.8).plaque([(98, y + 30), (103, y + 30), (103, y + 43), (98, y + 43)], 14, 0, 0.8).creux(94, 108, y + 38, y + 48, 2.4)
        a.plaque([(300, y - 72), (314, y - 70), (316, y - 52), (308, y - 46), (300, y - 48)], 14, 0, 2)                                    # arrêtoir de chargeur
        a.m('bakelite')
        for x in (-1, 1):
            a.plaque([(-46, y - 22), (232, y - 20), (232, y - 26), (-46, y - 30)], 3, x * 16.4, 1.2)
        a.dans('chargeur', 'bruni')
        return boitier_droit(a, (266, 266), (294, 294), y - 74, y - 250, 21, 2)
    a.m('phosphate')
    if i == 'fbp_m948':
        a.crante((0, y, 302), (0, y, 316), 21, 26, 1).fentes(-50, -14, y, 20, 3, 4, 2, phase=0.5)
        a.plaque([(222, y - 88), (256, y - 88), (256, y - 82), (222, y - 82)], 32, 0, 1.4).plaque([(256, y - 80), (270, y - 74), (272, y - 56), (262, y - 48)], 12, 0, 2)
        a.barre((-17, y - 14, 58), (17, y - 14, 58), 6, cotes=18)
        for x in (-1, 1):
            a.plaque([(-20, y - 24), (90, y - 24), (90, y - 19), (-20, y - 19)], 2.4, x * 13, 0.9)
        a.dans('chargeur', 'bruni')
        return boitier_droit(a, (223, 223), (253, 253), y - 92, y - 236, 21, 2)
    # Sten : douille de chargeur orientable, écrou de canon perforé, ressort et bouton arrière
    a.tour([(166, 17), (167, 20.6), (173, 20.6), (174, 17)], y, 0, 28).tour([(227, 17), (228, 20.6), (234, 20.6), (235, 17)], y, 0, 28)
    a.barre((-50, y, 200), (-30, y, 200), 27, cotes=28).plaque([(176, y - 14), (224, y - 14), (224, y + 14), (176, y + 14)], 30, -44, 3)
    a.tour([(244, 18), (246, 19.6), (254, 19.6), (256, 18)], y, 0, 28)
    a.tour([(-100, 7), (-98, 12), (-92, 16)], y, 0, 24).plaque([(194, y + 18), (206, y + 18), (210, y + 32), (198, y + 34)], 12, -30, 2)
    a.plaque([(-322, y - 40), (-316, y - 40), (-316, y - 12), (-322, y - 12)], 42, 0, 1.4)
    for x in (-1, 1):
        a.barre((x * 9, y - 31, 24), (x * 14, y - 31, 24), 5, cotes=18)
    a.dans('chargeur', 'bruni')
    for h in (-5, 5):
        a.plaque([(181.4, y + h - 1.6), (218.6, y + h - 1.6), (218.6, y + h + 1.6), (181.4, y + h + 1.6)], 130, -140, 0.8)
    a.boite(180, 220, y - 13, y + 13, 5, -217, 1)


def af_mat49(a, y, m):
    a.m('phosphate')
    for x in (-1, 1):
        a.plaque([(-44, y + 14), (80, y + 14), (80, y + 19), (-44, y + 19)], 2.4, x * 19, 1).plaque([(-44, y - 22), (210, y - 22), (210, y - 17), (-44, y - 17)], 2.4, x * 19, 1)
        a.barre((x * 15, y - 33, 196), (x * 20, y - 33, 196), 9, 8, 22)
    a.tour([(222, 15), (224, 17), (234, 17), (236, 14)], y, 0, 24).tour([(384, 12), (386, 15.4), (394, 15.4), (396, 11)], y, 0, 24)
    a.plaque([(-27, y - 44), (-20, y - 44), (-34, y - 90), (-46, y - 100)], 12, 0, 1.6).plaque([(214, y - 118), (226, y - 114), (226, y - 96), (218, y - 94)], 12, 0, 1.6)
    a.creux(12, 20, y + 38, y + 46, 2.4)
    a.dans('chargeur', 'bruni')
    boitier_droit(a, (182, 182), (210, 210), y - 124, y - 222, 20, 2)


def af_skorpion(a, y, m):
    a.m('bruni')
    for x in (-1, 1):
        a.plaque([(-26, y - 2), (140, y - 2), (140, y + 1.6), (-26, y + 1.6)], 2.2, x * 13, 0.8).plaque([(20, y - 24), (112, y - 18), (112, y - 14), (20, y - 19)], 2, x * 13, 0.8)
        a.creux(120, 164, y + 3, y + 9, 5, x * 14)
        a.barre((x * 12, y - 10, -26), (x * 18, y - 10, -26), 7, cotes=20)
    a.trou((0, y + 25, 140), (0, y + 25, 160), 2.6).creux(0, 8, y + 25, y + 34, 2.4).creux(66, 116, y + 12, y + 24, 15)
    selecteur(a, -13, y - 24, 4, 14, 190, 4.4)
    a.plaque([(84, y - 28), (92, y - 24), (92, y - 38), (86, y - 40)], 10, 0, 1.4).tour([(186, 7), (187, 9.4), (194, 9.4), (195, 7)], y, 0, 22)
    a.dans('culasse', 'acier_nu')
    for x in (-1, 1):
        a.crante((x * 17, y + 6, 156), (x * 24, y + 6, 156), 7, 18)
    a.dans('corps')


def af_ppsh(a, y, m):
    a.m('bruni').coupe(lambda s: s.barre((0, y, m - 10), (0, y, m + 8), 6, cotes=20))
    a.tour([(m - 58, 13), (m - 54, 13)], y, 0, 20).creux(256, m - 66, y - 10, y + 13, 28)
    a.apres.append(lambda a: a.tour([(250, 8.6), (m - 38, 8.2)], y, 0, 24))                                                                    # canon visible dans les fentes du manchon
    a.plaque([(-26, y + 14), (-8, y + 14), (-8, y + 34), (-20, y + 34), (-26, y + 26)], 22, 0, 4).plaque([(236, y - 18), (250, y - 18), (250, y + 21), (236, y + 21)], 38, 0, 4)
    a.barre((-20, y - 10, 240), (20, y - 10, 240), 5, cotes=18).plaque([(84, y + 34), (88, y + 34), (88, y + 47), (84, y + 47)], 15, 0, 0.8).creux(80, 92, y + 42, y + 50, 2.4)
    for x in (-1, 1):
        a.plaque([(-10, y + 1), (110, y + 1), (110, y + 6), (-10, y + 6)], 2.4, x * 18, 1)
    a.plaque([(100, y - 44), (110, y - 44), (108, y - 60), (102, y - 60)], 10, 0, 1.4).plaque([(40, y - 46), (48, y - 46), (47, y - 58), (42, y - 58)], 6, 0, 1.2)
    a.dans('culasse', 'acier_nu').barre((36, y + 5.8, 130), (46, y + 6.4, 130), 7, 5.6, 18).dans('chargeur', 'bruni')
    for r in (40, 60, 74):                                          # rainures embouties du tambour
        for x in (-24, 24):
            t = [2 * math.pi * k / 40 for k in range(41)]
            a.tige([(x, y - 90 + r * math.sin(o), 216 + r * math.cos(o)) for o in t], 1.6, 6)
    a.barre((27, y - 90, 216), (31, y - 90, 216), 9, 8, 20).plaque([(210, y - 118), (222, y - 118), (222, y - 62), (210, y - 62)], 3, 28, 1)


def af_thompson(a, y, m):
    a.m('bruni')
    for x in (-1, 1):
        a.plaque([(-44, y - 18), (216, y - 18), (216, y - 14), (-44, y - 14)], 2, x * 18, 0.8)
        a.barre((x * 11, y - 31, 14), (x * 15, y - 31, 14), 5, cotes=18)
    selecteur(a, -13, y - 30, 2, 15, 185, 5)
    selecteur(a, -13, y - 30, 40, 15, 185, 4.4)
    a.creux(134, 200, y + 0.6, y + 7.4, 5, 18.6)
    a.plaque([(-42, y + 30), (-24, y + 30), (-24, y + 36), (-28, y + 39), (-38, y + 39), (-42, y + 36)], 2.4, 7.4, 0.7).plaque([(-42, y + 30), (-24, y + 30), (-24, y + 36), (-28, y + 39), (-38, y + 39), (-42, y + 36)], 2.4, -7.4, 0.7).trou((0, y + 29, -46), (0, y + 29, -20), 2.2)
    a.tour([(m - 22, 9.4), (m - 20, 11.6), (m - 4, 11.6), (m, 10)], y, 0, 24).crante((0, y, 224), (0, y, 238), 17, 22, 0.9)
    a.plaque([(146, y - 42), (156, y - 40), (156, y - 26), (146, y - 24)], 16, 0, 1.6)
    a.m('noyer')
    for x in (-1, 1):
        a.coupe(lambda s: s.tige([(x * 22.4, y - 16, 240), (x * 21, y - 15.4, 300), (x * 20.4, y - 15, 362)], 2.4, 10))
    a.dans('culasse', 'acier_nu').crante((26, y + 4, 160), (38, y + 4, 160), 7, 18).dans('chargeur', 'bruni')
    boitier_droit(a, (107, 107), (143, 143), y - 48, y - 164, 20, 2)
    a.boite(102, 148, y - 175, y - 169, 23, 0, 1)


def af_870(a, y, m):
    a.m('bruni').plaque([(154, y - 40), (162, y - 40), (162, y + 14), (154, y + 14)], 28, 0, 5).crante((0, y - 27, m - 122), (0, y - 27, m - 104), 13.6, 22, 0.9)
    a.plaque([(m - 134, y - 40), (m - 118, y - 40), (m - 118, y - 2), (m - 134, y - 2)], 12, 0, 3)                                            # collier de magasin
    a.plaque([(-8, y - 38), (78, y - 38), (78, y - 32), (-8, y - 32)], 24, 0, 1.4).barre((-15, y - 28, 6), (15, y - 28, 6), 4, cotes=16).barre((-18, y - 26, 100), (18, y - 26, 100), 3.4, cotes=16)
    a.creux(66, 140, y - 40, y - 30, 20).plaque([(70, y - 34), (134, y - 34), (134, y - 31), (70, y - 31)], 19, 0, 1).tour([(m - 6, 11), (m - 5, 12), (m - 1, 12), (m, 11)], y, 0, 26)
    a.plaque([(0, y + 14), (146, y + 13), (146, y + 15.4), (0, y + 17)], 7, 0, 0.6)
    a.dans('culasse', 'noyer')
    for k in range(13):                                             # rainures de prise de la pompe
        z = 266 + k * 11
        a.fuseau([(z, y - 28, 22, 21), (z + 1.6, y - 28, 23.6, 22.6), (z + 5, y - 28, 23.6, 22.6), (z + 6.6, y - 28, 22, 21)], 28, 2.6)
    a.m('acier_nu')
    for x in (-1, 1):
        a.plaque([(150, y - 25), (256, y - 25), (256, y - 20), (150, y - 20)], 2, x * 14, 0.5)
    a.dans('corps')


def af_juxta(a, y, m):
    a.dans('culasse', 'bruni')
    for x in (-10.6, 10.6):
        a.tour([(m - 6, 10.8), (m - 5, 11.8), (m - 1, 11.8), (m, 10.8)], y, x, 26)
    a.m('laiton').tour([(m - 14, 0.6), (m - 13, 2.2), (m - 10, 2.2), (m - 9, 0.6)], y + 12, 0, 14).m('noyer')
    c = a.points['chargeur'][2]
    a.m('bruni').plaque([(c + 196, y - 26), (c + 214, y - 22), (c + 222, y - 10), (c + 200, y - 8)], 22, 0, 3)                                 # embout du devant
    a.dans('corps', 'acier_nu').barre((-22, y - 25, c - 8), (22, y - 25, c - 8), 6, cotes=22)                                             # axe de bascule
    for x in (-1, 1):
        a.plaque(lisser([(-44, y - 6), (-10, y + 4), (20, y + 2), (36, y - 10), (20, y - 24), (-30, y - 22)], 1), 3, x * 20, 1)              # platines
        a.barre((x * 19, y + 2, 2), (x * 24, y + 2, 2), 5, cotes=18)
    a.m('bruni').crante((-13.4, y + 25, -11), (13.4, y + 25, -11), 2.4, 16, 0.5)
    a.lame(lisser([(6, y + 12), (-14, y + 15), (-34, y + 11)], 1), 9, 3.4)


def af_m79(a, y, m):
    c = a.points['chargeur'][2]
    a.dans('culasse', 'olive').tour([(c + 2, 27), (c + 4, 29), (c + 16, 29), (c + 18, 27)], y, 0, 32).tour([(m - 14, 24), (m - 12, 26.4), (m - 2, 26.4), (m, 24.5)], y, 0, 32)
    a.m('bruni').plaque([(m - 24, y + 22), (m - 2, y + 22), (m - 6, y + 29), (m - 20, y + 29)], 12, 0, 1.4)
    for x in (-1, 1):                                               # montants du cadre de hausse, curseur
        a.plaque([(c + 122, y + 30), (c + 128, y + 30), (c + 125, y + 92), (c + 119, y + 92)], 3, x * 12, 0.7)
        a.plaque([(m - 19, y + 26), (m - 5, y + 26), (m - 8, y + 42), (m - 16, y + 42)], 2, x * 6, 0.6)
        a.crante((x * 13, y + 56, c + 124), (x * 19, y + 56, c + 124), 5, 16)
    a.boite(c + 119, c + 130, y + 53, y + 60, 25, 0, 1).boite(c + 112, c + 122, y + 24, y + 36, 30, 0, 2)
    a.dans('corps', 'bruni').barre((-22, y - 32, c - 8), (22, y - 32, c - 8), 6.4, cotes=22).plaque([(-40, y + 2), (-6, y + 18), (-8, y + 25), (-24, y + 20), (-44, y + 8)], 9, 0, 2)   # axe, levier d'ouverture
    for x in (-1, 1):
        a.plaque([(-40, y - 26), (c - 14, y - 32), (c - 14, y + 10), (-40, y - 10)], 3, x * 18.6, 1.6)


def af_rpg7(a, y, m):
    a.m('olive').tour([(m - 14, 23), (m - 12, 25.6), (m - 2, 25.6), (m, 24)], y, 0, 30).m('bruni')
    for z in (-172, -30, 58):
        a.tour([(z, 21), (z + 1, 26), (z + 13, 26), (z + 14, 21)], y, 0, 28).boite(z + 1, z + 13, y + 20, y + 32, 12, 0, 1.6).barre((-9, y + 27, z + 7), (9, y + 27, z + 7), 2.6, cotes=12)      # colliers vissés
    a.tour([(-420, 35), (-418, 38), (-408, 38), (-406, 35)], y, 0, 28)
    a.plaque([(-14, y - 24), (-26, y - 40), (-34, y - 52), (-28, y - 54), (-14, y - 42)], 9, 0, 1.6)                                          # chien extérieur
    a.barre((-12, y - 31, 44), (12, y - 31, 44), 3.4, cotes=14).barre((-13, y - 32, 6), (13, y - 32, 6), 4, cotes=16)
    a.plaque([(-116, y + 84), (-98, y + 84), (-98, y + 90), (-116, y + 90)], 24, 0, 1.6).creux(-116, -96, y + 60, y + 82, 9).plaque([(-112, y + 64), (-101, y + 64), (-101, y + 71), (-112, y + 71)], 21, 0, 1)   # hausse à cadre et curseur
    a.barre((-26, y + 4, -40), (-34, y + 4, -40), 6, cotes=18)
    a.trou((0, y, m - 40), (0, y, m + 6), 20.4, 26)
    a.dans('chargeur', 'olive').tour([(m + 88, 42.8), (m + 90, 43.8), (m + 98, 43.8), (m + 100, 42.8)], y, 0, 32).tour([(m - 30, 19.6), (m + 4, 19.6)], y, 0, 26)
    a.tour([(m + 166, 42.5), (m + 168, 43.6), (m + 172, 43.6), (m + 174, 42)], y, 0, 32).m('acier_nu').tour([(m + 300, 9), (m + 318, 8.6), (m + 328, 5)], y, 0, 20)


def af_rpg2(a, y, m):
    a.m('bruni').tour([(m - 14, 22), (m - 12, 24.4), (m - 2, 24.4), (m, 23)], y, 0, 28)
    for z in (-30, 56):
        a.tour([(z, 20.6), (z + 1, 24.6), (z + 9, 24.6), (z + 10, 20.6)], y, 0, 28)
    a.plaque([(-12, y - 22), (-24, y - 36), (-34, y - 50), (-28, y - 53), (-10, y - 38)], 8, 0, 1.4).barre((-10, y - 28, 40), (10, y - 28, 40), 3.4, cotes=14)
    a.creux(58, 76, y + 30, y + 36, 7).creux(58, 76, y + 41, y + 47, 7).plaque([(56, y + 18), (80, y + 18), (76, y + 25), (60, y + 25)], 18, 0, 1.6)
    a.dans('chargeur', 'olive').tour([(m + 86, 40.2), (m + 88, 41.4), (m + 96, 41.4), (m + 98, 40.2)], y, 0, 32)


def af_faust(a, y, m):
    a.m('olive').tour([(300, 22), (302, 25), (314, 25), (316, 22)], y, 0, 28).m('bruni')
    a.tour([(112, 20.6), (113, 23.6), (119, 23.6), (120, 20.6)], y, 0, 28).tour([(200, 20.6), (201, 23.6), (207, 23.6), (208, 20.6)], y, 0, 28)
    a.creux(190, 212, y + 58, y + 66, 5).creux(190, 212, y + 74, y + 82, 5).creux(190, 212, y + 90, y + 97, 5)                              # crans 30, 60, 80 m
    a.plaque([(118, y + 30), (150, y + 30), (146, y + 38), (124, y + 38)], 10, 0, 1.6).barre((-9, y + 27, 196), (9, y + 27, 196), 3, cotes=14).barre((7, y + 27, 140), (13, y + 27, 140), 4.6, cotes=16)
    a.dans('chargeur', 'olive').tour([(368, 74), (369, 76), (376, 76), (378, 74.5)], y, 0, 40).tour([(498, 40), (500, 42.4), (506, 41), (508, 38)], y, 0, 36).tour([(426, 74.5), (428, 75.6), (432, 75), (434, 72)], y, 0, 40)


def af_tube_lr(a, y, m):
    """Bazookas : grillage de bouche, contacts, viseur, colliers, dossier d'épaule."""
    r = 32 if a.id == 'bazooka_m9' else 47
    ar = a.points['tuyere'][2]
    a.m('olive')
    for z in (ar + 60, ar + 180, ar + 318, m - 160):
        a.tour([(z, r - 2), (z + 1, r + 2.6), (z + 9, r + 2.6), (z + 10, r - 2)], y, 0, 32)
    a.m('bruni').boite(ar + 14, ar + 60, y + r - 3, y + r + 14, 22, 0, 2.4).barre((-12, y + r + 6, ar + 40), (12, y + r + 6, ar + 40), 4, cotes=16)      # loquet de queue de roquette
    a.tige([(8, y - r - 2, 0), (10, y - r - 4, -120), (8, y - r, -300), (10, y + r * 0.2 - r, ar + 60)], 2.4, 8)                                       # fil d'allumage
    t = [2 * math.pi * k / 40 for k in range(41)]
    a.tige([((r + 5) * math.cos(o), y + (r + 5) * math.sin(o), ar + 3) for o in t], 3, 8)
    x = -r - 14
    a.crante((x, y + 20, 58), (x, y + 20, 70), 12, 24).crante((x, y + 20, -26), (x, y + 20, -12), 13, 24).tour([(-34, 9), (-26, 12)], y + 20, x, 22).crante((x - 8, y + 6, 14), (x - 18, y + 6, 14), 7, 18)
    a.barre((-12, y - r - 8, 66), (12, y - r - 8, 66), 3, cotes=14)


def af_m72(a, y, m):
    a.m('olive')
    for z in (-60, 40, 160, 280):
        a.tour([(z, 38), (z + 1, 42.4), (z + 5, 42.4), (z + 6, 38)], y, 0, 32)
    a.coupe(lambda s: [s.plaque([(-128, y + h), (-108, y + h), (-108, y + h + 10), (-128, y + h + 10)], 11, 0, 0) for h in (64, 78, 91)])      # œilletons de la hausse
    a.creux(m - 64, m - 44, y + 70, y + 92, 14)
    a.m('noir').plaque([(-92, y + 56), (-46, y + 53), (-42, y + 57), (-88, y + 62.4)], 14, 0, 1.4)
    a.m('olive').barre((-17, y + 38, -470 + 126), (17, y + 38, -470 + 126), 4, cotes=16).m('acier_nu').barre((-14, y + 44, -118), (14, y + 44, -118), 3.4, cotes=14)
    a.m('noir').tour([(m - 10, 41), (m - 9, 43.4), (m - 1, 43.4), (m, 41)], y, 0, 32)


def af_carl(a, y, m):
    a.m('olive')
    for z in (-300, -110, 150, 380):
        a.tour([(z, 44), (z + 1, 51), (z + 13, 51), (z + 14, 44)], y, 0, 34)
    a.m('bruni').tour([(-392, 54), (-390, 57), (-376, 57), (-374, 54)], y, 0, 34).boite(-396, -340, y + 46, y + 64, 26, 0, 3).barre((-15, y + 58, -350), (15, y + 58, -350), 5, cotes=18)     # verrou du venturi
    a.tige([(24, y - 48, -60), (26, y - 48, -200), (24, y - 46, -360)], 6, 12)                                                              # tube du mécanisme de mise de feu
    a.plaque([(-20, y + 44), (-4, y + 44), (-4, y + 74), (-16, y + 74)], 14, -26, 1.4).creux(-22, -2, y + 58, y + 70, 5, -26).plaque([(330, y + 44), (344, y + 44), (340, y + 78), (334, y + 78)], 8, -26, 1.2)
    a.crante((-66, y + 60, 40), (-66, y + 70, 40), 11, 22).crante((-66, y + 46, -34), (-66, y + 46, -22), 18, 28).tour([(100, 17), (102, 18.6), (112, 18.6), (113, 16.5)], y + 46, -66, 26)
    a.barre((-13, y - 53, 78), (13, y - 53, 78), 3.6, cotes=14)
    a.m('noir')
    for k in range(6):
        a.plaque([(-212 + k * 13, y - 82), (-206 + k * 13, y - 82), (-206 + k * 13, y - 86), (-212 + k * 13, y - 86)], 48, 0, 1)
    a.tour([(m - 6, 51), (m - 5, 54), (m + 0, 54)], y, 0, 34)


def af_sa7(a, y, m):
    a.m('olive')
    for z in (-560, -300, -60, 200, 440):
        a.tour([(z, 34), (z + 1, 38.4), (z + 11, 38.4), (z + 12, 34)], y, 0, 32)
    a.m('bruni').crante((0, 24, 328), (0, 24, 340), 21, 24).barre((-22, 30, 90), (22, 30, 90), 4.6, cotes=18)
    a.boite(76, 90, y + 32, y + 40, 24, -14, 1.6).boite(296, 310, y + 32, y + 40, 22, -14, 1.6).creux(70, 96, y + 52, y + 74, 12, -20).trou((-20, y + 64, 290), (-20, y + 64, 316), 6, 20)
    a.m('noir').tour([(m - 14, 41), (m - 12, 43), (m - 2, 43), (m, 38)], y, 0, 32)
    a.m('toile').lame([(-540, y - 38), (-420, y - 74), (-240, y - 86), (-60, y - 60), (-20, y - 38)], 26, 2.4)


AFFINER = {'rpd': af_rpd, 'pkm': af_pkm, 'ss77': af_ss77, 'mg42': af_mg, 'mg42_59': af_mg, 'm60': af_m60, 'dp28': af_dp, 'bren_mk2': af_bren, 'bar_m1918': af_bar, 'uzi': af_uzi, 'fbp_m948': af_tube, 'sten_mk2': af_tube, 'mp40': af_tube, 'mat_49': af_mat49,
           'skorpion_vz61': af_skorpion, 'ppsh41': af_ppsh, 'thompson': af_thompson, 'remington_870': af_870, 'double_barrel_12ga': af_juxta, 'sawed_off_12ga': af_juxta, 'm79': af_m79, 'rpg7': af_rpg7, 'rpg_2': af_rpg2, 'panzerfaust': af_faust,
           'bazooka_m9': af_tube_lr, 'm20_bazooka': af_tube_lr, 'm72_law': af_m72, 'carl_gustaf_m2': af_carl, 'sa7_grail': af_sa7, 'm16a2': af_m16a2, 'r1_fal': af_fal, 'hk_g3a3': af_g3, 'svd_dragunov': af_svd, 'sks_45': af_sks, 'vz_58': af_vz58}


def finir(a):
    """Relie chaque anneau de bretelle à la surface la plus proche par une patte et son embase."""
    from mathutils.bvhtree import BVHTree
    from formes import B
    for nom in ('anneau_av', 'anneau_ar'):
        p = a.points.get(nom, (0, 0, 0))
        if p == (0, 0, 0) or a.id in ('panzerfaust', 'webley_mk6') or a.id[:4] in ('opt_', 'gren', 'doui'):
            continue
        a.dans('culasse' if a.verrou == 3 and nom == 'anneau_av' else 'corps', 'bruni')
        T = BVHTree.FromBMesh(a.bm[a.partie])
        x, y, z = p
        C, e = [], a.rayon_anneau.get(nom, 8) * 0.6                    # demi-hauteur de l'anneau
        for dy, d in ((e + 1.6, (0, 1, 0)), (-e - 1.6, (0, -1, 0)), (0, (-math.copysign(1, x), 0, 0)) if x else (e + 1.6, (0, 1, 0))):
            o = (x + d[0] * 2, y + dy, z)
            h = T.ray_cast(B(*o), B(*d), 80)
            if h[0] is not None:
                C.append((h[3], (x, y + math.copysign(e, dy) * (dy != 0), z), tuple(o[k] + d[k] * (h[3] + 1.5) for k in range(3)), d))
        if not C:
            continue
        _, u, v, d = min(C)
        a.barre(u, v, 2.6, 3, 12)
        q = tuple(v[k] - d[k] * 1.2 for k in range(3))
        a.barre(tuple(v[k] - d[k] * 3.4 for k in range(3)), tuple(v[k] + d[k] * 1.5 for k in range(3)), 5.6, 7, 16)
    return a.dans('corps')


def tout(seules=None):
    """Tous les modèles, détails posés."""
    P, F = pistolet, fusil
    L = [
        P('makarov', 26, 24, 23, [(-35, 4), (-24, -4), (-20, -14), (-32, -50), (-38, -72), (-37, -80)], [(30, -2), (26, -20), (15, -28), (10, -50), (7, -80)], (18, 75, 31), arriere=39, bombe=(8, 2.6), cadre=30, stries=(10, 2.0)),
        P('tt33', 29, 25, 22, [(-46, 10), (-34, -2), (-28, -16), (-34, -48), (-40, -76)], [(34, -2), (30, -22), (13, -26), (9, -50), (6, -76)], (20, 66, 28), 'polymere', 48, bombe=(9, 2.2), cadre=34, stries=(9, 2.2)),
        P('browning_hp', 31, 24, 25, [(-46, 12), (-30, 0), (-28, -12), (-40, -46), (-50, -70), (-48, -78)], [(24, -2), (21, -20), (8, -25), (1, -46), (-7, -78)], (18, 66, 27), 'noyer_quad', 46, bombe=(10, 2.2), cadre=24, stries=(10, 2.2), chien='anneau'),
        P('star_bm', 30, 23, 23, [(-50, 12), (-54, 8), (-34, -4), (-32, -16), (-48, -46), (-58, -68), (-56, -76)], [(20, -2), (17, -14), (4, -22), (-10, -48), (-24, -78)], (14, 60, 28), 'noyer_quad', 44, bombe=(9, 2.2), cadre=30, stries=(9, 2.2)),
        P('m1911a1', 33, 25, 23, [(-52, 12), (-54, 7), (-32, -6), (-28, -18), (-42, -58), (-53, -80), (-50, -86)], [(32, -2), (27, -20), (11, -30), (2, -54), (-7, -88)], (20, 64, 30), 'bakelite_quad', 52, 'phosphate', bombe=(10, 2.1), cadre=38, stries=(11, 2.1)),
        P('p38', 30, 25, 25, [(-46, 8), (-36, -4), (-32, -18), (-40, -52), (-50, -76), (-48, -86)], [(20, -4), (15, -24), (5, -30), (3, -56), (0, -88)], (18, 66, 33), 'bakelite', 52, nu=62, bombe=(9, 2.4), stries=(6, 3)),
        P('beretta_m9', 34, 26, 27, [(-48, 12), (-36, 0), (-34, -14), (-44, -54), (-52, -88)], [(24, -4), (20, -22), (10, -28), (2, -58), (-8, -92)], (20, 74, 28), 'poly_quad', 54, nu=11, bombe=(9, 2.3), cadre=22, stries=(8, 2.8), chien='anneau'), webley_mk6(),
        ak('akm'), ak('akms', 'pliante'), ak('type_56', cache='', butt=(35, -62)), ak('ak74', chargeur='bakelite', arc=(126, 14, 164, 24, 62), cache='frein', calibre=2.8, butt=(64, -28)), ak('r4_galil', 'tubes', 'polymere', 'polymere', (136, 8, 172, 20, 61), 'cage', 2.8, True), vz_58(),
        r1_fal(), hk_g3a3(), m16a2(), sks_45(), svd_dragunov(),
        F('m1_garand', -330, 54, bout_bois=100, verrou=False, magasin='plat', bagues=(0.72,), butt=(28, -95), garde=(-6, 58, 34), hausse_=False, guidon_z=34), F('m1_carbine', -310, 46, bout_bois=170, verrou=False, magasin='', bagues=(0.9,), calibre=3.9, longue_boite=130, butt=(25, -80), garde=(-2, 58, 26), hausse_=False), bar_m1918(),
        rpd(), pkm(), ss77(), mg('mg42'), mg('mg42_59'), m60(), dp28(), bren_mk2(),
        uzi(), fbp_m948(), mat_49(), tubulaire('sten_mk2', -330, 54, 18, -90, 240, 90, 200, 26, 190, 34, 'sten', mat='phosphate', puits_gauche=True), mp40(), skorpion_vz61(), ppsh41(), thompson(),
        remington_870(), juxtapose('double_barrel_12ga', -345), juxtapose('sawed_off_12ga', -190, True), m79(),
        F('hunting_bolt_308', -340, 50, bout_bois=330, dessus=False, bagues=(), butt=(24, -98), mire='lame', hausse_=False), F('lee_enfield_no4', -335, 52, bout_bois=82, magasin='dix', bagues=(0.45, 0.78), levier_z=-34, butt=(10, -122), guidon_z=55, guidon_h=32, hausse_=False), F('smle_mk3', -335, 52, bout_bois=8, mire='lame', magasin='dix', bagues=(0.5,), levier_z=-34, butt=(12, -106)),
        F('kar98k', -335, 52, bout_bois=70, mat='noyer', bagues=(0.5, 0.86), mire='tunnel'), F('gewehr_98', -335, 52, bout_bois=95, coude=False, bagues=(0.45, 0.8), mire='lame'), F('mosin_m44', -330, 52, bout_bois=110, coude=False, magasin='saillant', bagues=(0.4, 0.85), levier_z=36, butt=(5, -100), pistolet_=False, mire='globe'), F('mosin_m1891', -335, 52, bout_bois=90, coude=False, magasin='saillant', bagues=(0.35, 0.65, 0.9), levier_z=36, butt=(10, -97), pistolet_=False, mire='lame'), F('mosin_9130', -335, 52, bout_bois=90, coude=False, magasin='saillant', bagues=(0.4, 0.85), levier_z=36, butt=(10, -97), pistolet_=False, mire='globe'),
        rpg7(), rpg_2(), panzerfaust(), bazooka('bazooka_m9', 32, -800), bazooka('m20_bazooka', 47, -780), m72_law(), carl_gustaf_m2(), sa7_grail(),
        pso_1(), pgo_7(), suit(), lunette('opt_hensoldt', 230, 13, 17, 18, 'phosphate', oeilleton=True), lunette('opt_chasse4x', 290, 12.7, 20, 18), lunette('opt_zf39', 270, 13.2, 20, 17, tourelles=(13, 15)),
        grenade_f1(), grenade_mk2(), grenade_m67(), grenade_m24(),
        douille('douille_762x39', 38.7, 5.65, 5.1, 4.3), douille('douille_762x51', 51.2, 6.0, 5.8, 4.35), douille('douille_545x39', 39.8, 5.0, 4.6, 3.15), douille('douille_9x19', 19.2, 4.96, 4.9, 4.8, 0.8), douille('douille_12', 65, 10.2, 10, 10, plastique=True),
    ]
    m1 = next(a for a in L if a.id == 'm1_carbine')                                 # chargeur droit de quinze coups
    m1.trajet = (chargeurs.droit(91, 6, 89, -62), 46.5, 17)
    m1.dans('chargeur', 'bruni').plaque([(67.8, 6), (114.2, 6), (112.2, -62), (65.8, -62)], 17, 0, 1.4).dans('corps')
    m1.points['chargeur'] = (0, 0, 90)
    ch = next(a for a in L if a.id == 'hunting_bolt_308')
    ch.points['lunette'] = (0, 80, 40)
    return [detailler(chargeurs.creuser(finir(affiner(a))).percer()) for a in L + chargeurs.modeles() if not seules or a.id in seules]
