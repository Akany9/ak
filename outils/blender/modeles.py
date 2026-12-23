# Recettes des 106 véhicules. Profils relevés sur des plans cotés (drawingdatabase.com : 504, 504 pick-up, 505, Corolla E70, R12, R4, 2CV fourgonnette, T3, Coccinelle, W123, Land Rover 109,
# FJ45, Niva, UAZ-469 et 452, CJ-7, YJ, GAZ-66, Ural, BM-21, KamAZ, ZIL, BTR-60, BMP-1, T-55, HiAce, Mi-24, Mi-8, Puma, MiG-21/23, Su-17, F1, Mirage III, G.91, C-130, Vespa) ; le reste à la cote publiée,
# proportions DÉCLARÉES d'après l'allure connue de l'engin. Cotes hors tout, voie, empattement et pneus : coeur/data/vehicules_1987.json.
import math

import numpy as np
import avants as av
import garnissage
import equipement as q
import habitacles
from carrosserie import DROIT, Caisse
from tole import Engin, V, rect2

ROND = [(0, 0.90), (0.2, 0.955), (0.5, 1.0), (0.75, 0.985), (0.9, 0.95), (1, 0.90)]
NUTRIA, VERT_RU, OLIVE, SABLE, GRIS = 0x7C6B4E, 0x4B5237, 0x4F5537, 0xA08B62, 0x8B9296
CIVILES = [0xE6E2D6, 0xC9C2AE, 0x8A2A22, 0x2F4C6B, 0x6E7F62, 0xB9A46A, 0x3A3A3C, 0xA9B4B8, 0xC96F2C]

AV504 = dict(nez=[(0, 0.10), (0.35, 0.03), (0.6, 0.02), (1, 0.0)], larg=[(0, 0.86), (0.35, 0.955), (0.9, 1), (3.2, 1), (4.0, 0.95), (4.9, 0.86)], plan_av=3.4)
FIN = dict(jonc='chrome', rayon_vitre=.022, coin_phare=.12, bourrelet=.016, mt=.007, haut_vitre=.955, allege=.022)
P504 = dict(AV504, **FIN, biais=.55, roues=(1.13, 3.87, 4.76), haut=[(0, .80), (.12, .855), (.37, .90), (.68, .945), (1.10, .985), (1.41, 1.005), (1.91, 1.005), (3.77, 1.0), (4.01, .955), (4.38, .88), (4.62, .82), (4.76, .765)],
            bas=[(0, .42), (.25, .39), (.75, .37), (1.6, .365), (3.4, .365), (4.2, .34), (4.5, .35), (4.76, .42)], toit=[(1.86, 1.505), (2.04, 1.545), (2.35, 1.555), (2.75, 1.545), (3.15, 1.505), (3.62, 1.41), (3.84, 1.33)],
            vert=[(1.72, 2.08), (1.98, 2.27), (2.885, 2.885), (2.945, 2.945), (3.455, 3.42), (3.480, 3.445), (3.81, 3.56), (4.18, 3.66)], genres='mvmvmvm', portes=[(1.90, 2.915, 'av'), (2.915, 3.83, 'ar')], capot=(.20, 1.40), coffre=(4.24, 4.64), hab=(1.5, 4.1),
            galbe=[(0, .955), (.20, .978), (.50, .996), (.565, 1.0), (.60, .996), (.80, .982), (.93, .965), (1, .95)], bombe_pb=.24, bombe_lun=.16, gal=.72, bossage=(.42, .10, .020, .25, 1.45), auvent=1.50, chute=[(0, .035), (.4, .045), (1.3, .035), (4, .03)], conge=.06, chute_toit=.06)


def releve(x1, x2, emp, sol, ech, **k):
    """Recette relevée en pixels sur une photo d'usine de profil : moyeux x1, x2, empattement réel, sol et échelle (px/m) au droit des deux essieux."""
    X = np.arange(-400.0, 2600.0)
    e = lambda x: ech[0] + (ech[1] - ech[0]) * (x - x1) / (x2 - x1)
    nz = k['haut'][0][0]
    D = np.cumsum(1 / np.maximum(e(X), 1))
    D = (D - np.interp(nz, X, D)) * emp / (np.interp(x2, X, D) - np.interp(x1, X, D))
    d = lambda x: round(float(np.interp(x, X, D)), 3)
    y = lambda x, v: round((sol[0] + (sol[1] - sol[0]) * (x - x1) / (x2 - x1) - v) / e(x), 3)
    R = dict(roues=(d(x1), d(x2), d(k['haut'][-1][0])))
    for n in ('haut', 'bas', 'toit'):
        R[n] = [(d(a), y(a, b)) for a, b in k.pop(n)]
    R['vert'] = [(d(a), d(b)) for a, b in k.pop('vert')]
    R['portes'] = [(d(p[0]), d(p[1])) + tuple(p[2:]) for p in k.pop('portes')]
    for n in ('capot', 'coffre', 'hab'):
        if n in k:
            R[n] = tuple(d(a) for a in k.pop(n))
    return dict(R, **k)


P504B = dict(P504, **releve(495, 1402, 2.90, (572, 533), (330, 285), haut=[(205, 290), (270, 262), (350, 248), (450, 238), (600, 228), (735, 228), (1500, 228), (1628, 230), (1650, 250), (1672, 290)],
             bas=[(205, 430), (270, 450), (650, 455), (1290, 445), (1500, 425), (1672, 385)], toit=[(715, 95), (780, 78), (900, 69), (1000, 65), (1150, 60), (1400, 66), (1490, 88)],
             vert=[(738, 838), (768, 872), (1028, 1030), (1052, 1052), (1340, 1222), (1392, 1287), (1598, 1482), (1628, 1500)], genres='mvmvmvm', portes=[(735, 1050, 'av'), (1050, 1350, 'ar')], capot=(222, 600), hab=(650, 1620)), hayon='haut', poupe=[(0, .05), (.4, 0), (1, .05)], suit_lun=0)
del P504B['coffre']
P504PU = dict(AV504, biais=.55, roues=(0.72, 3.70, 4.71), haut=[(0, .72), (.12, .78), (.4, .85), (1.0, .93), (1.25, .935), (2.50, .935), (2.54, 1.0), (4.71, 1.0)], bas=[(0, .33), (.4, .26), (1.1, .25), (2.5, .25), (2.62, .50), (4.71, .52)],
              toit=[(1.72, 1.40), (1.95, 1.46), (2.3, 1.48), (2.52, 1.46)], vert=[(1.24, 1.72), (1.46, 1.86), (2.28, 2.36), (2.50, 2.50)], genres='mvm', portes=[(1.38, 2.40, 'av')], capot=(.14, 1.12), hab=(1.15, 2.5), benne=(2.56, 4.71, .57), coupes=[2.50, 2.56], bombe_lun=0.02, chute=[(0, .03), (2.5, .03), (2.56, .002), (5, .002)], galbe=[(0, .95), (.15, .985), (.5, 1), (1, .985)])
P505 = dict({**FIN, 'jonc': 'chrome'}, **releve(315, 1385, 2.74, (579, 577), (403, 377), haut=[(45, 278), (100, 245), (180, 222), (300, 205), (480, 196), (580, 205), (900, 215), (1360, 226), (1460, 222), (1560, 232), (1700, 255), (1740, 270), (1748, 290)],
            bas=[(45, 420), (160, 455), (470, 485), (1240, 485), (1520, 480), (1690, 465), (1748, 440)], toit=[(735, 50), (800, 35), (900, 30), (1000, 31), (1100, 37), (1230, 52), (1310, 78)],
            vert=[(570, 762), (598, 782), (968, 990), (1010, 1016), (1218, 1204), (1227, 1212), (1348, 1232), (1460, 1312)], genres='mvmvmvm', portes=[(562, 978, 'av'), (978, 1358, 'ar')], capot=(75, 500), coffre=(1478, 1715), hab=(520, 1470)),
            plan_av=3.4, larg=AV504['larg'], nez=[(0, .06), (.3, .0), (.6, .02), (1, .10)], galbe=[(0, .95), (.2, .98), (.48, 1), (.56, .997), (.80, .985), (.95, .965), (1, .95)], bombe_pb=.22, bombe_lun=.14, gal=.73, auvent=None, biais=.35, mat_gouttiere='plastique')
COROLLA = dict(roues=(.74, 3.02, 4.05), haut=[(0, .72), (.1, .745), (.5, .81), (1.1, .87), (1.3, .86), (3.1, .87), (3.35, .90), (3.7, .875), (3.9, .84), (4.05, .80)], bas=[(0, .26), (.4, .22), (2.0, .17), (3.4, .24), (4.05, .30)], toit=[(1.68, 1.245), (1.95, 1.30), (2.4, 1.32), (2.85, 1.275), (3.0, 1.25)],
               vert=[(1.13, 1.66), (1.42, 1.79), (2.10, 2.20), (2.20, 2.25), (2.90, 2.77), (3.02, 2.90), (3.38, 2.98)], genres='mvmvmm', portes=[(1.27, 2.15, 'av'), (2.15, 3.0, 'ar')], capot=(.12, 1.04), coffre=(3.42, 3.94), hab=(1.05, 3.3), galbe=[(0, .94), (.2, .98), (.5, 1), (.62, .995), (.9, .975), (1, .94)], nez=[(0, .06), (.3, .01), (1, .0)])
R12 = dict(FIN, **releve(600, 1342, 2.44, (671, 671), (304, 304), haut=[(372, 437), (400, 420), (500, 405), (650, 393), (770, 389), (1200, 390), (1330, 382), (1415, 376), (1500, 397), (1600, 428), (1640, 450)],
           bas=[(372, 545), (470, 570), (700, 597), (1240, 600), (1450, 590), (1600, 565), (1640, 550)], toit=[(850, 278), (885, 262), (920, 254), (1000, 249), (1150, 247), (1260, 251), (1312, 263)],
           vert=[(768, 884), (789, 900), (1020, 1026), (1054, 1058), (1264, 1216), (1418, 1312)], genres='mvmvm', portes=[(735, 1032, 'av'), (1032, 1300, 'ar')], capot=(390, 725), coffre=(1432, 1622), hab=(700, 1420)),
           bombe_pb=.17, bombe_lun=.12, gal=.74, galbe=[(0, .955), (.2, .98), (.55, 1), (.63, .996), (.85, .975), (1, .95)], conge=.05)
P404 = dict(FIN, **releve(344, 1345, 2.65, (730, 742), (378, 378), haut=[(110, 392), (125, 372), (300, 361), (550, 352), (650, 357), (1270, 365), (1375, 363), (1500, 373), (1660, 380), (1690, 388)],
            bas=[(110, 580), (200, 595), (500, 636), (1200, 636), (1460, 605), (1690, 592)], toit=[(680, 212), (710, 203), (760, 194), (900, 188), (1050, 192), (1200, 206), (1290, 222)],
            vert=[(650, 714), (669, 736), (942, 942), (962, 962), (1258, 1164), (1378, 1290)], genres='mvmvm', portes=[(592, 940, 'av'), (940, 1279, 'ar')], capot=(130, 575), coffre=(1398, 1675), hab=(600, 1390)),
            bombe_pb=.20, bombe_lun=.13, gal=.75, larg=[(0, .95), (.2, .975), (.9, 1), (3.2, 1), (4.0, .985), (4.5, .95)], galbe=[(0, .955), (.2, .98), (.6, 1.0), (.76, 1.0), (.80, .990), (.93, .985), (1, .965)], conge=.035)
W123 = dict(FIN, **releve(388, 1423, 2.795, (594, 561), (386, 353), haut=[(105, 285), (200, 268), (400, 250), (640, 236), (900, 230), (1380, 222), (1510, 220), (1600, 228), (1740, 240), (1772, 256), (1788, 288)],
            bas=[(105, 450), (250, 480), (550, 505), (1290, 500), (1600, 460), (1788, 440)], toit=[(735, 82), (780, 65), (900, 53), (1050, 52), (1200, 56), (1300, 66), (1340, 80)],
            vert=[(650, 785), (692, 822), (996, 994), (1034, 1023), (1234, 1216), (1243, 1224), (1352, 1244), (1510, 1338)], genres='mvmvmvm', portes=[(640, 1025, 'av'), (1025, 1380, 'ar')], capot=(120, 635), coffre=(1528, 1755), hab=(600, 1500)),
            bombe_pb=.20, bombe_lun=.16, gal=.74, larg=[(0, .94), (.3, .98), (.9, 1), (3.6, 1), (4.7, .95)], nez=[(0, .04), (1, .0)], galbe=[(0, .955), (.2, .98), (.60, 1.0), (.70, 1.0), (.73, .992), (.90, .978), (1, .955)], conge=.05)
BEETLE = dict(roues=(.77, 3.17, 4.08), klarg=.80, haut=[(0, .40), (.10, .58), (.3, .76), (.6, .91), (1.0, .99), (1.3, 1.01), (2.9, 1.01), (3.24, .985), (3.46, .87), (3.72, .67), (3.92, .47), (4.08, .36)], bas=[(0, .30), (1.2, .22), (2.6, .22), (4.08, .30)],
              toit=[(1.56, 1.35), (1.75, 1.445), (2.0, 1.495), (2.3, 1.50), (2.6, 1.45), (2.86, 1.35), (3.0, 1.28)], vert=[(1.33, 1.58), (1.45, 1.67), (2.24, 2.24), (2.36, 2.35), (2.94, 2.70), (3.25, 2.87)], genres='mvmvm', portes=[(1.40, 2.30, 'av')], capot=(.16, 1.26), coffre=(3.34, 3.94),
              larg=[(0, .45), (.3, .66), (1.2, .97), (1.8, 1), (2.8, .98), (3.6, .70), (4.08, .4)], hab=(1.3, 3.2), galbe=ROND, chute=[(0, .02), (.3, .10), (1.0, .10), (1.3, .03), (2.9, .03), (3.3, .10), (4.1, .02)], sans_passages=True, gal=.88, bombe_capot=.9, bombe_pb=.10, bombe_lun=.10, marge_lun=.12, allege_lun=.24, haut_lun=.86, rayon_baie=.09, rayon_vitre=.05, rond_toit=3.2, jonc='chrome', conge=.02)
CV2 = dict(roues=(.70, 3.06, 3.76), klarg=.80, haut=[(0, .50), (.12, .68), (.3, .83), (.6, .93), (1.0, 1.0), (1.3, 1.0), (3.76, 1.0)], bas=[(0, .34), (1.2, .30), (3.76, .32)], toit=[(1.78, 1.44), (1.95, 1.50), (2.1, 1.52)], vert=[(1.32, 1.78), (1.50, 1.86), (2.05, 2.05), (2.12, 2.12)], genres='mvm', portes=[(1.40, 2.08, 'av')], capot=(.14, 1.26),
           larg=[(0, .55), (.3, .68), (1.2, .98), (3.8, 1)], caisson=True, hab=(1.25, 2.1), galbe=ROND, chute=[(0, .02), (.3, .12), (1.0, .10), (1.3, .03), (4, .03)], sans_passages=True, gal=.86, bombe_capot=.9, sur_toit=.32, lunette='aucune', nervure=.012, hayon='battant', arriere='aucun')
R4F = dict(roues=(.54, 2.86, 3.66), haut=[(0, .80), (.08, .84), (.3, .89), (1.15, .95), (3.66, .97)], bas=[(0, .34), (1.1, .30), (3.66, .34)], toit=[(1.52, 1.40), (1.75, 1.47), (1.98, 1.49)], vert=[(1.2, 1.52), (1.42, 1.66), (1.90, 1.90), (1.98, 1.98)], genres='mvm', portes=[(1.18, 1.94, 'av')], capot=(.12, 1.10), caisson=True, hab=(1.1, 2.0), sur_toit=.21, lunette='aucune', arriere='aucun', gal=.84, bombe_pb=.05)
VAN = dict(galbe=[(0, .955), (.15, .985), (.5, 1), (1, .985)], gal=.88, chute=[(0, .002)], base=.995, chute_toit=.09, bombe_pb=.14, rond_toit=2.6, plan_av=4.0, larg=[(0, .93), (.4, .985), (.9, 1), (3.8, 1), (4.6, .95)], hayon='haut', mat_cadre='plastique', gouttiere=True, mat_gouttiere='peinture', bombe_vitre=.015, haut_vitre=.88, allege=.04, bombe_lun=.05)
T3 = dict(VAN, roues=(1.13, 3.58, 4.57), haut=[(0, 1.24), (.3, 1.27), (4.57, 1.27)], bas=[(0, .42), (1.6, .36), (4.57, .42)], toit=[(.74, 1.86), (1.2, 1.92), (2.4, 1.93), (3.8, 1.91), (4.18, 1.86)], nez=[(0, .06), (.15, .0), (.6, .03), (1, .15)], poupe=[(0, .03), (.6, 0), (1, .12)],
          vert=[(.26, .74), (.46, .82), (1.50, 1.50), (1.66, 1.66), (2.75, 2.75), (2.88, 2.88), (4.02, 3.92), (4.42, 4.20)], genres='mvmvmvm', portes=[(.42, 1.58, 'av'), (1.62, 2.82, 'ar', 'd')], hab=(.4, 4.4), plancher=.52)
T2 = dict(VAN, roues=(1.05, 3.45, 4.51), haut=[(0, 1.20), (.25, 1.235), (4.51, 1.235)], bas=[(0, .40), (1.6, .34), (3.0, .34), (4.51, .44)], toit=[(.56, 1.80), (.9, 1.90), (1.6, 1.94), (3.4, 1.93), (4.1, 1.88), (4.36, 1.80)], nez=[(0, .07), (.25, .02), (.6, .0), (1, .05)], poupe=[(0, .05), (.6, 0), (1, .08)], plan_av=2.4, rond=.20, bombe_pb=.24, bombe_lun=.10,
          vert=[(.32, .60), (.52, .74), (1.42, 1.44), (1.62, 1.62), (2.20, 2.20), (2.31, 2.31), (2.89, 2.89), (3.0, 3.0), (3.58, 3.58), (3.69, 3.69), (4.24, 4.18), (4.40, 4.30)], genres='mvmvmvmvmvm', portes=[(.44, 1.56, 'av'), (1.60, 2.95, 'ar', 'd')], hab=(.4, 4.4), plancher=.50, rayon_vitre=.05, rayon_baie=.12, haut_vitre=.93, allege=.10, rond_toit=2.8)
J7 = dict(VAN, roues=(.98, 3.48, 4.46), haut=[(0, 1.29), (.2, 1.325), (4.46, 1.325)], bas=[(0, .38), (1.7, .33), (4.46, .38)], toit=[(.46, 2.02), (.8, 2.12), (2.2, 2.18), (3.9, 2.15), (4.34, 2.06)], nez=[(0, .05), (.3, 0), (.7, .01), (1, .05)], poupe=[(0, .02), (.6, 0), (1, .03)], plan_av=3.4, bombe_pb=.20, chute_toit=.10, rayon_baie=.08,
          vert=[(.24, .46), (.44, .62), (1.12, 1.18), (1.32, 1.34), (2.28, 2.28), (2.42, 2.42), (3.32, 3.32), (3.44, 3.44), (4.24, 4.20), (4.40, 4.36)], genres='mvmvmvmvm', portes=[(.36, 1.24, 'av'), (1.28, 2.36, 'ar', 'd')], hab=(.35, 4.35), plancher=.42, hayon='battant')
HIACE = dict(VAN, roues=(.94, 3.28, 4.34), haut=[(0, 1.12), (.3, 1.15), (4.34, 1.15)], bas=[(0, .36), (1.5, .32), (4.34, .36)], toit=[(.76, 1.78), (1.2, 1.85), (2.4, 1.87), (3.8, 1.85), (4.06, 1.80)], nez=[(0, .05), (.2, 0), (.55, .03), (1, .13)], poupe=[(0, .03), (.6, 0), (1, .10)],
             vert=[(.25, .76), (.45, .84), (1.38, 1.38), (1.58, 1.58), (2.66, 2.66), (2.78, 2.78), (3.92, 3.84), (4.22, 4.08)], genres='mvmvmvm', portes=[(.40, 1.48, 'av'), (1.54, 2.72, 'ar', 'd')], hab=(.35, 4.2), plancher=.46)
J9 = dict(VAN, roues=(1.05, 3.55, 4.72), haut=[(0, .92), (.1, .99), (.35, 1.10), (.55, 1.16), (4.72, 1.18)], bas=[(0, .36), (1.7, .34), (4.72, .38)], toit=[(1.04, 2.06), (1.4, 2.20), (2.6, 2.26), (4.2, 2.24), (4.58, 2.16)], nez=[(0, .06), (.3, 0), (1, .02)],
          vert=[(.56, 1.04), (.80, 1.14), (1.42, 1.46), (1.60, 1.62), (2.70, 2.70), (2.85, 2.85), (4.30, 4.26), (4.62, 4.58)], genres='mvmvmvm', portes=[(.72, 1.52, 'av'), (1.56, 2.78, 'ar', 'd')], capot=(.14, .52), hab=(.5, 4.6), plancher=.44, chute=[(0, .03), (.5, .02), (.6, .002)])
ESTAF = dict(VAN, roues=(.85, 3.12, 4.07), haut=[(0, 1.02), (.12, 1.06), (.3, 1.10), (4.07, 1.10)], bas=[(0, .34), (1.5, .30), (4.07, .34)], toit=[(.72, 1.76), (1.1, 1.88), (2.4, 1.92), (3.6, 1.90), (3.95, 1.80)], nez=[(0, .05), (.4, 0), (1, .08)],
             vert=[(.24, .70), (.45, .80), (1.10, 1.14), (1.26, 1.28), (2.36, 2.36), (2.48, 2.48), (3.64, 3.58), (3.96, 3.86)], genres='mvmvmvm', portes=[(.38, 1.18, 'av'), (1.22, 2.42, 'ar', 'd')], hab=(.3, 3.9), plancher=.40, plan_av=2.6)
U452 = dict(VAN, roues=(1.0, 3.3, 4.36), haut=[(0, 1.20), (.3, 1.24), (4.36, 1.24)], bas=[(0, .50), (1.5, .42), (3.0, .42), (4.36, .52)], toit=[(.60, 1.78), (.95, 1.90), (2.4, 1.93), (3.9, 1.89), (4.18, 1.80)], nez=[(0, .06), (.3, .0), (.6, .03), (1, .11)], plan_av=2.2, rond=.12,
            vert=[(.24, .60), (.52, .70), (1.22, 1.22), (1.36, 1.36), (1.80, 1.80), (1.92, 1.92), (2.70, 2.70), (2.82, 2.82), (3.52, 3.52), (3.64, 3.64), (4.0, 3.96), (4.28, 4.18)], genres='mvmvmvmvmvm', portes=[(.46, 1.28, 'av'), (1.88, 2.76, 'ar', 'd')], hab=(.3, 4.2), plancher=.66, hayon='battant')
MB508 = dict(VAN, roues=(.95, 4.45, 5.95), haut=[(0, .98), (.12, 1.06), (.4, 1.18), (.62, 1.28), (5.95, 1.30)], bas=[(0, .42), (1.7, .42), (5.95, .46)], toit=[(1.10, 2.30), (1.5, 2.48), (2.6, 2.54), (5.4, 2.52), (5.86, 2.40)], nez=[(0, .06), (.35, 0), (1, .02)],
             vert=[(.66, 1.10), (.92, 1.22), (1.60, 1.62), (1.80, 1.80), (2.72, 2.72), (2.84, 2.84), (3.72, 3.72), (3.84, 3.84), (5.50, 5.46), (5.86, 5.82)], genres='mvmvmvmvm', portes=[(.80, 1.70, 'av'), (1.76, 2.78, 'ar', 'd')], capot=(.14, .60), hab=(.55, 5.8), plancher=.62, larg=[(0, .90), (.4, .97), (.9, 1), (5.4, 1), (5.95, .96)], chute=[(0, .04), (.55, .02), (.66, .002)], chute_toit=.13)


def bus(L, av, emp, belt, h, base=.42, pas=1.38, portes=(), front=.10, incl=.22, n=None):
    d0, d1 = av + .0, av + emp
    V0, G = [(front, front + incl), (front + .28, front + incl + .10)], 'm'
    d = V0[1][0]
    n = n or int(round((L - d - .35) / pas))
    p = (L - d - .35) / n
    for k in range(n):
        a = d + p * (k + 1)
        V0 += [(a - .07, a - .07), (a + .0, a + .0)]
        G += 'vm'
    V0 += [(L - .08, L - .16)]
    G += 'm'
    return dict(VAN, roues=(d0, d1, L), haut=[(0, belt - .02), (.3, belt), (L, belt)], bas=[(0, base - .04), (L, base)], toit=[(front + incl, h - .16), (front + incl + .5, h - .03), (L / 2, h), (L - .6, h - .03), (L - .14, h - .16)], nez=[(0, .05), (.3, 0), (1, .06)], poupe=[(0, .04), (.5, 0), (1, .05)], vert=V0, genres=G, portes=list(portes), hab=(.2, L - .15), plancher=base + .42,
                larg=[(0, .95), (.5, 1), (L - .5, 1), (L, .96)], galbe=[(0, .975), (.2, 1), (1, 1)], gal=.90, chute_toit=.17, bombe_pb=.16, haut_vitre=.84, allege=.02, hayon=None, pas=.6, rond=.16, base=1.0, haut_lun=.8)


