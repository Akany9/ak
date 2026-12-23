# Emblèmes de marque : pièce « logo » à part, que le jeu montre ou cache d'un drapeau (l'image se rend sans eux avec --sans-logos). Reliefs simplifiés, tracés à la main.
import json
import math
import os

import numpy as np

import equipement as q
from mathutils.geometry import tessellate_polygon
from tole import V

TAU = 2 * math.pi
# identifiants → (tracé de logos.json, dessin de repli, hauteur au-dessus du sol sur la face avant ; None : au milieu de la calandre ; 'cote' : réservoir ou tablier)
MARQUES = {}
for ids, m in (
        (('peugeot_504_pickup', 'taxi_peugeot_504', 'police_peugeot_504', 'ambulance_peugeot_504', 'taxi_peugeot_505', 'peugeot_404', 'peugeot_j9', 'peugeot_j7'), ('peugeot', 'lion', None)),
        (('renault_4_f6', 'renault_12', 'renault_estafette'), ('renault', 'losange', None)), (('bus_saviem_sc10',), ('saviem', 'losange', 1.02)),
        (('citroen_2cv_van',), ('citroen', 'chevrons', None)),
        (('mercedes_g_w460', 'vip_mercedes_w123', 'gbaka_mb508d', 'police_van_mb508d', 'bus_mb_o303', 'bus_mb_of1113', 'unimog_u1300'), ('mercedes', 'etoile', None)),
        (('vw_beetle',), ('vw', 'vw', .80)), (('toyota_technical', 'taxi_corolla_e70', 'gbaka_hiace', 'toyota_landcruiser_j40'), ('toyota', '', None)),
        (('nissan_patrol_160', 'nissan_urvan'), ('nissan', '', None)), (('datsun_120y',), ('datsun', '', None)), (('mazda_e2000',), ('mazda', '', None)),
        (('mitsubishi_pajero_mk1',), ('mitsubishi', 'diamants', None)), (('jeep_cj7', 'jeep_wrangler_yj'), ('jeep', '', 1.035)),
        (('land_rover_s3', 'police_landrover', 'ambulance_landrover'), ('landrover', '', 1.005)),
        (('uaz_469', 'ambulance_uaz452'), ('uaz', 'mouette', None)), (('lada_niva',), ('lada', 'barque', None)),
        (('gaz_66', 'zsu_23_2'), ('gaz', '', 1.64)), (('kamaz_5320',), ('kamaz', '', 1.575)), (('zil_130',), ('zil', '', 1.42)), (('ural_4320', 'bm21_grad'), ('ural', '', 1.61)),
        (('berliet_glr', 'recovery_tow_truck', 'dump_truck_civil'), ('berliet', '', None)), (('bus_ikarus_260',), ('ikarus', '', 1.02)),
        (('honda_xl125', 'honda_cr250r_1987'), ('honda', '', 'cote')), (('yamaha_dt125', 'yamaha_yz250_1987'), ('yamaha', '', 'cote')), (('peugeot_103',), ('peugeot', '', 'cote')),
        (('vespa_px',), ('vespa', '', .56)), (('ural_sidecar',), ('umz', '', 'cote')), (('samil_20', 'samil_50'), ('SAMIL', '', 1.50))):   # SAMIL : seul marquage connu, des lettres
    for i in ids:
        MARQUES[i] = m
try:
    TRACES = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'assets', 'vehicules', 'logos.json')))
except OSError:
    TRACES = {}


