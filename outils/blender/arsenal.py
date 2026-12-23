# Les armes, pièce par pièce, aux cotes publiées (longueur totale, longueur du canon : table COTES, mm). Le reste des formes est DÉCLARÉ d'après les plans et photos publics.
import math
from details import detailler
from formes import Arme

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
    for k in range(nervures):                                      # nervures embouties, des deux côtés
        t = (k + 1) / (nervures + 1)
        for x in (-1, 1):
            a.tige([(x * large / 2, v[1] * (1 - t) + w[1] * t, v[0] * (1 - t) + w[0] * t) for v, w in zip(av[1:-1], ar[1:-1])], 1.3, 6)
    b, c = av[-1], ar[-1]
    a.plaque([(c[0] - 2, c[1] + 1), (b[0] + 2, b[1] + 1), (b[0] + 1, b[1] - 5), (c[0] - 1, c[1] - 5)], large + 4, 0, 1.2)
    a.dans('corps')
    return a


def poignee(a, mat, z=0, y=22, h=92, prof=36, large=30, angle=14):
    s, c = math.sin(math.radians(angle)), math.cos(math.radians(angle))
    P = [(-prof / 2, 0), (-prof / 2 - 3, -14), (-prof / 2 + 1, -34), (-prof / 2 - 1, -h + 8), (-prof / 2 + 5, -h), (prof / 2 - 3, -h + 3), (prof / 2 - 2, -h * 0.6), (prof / 2 - 5, -h * 0.35), (prof / 2, 0)]
    return a.m(mat).plaque([(z + u * c + v * s, y + v * c - u * s) for u, v in P], large, 0, 9, 3)


def guidon(a, z, y, h=26, oreilles=True):
    a.m('bruni').boite(z - 8, z + 8, y, y + h * 0.45, 10)
    a.barre((0, y + h * 0.4, z), (0, y + h, z), 1.4, cotes=6)
    if oreilles:
        for x in (-6, 6):
            a.plaque([(z - 6, y + h * 0.3), (z + 6, y + h * 0.3), (z + 4, y + h + 2), (z - 4, y + h + 2)], 1.6, x, 0.5)
    return a


def anneau(a, nom, x, y, z, r=8):
    """Anneau de bretelle ; son centre est le point d'attache de la sangle."""
    a.m('bruni')
    t = [2 * math.pi * i / 10 for i in range(11)]
    a.tige([(x, y + r * 0.6 * math.sin(o), z + r * math.cos(o)) for o in t], 1.3, 6)
    a.points[nom] = (x, y, z)
    return a


def crosse_bois(a, z0, y0, butt, mat='noyer', h=62, chute=34, large=21, col=20, bride=True):
    """Crosse pleine avec sa plaque de couche ; z0 : raccord avec la boîte."""
    L = z0 - butt
    a.m(mat).fuseau([(z0, y0, col, 15), (z0 - L * 0.16, y0 - 3, col - 1, 16), (z0 - L * 0.32, y0 - chute * 0.36, col + 3, 18), (z0 - L * 0.6, y0 - chute * 0.72, col + (h - col) * 0.38, large - 0.5), (butt + 7, y0 - chute, h * 0.98, large), (butt + 5, y0 - chute, h, large)], 20, 2.6)
    if bride:
        a.m('bruni').fuseau([(butt + 5, y0 - chute, h + 0.5, large + 0.4), (butt + 1.5, y0 - chute, h + 0.5, large + 0.4), (butt, y0 - chute, h - 2, large - 1.5)], 20, 2.6)
    return a


def taille(a, S, mat='noyer', cotes=20, carre=2.5):
    """Pièce de bois ou de plastique relevée sur un profil : [(z, haut, bas, demi-largeur), …]."""
    return a.m(mat).fuseau([(z, (h + b) / 2, (h - b) / 2, w) for z, h, b, w in S], cotes, carre)


def couche(a, z, haut, bas, w, ep=5):
    """Plaque de couche au bout de la crosse."""
    c, d = (haut + bas) / 2, (haut - bas) / 2
    return a.m('bruni').fuseau([(z, c, d + 0.5, w + 0.5), (z - ep + 1.5, c, d + 0.5, w + 0.5), (z - ep, c, d - 2, w - 1.5)], 20, 2.6)


