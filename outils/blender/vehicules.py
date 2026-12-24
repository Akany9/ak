# Fabrique les 106 véhicules et les range pour le moteur (assets/vehicules/vehicules.wrvh) : pièces détachables, trois niveaux de détail, occlusion, arêtes, 24 matières PBR.
#   blender -b -P outils/blender/vehicules.py -- [--sortie fichier.wrvh] [--seules id,id] [--processus 4] [--planche dossier]   (ou python avec le module bpy)
# Outil hors ligne : le jeu ne lit que le fichier produit. Cotes : coeur/data/vehicules_1987.json ; formes : modeles.py, engins.py.
import json
import math
import os
import pickle
import struct
import subprocess
import sys
import tempfile
import zlib
import traceback

import bpy
import numpy as np
import coffres  # noqa: E402
import commandes  # noqa: E402
from mathutils.bvhtree import BVHTree

ICI = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, ICI)
import apercu  # noqa: E402
import coherence  # noqa: E402
import details  # noqa: E402
import engins as en  # noqa: E402
import emblemes  # noqa: E402
import equipement  # noqa: E402
import habitacles  # noqa: E402
import lettrage  # noqa: E402
import modeles as mo  # noqa: E402
import ouvrants  # noqa: E402
import tole  # noqa: E402
from tole import accorder, EXPLICITES, habiller, MATIERES, PIECES, TUILE, sommets, triangles  # noqa: E402

B, P = mo.berline, dict
f504 = P(face='504')


