# Cartouches et chargeurs : chaque cartouche est un modèle à part, chaque chargeur est creux, et la liste de ses places va du fond vers la bouche.
# Le moteur garnit les places d'après les munitions restantes (rendu_armes.cpp) : plein, les balles affleurent à la bouche ; presque vide, il n'en reste qu'au fond.
# Cotes des cartouches en mm, PUBLIÉES (C.I.P. / SAAMI, arrondies) ; calibre par arme, rangement et lames-chargeurs : DÉCLARÉS.
import math

from formes import Arme

# culot, bourrelet, longueur de l'étui, longueur totale, épaule (diamètre, début), collet, balle
CARTOUCHES = {
    '762x39': (11.35, 11.35, 38.7, 56.0, 10.1, 30.5, 8.6, 7.9), '545x39': (10.0, 10.0, 39.8, 57.0, 9.3, 32.5, 6.3, 5.6), '556x45': (9.6, 9.6, 44.7, 57.4, 9.0, 36.5, 6.4, 5.7),
    '762x51': (11.9, 11.9, 51.2, 71.1, 11.5, 39.6, 8.8, 7.8), '762x54r': (12.4, 14.4, 53.7, 77.2, 11.6, 39.0, 8.5, 7.9), '792x57': (11.9, 11.9, 57.0, 82.0, 10.9, 46.5, 9.1, 8.2),
    '762x63': (11.9, 11.9, 63.3, 84.8, 11.2, 49.5, 8.6, 7.8), '303': (11.7, 13.7, 56.4, 78.1, 10.2, 45.5, 8.6, 7.9), '762x33': (9.0, 9.0, 32.8, 42.7, 8.6, 31.0, 8.5, 7.8),
    '9x19': (9.9, 9.9, 19.2, 29.7, 9.7, 17.5, 9.65, 9.0), '9x18': (9.9, 9.9, 18.1, 25.0, 9.9, 16.5, 9.85, 9.2), '762x25': (9.8, 9.8, 25.1, 34.9, 9.5, 18.5, 8.5, 7.8),
    '1143x23': (12.0, 12.0, 22.8, 32.4, 12.0, 21.0, 11.95, 11.4), '765x17': (8.5, 9.0, 17.3, 25.0, 8.5, 15.5, 8.5, 7.8), '455': (12.1, 13.5, 19.3, 31.3, 12.1, 17.5, 12.0, 11.5),
}

ARMES = {  # calibre, contenance ; au-delà de ce qui tient, l'affichage est proportionnel
    'makarov': ('9x18', 8), 'tt33': ('762x25', 8), 'browning_hp': ('9x19', 13), 'star_bm': ('9x19', 8), 'm1911a1': ('1143x23', 7), 'p38': ('9x19', 8), 'beretta_m9': ('9x19', 15),
    'akm': ('762x39', 30), 'akms': ('762x39', 30), 'type_56': ('762x39', 30), 'vz_58': ('762x39', 30), 'ak74': ('545x39', 30), 'r4_galil': ('556x45', 35), 'm16a2': ('556x45', 30), 'r1_fal': ('762x51', 20), 'hk_g3a3': ('762x51', 20),
    'svd_dragunov': ('762x54r', 10), 'm1_carbine': ('762x33', 15), 'bar_m1918': ('762x63', 20), 'bren_mk2': ('303', 30),
    'uzi': ('9x19', 32), 'fbp_m948': ('9x19', 32), 'mat_49': ('9x19', 32), 'sten_mk2': ('9x19', 32), 'mp40': ('9x19', 32), 'skorpion_vz61': ('765x17', 20), 'thompson': ('1143x23', 30), 'ppsh41': ('762x25', 71),
    'pkm': ('762x54r', 100), 'ss77': ('762x51', 100), 'm60': ('762x51', 100),
}
CAISSES = {'pkm': (84, 214, -92, 26, 66, 14), 'ss77': (78, 186, -110, 22, 70, -20), 'm60': (68, 176, -86, 22, 60, -34)}   # z0 z1 y0 y1 large x : boîtes de bande, ouvertes sur le dessus
# Magasin fixe : le chargeur du modèle reste dans l'arme, la main apporte des cartouches. calibre, nombre, lame, pas ; en rond si pas est négatif (rayon)
FIXES = {
    'kar98k': ('792x57', 5, 'lame_5', 12.2), 'gewehr_98': ('792x57', 5, 'lame_5', 12.2), 'mosin_m44': ('762x54r', 5, 'lame_5', 12.2), 'mosin_m1891': ('762x54r', 5, 'lame_5', 12.2), 'mosin_9130': ('762x54r', 5, 'lame_5', 12.2),
    'lee_enfield_no4': ('303', 5, 'lame_5', 12.2), 'smle_mk3': ('303', 5, 'lame_5', 12.2), 'sks_45': ('762x39', 10, 'lame_10', 11.5), 'm1_garand': ('762x63', 8, 'lame_garand', 0), 'hunting_bolt_308': ('762x51', 4, '', 12.2),
    'remington_870': ('12', 2, '', 21), 'double_barrel_12ga': ('12', 2, '', 21), 'sawed_off_12ga': ('12', 2, '', 21), 'm79': ('40x46', 1, '', 0), 'webley_mk6': ('455', 6, '', -13),
}
LONG = {**{k: v[3] for k, v in CARTOUCHES.items()}, '12': 65.0, '40x46': 99.0}
PAROI = 1.3
TEMOINS = {'makarov': 4, 'tt33': 4, 'browning_hp': 5, 'm1911a1': 4, 'p38': 4, 'beretta_m9': 5, 'uzi': 7, 'thompson': 6}   # trous témoins dans les flancs : le niveau se voit de côté (nombre et place DÉCLARÉS)