# ---- armes de poing : z de la bouche = (longueur − arrière) ; dos et devant de la poignée relevés (z, y) de haut en bas
def pistolet(ident, h_canon=32, h_glissiere=22, large=24, dos=(), devant=(), garde=(20, 70, 26), plaquette='bakelite', arriere=42, chien=True, mat='bruni', canon_nu=0, rond=False):
    L, C = COTES[ident]
    a = Arme(ident, bouche=(0, h_canon, L - arriere), ejection=(9, h_canon + 6, 34), chargeur=(0, -20, 2), lunette=(0, h_canon + 12, 0))
    b, m = -arriere, L - arriere
    ms = m - 12 if canon_nu < 40 else m - canon_nu - 2                  # bout de la carcasse
    y0, y1 = h_canon - h_glissiere * 0.5, h_canon + h_glissiere * 0.5
    a.course = min(48, C * 0.42)
    dos, devant = lisser(list(dos)), lisser(list(devant))
    a.m(mat).plaque([(b + 6, y0), (b, y0 - 4)] + dos + devant[::-1] + [(garde[0] + 2, y0 - 12), (ms - 10, y0 - 11), (ms, y0 - 8), (ms + 4, y0)], large * 0.72, 0, 1.6)
    k = lambda P, y: next((p[0] + (q[0] - p[0]) * (y - p[1]) / (q[1] - p[1] or 1) for p, q in zip(P, P[1:]) if q[1] <= y <= p[1]), P[-1][0])
    ht = y0 - 9
    dedans = lambda P, d, b: [(k(P, ht) + d, ht)] + [(z + d, y) for z, y in P if ht - 2 > y > b]
    bas = min(y for _, y in dos)
    for x in (-1, 1):                                               # plaquettes
        g = dedans(dos, 1.5, bas - 1) + dedans([(min(z, 17), y) for z, y in devant], -2, bas - 9)[::-1]
        a.plaquettes = g
        a.m(plaquette).plaque(lisser(g + g[:1], 1)[:-1], 9, x * (large * 0.36 + 0.4), 4.2, 5)
        c = (sum(p[0] for p in g) / len(g), (bas + y0) / 2)
        a.m('bruni').barre((x * (large * 0.36 + 4), c[1], c[0]), (x * (large * 0.36 + 5.2), c[1], c[0]), 3)
    z0, z1, p = garde
    a.m(mat).lame(lisser([(z0 - 3, y0 - 11 - p * 0.8), (z0 + 6, y0 - 11 - p * 1.03), (z1 - 18, y0 - 11 - p * 1.03), (z1 - 3, y0 - 11 - p * 0.84), (z1 + 1, y0 - 11 - p * 0.35), (z1 - 4, y0 - 10)]), 9, 2.4)
    c = z0 + (z1 - z0) * 0.5
    detente(a, c + 2, y0 - 9, p * 0.84, 8)
    a.dans('culasse', mat)
    if canon_nu:                                                    # P38, Beretta : canon dégagé
        a.plaque([(b, y0), (m - canon_nu, y0), (m - canon_nu, y0 + 9), (34, y1 - 5), (b + 4, y1)], large, 0, 3)
        a.plaque([(b, y0 + 2), (b + 40, y0 + 2), (b + 38, y1 + 0.5), (b + 5, y1 + 0.5)], large + 0.6, 0, 2.5)
        a.dans('corps').canon(20, m, h_canon, 8.5, 7.5, 4.5)
    elif rond:                                                      # TT‑33, M1911 : dessus arrondi
        a.fuseau([(b, h_canon, h_glissiere / 2, large / 2 - 1), (b + 2, h_canon, h_glissiere / 2, large / 2), (m - 3, h_canon, h_glissiere / 2, large / 2), (m, h_canon, h_glissiere / 2 - 2, large / 2 - 2)], 20, 3.6)
        a.dans('corps').canon(m - 8, m + 1.5, h_canon, 7.5, 7, 4.5)
    else:
        a.plaque([(b, y0), (m - 6, y0), (m, y0 + 5), (m, y1 - 3), (m - 4, y1), (b + 5, y1)], large, 0, 3.2)
        a.dans('corps').canon(m - 8, m + 1.5, h_canon, 6.5, 6.3, 4.4)
    if canon_nu < 40:                                               # fenêtre d'éjection creusée, chambre du canon au fond
        a.dans('culasse').creux(22, 50, h_canon + 0.5, y1 + 4, large * 0.72, large * 0.3)
        a.dans('corps', 'acier_nu').fuseau([(20, h_canon + 1, h_glissiere * 0.37, 6.4), (52, h_canon + 1, h_glissiere * 0.37, 6.4)], 20, 4)
        a.m('noir').boite(20.5, 21.2, h_canon - 2, h_canon + 4, 9)
    a.dans('corps', mat).tour([(ms - 6, 5.2), (ms + 4.6, 5.2), (ms + 5.4, 4.2)], y0 + 0.5)                                             # bout de la tige-guide
    a.dans('culasse', mat).creux(b - 2, m + 9, y0 - 0.2, y0 + 0.9, 3, large / 2 + 0.7).creux(b - 2, m + 9, y0 - 0.2, y0 + 0.9, 3, -large / 2 - 0.7)   # joint carcasse-glissière
    for i in range(7):                                              # stries d'armement
        for x in (-1, 1):
            a.creux(b + 8 + i * 3.2, b + 9.7 + i * 3.2, y0 + 2.6, y1 - (5 if rond else 3), 2.4, x * (large / 2 + 0.3))
    a.m(mat).plaque([(b + 10, y1 - 1), (b + 21, y1 - 1), (b + 19, y1 + 2.4), (b + 17, y1 + 3.8), (b + 12, y1 + 3.8)], 13).creux(b + 8, b + 24, y1 + 1.6, y1 + 6, 3)
    if canon_nu > 40:
        a.dans('corps')
    g0 = h_canon + 6 if canon_nu else y1 - 1
    a.plaque([(m - 17, g0), (m - 5, g0), (m - 7, y1 + 2.6), (m - 10, y1 + 2.9)], 3, 0, 0.6)
    a.dans('corps')
    if chien:
        if ident in ('browning_hp', 'beretta_m9'):                  # chien annulaire
            a.m(mat).barre((-3.4, y0 + 14, b - 3), (3.4, y0 + 14, b - 3), 5.4, cotes=20).plaque([(b + 5, y0 + 3), (b - 5, y0 + 12), (b - 1, y0 + 16), (b + 6, y0 + 9)], 6.8, 0, 0.8).creux(b - 5.2, b - 0.8, y0 + 11.8, y0 + 16.2, 20)
        else:
            a.m(mat).plaque([(b + 4, y0 + 2), (b - 1, y0 + 9), (b - 8, y0 + 13), (b - 8.6, y0 + 16), (b - 4, y0 + 18), (b + 2, y0 + 16), (b + 7, y0 + 6)], 7.4, 0, 1.3)
            for q in range(4):
                a.creux(b - 9 + q * 1.8, b - 8.3 + q * 1.8, y0 + 13.5 + q * 1.1, y0 + 25, 9)
    r0, r1, f0, f1 = k(dos, -14), k(dos, bas), k(devant, -14), k(devant, devant[-1][1])
    a.dans('chargeur', 'bruni').plaque([(r0 + 6, -12), (r1 + 6, bas), (f1 - 5, bas), (f0 - 5, -12)], large * 0.5, 0, 1)
    a.plaque([(r1 + 2, bas + 0.5), (r1 + 2, bas - 4.5), (f1 + 2, bas - 4.5), (f1 + 2, bas + 0.5)], large * 0.75, 0, 1.4)
    return a.dans('corps')