def recettes():
    R, K = {}, mo
    def r(ids, f, *couleurs, second=0x2A2A28, motif=0):
        for i in ids.split():
            R[i] = (f, list(couleurs) or [K.OLIVE], second, motif)
    # motif : 0 uni, 1 bas et toit bicolores, 2 taches militaires
    r('peugeot_504_pickup', lambda c: B(c, K.P504PU, '504', roue_='route'), 0xE6E2D6, 0xB9A46A, 0x6F7F86)
    r('taxi_peugeot_504', lambda c: B(c, K.P504B, '504', fini=lambda E, C: (K.enseigne(E, C, 'TÁXI'), K.galerie(E, C, 2.2, 4.2))), 0xC96F1E, 0xD98A2B, second=0xE6E2D6)
    r('ambulance_peugeot_504', lambda c: B(c, K.P504B, '504', fini=K.ambulance), 0xEDEBE2)
    r('police_peugeot_504', lambda c: B(c, K.P504, '504', fini=K.police), 0x25344F, 0x1F2A3E, second=0xE8E6DC)
    r('taxi_peugeot_505', lambda c: B(c, K.P505, '505', fini=lambda E, C: K.enseigne(E, C, 'TÁXI')), 0xC2701F, 0xE0B43A, second=0xE6E2D6)
    r('taxi_corolla_e70', lambda c: B(c, K.COROLLA, 'corolla', fini=lambda E, C: K.enseigne(E, C, 'TÁXI')), 0xC2701F, 0xE8E6DC, 0x9B2A22, second=0xE6E2D6)
    r('peugeot_404', lambda c: B(c, K.P404, 'p404'), *K.CIVILES)
    r('renault_12', lambda c: B(c, K.R12, 'r12'), *K.CIVILES)
    r('datsun_120y', lambda c: B(c, dict(K.COROLLA, haut=[(0, .71), (.1, .74), (.5, .80), (1.1, .86), (1.3, .85), (2.6, .87), (3.1, .90), (3.5, .87), (3.9, .82), (4.05, .77)], galbe=[(0, .93), (.2, .97), (.5, .99), (.72, 1.0), (.88, .985), (1, .94)]), 'datsun'), *K.CIVILES)
    r('vip_mercedes_w123', lambda c: B(c, K.W123, 'w123', mat='skai'), 0x141518, 0x2A2F38, 0xE8E6DC)
    r('vw_beetle', lambda c: B(c, K.BEETLE, 'beetle'), *K.CIVILES)
    r('citroen_2cv_van', deuche, 0x9AA3A0, 0xC9C2AE, 0x6E7F62)
    r('renault_4_f6', r4, 0xE6E2D6, 0xB9A46A, 0x2F5C86)
    r('vw_combi_t2', lambda c: K.fourgon(c, K.T2, 't2'), 0xC9C2AE, 0x6E7F62, 0x8A3A22, 0x2F4C6B, second=0xE6E2D6)
    r('gbaka_hiace', lambda c: K.fourgon(c, K.HIACE, 'hiace', fini=lambda E, C: (K.galerie(E, C, .9, 3.9), K.flancs(E, C, 'DEUS É GRANDE', 2.6, .72, .13, 'peinture2'))), 0xE6E2D6, 0x2F5C86, 0xC2701F, second=0x9B2A22, motif=1)
    r('nissan_urvan', lambda c: K.fourgon(c, K.URVAN, 'urvan'), 0xE6E2D6, 0xB9A46A, 0x5C7F86)
    r('mazda_e2000', lambda c: K.fourgon(c, K.E2000, 'e2000'), 0xE6E2D6, 0x7E8F5C, 0xA9B4B8)
    r('peugeot_j9', lambda c: K.fourgon(c, K.J9, 'j9'), 0xE6E2D6, 0x9AA3A0, 0xC9A03A)
    r('peugeot_j7', lambda c: K.fourgon(c, K.J7, 'j7'), 0xD8D0B0, 0x7E8A8C, 0xC9C2AE, second=0xE6E2D6)
    r('renault_estafette', lambda c: K.fourgon(c, K.ESTAF, 'estafette'), 0x5C7F86, 0xC9C2AE, second=0xE6E2D6)
    r('ambulance_uaz452', lambda c: K.fourgon(c, K.U452, 'uaz', fini=K.ambulance, terrain=True), 0x8E9384, 0xEDEBE2)
    r('gbaka_mb508d', lambda c: K.fourgon(c, K.MB508, 'mb508', 'bus', fini=lambda E, C: (K.galerie(E, C, 1.4, 5.4), K.flancs(E, C, 'TRUST IN GOD', 3.6, 1.02, .17, 'peinture2'))), 0xE0B43A, 0x2F5C86, 0xE6E2D6, second=0x9B2A22, motif=1)
    r('police_van_mb508d', lambda c: K.fourgon(c, K.MB508, 'mb508', 'bus', fini=lambda E, C: K.police(E, C)), 0x25344F, second=0xE8E6DC)
    def b_(d0, d1, k='av'):
        return (d0, d1, k, 'd')
    r('bus_mb_o303', lambda c: K.autobus(c, 'o303', h=3.25, belt=1.72, front=.12, incl=.24, pas=1.62, portes=[b_(.72, 1.62), b_(7.0, 7.9, 'ar')]), 0xE6E2D6, 0xC9C2AE, second=0xB5452A, motif=1)
    r('bus_ikarus_260', lambda c: K.autobus(c, 'ikarus', h=3.04, belt=1.46, front=.08, incl=.10, pas=1.42, portes=[b_(.60, 1.75), b_(5.3, 6.5, 'ar')]), 0xC9A03A, 0xB5452A, second=0xE6E2D6, motif=1)
    r('bus_saviem_sc10', lambda c: K.autobus(c, 'saviem', h=2.9, belt=1.34, front=.06, incl=.16, pas=1.40, portes=[b_(.55, 1.70), b_(5.2, 6.4, 'ar')]), 0x4F7F55, 0xE6E2D6, second=0xE6DDC0, motif=1)
    r('bus_mb_of1113', lambda c: K.autobus(c, 'of', dict(galerie=1), h=2.86, belt=1.48, base=.5, front=.10, incl=.18, pas=1.25, portes=[b_(.50, 1.35)]), 0x2F5C86, 0xE0B43A, second=0xE6E2D6, motif=1)
    # tout-terrain
    T = K.tout_terrain
    r('land_rover_s3', lambda c: T(c, K.LR109, 'lr', secours_='capot'), 0x4F5B3C, 0x8B8465, 0x6F7F86, second=0xDAD6C8)
    r('police_landrover', lambda c: T(c, K.LR109, 'lr', secours_='capot', fini=K.police), 0x25344F, second=0xE8E6DC)
    r('ambulance_landrover', lambda c: T(c, dict(K.LR109, toit=[(1.60, 1.96), (1.75, 2.05), (3.0, 2.15), (4.2, 2.15), (4.40, 2.08)], lunette='pleine', genres='mvmmmm'), 'lr', fini=K.ambulance), 0xEDEBE2, 0x5E6847)
    r('toyota_landcruiser_j40', lambda c: T(c, K.J40, 'j40', secours_='ar'), 0xB9A46A, 0x5C7F86, 0x8A2A22, second=0xE6E2D6)
    r('nissan_patrol_160', lambda c: T(c, K.PATROL, 'patrol', secours_='ar'), 0xC9A03A, 0xE6E2D6, 0x2F4C6B, second=0xE6E2D6)
    r('jeep_cj7', lambda c: T(c, K.CJ7, 'jeep', secours_='ar'), 0x6E7F62, 0x8A2A22, 0xB9A46A)
    r('jeep_wrangler_yj', lambda c: T(c, K.CJ7, 'jeep', secours_='ar'), 0x141518, 0x8A2A22, 0xE6E2D6)
    r('lada_niva', lambda c: T(c, K.NIVA, 'niva'), 0xC2B28A, 0x8A2A22, 0x4F5B3C)
    r('mercedes_g_w460', lambda c: T(c, K.GW460, 'g', secours_='ar'), 0xC2B28A, 0x4F5537, 0xE6E2D6)
    r('mitsubishi_pajero_mk1', lambda c: T(c, K.PAJERO, 'pajero', secours_='ar'), 0xE6E2D6, 0x8A2A22, 0x9AA3A0)
    r('uaz_469', lambda c: T(c, K.UAZ, 'uaz', secours_='ar'), K.VERT_RU)
    r('toyota_technical', K.technical, 0xB9A46A, 0xA08B62, 0xE6E2D6)
    # camions
    G = lambda g: (lambda c: K.camion(c, g))
    r('gaz_66', G('gaz66'), K.VERT_RU)
    r('ural_4320', G('ural'), K.VERT_RU)
    r('bm21_grad', G('grad'), K.VERT_RU, second=0x7A6A48, motif=2)
    r('samil_20 samil_50', G('samil'), K.NUTRIA)
    r('unimog_u1300', G('unimog'), K.OLIVE, K.NUTRIA)
    r('mercedes_1113', G('mb1113'), 0x2F5C86, 0xC2701F, 0x7E8F5C, second=0xE6E2D6)
    r('berliet_glr', G('berliet'), 0x5F6B45, 0x8A7A55, second=0xC9C2AE)
    r('kamaz_5320', G('kamaz'), 0xB5452A, 0x5C7F86)
    r('zil_130', G('zil'), 0x5B8FA8, 0x5F6B45, second=0xE6E2D6)
    r('fuel_tanker_truck', G('citerne'), 0xE6E2D6, 0xC9A03A, second=0xB9BCBB)
    r('firetruck_mb', G('pompiers'), 0x9E1C14, second=0xE6E2D6)
    r('recovery_tow_truck', G('depannage'), 0xC2701F, 0xC9A03A, second=0x9E1C14)
    r('dump_truck_civil', G('benne'), 0xC9A03A, 0x5F6B45, second=0xB56A1E)
    # blindés
    A, D = (lambda t: (lambda c: K.char(c, t))), (lambda t: (lambda c: K.blinde_roues(c, t)))
    r('t55', A('t55'), K.VERT_RU, second=0x8A7A55, motif=2)
    r('t62', A('t62'), K.VERT_RU)
    r('olifant_mk1a', A('olifant'), K.NUTRIA)
    r('bmp1', A('bmp1'), K.VERT_RU, second=0x8A7A55, motif=2)
    r('zsu_23_4_shilka', A('shilka'), K.VERT_RU)
    r('bulldozer_heavy', A('bouteur'), 0xC9921E, second=0x2A2A28)
    r('btr60pb', D('btr60'), K.VERT_RU)
    r('ratel_20 ratel_90', D('ratel'), K.NUTRIA)
    r('eland_90', D('eland'), K.NUTRIA)
    r('aml_90 aml_60', D('aml'), 0x5F6B45, 0x8A7A55, second=0x8A7A55, motif=2)
    r('casspir', D('casspir'), K.NUTRIA, 0xC2A25A)
    r('chaimite', D('chaimite'), K.OLIVE)
    # deux-roues
    O = lambda t: (lambda c: K.moto(c, t))
    r('ural_sidecar', O('ural'), K.VERT_RU, 0x141518)
    r('yamaha_dt125', O('trail'), 0xE6E2D6, 0x8A2A22, second=0x2F4C9B)
    r('honda_xl125', O('trail'), 0xA81B12, second=0xE6E2D6)
    r('honda_cr250r_1987', O('cross'), 0xC01A10, second=0xF0EEE6)
    r('yamaha_yz250_1987', O('cross'), 0xF0EEE6, second=0xC01A10)
    r('peugeot_103', O('cyclo'), 0xC2701F, 0x2F5C86, 0x9AA3A0)
    r('vespa_px', O('vespa'), 0xE6E2D6, 0x5C7F86, 0x8A2A22)
    r('bicycle_utility', O('velo'), 0x141518, 0x2F4C2F)
    r('quad_honda_trx350', O('quad'), 0xA81B12, 0x4F5B3C, second=0x2A2A28)
    r('buggy_jakkal', lambda c: K.buggy(c, 'jakkals'), K.NUTRIA)
    r('buggy_vw_sand', lambda c: K.buggy(c, 'sable'), 0xC2701F, 0xC9A03A)
    # air
    r('mig21_bis', en.avion, 0x8E9698, second=0x6A6E58)
    r('mig23_mf su22', en.avion, 0xA08B62, second=0x55603F, motif=2)
    r('mirage_f1 cheetah', en.avion, 0x55603F, second=0xA88F62, motif=2)
    r('impala_mk2', en.avion, 0x55603F, second=0xA88F62, motif=2)
    r('fiat_g91', en.avion, 0x6E7568, second=0x4B5237, motif=2)
    r('an26_transport', en.avion, 0xB4B9B8, second=0xE6E2D6)
    r('c130_hercules', en.avion, 0x55603F, second=0xA88F62, motif=2)
    r('mi24_hind', en.helico, 0xA08B62, second=0x55603F, motif=2)
    r('mi8_hip', en.helico, 0x55603F, second=0xA08B62, motif=2)
    r('alouette_3', en.helico, 0x55603F)
    r('sa330_puma', en.helico, 0x55603F, second=0xA88F62, motif=2)
    # mer
    r('corvette_joao_coutinho patrol_minister patrol_osa2', en.bateau, 0x7F898C, second=0x6E777A)
    r('zodiac_rhib', en.bateau, 0x3A3D3B, second=0x55594F)
    r('pirogue_motor', en.bateau, 0x2F5C86, 0xB5452A, second=0xE0B43A)
    r('landing_craft_lcm', en.bateau, 0x7F898C, 0x5F6B45)
    r('fishing_trawler', en.bateau, 0x2F4C6B, 0x8A2A22, second=0xE6E2D6)
    r('d30_122mm m46_130mm zsu_23_2', en.affut, K.VERT_RU)
    r('g5_155mm mortar_81mm', en.affut, K.NUTRIA)
    r('trailer_cargo_light', en.remorque, 0x5F6B45, 0x7E8A8C)
    r('trailer_flatbed', en.remorque, 0x9E1C14, 0x2A2A28)
    r('trailer_fuel_tank', en.remorque, 0xC9A03A)
    r('trailer_m105_tarp', en.remorque, K.OLIVE, K.NUTRIA)
    return R