def dessin(nom, r):
    """Traits [(points, épaisseur, fermé)] dans le plan, centrés, pour une demi-hauteur r."""
    rond = lambda k=1.0, e=.10: ([(r * k * math.cos(TAU * i / 32), r * k * math.sin(TAU * i / 32)) for i in range(32)], r * e, True)
    f = lambda P, e=.09, c=False: ([(a * r, b * r) for a, b in P], e * r, c)
    if nom == 'etoile':
        return [rond()] + [f([(0, 0), (.97 * math.cos(a), .97 * math.sin(a))], .12) for a in (math.pi / 2, math.pi / 2 + TAU / 3, math.pi / 2 - TAU / 3)]
    if nom == 'vw':
        return [rond(), f([(-.42, .86), (0, .08), (.42, .86)]), f([(-.86, .44), (-.42, -.82), (0, -.02), (.42, -.82), (.86, .44)])]
    if nom == 'losange':
        return [f([(0, 1.05), (.78, 0), (0, -1.05), (-.78, 0)], .13, True), f([(0, .60), (.42, 0), (0, -.60), (-.42, 0)], .09, True)]
    if nom == 'chevrons':
        return [f([(-.85, b), (0, b + .75), (.85, b)], .16) for b in (-.85, -.10)]
    if nom == 'diamants':
        P = []
        for a in (math.pi / 2, math.pi / 2 + TAU / 3, math.pi / 2 - TAU / 3):
            d, n = (math.cos(a), math.sin(a)), (-math.sin(a), math.cos(a))
            for k in (1, .62, .28):
                c = (d[0] * .55, d[1] * .55)
                P.append(f([(c[0] + (d[0] * u * .55 + n[0] * v * .32) * k, c[1] + (d[1] * u * .55 + n[1] * v * .32) * k) for u, v in ((1, 0), (0, 1), (-1, 0), (0, -1))], .11, True))
        return P
    if nom == 'mouette':
        return [rond(), f([(-.95, .18), (-.45, .30), (0, -.20), (.45, .30), (.95, .18)], .13), f([(0, -.20), (0, -.55)], .10)]
    if nom == 'barque':
        return [([(1.45 * a, b) for a, b in rond()[0]], r * .09, True), f([(-.75, -.20), (-.25, -.42), (.35, -.42), (.85, -.05)], .12), f([(0, -.38), (.05, .60), (.55, .05), (0, .0)], .09)]
    if nom == 'lion':                                                 # lion dressé, au trait
        return [f([(-.10, 1.0), (.18, 1.08), (.42, .92), (.40, .74), (.16, .70)], .11), f([(-.10, 1.0), (-.28, .70), (-.22, .30), (-.10, -.05), (-.22, -.38)], .14),
                f([(.16, .70), (.20, .36), (.12, .02), (.16, -.30)], .12), f([(.14, .52), (.42, .60), (.66, .50)], .09), f([(.14, .26), (.44, .20), (.64, .30)], .09),
                f([(.16, -.30), (.34, -.62), (.24, -1.0), (.46, -1.02)], .11), f([(-.22, -.38), (-.10, -.70), (-.34, -1.0), (-.10, -1.02)], .11), f([(-.22, -.34), (-.60, -.30), (-.66, .10), (-.50, .42), (-.66, .62)], .08)]
    return []


def trait(E, o, P, e, ferme):
    E.p('logo', 'chrome', 1).tube([o + (a, b, 0) for a, b in P], e, 6, ferme=ferme)