BAS4 = dict(galbe=DROIT, base=.985, gal=.90, bombe_pb=.02, bombe_vitre=.004, gouttiere=True, mat_gouttiere='peinture', chute=[(0, .02), (1.3, .004)], larg=[(0, .97), (.4, 1), (9, 1)], plan_av=6.0, rond=.05, chute_toit=.03, bombe_capot=.6, passage=1.2)
LR109 = dict(BAS4, roues=(.70, 3.47, 4.45), haut=[(0, 1.04), (.2, 1.08), (.5, 1.12), (1.32, 1.19), (4.45, 1.19)], bas=[(0, .60), (1.2, .54), (1.3, .46), (2.9, .46), (3.0, .56), (4.45, .58)], toit=[(1.60, 1.945), (1.75, 1.975), (3.0, 2.0), (4.2, 1.985), (4.40, 1.96)], rond_toit=5,
             vert=[(1.40, 1.60), (1.56, 1.72), (2.28, 2.28), (2.40, 2.40), (2.62, 2.62), (4.10, 4.10), (4.44, 4.42)], genres='mvmmvm', portes=[(1.44, 2.36, 'av')], capot=(.10, 1.30), hab=(1.35, 4.4), hayon='battant', plancher=.62, pare_brise=[(0, .5), (.5, 1)], porte2=True)
J40 = dict(BAS4, roues=(.72, 3.01, 3.84), haut=[(0, 1.06), (.1, 1.09), (.6, 1.13), (1.25, 1.17), (3.84, 1.17)], bas=[(0, .62), (1.1, .52), (2.4, .50), (3.84, .60)], toit=[(1.44, 1.80), (1.6, 1.88), (2.6, 1.95), (3.6, 1.92), (3.78, 1.84)],
           vert=[(1.30, 1.44), (1.44, 1.54), (2.10, 2.10), (2.22, 2.22), (2.36, 2.36), (3.42, 3.42), (3.78, 3.72)], genres='mvmmvm', portes=[(1.32, 2.18, 'av')], capot=(.10, 1.22), hab=(1.25, 3.8), hayon='battant', plancher=.60, mat_toit='peinture2', gal=.92, chute_toit=.045, rond_toit=5, klarg=.93, ailes=True, sans_passages=True)
PATROL = dict(BAS4, roues=(.75, 3.10, 4.07), haut=[(0, 1.00), (.1, 1.03), (.6, 1.07), (1.30, 1.12), (4.07, 1.12)], bas=[(0, .56), (1.2, .48), (2.6, .46), (4.07, .56)], toit=[(1.64, 1.84), (1.85, 1.93), (2.8, 1.97), (3.8, 1.94), (4.0, 1.86)],
              vert=[(1.34, 1.64), (1.52, 1.76), (2.28, 2.28), (2.40, 2.40), (2.56, 2.56), (3.70, 3.70), (4.02, 3.94)], genres='mvmmvm', portes=[(1.40, 2.36, 'av')], capot=(.10, 1.28), hab=(1.3, 4.0), hayon='haut', plancher=.56, gal=.88, chute_toit=.05)
NIVA = dict(roues=(.69, 2.89, 3.72), haut=[(0, .88), (.12, .92), (.6, .955), (1.15, .99), (3.72, .995)], bas=[(0, .42), (1.0, .32), (2.4, .30), (3.72, .42)], toit=[(1.55, 1.45), (1.75, 1.505), (2.4, 1.52), (3.1, 1.50), (3.28, 1.45)],
            vert=[(1.18, 1.56), (1.38, 1.68), (2.15, 2.15), (2.26, 2.24), (3.10, 3.00), (3.52, 3.26)], genres='mvmvm', portes=[(1.26, 2.22, 'av')], capot=(.12, 1.10), hab=(1.1, 3.5), hayon='haut', gal=.84, passage=1.25, chute_toit=.05, bombe_pb=.06)
PAJERO = dict(NIVA, roues=(.69, 3.04, 3.93), haut=[(0, 1.00), (.12, 1.03), (.6, 1.07), (1.2, 1.12), (3.93, 1.12)], bas=[(0, .46), (1.1, .40), (2.6, .40), (3.93, .46)], toit=[(1.60, 1.78), (1.8, 1.83), (2.6, 1.85), (3.5, 1.83), (3.72, 1.78)],
              vert=[(1.26, 1.60), (1.44, 1.72), (2.30, 2.30), (2.42, 2.42), (3.36, 3.36), (3.82, 3.70)], genres='mvmvm', portes=[(1.34, 2.38, 'av')], capot=(.12, 1.18), hab=(1.2, 3.8), galbe=DROIT, base=.98)
GW460 = dict(BAS4, roues=(.73, 3.13, 3.96), haut=[(0, 1.04), (.1, 1.06), (.6, 1.09), (1.25, 1.13), (3.96, 1.13)], bas=[(0, .58), (1.2, .48), (2.6, .46), (3.96, .56)], toit=[(1.52, 1.895), (1.7, 1.92), (2.6, 1.93), (3.7, 1.925), (3.88, 1.90)], rond_toit=5,
             vert=[(1.28, 1.52), (1.46, 1.64), (2.24, 2.24), (2.36, 2.36), (2.50, 2.50), (3.60, 3.60), (3.92, 3.90)], genres='mvmmvm', portes=[(1.34, 2.32, 'av')], capot=(.10, 1.22), hab=(1.25, 3.9), hayon='battant', plancher=.58, gal=.92)
UAZ = dict(BAS4, roues=(.70, 3.08, 3.78), haut=[(0, 1.02), (.08, 1.08), (.4, 1.14), (1.35, 1.19), (3.78, 1.19)], bas=[(0, .56), (1.2, .42), (2.6, .42), (3.78, .52)], toit=[(1.60, 1.82), (1.9, 1.89), (2.8, 1.91), (3.5, 1.89), (3.68, 1.80)], fin_d=3.80,
           vert=[(1.38, 1.60), (1.54, 1.68), (2.08, 2.06), (2.18, 2.16), (2.80, 2.72), (2.92, 2.80), (3.56, 3.54), (3.74, 3.68)], genres='mvmvmvm', portes=[(1.37, 2.13, 'av'), (2.13, 2.86, 'ar')], capot=(.08, 1.08), hab=(1.3, 3.7), hayon='bas', plancher=.60, mat_toit='bache', gal=.90, gouttiere=False, chute_toit=.045, rond_toit=6, mat_poignee='peinture', lunettes=[(.1, .45), (.55, .9)], pare_brise=[(0, .5), (.5, 1)])
CJ7 = dict(BAS4, roues=(.55, 2.92, 3.45), klarg=.90, haut=[(0, 1.00), (.06, 1.04), (.5, 1.07), (1.5, 1.14), (3.45, 1.14)], bas=[(0, .56), (1.0, .50), (3.45, .52)], toit=[(1.62, 1.72), (1.75, 1.74), (2.5, 1.76), (3.24, 1.78), (3.36, 1.74)], fin_d=3.45, larg=[(0, .66), (.4, .72), (1.45, .92), (1.55, 1), (3.5, 1)],
           vert=[(1.50, 1.62), (1.64, 1.72), (2.34, 2.38), (2.46, 2.46), (3.26, 3.12), (3.44, 3.34)], genres='mvmvm', portes=[(1.50, 2.42, 'av')], capot=(.05, 1.44), hab=(1.45, 3.4), plancher=.58, mat_toit='bache', gal=.98, gouttiere=False, ailes='plates', sans_passages=True, hayon='bas', mat_poignee='plastique', chute_toit=.02)
COULEURS = {}


# --- habitacle, dessous, détails de carrosserie ---
INCL = {'berline': .42, '4x4': .52, 'utilitaire': .78, 'camion': .74, 'bus': .92}      # plan du volant par rapport à la verticale


def dedans(C, style='berline', tr=0.62, **k):
    E, c = C.E, C.c
    S = list(c['sieges'])
    if not S:
        return
    E.famille = habitacles.famille(c['id'], style)
    if C.r.get('benne') or C.r.get('cabine'):                         # passagers du plateau : bancs de bois le long des ridelles
        fond = float(C.z(C.r['benne'][0])) if C.r.get('benne') else C.zav - C.fin
        D = [s for s in S if s[2] < fond]
        S = [s for s in S if s[2] >= fond]
        for sg in (1, -1):
            K = [s for s in D if s[0] * sg > .2]
            if K:
                z0, z1, xx, yy = max(s[2] for s in K) + .28, min(s[2] for s in K) - .28, K[0][0], K[0][1] - .06
                E.p('caisse', 'bois', 1)
                for e in (-.13, 0, .13):
                    E.boite((xx + e, yy, (z0 + z1) / 2), (.11, .03, z0 - z1), .005)
                E.m('chassis', 0)
                for z in (z0 - .1, (z0 + z1) / 2, z1 + .1):
                    E.boite((xx, yy - .12, z), (.30, .22, .04), .005)
    h = S[0]
    E.sol_, E.hanche_ = C.sol, h
    E.autoradio = c.get('autoradio', False)
    malle = style == 'berline' and len({round(s[2], 1) for s in S}) > 1 and bool(C.r.get('coffre')) and not C.r.get('hayon') and hasattr(C, 'flun')
    if style in ('berline', '4x4', 'utilitaire') and not C.r.get('benne') and not C.r.get('cabine'):
        E.arriere_ = (C, style, malle)
    zp = min(h[2] + (.68 if style in ('camion', 'bus') else .64), float(C.z(C.r['vert'][0][0])) - 0.17 if C.r.get('vert') else 9)     # la planche se règle sur le conducteur
    dd = float(C.dz(zp))
    y = float(C.epaule(dd)) - 0.01
    cote = float(C.demi(dd)) * 0.93
    camion = style in ('camion', 'bus')
    prof = min(.45, max(.10, float(C.z(C.r['vert'][0][0])) - zp - .05))
    E.planche_ = (zp, y, 2 * cote, prof)
    T = [h[2] + .90, C.zess[0] - c['rayon'] - .06]                    # tablier : à une jambe du siège, devant le passage de roue et derrière le moteur
    if style == 'camion':
        T.append(C.zav - .22 - .78 - .02)
    elif 'capot' in C.r:
        T.append(float(C.z(C.r['capot'][0] + .02)) - .14 - .36 - .02)
    E.tablier_ = max(zp + max(prof, .14), min(T))
    arriere = c['id'] in ('vw_beetle', 'vw_combi_t2', 'renault_estafette') or c['motrices'] == 'V'
    zr = sorted({round(s[2], 1) for s in S}, reverse=True)            # le tunnel s'arrête sous la première banquette
    fond = zr[1] + .26 if len(zr) > 1 else zr[0] - .30
    garnissage.plancher(E, c, h, fond, None if camion or style == 'utilitaire' and arriere or abs(h[0]) < .2 else (.075, .20) if arriere else (min(.145, h[1] - .10 - C.sol), .26), 2 * cote)
    q.planche(E, zp, y, 2 * cote, h, prof=min(.45, max(.10, float(C.z(C.r['vert'][0][0])) - zp - .05)), simple=style in ('4x4', 'utilitaire'), haut=0.24 if not camion else 0.3, rv=0.20 if not camion else 0.25, incl=k.get('incl', INCL[style]), branches=k.get('branches', 3 if style == '4x4' else 2), radio=style != '4x4')
    if getattr(E, 'levier_volant', False):                            # 404 : vitesses au volant, sous la jante à droite
        o = np.array(E.pivots['volant']) + (0, -.065, .10)
        t = o + (-.185, .0, -.06)
        E.p('interieur', 'chrome', 1).tube([o, (o + t) / 2 + (0, .004, 0), t], [.0070, .0062, .0056], 9)
        E.m('plastique', 0).tour(t, t + (t - o), [(-.012, .006), (.0, .010), (.020, .0125), (.036, .011), (.041, .006), (.042, 0)], 16)
    elif not getattr(E, 'levier_bord', False):                          # Renault 4 et 2CV : levier au tableau de bord
        zl, pied_l = h[2] + .315, C.sol
        if style == 'camion' and len(C.zess) > 1:                     # derrière le capot moteur s'il entre dans la cabine
            zm, P = bloc_camion(C)
            zl = min(zl, zm - P / 2 - .17)
            if zl < h[2] + .12 and c['id'] != 'gaz_66':                   # cabine avancée : levier planté sur le capot moteur, à portée de main (sur le GAZ-66 il est bien derrière le siège)
                zl, pied_l = h[2] + .22, c['rayon'] + .24 + .70 + .006
        elif style == 'utilitaire' and not arriere:
            zm, P, _, _ = bloc_avant(C)
            zl = min(zl, zm - P / 2 - .22)
        garnissage.levier(E, 0.0 if abs(h[0]) > 0.2 else 0.25, pied_l, zl, h)
    garnissage.pedalier(E, *E.pedales_)
    if style in ('berline', '4x4', 'utilitaire') and not getattr(E, 'levier_bord', False):
        garnissage.frein_main(E, h)
    # sièges : devant séparés, derrière banquettes
    rangs = {}
    S = [s if s[2] > C.zav - C.fin + .52 else (s[0], s[1], C.zav - C.fin + .52) for s in S]
    for s in S:
        rangs.setdefault(round(s[2], 1), []).append(s)
    m = k.get('mat', 'skai')
    for i, z in enumerate(sorted(rangs, reverse=True)):
        R = sorted(rangs[z], key=lambda s: s[0])
        if i and len(R) > 1 and style in ('berline', '4x4', 'camion', 'utilitaire') and max(b[0] - a[0] for a, b in zip(R, R[1:])) < (0.75 if style != 'berline' else 1.1):
            xs = [s[0] for s in R]
            l, xm = xs[-1] - xs[0] + 0.46, (xs[0] + xs[-1]) / 2
            if malle and z == min(rangs):                             # banquette de berline : d'un flanc à l'autre
                l, xm = 2 * (C.w - .155), 0.0
            elif style != 'camion' and len(C.zess) > 1 and C.sol < 2 * c['rayon'] and R[0][2] - .30 < C.zess[1] + c['rayon'] + .10 and R[0][2] + .34 > C.zess[1] - c['rayon'] - .10:
                l = min(l, 2 * (c['voie'] / 2 - .225))                 # entre les passages de roues
            q.siege(E, (xm, R[0][1], R[0][2]), l, 0.52, mat=m, pied=min(.45, max(.10, R[0][1] - .155 - C.sol)))
        else:
            for s in R:
                q.siege(E, s, 0.46 if len(R) < 5 else 0.42, 0.60 if style != 'bus' else 0.66, mat=m, tete=style == 'berline' and not i and k.get('tete', False), pied=min(0.4, max(0.05, s[1] - 0.17 - C.sol)))
    if hasattr(C, 'fpb'):                                             # rétroviseur intérieur : pied sur la traverse, rotule, coque et miroir
        a, b = V(*C.fpb(.5, .96)), V(*C.fpb(.5, .80))
        m_ = V(0, min(a[1] - .075, b[1] + .01), min(b[2] - .075, a[2] - .03))
        E.retro_ = tuple(m_)
        E.p('interieur', 'plastique', 0).tour(a + (0, .004, -.004), a + (0, -1, -.3), [(0, .022), (.006, .021), (.010, .009)], 14)
        E.tube([a + (0, -.004, -.006), (0, (a[1] + m_[1]) / 2, m_[2] + .012), m_ + (0, 0, .010)], .0055, 8)
        E.boite(m_, (.235, .060, .022), .010, tourne=habitacles.rx(-.12))
        E.m('chrome', 0).boite(m_ + (0, .0015, -.0115), (.220, .046, .002), .0006, tourne=habitacles.rx(-.12))
    zt = float(C.z(C.r['vert'][0][1])) - 0.10 if C.r.get('vert') else 0
    if zt:
        yt = float(C.yl(C.r['toit'], C.r['vert'][0][1] + 0.1)) - 0.07
        if not hasattr(C, 'fpb'):
            E.m('garniture', 0).boite((h[0], yt - 0.03, zt), (0.40, 0.015, 0.14), 0.005, sym=True)


TRACTIONS = ('peugeot_j7', 'peugeot_j9', 'renault_estafette', 'renault_4_f6', 'renault_12', 'citroen_2cv_van')              # roues avant motrices : pas de pont à l'arrière


def bloc_avant(C):
    """Moteur avant : centre, longueur, bas et haut. Il reste devant le tablier, sa boîte passe sous le tunnel."""
    a, b = C.r.get('capot', (0, 1))
    z, P = float(C.z((a + b) / 2)) - .05, .52
    y0, y1 = float(C.bas((a + b) / 2)) + 0.05, float(C.epaule((a + b) / 2)) - 0.03
    if hasattr(C.E, 'planche_'):
        t = garnissage.tablier(C.E) + .02
        P = min(.52, max(.36, float(C.z(a + .02)) - .14 - t))
        z = max(z, t + P / 2)
        if z + P / 2 > C.zav - .10:                                   # cabine avancée : il n'y a plus de nez, le bloc entre dans la cabine sous un capot
            z = C.zav - .10 - P / 2
            y1 = min(y1, C.sol + .46)
    return z, P, y0, y1


def mecanique(C, moteur_ar=False, pont=True, camion=False, ech=True):
    E, c = C.E, C.c
    R, voie = c['rayon'], c['voie']
    for i, z in enumerate(C.zess):
        q.essieu(E, z, voie, R, pont=(i > 0 or c['motrices'] == '4') and c['motrices'] != 'V' and c['id'] not in TRACTIONS, lames=i > 0 or c['motrices'] == '4' or camion, camion=camion)
    r = C.r
    if 'capot' in r or moteur_ar:
        a, b = r.get('capot', (0, 1)) if not moteur_ar else r.get('coffre', (3, 4))
        z = float(C.z((a + b) / 2)) - (0.05 if not moteur_ar else 0)
        y0, y1 = float(C.bas((a + b) / 2)) + 0.05, float(C.epaule((a + b) / 2)) - 0.03
        P_ = .52
        if moteur_ar and c['id'] == 'vw_combi_t2':
            y1 = min(y1, C.sol + .02)
        if not moteur_ar and hasattr(E, 'planche_'):                  # le bloc reste devant le tablier, sa boîte passe sous le tunnel
            z, P_, y0, y1 = bloc_avant(C)
        q.moteur(E, (0, (y0 + y1) / 2 - 0.04, z), (0.34, min(0.46, y1 - y0 - 0.12), P_), 4, trans=not moteur_ar and (bool(getattr(E, 'tunnel_', None)) or not hasattr(E, 'planche_') or (y0 + y1) / 2 + .02 < C.sol))
        if not moteur_ar and hasattr(E, 'planche_'):
            garnissage.capot_moteur(E, z - P_ / 2 - .10, y1 + .02, .52)
        x = float(C.demi((a + b) / 2)) - C.r.get('puits', 0.32) - 0.02
        E.p('caisse', 'chassis', 1)
        z0, z1 = float(C.z(a + 0.02)), float(C.z(b))      # avant rapporté : ses joues viennent d'avants.py
        if not moteur_ar and hasattr(E, 'planche_'):                  # la cloison du compartiment reste devant les caves à pieds
            z1 = min(max(z1, garnissage.tablier(E) + .03), z0 - .30)
        if 'depart' not in r:
            E.nappe([[(x, y0, z0), (x, y1 + min(0, float(C.epaule(a + .02) - C.epaule((a + b) / 2))) - .03, z0)], [(x, y0, z1), (x, y1 + min(0, float(C.epaule(b) - C.epaule((a + b) / 2))) - .02, z1)]], ref=(9, 0, z0), sym=True)
        zc = z1 if not moteur_ar else z0
        E.nappe([[(-x, y0, zc), (-x, y1, zc)], [(x, y0, zc), (x, y1, zc)]], ref=(0, 0, zc - 5 if not moteur_ar else zc + 5))
        if not moteur_ar:
            E.m('plastique', 0).boite((0, (y0 + y1) / 2, z0 - 0.09 - (0.10 if 'depart' in C.r else 0)), (0.55, y1 - y0 - 0.08, 0.05), 0.01)
            E.m('plastique').boite((x - 0.14, y1 - 0.14, z1 + 0.16), (0.18, 0.18, 0.25), 0.01)
            E.m('garniture').boite((-x + 0.12, y1 - 0.10, z1 + 0.14), (0.12, 0.15, 0.18), 0.02)
    if ech:
        q.echappement(E, -0.32 * C.w, C.zess[0] - 0.6, C.zav - C.fin + 0.10, min(max(0.16, float(C.bas(2.0)) + 0.04), C.sol - .12))
    if not camion:
        E.p('caisse', 'chassis', 0).boite((0, min(C.sol - .11, max(0.22, float(C.bas(3.4)) + 0.06)), C.zess[-1] - 0.55 if len(C.zess) > 1 else 0), (0.7, 0.16, 0.42), 0.05)


def roues(E, c, sculpture='route', style='trous', large=None, enjo=True, jante=0.60, jumelees=False, **k):
    R = c['rayon']
    l = large or R * 0.56
    q.roue(E, 'roue_av', R, l, jante, sculpture, style, enjo, **k)
    if jumelees:
        q.roue(E, 'roue_ar', R, l, jante, sculpture, style, enjo, creux=-l * 0.45, **k)
        P = E.L['roue_ar']
        n = len(P[0])
        for i in range(n):                                            # seconde roue, vers l'intérieur
            P[0].append(P[0][i] * (-1, 1, 1) - (l * 1.12, 0, 0))
        d = P[5]
        F = list(P[1])
        P[1] += [tuple(d + i for i in f)[::-1] for f in F]
        P[2] += list(P[2])
        P[3] += [max(1, v) if v else 0 for v in P[3]]
        P[4] += list(P[4])
        P[5] *= 2
    else:
        q.roue(E, 'roue_ar', R, l, jante, sculpture, style, enjo, **k)


def aile(E, x, z, r, y, large, r1=None, mat='peinture', a0=-0.1, a1=math.pi + 0.25, ep=0.02, bombe=0.05):
    """Aile séparée autour d'une roue : elle sort de la caisse, bombe, puis roule jusqu'au bord ourlé ; dessous en tôle nue."""
    T = np.linspace(a0, a1, 25)
    r1 = r1 or r
    b = bombe
    S = [(-large, b * .55), (-large * .75, b * .95), (-large * .5, b * 1.08), (-large * .28, b), (-large * .13, b * .70), (-large * .045, b * .36), (0, 0), (.002, -.018), (-.006, -.028), (-.020, -.026)]
    def rayon(t):
        k = .5 - .5 * math.cos(t) if 0 < t < math.pi else (0.0 if t <= 0 else 1.0)
        return r + (r1 - r) * k
    f = lambda t, e: (z + (rayon(t) + e) * math.cos(t), y + (rayon(t) + e) * math.sin(t))
    G = np.array([[(x + dx, f(t, e)[1], f(t, e)[0]) for dx, e in S] for t in T])
    E.m(mat, 2).nappe(G, ref=(x - large / 2, y, z), sym=True)
    for k in (0, -1):                                                 # bouts fermés
        g = G[k]
        E.poser(np.concatenate([g[:8], g[7:8] - (large * .97, 0, 0)]), [tuple(range(9))], ref=G[10 if k == 0 else -11].mean(0), sym=True)
    I = np.array([[(x + dx, f(t, e)[1], f(t, e)[0]) for dx, e in ((-.020, -.026), (-large * .5, b * .5), (-large, -.01))] for t in T])
    E.m('chassis', 1).nappe(I, ref=(x - large / 2, y + 30, z), sym=True)


def aile_pans(E, xi, X, z, R, jeu=.075, ep=.010, joue=.10):
    """Garde-boue de blindé : tôle d'acier pliée en cinq pans plats, tablier vertical étroit, bord rabattu."""
    h, l = R * 2 + jeu, R + jeu
    P = [(z + l + .05, R * 1.02), (z + l * .92, R * 1.55), (z + l * .52, h), (z - l * .52, h), (z - l * .92, R * 1.55), (z - l - .05, R * 1.02)]
    dessus = [[(x, y, a) for a, y in P] for x in (xi, X)]
    E.p('caisse', 'peinture', 2)
    for k in range(len(P) - 1):                                       # un pan par nappe : arêtes franches
        E.nappe([[c[k], c[k + 1]] for c in dessus], ref=((xi + X) / 2, R, z), sym=True)
        a, b = np.array(P[k]), np.array(P[k + 1])
        d = (np.array([z, R]) - (a + b) / 2)
        f = lambda q_: np.array([q_[0], q_[1]]) + (np.array([z, R]) - q_) * joue * .45
        E.nappe([[(X, a[1], a[0]), (X, b[1], b[0])], [(X, f(a)[1], f(a)[0]), (X, f(b)[1], f(b)[0])]], ref=(0, R, z), sym=True)
    E.m('chassis', 1)
    for k in range(len(P) - 1):
        E.nappe([[(x, c[1] - ep, c[0]) for c in P[k:k + 2]] for x in (xi, X - .004)], ref=((xi + X) / 2, 9, z), sym=True)


