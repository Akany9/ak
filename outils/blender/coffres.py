"""Coffres et rangements : 7 archétypes qui s'ouvrent, 4 fixes. Ajoute ce qui manque au modèle (galerie, coffre latéral, caisse intérieure, sacoche, sangles), puis mesure sur le maillage
où une arme se pose vraiment. Repère du véhicule : x à gauche, y en haut, z devant. Archétypes et répartition : DÉCLARÉS par l'utilisateur ; ancres : MESURÉES."""
import math

import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

from tole import V

OUVRANTS = ('SedanTrunk', 'HatchbackOrSUV', 'PickupBed', 'VanDoubleDoor', 'HeavyCargoBox', 'ArmoredHatch', 'SaddleOrRack')
FIXES = ('FixedOpenBed', 'FixedSideLocker', 'FixedRoofRack', 'FixedInternalBox')
A = {
    'SedanTrunk': 'peugeot_404 renault_12 vw_beetle datsun_120y vip_mercedes_w123 taxi_peugeot_505 taxi_corolla_e70 police_peugeot_504',
    'HatchbackOrSUV': 'land_rover_s3 police_landrover ambulance_landrover nissan_patrol_160 mitsubishi_pajero_mk1 lada_niva mercedes_g_w460 toyota_landcruiser_j40 uaz_469 jeep_cj7 jeep_wrangler_yj taxi_peugeot_504 ambulance_peugeot_504',
    'PickupBed': 'peugeot_504_pickup samil_20 samil_50 gaz_66 ural_4320 unimog_u1300 trailer_cargo_light trailer_m105_tarp recovery_tow_truck dump_truck_civil landing_craft_lcm fishing_trawler corvette_joao_coutinho',
    'VanDoubleDoor': 'peugeot_j9 peugeot_j7 renault_4_f6 citroen_2cv_van renault_estafette vw_combi_t2 nissan_urvan mazda_e2000 gbaka_hiace gbaka_mb508d police_van_mb508d ambulance_uaz452 bus_mb_o303 bus_ikarus_260 bus_saviem_sc10 bus_mb_of1113 firetruck_mb mi8_hip mi24_hind alouette_3 sa330_puma an26_transport c130_hercules',
    'HeavyCargoBox': 'mercedes_1113 berliet_glr kamaz_5320 zil_130',
    'ArmoredHatch': 'bmp1 btr60pb ratel_20 ratel_90 casspir chaimite eland_90 aml_90 aml_60',
    'SaddleOrRack': 'ural_sidecar yamaha_dt125 honda_xl125 honda_cr250r_1987 yamaha_yz250_1987 peugeot_103 vespa_px bicycle_utility quad_honda_trx350',
    'FixedOpenBed': 'toyota_technical trailer_flatbed buggy_jakkal buggy_vw_sand',
    'FixedInternalBox': 'pirogue_motor zodiac_rhib',
}
SECOND = {
    'FixedSideLocker': 'firetruck_mb recovery_tow_truck samil_50 gaz_66 ural_4320 mercedes_1113',
    'FixedRoofRack': 'land_rover_s3 toyota_landcruiser_j40 gbaka_hiace gbaka_mb508d peugeot_504_pickup peugeot_j7 peugeot_j9 taxi_peugeot_504 bus_mb_of1113',
    'FixedInternalBox': 'jeep_wrangler_yj jeep_cj7 uaz_469 casspir',
}
DE = {i: k for k, L in A.items() for i in L.split()}
DE2 = {i: k for k, L in SECOND.items() for i in L.split()}
EXPOSES = ('PickupBed', 'SaddleOrRack', 'FixedOpenBed', 'FixedRoofRack')
MOBILES = ('porte_', 'coffre', 'capot', 'v_', 'b_', 'pli_', 'ph_', 'fe_', 'logo')
EPAISSEUR = .09                                                       # une arme couchée