def relief(E, T, r, ou, ep, mat, h0=0.0, piece='logo'):
    """Régions pleines à trous : face avant et tranches. ou(a, b, h) : point du relief, h au-dessus de la tôle."""
    for reg in T:
        pts = [p for c in reg for p in c]
        tri = tessellate_polygon([[(x, y, 0.0) for x, y in c] for c in reg])
        n = len(pts)
        P = [ou(x * r, y * r, h0 + ep) for x, y in pts]
        F = []
        for a, b, d in tri:
            (xa, ya), (xb, yb), (xd, yd) = pts[a], pts[b], pts[d]
            F.append((a, b, d) if (xb - xa) * (yd - ya) - (xd - xa) * (yb - ya) > 0 else (a, d, b))
        E.p(piece, mat, 2 if piece == 'logo' else 0).poser(P, F)
        i, P2, F2 = 0, [], []                                         # tranches, sommets à part : l'arête reste vive
        for k, c in enumerate(reg):
            m = len(c)
            aire = sum(c[j][0] * c[(j + 1) % m][1] - c[(j + 1) % m][0] * c[j][1] for j in range(m)) * (1 if k == 0 else -1)
            o = len(P2)
            q = np.asarray(c, float)                                  # flancs en dépouille : la base déborde, l'arête accroche la lumière comme sur une pièce emboutie
            t_ = np.roll(q, -1, 0) - np.roll(q, 1, 0)
            t_ /= np.maximum(np.linalg.norm(t_, axis=1, keepdims=True), 1e-9)
            q = q * r + np.c_[t_[:, 1], -t_[:, 0]] * (1 if aire > 0 else -1) * min(.45 * ep, .010 * r)
            P2 += [ou(x * r, y * r, h0 + ep) for x, y in c] + [ou(x, y, h0) for x, y in q]
            for j in range(m):
                q_ = (o + j, o + m + j, o + m + (j + 1) % m, o + (j + 1) % m)
                F2.append(q_ if aire > 0 else q_[::-1])
        E.p(piece, mat, 0).poser(P2, F2)


def blason(E, t, r, ou, piece='logo', k=1.0):
    h = 0.0
    if t['fond']:
        relief(E, t['fond'], r, ou, .0022 * k, 'plastique', 0.0, piece)
        h = .0022 * k
    relief(E, t['relief'], r, ou, .0025 * k, 'jante', h, piece)


def nappe_lisse(prof, l, r, z0):
    """Surface du second degré posée sur la tôle relevée en 45 points : l'emblème suit le galbe sans se casser aux joints."""
    P = [(a, b, prof(a, b)) for a in np.linspace(-l, l, 9) for b in np.linspace(-r, r, 5)]
    P = np.array([p for p in P if p[2] is not None and abs(p[2] - z0) < .09])
    if len(P) < 12:
        return lambda a, b: z0
    B = lambda a, b: np.stack([np.ones_like(a), a, b, a * a, a * b, b * b], -1)
    k = np.linalg.lstsq(B(P[:, 0], P[:, 1]), P[:, 2], rcond=None)[0]
    d = min(.012, max(0.0, float((P[:, 2] - B(P[:, 0], P[:, 1]) @ k).max())))
    return lambda a, b: float(B(np.float64(a), np.float64(b)) @ k) + d + .0008


def sur_cote(E, S, c, t):
    """Deux-roues : sur la tôle peinte la plus haute et la plus plane des deux flancs (réservoir, tablier)."""
    zs = np.linspace(-.45, .75, 25)
    for sg in (1, -1):
        mieux = None
        for r in (t['r'], t['r'] * .75, t['r'] * .55):
            for y in np.arange(1.05, .35, -.03):
                for z in zs:
                    g = [S.flanc(sg, y + b * r, z + a * r * t['l']) for a, b in ((0, 0), (-1, -.8), (1, -.8), (-1, .8), (1, .8), (0, 1), (0, -1))]
                    if any(q_ is None or q_[2] not in ('caisse', 'fourche', 'capot') or abs(q_[1][0]) < (.72 if c['id'] != 'peugeot_103' else .3) for q_ in g):
                        continue
                    X = [sg * q_[0][0] for q_ in g]
                    if np.ptp(X) < .035 and min(X) > .03:
                        k = np.ptp(X) - .02 * y
                        if mieux is None or k < mieux[0]:
                            mieux = (k, y, z, X[0])
            if mieux:
                break
        if not mieux:
            continue
        _, y, z, x0 = mieux
        f = nappe_lisse(lambda a, b: (lambda q_: None if q_ is None else sg * q_[0][0])(S.flanc(sg, y + b, z - sg * a)), t['r'] * t['l'], t['r'], x0)
        ou = lambda a, b, h: V(sg * (f(a, b) + h), y + b, z - sg * a)
        if sg > 0 or 'logo' not in E.pivots:
            E.pivot('logo', (sg * x0, y, z))
        blason(E, t, r, ou)