def deuche(c):
    E = B(c, mo.CV2, 'beetle')
    C = lambda d: E.zav - d
    h = c['dim'][2]
    x, y0, y1 = .19, .50, .74                                         # calandre ovale à lames, chevrons au milieu
    S = details.Surface(E)
    f = lambda a, b: S.bout(1, a, b)[0][2]
    o = (0, (y0 + y1) / 2, f(0, (y0 + y1) / 2))
    P = [(x * math.copysign(abs(math.cos(t)) ** .7, math.cos(t)), (y1 - y0) / 2 * math.copysign(abs(math.sin(t)) ** .7, math.sin(t))) for t in np.linspace(0, 2 * math.pi, 28, endpoint=False)]
    b_ = [f(a, o[1] + b) for a, b in P]
    E.percer([P], o, (1, 0, 0), (0, 1, 0), prof=.03, ep=(-.35, .10), recul=.04)
    for y in np.linspace(y0, y1, 9)[1:-1]:
        l_ = x * (1 - (abs(y - o[1]) / ((y1 - y0) / 2)) ** (2 / .7)) ** .35
        E.p('caisse', 'chrome', 1).tube([(a, y, f(a, y) - .012) for a in np.linspace(-l_, l_, 5)], .004, 5)
    E.m('chrome', 1).tube([(a, o[1] + b, z + .002) for (a, b), z in zip(P, b_)], .006, 6, ferme=True)
    E.cal = (0, o[1], o[2], (y1 - y0) / 2)
    return E


def r4(c):
    E = B(c, mo.R4F, 'r4')
    C = lambda d: E.zav - d
    return E


def catalogue():
    with open(os.path.join(ICI, '../../coeur/data/vehicules_1987.json')) as f:
        L = json.load(f)['vehicules']
    for c in L:
        ess = c['essieux'] or [0]
        m = sum(ess) / len(ess)
        c['z'] = [m - e for e in ess]
        c.setdefault('motrices', 'A')
    return L


def demi_voie(c, k):
    """Demi-voie de l'essieu k ; les aéronefs ont une roulette avant dans l'axe (0) ou jumelée."""
    return c['voie_av' if k == 0 and 'voie_av' in c else 'voie'] / 2


def option(nom, defaut=None):
    a = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else sys.argv[1:]
    return a[a.index(nom) + 1] if nom in a else defaut


def octaedre(n):
    n = n / np.maximum(1e-9, np.abs(n).sum(1, keepdims=True))
    b = n[:, 2] < 0
    s = np.where(n[:, :2] >= 0, 1.0, -1.0)
    p = n[:, :2].copy()
    p[b] = ((1 - np.abs(n[:, 1::-1])) * s)[b]
    return np.rint(np.clip(p, -1, 1) * 127).astype(np.int8)


RAYONS = np.array([(math.cos(2.399963 * i) * math.sqrt(1 - ((i + .5) / 14) ** 2), math.sin(2.399963 * i) * math.sqrt(1 - ((i + .5) / 14) ** 2), (i + .5) / 14) for i in range(14)])


def occlusion(X, arbre, portee):
    """Part de ciel visible, 14 rayons ; les pièces mobiles sont jugées à leur place."""
    cle, a, inv = np.unique(np.round(np.concatenate([X[:, :3] * 60, X[:, 3:6] * 3], 1)), axis=0, return_index=True, return_inverse=True)
    r = np.ones(len(a))
    for k, i in enumerate(a):
        p, n = X[i, :3], X[i, 3:6]
        u = np.cross(n, (0, 1, 0) if abs(n[1]) < .9 else (1, 0, 0))
        u /= max(1e-9, np.linalg.norm(u))
        D = RAYONS @ np.stack([u, np.cross(n, u), n])
        o = p + n * .006
        s = 0.0
        for d in D:
            h = arbre.ray_cast(o, d, portee)
            if h[0] is not None:
                s += 1 - (h[3] / portee) ** 1.0
        r[k] = 1 - s / len(D)
    return np.clip(r[inv.reshape(-1)] ** 1.15, .06, 1)


def simplifier(S, T, m, U, part):
    """Quadriques (modificateur de Blender), matières gardées ; ce qui porte une image posée à la main n'est pas touché."""
    fixe = ~np.isnan(U[:, 0, 0]) & (m != MATIERES.index('pneu'))
    if fixe.any():
        if fixe.all():
            return S, T, m, U
        S2, T2, m2, U2 = simplifier(S, T[~fixe], m[~fixe], np.full((int((~fixe).sum()), 3, 2), np.nan), part)
        J, inv = np.unique(T[fixe], return_inverse=True)
        return np.concatenate([S2, S[J]]), np.concatenate([T2, inv.reshape(-1, 3) + len(S2)]), np.concatenate([m2, m[fixe]]), np.concatenate([U2, U[fixe]])
    me = bpy.data.meshes.new('l')
    me.from_pydata(S.tolist(), [], T.tolist())
    me.polygons.foreach_set('material_index', m.astype(np.int32))
    for _ in range(int(m.max()) + 1):
        me.materials.append(None)
    ob = bpy.data.objects.new('l', me)
    bpy.context.scene.collection.objects.link(ob)
    d = ob.modifiers.new('d', 'DECIMATE')
    d.ratio = part
    dg = bpy.context.evaluated_depsgraph_get()
    r = bpy.data.meshes.new_from_object(ob.evaluated_get(dg))
    S2 = np.array([v.co[:] for v in r.vertices]).reshape(-1, 3)
    T2, m2 = [], []
    for f in r.polygons:
        v = list(f.vertices)
        for k in range(1, len(v) - 1):
            T2.append((v[0], v[k], v[k + 1]))
            m2.append(f.material_index)
    bpy.data.objects.remove(ob)
    bpy.data.meshes.remove(me)
    bpy.data.meshes.remove(r)
    if not T2:
        return S, T, m, U
    return S2, np.array(T2), np.array(m2), np.full((len(T2), 3, 2), np.nan)


def rotule(axe, a):
    """Rotation de l'angle a autour d'un axe (Rodrigues)."""
    x, y, z = np.asarray(axe, float) / np.linalg.norm(axe)
    K = np.array([[0, -z, y], [z, 0, -x], [-y, x, 0]])
    return np.eye(3) + math.sin(a) * K + (1 - math.cos(a)) * K @ K


INSTRUMENTS = {'a_vit': 'vitesse', 'a_tr': 'tours', 'a_ess': 'essence', 'a_temp': 'eau', 'a_alt': 'altitude', 'a_var': 'variometre'}