class Scene:
    """Maillage figé (sans roues ni pièces tournantes) et ce qu'on y mesure par rayons."""
    def __init__(self, L, sauf=('roue', 'a_', 'volant', 'rotor', 'anti', 'helice', 'maillon', 'galet', 'barbotin', 'poulie', 'logo', 'voy_', 'b_', 'radio', 'tourelle', 'canon')):
        S, F, n = [], [], 0
        for k, q in L.items():
            if k.startswith(sauf) or not len(q[1]):
                continue
            P = np.concatenate(q[0]) if isinstance(q[0], list) else q[0]
            S.append(P)
            F += [tuple(int(i) + n for i in f) for f in q[1]]
            n += len(P)
        self.P = np.concatenate(S)
        self.a, self.b = self.P.min(0), self.P.max(0)
        self.B = BVHTree.FromPolygons(self.P.tolist(), F)

    def colonne(self, x, z, haut=None):
        """Hauteurs rencontrées en descendant, de la plus haute à la plus basse."""
        y, R = (haut if haut is not None else float(self.b[1])) + .5, []
        for _ in range(40):
            r = self.B.ray_cast(Vector((x, y, z)), Vector((0, -1, 0)))
            if r[0] is None:
                break
            R.append(r[0].y)
            y = r[0].y - .012
        return R

    def libre(self, a, b):
        """Part de sommets et de surface qui entrent dans la boîte a–b (0 : vide)."""
        d = ((self.P > a) & (self.P < b)).all(1).sum()
        n = 0
        for t in (.1, .3, .5, .7, .9):
            for u in (.1, .5, .9):
                for k in range(3):
                    o, w = np.array([t, u, t]), np.zeros(3)
                    o = np.array(a) + np.roll(np.array([0, t, u]), k) * (np.array(b) - a)
                    w[k] = 1
                    r = self.B.ray_cast(Vector(o.tolist()), Vector(w.tolist()), float(b[k] - a[k]))
                    n += r[0] is not None
        return int(d) + n * 3


def plancher(s, z0, z1, large, bas, haut, couvert, pas=.07, garde=.17):
    """Le plus grand plan libre entre z0 et z1 : (y, x0, x1, z0, z1, hauteur libre)."""
    X, Z = np.arange(-large, large + 1e-6, pas), np.arange(z0, z1 + 1e-6, pas)
    if len(Z) < 2:
        return None
    C, H = {}, {}
    for i, x in enumerate(X):
        for j, z in enumerate(Z):
            R = s.colonne(float(x), float(z))
            for k, y in enumerate(R):
                ciel = R[k - 1] - y if k else 9.0
                if bas <= y <= haut and ciel > garde and (k or not couvert):
                    C.setdefault(round(y / .03), []).append((i, j, y, ciel))
    mieux = None
    for q in C:                                                        # un plan : trois tranches de 3 cm, plus grand rectangle plein
        G, Y, T = np.zeros((len(X), len(Z)), bool), np.zeros((len(X), len(Z))), np.zeros((len(X), len(Z)))
        for d in (-1, 0, 1):
            for i, j, y, ciel in C.get(q + d, ()):
                G[i, j], Y[i, j], T[i, j] = True, y, ciel
        h = np.zeros(len(X), int)
        for j in range(len(Z)):
            h = np.where(G[:, j], h + 1, 0)
            for i in range(len(X)):
                m = h[i]
                for i1 in range(i, len(X)):
                    m = min(m, h[i1])
                    if not m:
                        break
                    s_ = (i1 - i + 1) * m
                    if min(i1 - i + 1, m) * pas >= .20 and (mieux is None or s_ > mieux[0]):
                        c = (slice(i, i1 + 1), slice(j - m + 1, j + 1))
                        mieux = (s_, float(np.median(Y[c])), X[i], X[i1], Z[j - m + 1], Z[j], float(np.percentile(T[c], 20)))
    return mieux and mieux[1:]