def cartouche(nom):
    """Cartouche complète, axe z, balle vers l'avant, centrée sur sa longueur."""
    a = Arme('cart_' + nom)
    if nom == '12':
        return a.m('laiton').tour([(-32.5, 11.2), (-31, 11.2), (-30.8, 10.3), (-18, 10.3)], 0, 0, 14).m('bakelite').tour([(-18, 10.1), (31, 10.1), (32.5, 9)], 0, 0, 14)
    if nom == '40x46':
        return a.m('acier_nu').tour([(-49.5, 21.6), (-46.5, 21.6), (-46, 20.4), (-4, 20.4), (-3.5, 19.6)], 0, 0, 20).m('olive').tour([(-4, 19.9), (16, 19.9), (30, 17.5), (42, 11.5), (48, 4.5), (49.5, 1)], 0, 0, 20)
    d, b, h, L, e, ze, c, p = CARTOUCHES[nom]
    z = -L / 2
    a.m('laiton').tour([(z, b / 2 - 0.4), (z + 0.5, b / 2), (z + 1.5, b / 2), (z + 1.9, d / 2 - 0.8), (z + 2.8, d / 2), (z + ze, e / 2), (z + ze + max(1.0, (h - ze) * 0.3), c / 2), (z + h, c / 2)], 0, 0, 12)
    o = L - h                                                      # ogive
    return a.m('bakelite').tour([(z + h - 1, p / 2), (z + h + o * 0.25, p / 2), (z + h + o * 0.6, p * 0.38), (z + h + o * 0.88, p * 0.2), (z + L, p * 0.08)], 0, 0, 12)


def lame(nom):
    """Lame-chargeur : bande d'acier à bords repliés qui tient les culots ; le Garand a un étrier de huit coups."""
    a = Arme(nom, bouche=(0, 0, 0)).m('acier_nu')
    if nom == 'lame_garand':
        a.plaque([(-1, -23), (0, -23), (0, 23), (-1, 23)], 24, 0, 0.3)
        for s in (-1, 1):
            a.plaque([(-1, -23), (24, -23), (30, -12), (30, 12), (24, 23), (-1, 23)], 1, s * 12.3, 0.3)
        return a
    h = 32 if nom == 'lame_5' else 60
    a.plaque([(-1, -h), (0, -h), (0, h), (-1, h)], 13, 0, 0.3)
    for s in (-1, 1):
        a.plaque([(-1, -h), (3.4, -h), (3.4, h), (-1, h)], 1, s * 6.6, 0.3)
    return a


def modeles():
    return [cartouche(k) for k in list(CARTOUCHES) + ['12', '40x46']] + [lame(k) for k in ('lame_5', 'lame_10', 'lame_garand')]


def arc(z, y, h, angle0, courbe, n=9):
    """Ligne moyenne d'un chargeur : (z, y, angle des cartouches) de la bouche au fond."""
    p, o, T = [z, y], math.radians(angle0), []
    for _ in range(n + 1):
        T.append((p[0], p[1], o))
        p = [p[0] + math.sin(o) * h / n, p[1] - math.cos(o) * h / n]
        o += math.radians(courbe) / n
    return T


def droit(z0, y0, z1, y1):
    o = math.atan2(z1 - z0, y0 - y1)
    return [(z0, y0, o), (z1, y1, o)]


def sur(T, s):
    """Point à la distance s de la bouche ; prolongé aux deux bouts."""
    for i in range(len(T) - 1):
        a, b = T[i], T[i + 1]
        l = math.hypot(b[0] - a[0], b[1] - a[1])
        if s <= l or i == len(T) - 2:
            t = s / l
            return tuple(a[k] + (b[k] - a[k]) * (t if k < 2 else min(1, max(0, t))) for k in range(3))
        s -= l


