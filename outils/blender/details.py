# Accastillage des véhicules, posé après coup sur la vraie surface par lancer de rayon : visserie, soudures, joints de tôle, outils de bord, bouchons, plaques, inscriptions, habitacle.
# Les textes de service sont DÉCLARÉS (vraisemblables pour 1987, sans marque ni immatriculation réelle).
import math

import equipement as q
import habitacles
import numpy as np
from mathutils.bvhtree import BVHTree
from tole import MATIERES, V, triangles

LOIN = 60.0
HAUT = V(0, 1, 0)


class Surface:
    """Surface extérieure du véhicule à l'instant de l'appel ; chaque impact dit aussi sur quelle pièce poser le détail (il part avec la portière)."""
    def __init__(s, E, pieces=None):
        s.E, s.noms, S, T, d = E, [], [], [], 0
        for nom, (P, F, mt, _) in triangles(E, 1).items():
            if nom.startswith(('roue', 'galet', 'barb', 'poul', 'mail', 'volant', 'interieur', 'rotor', 'anti', 'helice', 'a_', 'b_', 'fourche')) or (pieces and nom not in pieces):
                continue
            S.append(P)
            T += (F + d).tolist()
            s.noms += ['v_' if MATIERES[k] == 'verre' else nom for k in mt]      # rien ne se visse sur du verre
            d += len(P)
        P = np.concatenate(S)
        s.a, s.b = P.min(0), P.max(0)
        s.arbre = BVHTree.FromPolygons(P.tolist(), T)

    def rayon(s, o, d):
        p, n, i, _ = s.arbre.ray_cast(tuple(o), tuple(d), 2 * LOIN)
        if p is None:
            return None
        n = V(*n)
        return V(*p), (n if np.dot(n, d) < 0 else -n), s.noms[i]

    def flanc(s, sg, y, z):
        return s.rayon((sg * LOIN, y, z), (-sg, 0, 0))

    def dessus(s, x, z):
        return s.rayon((x, LOIN, z), (0, -1, 0))

    def bout(s, sg, x, y):
        return s.rayon((x, y, sg * LOIN), (0, 0, -sg))

    def plat(s, h, r=.06, tol=.90):
        """L'endroit est-il une tôle à peu près plane, du même tenant, et pas une vitre ?"""
        if h is None or h[2].startswith(('v_', 'ph', 'fe')):
            return False
        p, n, nom = h
        u = np.cross(HAUT if abs(n[1]) < .9 else V(0, 0, 1), n)
        u /= np.linalg.norm(u)
        v = np.cross(n, u)
        for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            g = s.rayon(p + (u * a + v * b) * r + n * .15, -n)
            if g is None or g[2] != nom or np.dot(g[1], n) < tol or abs(np.dot(g[0] - p, n)) > .10 * r + .012:
                return False
        return True

    def repere(s, h):
        p, n, _ = h
        u = np.cross(HAUT if abs(n[1]) < .95 else V(0, 0, 1), n)
        u /= np.linalg.norm(u)
        return p, n, u, np.cross(n, u)

    def texte(s, mot, h, taille, mat='marquage', niv=0, tourne=0.0, ep=.0025, haut=None):
        """Lettres épousant la tôle : chaque sommet est projeté sur la surface."""
        if h is None:
            return False
        p, n, u, v = s.repere(h)
        if haut is not None:
            v = V(*haut) - n * np.dot(haut, n)
            v /= np.linalg.norm(v)
            u = np.cross(v, n)
        if tourne:
            u, v = u * math.cos(tourne) + v * math.sin(tourne), v * math.cos(tourne) - u * math.sin(tourne)
        l = .62 * taille * max(len(x) for x in mot.split('\n'))
        if not s.plat(h, max(.03, min(l * .5, .5)), .8) or l * .5 > .5 and not all(s.colle(p, n, u * a) for a in (l * .5, -l * .5)):
            return False
        for a in np.linspace(-l * .5, l * .5, max(5, int(l / .03))):  # toute la ligne sur une même tôle : ni optique, ni barreau, ni joint sous les lettres
            for b in (-taille * .55, 0, taille * .55):
                g = s.rayon(p + u * a + v * b + n * .15, -n)
                if g is None or g[2] != h[2] or np.dot(g[1], n) < .75 or abs(np.dot(g[0] - p, n)) > .012 + .12 * abs(a):
                    return False
        q.texte(s.E, mot, p, u, v, taille, mat, niv, h[2])
        return True

    def colle(s, p, n, d):
        g = s.rayon(p + d + n * .2, -n)
        return g is not None and abs(np.dot(g[0] - p, n)) < .09 and np.dot(g[1], n) > .85

    def ligne(s, P, D, r=.004, mat='chassis', niv=0, n=4, pas=.12, ecart=.0, net=False):
        """Joint, soudure ou bourrelet : le tracé P est projeté selon D ; il s'interrompt là où la tôle manque."""
        P = [V(*p) for p in P]
        L = []
        for a, b in zip(P, P[1:]):
            k = max(1, int(np.linalg.norm(b - a) / pas))
            L += [a + (b - a) * i / k for i in range(k)]
        L.append(P[-1])
        D = V(*D) if not callable(D) else D
        lot, nom = [], None
        def vide():
            if len(lot) > 1:
                s.E.p(nom, mat, niv).tube(lot, r, n, bouts=False)
        for x in L:
            d = D(x) if callable(D) else D
            h = s.rayon(x - d * LOIN, d)
            if net and h is not None and lot:                         # le tracé ne saute pas du fuselage à la dérive ni à une entrée d'air
                a, b = h[0] - lot[-1], x - x0_
                if np.linalg.norm(a) > 1.35 * np.linalg.norm(b) + .01 or np.dot(h[1], n0_) < .80:
                    vide()
                    lot = []
            if h is not None:
                x0_, n0_ = x, h[1]
            if h is None or h[2].startswith(('v_', 'ph', 'fe')) or (lot and (h[2] != nom or np.linalg.norm(h[0] - lot[-1]) > 3.2 * pas)):
                vide()
                lot = []
            if h is None or h[2].startswith(('v_', 'ph', 'fe')):
                continue
            nom = h[2]
            lot.append(h[0] + h[1] * ecart)
        vide()

    def vis(s, h, r=.009, mat='peinture', cotes=6, e=.6):
        if h is None or h[2].startswith(('v_', 'ph', 'fe')):
            return
        p, n, nom = h
        s.E.p(nom, mat, 0).tour(p, p + n, [(0, r), (r * e, r * .92), (r * e, 0)] if cotes == 6 else [(0, r), (r * e * .8, r * .7), (r * e, 0)], cotes)

    def rangee(s, a, b, k, D, **o):
        a, b, D = V(*a), V(*b), V(*D)
        for i in range(k):
            s.vis(s.rayon(a + (b - a) * i / max(1, k - 1) - D * LOIN, D), **o)

    def panneau(s, h, l, H, r=.02, vis=0, mat='peinture', joint='chassis', ep=.006, charniere=False):
        """Trappe rapportée : tôle, joint sombre, vis ou charnière."""
        if h is None or not s.plat(h, max(l, H) * .5, .85):
            return False
        p, n, u, v = s.repere(h)
        M = np.stack([u, v, n], 1)
        E = s.E
        E.p(h[2], joint, 0).boite(p, (l + .008, H + .008, ep), .001, tourne=M)
        E.m(mat, 0).boite(p + n * ep * .5, (l, H, ep), .002, tourne=M)
        for i in range(vis):
            a, b = [(-1, -1), (1, -1), (1, 1), (-1, 1), (0, -1), (0, 1), (-1, 0), (1, 0)][i]
            E.m('acier', 0).tour(p + n * ep + u * a * (l / 2 - .014) + v * b * (H / 2 - .014), p + n * 9, [(0, .005), (.002, .004), (.002, 0)], 6)
        if charniere:
            E.m(mat, 0).cyl(p - u * l * .4 + v * H * .5 + n * ep, p + u * l * .4 + v * H * .5 + n * ep, .006, n=6)
        return True

    def etiquette(s, mot, h, l, H, fond='acier', encre='chassis'):
        """Plaque signalétique rivetée."""
        if h is None or not s.plat(h, max(l, H) * .5, .85):
            return False
        p, n, u, v = s.repere(h)
        E = s.E
        E.p(h[2], fond, 0).boite(p, (l, H, .004), .001, tourne=np.stack([u, v, n], 1))
        L = mot.split('\n')
        for i, m in enumerate(L):
            e = min(H / len(L) * .55, l / max(1, len(m)) * 1.35)
            q.texte(E, m, p + n * .0026 + v * H * (.5 - (i + .5) / len(L)), u, v, e, encre, 0, h[2])
        return True