def ancres(p, n=4, longue=1.05, prof=1.15):
    """n places sur le plan p, au plus près de l'ouverture : en travers si la largeur le permet, sinon en long, sinon en diagonale (coffre de berline) ; deux couches si la place manque. Lacet : axe du canon, 0 vers l'avant."""
    y, x0, x1, z0, z1, h = p
    z1 = min(z1, z0 + prof) if x1 - x0 >= longue else z1
    l, f = x1 - x0, z1 - z0
    if max(l, f) >= longue or n < 3:
        lacet, court = (math.pi / 2, f) if l >= longue or l >= f else (0.0, l)
    else:
        lacet, court = math.atan2(l, f), .34
    par = max(1, min(n, int((court + .04) / .16)))
    if h < EPAISSEUR * 2:
        par = n
    R = []
    for k in range(n):
        c, r = k // par, k % par
        t = ((r + .5) / par - .5) * court
        y_ = y + .015 + min(c * EPAISSEUR, max(0, h - EPAISSEUR))
        R.append(((x0 + x1) / 2 + t * math.cos(lacet), y_, (z0 + z1) / 2 - t * math.sin(lacet), lacet))
    return R


def longueur(p, longue=1.05):
    l, f = p[2] - p[1], p[4] - p[3]
    return float(max(l, f) + .07 if max(l, f) >= longue else math.hypot(l, f) - .02)


def en_travers(s, p, w=.53, n=4):
    """Petit coffre : lignes de 1,06 m vraiment vides d'un flanc à l'autre, au-dessus des passages de roues, les plus basses d'abord."""
    y0, x0, x1, z0, z1, _ = p
    R = []
    for y in np.arange(y0 + .02, y0 + .62, .03):
        for z in np.arange(z1 + .10, z0 - .12, -.04):
            if any(abs(z - q[2]) < .15 and abs(y - q[1]) < EPAISSEUR for q in R) or len(R) == n:
                continue
            if all(s.B.ray_cast(Vector((sg * w, float(y + dy), float(z + dz))), Vector((-sg, 0, 0)), 2 * w)[0] is None for sg in (1, -1) for dy in (.01, .05, .08) for dz in (-.06, 0, .06)):
                Y = s.colonne(0.0, float(z))                           # sous un plafond, au-dessus d'un plancher : ni dehors, ni dans la doublure
                if any(q > y for q in Y) and min(q for q in Y if q > y) - y > .10 and any(q <= y for q in Y):
                    R.append((0.0, float(y), float(z), math.pi / 2))
    return R


# ---------------------------------------------------------------- ce qui manque aux modèles
def galerie_vide(E, s, x, z0, z1, libre):
    """Galerie tubulaire posée sur le toit mesuré : cadre, barreaux, pieds sur la gouttière."""
    T = [max(s.colonne(sx * x * k, z)[:1] or [0]) for sx in (1, -1) for k in (.2, .6, 1) for z in np.linspace(z0, z1, 7)]
    y = max(T) + .075
    E.p('caisse', 'acier', 1)
    for h in (0, .13):
        E.tube([(x, y + h, z0), (x, y + h, z1), (-x, y + h, z1), (-x, y + h, z0)], .012, 7, ferme=True)
    n = max(3, int(round((z1 - z0) / .24)))
    for i in range(n + 1):
        z = z0 + (z1 - z0) * i / n
        E.m('acier', 0).cyl((-x, y, z), (x, y, z), .009, n=6)
        E.cyl((x, y, z), (x, y + .13, z), .009, n=6, sym=True)
        if i % 2 == 0 or i == n:
            R = s.colonne(x, z)
            pied = R[0] if R and y - R[0] < .35 else y - .10
            E.cyl((x, y, z), (x, pied - .004, z), .012, n=6, sym=True)
            E.boite((x, pied + .006, z), (.05, .012, .07), .003, sym=True)
    a = (y + .010, -x + .05, x - .05, z0 + .05, z0 + .05 + min(libre, z1 - z0 - .10), 2.0)
    E.fixes_ = ('FixedRoofRack', a)