def pile(d, large, profondeur):
    """Une ou deux files selon la largeur libre : écart entre files, pas le long du chargeur, nombre qui tient."""
    w = max(0.0, min(large - d, d))
    pas = max(d / 2, math.sqrt(max(0.0, d * d - w * w))) + 0.05
    return w, pas, 1 + int(max(0.0, profondeur - d * 0.65) / pas)


def creuser(a):
    """Avant percer() : évide le chargeur, pose ses lèvres, calcule les places."""
    if a.id in FIXES:
        c, n, a.attache, pas = FIXES[a.id]
        x, y, z = a.points['chargeur']
        a.cartouche, a.fixe, y = 'cart_' + c, True, y - 34
        if a.attache:
            a.places.append((x, y, z - LONG[c] / 2 + (1.5 if a.attache != 'lame_garand' else 0), 0.0))
        for i in range(n):
            if a.attache == 'lame_garand':
                a.places.append((5.4 * (-1) ** i, y + (i - 3.5) * 6.05 * 0.93, z, 0.0))
            elif pas < 0:
                a.places.append((x - pas * math.cos(i * math.pi / 3), y - pas * math.sin(i * math.pi / 3), z, 0.0))
            else:
                a.places.append((x, y + (i - (n - 1) / 2) * pas, z, 0.0))
        return a
    if a.id not in ARMES:
        return a
    c, n = ARMES[a.id]
    a.cartouche, d, L = 'cart_' + c, CARTOUCHES[c][1], LONG[c]
    if a.id in CAISSES:
        z0, z1, y0, y1, l, x = CAISSES[a.id]
        a.ouvert = True
        a.dans('chargeur').creux(z0 + 4, z1 - 4, y0 + 5, y1 + 14, l - 7, x).dans('corps')
        k = int((l - 8) / (d + 0.3))
        for r in range(int((y1 - y0 - 6) / (d * 0.9))):
            for i in range(k):
                a.places.append((x + (i - (k - 1) / 2) * (l - 8 - d) / max(1, k - 1), y0 + 5.5 + d / 2 + r * d * 0.9, (z0 + z1) / 2 + (2 if r % 2 else -2), 0.0))
        return a
    T, prof, large = a.trajet
    a.seuls.add('chargeur')
    libre, long = large - 2 * PAROI, sum(math.dist(p[:2], q[:2]) for p, q in zip(T, T[1:]))
    if L > prof - 2 * PAROI + 0.6:
        print('   ! %s : cartouche de %.1f mm dans un chargeur de %.1f mm' % (a.id, L, prof))
    w, pas, tient = pile(d, libre, long - 7)
    n = min(n, tient)
    f = lambda s, q, x=0.0: (lambda p: (p[0] + q * math.cos(p[2]), p[1] + q * math.sin(p[2])))(sur(T, s))
    N, h = 10 if len(T) > 2 else 1, prof / 2 - PAROI
    S = [-9] + [(long - 5) * i / N for i in range(N + 1)]
    a.dans('chargeur')
    cote = getattr(a, 'cote', None)                                # Sten : chargeur couché sur la gauche, x remplace y
    if cote:
        a.creux(T[0][0] - h, T[0][0] + h, cote[1] - libre / 2, cote[1] + libre / 2, long + 9 - 5, cote[0] - (long - 5 - 9) / 2)
    else:
        a.creux(0, 99, 0, 99, libre, profil=[f(s, h) for s in S] + [f(s, -h) for s in S[::-1]])
        a.creux(0, 99, 0, 99, large + 9, profil=[f(-9, prof * 0.04), f(-9, prof / 2 + 7), f(d * 0.6, prof / 2 + 7), f(d * 0.6, prof * 0.12)])     # échancrure avant : les balles se voient de profil
        mat = a.mat

        def levres(a, mat=mat):
            a.dans('chargeur', mat)
            for s in (-1, 1):
                a.plaque([f(3, -prof / 2 + 0.6), f(-1.4, -prof / 2 + 0.6), f(-1.4, prof * 0.02), f(3, prof * 0.08)], 2.6, s * (large / 2 - 1.5), 0.6)
            a.dans('corps')
        a.apres.append(levres)
    for k in range(TEMOINS.get(a.id, 0)):
        z, y = f(long * (0.2 + 0.66 * k / (TEMOINS[a.id] - 1)), -prof * 0.12)
        a.trou((-large, y, z), (large, y, z), 2.4, 10)
    a.dans('corps')
    for i in range(n):                                             # i = 0 : au fond ; la dernière affleure à la bouche
        j = n - 1 - i
        s, x = d * 0.22 + j * pas, w / 2 * (-1) ** j
        z, y, o = sur(T, s)
        r = -h + 0.4 + L / 2
        a.places.append((cote[0] - s, cote[1] + x, z + r, 0.0) if cote else (x, y + r * math.sin(o), z + r * math.cos(o), o))
    return a