# --- textes de service ---
def langue(i, c):
    """Portugais (Angola, Moçambique) pour tout ce qui y roule, soviétique compris ; anglais pour l'Afrique du Sud, ses voisins et le matériel britannique ou américain."""
    if i.startswith(('olifant', 'ratel', 'eland', 'casspir', 'samil', 'g5', 'buggy', 'cheetah', 'impala', 'mirage', 'land_rover', 'police_land', 'ambulance_land', 'jeep', 'trailer', 'patrol_min', 'fishing', 'recovery', 'dump', 'bulldozer', 'toyota', 'datsun', 'nissan', 'vip', 'c130', 'honda', 'yamaha')):
        return 'en'
    return 'pt'


MOTS = {
    'en': dict(essence='PETROL', gazole='DIESEL', huile='OIL', pression='%d KPA', levage='LIFT', danger='DANGER', marche='NO STEP', secours='FIRST AID', terre='EARTH', charge='MAX %d KG', extincteur='FIRE EXTINGUISHER', eau='WATER', sortie='EMERGENCY EXIT', places='45 SEATS', tare='TARE %d KG\nPAYLOAD %d KG'),
    'pt': dict(essence='GASOLINA', gazole='GASÓLEO', huile='ÓLEO', pression='%.1f BAR', levage='ELEVAR', danger='PERIGO', marche='NÃO PISAR', secours='SOCORRO', terre='TERRA', charge='CARGA %d KG', extincteur='EXTINTOR', eau='ÁGUA', sortie='SAÍDA DE EMERGÊNCIA', places='45 LUGARES SENTADOS', tare='TARA %d KG\nCARGA %d KG'),
}
MODELES = {'peugeot_504_pickup': '504', 'taxi_peugeot_504': '504 GL', 'ambulance_peugeot_504': '504', 'police_peugeot_504': '504 GL', 'taxi_peugeot_505': '505 GR', 'taxi_corolla_e70': 'COROLLA', 'peugeot_404': '404', 'renault_12': 'R 12 TL', 'datsun_120y': '120 Y', 'vip_mercedes_w123': '280 E',
           'vw_beetle': '1300', 'renault_4_f6': 'R 4 F6', 'citroen_2cv_van': 'AK 400', 'vw_combi_t2': '1600', 'gbaka_hiace': 'HI-ACE', 'nissan_urvan': 'URVAN', 'mazda_e2000': 'E 2000', 'peugeot_j9': 'J9', 'peugeot_j7': 'J7', 'renault_estafette': 'ESTAFETTE', 'gbaka_mb508d': '508 D', 'police_van_mb508d': '508 D',
           'bus_mb_o303': 'O 303', 'bus_ikarus_260': '260', 'bus_saviem_sc10': 'SC 10', 'bus_mb_of1113': 'OF 1113', 'land_rover_s3': 'SERIES III', 'police_landrover': 'SERIES III', 'ambulance_landrover': 'SERIES III', 'toyota_landcruiser_j40': 'LAND CRUISER', 'nissan_patrol_160': 'PATROL', 'jeep_cj7': 'CJ-7',
           'jeep_wrangler_yj': 'WRANGLER', 'lada_niva': 'NIVA 4X4', 'mercedes_g_w460': '300 GD', 'mitsubishi_pajero_mk1': 'PAJERO', 'toyota_technical': 'HILUX', 'mercedes_1113': '1113', 'berliet_glr': 'GLR', 'kamaz_5320': 'KAMAZ', 'zil_130': 'ZIL-130', 'fuel_tanker_truck': '1113', 'firetruck_mb': '1113',
           'ural_4320': 'URAL', 'gaz_66': 'GAZ-66', 'samil_20': 'SAMIL 20', 'samil_50': 'SAMIL 50', 'unimog_u1300': 'U 1300 L', 'ambulance_uaz452': 'UAZ', 'uaz_469': 'UAZ'}