def cadrans(E):
    """Pour le moteur du jeu : repos, course (rad, sens horaire) et valeur en bout de course de chaque aiguille."""
    C = getattr(E, 'courses', {})
    return {n: [round(float(v), 4) for v in C.get(p, (-.9, 1.8, 1) if p in ('a_ess', 'a_temp') else (-2.2, 4.4, 180 if p == 'a_vit' else 60))] for p, n in INSTRUMENTS.items() if p in E.pivots}


def noter_cadrans(chemin, D):
    """--cadrans : inscrit les courses d'aiguilles dans vehicules_1987.json, une ligne par engin."""
    import json
    import re
    L = open(chemin, encoding='utf-8').read().split('\n')
    for i, l in enumerate(L):
        m = re.match(r'\s*\{"id": "([^"]+)"', l)
        if m and D.get(m[1]):
            l = re.sub(r', "cadrans": \{[^}]*\}', '', l)
            k = l.rindex('}')
            L[i] = l[:k] + ', "cadrans": ' + json.dumps(D[m[1]], ensure_ascii=False) + l[k:]
    json.loads('\n'.join(L))
    open(chemin, 'w', encoding='utf-8').write('\n'.join(L))


def pose(E, c, nom):
    """Où la pièce mobile se trouve au repos, pour l'occlusion et les images (décalage)."""
    if nom.startswith('roue') and c['z']:
        return (demi_voie(c, 0 if nom == 'roue_av' else 1), c['rayon'], c['z'][0 if nom == 'roue_av' else -1])
    if nom in ('galet', 'barbotin', 'poulie'):
        return E.pivots[nom]
    return (0, 0, 0)


def orienter(E, c):
    """Retourne les nappes posées à l'envers : on lance des rayons des deux côtés ; si seul le dos voit le ciel, la nappe est retournée."""
    V, F, d, verre = [], [], 0, {MATIERES.index('verre')}
    for nom, (S, G, mt, nv, uv, _) in E.L.items():
        if nom == 'maillon' or nom.startswith(('a_', 'rotor', 'anti', 'helice')):
            continue
        S = np.concatenate(S) + pose(E, c, nom)
        for sg in ((1, -1) if nom.startswith('roue') and pose(E, c, nom)[0] else (1,)):
            V.append(S * (sg, 1, 1))
            F += [tuple(d + i for i in f) for f, k in zip(G, mt) if k not in verre]
            d += len(S)
    arbre = BVHTree.FromPolygons(np.concatenate(V).tolist(), F)
    O = np.array([(math.cos(2.399963 * i) * math.sqrt(1 - y * y), y, math.sin(2.399963 * i) * math.sqrt(1 - y * y)) for i in range(20) for y in [1 - 1.4 * (i + .5) / 20]])
    n_ = 0
    for nom, L in E.L.items():
        if nom in ('maillon', 'galet', 'barbotin', 'poulie', 'interieur') or nom.startswith(('a_', 'rotor', 'anti', 'helice', 'roue', 'volant')):
            continue
        S = np.concatenate(L[0]) + pose(E, c, nom)
        bornes = np.cumsum([len(x) for x in L[0]])
        lot = np.searchsorted(bornes, [f[0] for f in L[1]], side='right')
        for q in np.unique(lot):
            I = np.where(lot == q)[0]
            J = I if len(I) <= 14 else I[np.linspace(0, len(I) - 1, 14).astype(int)]
            av = ar = 0.0
            for k in J:
                p = S[list(L[1][k])]
                n = np.cross(p[1] - p[0], p[2] - p[0]) + (np.cross(p[2] - p[0], p[3] - p[0]) if len(p) > 3 else 0)
                A = np.linalg.norm(n)
                if A < 1e-9:
                    continue
                n = n / A
                m = p.mean(0)
                for w in O:
                    t = float(w @ n)
                    if abs(t) > .25:
                        o = m + n * (.003 if t > 0 else -.003)
                        if arbre.ray_cast(o.tolist(), w.tolist(), 30.0)[0] is None:
                            if t > 0:
                                av += A * t
                            else:
                                ar -= A * t
            if ar > 4 * av and ar > 0:
                n_ += 1
                for k in I:
                    L[1][k] = L[1][k][::-1]
                    if L[4][k]:
                        L[4][k] = L[4][k][::-1]
    return n_


def finir(E, c):
    """Détails, habitacle ramené dans la tôle, faces remises à l'endroit."""
    habiller(E, ('roue_av',))                                         # le pneu est gravé avant d'être copié en roue de secours
    equipement.monter_secours(E)
    ouvrants.ajouter(E, c)
    if '--sans-logos' not in sys.argv:
        emblemes.poser(E, details.Surface(E), c)
    else:
        E.L.pop('logo', None)
        E.L.pop('logo_v', None)
    habitacles.contre_portes(E, c, details.Surface(E))
    import garnissage
    garnissage.arriere(E, c)
    details.detailler(E, c)
    coffres.equiper(E, c)
    if getattr(E, 'confiner', None) and 'interieur' in E.L:
        L = E.L['interieur'][0]
        for i in range(len(L)):
            L[i] = E.confiner(L[i])
    coherence.passages_de_roues(E, c)
    orienter(E, c)
    lettrage.imprimer(E, details.Surface(E), c['categorie'] in details.MILITAIRE or c['genre'] in ('avion', 'helico', 'chenilles'), details.civil(c))
    habiller(E)
    if c['genre'] == 'roues':
        coherence.rentrer(E)
    if c['id'] == 'peugeot_j7':
        joues_de_planche(E)
    ouvrants.solidariser(E, c)
    E.reste_ = coherence.rattacher(E, c)
    coherence.courses(E, c)
    coherence.au_sol(E, c)
    E.reste_ += coherence.rattacher(E, c)                            # un dégagement peut avoir décollé une garniture
    if c['genre'] == 'roues':
        E.montants_ = ouvrants.montants_centraux(E)
    if c['id'] in ('gbaka_hiace', 'vw_combi_t2', 'gbaka_mb508d', 'police_van_mb508d', 'nissan_urvan', 'mazda_e2000', 'peugeot_j7', 'peugeot_j9', 'renault_estafette'):
        ouvrants.doubler_portes(E)
    for n in ('porte_avg', 'porte_avd', 'porte_arg', 'porte_ard', 'coffre') if c['genre'] == 'roues' else ():      # tôle intérieure des ouvrants : peinte, le panneau garni est vissé dessus
        if n in E.L:
            E.L[n][2][:] = [tole.M['peinture'] if k == tole.M['garniture'] else k for k in E.L[n][2]]
    E.propre_ = coherence.nettoyer(E)
    commandes.detacher(E)


def joues_de_planche(E):
    """J7 : la porte coulissante découvre le bout de la planche. Il s'arrête en deçà de la porte, fermé par une joue pleine ; les montants sont peints."""
    import cockpits
    L = E.L['interieur']
    S = np.concatenate(L[0])
    z = np.concatenate(E.L['porte_avg'][0])[:, 2]
    K = (np.abs(S[:, 0]) > .78) & (S[:, 1] > .85) & (S[:, 1] < 1.40) & (S[:, 2] > 1.30)
    S[K, 0] = np.sign(S[K, 0]) * (.78 + (np.abs(S[K, 0]) - .78) * .3)
    L[0] = [S]
    H = np.array(cockpits.enveloppe(S[K & (S[:, 0] > 0)][:, 1:].tolist()))      # (y, z)
    m = H.mean(0)
    for sg in (1, -1):
        G = [[(sg * x, *(m + (q - m) * k)) for q in np.concatenate([H, H[:1]])] for x, k in ((.79, 1.0), (.825, 1.015), (.833, .99), (.835, .95), (.835, .001))]
        E.p('interieur', 'plastique', 1).nappe(np.array(G), ref=(0, *m), fin=False)
    L = E.L['caisse']
    S = np.concatenate(L[0])
    for k, f in enumerate(L[1]):
        P = S[list(f)]
        if MATIERES[L[2][k]] == 'chassis' and np.abs(P[:, 0]).min() > .80 and P[:, 1].min() > .60 and z.min() - .12 < P[:, 2].mean() < z.min() + .08:
            L[2][k] = tole.M['peinture']