def aile_plate(E, x0, x1, y, z0, z1, chute=0.35, mat='peinture', ep=0.012, fin=None):
    if fin is not None:                                               # la bavette finit contre la cabine, jamais dedans
        z1 = max(z1, fin + chute * .45)
    P = np.array([(z0 + 0.045, y - 0.17), (z0 + 0.035, y - 0.08), (z0 + 0.005, y - 0.025), (z0 - 0.07, y), (z1 + 0.10, y), (z1, y - 0.06), (z1 - chute * 0.45, y - chute)])
    G = np.array([[(x, b, a) for x in (x0, x1 - 0.01, x1)] for a, b in P])
    G[:, 2, 1] -= 0.03
    E.m(mat, 2).nappe(G, ref=(0, y - 2, (z0 + z1) / 2), sym=True)
    E.m('chassis', 1).nappe(G - (0, 0.015, 0), ref=(0, y + 5, (z0 + z1) / 2), sym=True)


def secours(E, c, z, y, x=0.0, r=None):
    R = r or c['rayon']
    q.roue_secours(E, (x, y, z), (0, 0, -1), R, R * .5)


def caisson(E, z0, z1, x, y0, y1, mat='peinture', nerv=True, r=0.06, portes=True, fenetres=(), nv=5, toit=None, cloison=None):
    """Fourgon tôlé : panneaux nervurés, coins ronds, portes arrière battantes."""
    a = [math.pi / 2 * k / 3 for k in range(4)]
    C = [(x, y0), (x, y0 + 0.02), (x, y1 - r)] + [(x - r + r * math.cos(t), y1 - r + r * math.sin(t)) for t in a[1:]] + [(x * 0.5, y1 + 0.015), (0, y1 + 0.02)]
    C = C + [(-u, v) for u, v in C[-2::-1]]
    Z = np.linspace(z0, z1, 5)
    G = np.array([[(u, v, z) for u, v in C] for z in Z])
    ref = V(0, (y0 + y1) / 2, (z0 + z1) / 2)
    E.p('caisse', mat, 2).nappe(G, ref=ref)
    for z in (z0, z1):
        n = len(C)
        if z == z0 and cloison:                                       # ouvert sur la cabine : les dossiers sont dans la caisse, la cloison passe derrière eux
            zc, yc = cloison
            I = [(min(x - .05, max(.05 - x, u)), min(yc, max(y0 + .03, v))) for u, v in C]
            E.poser([(u, v, z) for u, v in C] + [(u, v, z) for u, v in I], [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)], ref=ref)
            E.m('garniture', 1).nappe(np.array([[(u, v, zz) for u, v in I + I[:1]] for zz in np.linspace(z0, zc, 4)]), ref=ref + V(0, 0, 0), fin=False)
            E.m('interieur', 1).poser([(u, v, zc) for u, v in I], [tuple(range(n))], ref=(0, ref[1], zc - 1))
            for a in (-.5, 0, .5):                                    # raidisseurs emboutis de la cloison
                E.boite((a * x, (y0 + yc) / 2 + .04, zc + .004), (.035, (yc - y0) * .72, .012), .005)
            continue
        E.poser([(u, v, z) for u, v in C], [tuple(range(n))], ref=ref)
    E.m('chassis', 1).boite((0, y0 - 0.02, (z0 + z1) / 2), (2 * x, 0.05, z0 - z1), 0.01)
    if nerv:
        for k in range(nv):
            z = z0 + (z1 - z0) * (k + 0.5) / nv
            E.m(mat, 0).boite((x + 0.004, (y0 + y1) / 2 - 0.02, z), (0.012, y1 - y0 - 2 * r - 0.05, (z0 - z1) / nv * 0.55), 0.005, sym=True)
    if portes:
        for sg in (1, -1):
            E.m(mat, 1).boite((sg * x * 0.49, (y0 + y1) / 2, z1 - 0.012), (x * 0.94, y1 - y0 - 0.10, 0.02), 0.006)
            for h in (0.2, 0.8):
                E.m('chrome', 0).boite((sg * x * 0.93, y0 + (y1 - y0) * h, z1 - 0.03), (0.09, 0.05, 0.02), 0.004)
        E.m('acier', 0).cyl((0.03, y0 + 0.05, z1 - 0.035), (0.03, y1 - 0.1, z1 - 0.035), 0.01, n=6)
        E.boite((0.07, y0 + (y1 - y0) * 0.42, z1 - 0.045), (0.14, 0.03, 0.015), 0.004)


def ridelles(E, z0, z1, x, y0, h=0.55, mat='bois', montants=4, plateau='bois', n=4, acier='chassis'):
    """Plateau à ridelles : planches, montants, charnières ; hayon."""
    E.p('caisse', plateau, 2).boite((0, y0, (z0 + z1) / 2), (2 * x, 0.05, z0 - z1), 0.004)
    E.m('chassis', 1)
    for k in range(6):
        E.boite((0, y0 - 0.07, z0 - 0.15 - (z0 - z1 - 0.3) * k / 5), (2 * x, 0.09, 0.07), 0.005)
    for k in range(n):
        y = y0 + 0.03 + h * (k + 0.5) / n
        e = h / n * 0.93
        E.m(mat, 2 if k in (0, n - 1) else 1).boite((x - 0.015, y, (z0 + z1) / 2), (0.03, e, z0 - z1), 0.003, sym=True)
        E.boite((0, y, z0 - 0.015), (2 * x - 0.06, e, 0.03), 0.003)
        E.p('coffre', mat, 2 if k in (0, n - 1) else 1).boite((0, y, z1 + 0.015), (2 * x - 0.06, e, 0.03), 0.003)
        E.p('caisse')
    E.pivot('coffre', (0, y0, z1), (1, 0, 0))
    for k in range(montants + 1):
        z = z0 - 0.04 - (z0 - z1 - 0.08) * k / montants
        E.m(acier, 1).boite((x + 0.012, y0 + h / 2 - 0.02, z), (0.022, h + 0.16, 0.055), 0.004, sym=True)
        E.m('acier', 0).cyl((x + 0.02, y0 + 0.02, z - 0.045), (x + 0.02, y0 + 0.02, z + 0.045), 0.012, n=6, sym=True)


def bache(E, z0, z1, x, y0, y1, arceaux=5, creux=0.03, mat='bache'):
    """Bâche tendue sur arceaux : creux entre les arceaux, bords lacés."""
    n = (arceaux - 1) * 4 + 1
    a = [math.pi / 2 * k / 4 for k in range(5)]
    r = 0.22
    C = [(x, y0), (x, y0 + (y1 - r - y0) * 0.5), (x, y1 - r)] + [(x - r + r * math.cos(t), y1 - r + r * math.sin(t)) for t in a[1:]] + [(0, y1 + 0.05)]
    C += [(-u, v) for u, v in C[-2::-1]]
    c = V(0, (y0 + y1) / 2)
    G = []
    for i in range(n):
        s = i / (n - 1)
        t = abs(math.sin(math.pi * s * (arceaux - 1)))
        k = 1 - creux * t
        G.append([(c[0] + (u - c[0]) * (k if v > y0 + 0.01 else 1 + 0.004), c[1] + (v - c[1]) * k if v > y0 + 0.01 else v, z0 + (z1 - z0) * s) for u, v in C])
    ref = V(0, c[1], (z0 + z1) / 2)
    E.p('caisse', mat, 2).nappe(G, ref=ref)
    E.m(mat, 1).doublure(G, 0.01, ref, mat)
    E.m(mat, 2).poser(G[0], [tuple(range(len(C)))], ref=ref)
    # panneau arrière relevé : ouverture sombre, rouleau
    E.m(mat, 1).tube([(-x + 0.05, y1 - 0.18, z1 - 0.01), (0, y1 - 0.10, z1 - 0.02), (x - 0.05, y1 - 0.18, z1 - 0.01)], 0.06, 7)
    for k in range(arceaux):
        z = z0 + (z1 - z0) * k / (arceaux - 1)
        E.m('chassis', 0).tube([(u * 0.985, v - 0.012, z) for u, v in C], 0.016, 5)
    for z in np.linspace(z0 - 0.15, z1 + 0.15, 8):
        E.m('garniture', 0).tube([(x + 0.012, y0 + 0.02, z), (x + 0.02, y0 - 0.16, z + 0.03)], 0.006, 4, sym=True)


def citerne(E, z0, z1, x, y, h, mat='peinture2'):
    """Cuve elliptique, cerclages, passerelle, trous d'homme."""
    n = 20
    T = [2 * math.pi * k / n for k in range(n)]
    C = lambda k, z: [(x * k * math.cos(t), y + h * k * math.sin(t), z) for t in T]
    G = [C(0.6, z0 + 0.10), C(0.9, z0 + 0.05), C(1, z0), C(1, (z0 + z1) / 2), C(1, z1), C(0.9, z1 - 0.05), C(0.6, z1 - 0.10)]
    ref = V(0, y, (z0 + z1) / 2)
    E.p('caisse', mat, 2).nappe(G, ferme=(False, True), ref=ref)
    for g in (G[0], G[-1]):
        E.poser(g, [tuple(range(n))], ref=ref)
    for k in range(4):
        z = z0 + (z1 - z0) * (k + 0.5) / 4
        E.m('acier', 0).nappe([C(1.012, z + 0.03), C(1.012, z - 0.03)], ferme=(False, True), ref=ref)
    E.m('chassis', 1).boite((0, y + h + 0.03, (z0 + z1) / 2), (0.4, 0.03, (z0 - z1) * 0.9), 0.004)
    for k in range(3):
        q.ecoutille(E, (0, y + h + 0.03, z0 + (z1 - z0) * (k + 0.5) / 3), 0.2, mat='acier')
    E.m('chassis', 1).boite((x * 0.55, y - h * 0.85, (z0 + z1) / 2), (0.08, 0.25, (z0 - z1) * 0.9), 0.01, sym=True)
    for sg in (1, -1):
        E.m('chassis', 0).tube([(sg * 0.25, y - h, z1 - 0.12), (sg * 0.25, y + h + 0.25, z1 - 0.12), (sg * 0.25, y + h + 0.25, z1 + 0.2)], 0.016, 5)
    for k in range(6):
        E.cyl((-0.25, y - h + 0.3 * k * h, z1 - 0.12), (0.25, y - h + 0.3 * k * h, z1 - 0.12), 0.011, n=5)
    for sg in (1, -1):
        E.m('acier', 0).cyl((sg * 0.5, y - h * 0.8, z1 - 0.05), (sg * 0.5, y - h * 0.8, z1 - 0.18), 0.05, n=10)


def berline(c, s, face='504', roue_='route', enjo=True, mat='skai', fini=None, **k):
    E = Engin(c['id'])
    C = Caisse(E, c, dict(s, **k.get('plus', {})))
    dedans(C, 'berline', mat=mat, tete=face in ('505', 'w123', 'corolla'))
    mecanique(C, moteur_ar=c['id'] == 'vw_beetle')
    roues(E, c, 'route', 'trous', enjo='grand' if enjo else False)
    chrome = face in ('r4', '504', 'r12', 'p404', 'w123', 'beetle', 'datsun')
    b = 'chrome' if chrome else 'plastique'
    Lp = s['roues'][2]
    A = dict(
        **{'504': lambda: (C.phare(.575, .69, 'rect', .165, .095), C.calandre(.385, .60, .775, 5, cadre='chassis', fin_=.0024), C.phare(.575, .555, 'rect', .155, .030, 'phare', 'caisse')),
           '505': lambda: (C.phare(.565, .650, 'rect', .20, .070, cercle='plastique'), C.calandre(.35, .585, .705, 5, 'plastique'), C.phare(.62, .545, 'rect', .12, .028, 'feu_orange', 'caisse', cercle='plastique')),
           'corolla': lambda: (C.phare(.60, .60, 'rect', .075, .06), C.phare(.44, .60, 'rect', .075, .06, piece=None), C.calandre(.35, .53, .67, 5, 'plastique', cadre='chrome'), C.phare(.52, .36, 'rect', .10, .03, 'feu_orange', 'caisse', cercle='plastique')),
           'datsun': lambda: (C.phare(.58, .58, 'rond', .085), C.calandre(.46, .49, .66, 7, 'chrome'), C.phare(.55, .37, 'rect', .09, .03, 'feu_orange', 'caisse')),
           'r12': lambda: (C.phare(.565, .685, 'rect', .13, .075), C.calandre(.42, .605, .76, 6, 'plastique', cadre='chrome'), C.phare(.58, .56, 'rect', .10, .028, 'feu_orange', 'caisse')),
           'p404': lambda: (C.phare(.63, .845, 'rond', .10, prof=.05), C.calandre(.49, .66, .86, 8), C.phare(.64, .62, 'rect', .05, .03, 'feu_orange', 'caisse')),
           'w123': lambda: (C.phare(.62, .68, 'rond', .092), C.phare(.44, .68, 'rond', .075), C.calandre(.24, .55, .815, 12, vertical=True), C.phare(.77, .68, 'rect', .035, .09, 'feu_orange', 'caisse')),
           'r4': lambda: (C.calandre(.62, .62, .82, 7, 'plastique', cadre='chrome'), C.phare(.50, .72, 'rond', .088, prof=.022), C.phare(.56, .53, 'rect', .06, .028, 'feu_orange', 'caisse')),
           'beetle': lambda: None}[face]() and {} or {})
    del A
    if face == 'beetle':
        for z, sg in ((C.zess[0], 1), (C.zess[1], -1)):
            aile(E.p('caisse'), c['voie'] / 2 + 0.115, z, c['rayon'] * 1.28, c['rayon'] * 0.96, 0.42, a0=0.14 if sg > 0 else -0.35, a1=math.pi + (0.35 if sg > 0 else -0.14), bombe=0.07)
        for sg, cg in ((1, 'g'), (-1, 'd')):
            p = V(sg * c['voie'] / 2 * 0.92, 0.66, C.zess[0] + c['rayon'] * 1.05)
            E.p('caisse', 'chrome', 1).tour(p, p + (0, 0.25, 1), [(-.12, .0), (-.1, .1), (.05, .11), (.062, .105), (.055, .095)], 18)
            E.p('ph_' + cg, 'phare', 2).tour(p, p + (0, 0.25, 1), [(.05, .098), (.065, .07), (.075, 0)], 16)
            E.pivot('ph_' + cg, p)
            r = V(sg * c['voie'] / 2 * 0.94, 0.62, C.zess[1] - c['rayon'] * 1.18)
            E.p('fe_' + cg, 'feu_rouge', 2).tour(r, r + (0, 0.35, -1), [(-.03, .075), (.02, .07), (.045, .04), (.05, 0)], 14)
            E.pivot('fe_' + cg, r)
        E.p('caisse', 'plastique', 1).boite((0, .28, (C.zess[0] + C.zess[1]) / 2), (0.1, .03, .1))
        E.boite((C.w * 1.12, .27, (C.zess[0] + C.zess[1]) / 2), (.24, .03, 1.35), .01, sym=True)
        P_ = [V(0, float(C.yl(C.r['haut'], d_)), float(C.z(d_))) for d_ in (3.06, 3.12, 3.18)]
        E.percer([rect2((k_ - 4.5) * .05 - .010, (k_ - 4.5) * .05 + .010, -.055, .055, .008) for k_ in range(10)], P_[1], (-1, 0, 0), P_[0] - P_[2], prof=.012, ep=(-.06, .10), recul=.06)
        for ar in (False, True):
            zz = C.zav - C.L + .12 if ar else C.zav - .10
            y = .40
            X = np.linspace(-.72, .72, 9)
            P = [V(x, y, zz + (-1 if ar else 1) * (.06 - .22 * abs(x / .72) ** 3)) for x in X]
            E.p('pc_ar' if ar else 'pc_av', 'chrome', 2).tube(P, .045, 8)
            E.pivot('pc_ar' if ar else 'pc_av', P[4])
        C.plaque_min(.42, True)
    else:
        feux = {'504': (.60, .64, .115, .085), '505': (.62, .70, .17, .08), 'corolla': (.58, .64, .16, .065), 'datsun': (.55, .60, .13, .06), 'r12': (.62, .62, .10, .06), 'p404': (.72, .74, .045, .15), 'w123': (.62, .70, .19, .075), 'r4': (.60, .60, .05, .10)}[face]
        x, y, t, h = feux
        if s.get('hayon'):
            x, t, h = .68, .055, .12
        C.phare(x, y, 'rect', t, h, 'feu_rouge', ar=True, cercle=b, prof=.012)
        C.phare(x + (t * .55 if t > h else 0), y + (0 if t > h else h * .62), 'rect', t * .42 if t > h else t * .95, h * .9 if t > h else h * .3, 'feu_orange', 'caisse', ar=True, cercle=b, prof=.018)
        yb, hb = {'504': (.47, .10), '505': (.52, .17), 'corolla': (.45, .15), 'datsun': (.42, .11), 'r12': (.46, .10), 'p404': (.49, .12), 'w123': (.47, .14), 'r4': (.42, .10)}[face]
        C.parechocs(False, yb, hb, .055, b, butoirs='noir' if face in ('504', 'w123', 'r12') else chrome)
        C.parechocs(True, yb + .02, hb, .055, b, butoirs='noir' if face in ('504', 'w123', 'r12') else chrome)
        C.plaque_min(yb + (.0 if face in ('505', 'corolla') else -hb / 2 - .062), False, hors=.095 if face in ('505', 'corolla') else .055)
        C.plaque_min(.60 if not s.get('hayon') else .62, True)
        if face not in ('504', 'r12'):
          C.baguette({'504': .60, '505': .535, 'corolla': .56, 'datsun': .60, 'r12': .30, 'p404': .835, 'w123': .755, 'r4': .50}[face], .35 if face != 'p404' else .2, Lp - .35, 'plastique' if face in ('505', 'corolla', 'w123') else 'chrome', .009 if face != '505' else .026)
        if face not in ('504', '505', 'r12', 'w123', 'p404'):
          C.baguette(.27, s['portes'][0][0] - .05, s['portes'][-1][1] - .3, b, .012)
    C.retro(s['portes'][0][0] + .10, mat=b)
    C.essuie()
    E.p('caisse', 'chrome', 0).cyl(C.fpb(.92, .02) + (0, -.01, .05), C.fpb(.92, .02) + (-.02, .85, -.35), .003, .0015, 5)
    if face == '504':
        n = len(s['genres']) - 1
        if not s.get('hayon'):                      # ouïes d'air du montant arrière, bas de caisse
            for sg in (1, -1):
                G = np.array([[C.cote(n, a, b, sg) + (sg * h, 0, 0) for a, h in ((.05, -.004), (.06, .006), (.17, .006), (.18, -.004))] for b in (.30, .50, .70, .90)])
                E.p('caisse', 'plastique', 1).nappe(G, ref=C.ref)
        C.bas_caisse(None, None, .235, .37)
    if face == '505':
        for sg in (1, -1):                                             # aileron noir du montant arrière
            G = np.array([[C.cote(6, a, b, sg) + (sg * h, 0, 0) for a, h in ((.10, -.004), (.14, .005), (.50, .005), (.54, -.004))] for b in (.02, .25, .50, .75, .97)])
            E.p('caisse', 'plastique', 1).nappe(G, ref=C.ref)
    if face in ('505', 'r12', 'w123', 'p404'):
        C.bas_caisse(None, None, .23, .34, mat='chassis' if face != 'p404' else 'peinture')
    d = s.get('coffre', (0, Lp))[1]
    x = float(C.flanc(Lp - .55, .72 * C.ky))
    E.p('caisse', 'peinture', 0).boite((-x - .002, .73 * C.ky, float(C.z(Lp - .55))), (.008, .14, .17), .004)
    if fini:
        fini(E, C)
    return E


def gyro(E, p, mat='feu_rouge', barre=0.0):
    p = V(*p)
    if barre:
        E.p('caisse', 'acier', 1).boite(p, (barre, .035, .10), .008)
        E.m('chassis', 0).boite(p - (barre * .42, .03, 0), (.04, .06, .06), .005, sym=True)
        for sg in (1, -1):
            E.p('gyro', mat, 1).tour(p + (sg * barre * .38, .018, 0), p + (sg * barre * .38, 1, 0), [(0, .075), (.09, .07), (.115, .05), (.12, 0)], 14)
        E.p('caisse', 'chrome', 1).tour(p + (0, .06, -.05), p + (0, .06, 1), [(0, .0), (0, .03), (.08, .04), (.16, .075), (.165, .07), (.06, .02)], 12)
    else:
        E.p('caisse', 'chassis', 1).cyl(p, p + (0, .03, 0), .085, n=14)
        E.p('gyro', mat, 1).tour(p + (0, .03, 0), p + (0, 1, 0), [(0, .075), (.10, .068), (.125, .045), (.13, 0)], 14)
    E.pivot('gyro', p + (0, .06, 0), (0, 1, 0))


def enseigne(E, C, mot, h=.15, l=.50, mat='peinture2'):
    zt = float(C.z(C.r['vert'][0][1] + .28))
    y = float(C.yl(C.r['toit'], C.r['vert'][0][1] + .28))
    E.p('caisse', mat, 1).boite((0, y + h / 2 + .02, zt), (l, h, .12), .02)
    for sg in (1, -1):
        q.texte(E, mot, (0, y + h / 2 + .02, zt + sg * .0615), (sg, 0, 0), (0, 1, 0), h * .62, 'plastique')


def flancs(E, C, mot, d, y, h, mat='marquage'):
    """Inscription sur les deux flancs, posée sur la tôle au droit de d."""
    for sg in (1, -1):
        x = float(C.flanc(d, y)) + .006
        q.texte(E, mot, (sg * x, y, float(C.z(d))), (0, 0, -sg), (0, 1, 0), h, mat)


def police(E, C, mot=None):
    zt = float(C.z(C.r['vert'][0][1] + .30))
    gyro(E, (0, float(C.yl(C.r['toit'], C.r['vert'][0][1] + .30)) + .06, zt), 'gyro_bleu' if False else 'feu_rouge', 1.0 * min(1.1, C.l * .6))
    flancs(E, C, mot or ('POLICE' if 'land' in E.id else 'POLÍCIA'), (C.r['portes'][0][0] + C.r['portes'][0][1]) / 2, .52 * C.ky * (1 if C.h < 1.7 else 1.45), .15, 'marquage')


def ambulance(E, C, croix=True):
    zt = float(C.z(C.r['vert'][0][1] + .30))
    gyro(E, (0, float(C.yl(C.r['toit'], C.r['vert'][0][1] + .30)) + .02, zt), 'feu_rouge')
    d = C.r['vert'][-1][0] - .75
    for sg in (1, -1):
        y = float(C.epaule(d)) - .28
        x = float(C.flanc(d, y)) + .006
        z = float(C.z(d))
        for a, b in ((.06, .18), (.18, .06)):
            E.p('caisse', 'feu_rouge', 1).rect((sg * x, y, z), (0, 0, -sg * a), (0, b, 0), uv=False)
    flancs(E, C, 'AMBULANCE' if 'land' in E.id else 'AMBULÂNCIA', (C.r['portes'][0][0] + C.r['portes'][0][1]) / 2, float(C.epaule(1.8)) - .22, .10, 'feu_rouge')