def webley_mk6():
    L, C = COTES['webley_mk6']
    m, h = L - 62, 42
    a = Arme('webley_mk6', bouche=(0, h, m), ejection=(0, h, 30), chargeur=(0, h - 10, 38))
    a.verrou = 3
    a.m('bruni').plaque([(56, h + 11), (m - C + 6, h + 11), (m - C + 6, h - 28), (56, h - 28)], 17, 0, 2).plaque([(m - C + 2, h + 9), (m, h + 9), (m, h - 9), (m - 10, h - 12), (m - C + 2, h - 15)], 15, 0, 3).canon(m - 4, m + 0.6, h, 8, 8, 5.8)
    a.plaque([(m - C + 2, h + 14), (-34, h + 14), (-40, h - 4), (-30, h - 30), (12, h - 34), (m - C + 4, h - 26), (m - C + 4, h - 18), (16, h - 22), (16, h + 10), (m - C + 2, h + 10)], 17, 0, 2)
    a.dans('chargeur').tour([(18, 20), (19, 21.5), (54, 21.5), (57, 19)], h - 13, 0, 24)
    a.m('noir')
    for k in range(6):
        o = math.pi / 3 * k
        a.tour([(17, 5.6), (57.4, 5.6)], h - 13 + 13 * math.sin(o), 13 * math.cos(o), 10)
    poignee(a.dans('corps'), 'bakelite', -20, h - 26, 92, 36, 30, 26)
    pontet(a, 4, 44, h - 33, 24, 8)
    a.m('bruni').plaque([(-36, h + 4), (-52, h + 18), (-48, h + 22), (-34, h + 12)], 8).boite(m - 12, m - 3, h + 9, h + 17, 2.5).boite(-34, -24, h + 14, h + 18, 12)
    return anneau(a, 'anneau_ar', 0, h - 118, -42, 7)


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
    a.m('bruni').plaque([(4, y - 6), (90, y - 18), (90, y - 23), (8, y - 16)], 2, 17, 0.5)                                                 # sélecteur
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
    a.barre((0, y + 34, zf), (0, y + 47, zf), 1.2, cotes=6)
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
    chargeur_courbe(a, 120, 32, 196, 56, 25, 10, 50, 'phosphate', 1)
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
    a.dans('chargeur', 'phosphate').plaque([(118, 36), (196, 36), (190, -84), (120, -96)], 25, 0, 2).plaque([(118, -94), (192, -82), (192, -88), (118, -101)], 28, 0, 1)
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
    for z in range(168, 436, 14):
        a.tour([(z, 32.2 - (z - 160) * 0.026), (z + 5, 32.2 - (z - 160) * 0.026)], y + 2, 0, 20)
    a.m('phosphate').canon(440, m - 2, y, 9.5, 8.5, 2.8).tour([(m - 42, 10), (m - 40, 11), (m - 3, 11), (m, 10)], y)
    a.plaque([(452, y - 10), (490, y - 10), (482, y + 14), (470, y + 56), (462, y + 56), (452, y + 14)], 10, 0, 2)
    a.m('polymere').plaque([(-60, y + 14), (but + 6, y + 12), (but, y + 4), (but, y - 112), (but + 8, y - 118), (but + 34, y - 104), (-60, y - 26)], 34, 0, 9, 3)
    poignee(a, 'poly_quad', -6, 30, 94, 36, 28, 22)
    pontet(a, 18, 76, 29, 24)
    a.dans('culasse', 'phosphate').boite(42, 94, y - 7, y + 7, 8, 8.8, 1).dans('corps').m('phosphate').boite(-52, -34, y + 18, y + 24, 34)
    chargeur_courbe(a, 104, 24, 168, 60, 22, 4, 14, 'phosphate', 2)
    anneau(a, 'anneau_av', 0, y - 18, 466)
    return anneau(a, 'anneau_ar', 0, y - 112, but + 40)