def modele(c, rec):
    f, coul, second, motif = rec
    E = f(c)
    E.couleurs, E.second, E.motif = coul, second, motif
    finir(E, c)
    N = [triangles(E, k) for k in range(3)]
    V, F, d = [], [], 0
    for nom, (S, T, m, U) in N[0].items():
        if nom in ('maillon',) or nom.startswith('a_') or nom.startswith(('rotor', 'anti', 'helice')):
            continue
        o = np.array(pose(E, c, nom))
        ok = m != MATIERES.index('verre')
        for sg in ((1, -1) if nom in ('roue_av', 'roue_ar', 'galet', 'barbotin', 'poulie') and abs(o[0]) > .01 else (1,)):
            V.append((S + o) * (sg, 1, 1))
            F += (T[ok] + d).tolist()
            d += len(S)
    arbre = BVHTree.FromPolygons(np.concatenate(V).tolist(), F)
    portee = max(.35, min(1.2, .10 * max(c['dim'])))
    P = {}
    tot = [sum(len(q[1]) for q in n.values()) for n in N]
    part = [1, min(.6, 7500 / max(1, tot[1])), min(.45, 1900 / max(1, tot[2]))]
    Q = {nom: [None] * 3 for nom in N[0]}
    for k in range(3):
        W = {}
        for nom in N[0]:
            q = N[k].get(nom)
            if q is None:
                continue
            S, T, m, U = q
            if k and len(T) > 60:                                      # allégement supplémentaire
                S, T, m, U = simplifier(S, T, m, U, part[k])
            W[nom], I = sommets(S, T, m, np.nan_to_num(U, nan=0.0))
            Q[nom][k] = I
        accorder(W)
        for nom, X in W.items():
            Y = X.copy()
            Y[:, :3] += pose(E, c, nom)
            Q[nom][k] = (X, Q[nom][k], occlusion(Y, arbre, portee))
    P = Q
    return E, P