def fourgon(c, s, face='t3', style='utilitaire', fini=None, plus=None, terrain=False, **k):
    E = Engin(c['id'])
    C = Caisse(E, c, dict(s, **(plus or {})))
    dedans(C, style, tr=k.get('tr', .55), mat=k.get('mat', 'skai'))
    if face == 't2':                                                  # Combi : moteur à plat derrière l'essieu arrière
        C.r['coffre'] = (C.fin - .80, C.fin - .10)
    mecanique(C, moteur_ar=face == 't2', camion=c['rayon'] > .36 and not terrain)
    grand = c['rayon'] > .36
    roues(E, c, 'camion' if grand and not terrain else 'terrain' if terrain else 'route', 'trous', enjo=not grand, large=.2 if grand and not terrain else None)
    F = {'t2': (0, 0), 't3': ((.62, .86, 'rond', .095, None), (.48, .76, .94, 6, 'plastique')), 'hiace': ((.60, .82, 'rect', .12, .085), (.44, .74, .88, 4, 'plastique')), 'urvan': ((.58, .82, 'rect', .15, .08), (.40, .73, .87, 5, 'plastique')), 'e2000': ((.60, .80, 'rond', .085, None), (.42, .70, .85, 4, 'plastique')),
         'j9': ((.72, .74, 'rond', .10, None), (.52, .60, .86, 7, 'chrome')), 'j7': ((.70, .70, 'rond', .10, None), (.42, .56, .90, 9, 'chrome')), 'estafette': ((.62, .72, 'rond', .10, None), (.40, .55, .68, 4, 'chrome')), 'uaz': ((.64, .90, 'rond', .095, None), (.34, .72, .82, 5, 'plastique')),
         'mb508': ((.70, .86, 'rond', .105, None), (.46, .72, .98, 6, 'chrome'))}[face]
    p, g = F
    if face == 't2':                                                   # Combi T2 (brochure Kombi 80) : grille noire sous le pare-brise, clignotants aux bouts, monogramme embouti, ouïes arrière
        C.phare(.56, .86, 'rond', .092, prof=.028)
        C.calandre(.42, 1.045, 1.125, 5, 'plastique', cadre='plastique')
        C.phare(.505, 1.085, 'rect', .07, .042, 'feu_orange', 'caisse', cercle='plastique')
        e = .012
        c0 = [C.av(.105 * math.cos(t), .90 + .105 * math.sin(t), e) for t in np.linspace(0, 2 * math.pi, 28, endpoint=False)]
        E.p('logo', 'peinture', 1).tube(c0, .008, 6, ferme=True)
        for L in ([(-.045, .085), (0, .01), (.045, .085)], [(-.085, .045), (-.045, -.085), (0, .0), (.045, -.085), (.085, .045)]):
            E.tube([C.av(x_, .90 + y_, e) for x_, y_ in L], .007, 6)
        for sg in (1, -1):
            yy = 1.045
            E.percer([rect2(-.10, .10, (k_ - 4) * .032 - .0085, (k_ - 4) * .032 + .0085, .007) for k_ in range(9)], (sg * float(C.flanc(4.05, yy)), yy, float(C.z(4.05))), (0, 0, -sg), (0, 1, 0), prof=.014, recul=.05)
    elif face == 'j7':                                                 # J7 (brochure 1979) : phares ronds encastrés, trappe et calandre, tôle nervurée
        C.phare(.64, .80, 'rond', .092, prof=.03)
        C.calandre(.40, .71, .925, 7, 'chrome', cadre='chrome')
        C.phare(.72, .60, 'rect', .07, .032, 'feu_orange', 'caisse')
        E.p('caisse', 'chassis', 0).tube([C.av(x_, y_, .002) for x_, y_ in ((-.47, .58), (-.47, 1.08), (.47, 1.08), (.47, .58))], .003, 4)
        for sg in (1, -1):
            for k_ in range(6):
                yy = .74 + k_ * .055
                for a_, b_ in ((1.36, 2.30), (2.34, 4.30)):
                    X_ = [d_ for d_ in np.linspace(a_, b_, 22) if math.hypot(float(C.z(d_)) - C.zess[1], yy - c['rayon']) > C.Ra + .04]
                    if len(X_) > 2:
                        E.p('caisse', 'peinture', 0).tube([V(sg * (float(C.flanc(d_, yy)) + .001), yy, float(C.z(d_))) for d_ in X_], .011, 6)
    elif face == 'hiace':                                              # Hiace (brochure Toyota 1968) : quatre phares ronds dans la calandre
        C.calandre(.70, .69, .87, 5, 'plastique', cadre='chrome')
        C.phare(.60, .78, 'rond', .075, prof=.012)
        C.phare(.42, .78, 'rond', .075, prof=.012)
    if face not in ('t2', 'j7', 'hiace'):
      C.phare(p[0], p[1] if face != 'mb508' else .80, p[2], p[3], p[4], cercle='chrome' if face in ('j7', 'j9', 'estafette', 'mb508', 't3') else 'plastique')
      C.calandre(*g[:4], mat=g[4])
    if face not in ('t2', 'j7'):
      C.phare(p[0] + .02, (p[1] - .20) if face != 'mb508' else .60, 'rect', .075, .035, 'feu_orange', 'caisse')
    xl = c['dim'][1] / 2 * .86
    C.phare(xl, .86 if not grand else 1.02, 'rect', .055, .14, 'feu_rouge', ar=True, cercle='plastique')
    C.phare(xl, 1.03 if not grand else 1.20, 'rect', .055, .045, 'feu_orange', 'caisse', ar=True, cercle='plastique', prof=.026)
    m = 'chrome' if face in ('hiace', 'e2000') else 'peinture2' if face in ('t2', 't3', 'estafette') else 'chrome' if face == 'j7' else 'plastique'
    y = float(C.bas(0)) / C.ky + .06
    C.parechocs(False, y, .15, .07, m, butoirs=False)
    C.parechocs(True, y, .15, .07, m, butoirs=False)
    C.plaque_min(y, False, hors=.105)
    C.plaque_min(.72 if not grand else .86, True)
    if face not in ('t2', 'j7'):
      C.baguette(float(C.epaule(2)) / C.ky - .28, .5, s['roues'][2] - .4, 'plastique', .010)
    C.retro(s['portes'][0][0] + .10, .14, .16, (.15, .24), 'plastique')
    C.essuie()
    # nervures de la porte coulissante
    if len(s['portes']) > 1:
        a, b = s['portes'][1][:2]
        yy = float(C.epaule(3)) - .10
        E.p('caisse', 'chassis', 0).tube([V(-float(C.flanc(d, yy)) - .006, yy, float(C.z(d))) for d in (b + .02, b + 1.0)], .012, 5)
    if fini:
        fini(E, C)
    return E


def galerie(E, C, d0, d1, y=None, charge=True, x=None):
    """Galerie de toit chargée : barres, ballots, jerricans, pneu."""
    z0, z1 = float(C.z(d0)), float(C.z(d1))
    y = y or max(float(C.yl(C.r['toit'], d)) for d in (d0, (d0 + d1) / 2, d1)) + .07
    x = x or C.w * .74
    E.p('caisse', 'acier', 1)
    for h in (0, .14):
        E.tube([(x, y + h, z0), (x, y + h, z1), (-x, y + h, z1), (-x, y + h, z0)], .012, 5, ferme=True)
    n = max(4, int((z0 - z1) / .3))
    for i in range(n + 1):
        z = z0 + (z1 - z0) * i / n
        E.m('acier', 0).cyl((-x, y, z), (x, y, z), .010, n=5)
        E.cyl((x, y - .09 if i % 2 == 0 else y, z), (x, y + .14, z), .010, n=5, sym=True)
    if charge:
        g = np.random.default_rng(len(E.id) * 7)
        z = z0 - .28
        while z > z1 + .25:
            for u in (-.55, 0, .55):
                h = .16 + .16 * g.random()
                m = ('bache', 'garniture', 'bois', 'skai')[int(g.integers(4))]
                p, d = (u * x + .03 * g.normal(), y + h / 2 + .012, z + .04 * g.normal()), (.42 * x / .62, h, .40 + .1 * g.random())
                R_ = q.ry(.15 * g.normal())
                E.p('caisse', m, 1)
                if m == 'bois':
                    E.boite(p, d, .01, tourne=R_)
                else:
                    E.ballot(p, d, int(g.integers(9999)), dur=.45 if m != 'skai' else .25, tourne=R_)
                    for e in (-.22, .22):                             # ficelle ou sangle
                        E.m('garniture', 0).tube([np.array(p) + R_ @ V(e * d[0], a * d[1] * .52, b * d[2] * .52) for a, b in ((-1, 0), (-.8, .85), (0, 1), (.75, .85), (.98, 0), (.75, -.85), (0, -1), (-.8, -.85))], .006, 5, ferme=True)
                        E.m(m, 1)
            z -= .50
        for sg in (-1, 1):
            E.m('garniture', 0).tube([(sg * x, y + .12, z0 - .1), (0, y + .36, (z0 + z1) / 2), (-sg * x, y + .12, z1 + .1)], .008, 4)


def autobus(c, face, plus=None, **a):
    av, L, l, h = c['avant'], *c['dim']
    s = bus(L, av, c['essieux'][-1], **a)
    E = Engin(c['id'])
    C = Caisse(E, c, dict(s, **(plus or {})))
    h0 = c['sieges'][0]
    dedans(C, 'bus', tr=.60)
    mecanique(C, camion=True)
    roues(E, c, 'camion', 'camion', .27, False, jumelees=True, boulons=10)
    y = {'o303': .72, 'ikarus': .80, 'saviem': .74, 'of': .82}[face]
    C.phare(.92, y, 'rect' if face in ('o303', 'saviem') else 'rond', .15 if face in ('o303', 'saviem') else .10, .085, cercle='plastique')
    if face != 'o303':
        C.phare(.66, y, 'rond', .09, cercle='chrome')
    C.calandre(.62 if face == 'of' else .5, y - .10, y + .12, 6, 'chrome' if face != 'saviem' else 'plastique')
    C.phare(1.08, y + .20, 'rect', .05, .08, 'feu_orange', 'caisse')
    C.phare(1.04, .95, 'rect', .07, .20, 'feu_rouge', ar=True, cercle='plastique')
    C.phare(1.04, 1.24, 'rect', .07, .06, 'feu_orange', 'caisse', ar=True)
    yb = a.get('base', .42) + .08
    for ar in (False, True):
        C.parechocs(ar, yb, .24, .08, 'peinture2' if face != 'of' else 'chrome', butoirs=False)
    C.plaque_min(yb, False, hors=.12)
    C.plaque_min(1.0, True)
    C.essuie()
    C.retro(.45, .25, .22, (.16, .34), 'plastique')
    C.baguette(a['belt'] - .12, .4, L - .3, 'chrome', .012)
    C.baguette(.62, .4, L - .3, 'chrome', .012)
    # girouette, portes à soufflet côté droit, soutes
    E.p('caisse', 'chassis', 1).boite(C.fpb(.5, 1.0) + (0, .06, -.02), (1.5, .18, .06), .02)
    q.texte(E, {'o303': 'LUANDA - BENGUELA', 'ikarus': 'LUANDA', 'saviem': 'MAPUTO', 'of': 'LINHA 12'}[face], C.fpb(.5, 1.0) + (0, .06, .012), (1, 0, 0), (0, 1, 0), .10, 'feu_orange')
    for p in s['portes']:
        a_, b_ = p[0], p[1]
        for k in (.25, .5, .75):
            d = a_ + (b_ - a_) * k
            E.p('porte_' + p[2] + 'd', 'plastique' if k == .5 else 'verre', 1).boite((-float(C.flanc(d, 1.0)) - .004, (a.get('base', .42) + a['belt']) / 2 + .1, float(C.z(d))), (.012, a['belt'] - a.get('base', .42) - .2, .03 if k == .5 else (b_ - a_) * .36), .004)
    for k in range(int(L / 1.6)):
        d = av + 1.0 + k * 1.3
        if d < av + c['essieux'][-1] - 1.0:
            for sg in (1, -1):
                E.p('caisse', 'peinture', 0).boite((sg * (float(C.flanc(d, .7)) + .002), .68, float(C.z(d + .5))), (.008, .34, 1.1), .004)
    if 'galerie' in (plus or {}):
        galerie(E, C, 1.5, L - 1.2)
    return E


def avant_4x4(E, C, c, face, R):
    """Avants cotés : Land Rover (plan carrossier 109"), J40 (cotes d'usine FJ45), CJ-7, UAZ-469, Patrol, Mercedes G, Pajero (plans quatre vues)."""
    X, i = c['dim'][1] / 2, c['id']
    dc = C.r['depart']
    yw = float(C.epaule(dc))                                          # ceinture à l'auvent
    ye = {'lr': .58, 'uaz': .62}.get(face, .54)
    if face == 'lr':                                                  # ailes caisses, calandre en retrait entre elles, capot large posé dessus
        z = av.aile_dalle(E, C, c, .15, dc + .01, .40, X, 1.05, .56, .58, rc=.045, rh=.03, passage=1.22, retrait=.11, ya1=yw - .03)
        av.capot(E, C, .13, dc - .01, .66, .72, 1.075, yw + .025, r=.05, rn=.05, rf=.055, haut=.055, face=True)
        E.p('caisse', 'peinture', 2).rect((0, .82, z - .11), (.42, 0, 0), (0, .25, 0), uv=False)
        av.grille(E, .30, .70, .985, z - .11, 11, 'plastique', cadre='plastique', ep=.010)
        for sg in (1, -1):
            E.percer([rect2(sg * .36 - .030, sg * .36 + .030, .725 + .045 * k, .755 + .045 * k, .008) for k in range(6)], (0, 0, z - .11), (1, 0, 0), (0, 1, 0), prof=.015, ep=(-.03, .03), recul=.05)
        av.optique(E, .60, .87, z, .088)
        av.optique(E, .755, .90, z, .030, 'caisse', 'feu_orange', 'plastique')
        av.optique(E, .755, .80, z, .026, 'caisse', 'phare', 'plastique')
        for sg in (1, -1):                                            # sorties d'air de chauffage, marchepied d'aile
            E.percer([rect2(-.055, .055, -.045 + .022 * k, -.034 + .022 * k, .005) for k in range(5)], (sg * X, .95, float(C.z(dc - .16))), (0, 0, -sg), (0, 1, 0), prof=.012, recul=.04)      # prises d'air de ventilation
        av.parechocs(E, C.zav, ye - .02, c['dim'][1] * .985, .14, .06, 'jante')
        av.joue_moteur(E, C, .20, dc, .40, .55, 1.03)
    elif face in ('j40', 'jeep'):                                     # nez étroit, ailes rapportées
        j = face == 'j40'
        yj = 'yj' in i
        n = av.capot(E, C, .30 if j else .22, dc - .01, .53 if j else .50, X * (.84 if j else .86), yw - (.12 if j else .07), yw - .012, r=.06, rn=.10 if j else .05, rf=.05 if j else .02, haut=.045 if j else .02, joues=.60, courbe=.7)
        z = n['z']
        ya = R * 2 + (.13 if j else .17)
        E.p('caisse')
        if j:                                                         # aile galbée, tablier incliné
            aile_plate(E, .46, X, ya, C.zess[0] + R * 1.08, C.zess[0] - R * 1.50, .36, ep=.012, fin=float(C.z(C.r['depart'])) + .004)
            E.m('peinture', 1).nappe([[(X - .004, ya - .035, C.zess[0] + R * 1.02), (X - .004, ya - .035, C.zess[0] - R * 1.2)], [(X - .004, ya - .075, C.zess[0] + R * 1.02), (X - .004, ya - .075, C.zess[0] - R * 1.2)]], ref=(0, ya, C.zess[0]), sym=True)
            O = [(sg * (.355 + .118 * math.cos(t)), .87 + .118 * math.sin(t)) for sg, T in ((1, np.linspace(-math.pi / 2, math.pi / 2, 15)), (-1, np.linspace(math.pi / 2, -math.pi / 2, 15))) for t in T]
            cx = np.array(O)
            E.p('caisse', 'peinture2', 2).nappe([[(x * k, .87 + (y - .87) * k2, z + h) for x, y in O] for k, k2, h in ((1, 1, .001), (1, 1, .012), (.985, .95, .018), (.55, .40, .018), (.01, .01, .018))], ferme=(False, True), ref=(0, .87, z - .5))
            av.grillage(E, lambda x, y, h: V(x, y, z + .018 + h), .235, .79, .925, 26, 8, 'chassis')
            E.p('caisse', 'peinture2', 1).tube([(x, y, z + .022) for x, y in ((-.235, .79), (.235, .79), (.245, .80), (.245, .915), (.235, .925), (-.235, .925), (-.245, .915), (-.245, .80))], .007, 5, ferme=True)
            q.texte(E, 'LAND CRUISER', (0, .955, z + .0185), (1, 0, 0), (0, 1, 0), .036, 'plastique')
            av.optique(E, .31, .69, z - .004, .042, 'caisse', 'phare', 'chrome')
            E.percer([rect2(.03 + .066 * k, .085 + .066 * k, -.016, .016, .006) for k in range(3)], (0, .69, z), (1, 0, 0), (0, 1, 0), recul=.05)
            av.optique(E, .365, .87, z + .012, .085)
            av.optique(E, X - .16, ya + .055, C.zess[0] + R * .80, .038, 'caisse', 'feu_orange', 'chassis')
            E.p('caisse', 'chassis', 0).boite((X - .16, ya + .01, C.zess[0] + R * .76), (.05, .06, .06), .01, sym=True)
        else:
            aile_plate(E, .44, X, ya, C.zess[0] + R * 1.02, C.zess[0] - R * 1.35, .34, fin=float(C.z(C.r['depart'])) + .004)
            E.percer([rect2(-.2675 + .0817 * k, -.2225 + .0817 * k, .71, .98, .020) for k in range(7)], (0, 0, z), (1, 0, 0), (0, 1, 0), prof=.03, recul=.05)      # sept fentes
            E.cal = (0, .845, z, .13)
            if yj:
                for sg, cg in ((1, 'g'), (-1, 'd')):
                    E.p('caisse', 'chrome', 1).boite((sg * .385, .88, z + .004), (.205, .15, .014), .006)
                    E.p('ph_' + cg, 'phare', 2).boite((sg * .385, .88, z + .014), (.18, .125, .016), .007)
                    E.pivot('ph_' + cg, (sg * .385, .88, z))
            else:
                av.optique(E, .385, .885, z, .085)
            av.optique(E, .385, .735, z, .032, 'caisse', 'feu_orange', 'chassis')
        av.joue_moteur(E, C, .62, dc, .43, .52, .80)
        av.parechocs(E, C.zav, ye, c['dim'][1] * (.90 if j else .98), .13 if j else .10, .06, 'peinture2' if j else 'chassis')
    elif face == 'uaz':
        av.nez_uaz(E, C, c, dc, yw)
        av.parechocs(E, C.zav, ye, c['dim'][1] * .96, .11, .07, 'chassis', blanc=.20)
    else:                                                             # ailes affleurantes : Patrol, G, Pajero
        rc, rh, ra = {'uaz': (.12, .09, .02), 'g': (.03, .022, .012), 'patrol': (.05, .035, .012), 'pajero': (.06, .035, .015)}[face]
        dn, xi, dy = {'uaz': (.10, .46, .10), 'g': (.12, .58, .03), 'patrol': (.10, .54, .06), 'pajero': (.12, .56, .05)}[face]
        ya, yav = yw - dy, {'uaz': .66}.get(face, .60)
        z = av.aile_dalle(E, C, c, dn, dc + .01, xi, X, ya, float(C.bas(dc)), yav, rc=rc, rh=rh, passage=1.24, ya1=yw - .02, levre=ra)
        n = av.capot(E, C, dn, dc - .01, xi + .01, X * .86, ya + (.0 if face != 'uaz' else .035), yw + .012, r=.05, rn=.05 if face != 'uaz' else .09, rf=.04 if face != 'uaz' else .10, haut=.03 if face != 'uaz' else .06, joues=None)
        E.p('caisse', 'peinture', 2).rect((0, (yav + ya) / 2 - .005, z - .004), (xi + .01, 0, 0), (0, (ya - yav) / 2 + .005, 0), uv=False)
        if face == 'g':
            av.grille(E, .36, .76, .98, z, 6, 'plastique', cadre='plastique', prof=.022, ep=.018)
            av.optique(E, .49, .87, z, .090, cercle='plastique')
            for sg in (1, -1):                                        # clignotants dressés sur les ailes
                E.p('caisse', 'feu_orange', 1).boite((sg * (X - .13), ya + .022, z - .10), (.11, .045, .12), .012)
        elif face == 'patrol':
            av.grille(E, .37, .74, .96, z, 7, 'plastique', cadre='chrome', prof=.02, ep=.010)
            av.optique(E, .53, .85, z, .090)
            for sg in (1, -1):
                E.p('caisse', 'feu_orange', 1).boite((sg * (X - .10), .85, z - .012), (.10, .12, .04), .01)
        else:
            av.grille(E, .40, .80, .95, z, 5, 'plastique', cadre='plastique', prof=.02, ep=.010)
            for sg, cg in ((1, 'g'), (-1, 'd')):
                E.p('caisse', 'plastique', 1).boite((sg * .545, .875, z + .003), (.26, .17, .016), .006)
                E.p('ph_' + cg, 'phare', 2).boite((sg * .545, .875, z + .014), (.225, .14, .018), .008)
                E.pivot('ph_' + cg, (sg * .545, .875, z))
                E.p('caisse', 'feu_orange', 1).boite((sg * (X - .075), .875, z - .010), (.09, .14, .04), .01)
        av.joue_moteur(E, C, dn + .05, dc, xi - .10, .55, ya - .03)
        av.parechocs(E, C.zav, ye, c['dim'][1] * (.96 if face != 'uaz' else .92), .13 if face != 'uaz' else .12, .07, 'chassis' if face in ('uaz', 'g') else 'chrome' if face == 'patrol' else 'plastique')


def tout_terrain(c, s, face='lr', bache_=False, fini=None, plus=None, secours_=None, sculpture='terrain', **k):
    E = Engin(c['id'])
    s = dict(s, **(plus or {}))
    franc = face != 'niva'
    if franc:
        s = dict(s, depart=s['vert'][0][0] - (.06 if face != 'lr' else .10), larg=[(0, 1), (9, 1)], sans_passages=False, ailes=None, conge=.018 if face not in ('uaz', 'pajero') else .04)
    C = Caisse(E, c, s)
    dedans(C, '4x4' if face not in ('pajero', 'niva') else 'berline', tr=.60, mat='skai')
    mecanique(C)
    q.longerons(E, C.zav - .05, C.zav - C.fin + .05, .40, min(c['rayon'] + .14, C.sol - .085), .11, 2)
    R = c['rayon']
    roues(E, c, sculpture, 'trous', R * .55, enjo=face in ('pajero', 'niva'), jante=.54)
    yb = .56 if franc else .44
    if franc:
        avant_4x4(E, C, c, face, R)
        for y_, x_ in ((.90, .80), (1.02, .80)) if face == 'lr' else ():
            C.phare(x_ * C.w / .84 * .98, y_, 'rond', .036, mat='feu_rouge' if y_ < 1 else 'feu_orange', piece=None if y_ < 1 else 'caisse', ar=True, cercle='plastique')
        if face != 'lr':
            C.phare({'j40': .72, 'jeep': .72, 'uaz': .70}.get(face, .72), .84, 'rect', .04 if face != 'pajero' else .05, .08, 'feu_rouge', ar=True, cercle='chassis')
        E.p('caisse', 'plaque', 1).rect((0, ye_pl(face), C.zav + .002), (.22, 0, 0), (0, .052, 0))
    else:
        C.phare(.62, .72, 'rond', .09, cercle='chrome')
        C.calandre(.46, .64, .81, 6, 'plastique')
        C.phare(.62, .87, 'rect', .09, .028, 'feu_orange', 'caisse', cercle='plastique')
        C.phare(.72, .72, 'rect', .05, .10, 'feu_rouge', ar=True, cercle='plastique')
        C.parechocs(False, yb, .13, .06, 'acier', hors=.05, retour=.12, butoirs=False, large=1.0)
        C.plaque_min(yb, False, hors=.125, l=.44)
    if face in ('patrol', 'g', 'pajero', 'niva'):
        C.parechocs(True, yb, .13, .05, 'acier' if face == 'niva' else 'plastique', hors=.03, retour=.12, butoirs=False)
    else:
        E.p('pc_ar', 'chassis', 2).boite((0, yb, C.zav - C.fin + .045), (c['dim'][1] * .92, .11, .08), .012)
        E.pivot('pc_ar', (0, yb, C.zav - C.fin - .05))
    E.p('caisse', 'plaque', 1).rect((-.42, yb + .22, C.zav - C.fin - .012), (-.16, 0, 0), (0, .085, 0))
    C.retro(s['portes'][0][0] + .04, .16, .18, (.13, .18), 'chassis' if face != 'niva' else 'plastique')
    C.essuie()
    if secours_ == 'ar':
        secours(E, c, C.zav - C.fin - .02, float(C.epaule(3)) - .16 + .08, .12 if face != 'uaz' else -.2)
    elif secours_ == 'capot':
        a = V(0, float(C.epaule(s['depart'])) + .07, float(C.z(.80)))
        q.roue_secours(E, a, (0, 1, 0), R, R * .5)
    if face in ('lr', 'uaz', 'j40', 'g'):
        d = s['portes'][0][0]
        yy = [float(C.bas(d)) + (float(C.epaule(d)) - float(C.bas(d))) * t for t in (.30, .80)]
        av.charnieres(E, C, 'av', float(C.flanc(d, yy[1])), d, yy)
    if fini:
        fini(E, C)
    return E


def ye_pl(face):
    return {'lr': .56, 'uaz': .62}.get(face, .54)


# --- camions ---
def cabine(E, c, s, style='camion'):
    s = dict(s, cabine=True)
    if s.get('capot') and s['capot'][1] > .8:                          # l'avant est bâti par avant_capot
        s = dict(s, depart=s['vert'][0][0] - .02, larg=[(0, 1), (9, 1)], chute=[(0, .002)])
    C = Caisse(E, c, s)
    dedans(C, style, tr=.58)
    return C


def cab_avancee(L=1.7, belt=1.62, top=2.75, bas=.78, incl=.10, **k):
    """Cabine avancée (GAZ-66, KamAZ, SAMIL, Unimog…) : profil en m, d depuis le pare-chocs."""
    return dict(dict(galbe=DROIT, base=.99, gal=.92, larg=[(0, .95), (.3, 1), (9, 1)], roues=(k.pop('dr', 1.2), 0, L), haut=[(0, belt - .02), (.2, belt), (L, belt)], bas=[(0, bas), (L, bas)], chute=[(0, .002)], toit=[(incl + .06, top - .07), (incl + .4, top), (L - .2, top), (L - .02, top - .05)], nez=[(0, .03), (.4, 0), (1, .05)],
                vert=[(.06, .06 + incl), (.24, .24 + incl), (L - .42, L - .42), (L - .02, L - .02)], genres='mvm', portes=[(.18, L - .34, 'av')], hab=(.1, L), chute_toit=.07, bombe_pb=.05, bombe_lun=.01, plan_av=5, plancher=bas + .16, mat_poignee='plastique', gouttiere=True, mat_gouttiere='peinture', rond=.08, rondar=.05, haut_vitre=.88, allege=.05), **k)