def coffre_lateral(E, c, s):
    """Tôle soudée sous la benne, entre les essieux : là où le bas de caisse est libre."""
    x1, zz = c['dim'][1] / 2 - .02, sorted(c['z'])
    R = c['rayon']
    a, b = zz[-2] if len(zz) > 2 else zz[0], zz[-1]
    mieux = None
    for L, h, p in ((.90, .42, .34), (.70, .38, .30), (.55, .34, .26)):
        for y in (.98, .88, .78):
            for z in np.arange(a + R + L / 2 + .06, b - R - L / 2 - .06, .06):
                for sg in (1, -1):
                    lo, hi = np.array([min(sg * x1, sg * (x1 - p)), y - h / 2, z - L / 2]), np.array([max(sg * x1, sg * (x1 - p)), y + h / 2, z + L / 2])
                    n = s.libre(lo, hi)
                    if mieux is None or n < mieux[0]:
                        mieux = (n, sg, y, float(z), L, h, p)
        if mieux and mieux[0] == 0:
            break
    n, sg, y, z, L, h, p = mieux
    o, d = V(sg * (x1 - p / 2), y, z), V(p, h, L)
    E.p('caisse', 'peinture', 1).boite(o, d, .010)
    xf = sg * x1
    for u, w in ((.44, 0), (-.44, 0)):                                 # cadre de porte embouti
        E.m('peinture', 0).boite((xf + sg * .003, y + u * h, z), (.010, .020, L * .92), .003)
    for u in (.46, -.46):
        E.m('peinture', 0).boite((xf + sg * .003, y, z + u * L), (.010, h * .90, .020), .003)
    E.m('chassis', 0).boite((xf + sg * .002, y + h * .18, z), (.008, .055, .13), .003)   # poignée encastrée
    E.m('acier', 0).boite((xf + sg * .008, y + h * .20, z), (.008, .014, .10), .003)
    for u in (-.36, .36):                                              # charnières en bas, équerres vers le longeron
        E.m('acier', 0).cyl((xf + sg * .006, y - h * .46, z + u * L - .04), (xf + sg * .006, y - h * .46, z + u * L + .04), .008, n=8)
        E.m('chassis', 0).boite((xf - sg * (p + .02), y + h * .30, z + u * L), (.10, .05, .045), .006)
        E.boite((xf - sg * p / 2, y + h / 2 + .035, z + u * L), (.04, .08, .045), .006)
    E.fixes_ = ('FixedSideLocker', (y - h / 2 + .02, min(xf, xf - sg * p) + .03, max(xf, xf - sg * p) - .03, z - L / 2 + .03, z + L / 2 - .03, h - .05))


def caisse_interieure(E, c, s, bois=False):
    """Petite caisse vissée au plancher, à portée du conducteur : l'endroit le plus dégagé près de lui."""
    S = c['sieges']
    d0 = S[0]
    mieux = None
    for d in ((.42, .20, .26), (.36, .18, .22), (.30, .15, .20)):
        for z in np.arange(d0[2] - 1.15, d0[2] + .45, .06):
            for x in np.arange(-c['dim'][1] / 2 + d[0] / 2 + .05, c['dim'][1] / 2 - d[0] / 2 - .05, .06):
                e = math.hypot(x - d0[0], z - d0[2])
                if e > 1.25:
                    continue
                for y in s.colonne(float(x), float(z)):
                    if not d0[1] - .62 < y < d0[1] - .10:
                        continue
                    n = s.libre((x - d[0] / 2, y + .006, z - d[2] / 2), (x + d[0] / 2, y + d[1] + .05, z + d[2] / 2))
                    appui = sum(any(abs(q - y) < .02 for q in s.colonne(float(x + i * d[0] * .42), float(z + k * d[2] * .42))) for i in (-1, 1) for k in (-1, 1))
                    m = (n + 6 * (4 - appui), e)
                    if mieux is None or m < mieux[0]:
                        mieux = (m, x, y, z, d)
        if mieux and mieux[0][0] == 0:
            break
    m, x, y, z, d = mieux
    E.p('caisse', 'bois' if bois else 'chassis', 1).boite((x, y + d[1] / 2, z), d, .008)
    E.m('bois' if bois else 'peinture', 1).boite((x, y + d[1] + .008, z), (d[0] + .02, .016, d[2] + .02), .005)
    for u in (-.30, .30):
        E.m('acier', 0).boite((x + u * d[0], y + d[1] * .80, z + d[2] / 2 + .004), (.022, .06, .008), .002)
        E.boite((x + u * d[0], y + .008, z + d[2] / 2 + .018), (.03, .008, .036), .002)
        E.cyl((x + u * d[0], y + .010, z + d[2] / 2 + .024), (x + u * d[0], y + .018, z + d[2] / 2 + .024), .006, n=6)
    E.fixes_ = ('FixedInternalBox', (y + d[1] + .016, x - d[0] / 2, x + d[0] / 2, z - d[2] / 2, z + d[2] / 2, .30))
    return m