def poser(E, S, c):
    m = MARQUES.get(c['id'])
    if not m:
        t = TRACES.get('mercedes')
        if t and getattr(E, 'volant_', '') == 'mb' and hasattr(E, 'emb_volant'):
            o_, M_ = E.emb_volant
            blason(E, t, .024, lambda a, b, h: o_ + M_ @ V(-a, b, -h), 'logo_v', .4)
            E.pivot('logo_v', E.pivots['volant'], E.axes['volant'])
        return
    nom, repli, y = m
    t = TRACES.get(nom)
    if t and hasattr(E, 'emb_volant') and nom == 'toyota':              # les trois ellipses datent de 1989 : au moyeu, la plaque d'aluminium d'époque
        o_, M_ = E.emb_volant
        E.p('logo_v', 'jante', 0).boite(o_, (.040, .024, .003), .001, tourne=M_)
        E.m('chassis', 0).boite(o_ + M_ @ V(0, 0, -.0014), (.035, .019, .001), .0003, tourne=M_)
        E.pivot('logo_v', E.pivots['volant'], E.axes['volant'])
    elif t and hasattr(E, 'emb_volant'):                                 # rappel au moyeu du volant, pièce à part elle aussi
        o_, M_ = E.emb_volant
        n_ = M_ @ V(0, 0, -1)
        blason(E, t, min(.015, .021 / t['l']), lambda a, b, h: o_ + M_ @ V(-a, b, 0) + n_ * h, 'logo_v', .4)
        E.pivot('logo_v', E.pivots['volant'], E.axes['volant'])
    if y == 'cote':
        if t:
            sur_cote(E, S, c, t)
        return
    cal = getattr(E, 'cal', None)
    r = t['r'] if t else .045
    l = t['l'] if t else 1.0
    if y is None:
        y = cal[1] if cal else .5 * c['dim'][2]
        if cal and nom not in ('berliet', 'mercedes'):
            r = min(r, cal[3] * 1.15)
    if c['id'] in ('taxi_peugeot_504', 'police_peugeot_504'):
        r = .062
    xo, k = {'vespa_px': (.105, .72), 'kamaz_5320': (0.0, .74)}.get(c['id'], (0.0, 1.0))     # à gauche du conduit de colonne ; entre calandre et pare-brise
    r *= k
    z = [g[0][2] for a in np.linspace(-1, 1, 7) for b in (-1, 0, 1) for g in [S.bout(1, xo + a * r * l, y + b * r)] if g is not None]
    if not z:
        return
    zh = max(z)
    z = [k for k in z if k > zh - .12]
    drape = c['id'] == 'vespa_px' or np.ptp(z) < .11 and m[2] is not None and abs(np.median(z) - zh) > .004   # sur la tôle nue : l'emblème la suit ; sur une calandre : plat
    o = V(xo, y, max(zh, cal[2] if cal and m[2] is None else -9) + .001)
    E.pivot('logo', o)
    f_ = nappe_lisse(lambda a, b: (lambda g: None if g is None else g[0][2])(S.bout(1, xo + a, y + b)), r * l, r, zh) if drape else None
    f = (lambda a, b: f_(a, b) + .007) if drape and c['id'] == 'vespa_px' else f_
    ou = lambda a, b, h: V(xo + a, y + b, f(a, b) + h) if drape else o + (a, b, h)
    if t:
        blason(E, t, r, ou)
    elif nom.isupper():
        L = .66 * r * len(nom) / 2 + r * .5
        E.p('logo', 'plastique', 1).boite(o, (2 * L, r * 1.55, .010), .003)
        q.texte(E, nom, o + (0, 0, .005), (1, 0, 0), (0, 1, 0), r, 'chrome', piece='logo')
    else:
        for P, e, f in dessin(repli, r):
            trait(E, o + (0, 0, .002), P, e, f)