def cab_capot(cap, L, belt, top, bas, nez_y, incl=.28, **k):
    """Cabine à capot (Ural, ZIL, Mercedes court, Berliet) : capot jusqu'à d = cap."""
    return dict(dict(galbe=DROIT, base=.985, gal=.90, larg=[(0, k.pop('l0', .55)), (cap * .7, k.pop('l1', .70)), (cap, .92), (cap + .06, 1), (9, 1)], roues=(k.pop('dr', 1.2), 0, L), haut=[(0, nez_y - .04), (.10, nez_y + .02), (cap * .5, nez_y + (belt - nez_y) * .55 + .02), (cap, belt), (L, belt)], bas=[(0, bas + .05), (L, bas)], chute=[(0, .08), (cap * .8, .06), (cap + .02, .002)], toit=[(cap + incl, top - .07), (cap + incl + .3, top), (L - .2, top), (L - .02, top - .05)],
                vert=[(cap + .02, cap + incl), (cap + .20, cap + .16 + incl), (L - .30, L - .30), (L - .02, L - .02)], genres='mvm', portes=[(cap + .10, L - .22, 'av')], capot=(.08, cap - .03), hab=(cap - .05, L), chute_toit=.055, bombe_pb=.03, bombe_lun=.01, plan_av=3, plancher=bas + .18, mat_poignee='chrome', gouttiere=True, mat_gouttiere='peinture', rond=.10, rondar=.05, sans_passages=True, haut_vitre=.88, allege=.05), **k)


def bloc_camion(C):
    """Moteur du camion : centre et longueur ; devant le tablier autant que le nez le permet, sinon sous un capot intérieur."""
    z, P = C.zess[0] - .05, .95
    if hasattr(C.E, 'planche_'):
        t = garnissage.tablier(C.E) + .02
        P = float(np.clip(C.zav - .22 - t, .78, .95))
        z = min(max(z, t + P / 2), C.zav - .20 - P / 2)
    return z, P


def chassis_camion(E, C, c, z1=None, y=None, res=True, roue_sec=None, terrain=True, style='camion', ailes_ar=True, jumelees=False, large=None):
    R = c['rayon']
    y = y or R + .24
    z1 = z1 if z1 is not None else C.zav - c['dim'][0] + .05
    q.longerons(E, C.zav - .12, z1, .42, y, .22, 2, 6)
    for i, z in enumerate(C.zess):
        q.essieu(E, z, c['voie'], R, pont=i > 0 or c['motrices'] == '4', camion=True)
    zm, P = bloc_camion(C)
    q.moteur(E, (0, y + .28, zm), (.55, .62, P), 6)
    if hasattr(E, 'planche_'):
        garnissage.capot_moteur(E, zm - P / 2 - .05, y + .70)
    E.p('caisse', 'chassis', 1).cyl((0, R + .05, C.zess[0] - .4), (0, R + .02, C.zess[1] + .3), .05, n=8)
    if res:
        q.reservoir(E, c['dim'][1] / 2 - .30, y - .04, C.zess[0] - 1.45, .26, .95)
        E.p('caisse', 'chassis', 1).boite((-(c['dim'][1] / 2 - .32), y - .02, C.zess[0] - 1.35), (.34, .36, .55), .02)
        q.reservoir(E, c['dim'][1] / 2 - .34, y - .02, C.zess[0] - 2.25, .13, .7, -1)
    q.echappement(E, -.55, C.zess[0] - .5, C.zess[0] - 2.6, y - .16, .05, True)
    roues(E, c, 'terrain' if terrain else 'camion', style, large or R * (.58 if terrain else .52), False, .52 if terrain else .56, jumelees, boulons=8)
    E.p('caisse', 'chassis', 0).boite((0, y, z1 - .06), (.18, .16, .12), .03)
    if ailes_ar:
        for z in C.zess[1:]:
            E.p('caisse', 'chassis', 1).nappe([[(c['voie'] / 2 + s * .22, R * 1.02 + R * 1.25 * math.sin(t), z + R * 1.25 * math.cos(t)) for s in (-1, 1)] for t in np.linspace(.35, math.pi - .35, 7)], ref=(c['voie'] / 2, R, z), sym=True)
    return y


def face_camion(C, phares, cal, mat_pc='chassis', y_pc=.62, h_pc=.22, clig=True, vert=False, n=8, ronds=.11, mat_cal='plastique', cadre=None, large=1.0, sur_pc=False, hors=.06):
    E, c = C.E, C.c
    l = c['dim'][1] / 2
    if phares:
        C.phare(phares[0], phares[1] / C.ky, 'rond', ronds, cercle='chrome' if mat_cal == 'chrome' else 'chassis')
        if clig:
            C.phare(phares[0], (phares[1] + ronds + .08) / C.ky, 'rect', .06, .03, 'feu_orange', 'caisse', cercle='chassis')
    if cal:
        if vert:                                                      # fentes verticales directement dans la tôle (GAZ-66)
            zc = float(C.av(0, (cal[1] + cal[2]) / 2, 0)[2])
            E.percer([rect2(-cal[0] + 2 * cal[0] * (k + .5) / n - .020, -cal[0] + 2 * cal[0] * (k + .5) / n + .020, cal[1], cal[2], .018) for k in range(n)], (0, 0, zc), (1, 0, 0), (0, 1, 0), prof=.03, ep=(-.2, .1), recul=.05)
            E.cal = (0, (cal[1] + cal[2]) / 2, zc, (cal[2] - cal[1]) / 2)
        else:
            C.calandre(cal[0], cal[1] / C.ky, cal[2] / C.ky, n, mat_cal, cadre=cadre)
    E.p('pc_av', mat_pc, 2).boite((0, y_pc, C.zav + hors), (2 * l * large * .96, h_pc, .10), .02)
    E.pivot('pc_av', (0, y_pc, C.zav + hors))
    E.m('acier', 0).tour((.45, y_pc, C.zav + hors + .05), (.45, y_pc, C.zav + 9), [(0, .03), (.05, .025), (.05, .0)], 8, sym=True)
    E.m('plaque', 1).rect((-.1, y_pc, C.zav + hors + .052), (.22, 0, 0), (0, .055, 0))
    C.retro(C.r['portes'][0][0] + .02, .20, .24, (.16, .30), 'chassis')
    C.essuie()
    E.p('caisse', 'chassis', 0).boite((l - .28, c['rayon'] + .12, float(C.z((C.r['portes'][0][0] + C.r['portes'][0][1]) / 2))), (.34, .04, .5), .008, sym=True)


def feux_ar(E, c, z, y, x=None):
    x = x or c['dim'][1] / 2 - .22
    for sg, cg in ((1, 'g'), (-1, 'd')):
        E.p('fe_' + cg, 'feu_rouge', 1).boite((sg * x, y, z), (.16, .10, .05), .012)
        E.pivot('fe_' + cg, (sg * x, y, z))
        E.p('caisse', 'feu_orange', 0).boite((sg * (x + .11), y, z), (.05, .10, .05), .01)
        E.m('chassis', 0).boite((sg * x, y, z + .035), (.30, .13, .02), .004)
    E.p('caisse', 'chassis', 1).boite((0, y + .07, z + .03), (2 * x + .3, .07, .05), .008)        # traverse des feux
    E.boite((-.36, y - .03, z + .012), (.40, .16, .012), .003)
    E.m('plaque', 1).rect((-.36, y - .03, z + .004), (-.18, 0, 0), (0, .065, 0))


NEZ = {  # camions à capot, d'après photos et vues d'usine : nez, demi-largeurs, hauteurs du bord (nez, auvent), arrondis (dessus, nez, plan), bombé ; calandre (x, y0, y1, barreaux, dressée, matière) ; optiques (x, y) ; ailes (bord intérieur, rayon)
    'mb1113': dict(dn=.16, xn=.56, xc=.88, yn=1.40, dy=.02, r=.16, rn=.14, rf=.13, haut=.07, bas=.84, cal=(.40, .98, 1.32, 5, False, 'chrome'), opt=(.90, .98), ail=(.60, 1.30), pc=('peinture2', .20)),
    'berliet': dict(dn=.20, xn=.46, xc=.66, yn=1.58, dy=.03, r=.10, rn=.09, rf=.07, haut=.05, bas=.90, cal=(.34, 1.00, 1.50, 13, True, 'chrome'), opt=(.68, 1.10), ail=(.52, 1.34), pc=('chassis', .20)),
    'zil': dict(dn=.16, xn=.60, xc=.80, yn=1.40, dy=.03, r=.13, rn=.12, rf=.10, haut=.07, bas=.86, cal=(.50, 1.16, 1.34, 4, False, 'peinture2'), opt=(.76, 1.02), ail=(.62, 1.30), pc=('peinture2', .18)),
    'ural': dict(dn=.24, xn=.56, xc=.98, yn=1.62, dy=.03, r=.09, rn=.08, rf=.05, haut=.10, bas=1.08, cal=(.46, 1.12, 1.56, 10, True, 'peinture'), opt=None, ail=(.56, 1.30), pc=('chassis', .24)),
}
NEZ.update(pompiers=NEZ['mb1113'], citerne=NEZ['mb1113'], benne=NEZ['berliet'], depannage=dict(NEZ['berliet'], pc=('chassis', .26)), grad=NEZ['ural'])


def avant_capot(E, C, c, genre, y_pc):
    """Capot, joues, calandre, ailes rapportées, marchepieds et pare-chocs d'un camion à capot : chaque tôle est à part."""
    p, R, X = NEZ[genre], c['rayon'], c['dim'][1] / 2
    dc = C.r['depart']
    if genre == 'zil' or p is NEZ['mb1113']:
        z_ = genre == 'zil'
        Ra = av.nez_large(E, C, c, dc, 'zil' if z_ else '1113')
        aile(E.p('caisse'), X - .005, C.zess[0], Ra, R, .15, a0=-.02, a1=math.pi + .15, bombe=.05)
        for sg in (1, -1):
            zz = float(C.z((C.r['portes'][0][0] + C.r['portes'][0][1]) / 2))
            E.p('caisse', 'chassis', 1).boite((sg * (X - .17), R + .12, zz), (.30, .035, .62), .008)
            E.boite((sg * (X - .32), R + .30, zz), (.02, .36, .60), .006)
        av.parechocs(E, C.zav, y_pc, c['dim'][1] * .99, .17, .12, 'chassis' if z_ else 'peinture', bouts=.16)
        E.p('caisse', 'chassis', 1).boite((.42, y_pc, C.zav - .16), (.07, .14, .24), .008, sym=True)
        E.p('pc_av', 'plaque', 1).rect((-.42, y_pc, C.zav + .016), (.24, 0, 0), (0, .055, 0))
        C.retro(C.r['portes'][0][0] + .02, .20, .24, (.16, .28), 'chassis')
        C.essuie()
        return
    n = av.capot(E, C, p['dn'], dc - .01, p['xn'], p['xc'], p['yn'], float(C.epaule(dc)) - p['dy'], r=p['r'], rn=p['rn'], rf=p['rf'], haut=p['haut'], joues=p['bas'], courbe=.85)
    z = n['z']
    gx, g0, g1, nb, dresse, gm = p['cal']
    av.grille(E, gx, g0, g1, z, nb, gm, 'chassis', vertical=dresse, cadre=gm if gm != 'peinture' else None, prof=.026, ep=.022 if not dresse else .014)
    xi, kr = p['ail']
    r = R * kr
    large = X - .02 - xi
    zf = C.zess[0]
    ural = genre in ('ural', 'grad')
    if ural:                                                          # ailes plates en tôle, phares en caisson grillagé sous leur bord avant
        yl = 1.45
        aile_plate(E.p('caisse'), xi - .02, X, yl, zf + R * 1.10, zf - R * 1.10, .55, ep=.014, fin=float(C.z(C.r['depart'])) + .004)
        for sg, cg in ((1, 'g'), (-1, 'd')):
            zl, o = zf + R * 1.10 + .10, sg * .84
            E.p('caisse', 'peinture', 1).boite((o, yl - .20, zl - .07), (.42, .27, .20), .02)
            E.p('caisse', 'chassis', 0).boite((o, yl + .035, zl - .10), (.20, .06, .10), .01)
            for x_ in (-.06, 0, .06):
                E.m('acier', 0).cyl((o + x_, yl - .335, zl + .085), (o + x_, yl - .075, zl + .085), .005, n=5)
            E.m('feu_orange', 1).boite((sg * (.84 + .15), yl - .12, zl + .036), (.06, .06, .02), .008)
        av.optique(E, .84, yl - .205, zl + .026, .088, cercle='chassis')
    else:
        aile(E.p('caisse'), X - .02, zf, r, R, large, a0=-.12, a1=math.pi + .18, bombe=.045)
    for sg in (1, -1) if not ural else ():                                                # raccord aile-joue, tablier entre calandre et aile
        E.p('caisse', 'peinture', 1).nappe([[(sg * (p['xn'] - .03), p['bas'] - .02, zf + r * .9), (sg * (p['xn'] - .03), R + r * .72, zf + r * .62)], [(sg * (xi + .06), p['bas'] - .02, zf + r * .9), (sg * (xi + .06), R + r * .72, zf + r * .62)]], ref=(0, 1, zf - 3))
    for sg in (1, -1):
        zz = float(C.z((C.r['portes'][0][0] + C.r['portes'][0][1]) / 2))
        E.p('caisse', 'chassis', 1).boite((sg * (X - .17), R + .12, zz), (.30, .035, .62), .008)
        E.boite((sg * (X - .32), R + .30, zz), (.02, .36, .60), .006)
    if p['opt']:
        ox, oy = p['opt']
        zo = zf + math.sqrt(max(.01, (r + .02) ** 2 - (oy - R) ** 2)) + .015
        for sg in (1, -1):                                            # nacelle dans l'aile
            E.p('caisse', 'peinture', 2).tour((sg * ox, oy, zo - .22), (sg * ox, oy, 99), [(0, .02), (.05, .085), (.13, .118), (.20, .128), (.215, .122)], 26)
            E.p('caisse', 'feu_orange', 1).boite((sg * (X - .14), R + r + .045, zf + r * .42), (.10, .05, .08), .014)
        av.optique(E, ox, oy, zo - .006, .100)
    m, h = p['pc']
    av.parechocs(E, C.zav, y_pc, c['dim'][1] * .97, h, .10, m, bouts=.10)
    E.p('caisse', 'chassis', 1).boite((.42, y_pc, C.zav - .16), (.07, .16, .24), .008, sym=True)
    E.p('pc_av', 'plaque', 1).rect((0, y_pc, C.zav + .016), (.24, 0, 0), (0, .055, 0))
    if genre in ('ural', 'grad'):                                     # ferrures de levage du capot, crochets
        E.p('caisse', 'acier', 0).boite((.30, y_pc + h / 2 + .02, C.zav - .05), (.10, .05, .08), .01, sym=True)
    C.retro(C.r['portes'][0][0] + .02, .20, .24, (.16, .30), 'chassis')
    C.essuie()


def ailes_camion(E, C, c, x0, r=None, dy=.0, plate=False, a0=-.05, a1=math.pi + .1):
    R = c['rayon']
    r = r or R * 1.28
    x = c['dim'][1] / 2 - .02
    if plate:
        aile_plate(E.p('caisse'), x0, x, R + r, C.zess[0] + r, C.zess[0] - r * 1.05, r * .9)
    else:
        aile(E.p('caisse'), x, C.zess[0], r, R + dy, x - x0, a0=a0, a1=a1, bombe=.03)


def camion(c, genre):
    E = Engin(c['id'])
    L, l, h = c['dim']
    R = c['rayon']
    i = c['id']
    zar = lambda C: C.zav - L
    if genre == 'gaz66':
        C = cabine(E, c, cab_avancee(1.62, 1.72, 2.40, 1.02, .10, dr=c['avant'], passage=1.12))
        y = chassis_camion(E, C, c)
        face_camion(C, (.80, 1.12), (.50, 1.12, 1.48), y_pc=.86, cadre=False, vert=True, n=13)
        z0 = float(C.z(1.80))
        ridelles(E, z0, zar(C) + .02, l / 2 - .06, 1.20, .62, 'peinture', 4, 'bois', 4)
        bache(E, z0 - .02, zar(C) + .05, l / 2 - .07, 1.80, h + .30 if h < 2.6 else h)
        secours(E, c, z0 + .22, 1.55, -.55)
        feux_ar(E, c, zar(C) - .02, 1.05)
    elif genre in ('ural', 'grad'):
        C = cabine(E, c, cab_capot(1.62, 3.0, 1.88, 2.62, 1.02, 1.66, .24, dr=c['avant'], l0=.56, l1=.62, hayon=None, gal=.80, pare_brise=[(0, .5), (.5, 1)]))
        y = chassis_camion(E, C, c, y=1.02)
        avant_capot(E, C, c, genre, .98)
        zc = float(C.z(3.0))
        if genre == 'ural':
            secours(E, c, zc - .12, 1.62, -.45)
            z0 = zc - .52
            ridelles(E, z0, zar(C) + .02, l / 2 - .06, 1.44, .70, 'peinture', 5, 'bois', 4)
            bache(E, z0 - .02, zar(C) + .05, l / 2 - .07, 2.12, max(h, 2.87) + .28)
        else:
            secours(E, c, zc - .12, 1.70, -.75)
            E.p('caisse', 'peinture', 1).boite((0, 1.42, (zc - .5 + zar(C)) / 2 - .1), (l - .2, .10, zc - zar(C) - .9), .01)
            E.boite((0, 1.62, zc - .55), (l - .3, .45, .42), .02)
            zt = C.zess[1] - .75
            E.p('tourelle', 'peinture', 2).cyl((0, 1.45, zt), (0, 1.62, zt), .62, n=20)
            E.boite((0, 1.78, zt + .1), (1.3, .34, .9), .03)
            E.boite((.78, 1.95, zt + .35), (.18, .8, 1.1), .02, sym=True)
            E.pivot('tourelle', (0, 1.55, zt), (0, 1, 0))
            pv = V(0, 2.02, zt - .3)
            for a in range(10):
                for b in range(4):
                    p = pv + (-.585 + .13 * a, .13 * b - .02, -.75)
                    E.p('canon', 'peinture', 2 if a in (0, 9) or b in (0, 3) else 1).tour(p, p + (0, 0, 1), [(0, .058), (3.0, .058), (3.0, .052)], 9)
                    E.m('chassis', 0).tour(p + (0, 0, 2.995), p + (0, 0, 0), [(0, .052), (.3, .05), (.3, 0)], 8)
            for z in (-.55, .6, 1.8):
                E.p('canon', 'peinture', 1).boite(pv + (0, .17, z), (1.42, .60, .05), .008)
            E.pivot('canon', pv, (1, 0, 0))
        feux_ar(E, c, zar(C) - .02, 1.18)
    elif genre == 'samil':
        C = cabine(E, c, cab_avancee(1.95 if L > 6 else 1.85, 1.78, 2.80 if L > 6 else 2.68, 1.00, .22, dr=c['avant'], passage=1.12, nez=[(0, .05), (.3, 0), (.6, .02), (1, .16)], pare_brise=[(0, .5), (.5, 1)]))
        y = chassis_camion(E, C, c)
        face_camion(C, (.82, 1.22), (.55, 1.08, 1.46), y_pc=.86, n=7, cadre=False)
        z0 = float(C.z(C.r['roues'][2] + .16))
        ridelles(E, z0, zar(C) + .02, l / 2 - .05, 1.34, .66, 'peinture', 5, 'chassis', 3)
        bache(E, z0 - .02, zar(C) + .05, l / 2 - .06, 2.02, h + .22)
        feux_ar(E, c, zar(C) - .02, 1.08)
    elif genre == 'unimog':
        C = cabine(E, c, cab_avancee(2.05, 1.72, 2.62, 1.00, .30, dr=c['avant'], haut=[(0, 1.30), (.12, 1.38), (.5, 1.58), (.62, 1.72), (2.05, 1.74)], vert=[(.60, .86), (.78, 1.0), (1.72, 1.72), (2.03, 2.03)], portes=[(.70, 1.80, 'av')], capot=(.10, .56), hab=(.55, 2.05), toit=[(.90, 2.54), (1.2, 2.62), (1.9, 2.62), (2.03, 2.56)], chute=[(0, .05), (.55, .03), (.6, .002)], passage=1.15, nez=[(0, .04), (1, 0)]))
        y = chassis_camion(E, C, c)
        face_camion(C, (.70, 1.16), (.45, 1.04, 1.30), y_pc=.84, n=6, mat_cal='chassis')
        z0 = float(C.z(2.2))
        ridelles(E, z0, zar(C) + .02, l / 2 - .05, 1.32, .60, 'peinture', 4, 'bois', 3)
        bache(E, z0 - .02, zar(C) + .05, l / 2 - .06, 1.92, h + .12)
        feux_ar(E, c, zar(C) - .02, 1.06)
    elif genre in ('mb1113', 'pompiers', 'citerne', 'berliet', 'zil', 'depannage', 'benne'):
        cap, ba = {'mb1113': (.95, 1.70), 'pompiers': (.95, 1.70), 'citerne': (.95, 1.70), 'berliet': (1.55, 1.74), 'zil': (1.40, 1.66), 'depannage': (1.55, 1.74), 'benne': (1.55, 1.74)}[genre]
        top = {'mb1113': 2.50, 'pompiers': 2.52, 'citerne': 2.52, 'berliet': 2.66, 'zil': 2.38, 'depannage': 2.62, 'benne': 2.62}[genre]
        Lc = cap + (1.42 if genre != 'pompiers' else 2.25)
        s = cab_capot(cap, Lc, ba, top, .84, ba - (.20 if cap < 1 else .15), .30, dr=c['avant'], l0=.62 if cap < 1 else .50, l1=.80 if cap < 1 else .62)
        if genre == 'pompiers':
            s['vert'] = [(cap + .02, cap + .30), (cap + .20, cap + .46), (cap + 1.05, cap + 1.05), (cap + 1.17, cap + 1.17), (Lc - .22, Lc - .22), (Lc - .02, Lc - .02)]
            s['genres'] = 'mvmvm'
            s['portes'] = [(cap + .10, cap + 1.10, 'av'), (cap + 1.12, Lc - .14, 'ar')]
        C = cabine(E, c, s)
        y = chassis_camion(E, C, c, terrain=genre == 'depannage', jumelees=genre not in ('depannage',), style='camion')
        avant_capot(E, C, c, genre, .66)
        z0 = float(C.z(Lc + .10))
        z1 = zar(C) + .03
        yp = R * 2 + .20
        if genre in ('mb1113', 'berliet', 'zil'):
            ridelles(E, z0, z1, l / 2 - .03, yp, .72 if genre != 'zil' else .60, 'bois' if genre != 'zil' else 'peinture', 5, 'bois', 4)
            if genre == 'berliet':
                bache(E, z0 - .02, z1 + .03, l / 2 - .05, yp + .72, 2.95)
            elif genre == 'mb1113':                                    # chargement : sacs
                g = np.random.default_rng(3)
                for a in range(7):
                    for b in range(3):
                        for d in range(2):
                            E.p('caisse', 'garniture', 1).boite((-.72 + .72 * b + .03 * g.normal(), yp + .14 + .23 * d, z0 - .5 - (z0 - z1 - .9) * a / 6), (.66, .22, .50), .09, tourne=q.ry(.1 * g.normal()))
        elif genre == 'citerne':
            citerne(E, z0 - .05, z1 + .15, l / 2 - .12, yp + .62, .66)
            flancs_plats(E, 'INFLAMÁVEL', l / 2 - .115, yp + .62, (z0 + z1) / 2, .26, 'feu_rouge')
        elif genre == 'pompiers':
            caisson(E, z0, z1, l / 2 - .02, R * 2 - .02, 2.36, 'peinture', True, .06, False, nv=4)
            for k in range(4):                                         # rideaux
                z = z0 - (z0 - z1) * (k + .5) / 4
                E.m('acier', 1).boite((l / 2 - .01, 1.70, z), (.02, .80, (z0 - z1) / 4 * .82), .004, sym=True)
            for k in range(2):
                for sg in (1, -1):
                    E.m('acier', 1).cyl((sg * (.18 + .3 * k), 2.52, z0 + .8), (sg * (.18 + .3 * k), 2.52, z1 - .1), .025, n=6)
            for k in range(12):
                E.m('acier', 0).cyl((-.48, 2.52, z0 + .6 - .33 * k), (.48, 2.52, z0 + .6 - .33 * k), .012, n=5)
            gyro(E, (.0, top + .03, float(C.z(cap + .75))), 'feu_rouge', 1.3)
            flancs_plats(E, 'BOMBEIROS', l / 2 + .012, 1.16, (z0 + z1) / 2, .17, 'marquage')
        elif genre == 'depannage':
            E.p('caisse', 'peinture', 2).boite((0, yp - .02, (z0 + z1) / 2), (l - .1, .08, z0 - z1), .01)
            E.boite((l / 2 - .28, yp + .28, (z0 + z1) / 2 + .2), (.42, .52, (z0 - z1) * .8), .02, sym=True)
            zt = (z0 + z1) / 2
            E.m('peinture2', 2).boite((0, yp + .55, zt), (.5, 1.1, .6), .04)
            for sg in (1, -1):
                E.tube([(sg * .16, yp + 1.0, zt + .1), (sg * .10, yp + 1.55, z1 - .5)], .06, 6)
            for k in range(6):
                f = (k + .5) / 6
                E.m('peinture2', 0).cyl((-.15, yp + 1.0 + .55 * f, zt + .1 + (z1 - .6 - zt) * f), (.15, yp + 1.0 + .55 * f, zt + .1 + (z1 - .6 - zt) * f), .02, n=5)
            E.m('acier', 1).cyl((0, yp + 1.52, z1 - .5), (0, yp + .5, z1 - .5), .012, n=5)
            E.boite((0, yp + .42, z1 - .5), (.08, .16, .05), .02)
            E.m('acier', 1).cyl((-.25, yp + .30, zt + .55), (.25, yp + .30, zt + .55), .16, n=14)
            gyro(E, (0, top + .03, float(C.z(cap + .75))), 'feu_orange')
        else:
            zb0, zb1 = z0 - .02, z1
            H = 1.05
            G = [(l / 2 - .10, yp + .10), (l / 2 - .02, yp + .10 + H)]
            for sg in (1, -1):
                E.p('caisse', 'peinture2', 2).nappe([[(sg * a, b, z) for a, b in G] for z in (zb0, zb1)], ref=(0, yp + .6, 0))
                E.m('chassis', 1).nappe([[(sg * (a - .03), b, z) for a, b in G] for z in (zb0, zb1)], ref=(sg * 9, yp, 0))
                for k in range(6):
                    E.m('peinture2', 1).boite((sg * (l / 2 - .02), yp + .10 + H / 2, zb0 - (zb0 - zb1) * (k + .5) / 6), (.07, H, .07), .01, tourne=q.rz(-sg * .075))
            E.m('peinture2', 2).boite((0, yp + .08, (zb0 + zb1) / 2), (l - .2, .06, zb0 - zb1), .01)
            E.boite((0, yp + .10 + H / 2 + .1, zb0), (l - .1, H + .2, .06), .01)
            E.boite((0, yp + H + .22, zb0 + .42), (l - .3, .05, .85), .01)
            E.p('coffre', 'peinture2', 2).boite((0, yp + .10 + H / 2, zb1 - .02), (l - .16, H, .05), .01)
            E.pivot('coffre', (0, yp + .1 + H, zb1), (1, 0, 0))
        feux_ar(E, c, z1 - .06, yp - .22)
    elif genre == 'kamaz':
        C = cabine(E, c, cab_avancee(1.72, 1.66, 2.62, .72, .14, dr=c['avant'], passage=1.12, nez=[(0, .04), (.3, 0), (.6, .02), (1, .10)]))
        y = chassis_camion(E, C, c, terrain=False, jumelees=True)
        face_camion(C, None, (.62, 1.28, 1.46), 'peinture', .62, .30, mat_cal='chassis', n=3)
        for sg, cg in ((1, 'g'), (-1, 'd')):
            p = V(sg * .92, .64, C.zav + .115)
            E.p('ph_' + cg, 'phare', 2).tour(p, p + (0, 0, 1), [(-.01, .095), (.015, .06), (.02, 0)], 14)
            E.pivot('ph_' + cg, p)
        z0 = float(C.z(1.95))
        ridelles(E, z0, zar(C) + .02, l / 2 - .04, 1.30, .55, 'peinture', 5, 'bois', 2)
        feux_ar(E, c, zar(C) - .02, 1.05)
    return E