# ---- fusils à crosse pleine : verrou, SKS, Garand…
def fusil(ident, but=-330, y=52, mat='noyer', bout_bois=60, dessus=True, verrou=True, coude=True, magasin='plat', bagues=(0.55, 0.8), calibre=4, longue_boite=150, levier_z=8, semi=False, guidon_h=24, butt=(12, -106), pistolet_=True, garde=(-6, 58, 38), guidon_z=20):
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
    a.m('noir').boite(20, 104, y + 4, y + 16.2, 17, 0, 1)
    for f in bagues:
        z = longue_boite + (zb - longue_boite) * f
        e = 1 + 0.6 * (1 - f)
        a.m('bruni').fuseau([(z, y - 5, 19 + 2.6 * e, 19 + 2.6 * e), (z + 14, y - 5, 18.6 + 2.2 * e, 18.6 + 2.2 * e)], 20, 2.4)
    a.fuseau([(zb - 4, y - 6, 16, 15), (zb + 10, y - 5, 15, 13), (zb + 13, y - 3, 11, 10)], 18, 2.4)
    guidon(a, m - guidon_z, y + 6, guidon_h)
    a.m('bruni').plaque([(longue_boite + 26, y + 12), (longue_boite + 92, y + 11), (longue_boite + 92, y + 16), (longue_boite + 30, y + 24)], 15)
    pontet(a, garde[0], garde[1], 6, garde[2], 12)
    if magasin == 'plat':
        a.dans('chargeur', 'bruni').plaque([(52, 9), (142, 10), (140, 3), (54, 2)], 26, 0, 1.4)
    elif magasin == 'saillant':                                     # Mosin : magasin en ligne
        a.dans('chargeur', 'bruni').plaque([(56, 12), (140, 12), (134, -18), (96, -28), (62, -14)], 16, 0, 1.6)
    elif magasin == 'dix':                                          # Lee‑Enfield : boîte amovible de dix coups
        a.dans('chargeur', 'bruni').plaque([(56, 14), (142, 14), (146, -24), (62, -42)], 23, 0, 2)
    a.dans('culasse', 'acier_nu')
    if verrou:
        a.tour([(-42, 7), (-38, 10), (-18, 10), (-16, 9), (18, 9), (19, 8.2), (104, 8.2)], y + 1, 0, 16)
        p = (30, y - 22, levier_z + 2) if coude else (44, y - 2, levier_z)
        a.barre((6, y, levier_z), (19, y - 6 if coude else y - 1, levier_z), 5, 4.5).barre((19, y - 6 if coude else y - 1, levier_z), p, 4.5, 4).tour([(p[2] - 9, 2), (p[2] - 6, 7.4), (p[2], 9), (p[2] + 6, 7.4), (p[2] + 9, 2)], p[1] - 2, p[0] + 2, 12)
        a.points['levier'] = (p[0] + 2, p[1] - 2, p[2])
        a.m('bruni').plaque([(-46, y - 2), (-32, y - 2), (-32, y + 14), (-39, y + 14)], 5)
    else:
        a.fuseau([(16, y + 9, 8, 9.5), (102, y + 9, 8, 9.5)], 16, 3).barre((8, y + 8, 92), (30, y + 10, 92), 4.5)
        a.points['levier'] = (28, y + 10, 92)
    a.dans('corps')
    if semi:
        a.m('bruni').tour([(longue_boite + 26, 8), (longue_boite + 210, 8)], y + 20)
    anneau(a, 'anneau_av', 0, y - 38, longue_boite + (zb - longue_boite) * (bagues[0] if bagues else 0.6) + 6, 11)
    return anneau(a, 'anneau_ar', 0, b + 0.3 * -b - 8, but + 95, 11)