MILITAIRE = ('TroopTruck', 'MilitaryUtility', 'MLRS', 'APC', 'IFV', 'MRAP', 'ArmoredCar', 'Tank', 'SPAAG', 'Howitzer', 'AntiAir', 'Mortar', 'Buggy', 'Technical')



def civil(c):
    """Véhicule sans livrée militaire : ni gros texte ni nom de modèle peint, seulement l'emblème de la marque."""
    return c['id'] in ('buggy_vw_sand', 'quad_honda_trx350') or c['id'] not in ('trailer_m105_tarp', 'ural_sidecar') and c['genre'] not in ('avion', 'helico', 'affut') and c['categorie'] not in MILITAIRE + ('Corvette', 'MissileBoat', 'FastBoat', 'LandingCraft')


def roulant(E, c, S, m):
    """Voitures, camions, bus : bouchon, monogrammes, pressions, plaque constructeur, vis, crochets, balais."""
    L, l, h = c['dim']
    i, mil = c['id'], c['categorie'] in MILITAIRE
    lourd = h > 2.3 or 'Truck' in c['categorie'] or 'Bus' in c['categorie']
    zav = (sum(c['essieux']) / max(1, len(c['essieux']))) + c['avant']
    zar = zav - L
    z = c['z']
    R = c['rayon']
    # bouchon ou trappe à carburant, côté droit, derrière l'habitacle
    if not lourd:
        for zz in (z[-1] - R - .16, z[-1] + R + .14, z[-1] - R - .05):
            H = S.flanc(-1, .78 * h * .62 + .18, zz)
            if S.plat(H, .07):
                p, n, u, v = S.repere(H)
                S.panneau(H, .15, .15, vis=0, charniere=False)
                E.p(H[2], 'chrome', 0).tour(p + n * .008, p + n, [(0, .022), (.006, .020), (.007, 0)], 14)
                S.texte(m['gazole' if c['carburant'] == 'diesel' else 'essence'], S.flanc(-1, H[0][1] - .115, zz), .016, 'peinture2' if E.second > 0x808080 else 'chassis')
                break
    # monogrammes chromés : arrière et ailes avant
    if i in MODELES:
        t = MODELES[i]
        k = .040 if not lourd else .075
        for y in np.linspace(h * .55, h * .36, 9):
            if S.texte(t, S.bout(-1, -.25 * l if not lourd else 0, y), k, 'chrome' if not mil else 'marquage', 0, ep=.004):
                break
        for sg in (1, -1):
            for zz, y in ((z[0] - R - .20, h * .50), (z[0] - R - .24, h * .42), (z[0] - R - .30, h * .36), (z[0], R * 2 + .22)):
                if S.texte(t, S.flanc(sg, y, zz), k * .7, 'chrome' if not mil else 'marquage', 0, ep=.003):
                    break
        for y in np.linspace(h * .60, h * .30, 9):
            if lourd and ('bus' in i or 'kamaz' in i) and S.texte(t, S.bout(1, 0, y), k * 1.2, 'chrome', 0, ep=.004):
                break
    # pressions au-dessus des roues ; charge utile et tare sur les portières des utilitaires
    p = (2.0 if not lourd else 5.5) if i not in ('gaz_66', 'ural_4320') else 3.2
    mp = m['pression'] % (p * 100 if '%d' in m['pression'] else p)
    if lourd or mil or 'Van' in c['categorie'] or c['categorie'] == '4x4':
        for zz in z:
            for sg in (1, -1):
                for y in (2 * R + .16, 2 * R + .24, 2 * R + .10):
                    if S.texte(mp, S.flanc(sg, y, zz), .030 if lourd else .020, 'marquage' if sum(E.couleurs[0] >> k & 255 for k in (0, 8, 16)) < 400 else 'chassis'):
                        break
    if lourd or 'Van' in c['categorie']:
        q_ = int(round(c['masse'] * .45 / 100) * 100)
        for y in (h * .30, h * .36, h * .27):
            if S.texte(m['tare'] % (c['masse'], q_), S.flanc(1, y, z[0] - R - .55), .034 if lourd else .026, 'marquage' if sum(E.couleurs[0] >> k & 255 for k in (0, 8, 16)) < 400 else 'chassis'):
                break
    if mil:                                                           # immatriculation d'unité, triangle de convoi, croix de position
        num = '%02d %s %03d' % (sum(map(ord, i)) % 90 + 10, {'en': 'R', 'pt': 'FA'}[langue(i, c)], sum(map(ord, i)) * 7 % 900 + 100)
        for y in np.linspace(.50, 1.0, 14):
            if any(S.texte(num, S.bout(1, x_ * l, y), .045, 'marquage', 1) for x_ in (-.31, .31, -.22)):
                break
        for y in np.linspace(h * .55, .6, 10):
            if S.texte(num, S.bout(-1, .20 * l, y), .055, 'marquage', 1):
                break
    # plaque constructeur, vis de pare-chocs et de calandre, crochets
    for y in np.linspace(h * .52, h * .40, 5):
        if S.etiquette('TYPE %s\nNo 87-%05d\n%d KG' % (MODELES.get(i, i[:8].upper().replace('_', '-')), sum(map(ord, i)) * 37 % 99999, c['masse']), S.flanc(-1, y, z[0] - R - .28), .11, .065):
            break
    if lourd or mil or c['categorie'] == '4x4':
        for x in (.32 * l, .25 * l, -.25 * l, -.32 * l):
            S.vis(S.bout(1, x, .62 if not lourd else .72), .013, 'acier')
        for x in (.28 * l, -.28 * l):
            H = S.bout(1, x, .50 if not lourd else .60)
            if H is not None and H[0][2] > zav - .5:
                crochet(E, H)
        for zz in np.arange(zar + .4, z[0] - R - .1, .22 if lourd else .3):
            for sg in (1, -1):
                S.vis(S.flanc(sg, h * .335, zz), .0055, 'peinture', 8, .5)
    # joints verticaux et bas de caisse
    if 'Bus' in c['categorie'] or 'Van' in c['categorie'] or c['categorie'] in ('Gbaka', 'Ambulance', 'FireTruck'):
        for zz in np.arange(zar + 1.0, z[0] - R, 1.15):
            for sg in (1, -1):
                S.ligne([(0, .35, zz), (0, h * .55, zz)], (-sg, 0, 0), .0032)
    if 'Bus' in c['categorie']:
        for k, zz in enumerate(np.arange(z[-1] + R + .5, z[0] - R - .9, 1.05)):       # soutes, rivets de bavolet
            for sg in (1, -1):
                S.panneau(S.flanc(sg, .72, zz), .92, .42, vis=4, charniere=True)
        for zz in np.arange(zar + .3, zav - .4, .16):
            for sg in (1, -1):
                S.vis(S.flanc(sg, h * .455, zz), .005, 'peinture', 6, .4)
        S.texte(m['sortie'], S.flanc(1, h * .50, 0), .05, 'feu_rouge')
        S.texte(m['places'], S.flanc(-1, h * .36, z[0] - R - .6), .04, 'chassis')