def flancs_plats(E, mot, x, y, z, h, mat='marquage', piece='caisse'):
    for sg in (1, -1):
        q.texte(E, mot, (sg * (x + .006), y, z), (0, 0, -sg), (0, 1, 0), h, mat, piece=piece)


def technical(c):
    """Hilux LN40 à mitrailleuse : cabine, benne, affût sur colonne, blindage de fortune."""
    s = dict(P504PU, roues=(.75, 3.73, 4.96), nez=[(0, .05), (.3, 0), (1, .02)], haut=[(0, .96), (.1, .99), (.5, 1.03), (1.25, 1.07), (2.48, 1.08), (4.96, 1.08)], bas=[(0, .52), (1.1, .42), (2.5, .42), (2.62, .50), (4.96, .54)], toit=[(1.74, 1.60), (1.95, 1.66), (2.3, 1.68), (2.44, 1.65)], vert=[(1.30, 1.70), (1.48, 1.80), (2.20, 2.24), (2.42, 2.42)], portes=[(1.38, 2.32, 'av')], capot=(.12, 1.22), hab=(1.2, 2.45), benne=(2.52, 4.96, .62),
             coupes=[2.45, 2.52], ky=1.0, passage=1.2, larg=[(0, .92), (.4, .98), (.9, 1), (5, 1)], galbe=[(0, .96), (.2, .99), (.6, 1), (1, .985)], chute=[(0, .03), (1.3, .02), (2.5, .002)])
    E = Engin(c['id'])
    C = Caisse(E, c, s)
    dedans(C, 'berline', tr=.6)
    mecanique(C)
    roues(E, c, 'terrain', 'trous', .21, False, .54)
    C.phare(.62, .80, 'rond', .09, cercle='chrome')
    C.calandre(.46, .72, .89, 4, 'chrome')
    C.phare(.66, .64, 'rect', .08, .03, 'feu_orange', 'caisse')
    C.phare(.74, .82, 'rect', .045, .09, 'feu_rouge', ar=True, cercle='plastique')
    C.parechocs(False, .52, .13, .06, 'acier', butoirs=False)
    C.plaque_min(.52, False, hors=.10)
    C.retro(1.48, .12, .14, (.15, .12), 'plastique')
    C.essuie()
    z = -.95
    E.p('caisse', 'chassis', 1).cyl((0, .62, z), (0, 1.38, z), .05, n=10)
    for a in range(4):
        E.tube([(0, 1.05, z), (.5 * math.cos(a * math.pi / 2 + .78), .64, z + .5 * math.sin(a * math.pi / 2 + .78))], .025, 5)
    E.p('tourelle', 'chassis', 1).boite((0, 1.46, z), (.16, .14, .22), .02)
    E.boite((0, 1.58, z + .35), (.70, .46, .012), .003)
    E.pivot('tourelle', (0, 1.4, z), (0, 1, 0))
    q.mitrailleuse(E, (0, 1.62, z + .22), 1.25, .024)
    E.pivot('canon', (0, 1.58, z), (1, 0, 0))
    for sg in (1, -1):
        for k in range(3):
            E.p('caisse', 'bache', 1).boite((sg * .62, .74 + .15 * k, z + .75 - .08 * k), (.30, .15, .5), .06)
    return E


# --- blindés ---
def viseur(E, p, r=.1, piece='tourelle'):
    p = V(*p)
    E.p(piece, 'chassis', 1).tour(p, p + (0, 0, 1), [(-.16, .04), (-.14, r * .95), (0, r), (.012, r * .95)], 14)
    E.m('phare', 1).tour(p, p + (0, 0, 1), [(0, r * .94), (.02, r * .5), (.022, 0)], 12)


def tourelle_fonte(E, z, y, rx_, rz_, h, avant=0.0, toit=.55, piece='tourelle', mat='peinture', p=2.6):
    """Tourelle coulée en dôme (T-55, T-62) : sections elliptiques aplaties."""
    G = []
    for t in np.linspace(0, math.pi / 2, 7):
        k = math.cos(t) ** (2 / p)
        yy = math.sin(t) ** (2 / 2.0)
        k = max(k, 0.0)
        G.append([(rx_ * k * math.sin(a), y + h * yy, z + avant * (1 - yy) + (rz_ if math.cos(a) > 0 else rz_ * .92) * k * math.cos(a)) for a in np.linspace(0, 2 * math.pi, 24, endpoint=False)])
    E.p(piece, mat, 2).nappe(G, ferme=(False, True), ref=(0, y, z))
    E.m('chassis', 1).tour((0, y - .05, z), (0, y + 1, z), [(0, min(rx_, rz_) * .9), (.06, min(rx_, rz_) * .9)], 24)
    E.pivot(piece, (0, y, z), (0, 1, 0))


def char(c, t):
    E = Engin(c['id'])
    L, l, h = c['dim']
    R, voie = c['rayon'], c['voie']
    ess = c['essieux']
    m = sum(ess) / len(ess)
    zs, zav, moy = [m - e for e in ess], m + c['avant'], 0.0
    zar = zav - L
    x, w = voie / 2, l - voie
    larg = min(w, .58)
    k = dict(style='etoile', double=True, pas=.137)
    if t in ('t55', 't62'):
        q.train(E, x, .56, R, zs, zav - .42, .62, .26, zar + .48, .66, .29, **k)
        xc = x - .32
        E.p('caisse', 'peinture', 2).coque([(zav - .05, [(xc - .1, .85), (xc - .1, .95), (.4, .97)]), (zav - .55, [(xc, .45), (xc, 1.02), (.4, 1.22)]), (zav - 1.05, [(xc, .42), (xc + .1, 1.02), (xc, 1.42)]), (zar + 1.5, [(xc, .42), (xc + .1, 1.02), (xc, 1.42)]), (zar + .25, [(xc, .5), (xc + .05, 1.02), (xc - .05, 1.30)]), (zar + .1, [(xc, .8), (xc, 1.02), (xc - .08, 1.2)])])
        garde_boue(E, x - .30, l / 2, 1.06, zav - .1, zar + .05, .03, coffres=True)
        zt = moy + (.35 if t == 't55' else .10)
        tourelle_fonte(E, zt, 1.42, 1.12 if t == 't55' else 1.16, 1.20, .80 if t == 't55' else .78, .06)
        for sg, r in ((.48, .30), (-.48, .28)):
            E.p('tourelle', 'peinture', 1).cyl((sg, 1.98, zt - .15), (sg, 2.20, zt - .15), r + .05, r + .02, 16)
            q.ecoutille(E, (sg, 2.19, zt - .15), r, piece='tourelle')
            for a in range(4):
                q.periscope(E, (sg + r * .9 * math.sin(a * .7 - 1.05), 2.17, zt - .15 + r * .9 * math.cos(a * .7 - 1.05)), 'tourelle')
        viseur(E, (-.62, 2.06, zt + .72), .13)
        viseur(E, (.42, 2.30, zt + .18), .08)
        lc = 5.35 if t == 't55' else 5.3
        q.canon(E, (0, 1.76, zt + 1.02), lc, .105, .078, evac=(.86, .42, .115) if t == 't55' else (.60, .50, .12), masque=(.52, .42, .34, .06))
        E.pivot('canon', (0, 1.76, zt + .9), (1, 0, 0))
        for sg in (1, -1):
            for a in range(5):                                         # mains courantes, caisse à munitions, cordage
                pass
            E.p('tourelle', 'acier', 0).tube([(sg * 1.02, 1.72, zt + .45), (sg * 1.12, 1.76, zt + .4), (sg * 1.18, 1.76, zt - .2), (sg * 1.06, 1.72, zt - .28)], .014, 5)
        E.p('tourelle', 'chassis', 1).cyl((.0, 1.95, zt - 1.0), (.0, 2.75, zt - 1.06), .035, n=8)
        for sg in (1, -1):
            q.reservoir(E, sg * .55 if False else .5, 1.25, zar - .02, .28, .72) if False else E.p('caisse', 'peinture', 1).tour((sg * .30 + .33, 1.12, zar - .06), (sg * .30 - 9, 1.12, zar - .06), [(0, 0), (0, .26), (.60, .26), (.60, 0)], 16)
        viseur(E, (.86, 1.24, zav - .55), .10, 'caisse')
        E.percer([rect2(-.72 + .74 * b_, -.02 + .74 * b_, -.024 - .085 * a, .024 - .085 * a, .006) for a in range(8) for b_ in (0, 1)], (0, 1.40, zar + .52), (1, 0, 0), (0, 0, -1), prof=.03, ep=(-.12, .15), recul=.08)      # grilles du compartiment moteur
        q.ecoutille(E, (.55, 1.40, zav - 1.35), .26)
        E.p('caisse', 'acier', 1).tube([(-.6, 1.0, zav - .22), (.2, 1.02, zav - .18), (.7, 1.0, zav - .22)], .03, 6)
        flanc_num(E, '213' if t == 't55' else '407', 1.16, 1.72, zt - .45, .22, 'tourelle')
    elif t == 'olifant':
        q.train(E, x, .58, R, zs, zav - .50, .78, .33, zar + .62, .78, .33, retour=None, **k)
        xc = x - .34
        E.p('caisse', 'peinture', 2).coque([(zav - .1, [(xc, .80), (xc, .95), (.5, 1.0)]), (zav - 1.0, [(xc, .50), (xc, 1.16), (.5, 1.52)]), (zav - 1.6, [(xc, .48), (xc + .1, 1.16), (xc + .05, 1.58)]), (zar + 1.9, [(xc, .48), (xc + .1, 1.16), (xc + .05, 1.58)]), (zar + .3, [(xc, .6), (xc, 1.16), (xc - .02, 1.46)]), (zar + .1, [(xc, .9), (xc, 1.1), (xc - .05, 1.3)])])
        garde_boue(E, x - .30, l / 2, 1.20, zav - .15, zar + .05, .03, coffres=True)
        E.p('caisse', 'peinture', 2)
        for i in range(5):                                             # jupes de caisse
            z = zav - .9 - i * 1.18
            E.boite((l / 2 - .01, .98, z), (.02, .52, 1.14), .006, sym=True)
        zt = moy + .15
        S = [(zt + 1.45, [(.45, 1.62), (.55, 1.85), (.42, 2.18)]), (zt + .9, [(.95, 1.62), (1.12, 1.9), (.85, 2.32)]), (zt - .4, [(1.12, 1.62), (1.28, 1.9), (1.0, 2.42)]), (zt - 1.35, [(.85, 1.66), (.95, 1.9), (.78, 2.36)])]
        E.p('tourelle', 'peinture', 2).coque(S)
        q.couronne(E, 1.62, zt, 1.0)
        E.pivot('tourelle', (0, 1.6, zt), (0, 1, 0))
        E.m('peinture', 1).boite((0, 2.0, zt - 1.62), (1.5, .52, .55), .03)
        E.boite((1.22, 1.95, zt - .5), (.18, .42, 1.1), .02, sym=True)
        q.ecoutille(E, (-.42, 2.42, zt - .45), .30, piece='tourelle')
        E.p('tourelle', 'peinture', 1).cyl((-.42, 2.38, zt - .45), (-.42, 2.62, zt - .45), .42, .36, 16)
        q.canon(E, (0, 1.95, zt + 1.40), 5.1, .12, .072, evac=(.58, .45, .12), masque=(.95, .52, .30, .02))
        E.pivot('canon', (0, 1.95, zt + 1.2), (1, 0, 0))
        q.mitrailleuse(E, (-.42, 2.78, zt - .30), .62, .012, 'tourelle')
        for a in range(4):
            for sg in (1, -1):
                E.p('tourelle', 'chassis', 0).cyl((sg * (.75 + .09 * a), 1.98, zt + 1.05 - .07 * a), (sg * (.82 + .09 * a), 2.10, zt + 1.30 - .07 * a), .04, n=8)
        flanc_num(E, '32A', 1.22, 2.02, zt + .3, .2, 'tourelle')
    elif t == 'bmp1':
        q.train(E, x, .30, R, zs, zav - 1.05, .72, .24, zar + .52, .72, .24, avant_moteur=True, style='nervures', double=False)
        xc = x - .18
        E.p('caisse', 'peinture', 2).coque([(zav, [(xc - .1, 1.22), (xc - .1, 1.28), (xc - .15, 1.33)]), (zav - .75, [(xc, .75), (l / 2 - .05, 1.30), (xc + .05, 1.45)]), (zav - 1.6, [(xc, .37), (l / 2 - .03, 1.32), (xc + .05, 1.62)]), (zav - 2.2, [(xc, .37), (l / 2 - .03, 1.32), (xc, 1.70)]), (zar + .15, [(xc, .45), (l / 2 - .05, 1.32), (xc, 1.68)]), (zar, [(xc, .75), (l / 2 - .08, 1.30), (xc - .02, 1.60)])])
        garde_boue(E, x - .16, l / 2, 1.26, zav - .55, zar + .05, .03)
        for a in range(4):                                             # nervures de la plage avant
            E.p('caisse', 'peinture', 0).boite((0, 1.40 + .062 * a, zav - .55 - .27 * a), (1.6, .03, .05), .004)
        zt = moy - .05
        E.p('tourelle', 'peinture', 2).tour((0, 1.70, zt), (0, 9, zt), [(0, .82), (.10, .80), (.36, .56), (.38, 0)], 22)
        E.pivot('tourelle', (0, 1.7, zt), (0, 1, 0))
        q.ecoutille(E, (.25, 2.06, zt - .12), .26, piece='tourelle')
        viseur(E, (-.38, 2.10, zt + .25), .10)
        q.canon(E, (0, 1.90, zt + .62), 1.75, .062, .05, manchon=(.55, .3, .062), masque=(.34, .24, .26, .0))
        E.pivot('canon', (0, 1.90, zt + .5), (1, 0, 0))
        E.p('canon', 'peinture', 1).cyl((0, 2.05, zt + .25), (0, 2.08, zt + 1.05), .06, n=10)       # missile Maliutka
        for sg in (1, -1):
            E.p('caisse', 'peinture', 1).boite((sg * .48, 1.12, zar - .02), (.84, .82, .06), .015)     # portes arrière-réservoirs
            for b in range(4):
                E.m('chassis', 0).tour((sg * (xc + .12), 1.50, zav - 3.3 - .62 * b), (sg * 9, 1.50, zav - 3.3 - .62 * b), [(0, .09), (.03, .06), (.035, 0)], 10)
            for b in range(2):
                q.ecoutille(E, (sg * .42, 1.70, zar + .7 + .85 * b), .30)
        q.ecoutille(E, (.45, 1.70, zav - 2.35), .24)
        viseur(E, (.75, 1.50, zav - 1.0), .08, 'caisse')
        flanc_num(E, '132', .78, 1.88, zt - .05, .16, 'tourelle')
    elif t == 'shilka':
        q.train(E, x, .36, R, zs, zav - .52, .58, .24, zar + .5, .62, .26, style='nervures', double=False)
        xc = x - .22
        E.p('caisse', 'peinture', 2).coque([(zav - .02, [(xc, .72), (xc, .85), (xc - .1, .95)]), (zav - .8, [(xc, .42), (l / 2 - .1, 1.0), (xc + .1, 1.30)]), (zav - 1.3, [(xc, .40), (l / 2 - .06, 1.0), (xc + .2, 1.42)]), (zar + .2, [(xc, .42), (l / 2 - .06, 1.0), (xc + .2, 1.36)]), (zar, [(xc, .7), (l / 2 - .1, 1.0), (xc + .15, 1.25)])])
        garde_boue(E, x - .2, l / 2, .98, zav - .3, zar + .05, .03)
        zt = moy - .15
        E.p('tourelle', 'peinture', 2).coque([(zt + 1.25, [(1.05, 1.44), (1.15, 1.62), (.95, 2.02)]), (zt + .9, [(1.25, 1.44), (1.38, 1.65), (1.15, 2.20)]), (zt - .9, [(1.25, 1.44), (1.38, 1.65), (1.15, 2.26)]), (zt - 1.45, [(1.0, 1.44), (1.15, 1.65), (.95, 2.18)])])
        q.couronne(E, 1.44, zt, 1.0)
        E.pivot('tourelle', (0, 1.44, zt), (0, 1, 0))
        E.m('acier', 1).tour((0, 2.62, zt - 1.05), (0, 2.62, zt + 9), [(0, .0), (.02, .3), (.12, .5), (.13, .5), (.04, .3), (.03, 0)], 20)
        E.m('chassis', 1).boite((0, 2.40, zt - 1.05), (.35, .35, .3), .03)
        q.ecoutille(E, (.6, 2.24, zt - .3), .28, piece='tourelle')
        for a, b in ((-.18, 0), (.18, 0), (-.18, .22), (.18, .22)):
            q.canon(E, (a, 1.72 + b, zt + 1.05), 1.55, .035, .024, manchon=(.10, .9, .05))
        E.p('canon', 'peinture', 2).boite((0, 1.83, zt + .95), (.62, .50, .5), .05)
        E.pivot('canon', (0, 1.83, zt + .7), (1, 0, 0))
        flanc_num(E, '518', 1.36, 1.86, zt - .3, .2, 'tourelle')
    else:                                                               # bouteur : lame, cabine, capot
        q.train(E, x, .50, R, zs, zav - .62, .55, .38, zar + .9, .62, .42, pas=.19, style='plein', double=False)
        E.p('caisse', 'peinture', 2).boite((0, .95, moy + .35), (1.15, .85, 2.3), .05)
        E.boite((0, 1.55, moy + .75), (.95, .60, 1.6), .06)
        E.m('chassis', 1).boite((0, 1.42, moy + 1.57), (.85, .75, .05), .01)
        E.m('acier', 1).cyl((-.25, 1.8, moy + .9), (-.25, 2.75, moy + .9), .06, n=10)
        for sx in (.62, -.62):
            for z in (moy - .2, moy - 1.35):
                E.m('peinture', 2).boite((sx, 2.25, z), (.09, 1.85, .09), .015)
        E.boite((0, 3.14, moy - .75), (1.55, .08, 1.55), .02)
        E.boite((0, 1.35, moy - 1.1), (1.2, .5, .8), .04)
        G = [[(sx, .28 + 1.0 * b, zav - .28 + .22 * (2 * b - 1) ** 2) for b in np.linspace(0, 1, 7)] for sx in (-l / 2, l / 2)]
        E.p('pc_av', 'acier', 2).nappe(G, ref=(0, .8, zav - 3))
        E.m('peinture', 1).doublure(G, .05, (0, .8, zav - 3), 'peinture')
        E.pivot('pc_av', (0, .7, zav - .3))
        for sg in (1, -1):
            E.p('caisse', 'peinture', 1).boite((sg * (x + .42), .52, zav - 1.35), (.16, .28, 2.2), .02)
            E.m('chrome', 1).cyl((sg * .55, 1.25, moy + 1.2), (sg * .62, .85, zav - .35), .05, n=8)
        sg0 = c['sieges'][0]
        q.siege(E, sg0, .55, .6, pied=.2)
        for a in (-.25, -.1, .1, .25):
            E.p('interieur', 'plastique', 0).cyl((sg0[0] + a, sg0[1] - .1, sg0[2] + .55), (sg0[0] + a, sg0[1] + .3, sg0[2] + .5), .012, n=6)
        for sg, cg in ((1, 'g'), (-1, 'd')):
            p = V(sg * .4, 2.0, moy + 1.4)
            viseur(E, p, .08, 'caisse')
    return E


def garde_boue(E, x0, x1, y, z0, z1, ep, coffres=False):
    E.p('caisse', 'peinture', 2).boite(((x0 + x1) / 2, y, (z0 + z1) / 2), (x1 - x0, ep, z0 - z1 - .2), .004, sym=True)
    for sg in (1, -1):
        E.nappe([[(sg * x, y, z0 - .1), (sg * x, y - .06, z0 + .06), (sg * x, y - .24, z0 + .14)] for x in (x0, x1)], ref=(0, y - .8, z0 - 1))
        E.nappe([[(sg * x, y, z1 + .1), (sg * x, y - .08, z1 - .04)] for x in (x0, x1)], ref=(0, y - .8, z1 + 1))
    E.m('chassis', 1).boite((x1 - .005, y - .03, (z0 + z1) / 2), (.01, .06, z0 - z1 - .2), .002, sym=True)
    if coffres:
        for i, (a, b) in enumerate(((.18, .26), (.46, .30), (.76, .20))):
            z = z0 + (z1 - z0) * (a + b / 2)
            E.m('peinture', 1).boite(((x0 + x1) / 2 + .02, y + .11, z), ((x1 - x0) * .78, .20, (z0 - z1) * b * .85), .02, sym=True)
            for k in (-.3, .3):
                E.m('chassis', 0).boite((x1 - .045, y + .12, z + k * (z0 - z1) * b), (.02, .07, .04), .004, sym=True)


def flanc_num(E, mot, x, y, z, h, piece='caisse'):
    flancs_plats(E, mot, x, y, z, h, 'marquage', piece)