def sks_45():
    a = fusil('sks_45', -330, 52, 'stratifie', 190, False, False, magasin='', bagues=(), longue_boite=150, butt=(28, -82), garde=(-2, 52, 34))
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
    for z in range(268, int(m) - 110, 62):
        for h in (y - 14, y + 6):
            a.boite(z, z + 42, h, h + 9, 45.4, 0, 3)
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
    a.dans('chargeur', 'bruni').plaque([(70, y + 8), (128, y + 8), (140, y + 60), (166, y + 110), (208, y + 160), (166, y + 188), (116, y + 140), (84, y + 70)], 26, 0, 2.4).plaque([(162, y + 186), (208, y + 156), (213, y + 163), (166, y + 194)], 30)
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
    a.dans('chargeur', 'phosphate').plaque([(98, 18), (158, 18), (158, -34), (98, -38)], 24, 0, 2)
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
    a.dans('chargeur', 'bruni').plaque([(-12, y - 40), (12, y - 40), (10, y - 174), (-18, y - 174)], 20, 0, 1.4).plaque([(-20, y - 172), (12, y - 172), (12, y - 178), (-20, y - 178)], 25)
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
        a.dans('chargeur', 'bruni').boite(puits - 17, puits + 17, y - 11, y + 11, 200, -r - 118, 1.5).dans('corps')
        a.points['chargeur'] = (-r - 40, y, puits)
    else:
        a.plaque([(puits - prof / 2 - 5, y - 8), (puits + prof / 2 + 5, y - 8), (puits + prof / 2 + 4, y - puits_bas), (puits - prof / 2 - 4, y - puits_bas)], large_puits, 0, 3)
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
    a.m('bruni').plaque([(-22, y - 14), (246, y - 14), (246, y + 16), (40, y + 18), (36, y + 30), (-10, y + 30), (-20, y + 18)], 36, 0, 8, 3).plaque([(244, y - 16), (m - 16, y - 14), (m, y - 4), (m - 34, y + 16), (244, y + 18)], 34, 0, 8, 3)
    a.m('noir')
    for z in range(266, int(m) - 60, 42):
        a.boite(z, z + 28, y - 4, y + 7, 35.2, 0, 4)
    a.boite(126, 174, y + 15, y + 18.4, 14, 0, 0.3).boite(m - 38, m - 16, y + 2, y + 17, 12, 0, 3)
    a.m('bruni').canon(m - 60, m - 12, y, 8, 7.5, 3.9)
    guidon(a, m - 73, y + 14, 26)
    a.boite(82, 98, y + 17, y + 36, 14)
    pontet(a, 12, 92, y - 46, 42)
    a.dans('culasse', 'acier_nu').barre((16, y + 4, 130), (40, y + 6, 130), 5)
    a.dans('chargeur', 'bruni').barre((-24, y - 90, 216), (24, y - 90, 216), 78, cotes=32).barre((-27, y - 90, 216), (27, y - 90, 216), 26, cotes=18).boite(198, 234, y - 36, y - 6, 26)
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
    guidon(a, m - 14, y + 7, 20, False)
    a.boite(-40, -26, y + 18, y + 34, 14)
    a.dans('culasse', 'acier_nu').boite(80, 128, y - 4, y + 12, 8, 15, 1).barre((16, y + 4, 160), (36, y + 4, 160), 5)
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