def sacoche(E, c, s):
    """Petite sacoche sanglée derrière la selle, sur le garde-boue."""
    z, x = c['sieges'][-1][2] - .34, 0.0
    H = [(q, s.colonne(0.0, float(q))[:1]) for q in np.arange(z - .22, z + .12, .02)]
    H = [(q, h[0]) for q, h in H if h and h[0] > c['rayon'] * 1.7]
    if len(H) < 6:
        return
    zc = float(np.mean([q for q, _ in H]))
    P = np.polyfit([q for q, _ in H], [h for _, h in H], 1)
    a = math.atan(float(P[0]))
    y = float(np.max([h - np.polyval(P, q) for q, h in H]) + np.polyval(P, zc))
    R = np.array([[1, 0, 0], [0, math.cos(a), math.sin(a)], [0, -math.sin(a), math.cos(a)]])
    o = V(0, y, zc) + R @ V(0, .055, 0)
    E.p('caisse', 'bache', 1).ballot(o, (.20, .11, .26), 5, dur=.72, tourne=R)
    for t in (-.075, .075):
        E.m('garniture', 0).tube([o + R @ V(u * .104, v * .062, t) for u, v in ((-1, -.9), (-1.02, .6), (-.6, 1), (.6, 1), (1.02, .6), (1, -.9))], .006, 6, ferme=True)
    E.fixes_ = ('SaddleOrRack', (y + .115, -.09, .09, zc - .12, zc + .12, .5))


def sangles(E, c, s, p):
    """Sangles d'arrimage à plat sur le plateau, tendues d'un bord à l'autre, tendeur au tiers."""
    y, x0, x1, z0, z1, _ = p
    E.p('caisse', 'garniture', 0)
    n = max(1, min(6, int((z1 - z0) / 1.6) + 1))
    for k in range(n):
        z = z0 + (z1 - z0) * (k + .5) / n
        E.m('garniture', 0).boite(((x0 + x1) / 2, y + .004, z), (x1 - x0, .004, .045), .001)
        E.m('acier', 0).boite((x0 + (x1 - x0) * .3, y + .014, z), (.09, .018, .052), .004)
        for x in (x0, x1):
            E.tube([(x - .02, y + .004, z - .02), (x - .02, y + .03, z), (x + .02, y + .03, z), (x + .02, y + .004, z + .02)], .005, 6)


def equiper(E, c):
    """À la fin de l'habillage, avant les contrôles de jeu : ce que l'archétype exige et que le modèle n'a pas."""
    i = c['id']
    if i in ('land_rover_s3', 'toyota_landcruiser_j40', 'peugeot_504_pickup', 'peugeot_j7', 'peugeot_j9'):
        s = Scene(E.L)
        x, z0, z1 = {'land_rover_s3': (.62, -1.45, .22), 'toyota_landcruiser_j40': (.60, -1.35, .10), 'peugeot_504_pickup': (.50, -.32, .48), 'peugeot_j7': (.70, -1.75, .75), 'peugeot_j9': (.70, -1.85, .75)}[i]
        galerie_vide(E, s, x, z0, z1, 1.2)
    elif DE2.get(i) == 'FixedSideLocker':
        coffre_lateral(E, c, Scene(E.L, ('a_', 'volant', 'logo', 'voy_', 'b_', 'radio')))
    elif 'FixedInternalBox' in (DE.get(i), DE2.get(i)):
        caisse_interieure(E, c, Scene(E.L, ('a_', 'roue', 'logo', 'voy_', 'radio')), i == 'pirogue_motor')
    elif i in ('yamaha_dt125', 'honda_xl125', 'honda_cr250r_1987', 'yamaha_yz250_1987'):
        sacoche(E, c, Scene(E.L, ('a_', 'logo', 'voy_', 'radio', 'roue')))
    if i in ('toyota_technical', 'trailer_flatbed'):
        p = mesurer(Scene(E.L), c, 'FixedOpenBed')
        if p:
            sangles(E, c, Scene(E.L), p)