def blinde_roues(c, t):
    E = Engin(c['id'])
    L, l, h = c['dim']
    R, voie = c['rayon'], c['voie']
    ess = c['essieux']
    m = sum(ess) / len(ess)
    zs, zav, zar, moy = [m - e for e in ess], m + c['avant'], m + c['avant'] - L, 0.0
    X = l / 2
    roues(E, c, 'terrain', 'camion', min(.42, R * .62), False, .52, boulons=8)
    for i, z in enumerate(zs):
        q.essieu(E, z, voie, R, True, t in ('casspir', 'ratel'), camion=True)

    def puits(z, y1, xi, r=None):
        r = r or R * 1.14
        E.p('caisse', 'chassis', 1).nappe([[(xi, R + r * math.sin(a) * 1.0, z + r * math.cos(a)), (X - .01, R + r * math.sin(a), z + r * math.cos(a))] for a in np.linspace(0, math.pi, 9)], ref=(X, R + 9 if False else R - 5, z), sym=True)

    def pare(x, y, z, nx=0, ny=.35, nz=1, a=.18, b=.10, piece='caisse'):
        """Hublot ou pare-brise blindé : cadre et verre épais."""
        n = V(nx, ny, nz) / np.linalg.norm((nx, ny, nz))
        u = np.cross((0, 1, 0), n)
        u /= np.linalg.norm(u)
        v = np.cross(n, u)
        M = np.stack([u, v, n], 1)
        E.p(piece, 'peinture', 1).boite((x, y, z), (2 * a + .08, 2 * b + .08, .05), .01, tourne=M)
        E.p('v_pb' if nz > .5 and piece == 'caisse' else piece, 'verre', 2).rect(V(x, y, z) + n * .028, u * a, v * b)
        if nz > .5 and piece == 'caisse':
            E.pivot('v_pb', (x, y, z))
    if t == 'btr60':
        xb = voie / 2 - .24
        S = [(zav, [(.60, 1.22), (.62, 1.38), (.55, 1.46)]), (zav - .75, [(.75, .70), (1.10, 1.24), (.88, 1.72)]), (zav - 1.45, [(xb, .48), (X - .06, 1.30), (.95, 2.05)]), (zav - 2.4, [(xb, .47), (X - .02, 1.30), (.98, 2.08)]), (zar + 1.5, [(xb, .47), (X - .02, 1.30), (.98, 2.05)]), (zar + .45, [(xb, .52), (1.18, 1.22), (.85, 1.62)]), (zar, [(xb - .05, .90), (1.0, 1.15), (.80, 1.38)])]
        E.p('caisse', 'peinture', 2).coque(S)
        for z in zs:
            aile(E.p('caisse'), X, z, R * 1.12, R * 1.0, .32, a0=.25, a1=math.pi - .25, bombe=.0)
        for sg in (.52, -.52):
            pare(sg, 1.86, zav - 1.06, 0, .85, 1, .24, .11)
        for sg in (1, -1):
            for k in range(3):
                E.p('caisse', 'chassis', 0).tour((sg * 1.07, 1.72, zav - 2.6 - .62 * k), (sg * 9, 2.6, zav - 2.6 - .62 * k), [(0, .10), (.04, .06), (.045, 0)], 10)
            E.p('caisse', 'peinture', 1).boite((sg * 1.09, 1.72, zar + 2.05), (.04, .62, .52), .01, tourne=q.rz(sg * .40))
            viseur(E, (sg * .82, 1.62, zav - .55), .10, 'caisse')
            q.reservoir
            E.p('caisse', 'chassis', 1).tour((sg * .95, 1.62, zar + 1.05), (sg * .95, 1.45, zar - 9), [(0, 0), (0, .12), (.75, .12), (.75, .05)], 12)
            E.p('caisse', 'acier', 0).tube([(sg * 1.20, 1.52, zav - 2.0), (sg * 1.26, 1.56, zav - 2.0), (sg * 1.26, 1.56, zar + 1.7), (sg * 1.20, 1.52, zar + 1.7)], .012, 5)
        for z in (zav - 2.0, zar + 2.0):
            for sg in (.48, -.48):
                q.ecoutille(E, (sg, 2.07, z), .30)
        zt = zav - 2.75
        E.p('tourelle', 'peinture', 2).tour((0, 2.07, zt), (0, 9, zt), [(0, .62), (.06, .62), (.38, .38), (.40, 0)], 20)
        E.pivot('tourelle', (0, 2.07, zt), (0, 1, 0))
        q.canon(E, (0, 2.26, zt + .45), 1.30, .034, .022, manchon=(.05, .75, .040), masque=(.34, .20, .2, 0))
        E.p('canon', 'acier', 1).cyl((-.12, 2.26, zt + .45), (-.12, 2.26, zt + 1.05), .014, n=6)
        E.pivot('canon', (0, 2.26, zt + .4), (1, 0, 0))
        flanc_num(E, '084', 1.20, 1.48, zar + 1.75, .20)
    elif t == 'ratel':
        S = [(zav - .02, [(.95, .85), (1.0, 1.02), (.95, 1.18)]), (zav - .55, [(1.0, .62), (X - .08, 1.10), (1.02, 1.42)]), (zav - 1.15, [(.85, .58), (X - .02, 1.25), (1.06, 2.05)]), (zav - 1.45, [(.85, .58), (X - .02, 1.25), (1.06, 2.10)]), (zar + .4, [(.85, .60), (X - .02, 1.25), (1.06, 2.12)]), (zar, [(.90, .85), (X - .10, 1.25), (1.0, 2.05)])]
        E.p('caisse', 'peinture', 2).coque(S)
        for z in zs:
            puits(z, 1.4, .60)
            aile(E.p('caisse'), X + .01, z, R * 1.16, R, .06, a0=.02, a1=math.pi - .02, bombe=.0)
        for sg in (.55, -.55):
            pare(sg, 1.75, zav - .82, 0, .95, 1, .30, .20)
            pare(sg * 1.98, 1.72, zav - 1.32, sg * 2, .3, .15, .22, .15)
        for sg in (1, -1):
            for k in range(3):
                pare(sg * 1.16, 1.72, zav - 2.9 - .85 * k, sg, .25, 0, .16, .10)
                E.p('caisse', 'chassis', 0).tour((sg * 1.20, 1.45, zav - 2.9 - .85 * k), (sg * 9, 1.6, zav - 2.9 - .85 * k), [(0, .06), (.03, .04), (.035, 0)], 8)
            E.p('caisse', 'peinture', 1).boite((sg * 1.18, 1.55, zav - 2.20), (.05, .92, .62), .012, tourne=q.rz(sg * .20))
            viseur(E, (sg * .82, 1.02, zav + .0), .10, 'caisse')
            E.p('caisse', 'peinture', 1).boite((sg * .55, 2.16, zar + 1.0), (.75, .06, 1.5), .015)
        E.p('caisse', 'peinture', 1).boite((0, 1.55, zar - .02), (1.3, .55, .05), .01)
        E.percer([rect2(-.58, .58, -.235 + .08 * k, -.190 + .08 * k, .006) for k in range(6)], (0, 1.55, zar - .045), (-1, 0, 0), (0, 1, 0), prof=.02, ep=(-.06, .03), recul=.035)
        E.p('caisse', 'acier', 1).tube([(-1.08, 2.0, zar + .5), (-1.12, 2.28, zar + .5), (-1.12, 2.28, zar - .1)], .05, 8)
        zt = zav - 2.45
        E.p('tourelle', 'peinture', 2).coque([(zt + .82, [(.38, 2.12), (.42, 2.30), (.36, 2.48)]), (zt + .42, [(.66, 2.12), (.72, 2.32), (.58, 2.68)]), (zt - .55, [(.70, 2.12), (.76, 2.32), (.60, 2.76)]), (zt - .92, [(.45, 2.12), (.52, 2.32), (.42, 2.70)])])
        q.couronne(E, 2.12, zt, .62)
        E.pivot('tourelle', (0, 2.12, zt), (0, 1, 0))
        q.ecoutille(E, (.28, 2.74, zt - .25), .24, piece='tourelle')
        q.ecoutille(E, (-.30, 2.74, zt - .25), .22, piece='tourelle')
        for k in range(3):
            for sg in (1, -1):
                E.p('tourelle', 'chassis', 0).cyl((sg * .72, 2.36 + .0, zt + .25 - .11 * k), (sg * .88, 2.50, zt + .40 - .11 * k), .04, n=8)
        if c['id'] == 'ratel_90':
            q.canon(E, (0, 2.36, zt + .80), 2.25, .075, .056, frein='double', masque=(.46, .34, .24, .02))
        else:
            q.canon(E, (.0, 2.36, zt + .80), 1.95, .030, .020, frein='multi', manchon=(.0, .35, .045), masque=(.44, .30, .22, .02))
        E.pivot('canon', (0, 2.36, zt + .7), (1, 0, 0))
        q.mitrailleuse(E, (.28, 2.95, zt - .10), .62, .011, 'tourelle')
        flanc_num(E, 'C32', 1.20, 1.55, zar + .75, .17)
    elif t in ('eland', 'aml'):
        S = [(zav + .02, [(.42, .62), (.50, .80), (.44, .94)]), (zav - .55, [(.52, .42), (.80, .90), (.60, 1.24)]), (zav - .95, [(.55, .38), (.98 * X, .92), (.66, 1.36)]), (zav - 2.0, [(.55, .38), (.98 * X, .92), (.68, 1.38)]), (zar + .75, [(.52, .42), (.80, .92), (.62, 1.34)]), (zar + .02, [(.45, .66), (.62, .92), (.52, 1.12)])]
        E.p('caisse', 'peinture', 2).coque(S)
        for z in zs[:2]:
            aile_pans(E, X - .56, X, z, R)
        for sg in (1, -1):
            E.p('caisse', 'peinture', 1).boite((sg * (X - .10), 1.02, moy + .05), (.16, .55, .74), .02)      # porte et coffre latéral
            E.m('chassis', 0).boite((sg * (X - .01), 1.10, moy - .18), (.02, .03, .14), .005)
            E.p('caisse', 'chassis', 1).nappe([[(sg * .74, .50, zs[0] - .7), (sg * .74, .50, zs[1] + .7)], [(sg * .96, .44, zs[0] - .7), (sg * .96, .44, zs[1] + .7)]], ref=(0, 9, 0) if False else (0, -5, 0))
            viseur(E, (sg * .56, .98, zav - .28), .085, 'caisse')
        secours(E, c, zar - .0, .95, 0, R * .92) if t == 'aml' else None
        for sg in (0, .24, -.24):
            q.periscope(E, (sg, 1.32, zav - .55 - abs(sg) * .2))
        E.p('caisse', 'peinture', 1).boite((.0, 1.22, zav - .42), (.52, .05, .42), .012, tourne=q.rx(.62))
        E.percer([rect2(-.42, .42, -.018 - .085 * k, .018 - .085 * k, .006) for k in range(6)], (0, 1.27, zar + .60), (1, 0, 0), (0, -.30, -.95), prof=.025, ep=(-.12, .14), recul=.06)
        zt = moy + .02
        T = [(zt + .72, [(.30, 1.40), (.38, 1.56), (.30, 1.74)]), (zt + .35, [(.58, 1.40), (.68, 1.60), (.48, 1.92)]), (zt - .45, [(.60, 1.40), (.70, 1.60), (.50, 1.98)]), (zt - .85, [(.42, 1.40), (.48, 1.58), (.36, 1.86)])]
        E.p('tourelle', 'peinture', 2).coque(T)
        q.couronne(E, 1.40, zt, .52)
        E.pivot('tourelle', (0, 1.4, zt), (0, 1, 0))
        q.ecoutille(E, (.22, 1.97, zt - .28), .22, piece='tourelle')
        q.ecoutille(E, (-.24, 1.97, zt - .28), .20, piece='tourelle')
        for a in (-.8, 0, .8):
            q.periscope(E, (.22 + .24 * math.sin(a), 2.02, zt - .28 + .26 * math.cos(a)), 'tourelle')
        if c['id'] == 'aml_60':
            q.canon(E, (.10, 1.64, zt + .62), .62, .062, .055, masque=(.44, .28, .2, .02))
            q.mitrailleuse(E, (-.16, 1.64, zt + .70), .62, .012, bande=False, poignees=False, boite=0)
        else:
            q.canon(E, (0, 1.64, zt + .70), 2.15, .075, .055, frein='double', masque=(.48, .32, .22, .02))
            E.p('canon', 'acier', 1).cyl((-.17, 1.62, zt + .72), (-.17, 1.62, zt + 1.15), .014, n=6)
        E.pivot('canon', (0, 1.64, zt + .6), (1, 0, 0))
        for k in range(2):
            for sg in (1, -1):
                E.p('tourelle', 'chassis', 0).cyl((sg * .60, 1.70, zt - .30 - .11 * k), (sg * .74, 1.84, zt - .16 - .11 * k), .04, n=8)
        if t == 'eland':
            q.mitrailleuse(E, (.22, 2.16, zt - .12), .62, .011, 'tourelle')
        flanc_num(E, '11B' if t == 'eland' else '7', .67, 1.66, zt - .10, .13, 'tourelle')
    elif t == 'chaimite':
        S = [(zav, [(.62, .88), (.70, 1.05), (.55, 1.20)]), (zav - .8, [(.72, .55), (1.02, 1.05), (.74, 1.50)]), (zav - 1.35, [(.72, .45), (X - .02, 1.05), (.80, 1.82)]), (zar + 1.2, [(.72, .45), (X - .02, 1.05), (.80, 1.84)]), (zar, [(.66, .85), (.88, 1.08), (.66, 1.55)])]
        E.p('caisse', 'peinture', 2).coque(S)
        for z in zs:
            puits(z, 1.3, .70)
            aile(E.p('caisse'), X, z, R * 1.12, R, .07, a0=.05, a1=math.pi - .05, bombe=.0)
        for sg in (.36, -.36):
            pare(sg, 1.66, zav - 1.06, 0, .9, 1, .20, .10)
        for sg in (1, -1):
            for k in range(3):
                pare(sg * .98, 1.48, zav - 2.1 - .75 * k, sg, .35, 0, .10, .06)
            E.p('caisse', 'peinture', 1).boite((sg * 1.02, 1.28, moy + .10), (.05, .95, .66), .012, tourne=q.rz(sg * .37))
            viseur(E, (sg * .62, 1.12, zav - .02), .09, 'caisse')
        zt = moy + .35
        E.p('tourelle', 'peinture', 2).tour((0, 1.83, zt), (0, 9, zt), [(0, .50), (.10, .50), (.36, .34), (.38, 0)], 14)
        E.pivot('tourelle', (0, 1.83, zt), (0, 1, 0))
        q.mitrailleuse(E, (.08, 2.02, zt + .40), .62, .012, bande=False, poignees=False, boite=0)
        q.mitrailleuse(E, (-.10, 2.02, zt + .40), .62, .012, bande=False, poignees=False, boite=0)
        E.pivot('canon', (0, 2.02, zt + .35), (1, 0, 0))
        flanc_num(E, 'MG-41', .98, 1.36, zar + .95, .13)
    else:                                                               # Casspir : coque en V, capot, vitres blindées
        yb = R + .22
        zc = zav - 1.55
        S = [(zc, [(.0 + .18, yb), (1.08, 1.28), (1.12, 1.42), (1.05, 2.42)]), (zar + .10, [(.18, yb), (1.08, 1.28), (1.12, 1.42), (1.05, 2.46)])]
        S = [(z, [(a, b) for a, b in s] + [(.55, s[-1][1] + .06)]) for z, s in S]
        E.p('caisse', 'peinture', 2).coque(S)
        E.coque([(zav - .02, [(.56, 1.02), (.60, 1.10), (.58, 1.48)]), (zav - .25, [(.60, .95), (.64, 1.10), (.62, 1.56)]), (zc + .02, [(.66, .95), (.72, 1.12), (.70, 1.68)])])
        E.p('capot', 'peinture', 2).boite((0, 1.635, zav - .82), (1.24, .04, 1.25), .012, tourne=q.rx(-.09))
        E.pivot('capot', (0, 1.68, zc), (1, 0, 0))
        E.p('caisse', 'peinture', 1).boite((0, 1.26, zav - .005), (.95, .38, .03), .01)
        E.percer([rect2(-.44, .44, -.165 + .05 * k, -.137 + .05 * k, .008) for k in range(7)], (0, 1.26, zav + .010), (1, 0, 0), (0, 1, 0), prof=.02, ep=(-.05, .03), recul=.04)
        ailes_x = .62
        aile(E.p('caisse'), X - .02, zs[0], R * 1.26, R, X - .02 - ailes_x, a0=.05, a1=math.pi - .15, bombe=.0)
        E.p('caisse', 'peinture', 2).boite(((X + ailes_x) / 2 - .02, R * 2.26, zs[0] - .02), (X - ailes_x, .04, 1.15), .01, sym=True)
        for sg in (.50, -.50):
            pare(sg, 2.02, zc + .03, 0, .06, 1, .40, .24)
        for sg in (1, -1):
            pare(sg * 1.09, 2.02, zc - .55, sg, .07, 0, .36, .24)
            for k in range(3):
                pare(sg * 1.09, 2.04, zc - 1.75 - .95 * k, sg, .07, 0, .38, .22)
                E.p('caisse', 'chassis', 0).tour((sg * 1.12, 1.66, zc - 1.75 - .95 * k), (sg * 9, 1.66, zc - 1.75 - .95 * k), [(0, .06), (.03, .04), (.035, 0)], 8)
            E.p('caisse', 'peinture', 1).boite((sg * .52, 1.75, zar + .07), (.98, 1.25, .05), .012)
            pare(sg * .52, 2.05, zar + .03, 0, 0, -1, .30, .20)
            viseur(E, (sg * .84, 1.32, zav - .30), .10, 'caisse')
            E.p('caisse', 'acier', 0).tube([(sg * 1.06, 2.52, zc - .3), (sg * 1.06, 2.60, zc - .35), (sg * 1.06, 2.60, zar + .3), (sg * 1.06, 2.52, zar + .25)], .016, 5)
        E.p('pc_av', 'chassis', 2).boite((0, .92, zav + .06), (2.2, .24, .12), .02)
        E.pivot('pc_av', (0, .92, zav))
        E.m('acier', 1)
        for y in (1.15, 1.45):
            E.tube([(-.9, y, zav + .08), (-.6, y, zav + .16), (.6, y, zav + .16), (.9, y, zav + .08)], .03, 6)
        for sg in (.6, -.6, 0):
            E.cyl((sg, .95, zav + .14), (sg, 1.52, zav + .14), .03, n=6)
        secours(E, c, zar - .02, 1.75, -.0) if False else E.p('caisse', 'chassis', 1).boite((0, .95, zar + .0), (1.9, .10, .3), .01)
        q.reservoir(E, .95, 1.05, moy + .2, .24, 1.0)
        q.reservoir(E, .95, 1.05, moy + .2, .24, 1.0, -1)
        zt = zc - .75
        E.p('tourelle', 'peinture', 1).tour((0, 2.50, zt), (0, 9, zt), [(0, .45), (.05, .45), (.06, .40)], 16)
        E.boite((0, 2.78, zt + .36), (.75, .40, .02), .005)
        E.pivot('tourelle', (0, 2.5, zt), (0, 1, 0))
        q.mitrailleuse(E, (0, 2.82, zt + .35), .75, .014)
        E.pivot('canon', (0, 2.80, zt + .2), (1, 0, 0))
        flanc_num(E, 'ZT2', 1.115, 1.62, zar + .55, .14)
    if t in ('eland', 'aml'):
        return E
    q.siege(E, c['sieges'][0], .46, .6, pied=.15)
    p = c['sieges'][0]
    E.famille = 'sovietique'
    q.planche(E, p[2] + .68, p[1] + .34, max(.9, 2 * abs(p[0]) + .62), p, simple=True, rv=.245, incl=.6)
    for s in c['sieges'][1:3]:
        q.siege(E, s, .44, .55, pied=.12)
    return E


# --- deux-roues ---
def roue_moto(E, piece, R, large, rayons=36, tambour=.075, sculpture=False, plein=False):
    l = large / 2
    rj = R - large * .95
    E.p(piece, 'pneu', 2).tour((-l, 0, 0), (l, 0, 0), [(l * .4, rj), (0, rj + (R - rj) * .45), (l * .25, R - (R - rj) * .16), (l * .7, R), (l * 1.3, R), (l * 1.75, R - (R - rj) * .16), (2 * l, rj + (R - rj) * .45), (l * 1.6, rj)], 36)
    if sculpture:
        for i in range(30):
            a = 2 * math.pi * i / 30
            for u in (-.6, 0, .6) if i % 2 else (-.35, .35):
                E.m('pneu', 0).boite(q.rx(-a) @ V(u * l * 1.5, R - (.012 if abs(u) > .5 else .0), 0), (l * .5, .022, R * .13), .004, tourne=q.rx(-a))
    E.m('chrome' if not plein else 'jante', 2).tour((-l, 0, 0), (l, 0, 0), [(l * .4, rj), (l * .5, rj - .012), (l * 1.5, rj - .012), (l * 1.6, rj)], 36)
    if plein:
        E.m('jante', 2).tour((0, 0, 0), (1, 0, 0), [(.02, rj), (.03, rj * .6), (.0, rj * .3), (.03, 0)], 24)
        E.tour((0, 0, 0), (-1, 0, 0), [(.02, rj), (.03, rj * .6), (.0, rj * .3), (.03, 0)], 24)
        return
    E.m('acier', 1).cyl((-l * 1.2, 0, 0), (l * 1.2, 0, 0), tambour, n=16)
    for i in range(rayons):
        a = 2 * math.pi * i / rayons
        b = a + (.35 if i % 2 else -.35)
        sg = 1 if i % 4 < 2 else -1
        E.m('chrome', 0 if i % 3 else 1).cyl((sg * l * .9, tambour * .9 * math.cos(a), tambour * .9 * math.sin(a)), (0, (rj - .01) * math.cos(b), (rj - .01) * math.sin(b)), .0018, n=3, bouts=False)