def crochet(E, h):
    p, n, nom = h
    E.p(nom, 'acier', 0).boite(p + n * .012, (.07, .09, .024), .004)
    E.tube([p + n * .02 + (0, .02, 0), p + n * .075 + (0, .025, 0), p + n * .10 - (0, .01, 0), p + n * .075 - (0, .045, 0), p + n * .045 - (0, .04, 0)], [.013, .013, .012, .011, .007], 7)


def pelle(E, S, h, long=.95, hache=False):
    """Outil de bord sanglé à plat sur la surface h, manche selon l'axe z."""
    if h is None or not S.plat(h, .12, .85):
        return
    p, n, nom = h
    d = V(0, 0, 1) - n * n[2]
    d /= np.linalg.norm(d)
    u = np.cross(d, n)
    o = p + n * .03
    E.p(nom, 'bois', 0).tube([o - d * long * .5, o, o + d * long * .28], .016, 7)
    M = np.stack([u, n, d], 1)
    if hache:
        E.m('acier', 0).boite(o + d * long * .30 + u * .045, (.15, .022, .07), .008, tourne=M)
    else:
        G = [[o + d * (long * (.26 + .26 * t)) + u * a * (.095 - .03 * t ** 3) + n * (.018 * a * a - .01) for a in (-1, -.5, 0, .5, 1)] for t in np.linspace(0, 1, 6)]
        E.m('acier', 0).nappe(G, ref=p - n)
        E.doublure(G, .003, p - n, 'acier')
        E.m('bois', 0).tube([o - d * long * .5 + u * .05, o - d * long * .5 - u * .05], .014, 6)
    for t in (-.32, .12):
        E.m('chassis', 0).boite(o + d * long * t - n * .008, (.06, .05, .03), .004, tourne=M)
        E.m('acier', 0).boite(o + d * long * t + n * .02, (.05, .004, .022), .001, tourne=M)


def cable(E, S, P, D=(0, -1, 0), r=.014):
    """Élingue d'acier : toron posé sur la tôle, œillets aux bouts."""
    D = V(*D)
    L = [h for h in (S.rayon(V(*p) - D * LOIN, D) for p in P) if h]
    if len(L) < 3:
        return
    Q = [h[0] + h[1] * r for h in L]
    F = [Q[0]]
    for a, b in zip(Q, Q[1:]):
        k = max(1, int(np.linalg.norm(b - a) / .12))
        F += [a + (b - a) * j / k for j in range(1, k + 1)]
    E.p('caisse', 'acier', 0).tube(F, r, 7)
    for a, b in ((F[0], F[1]), (F[-1], F[-2])):
        d = (a - b) / np.linalg.norm(a - b)
        w = np.cross(d, V(0, 1, 0))
        w /= max(1e-6, np.linalg.norm(w))
        E.tube([a + d * (.05 - .05 * math.cos(t)) + w * .04 * math.sin(t) for t in np.linspace(0, 2 * math.pi, 14, endpoint=False)], r * .8, 6, ferme=True)
        E.cyl(b - d * .06, a, r * 1.5, n=8)