# ---------------------------------------------------------------- la fiche lue par le jeu
def mesurer(s, c, k):
    """Le plan de rangement principal, cherché là où l'archétype le met."""
    S, g = c['sieges'], c['genre']
    L, l, h = c['dim']
    z0 = float(s.a[2]) + .10
    zs = [q[2] for q in S]
    large = min(l / 2, float(s.b[0])) - .10
    if k == 'SaddleOrRack':
        z = min(zs) - .24
        T = [max(s.colonne(x, float(q))[:1] or [0]) for x in (-.05, -.02, 0, .02, .05) for q in np.linspace(z - .22, z, 23)]
        return max(T), -.09, .09, z - .22, z, .5
    if k in ('PickupBed', 'FixedOpenBed', 'HeavyCargoBox') and g != 'bateau':
        z1 = (zs[0] - .75) if S else float(s.b[2]) - .15
        if c['id'].startswith('buggy'):
            z1 = min(zs) - .10
        if z1 - z0 > 2.6:
            z1 = z0 + 2.3                                              # à portée de bras depuis la ridelle
        return plancher(s, z0, z1, large, .25, 1.75, False, .07 if z1 - z0 < 5 else .12, .25)
    if g == 'bateau':
        z1 = float(s.b[2]) * .55
        return plancher(s, z0, min(z1, z0 + 9), min(large, 1.6), -.3, h * .35, False, .07 if L < 12 else .15, .8 if L > 12 else .4)
    if g in ('helico', 'avion'):
        z1 = min(zs) + (0 if g == 'helico' and len(S) > 3 else -.6)
        zb = {'mi8_hip': -2.4, 'mi24_hind': -1.6, 'sa330_puma': -2.2, 'alouette_3': -1.0, 'an26_transport': -7.0, 'c130_hercules': -7.0}[c['id']]
        return plancher(s, zb, zb + (2.2 if g == 'helico' else 5.0), 1.0 if g == 'helico' else 1.3, .25, 2.2, True, .08, .5)
    if k == 'ArmoredHatch':
        return plancher(s, z0 + .10, min(z0 + 2.4, max(zs)), large - .10, .35, 1.35, True, .07, .35)
    z1 = min(zs) - .22 if S else 0
    if c['id'] == 'vw_beetle':                                         # moteur derrière : le coffre est sous le capot avant
        return plancher(s, zs[0] + .95, float(s.b[2]) - .25, large, .25, .70, True, .06, .12)
    if k == 'VanDoubleDoor':
        z1 = max(z1, z0 + .75)
    return plancher(s, z0, max(z1, z0 + .42), large, .25, .66 if k == 'SedanTrunk' else 1.25, True, .06, .15)


def a_ciel(s, N):
    """Vrai si plus de la moitié de la longueur des armes posées n'a rien au-dessus (bâche, pavillon, arme de bord) : on la voit et on la touche."""
    n = m = 0
    for a in N:
        for t in (-.4, -.2, 0, .2, .4):
            y = s.colonne(a[0] + t * math.sin(a[3]), a[2] + t * math.cos(a[3])); n += 1; m += not y or y[0] < a[1] + .35
    return m > n / 2