def moto(c, t):
    E = Engin(c['id'])
    ess = c['essieux']
    m = sum(ess) / 2
    za, zr = m, m - ess[1]
    R = c['rayon']
    cross, trail = t == 'cross', t in ('trail', 'cross')
    ident = c['id']
    sel = c['sieges'][0]
    if t in ('trail', 'cross', 'ural'):
        lp = (.08, .11) if trail else (.105, .105)
        roue_moto(E, 'roue_av', R * (1.03 if trail else 1), lp[0], sculpture=trail)
        roue_moto(E, 'roue_ar', R, lp[1], sculpture=trail)
        tete = V(0, R + (.60 if trail else .52), za - (.34 if trail else .30))
        # fourche (tourne avec le guidon)
        E.p('fourche', 'chrome', 2)
        for sg in (1, -1):
            E.cyl((sg * .085, R, za), (sg * .085, tete[1] + .06, tete[2] + .01), .019, n=10)
            E.m('jante' if trail else 'peinture', 1).cyl((sg * .085, R - .02, za + .005), (sg * .085, R + .34, za - .17), .028, n=10)
            if trail:
                E.m('caoutchouc' if False else 'plastique', 1).tube([(sg * .085, R + .30 + .025 * k, za - .15 - .0125 * k) for k in range(9)], [.030 + .007 * (k % 2) for k in range(9)], 9)
            E.m('chrome')
        for y in (-.04, .06):
            E.m('acier', 1).boite(tete + (0, y, .02), (.23, .025, .07), .01)
        g = tete + (0, .11, -.02)
        larg = c['dim'][1] / 2 - .01 if t != 'ural' else .36
        E.m('chrome', 1).tube([g + (-larg, .13, -.10), g + (-larg * .62, .13, -.06), g + (-.10, .02, 0), g + (.10, .02, 0), g + (larg * .62, .13, -.06), g + (larg, .13, -.10)], .011, 7)
        for sg in (1, -1):
            E.m('plastique', 1).cyl(g + (sg * larg, .13, -.10), g + (sg * (larg - .13), .13, -.085), .017, n=8)
            E.m('chrome', 0).tube([g + (sg * (larg - .15), .13, -.07), g + (sg * (larg - .08), .12, -.03), g + (sg * larg, .12, -.045)], .005, 4)
        # garde-boue avant
        T = np.linspace(.35, 2.5, 9) if not trail else np.linspace(.55, 2.2, 8)
        rg = R + (.05 if not trail else .17)
        Ga = [[(sx * .062, R + rg * math.sin(a) - .02 * abs(sx), za + rg * math.cos(a)) for sx in (-1, -.5, .5, 1)] for a in T] if not trail else [[(sx * (.075 - .02 * u), 2 * R + .115 - .12 * u - .45 * (u - .3) ** 2 - .025 * abs(sx) ** 2, za - .22 + .62 * u) for sx in (-1, -.5, .5, 1)] for u in np.linspace(0, 1, 9)]
        E.m('peinture', 2).nappe(Ga, ref=(0, R, za))
        E.doublure(Ga, .006, (0, R, za), 'plastique')
        ph = tete + (0, .02, .12)
        if cross:
            E.m('peinture', 2).plaque([(-.12, -.12), (.12, -.12), (.14, .06), (.06, .13), (-.06, .13), (-.14, .06)], .01, 2, 0)
            P = E.L['fourche'][0][-1]
            P += ph
            q.texte(E, '27', ph + (0, 0, .008), (1, 0, 0), (0, 1, 0), .13, 'plastique', piece='fourche')
        else:
            E.m('chrome' if t != 'ural' else 'peinture', 1).tour(ph, ph + (0, 0, 1), [(-.11, .02), (-.08, .07), (0, .095), (.012, .09)], 16)
            E.m('phare', 1).tour(ph, ph + (0, 0, 1), [(.005, .088), (.025, .05), (.03, 0)], 14)
            E.p('ph_g', 'phare', 2).tour(ph, ph + (0, 0, 1), [(.006, .089), (.026, .05), (.031, 0)], 14)
            E.pivot('ph_g', ph)
            q.cadran(E, tete + (.055, .13, .02), .035, -.9, 'a_vit')
            q.cadran(E, tete + (-.045, .13, .02), .032, -.9, 'a_tr')
        E.pivot('fourche', tete, V(0, tete[1] + .06 - R, tete[2] + .01 - za) / np.linalg.norm((0, tete[1] + .06 - R, tete[2] + .01 - za)))
        # cadre, moteur, réservoir, selle
        ym = R + .02
        zm = (za + zr) / 2 + .04
        E.p('caisse', 'peinture' if trail else 'chassis', 1)
        E.tube([tete, tete + (0, -.10, -.06), (0, ym - .13, zm + .22), (0, ym - .18, zm - .16), (0, ym + .1, zm - .24)], .02, 7)
        E.tube([tete + (0, .02, -.02), (0, sel[1] - .10, sel[2] + .22), (0, sel[1] - .12, zr + .02)], .019, 7)
        for sg in (1, -1):
            E.tube([(sg * .09, ym - .02, zm - .24), (sg * .10, R, zr)], .02, 7)
            E.tube([(sg * .09, sel[1] - .13, sel[2]), (sg * .10, ym - .05, zm - .22)], .014, 6)
            E.m('chrome', 1).tube([(sg * .11, R + .03, zr + .02), (sg * .10, sel[1] - .15, zr + (.14 if trail else .08))], .022, 7)
            for k in range(7):
                a = (k + .5) / 7
                E.m('acier', 0).tour(V(sg * .11, R + .06, zr + .02) + a * (V(sg * .10, sel[1] - .18, zr + .13) - V(sg * .11, R + .06, zr + .02)), (sg * .10, 9, zr + 1), [(0, .026), (.008, .031), (.016, .026)], 8)
            E.m('acier', 1).cyl((sg * .10, ym - .16, zm - .02), (sg * .24, ym - .16, zm - .02), .012, n=6)
            E.m('plastique', 0).boite((sg * .22, ym - .15, zm - .02), (.09, .025, .035), .006)
            E.m('peinture' if trail else 'chassis', 1)
        if t == 'ural':
            E.m('fonte', 1).boite((0, ym, zm), (.26, .28, .42), .05)
            for sg in (1, -1):
                for k in range(9):
                    E.m('acier', 0 if k % 2 else 1).cyl((sg * (.16 + .018 * k), ym, zm + .04), (sg * (.167 + .018 * k), ym, zm + .04), .085, n=14)
                E.m('acier', 1).cyl((sg * .14, ym, zm + .04), (sg * .33, ym, zm + .04), .055, n=12)
                E.m('chrome', 1).tube([(sg * .28, ym - .04, zm + .11), (sg * .24, ym - .12, zm + .10), (sg * .16, ym - .15, zm - .1), (sg * .15, ym - .13, zr - .15)], .022, 7)
        else:
            E.m('fonte', 1).boite((0, ym - .06, zm), (.22, .22, .32), .05)
            E.cyl((-.13, ym - .05, zm - .02), (.13, ym - .05, zm - .02), .09, n=14)
            for k in range(8):
                E.m('acier', 0 if k % 2 else 1).boite((0, ym + .07 + .025 * k, zm + .07 + .006 * k), (.17, .012, .17), .004)
            E.m('acier', 1).boite((0, ym + .16, zm + .10), (.12, .22, .12), .02)
            E.m('acier' if not cross else 'chassis', 1).tube([(0, ym + .14, zm + .20), (-.05, ym - .02, zm + .30), (-.10, ym - .12, zm + .16), (-.13, ym + .06, zm - .16), (-.13, sel[1] - .16, zr + .10), (-.13, sel[1] - .10, zr - .16)], [.018, .032, .042, .034, .02, .022], 9)
        yr = sel[1] + .02
        zf, zb = tete[2] - .08, sel[2] + .16
        Gr = []
        for f, w, hh in ((0, .05, .10), (.15, .11, .17), (.5, .14, .19), (.85, .11, .13), (1, .06, .07)):
            zc = zf + (zb - zf) * f
            yc = yr + .02 - .02 * f
            Gr.append([(w * math.cos(a), yc + hh * .55 * math.sin(a) + (hh * .25 if math.sin(a) > 0 else 0), zc) for a in np.linspace(0, 2 * math.pi, 14, endpoint=False)])
        E.m('peinture', 2).nappe(Gr, ferme=(False, True), ref=(0, yr, (zf + zb) / 2))
        E.poser(Gr[0], [tuple(range(14))], ref=(0, yr, zb))
        E.poser(Gr[-1], [tuple(range(14))], ref=(0, yr, zf))
        E.m('chrome', 1).cyl((0, yr + .14, zf - .12), (0, yr + .165, zf - .12), .035, n=12)
        zs0, zs1 = zb + .02, min(sel[2] - .30, zr + .05) if t != 'cross' else sel[2] - .35
        E.m('skai', 2).nappe([[(sx * (.10 + .03 * f), sel[1] - .04 + .045 * (1 - sx * sx) + .02 * math.sin(3 * f), zs0 + (zs1 - zs0) * f) for sx in (-1, -.7, 0, .7, 1)] for f in np.linspace(0, 1, 6)], ref=(0, 0, sel[2]))
        E.m('skai', 1).boite((0, sel[1] - .065, (zs0 + zs1) / 2), (.22, .07, zs0 - zs1), .02)
        rg = R + .06
        T = np.linspace(.9, 2.9, 9) if not trail else np.linspace(1.15, 2.55, 8)
        off = 0 if not trail else .14
        Gb = [[(sx * .07, R + off + rg * math.sin(a) - .02 * abs(sx), zr + rg * math.cos(a)) for sx in (-1, -.5, .5, 1)] for a in T]
        E.m('peinture', 2).nappe(Gb, ref=(0, R, zr))
        E.doublure(Gb, .006, (0, R, zr), 'plastique')
        if not cross:
            p = V(0, R + off + rg * math.sin(T[-1]) + .03, zr + rg * math.cos(T[-1]) - .02)
            E.p('fe_g', 'feu_rouge', 1).boite(p, (.09, .06, .05), .015)
            E.pivot('fe_g', p)
            E.p('caisse', 'plaque', 1).rect(p + (0, -.13, -.02), (-.10, 0, 0), (0, .07, 0))
            for sg in (1, -1):
                E.p('caisse', 'feu_orange', 0).tour(p + (sg * .13, .0, .02), p + (sg * .13, 0, -9), [(-.03, .015), (0, .035), (.015, .03), (.02, 0)], 10)
        # chaîne et couronne
        E.p('caisse', 'acier', 1).tour((.085, R, zr), (9, R, zr), [(0, R * .30), (.006, R * .30), (.006, R * .24)], 24)
        for e in (1, -1):
            E.m('acier', 0).tube([(.09, R + e * R * .29, zr), (.09, ym - .05 + e * .035, zm - .08)], .007, 4)
        if t == 'ural':
            xs = -c['dim'][1] * .62
            Gs = []
            for f, w, y0, y1 in ((0, .12, .58, .70), (.12, .20, .40, .82), (.35, .27, .30, .88), (.55, .28, .30, .84), (.80, .27, .32, .86), (1.0, .22, .40, .84)):
                z = za + .28 - 1.85 * f
                Gs.append([(xs + w * u, y0 + (y1 - y0) * v, z) for u, v in ((-1, .15), (-.6, 0), (.6, 0), (1, .15), (1, .85), (.75, 1), (-.75, 1), (-1, .85))])
            ref = V(xs, .55, za - .6)
            ouvert = lambda i, j: not (i in (2, 3) and j == 5)
            E.p('caisse', 'peinture', 2).nappe(Gs, ferme=(False, True), ref=ref, garder=ouvert)
            E.poser(Gs[-1], [tuple(range(8))], ref=ref)
            E.poser(Gs[0], [tuple(range(8))], ref=ref)
            E.m('garniture', 1).doublure(Gs, .02, ref, 'garniture', garder=lambda i, j: i in (2, 3) and j != 5)
            q.siege(E, c['sieges'][-1], .44, .42, pied=0)
            E.p('caisse', 'chassis', 1).tube([(xs + .3, .34, za + .05), (xs - .28, .34, za + .05), (xs - .28, .34, zr - .1), (xs + .3, .34, zr - .1)], .025, 7)
            for z in (za - .25, zr + .1):
                E.tube([(0, .42, z), (xs + .28, .38, z)], .02, 6)
            p = V(xs - .36, R, zr + .22)
            E.p('caisse', 'pneu', 2).tour(p - (.05, 0, 0), p + (.05, 0, 0), [(.02, R * .7), (0, R * .85), (.03, R), (.07, R), (.1, R * .85), (.08, R * .7)], 28)
            E.m('chrome', 1).tour(p - (.05, 0, 0), p + (.05, 0, 0), [(.02, R * .7), (.03, R * .66), (.07, R * .66), (.08, R * .7)], 28)
            for i in range(20):
                a = 2 * math.pi * i / 20
                E.m('chrome', 0).cyl(p + (0, .05 * math.cos(a), .05 * math.sin(a)), p + (0, R * .67 * math.cos(a + .3), R * .67 * math.sin(a + .3)), .002, n=3, bouts=False)
            E.m('acier', 1).cyl(p - (.06, 0, 0), p + (.12, 0, 0), .05, n=12)
            G2 = [[(p[0] + sx * .075, R + (R + .05) * math.sin(a), p[2] + (R + .05) * math.cos(a)) for sx in (-1, 0, 1)] for a in np.linspace(.2, 2.95, 9)]
            E.m('peinture', 2).nappe(G2, ref=p)
            secours(E, c, za - 1.62, .74, xs, R * .92)
        else:
            E.p('caisse', 'plastique', 0).cyl((.12, .20, zm - .1), (.20, .02, zm - .16), .010, n=5)
            for sg in (1, -1):
                E.p('caisse', 'peinture2' if cross else 'peinture', 1).plaque([(sel[2] + .14, sel[1] - .10), (sel[2] - .22, sel[1] - .08), (sel[2] - .26, sel[1] - .24), (sel[2] + .10, sel[1] - .30)], .015, 0, sg * .115, .004)
    elif t == 'velo':
        roue_moto(E, 'roue_av', R, .038, 28, .02)
        roue_moto(E, 'roue_ar', R, .038, 28, .025)
        tete = V(0, .82, za - .20)
        E.p('fourche', 'peinture', 2)
        for sg in (1, -1):
            E.tube([(sg * .05, R, za), (sg * .045, R + .3, za - .07), tete + (sg * .02, -.08, .02)], .011, 6)
        E.m('chrome', 1).tube([tete, tete + (0, .16, -.05)], .012, 6)
        g = tete + (0, .16, -.05)
        E.tube([g + (-.28, .05, -.16), g + (-.22, .05, -.03), g, g + (.22, .05, -.03), g + (.28, .05, -.16)], .011, 6)
        for sg in (1, -1):
            E.m('plastique', 1).cyl(g + (sg * .275, .05, -.15), g + (sg * .29, .045, -.26), .016, n=7)
        E.pivot('fourche', tete, (0, .94, -.34))
        p = tete + (0, -.02, .10)
        E.p('ph_g', 'phare', 1).tour(p, p + (0, 0, 1), [(-.05, .01), (0, .035), (.01, 0)], 10)
        E.pivot('ph_g', p)
        ped = V(0, .28, zr + .47)
        sel_ = V(0, .86, zr + .22)
        E.p('caisse', 'peinture', 2).tube([tete, tete + (0, -.14, .05)], .017, 8)
        E.tube([tete + (0, -.02, .0), ped], .015, 7)
        E.tube([tete + (0, .02, -.01), sel_ + (0, -.12, .04)], .014, 7)
        E.tube([ped, sel_ + (0, -.10, .02)], .015, 7)
        for sg in (1, -1):
            E.tube([ped + (sg * .03, 0, 0), (sg * .05, R, zr)], .009, 5)
            E.tube([sel_ + (sg * .02, -.14, .03), (sg * .05, R, zr)], .008, 5)
        E.m('chrome', 1).tube([sel_ + (0, -.12, .03), sel_], .012, 6)
        E.m('cuir' if False else 'skai', 2).nappe([[(sx * w, sel_[1] + .03 - .03 * abs(sx) ** 2, sel_[2] + dz) for sx in (-1, -.5, 0, .5, 1)] for dz, w in ((.15, .015), (.05, .035), (-.04, .08), (-.11, .10), (-.13, .06))], ref=(0, 0, sel_[2]))
        E.m('acier', 1).tour(ped + (.045, 0, 0), ped + (9, 0, 0), [(0, .09), (.004, .09), (.004, .075)], 24)
        for sg in (1, -1):
            b = ped + (sg * .07, 0, 0)
            e = b + (sg * .01, -.16 * sg, .04)
            E.m('chrome', 1).tube([b, e], .009, 5)
            E.m('plastique', 1).boite(e + (sg * .05, 0, 0), (.09, .02, .06), .005)
        for e in (1, -1):
            E.m('acier', 0).tube([ped + (.047, e * .088, 0), (.047, R + e * .035, zr)], .004, 4)
        for z in (za, zr):
            E.p('caisse' if z == zr else 'fourche', 'peinture', 1).nappe([[(sx * .025, R + (R + .02) * math.sin(a), z + (R + .02) * math.cos(a)) for sx in (-1, 0, 1)] for a in (np.linspace(.6, 3.0, 9))], ref=(0, R, z))
        E.p('caisse', 'acier', 1)
        for sx in (-.06, 0, .06):
            E.tube([(sx, .72, zr + .12), (sx, .72, zr - .24)], .006, 5)
        E.tube([(.06, .72, zr - .24), (.055, R, zr), ], .005, 5, sym=True)
        E.p('fe_g', 'feu_rouge', 1).boite((0, .66, zr - .28), (.05, .04, .02), .006)
        E.pivot('fe_g', (0, .66, zr - .28))
    else:                                                               # Vespa et cyclomoteur
        vespa = t == 'vespa'
        roue_moto(E, 'roue_av', R, .09 if vespa else .055, 36, .05, plein=vespa)
        roue_moto(E, 'roue_ar', R, .09 if vespa else .055, 36, .05, plein=vespa)
        tete = V(0, .88 if vespa else .80, za - (.26 if vespa else .22))
        E.p('fourche', 'peinture', 2)
        if vespa:
            E.tube([(.06, R, za), (.05, R + .22, za - .06), tete, tete + (0, .12, .0)], .024, 8)
            E.tour(tete - (0, .02, 0), tete + (0, 1, 0), [(0, .055), (.10, .075), (.14, .06)], 14)
            E.nappe([[(sx * .085, R + (R + .05) * math.sin(a) - .015 * abs(sx), za + (R + .05) * math.cos(a)) for sx in (-1, -.6, 0, .6, 1)] for a in np.linspace(.25, 2.75, 12)], ref=(0, R, za))
            E.boite(tete + (0, .10, .03), (.24, .12, .16), .05)
        else:
            for sg in (1, -1):
                E.tube([(sg * .05, R, za), (sg * .05, tete[1] - .1, tete[2] + .04)], .015, 7)
            E.nappe([[(sx * .04, R + (R + .03) * math.sin(a), za + (R + .03) * math.cos(a)) for sx in (-1, 0, 1)] for a in np.linspace(.3, 2.8, 9)], ref=(0, R, za))
        g = tete + (0, .13 if vespa else .16, -.02)
        if not vespa:
            E.m('chrome', 1).tube([tete - (0, .16, -.04), tete, g + (0, .01, 0)], .016, 7)
            E.p('caisse', 'chrome', 1).tube([(0, .56, zr + .24), (0, sel[1] - .08, sel[2] + .01)], .016, 7)
            E.tube([(0, .52, zr + .20), (0, .70, zr + .08)], .012, 6)
            E.p('fourche')
        lg = c['dim'][1] / 2
        E.m('peinture' if vespa else 'chrome', 1).tube([g + (-lg, .02, -.10), g + (-.12, 0, 0), g + (.12, 0, 0), g + (lg, .02, -.10)], .016 if vespa else .011, 7)
        for sg in (1, -1):
            E.m('plastique', 1).cyl(g + (sg * lg, .02, -.10), g + (sg * (lg - .12), .012, -.055), .019, n=8)
        p = tete + ((0, .11, .11) if vespa else (0, .02, .10))
        E.m('chrome', 1).tour(p, p + (0, 0, 1), [(-.05, .03), (0, .075), (.01, .07)], 14)
        E.p('ph_g', 'phare', 2).tour(p, p + (0, 0, 1), [(.004, .07), (.02, .04), (.024, 0)], 12)
        E.pivot('ph_g', p)
        q.cadran(E, g + (0, .045 if vespa else .05, -.02), .038, -1.0, 'a_vit')
        E.pivot('fourche', tete, (0, .92, -.38))
        if vespa:
            # tablier, plancher, coque et joues, relevés sur le plan de la Sprint
            zt, zp = tete[2] + .06, zr + .30
            G = [[(sx * w, y, z + (-.10 * abs(sx) ** 2)) for sx in (-1, -.8, -.4, 0, .4, .8, 1)] for y, z, w in ((.90, zt - .02, .08), (.78, zt + .02, .22), (.58, zt + .02, .27), (.38, zt - .02, .26), (.24, zt - .16, .22), (.215, zt - .30, .20), (.22, zp, .18))]
            E.p('caisse', 'peinture', 2).nappe(G, ref=(0, .7, zr))
            E.doublure(G, .012, (0, .7, zr), 'peinture')
            E.m('plastique', 0)
            for sx in (-.10, -.04, .04, .10):
                E.tube([(sx, .232, zt - .20), (sx, .232, zp + .02)], .007, 4)
            H = [(zp + .02, .20, .60, .07), (zp - .10, .22, .74, .12), (zr + .02, .30, .74, .13), (zr - .16, .34, .70, .12), (zr - .34, .38, .56, .08)]
            E.m('peinture', 2).nappe([[(w * math.cos(a), (y0 + y1) / 2 + (y1 - y0) / 2 * math.sin(a), z) for a in np.linspace(0, 2 * math.pi, 14, endpoint=False)] for z, y0, y1, w in H], ferme=(False, True), ref=(0, .5, zr + .05))
            for sg in (1, -1):
                Gj = [[(sg * (.12 + .13 * math.cos(b) * k), .46 + .16 * math.sin(b) * (k ** .5), z) for b in np.linspace(-math.pi / 2, math.pi / 2, 8)] for z, k in ((zp - .10, .15), (zp - .18, .75), (zr + .0, 1.0), (zr - .16, .9), (zr - .30, .5), (zr - .38, .1))]
                E.m('peinture', 2).nappe(Gj, ref=(0, .46, zr))
            E.m('chassis', 0)
            for k in range(6):
                E.boite((-.245, .42 + .022 * k, zr + .0), (.02, .010, .15), .003)
            E.m('fonte', 1).boite((-.08, .28, zr + .05), (.2, .2, .3), .04)
        else:
            E.p('caisse', 'peinture', 2).tube([tete + (0, -.05, 0), (0, .42, zr + .62), (0, .36, zr + .42), (0, .55, zr + .22)], .032, 9)
            E.boite((0, .55, zr + .55), (.13, .18, .30), .05)
            for sg in (1, -1):
                E.m('peinture', 1).tube([(sg * .06, .40, zr + .40), (sg * .07, R, zr)], .015, 6)
                E.m('chrome', 1).tube([(sg * .08, R, zr), (sg * .07, .62, zr + .08)], .018, 7)
            E.m('fonte', 1).boite((0, .26, zr + .40), (.16, .20, .26), .04)
            E.nappe
            E.m('peinture', 2).nappe([[(sx * .045, R + (R + .03) * math.sin(a), zr + (R + .03) * math.cos(a)) for sx in (-1, 0, 1)] for a in np.linspace(.7, 2.9, 9)], ref=(0, R, zr))
            E.m('chrome', 1)
            for sx in (-.08, 0, .08):
                E.tube([(sx, .70, zr + .06), (sx, .70, zr - .28)], .006, 5)
            for sg in (1, -1):
                E.tube([(sg * .08, .24, zr + .42), (sg * .10, .18 + .1 * sg, zr + .42)], .01, 5)
                E.m('plastique', 1).boite((sg * .15, .18 + .1 * sg, zr + .42), (.09, .02, .06), .005)
                E.m('chrome', 1)
        E.m('skai', 2).boite((0, sel[1] - .06, sel[2] - (.10 if vespa else 0)), (.25, .11, .58 if vespa else .30), .045)
        p = V(0, .52 if vespa else .58, zr - (.38 if vespa else .32))
        E.p('fe_g', 'feu_rouge', 1).boite(p, (.08, .05, .04), .012)
        E.pivot('fe_g', p)
        E.p('caisse', 'plaque', 1).rect(p + (0, -.10, -.015), (-.09, 0, 0), (0, .06, 0))
        E.m('acier', 1).tube([(-.1, .2, zr + .3), (-.12, .16, zr), (-.12, .18, zr - .2)], .025, 7)
        E.m('chrome', 0).tube([(.10, .20, zr + .46), (.16, .02, zr + .40)], .008, 5)
    return E


def buggy(c, t):
    E = Engin(c['id'])
    L, l, h = c['dim']
    ess = c['essieux']
    m = ess[1] / 2
    za, zr = m, -m
    zav, zar = m + c['avant'], m + c['avant'] - L
    R = c['rayon']
    roues(E, c, 'tracteur' if t == 'sable' else 'terrain', 'tole', R * .72, False, .5)
    x = l * .30
    zt = min(za - .25, c['sieges'][0][2] + .55)                       # traverse du tableau, devant les genoux
    E.p('caisse', 'peinture', 2)
    y0 = R + .02
    for sg in (1, -1):
        E.tube([(sg * .22, y0 + .05, zav - .05), (sg * x, y0, za - .25), (sg * x, y0, zr + .25), (sg * .25, y0 + .10, zar + .08)], .024, 8)
        E.tube([(sg * .22, y0 + .05, zav - .05), (sg * .30, y0 + .30, za - .02), (sg * x, y0 + .42, zt), (sg * x, y0 + .42, zr + .35), (sg * .25, y0 + .32, zar + .10)], .022, 8)
        E.tube([(sg * x, y0, zt), (sg * x, y0 + .42, zt), (sg * x * .85, h - .02, -.10), (sg * x * .85, h, -.55), (sg * x, y0 + .42, zr + .30)], .024, 8)
        E.tube([(sg * x * .85, h, -.55), (sg * x, y0, -.55)], .022, 7)
        for z in (za, zr):
            E.m('chassis', 1).tube([(sg * .18, y0, z + .12), (sg * c['voie'] / 2 * .92, R, z)], .02, 6)
            E.tube([(sg * .18, y0, z - .12), (sg * c['voie'] / 2 * .92, R, z)], .02, 6)
            E.m('jante', 1).cyl((sg * c['voie'] / 2 * .75, R + .02, z), (sg * x * .8, y0 + .36, z - .02), .032, n=8)
            E.m('peinture', 2)
    for z, y, xx in ((-.10, h - .02, x * .85), (-.55, h, x * .85), (zt, y0 + .42, x), (zr + .3, y0 + .42, x), (za - .25, y0, x), (zr + .25, y0, x), (zav - .05, y0 + .05, .22)):
        E.cyl((-xx, y, z), (xx, y, z), .022, n=8)
    E.m('peinture', 2).nappe([[(-.24, y0 + .08, zav - .06), (0, y0 + .10, zav + .0), (.24, y0 + .08, zav - .06)], [(-.36, y0 + .34, za - .05), (0, y0 + .40, za - .05), (.36, y0 + .34, za - .05)], [(-x, y0 + .44, zt), (0, y0 + .48, zt), (x, y0 + .44, zt)]], ref=(0, 0, 0))
    E.m('chassis', 2).boite((0, y0 - .02, (za + zr) / 2), (2 * x, .02, za - zr - .4), .004)
    q.moteur(E, (0, y0 + .22, zr - .02), (.42 if t == 'sable' else .32, .34, .42), 4)
    for s in c['sieges'][:2]:
        q.siege(E, s, .42, .58, mat='skai', pied=.05)
    if len(c['sieges']) > 2:
        q.siege(E, c['sieges'][2], .42, .3, pied=.05)
    s = c['sieges'][0]
    s = (min(s[0], x - .225), *s[1:])                                 # la jante passe à une main du montant
    q.volant(E, (s[0], max(y0 + .44, s[1] + .27), min(zt - .13, s[2] + .40)), .16, .6, branches=3)
    q.cadran(E, (s[0] + .05, y0 + .53, zt - .02), .04, .2, 'a_vit')
    q.cadran(E, (s[0] - .05, y0 + .53, zt - .02), .036, .2, 'a_tr')
    for sg, cg in ((1, 'g'), (-1, 'd')):
        p = V(sg * .30, y0 + .38, za + .02)
        E.p('caisse', 'chrome', 1).tour(p, p + (0, 0, 1), [(-.07, .02), (0, .08), (.01, .075)], 14)
        E.p('ph_' + cg, 'phare', 2).tour(p, p + (0, 0, 1), [(.004, .075), (.02, .04), (.024, 0)], 12)
        E.pivot('ph_' + cg, p)
        r = V(sg * .28, y0 + .30, zar + .06)
        E.p('fe_' + cg, 'feu_rouge', 1).boite(r, (.06, .06, .03), .01)
        E.pivot('fe_' + cg, r)
    E.p('caisse', 'acier', 1).tube([(.1, y0 + .1, zr - .2), (.16, y0 + .02, zar + .05), (.16, y0 + .16, zar - .02)], .025, 7)
    return E