def morceler(q, maxi=60000):
    """Une pièce de plus de 65 535 sommets (salon d'autobus) part en morceaux, que le jeu dessine sous le même numéro."""
    X, I, occ = q
    if len(X) <= maxi:
        return [q]
    R, d = [], 0
    I = I.reshape(-1, 3)
    while d < len(I):
        f = min(len(I), d + maxi // 3)
        while f < len(I) and len(np.unique(I[d:min(len(I), f + 4000)])) <= maxi:
            f = min(len(I), f + 4000)
        u, inv = np.unique(I[d:f], return_inverse=True)
        R.append((X[u], inv.reshape(-1, 3), occ[u]))
        d = f
    return R


def emballer(E, c, P):
    taille = max(float(np.abs(X[:, :3]).max()) for L in P.values() for q in L if q for X in (q[0],)) + 1e-3
    M = []
    for nom, L in P.items():
        T = [morceler(q) if q else [None] for q in L]
        M += [(nom, [t[k] if k < len(t) else None for t in T], L[0][0]) for k in range(max(map(len, T)))]
    b = struct.pack('<32sf4I', c['id'].encode(), taille, len(M), len(E.couleurs), E.second, E.motif) + struct.pack('<8I', *(E.couleurs + [0] * 8)[:8])
    ch = E.chenille or [0, 0, .1, np.zeros((0, 2))]
    b += struct.pack('<3fI', ch[0], ch[1], ch[2], len(ch[3])) + np.asarray(ch[3], '<f4').tobytes()
    for nom, L, X in M:
        b += struct.pack('<I6f4f', PIECES[nom], *E.pivots.get(nom, (0, 0, 0)), *E.axes.get(nom, (1, 0, 0)), *((X[:, :3].min(0) + X[:, :3].max(0)) / 2), float(np.linalg.norm(X[:, :3].max(0) - X[:, :3].min(0)) / 2))
        for q in L:
            if q is None:
                b += struct.pack('<2I', 0, 0)
                continue
            X, I, occ = q
            n = len(X)
            assert n < 65536, (c['id'], nom, n)
            r = np.zeros(n, [('p', '<i2', 3), ('n', 'i1', 2), ('uv', '<f2', 2), ('a', 'u1', 4)])
            r['p'] = np.rint(np.clip(X[:, :3] / taille, -1, 1) * 32767)
            r['n'] = octaedre(X[:, 3:6])
            r['uv'] = X[:, 6:8]
            r['a'][:, 0], r['a'][:, 1], r['a'][:, 2] = np.rint(occ * 255), np.rint(np.clip(X[:, 8], 0, 1) * 255), X[:, 9]
            b += struct.pack('<2I', n, I.size) + r.tobytes() + I.astype('<u2').tobytes() + (b'\0\0' if I.size % 2 else b'')
    return b


def tasser(b):
    """Bloc d'un véhicule → identifiant, taille, flux deflate : sommets dans l'ordre du premier usage, écarts d'un sommet au suivant, octets rangés par rang. Le jeu ne déplie que les modèles présents."""
    np_ = struct.unpack_from('<I', b, 36)[0]
    # en-tête : id, taille, pièces, couleurs, seconde, motif, huit couleurs, chenille
    p = 32 + 4 + 16 + 32
    n = struct.unpack_from('<I', b, p + 12)[0]
    p += 16 + 8 * n
    s = [b[:p]]
    for _ in range(np_):
        s.append(b[p:p + 44])
        p += 44
        for _ in range(3):
            a, k = struct.unpack_from('<2I', b, p)
            p += 8
            if not a:
                s.append(struct.pack('<2I', 0, 0))
                continue
            S = np.frombuffer(b, np.uint8, a * 16, p).reshape(a, 16)
            p += a * 16
            I = np.frombuffer(b, '<u2', k, p).astype(int)
            p += (k + k % 2) * 2
            u, f = np.unique(I, return_index=True)
            o = u[np.argsort(f)]
            inv = np.zeros(a, int)
            inv[o] = np.arange(len(o))
            I, S = inv[I], S[o]
            haut = np.maximum.accumulate(np.r_[-1, I])[:-1] + 1
            d = np.diff(S[:, :6].copy().view('<i2'), axis=0, prepend=np.int16(0)).astype('<i2')
            d = ((d << 1) ^ (d >> 15)).astype('<u2').view(np.uint8).reshape(-1, 6)
            r = np.diff(S[:, 6:], axis=0, prepend=np.uint8(0)).astype(np.uint8)
            s += [struct.pack('<2I', len(o), k), np.concatenate([d, r], 1).T.tobytes(), (haut - I).astype('<u2').view(np.uint8).reshape(-1, 2).T.tobytes()]
    s = b''.join(s)
    z = zlib.compress(s, 9)
    return struct.pack('<32s2I', b[:32], len(s), len(z)) + z


def ecrire(chemin, blocs, tex=None):
    import matieres
    import peintures
    C = peintures.toutes()
    tex = tex or matieres.comprimer(C)
    t = b''.join(tex)
    z = zlib.compress(t, 9)
    os.makedirs(os.path.dirname(chemin) or '.', exist_ok=True)
    with open(chemin, 'wb') as f:
        f.write(struct.pack('<4s7I', b'WRVH', 2, matieres.N, len(C), len(tex[0]), len(tex[1]), len(blocs), len(z)) + struct.pack('<%df' % len(C), *[q[3] for q in C]) + struct.pack('<%df' % len(C), *[0.0 if n in EXPLICITES else TUILE.get(n, 1.0) for n in MATIERES]))
        f.write(z)
        for b in blocs:
            f.write(tasser(b))
    print(chemin, os.path.getsize(chemin) // 1024, 'Ko')


# --- planche de contrôle (Cycles) ---
DEMI = np.diag([-1.0, 1.0, -1.0])


def planche(E, c, P, dossier):
    sc = bpy.context.scene
    for o in list(sc.collection.objects):
        bpy.data.objects.remove(o)
    if 'peinture' not in bpy.data.materials:
        apercu.materiaux()
        sc.render.engine = 'CYCLES'
        sc.cycles.samples, sc.cycles.max_bounces = int(option('--rayons', '40')), 5
        sc.cycles.transparent_max_bounces = 12
        try:
            sc.cycles.use_denoising, sc.cycles.denoiser = True, 'OPENIMAGEDENOISE'
        except TypeError:
            sc.cycles.use_denoising = False
        sc.view_settings.view_transform = 'AgX'
        w = bpy.data.worlds.new('w')
        sc.world = w
        w.use_nodes = True
        apercu.ciel(w, float(option('--tourne', '0')))
    apercu.regler(E, c, float(option('--age', '.45')), float(option('--sale', '.30')))
    def mettre(X, T, m, o, miroir=False, tourne=None, nom='v'):
        S, Nx = X[:, :3], X[:, 3:6]
        if tourne is not None:
            S, Nx = S @ tourne.T, Nx @ tourne.T
        me = bpy.data.meshes.new('v')
        Q = (S + o) * ((-1, 1, 1) if miroir else (1, 1, 1))
        me.from_pydata(np.stack([Q[:, 2], Q[:, 0], Q[:, 1]], 1).tolist(), [], (T[:, ::-1] if miroir else T).tolist())
        for n in MATIERES:
            me.materials.append(bpy.data.materials[n])
        me.polygons.foreach_set('material_index', m.astype(np.int32))
        me.polygons.foreach_set('use_smooth', [True] * len(T))
        Nx = Nx * ((-1, 1, 1) if miroir else (1, 1, 1))
        me.normals_split_custom_set_from_vertices(np.stack([Nx[:, 2], Nx[:, 0], Nx[:, 1]], 1).tolist())
        co = T[:, ::-1].reshape(-1) if miroir else T.reshape(-1)
        me.uv_layers.new(name='UV').data.foreach_set('uv', X[co, 6:8].astype(np.float32).ravel())
        for n_, q in (('etat', np.stack([np.clip(X[:, 8], 0, 1)] * 3 + [np.ones(len(X))], -1)), ('encre', np.concatenate([apercu.ENCRES[np.clip(X[:, 6] // 2, 0, 5).astype(int)], np.ones((len(X), 1))], -1))):
            me.attributes.new(n_, 'FLOAT_COLOR', 'POINT').data.foreach_set('color', q.astype(np.float32).ravel())
        ob = bpy.data.objects.new(nom, me)
        sc.collection.objects.link(ob)
    N, W = {}, {}
    for nom, (S, T, m, U) in triangles(E, int(option('--niveau', '0'))).items():
        W[nom], N[nom] = sommets(S, T, m, U)
    accorder(W)
    ouvre = float(option('--ouvrir', '0'))
    T_ = ouvrants.table(E, c)
    conduite = [float(v) for v in option('--conduite', '').split(',') if v]
    for nom, T in N.items():
        S, m = W[nom], W[nom][T[:, 0], 9]
        if nom.startswith('roue') and c['z']:
            for k, z in enumerate(c['z']):
                if (nom == 'roue_av') == (k == 0):
                    w = demi_voie(c, k)
                    for sg in ((0, 1) if w else (0,)):
                        mettre(S, T, m, (w * (-1 if sg else 1), c['rayon'], z), False, DEMI if sg else None)
        elif nom == 'galet':
            for z in c['z']:
                for sg in (0, 1):
                    mettre(S, T, m, (E.pivots[nom][0], E.pivots[nom][1], z), sg)
        elif nom in ('barbotin', 'poulie'):
            for sg in (0, 1):
                mettre(S, T, m, E.pivots[nom], sg)
        elif nom == 'maillon':
            l, x, pas, C = E.chenille
            C = np.asarray(C)
            Cf = np.concatenate([C, C[:1]])
            s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(Cf, axis=0), axis=1))]
            for t in np.arange(0, s[-1] - pas / 2, pas):
                p = np.array([np.interp(t, s, Cf[:, 0]), np.interp(t, s, Cf[:, 1])])
                q = np.array([np.interp((t + pas / 2) % s[-1], s, Cf[:, 0]), np.interp((t + pas / 2) % s[-1], s, Cf[:, 1])]) - np.array([np.interp((t - pas / 2) % s[-1], s, Cf[:, 0]), np.interp((t - pas / 2) % s[-1], s, Cf[:, 1])])
                q /= max(1e-6, np.linalg.norm(q))
                M = np.array([[1, 0, 0], [0, q[0], q[1]], [0, -q[1], q[0]]])
                for sg in (0, 1):
                    mettre(S, T, m, (x, p[1], p[0]), sg, M)
        elif conduite and (nom in INSTRUMENTS and nom in E.pivots or nom in ('volant', 'logo_v') and 'volant' in E.pivots):     # --conduite km/h,tr÷100,essence,eau,degrés au volant
            if nom in ('volant', 'logo_v'):                            # l'emblème du moyeu tourne avec lui
                a = math.radians(conduite[4])
            else:
                _, course, fin = cadrans(E)[INSTRUMENTS[nom]]
                a = course * min(1, conduite[list(INSTRUMENTS).index(nom)] / fin)
            p = 'volant' if nom == 'logo_v' else nom
            o, n = np.array(E.pivots[p]), np.array(E.axes[p])
            R = rotule(n if n[2] < 0 else -n, -a)                      # horaire vu du conducteur
            mettre(S, T, m, o - R @ o, tourne=R, nom=nom)
        elif ouvre and nom in getattr(E, 'plis_', {}) and E.plis_[nom][0] in T_:      # second vantail d'une porte pliante
            R, o = ouvrants.pose_pli(T_[E.plis_[nom][0]], E.plis_[nom][1], ouvre)
            mettre(S, T, m, o, tourne=R, nom=nom)
        elif ouvre and E.suit.get(nom, nom) in T_:                      # --ouvrir 0..1 : portières, coffre, capot, écoutilles sur leurs charnières
            R, o = ouvrants.pose(T_[E.suit.get(nom, nom)], ouvre)
            mettre(S, T, m, o, tourne=R, nom=nom)
        else:
            mettre(S, T, m, (0, 0, 0), nom=nom)
    L, l, h = c['dim']
    pts = np.concatenate([(np.array([v.co for v in o.data.vertices])) for o in sc.collection.objects if o.type == 'MESH'])
    a, b = pts.min(0), pts.max(0)
    me = bpy.data.meshes.new('sol')
    me.from_pydata([(-200, -200, 0), (200, -200, 0), (200, 200, 0), (-200, 200, 0)], [], [(0, 1, 2, 3)])
    me.materials.append(bpy.data.materials['terre'])
    me.uv_layers.new(name='UV').data.foreach_set('uv', [q * 66 for q in (-1, -1, 1, -1, 1, 1, -1, 1)])
    sc.collection.objects.link(bpy.data.objects.new('sol', me))
    lum = bpy.data.lights.new('l', 'SUN')
    lum.energy, lum.angle = 2.6, .02
    o = bpy.data.objects.new('l', lum)
    o.rotation_euler = (.75, .25, .5)
    sc.collection.objects.link(o)
    cam = bpy.data.objects.new('c', bpy.data.cameras.new('c'))
    cam.data.clip_end = 1e4
    sc.collection.objects.link(cam)
    sc.camera = cam
    ctr, d = (a + b) / 2, float(np.linalg.norm(b - a))
    from mathutils import Vector
    vues = {'t': (1.0, .72, .27), 'a': (-1.0, .62, .42), 'p': (0, 1, 0), 'q': (0, -1, 0), 'f': (1, 0, .12), 'r': (-1, 0, .12), 'i': None}
    lampe = []
    for v in option('--vues', 't'):
        if v == 'i':                                                    # vue du conducteur
            s = c['sieges'][0]
            cam.data.type, cam.data.lens = 'PERSP', 17
            cam.location = (s[2] - .10, s[0], s[1] + .64)
            D = Vector((1, -.10, -.42))
        elif v in 'jkmw':                                               # habitacle : planche vue d'entre les sièges, sièges vus de la portière ouverte, combiné et levier de près
            s = c['sieges'][0]
            if 'volant' not in E.pivots:
                continue
            w_ = E.pivots['volant']
            cam.data.type, cam.data.lens = 'PERSP', {'j': 17, 'k': 26, 'm': 19, 'w': 42}[v]
            cam.location = {'w': (s[2] + .02, s[0] - .12, s[1] + .62), 'j': (s[2] + .02, 0, s[1] + .62), 'k': (s[2] + .62, s[0] + 1.35, s[1] + .75), 'm': (s[2] - .02, s[0] - .05, s[1] + .60)}[v]
            D = Vector({'w': tuple(w_[k_] + .07 * (k_ == 1) for k_ in (2, 0, 1)), 'j': (w_[2] + .25, .02, w_[1] - .16), 'k': (s[2] - .02, s[0] - .30, s[1] + .02), 'm': (w_[2] + .22, w_[0] - .06, w_[1] - .06)}[v]) - cam.location
            for ob in sc.collection.objects:
                ob.hide_render = v == 'k' and ob.name.startswith(('porte_avg', 'v_g'))
            if not lampe:                                              # lampe d'appoint d'atelier, au plafonnier
                q_ = bpy.data.lights.new('atelier', 'AREA')
                q_.energy, q_.size = 34, .8
                ob = bpy.data.objects.new('atelier', q_)
                ob.location = (s[2] - .06, s[0] * .3, s[1] + .84)
                ob.rotation_euler = (0, -.75, 0)                      # tournée vers la planche
                sc.collection.objects.link(ob)
                lampe.append(ob)
        elif v == 'o':                                                # portières ouvertes de l'intérieur : garniture avant vue du siège passager
            s = c['sieges'][0]
            cam.data.type, cam.data.lens, cam.data.clip_start = 'PERSP', 20, .01
            cam.location = (s[2] + .02, -.30, s[1] + .42)
            D = Vector((.12, 1, -.32))
            q_ = bpy.data.lights.new('coupe', 'AREA')
            q_.energy, q_.size = 14, .5
            ob = bpy.data.objects.new('coupe', q_)
            ob.location, ob.rotation_euler = (s[2] + .1, -.25, s[1] + .62), (1.2, 0, 0)
            sc.collection.objects.link(ob)
        elif v in 'hsbd':                                               # coupes de l'habitacle : de dessus, de profil dans l'axe, d'ensemble depuis la banquette, pieds du conducteur
            s = c['sieges'][0]
            if 'volant' not in E.pivots:
                continue
            for k_, (x_, y_, z_, w_) in enumerate(((.0, .90, .25, 30), (.0, .55, .75, 12))):
                q_ = bpy.data.lights.new('coupe', 'AREA')
                q_.energy, q_.size = w_, .9 if not k_ else .4
                ob = bpy.data.objects.new('coupe', q_)
                ob.location = (s[2] + z_ - .3, x_, s[1] + y_ - .1)
                sc.collection.objects.link(ob)
            cam.data.clip_start = .01
            if v in 'hs':
                cam.data.type, cam.data.ortho_scale = 'ORTHO', 2.3
                D = Vector((0, 0, -1)) if v == 'h' else Vector((0, 1, 0))
                cam.location = (s[2] + .15, 0, s[1] + .62 + 9) if v == 'h' else (s[2] + .15, -9 - .02, s[1] + .15)
                cam.data.clip_start = 9
            else:
                cam.data.type, cam.data.lens = 'PERSP', 15 if v == 'b' else 20
                cam.location = (s[2] - .50, 0, s[1] + .62) if v == 'b' else (s[2] + .12, s[0] - .30, s[1] + .22)
                D = Vector((1, .06, -.42)) if v == 'b' else Vector((1, .32, -.62))
        elif v in 'xy':                                                # moitié arrière : coupe dans l'axe ; banquette et cloison du coffre vues des places avant
            s = c['sieges'][0]
            for x_ in (s[2] - .5, s[2] - 1.3, a[0] + .5):
                q_ = bpy.data.lights.new('coupe', 'AREA')
                q_.energy, q_.size = 14, .5
                ob = bpy.data.objects.new('coupe', q_)
                ob.location = (x_, -.10 if v == 'x' else 0, s[1] + .60)
                sc.collection.objects.link(ob)
            if v == 'x':
                cam.data.type, cam.data.ortho_scale, cam.data.clip_start = 'ORTHO', s[2] + .5 - a[0], 9
                cam.location = ((s[2] + .4 + a[0]) / 2, -9.02, s[1] + .20)
                D = Vector((0, 1, 0))
            else:
                cam.data.type, cam.data.lens, cam.data.clip_start = 'PERSP', 15, .01
                cam.location = (s[2] + .22, 0, s[1] + (.66 if s[1] < .7 else .50))
                D = Vector((-1, 0, -.36))
        elif v in 'qu':                                                # portières gauches vues de face, de l'intérieur : avant, arrière ; la coupe passe devant les sièges
            n_ = 'porte_avg' if v == 'q' else 'porte_arg'
            if n_ not in E.L:
                continue
            import garnissage
            lo, hi = garnissage.etendue(E, n_)
            q_ = bpy.data.lights.new('coupe', 'AREA')
            q_.energy, q_.size = 16, .7
            ob = bpy.data.objects.new('coupe', q_)
            ob.location, ob.rotation_euler = ((lo[2] + hi[2]) / 2 + .25, 0, c['sieges'][0][1] + .75), (.95, 0, 0)
            sc.collection.objects.link(ob)
            cam.data.type, cam.data.ortho_scale, cam.data.clip_start = 'ORTHO', 1.36, 5
            cam.location = ((lo[2] + hi[2]) / 2, min(c['sieges'][0][0] + .27, hi[0] - .24) - 5, (lo[1] + c['sieges'][0][1] + .52) / 2)
            D = Vector((0, 1, 0))
        elif v in 'fgr':                                                # à hauteur d'homme, tout près : face avant, face arrière, flanc et roue arrière
            cam.data.type, cam.data.lens = 'PERSP', 34 if v != 'r' else 42
            cam.location = {'f': (b[0] + 2.1, 1.5, 1.45), 'g': (a[0] - 2.1, 1.5, 1.45), 'r': (-.3, b[1] + 2.3, 1.25)}[v]
            D = Vector({'f': (b[0] - .6, .25, .72), 'g': (a[0] + .6, .25, .72), 'r': (a[0] * .55, b[1] * .8, .65)}[v]) - cam.location
        elif v == 'l':                                                # l'emblème de près
            if 'logo' not in E.pivots:
                continue
            x, y, z = E.pivots['logo']
            cam.data.type, cam.data.lens = 'PERSP', 60
            cam.location = (z + .10, x + .75, y + .10) if emblemes.MARQUES[c['id']][2] == 'cote' else (z + .95, .28, y + .12)
            D = Vector((z, x, y)) - cam.location
        elif v == 'p':
            cam.data.type, cam.data.ortho_scale = 'ORTHO', (b[0] - a[0]) * 1.03
            D = Vector((0, -1, 0))
            cam.location = Vector(ctr) - D * 60
        else:
            cam.data.type, cam.data.lens = 'PERSP', 60
            D = -Vector(vues[v]).normalized()
            cam.location = Vector(ctr) - D * d * 1.85
        cam.rotation_euler = D.to_track_quat('-Z', 'Y').to_euler()
        sc.render.resolution_x, sc.render.resolution_y = int(option('--large', '800')), int(int(option('--large', '800')) * .56)
        sc.render.filepath = os.path.abspath('%s/%s_%s.png' % (dossier, c['id'], v))
        bpy.ops.render.render(write_still=True)


def trous(E, c):
    """Cherche les trous : des rayons partent de l'extérieur ; toucher d'abord une face à l'envers, c'est voir l'intérieur de la tôle. Rend les endroits, par grappes de 15 cm."""
    V_, F, mt, d = [], [], [], 0
    for nom, (S, T, m, U) in triangles(E, 0).items():
        if PIECES[nom] >= 17:
            continue
        V_.append(S)
        F.append(T + d)
        mt.append(m)
        d += len(S)
    P, F, mt = np.concatenate(V_), np.concatenate(F), np.concatenate(mt)
    arbre = BVHTree.FromPolygons(P.tolist(), F.tolist())
    a, b = P.min(0), P.max(0)
    ctr, R = (a + b) / 2, float(np.linalg.norm(b - a))
    N = np.cross(P[F[:, 1]] - P[F[:, 0]], P[F[:, 2]] - P[F[:, 0]])
    rng, G, n = np.random.default_rng(1), {}, 0
    peint = (MATIERES.index('peinture'), MATIERES.index('peinture2'), MATIERES.index('garniture'))
    for _ in range(int(option('--rayons', '24000'))):
        u = rng.normal(size=3)
        u[1] = abs(u[1]) * .7 + .05
        u /= np.linalg.norm(u)
        o = a + (b - a) * rng.random(3) + u * R
        h = arbre.ray_cast(o.tolist(), (-u).tolist())
        if h[0] is None:
            continue
        n += 1
        if np.dot(N[h[2]], u) < -1e-9 and mt[h[2]] in peint:
            k = tuple(int(round(x / .15)) for x in h[0])
            G.setdefault(k, []).append(1)
    G = sorted(G.items(), key=lambda g: -len(g[1]))
    tot = sum(len(g[1]) for g in G)
    print('%-24s trous %.2f %%  ' % (c['id'], 100 * tot / max(1, n)) + '  '.join('%+.2f %.2f %+.2f ×%d' % (*[x * .15 for x in k], len(v)) for k, v in G[:6]), flush=True)


def principal():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    seules, n = option('--seules'), int(option('--processus', '1'))
    R = recettes()
    L = [c for c in catalogue() if not seules or c['id'] in seules.split(',')]
    manque = [c['id'] for c in L if c['id'] not in R]
    if option('--cadrans'):
        return noter_cadrans(option('--cadrans'), {c['id']: cadrans(R[c['id']][0](c)) for c in L if c['id'] in R})
    if manque:
        sys.exit('sans recette : ' + ' '.join(manque))
    n = min(n, len(L))
    if n > 1:
        d = tempfile.mkdtemp()
        base = [sys.executable, os.path.abspath(__file__)] if 'python' in os.path.basename(sys.executable) else [bpy.app.binary_path, '-b', '-P', os.path.abspath(__file__)]
        reste = [a for a in sys.argv if a in ('--trous', '--sans-logos')] + [a for k in ('--rayons', '--planche', '--vues', '--large', '--niveau', '--age', '--sale', '--tourne', '--conduite', '--ouvrir') if option(k) for a in (k, option(k))]
        Q = [subprocess.Popen(base + ['--', '--seules', ','.join(c['id'] for c in L[i::n]), '--blocs', '%s/%d' % (d, i)] + reste) for i in range(n)]
        if any([q.wait() for q in Q]):
            sys.exit('un processus de fabrication a échoué')
        X = {}
        for i in range(n):
            with open('%s/%d' % (d, i), 'rb') as f:
                X.update(pickle.load(f))
        if option('--sortie'):
            ecrire(option('--sortie'), [X[c['id']] for c in L if c['id'] in X])
        return
    blocs, rate = {}, []
    for c in L:
        try:
            if '--trous' in sys.argv:
                E = R[c['id']][0](c)
                E.couleurs, E.second, E.motif = R[c['id']][1:]
                finir(E, c)
                trous(E, c)
                continue
            if option('--planche') and not option('--sortie') and '--tout' not in sys.argv:
                E = R[c['id']][0](c)
                E.couleurs, E.second, E.motif = R[c['id']][1:]
                finir(E, c)
                N = triangles(E, 0)
                P = {}
                blocs[c['id']] = b''
            else:
                E, P = modele(c, R[c['id']])
                blocs[c['id']] = emballer(E, c, P)
                N = None
            nt = [sum(len(T) for _, T, _, _ in triangles(E, k).values()) for k in range(3)] if N else [sum(len(q[k][1]) for q in P.values() if q[k]) for k in range(3)]
            Z = np.concatenate([S for nm, (S, _, _, _) in (N or triangles(E, 1)).items() if PIECES[nm] < 20])
            t = Z.max(0) - Z.min(0)
            print('%-24s %6d %6d %6d triangles %6d Ko  %.2f × %.2f × %.2f m (cotes %.2f × %.2f × %.2f)' % (c['id'], *nt, len(blocs[c['id']]) // 1024, t[2], t[0], Z[:, 1].max(), *c['dim']), flush=True)
            if option('--planche'):
                planche(E, c, P, option('--planche'))
        except Exception as e:
            rate.append(c['id'])
            print('ÉCHEC', c['id'], repr(e), traceback.format_exc().splitlines()[-3].strip(), flush=True)
    if option('--blocs'):
        with open(option('--blocs'), 'wb') as f:
            pickle.dump(blocs, f)
    elif option('--sortie'):
        ecrire(option('--sortie'), [blocs[c['id']] for c in L if c['id'] in blocs])
    if rate:
        print('en échec :', ' '.join(rate))


if __name__ == '__main__':
    principal()