def tout(seules=None):
    """Tous les modèles, détails posés."""
    P, F = pistolet, fusil
    L = [
        P('makarov', 26, 24, 23, [(-35, 4), (-24, -4), (-20, -14), (-32, -50), (-38, -72), (-37, -80)], [(30, -2), (26, -20), (15, -28), (10, -50), (7, -80)], (18, 75, 31), arriere=39),
        P('tt33', 29, 25, 22, [(-46, 10), (-34, -2), (-28, -16), (-34, -48), (-40, -76)], [(34, -2), (30, -22), (13, -26), (9, -50), (6, -76)], (20, 66, 28), 'polymere', 48, rond=True),
        P('browning_hp', 31, 24, 25, [(-46, 12), (-30, 0), (-28, -12), (-40, -46), (-50, -70), (-48, -78)], [(24, -2), (21, -20), (8, -25), (1, -46), (-7, -78)], (18, 66, 27), 'noyer_quad', 46, rond=True),
        P('star_bm', 30, 23, 23, [(-50, 12), (-54, 8), (-34, -4), (-32, -16), (-48, -46), (-58, -68), (-56, -76)], [(20, -2), (17, -14), (4, -22), (-10, -48), (-24, -78)], (14, 60, 28), 'noyer_quad', 44, rond=True),
        P('m1911a1', 33, 25, 23, [(-52, 12), (-54, 7), (-32, -6), (-28, -18), (-42, -58), (-53, -80), (-50, -86)], [(32, -2), (27, -20), (11, -30), (2, -54), (-7, -88)], (20, 64, 30), 'bakelite_quad', 52, mat='phosphate', rond=True),
        P('p38', 30, 25, 25, [(-46, 8), (-36, -4), (-32, -18), (-40, -52), (-50, -76), (-48, -86)], [(20, -4), (15, -24), (5, -30), (3, -56), (0, -88)], (18, 66, 33), 'bakelite', 52, canon_nu=62),
        P('beretta_m9', 34, 26, 27, [(-48, 12), (-36, 0), (-34, -14), (-44, -54), (-52, -88)], [(24, -4), (20, -22), (10, -28), (2, -58), (-8, -92)], (20, 74, 28), 'poly_quad', 54, canon_nu=24), webley_mk6(),
        ak('akm'), ak('akms', 'pliante'), ak('type_56', cache='', butt=(35, -62)), ak('ak74', chargeur='bakelite', arc=(126, 14, 164, 24, 62), cache='frein', calibre=2.8, butt=(64, -28)), ak('r4_galil', 'tubes', 'polymere', 'polymere', (136, 8, 172, 20, 54), 'cage', 2.8, True), vz_58(),
        r1_fal(), hk_g3a3(), m16a2(), sks_45(), svd_dragunov(),
        F('m1_garand', -330, 54, bout_bois=100, verrou=False, magasin='plat', bagues=(0.72,), butt=(28, -95), garde=(-6, 58, 34)), F('m1_carbine', -310, 46, bout_bois=170, verrou=False, magasin='', bagues=(0.9,), calibre=3.9, longue_boite=130, butt=(25, -80), garde=(-2, 58, 26)), bar_m1918(),
        rpd(), pkm(), ss77(), mg('mg42'), mg('mg42_59'), m60(), dp28(), bren_mk2(),
        uzi(), fbp_m948(), mat_49(), tubulaire('sten_mk2', -330, 54, 18, -90, 240, 90, 200, 26, 190, 34, 'sten', mat='phosphate', puits_gauche=True), mp40(), skorpion_vz61(), ppsh41(), thompson(),
        remington_870(), juxtapose('double_barrel_12ga', -345), juxtapose('sawed_off_12ga', -190, True), m79(),
        F('hunting_bolt_308', -340, 50, bout_bois=330, dessus=False, bagues=(), butt=(24, -98)), F('lee_enfield_no4', -335, 52, bout_bois=82, magasin='dix', bagues=(0.45, 0.78), levier_z=-34, butt=(10, -122), guidon_z=55, guidon_h=28), F('smle_mk3', -335, 52, bout_bois=8, magasin='dix', bagues=(0.5,), levier_z=-34, butt=(12, -106)),
        F('kar98k', -335, 52, bout_bois=70, mat='noyer', bagues=(0.5, 0.86)), F('gewehr_98', -335, 52, bout_bois=95, coude=False, bagues=(0.45, 0.8)), F('mosin_m44', -330, 52, bout_bois=110, coude=False, magasin='saillant', bagues=(0.4, 0.85), levier_z=36, butt=(5, -100), pistolet_=False), F('mosin_m1891', -335, 52, bout_bois=90, coude=False, magasin='saillant', bagues=(0.35, 0.65, 0.9), levier_z=36, butt=(10, -97), pistolet_=False), F('mosin_9130', -335, 52, bout_bois=90, coude=False, magasin='saillant', bagues=(0.4, 0.85), levier_z=36, butt=(10, -97), pistolet_=False),
        rpg7(), rpg_2(), panzerfaust(), bazooka('bazooka_m9', 32, -800), bazooka('m20_bazooka', 47, -780), m72_law(), carl_gustaf_m2(), sa7_grail(),
        pso_1(), pgo_7(), suit(), lunette('opt_hensoldt', 230, 13, 17, 18, 'phosphate', oeilleton=True), lunette('opt_chasse4x', 290, 12.7, 20, 18), lunette('opt_zf39', 270, 13.2, 20, 17, tourelles=(13, 15)),
        grenade_f1(), grenade_mk2(), grenade_m67(), grenade_m24(),
        douille('douille_762x39', 38.7, 5.65, 5.1, 4.3), douille('douille_762x51', 51.2, 6.0, 5.8, 4.35), douille('douille_545x39', 39.8, 5.0, 4.6, 3.15), douille('douille_9x19', 19.2, 4.96, 4.9, 4.8, 0.8), douille('douille_12', 65, 10.2, 10, 10, plastique=True),
    ]
    m1 = next(a for a in L if a.id == 'm1_carbine')                                 # chargeur droit de quinze coups
    m1.dans('chargeur', 'bruni').plaque([(72, 6), (110, 6), (108, -62), (70, -62)], 15, 0, 1.4).dans('corps')
    m1.points['chargeur'] = (0, 0, 90)
    ch = next(a for a in L if a.id == 'hunting_bolt_308')
    ch.points['lunette'] = (0, 80, 40)
    return [detailler(a.percer()) for a in L if not seules or a.id in seules]