def fiche(L, c, table, fixes=None):
    """« coffres » du véhicule : une ou deux entrées (principal, fixe), chacune avec ses ancres mesurées."""
    i, R = c['id'], []
    if i not in DE:
        return R
    s = Scene(L)
    for k in (DE[i], DE2.get(i)):
        if not k:
            continue
        if fixes and fixes[0] == k:
            p = fixes[1]
        elif k == DE2.get(i):
            continue
        else:
            p = mesurer(s, c, k)
        if not p:
            R.append({'archetype': k, 'manque': True})
            continue
        fixe = k in FIXES or k == 'SaddleOrRack'
        n = {'SaddleOrRack': 1, 'FixedRoofRack': 2, 'FixedInternalBox': 1, 'FixedSideLocker': 2}.get(k, 4)
        o = table.get('coffre')
        if i == 'vw_beetle':
            o = table.get('capot')
        larg, zm = c['dim'][1] / 2, (p[3] + p[4]) / 2
        cote = 1 if (p[1] + p[2]) >= -.02 else -1
        if k == 'FixedInternalBox':
            ou = c['sieges'][0]                                        # se prend assis, depuis l'habitacle
        elif k in ('FixedSideLocker', 'SaddleOrRack', 'FixedRoofRack', 'FixedOpenBed') or c['genre'] in ('bateau', 'helico') or (k == 'ArmoredHatch' and not o):
            ou = (cote * (larg + .45), 0, zm) if not (k == 'ArmoredHatch' and not o) else (0, 0, float(s.a[2]) - .50)
        else:
            ou = (0, 0, float(s.b[2]) + .50 if i == 'vw_beetle' else float(s.a[2]) - .50)
        noms = {'SaddleOrRack': 'storage_rack_', 'FixedRoofRack': 'storage_roof_'}.get(k, 'storage_fixed_' if fixe else 'storage_cargo_' if c['genre'] in ('bateau', 'helico', 'avion') else 'storage_trunk_')
        N, lg = ancres(p, n), 1.2 if i.startswith('buggy') else longueur(p)
        def vide(a):
            q = [y for y in s.colonne(a[0], a[2]) if y >= a[1] + .02]
            return not q or q[-1] - a[1] >= .07
        if (lg < 1.0 or not all(map(vide, N))) and k in ('SedanTrunk', 'HatchbackOrSUV', 'VanDoubleDoor'):
            T = en_travers(s, p)
            if len(T) >= 2:
                N, lg = T, 1.06
        if k != 'SaddleOrRack' and sum(map(vide, N)) >= 2:
            N = [a for a in N if vide(a)]
        if i.startswith('buggy'):
            N = [(0.0, N[0][1] + .02 + EPAISSEUR * j, zm, math.pi / 2) for j in range(2)]
        R.append({'archetype': k, 'is_fixed': fixe, 'open_angle_deg': 0.0 if fixe or not o else round(math.degrees(o[3]), 1) if o[0] == 'r' else 0.0, 'exposed_to_gunfire': k == 'FixedOpenBed' or k in EXPOSES and a_ciel(s, N), 'interact_trunk': [round(float(x), 3) for x in ou], 'fx_cargo_fire': [round(float(x), 3) for x in ((p[1] + p[2]) / 2, p[0] + min(.35, p[5] / 2), zm)], 'longueur_max': round(lg, 2), 'anchors': {noms + '%02d' % (j + 1): [round(float(x), 3) for x in a] for j, a in enumerate(N)}})
    return R


def controler(L, c, F):
    """Ce qui cloche : ancre sans appui, enfoncée, sous un plafond trop bas, hors du gabarit ; angle ou nombre de places faux."""
    s, R = Scene(L), []
    if c['id'] in DE and not F:
        R.append('aucune soute')
    for f in F:
        k = f['archetype']
        if f.get('manque'):
            R.append(k + ' : aucun plan libre')
            continue
        if f['is_fixed'] != (f['open_angle_deg'] == 0) and c['genre'] == 'roues' and k != 'ArmoredHatch':
            R.append(k + ' : angle %s' % f['open_angle_deg'])
        if k not in ('FixedSideLocker', 'FixedInternalBox') and f['longueur_max'] < (.18 if k == 'SaddleOrRack' else .85):
            R.append(k + ' : longueur %.2f' % f['longueur_max'])
        for n, (x, y, z, _) in f['anchors'].items():
            Y = s.colonne(x, z)
            sous = [q for q in Y if q < y + .02]
            sur = [q for q in Y if q >= y + .02]
            if not sous or y - sous[0] > (.62 if f['longueur_max'] == 1.06 else .32 if n[-1] in '34' else .12) and k != 'FixedRoofRack':
                R.append('%s %s : pas d’appui (%.2f)' % (k, n, y - sous[0] if sous else 9))
            if sur and sur[-1] - y < .07 and k != 'FixedSideLocker':
                R.append('%s %s : enfoncée' % (k, n))
            if abs(x) > c['dim'][1] / 2 + .05 or not s.a[2] - .05 < z < s.b[2] + .05:
                R.append('%s %s : hors gabarit' % (k, n))
    return R