def jerrican(E, p, tourne=0, mat='peinture', nom='caisse'):
    x, y, z = p
    M = q.ry(tourne)
    f = lambda *a: V(x, y, z) + M @ V(*a)
    E.p(nom, mat, 0).boite(f(0, .22, 0), (.165, .44, .34), .025, tourne=M)
    for sg in (1, -1):
        for a in ((.16, .13), (.16, -.13), (-.16, .13), (-.16, -.13)):
            E.tube([f(sg * .084, .22, 0), f(sg * .084, .22 + a[0], a[1])], .008, 4)
    for k in (-.045, 0, .045):
        E.tube([f(k, .435, -.10), f(k, .475, -.08), f(k, .475, .04), f(k, .435, .06)], .009, 5)
    E.m('acier', 0).cyl(f(0, .43, .12), f(0, .475, .15), .026, n=10)
    E.m('chassis', 0).boite(f(0, .06, 0), (.19, .02, .37), .002, tourne=M)
    E.boite(f(0, .30, 0), (.172, .025, .348), .002, tourne=M)


def blinde(E, c, S, m):
    """Blindés : cordons de soudure, boulons, poignées, outils, câble, jerricans, garde-phares, pots, caisses, marquages."""
    L, l, h = c['dim']
    ess = c['essieux']
    zav = sum(ess) / len(ess) + c['avant']
    zar = zav - L
    ch = c['genre'] == 'chenilles'
    X = l / 2
    # soudures aux angles vifs de la caisse : le long des ruptures de pente
    for sg in (1, -1):
        for t in (.30, .62, .90):
            y0 = None
            for y in np.arange(h * .30, h * .92, .02):
                g = S.flanc(sg, y, zar + L * t)
                if g and y0 is not None and np.dot(g[1], y0[1]) < .93 and g[2] == y0[2] == 'caisse':
                    S.ligne([(0, y, zar + .3), (0, y, zav - .8)], (-sg, 0, 0), .0085, 'peinture', 0, 5, .16)
                    break
                y0 = g
        for t in (.22, .5, .78):
            S.ligne([(0, h * .32, zar + L * t), (0, h * .80, zar + L * t)], (-sg, 0, 0), .0075, 'peinture', 0, 5, .10)
    for z in (zar + L * .3, zav - L * .28):
        S.ligne([(-X, 0, z), (X, 0, z)], (0, -1, 0), .008, 'peinture', 0, 5, .14)
    # boulonnerie : plage arrière, glacis, anneau de tourelle
    for z in np.linspace(zar + .25, zar + 1.6, 4):
        S.rangee((-X * .62, 0, z), (X * .62, 0, z), 9, (0, -1, 0), r=.014, mat='peinture')
    S.rangee((-X * .55, 0, zav - .75), (X * .55, 0, zav - .75), 8, (0, -1, 0), r=.013, mat='peinture')
    for y in (h * .30, h * .36):
        S.rangee((-X * .5, y, 0), (X * .5, y, 0), 9, (0, 0, -1), r=.013, mat='peinture')
        S.rangee((-X * .5, y, 0), (X * .5, y, 0), 9, (0, 0, 1), r=.013, mat='peinture')
    if 'tourelle' in E.pivots:
        o = E.pivots['tourelle']
        for k in range(28):
            a = 2 * math.pi * k / 28
            S.vis(S.dessus(o[0] + 1.02 * X * .72 * math.sin(a), o[2] + 1.02 * X * .72 * math.cos(a)), .011, 'peinture')
        for sg in (1, -1):                                            # poignées de montée, soudures de moulage, paniers
            for dz in (-.5, .15):
                H = S.flanc(sg, o[1] + .32, o[2] + dz)
                if S.plat(H, .10, .8):
                    p, n, u, v = S.repere(H)
                    E.p(H[2], 'peinture', 0).tube([p - u * .11, p - u * .11 + n * .05, p + u * .11 + n * .05, p + u * .11], .009, 6)
        H = S.bout(-1, 0, o[1] + .30)
        if H is not None and H[2] == 'tourelle':
            p = H[0]
            E.p('tourelle', 'chassis', 0)
            for y in (-.12, .02, .16):
                E.tube([p + (-.55, y, -.02), p + (-.55, y, -.34), p + (.55, y, -.34), p + (.55, y, -.02)], .009, 5)
            for x in np.linspace(-.55, .55, 6):
                E.tube([p + (x, -.12, -.34), p + (x, .16, -.34)], .007, 5)
            E.m('bache', 0).tour(p + (-.42, .02, -.18), p + (9, .02, -.18), [(0, 0), (.01, .10), (.40, .11), (.80, .10), (.82, 0)], 12)
            E.m('garniture', 0).boite(p + (.10, -.06, -.17), (.42, .16, .24), .05)
    # plage arrière : grilles d'aération sur châssis, bouchons ; flancs : pelle, hache, masse, barre à mine
    for sg, hache in ((1, False), (-1, True)):
        for x in (X - .16, X - .26, X * .55):
            H = S.dessus(sg * x, zav - L * .40)
            if S.plat(H, .12, .85):
                pelle(E, S, H, 1.0, hache)
                break
    if ch:
        cable(E, S, [(X * .70, 0, z) for z in np.linspace(zar + .45, zav - 1.5, 7)])
    for sg in (1, -1):
        for z in (zar + .9, zar + 1.5):
            H = S.dessus(sg * X * .30, z)
            if S.plat(H, .11, .9):
                E.p(H[2], 'peinture', 0).tour(H[0], H[0] + H[1], [(0, .085), (.022, .085), (.028, .07), (.030, 0)], 18)
                E.boite(H[0] + H[1] * .036, (.12, .014, .022), .004)
                if z < zar + 1:
                    S.texte(m['gazole' if c['carburant'] == 'diesel' else 'essence'] if sg > 0 else m['huile'], S.dessus(sg * X * .30, z + .15), .032, 'marquage')
    # jerricans sur le flanc arrière, garde-phares, crochets
    if not ch:
        for sg in (1, -1):
            H = S.bout(-1, sg * X * .55, h * .42)
            if S.plat(H, .15, .85):
                jerrican(E, H[0] + (0, -.20, -.10), math.pi / 2)
    for nom in ('ph_g', 'ph_d'):
        if nom in E.pivots:
            garde_phare(E, V(*E.pivots[nom]), .13)
    for x in (X * .45, -X * .45):
        for sg in (1, -1):
            H = S.bout(sg, x, h * .33)
            if H:
                crochet(E, H)
    # marquages : numéro tactique, triangle de classe, consignes
    num = {'en': '%02d A', 'pt': 'MX-%02d'}[langue(c['id'], c)] % (sum(map(ord, c['id'])) * 7 % 90 + 10)
    for y in np.linspace(h * .55, h * .30, 7):
        if S.texte(num, S.bout(-1, X * .35, y), .10, 'marquage', 1):
            break
    for y in np.linspace(h * .50, h * .28, 7):
        if S.texte(num, S.bout(1, -X * .35, y), .075, 'marquage', 1):
            break
    for sg in (1, -1):
        for y in (h * .52, h * .46, h * .40):
            if S.texte(m['levage'], S.flanc(sg, y, zar + .75), .035) or S.texte(m['levage'], S.flanc(sg, y, zar + 1.2), .035):
                break
        for y in (h * .5, h * .44, h * .38):
            if S.texte(m['extincteur'], S.flanc(sg, y, zar + L * .45), .03, 'feu_rouge'):
                break
        for y in (h * .48, h * .42):
            if S.etiquette('%s\n%d KG\nNo %05d' % (c['nom'][:14].upper(), c['masse'], sum(map(ord, c['id'])) * 31 % 99999), S.flanc(sg, y, zav - L * .36), .16, .10):
                break


def garde_phare(E, p, r, n=(0, 0, 1)):
    E.p('caisse', 'chassis', 0)
    d = V(*n)
    for x in (-.55, 0, .55):
        E.tube([p + (x * r, -r, 0) - d * .06, p + (x * r, -r * .9, 0) + d * .07, p + d * .10 + (x * r, 0, 0), p + (x * r, r * .9, 0) + d * .07, p + (x * r, r, 0) - d * .06], .006, 5)
    for y in (-.5, .5):
        E.tube([p + (-r, y * r, 0) - d * .02, p + (-r * .8, y * r, 0) + d * .08, p + (r * .8, y * r, 0) + d * .08, p + (r, y * r, 0) - d * .02], .006, 5)


def volant_(E, c, S, m):
    """Avions et hélicoptères : lignes de tôle, rivets, trappes, consignes."""
    L, l, h = c['dim']
    if not hasattr(E, 'formes'):
        return
    a, b = S.a[2], S.b[2]
    f = E.formes[0]
    pas = max(.75, L / 16)
    zs = np.arange(a + pas * .8, b - pas * .5, pas)
    for z in zs:
        y0, y1, w, _ = f(z)
        if w < .12:
            continue
        cy = (y0 + y1) / 2
        T = np.linspace(-math.pi * .5, math.pi * 1.5, 61)
        R = max(w, (y1 - y0) / 2)
        vers = lambda x, cy=cy: V(-x[0], cy - x[1], 0) / max(1e-6, math.hypot(x[0], cy - x[1]))
        S.ligne([(R * 1.0 * math.cos(t), cy + R * math.sin(t), z) for t in T], vers, .0035 if L < 20 else .006, 'chassis', 0, 3, .12, -.001, True)
        if L < 22:
            for t in np.linspace(-1.2, 4.3, 34):
                d = V(-math.cos(t), -math.sin(t), 0)
                S.vis(S.rayon(V(0, cy, z + .035) - d * LOIN, d), .0055, 'peinture', 5, .35)
    for sg, y, z, r, sorte in getattr(E, 'cocardes_', ()):            # cocardes décalquées : grille fine projetée sur la tôle
        def tache(contour, mat, e):
            K = np.linspace(0, 1, 6)[1:]
            G, ok = [], True
            for k in np.r_[1e-3, K]:
                L_ = []
                for a_, b_ in contour:
                    h_ = S.flanc(sg, y + b_ * k * r, z + a_ * k * r)
                    if h_ is None or h_[2] != 'caisse' or abs(h_[1][0]) < .15:
                        ok = False
                        break
                    L_.append(h_[0] + h_[1] * e)
                if not ok:
                    return
                G.append(L_ + L_[:1])
            E.p('caisse', mat, 1).nappe(np.array(G), ref=(0, y, z), fin=False)
        def rond(k, n_=40):
            return [(k * math.cos(t), k * math.sin(t)) for t in np.linspace(0, 2 * math.pi, n_, endpoint=False)]
        if sorte == 'rouge':
            def pic(R_):
                P_ = [(R_ * (1 if i_ % 2 == 0 else .40) * math.cos(math.pi / 2 + math.pi * i_ / 5), R_ * (1 if i_ % 2 == 0 else .40) * math.sin(math.pi / 2 + math.pi * i_ / 5)) for i_ in range(10)]
                return [(p_[0] + (q_[0] - p_[0]) * t, p_[1] + (q_[1] - p_[1]) * t) for p_, q_ in zip(P_, P_[1:] + P_[:1]) for t in (0, .33, .67)]
            tache(pic(1.16), 'marquage', .0030)
            tache(pic(1.0), 'feu_rouge', .0052)
        else:
            tache(rond(1.0), 'marquage', .0020)
            tache(rond(.66), 'feu_orange' if sorte == 'orange' else 'chassis', .0032)
            tache(rond(.33), 'marquage', .0044)
    for sg in (1, -1):                                                # lisses longitudinales, voilure
        for t in (.30, .72):
            S.ligne([(0, f(z)[0] + (f(z)[1] - f(z)[0]) * t, z) for z in np.arange(a + L * .08, b - L * .06, .35)], (-sg, 0, 0), .003 if L < 20 else .005, 'chassis', 0, 3, .12, -.001, True)
        for x in np.arange(max(1.0, l * .12), l * .47, max(.55, l * .06)):
            for d in ((0, -1, 0), (0, 1, 0)):
                H = S.rayon(V(sg * x, 0, 0) - V(*d) * LOIN, d)
                zc = [z for z in np.arange(b, a, -.12) if (S.rayon(V(sg * x, 0, z) - V(*d) * LOIN, d) or (0, 0, ''))[2] in ('caisse',)]
                if len(zc) > 3:
                    S.ligne([(sg * x, 0, zc[0] - .02), (sg * x, 0, zc[-1] + .02)], d, .003 if L < 20 else .005, 'chassis', 0, 3, .2, -.001, True)
        k = 0
        for z in np.linspace(b - L * .18, a + L * .2, 9):             # trappes de visite et consignes
            y0, y1, w, _ = f(z)
            y = y0 + (y1 - y0) * (.42 if k % 2 else .62)
            H = S.flanc(sg, y, z)
            e = .16 if L < 12 else .24
            if H is not None and any(sg == sg_ and math.hypot(H[0][1] - y_, H[0][2] - z_) < r_ + e * 1.1 for sg_, y_, z_, r_, _ in getattr(E, 'cocardes_', ())):      # jamais sur la cocarde
                k += 1
                continue
            if S.panneau(H, e * 1.5, e, vis=8):
                mot = (m['marche'], m['danger'], m['terre'], m['huile'], m['secours'], m['levage'], m['extincteur'])[k % 7]
                S.texte(mot, S.flanc(sg, y - e * .5 - .05, z), .032 if L < 20 else .05, 'feu_rouge' if k % 7 in (1, 4, 6) else 'chassis')
            k += 1
        for x in (l * .22, l * .34):
            zc = [z for z in np.arange(b, a, -.10) if (S.dessus(sg * x, z) or (0, 0, ''))[2] == 'caisse']
            if len(zc) > 4:
                S.texte(m['marche'], S.dessus(sg * x, zc[len(zc) * 3 // 4]), .06, 'feu_rouge', 0, haut=(0, 0, 1))


def navire(E, c, S, m):
    L, l, h = c['dim']
    if L < 8:
        return
    zs = np.linspace(S.a[2] + L * .08, S.b[2] - L * .1, 12)
    for sg in (1, -1):
        for y in np.linspace(.3, max(.6, h * .16), 3):
            S.ligne([(0, y, z) for z in zs], (-sg, 0, 0), .010, 'peinture', 0, 4, L / 24)
        for k, y in enumerate(np.arange(.2, 1.6, .2)):                # échelle de tirant d'eau
            S.texte('%d' % (k * 2 + 2), S.flanc(sg, y, S.b[2] - L * .13), .10)
        for z in zs[1:-1]:
            S.ligne([(0, .1, z), (0, h * .22, z)], (-sg, 0, 0), .008, 'peinture', 0, 4, .4)


def habitacle(E, c, S):
    """Compléments d'intérieur : pare-soleil, plafonnier, frein à main, clé, tapis, radio, extincteur, chapelet, consignes."""
    if not c['sieges'] or 'interieur' not in E.L or 'v_pb' not in E.L or 'volant' not in E.pivots:
        return
    s = V(*c['sieges'][0])
    P = np.concatenate(E.L['v_pb'][0])
    x0, y1, z1 = np.abs(P[:, 0]).max(), P[:, 1].max() - .035, P[P[:, 1].argmax(), 2]
    E.p('interieur', 'garniture', 0)
    for sg in (1, -1):                                                # pare-soleil
        E.boite((sg * x0 * .50, y1 - .010, z1 - .20), (x0 * .60, .016, .13), .006, tourne=q.rx(.06))
        E.m('chrome', 0).tube([(sg * x0 * .80, y1 - .006, z1 - .14), (sg * x0 * .14, y1 - .006, z1 - .14)], .004, 5)
        E.m('garniture')
    E.p('interieur', 'plastique', 0).boite((0, y1 - .004, z1 - .46), (.12, .016, .07), .005)
    E.m('phare', 0).boite((0, y1 - .014, z1 - .46), (.09, .010, .045), .004)
    sol = getattr(E, "sol_", s[1] - .30)
    # frein à main, levier déjà posé par la recette ; pommeau de starter, contact, clé, commodos
    if 'porte_avg' in E.L and E.famille in ('moderne', 'classique'):
        import garnissage
        zb, mt = float(garnissage.etendue(E, 'porte_avg')[0][2]) - .035, None
        C = E.arriere_[0] if hasattr(E, 'arriere_') else None
        if C is not None and len(C.r.get('vert', ())) > 3 and C.r['genres'][2] == 'm':                     # la sangle court sur le montant central, incliné comme lui
            (a0, b0), (a1, b1) = C.r['vert'][2:4]
            ya = float(C.epaule((a0 + a1) / 2))
            yh = float(C.yl(C.r['toit'], (b0 + b1) / 2))
            mt = lambda yy: float(C.z((a0 + a1) / 2 + ((b0 + b1) - (a0 + a1)) / 2 * min(1, max(0, (yy - ya) / (yh - ya)))))
        garnissage.ceinture(E, S, s, *((zb, .48, mt) if zb < s[2] - .02 else (s[2] - .34,)))          # portière avancée (J7, Estafette) : le renvoi reste derrière l'épaule
    # chapelet au rétroviseur, consignes au tableau
    if hasattr(E, 'retro_') and c['categorie'] in ('Taxi', 'Gbaka', 'CivilianBus', 'Van', 'CargoTruck', 'Sedan'):
        r = V(*E.retro_) + (0, -.055, -.016)                          # pendu au rétroviseur par son cordon
        T = np.linspace(0, math.pi, 13)
        E.p('interieur', 'ebonite', 0).tube([r + (0, .030, .004)] + [r + (.030 * math.cos(t), -.10 * math.sin(t) - .01, 0) for t in T] + [r + (0, .030, .004)], .0012, 4)
        E.tube([r + (0, -.108, 0), r + (0, -.116, 0)], .0015, 4)
        for j in range(9):
            t = j / 8 * math.pi
            E.p('interieur', 'bois', 0).tour(r + (.030 * math.cos(t), -.10 * math.sin(t) - .01, 0), r + (.030 * math.cos(t), 9, 0), [(-.006, 0), (0, .006), (.006, 0)], 6)
        E.m('bois', 0).boite(r + (0, -.135, 0), (.006, .045, .004), .001)
        E.boite(r + (0, -.126, 0), (.026, .006, .004), .001)
    if c['dim'][2] > 1.85:
        e = V(-s[0] * 1.15, sol - .008, s[2] - .44)                     # derrière le siège du passager, sur son berceau
        with habitacles.uni(E):
            E.p('interieur', 'feu_rouge', 0).tour(e, e + (0, 1, 0), [(0, 0), (.0, .040), (.006, .045), (.215, .045), (.235, .040), (.25, .026), (.26, .018), (.29, .018), (.29, 0)], 24)
        E.m('chassis', 0).tube([e + (0, .285, 0), e + (0, .300, .012), e + (0, .318, -.02), e + (0, .322, -.09)], .006, 8)        # poignée et gâchette, du robinet
        E.tube([e + (0, .285, 0), e + (0, .288, -.03), e + (0, .272, -.085)], .005, 8)
        E.boite(e + (0, .070, .050), (.050, .150, .006), .001)         # berceau vissé au plancher
        E.boite(e + (0, .003, .070), (.050, .006, .046), .001)
        E.tour(e + (0, .11, 0), e + (0, 1, 0), [(0, .046), (.018, .046)], 24)


def detailler(E, c):
    """Point d'entrée : tout véhicule passe par ici après sa recette."""
    S = Surface(E)
    m = MOTS[langue(c['id'], c)]
    g = c['genre']
    if g == 'chenilles' and c['categorie'] != 'Construction' or c['categorie'] in ('APC', 'IFV', 'MRAP', 'ArmoredCar'):
        blinde(E, c, S, m)
    elif g in ('avion', 'helico'):
        volant_(E, c, S, m)
    elif g == 'bateau':
        navire(E, c, S, m)
    elif g == 'roues' and 'Buggy' not in c['categorie']:
        roulant(E, c, S, m)
        if c['categorie'] in ('TroopTruck', 'MLRS', 'MilitaryUtility', 'Technical', '4x4'):
            z = c['z'][-1]
            for sg in (1, -1):
                Z = [np.concatenate(E.L[n][0])[:, 2] for n in ('porte_avd', 'porte_ard') if n in E.L]      # jamais en travers d'une portière
                for zp in (c['z'][0] - c['rayon'] - .35, c['z'][-1] + c['rayon'] + .55, c['z'][-1] - c['rayon'] - .50, c['z'][-1]):
                    H = S.flanc(sg, (.52 if zp != z else .60) * c['dim'][2], zp)
                    if S.plat(H, .12, .85) and not any(q.min() - .05 < zp + .50 and q.max() + .05 > zp - .50 for q in Z):
                        break
                else:
                    H = None
                if sg < 0 and H is not None:
                    pelle(E, S, H, .85)
                H = S.bout(-1, sg * c['dim'][1] * .34, .40 * c['dim'][2])
                if S.plat(H, .15, .85) and c['categorie'] != 'TroopTruck' and 'coffre' not in E.pivots:      # pas de jerrican en travers d'un hayon
                    jerrican(E, H[0] + (0, -.20, -.10), math.pi / 2)
    if g == 'roues':
        habitacle(E, c, S)
