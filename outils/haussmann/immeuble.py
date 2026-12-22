"""Immeuble haussmannien paramétrique d'après le 1 bd Saint-Michel, Paris (Gustave Lecomte, 1860).

    python3 immeuble.py <dossier assets/haussmann>      (pip install bpy, ou blender -b -P immeuble.py -- <dossier>)

Repère : x le long de la rue (axe de la porte à 0), y vers la cour (nu de façade à 0), z vers le haut, en mètres.
Cotes relevées sur l'élévation de face, calées sur les 20 m à la corniche admis par le décret du 27 juillet 1859.
"""
import sys, os, math, random
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
from geo import Lot, courbe, caler

RACINE = os.path.abspath(sys.argv[-1])
P, NB, M = 2.56, 7, 1.60                                  # travée, nombre de travées, trumeau de rive
L = (P * (NB - 1) + 2 * M) / 2                            # demi-largeur : 9,28 m
D, MUR, TAB = 12., .50, .28                               # profondeur du corps de logis, mur, tableau
AXES = [P * (i - 3) for i in range(NB)]
#            plancher  appui  linteau(apex)  flèche  largeur
NIV = dict(rdc=(0.,), entresol=(4., 4.45, 6.20, .13, 1.25), noble=(6.75, 6.87, 10.80, 0, 1.25), trois=(11.76, 12.08, 14.90, .13, 1.25), attique=(16.10, 16.20, 18.95, .13, 1.25))
CORNICHE, FAITE = 20., 26.
random.seed(1860)

bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene; sc.unit_settings.system = 'METRIC'


# ─────────────────────────────── matériaux PBR ───────────────────────────────
def materiau(nom, normale=1.):
    m = bpy.data.materials.new(nom); m.use_nodes = True; t = m.node_tree; N = t.nodes; b = N['Principled BSDF']
    def img(suf, brut):
        i = bpy.data.images.load(f'{RACINE}/textures/{nom}_{suf}', check_existing=True)
        if brut: i.colorspace_settings.name = 'Non-Color'
        n = N.new('ShaderNodeTexImage'); n.image = i; n.label = suf; return n
    c, n, o = img('couleur.jpg', 0), img('normale.png', 1), img('orm.jpg', 1)
    s = N.new('ShaderNodeSeparateColor'); nm = N.new('ShaderNodeNormalMap'); nm.inputs['Strength'].default_value = normale
    for a, z in ((c.outputs[0], b.inputs['Base Color']), (n.outputs[0], nm.inputs['Color']), (nm.outputs[0], b.inputs['Normal']), (o.outputs[0], s.inputs[0]),
                 (s.outputs['Green'], b.inputs['Roughness']), (s.outputs['Blue'], b.inputs['Metallic'])): t.links.new(a, z)
    g = bpy.data.node_groups.get('glTF Material Output')      # canal occlusion lu par l'export glTF
    if not g:
        g = bpy.data.node_groups.new('glTF Material Output', 'ShaderNodeTree'); g.interface.new_socket('Occlusion', socket_type='NodeSocketFloat')
    k = N.new('ShaderNodeGroup'); k.node_tree = g; t.links.new(s.outputs['Red'], k.inputs[0])
    for i, x in enumerate((c, o, n, s, nm, k)): x.location = (-900 + 300 * (i // 3), 300 - 300 * (i % 3))
    return m

def uni(nom, coul, rug, metal=0., alpha=1.):
    m = bpy.data.materials.new(nom); m.use_nodes = True; b = m.node_tree.nodes['Principled BSDF']
    b.inputs['Base Color'].default_value = (*coul, 1); b.inputs['Roughness'].default_value = rug; b.inputs['Metallic'].default_value = metal
    b.inputs['Alpha'].default_value = alpha
    if alpha < 1: m.surface_render_method = 'BLENDED'
    return m

from geo import TAILLE
MAT = {n: materiau(n) for n in TAILLE}
MAT.update(vitre=uni('vitre', (.10, .13, .14), .03, 0, .42), laiton=uni('laiton', (.78, .57, .26), .28, 1.), interieur=uni('interieur', (.62, .58, .50), .8),
           parquet=uni('parquet', (.30, .17, .08), .4), voilage=uni('voilage', (.80, .78, .72), .9), email_bleu=uni('email_bleu', (.012, .04, .20), .12),
           email_vert=uni('email_vert', (.02, .13, .07), .15), email_blanc=uni('email_blanc', (.85, .85, .82), .15), ombre=uni('ombre', (.02, .02, .02), .9))

def coll(nom, parent=None):
    c = bpy.data.collections.new(nom); (parent or sc.collection).children.link(c); return c
IMM = coll('Immeuble')
C = {n: coll(n, IMM) for n in ('01 Soubassement', '02 Façade pierre de taille', '03 Croisées', '04 Garde-corps', '05 Toiture', '06 Façade cour', '07 Intérieur')}
C['rue'] = coll('08 Rue')


# ─────────────────────────────── murs percés ───────────────────────────────
def arc(xc, l, z, fl, n=10):
    """Linteau en arc segmentaire : points de gauche à droite, z = apex, fl = flèche."""
    if not fl: return [(xc - l / 2, z), (xc + l / 2, z)]
    R = (l * l / 4 + fl * fl) / (2 * fl); a = math.asin(l / 2 / R)
    return [(xc + R * math.sin(t), z - R + R * math.cos(t)) for t in (a * (2 * i / n - 1) for i in range(n + 1))]

def mur(lot, mat, x0, x1, z0, z1, baies, y=0., ext=-1, assises=.42, ep=MUR, tab=TAB):
    """Mur plein avec baies (xc, largeur, appui, apex, flèche). Les assises tombent juste sur la hauteur d'étage."""
    n = max(1, round((z1 - z0) / assises)); dec = random.random()
    uv = (lambda p: ((p.x + p.y) / 4 + dec, (p.z - z0) / (z1 - z0) * n / 8)) if mat == 'pierre_taille' else None
    fin = y - ext * ep; yt = y - ext * tab; F = (0, ext, 0); B = (0, -ext, 0); q = x0
    def pan(a, b, c, d):
        if b - a > 1e-6 and d - c > 1e-6:
            lot.face(mat, [(a, y, c), (b, y, c), (b, y, d), (a, y, d)], F, uv); lot.face('interieur', [(a, fin, c), (b, fin, c), (b, fin, d), (a, fin, d)], B)
    for xc, l, ap, h, fl in sorted(baies):
        g, d = xc - l / 2, xc + l / 2; pan(q, g, z0, z1); pan(g, d, z0, ap); A = arc(xc, l, h, fl)
        for (a, za), (b, zb) in zip(A, A[1:]):
            lot.face(mat, [(a, y, za), (b, y, zb), (b, y, z1), (a, y, z1)], F, uv)
            lot.face(mat, [(a, y, za), (b, y, zb), (b, yt, zb), (a, yt, za)], (0, 0, -1), uv)
        for x, s in ((g, 1), (d, -1)): lot.face(mat, [(x, y, ap), (x, yt, ap), (x, yt, A[0][1]), (x, y, A[0][1])], (s, 0, 0), uv)
        lot.face(mat, [(g, y, ap), (d, y, ap), (d, yt, ap), (g, yt, ap)], (0, 0, 1), uv)
        # feuillure et ébrasement intérieur
        for x, s in ((g, 1), (d, -1)): lot.face('interieur', [(x, yt, ap), (x, fin, ap), (x, fin, h), (x, yt, h)], (s, 0, 0))
        for z, s in ((ap, 1), (h, -1)): lot.face('interieur', [(g, yt, z), (d, yt, z), (d, fin, z), (g, fin, z)], (0, 0, s))
        lot.face('interieur', [(g, fin, h), (d, fin, h), (d, fin, z1), (g, fin, z1)], B)
        q = d
    pan(q, x1, z0, z1)
    for z, s in ((z0 + .002, -1), (z1, 1)): lot.face(mat, [(x0, y, z), (x1, y, z), (x1, fin, z), (x0, fin, z)], (0, 0, s))
    for x, s in ((x0, -1), (x1, 1)): lot.face(mat, [(x, y, z0), (x, fin, z0), (x, fin, z1), (x, y, z1)], (s, 0, 0))


# ─────────────────────────────── modénature ───────────────────────────────
def quart(x0, z0, x1, z1, creux, n=5):
    """Quart d'ellipse entre deux points (cavet ou quart-de-rond)."""
    r = []
    for i in range(1, n):
        a = math.pi / 2 * i / n; s, c = math.sin(a), 1 - math.cos(a)
        r.append((x0 + (x1 - x0) * (c if creux else s), z0 + (z1 - z0) * (s if creux else c)))
    return r

def corniche(z, s, h, y=0.):
    """Profil (y,z) : filet, cavet, quart-de-rond, larmier avec goutte d'eau, cimaise. z = dessus."""
    p = [(.05, 0), (-.10 * s, 0), (-.10 * s, .10 * h)] + quart(-.10 * s, .10 * h, -.42 * s, .34 * h, True) + [(-.42 * s, .34 * h), (-.46 * s, .34 * h), (-.46 * s, .42 * h), (-.74 * s, .42 * h),
         (-.76 * s, .39 * h), (-.80 * s, .39 * h), (-.80 * s, .70 * h), (-.84 * s, .70 * h)] + quart(-.84 * s, .70 * h, -s, .93 * h, False) + [(-s, .93 * h), (-s, .985 * h), (.05, h)]
    return [(y + a, z - h + b) for a, b in p]

def console(lot, xc, z1, h, sail, l, y=0., mat='pierre_moulure'):
    """Console à double volute et feuille d'acanthe ; z1 = dessus."""
    p = [(.03, z1), (-sail, z1), (-sail, z1 - .07 * h)]; N = 26
    for i in range(N + 1):
        t = i / N; w = sail * (.94 - .80 * t ** .75 + .16 * math.sin(math.pi * 2 * t) * (1 - t) + .13 * math.exp(-((t - .90) / .07) ** 2)); p.append((-max(w, .02), z1 - h * (.07 + .92 * t)))
    p.append((.03, z1 - h)); q = [(y + a, b) for a, b in p]
    lot.prisme(mat, q, xc - l / 2, xc + l / 2)
    bord = [(y + a * 1.10 - .005, b) for a, b in p[2:-1]]                                  # listels latéraux
    for s in (-1, 1):
        lot.tube(mat, [(xc + s * (l / 2 - .015), a, b) for a, b in bord], .017, 5)
        for yy, zz, r in ((y - sail * .66, z1 - h * .20, .125 * h), (y - sail * .20, z1 - h * .905, .055 * h)):   # œils de volute
            pts = [(xc + s * (l / 2 + .006), yy + r * (1 - t * .85) * math.cos(9.4 * t), zz + r * (1 - t * .85) * math.sin(9.4 * t)) for t in (i / 26 for i in range(27))]
            lot.tube(mat, pts, lambda t: .016 - .006 * t, 5)
    for k in range(-2, 3):                                                                # nervures de la feuille
        c = [(xc + k * l * .15 * math.sin(math.pi * (.15 + .8 * t)), y + bord[int(t * (len(bord) - 1))][0] - y - .012, bord[int(t * (len(bord) - 1))][1]) for t in (i / 16 * .8 + .1 for i in range(17))]
        lot.tube(mat, c, lambda t: .022 * math.sin(math.pi * min(1, .12 + t * .85)) + .003, 5)

def feuille(u, v, cx, cz, a, lo, la):
    """Feuille lobée : hauteur du limbe."""
    x, z = u - cx, v - cz; t = (x * math.cos(a) + z * math.sin(a)) / lo; w = -x * math.sin(a) + z * math.cos(a)
    if not 0 < t < 1: return 0
    b = la * math.sin(math.pi * t ** .7) * (.82 + .18 * abs(math.cos(5 * math.pi * t))); k = abs(w) / max(b, 1e-6)
    return max(0, 1 - k * k) ** .5 * (.55 + .45 * abs(math.cos(3.2 * math.pi * k * .5 + 2.4 * t))) * (1 - .3 * t) if k < 1 else 0

def agrafe(u, v):
    """Clé sculptée : cartouche ovale, coquille au sommet, volutes et feuillages latéraux."""
    u = abs(u); r = math.hypot(u / .30, (v + .05) / .52); h = 0
    if r < 1: h = .055 + .045 * math.sqrt(1 - r * r)
    h = max(h, .085 * math.exp(-((r - 1.08) / .13) ** 2))                                 # cadre
    c = math.hypot(u / .42, (v - .50) / .46)
    if v > .48 and c < 1: h = max(h, .10 * math.sqrt(1 - c * c) ** .6 * (.70 + .30 * abs(math.cos(7 * math.atan2(u, v - .46)))))
    for a, b, n, lo, la in ((.24, .30, .35, .74, .20), (.26, .02, -.25, .72, .19), (.16, -.40, -.75, .62, .17), (.05, -.50, -1.45, .50, .15)):
        h = max(h, .075 * feuille(u, v, a, b, n, lo, la))
    for a, b, ry in ((.50, .46, .17), (.40, -.50, .13)):                                   # volutes
        d = math.hypot(u - a, v - b)
        if d < ry: h = max(h, .085 * (.55 + .45 * math.cos(16 * d / ry * .55 + math.atan2(v - b, u - a))) * (1 - (d / ry) ** 4) + .02)
    return h

CHAMBRANLE = [(0, -.02), (0, .035), (.022, .035), (.030, .045), (.075, .045), (.082, .058), (.135, .058), (.142, .070), (.150, .085), (.178, .085), (.178, -.02)]
def chambranle(lot, xc, l, ap, h, fl, e=1., crossettes=False):
    A = arc(xc, l, h, fl); lot.moulure('pierre_moulure', [(xc - l / 2, ap)] + A + [(xc + l / 2, ap)], [(u * e, w) for u, w in CHAMBRANLE])

def cle(lot, xc, z0, h, l=.30, s=.13):
    """Clé passante en coin."""
    lot.tranches('pierre_moulure', [[(xc - b, .02, z), (xc + b, .02, z), (xc + b, -c, z), (xc - b, -c, z)] for b, c, z in
                 ((l * .36, s * .75, z0), (l * .50, s, z0 + h * .86), (l * .58, s, z0 + h * .86 + .001), (l * .58, s * 1.25, z0 + h * .90), (l * .58, s * 1.25, z0 + h))])

f = Lot(); FAC = C['02 Façade pierre de taille']; N = NIV
baie = lambda n, xs=AXES: [(x, N[n][4], N[n][1], N[n][2], N[n][3]) for x in xs]
mur(f, 'pierre_taille', -L, L, 4., 6.45, baie('entresol'))
mur(f, 'pierre_taille', -L, L, 6.45, 11.76, baie('noble'))
mur(f, 'pierre_taille', -L, L, 11.76, 15.72, baie('trois'))
mur(f, 'pierre_taille', -L, L, 15.72, CORNICHE, baie('attique'))
E = lambda z, s, h: f.prisme('pierre_moulure', corniche(z, s, h), -L, L)

# entresol : refends en creux sur les trumeaux (bossages continus en table), appuis et consoles du grand balcon
for k in range(6):
    z = 4.12 + k * .372
    for a, b in zip([-L] + [x + .80 for x in AXES], [x - .80 for x in AXES] + [L]):
        f.tranches('pierre_moulure', [[(a + c, y, z + c), (b - c, y, z + c), (b - c, y, z + .352 - c), (a + c, y, z + .352 - c)] for c, y in ((0, .01), (0, -.022), (.018, -.040))])
for x in AXES:
    chambranle(f, x, *N['entresol'][4:], *N['entresol'][1:4], e=.85); f.prisme('pierre_moulure', corniche(N['entresol'][1], .13, .13), x - .80, x + .80)
E(4.06, .20, .26)
for a in [-L + .42] + [(a + b) / 2 for a, b in zip(AXES, AXES[1:])] + [L - .42]: console(f, a, 6.50, 1.25, .62, .30)
f.prisme('pierre_moulure', corniche(6.75, .80, .27), -L, L)                                # dalle du balcon filant (saillie 0,80 m)

# étage noble : chambranles à crossettes, agrafes sculptées, frise et bandeau
for x in AXES:
    _, ap, h, fl, l = N['noble']; chambranle(f, x, l, ap, h, fl); f.relief('pierre_moulure', x - .56, h - .10, 1.12, .82, agrafe, -.05, 56, 44, force=1.25)
    f.prisme('pierre_moulure', corniche(h + .80, .24, .17), x - .92, x + .92)
    for s in (-1, 1): console(f, x + s * .74, h + .64, .52, .17, .13)
E(11.88, .24, .30)
# 3e étage
for x in AXES:
    _, ap, h, fl, l = N['trois']; chambranle(f, x, l, ap, h, fl); f.relief('pierre_moulure', x - .46, h - .08, .92, .62, agrafe, -.05, 48, 36)
    f.prisme('pierre_moulure', corniche(ap, .19, .15), x - .86, x + .86)
    for s in (-1, 1): console(f, x + s * .66, ap - .13, .17, .12, .12)
f.boite('pierre_moulure', -L, L, -.05, .02, 15.42, 15.50)                                  # architrave
# grande corniche à modillons portant le balcon du 5e
f.prisme('pierre_moulure', corniche(16.10, .72, .30), -L, L); n = round(2 * L / .40)
for i in range(n):
    x = -L + (i + .5) * 2 * L / n
    f.prisme('pierre_moulure', [(.02, 15.82), (-.50, 15.82), (-.52, 15.74), (-.46, 15.69), (-.30, 15.66), (-.16, 15.60), (-.07, 15.55), (.02, 15.55)], x - .085, x + .085)
f.boite('pierre_moulure', -L, L, -.07, .02, 15.50, 15.56)
# attique : arcs à clé passante ; corniche de couronnement à denticules
for x in AXES:
    _, ap, h, fl, l = N['attique']; chambranle(f, x, l, ap, h, fl, e=.8); cle(f, x, h - .02, 19.62 - h)
E(CORNICHE + .02, .46, .40); f.boite('pierre_moulure', -L, L, -.06, .02, 19.40, 19.46)
n = round(2 * L / .16)
for i in range(n): x = -L + (i + .5) * 2 * L / n; f.boite('pierre_moulure', x - .045, x + .045, -.12, .01, 19.49, 19.61)
# chaînes d'angle harpées
for a, b, h in ((6.80, 11.50, 13), (11.92, 15.40, 9), (16.12, 19.38, 9)):
    for k in range(h):
        z = a + (b - a) * k / h; e = (b - a) / h; l = .78 if k % 2 else .56
        for s in (-1, 1):
            u, v = sorted((s * L, s * (L - l)))
            f.tranches('pierre_moulure', [[(u + c, y, z + c), (v - c, y, z + c), (v - c, y, z + e - c), (u + c, y, z + e - c)] for c, y in ((.006, .01), (.006, -.030), (.022, -.048))])
f.objets('Facade', FAC, MAT)


# ─────────────────────────────── soubassement : porte et devantures ───────────────────────────────
f = Lot(); g = Lot(); PO = 1.42                                                           # demi-largeur de l'encadrement de porte
f.boite('pierre_taille', -L, L, 0, MUR, 3.72, 4.)                                          # poitrail
for a, b in ((-L, -L + .62), (-PO, -.96), (.96, PO), (L - .62, L)):
    f.boite('pierre_taille', a, b, 0, MUR, .0, 3.72)
    f.boite('granit', a - .0, b + .0, -.09, .02, 0, .52); f.prisme('pierre_moulure', [(.02, .52), (-.09, .52), (-.05, .60), (.02, .62)], a, b)
for a, b in ((-L, -L + .62), (L - .62, L)):
    for k in range(8):
        z = .64 + k * .385; f.tranches('pierre_moulure', [[(a + c, y, z + c), (b - c, y, z + c), (b - c, y, z + .365 - c), (a + c, y, z + .365 - c)] for c, y in ((0, .01), (0, -.03), (.02, -.052))])
Zp = 3.38                                                                                 # porte cochère
A = arc(0, 1.92, Zp, .22, 14); f.moulure('pierre_moulure', [(-.96, .62)] + A + [(.96, .62)], [(u * 1.5, w * 1.7) for u, w in CHAMBRANLE])
for (a, za), (b, zb) in zip(A, A[1:]): f.prisme('pierre_taille', [(a, za), (b, zb), (b, 3.72), (a, 3.72)], 0, MUR, 'y')
f.relief('pierre_moulure', -.62, Zp - .12, 1.24, .68, agrafe, -.09, 60, 40, force=1.4)
for s in (-1, 1): console(f, s * 1.24, 3.80, .85, .24, .22)
def panneau(lot, mat, x0, x1, z0, z1, y, r=.05):
    lot.moulure(mat, [(x0, z0), (x0, z1), (x1, z1), (x1, z0)], [(0, -.01), (0, .022), (-r * .4, .030), (-r, .010), (-r, -.01)], y, True)
    lot.tranches(mat, [[(x0 + c, w, z0 + c), (x1 - c, w, z0 + c), (x1 - c, w, z1 - c), (x0 + c, w, z1 - c)] for c, w in ((r * 1.3, y + .005), (r * 1.3, y - .004), (r * 2.1, y - .022))])
yd = .30
for s in (-1, 1):
    a, b = sorted((s * .012, s * .97)); xc = (a + b) / 2
    g.boite('bois_porte', a, b, yd, yd + .07, .10, 2.02); g.boite('bois_porte', a, b, yd, yd + .07, 2.88, 3.4)          # vantail, évidé pour l'oculus
    g.boite('bois_porte', a, xc - .27, yd, yd + .07, 2.02, 2.88); g.boite('bois_porte', xc + .27, b, yd, yd + .07, 2.02, 2.88)
    ov = [(xc + .27 * math.cos(t), 2.45 + .43 * math.sin(t)) for t in (2 * math.pi * i / 32 for i in range(32))]
    for q in range(4):                                                                    # écoinçons de l'oculus
        k = (xc + .27 * (1, -1, -1, 1)[q], yd, 2.45 + .43 * (1, 1, -1, -1)[q])
        for i in range(8): g.face('bois_porte', [(ov[j % 32][0], yd, ov[j % 32][1]) for j in (8 * q + i, 8 * q + i + 1)] + [k], (0, -1, 0))
    g.moulure('bois_porte', ov[::-1], [(-.02, -.02), (-.02, .035), (.03, .045), (.055, .02), (.055, -.02)], yd, True)
    g.boite('vitre', xc - .27, xc + .27, yd + .035, yd + .04, 2.02, 2.88)
    for i in range(-2, 3):
        h = .43 * math.sqrt(1 - (i * .09 / .27) ** 2); g.tube('fer_forge', [(xc + i * .09, yd - .005, 2.45 - h), (xc + i * .09, yd - .005, 2.45 + h)], .008, 6)
    for m in (0, 1): g.tube('fer_forge', [(x, yd - .012, z) for x, z in caler(courbe(1, 1.2, 30, 2.2), xc - .20 + .2 * m, xc + .2 * m, 2.22, 2.68, not m)], 1, plat=(.014, .008))
    panneau(g, 'bois_porte', a + .13, b - .13, .34, 1.02, yd); panneau(g, 'bois_porte', a + .13, b - .13, 1.16, 1.86, yd)
    g.boite('laiton', a + .02, b - .02, yd - .008, yd, .10, .26)
    g.tour('laiton', (s * .10, yd - .05, 1.10), [(.001, -.04), (.028, -.03), (.036, 0), (.028, .03), (.001, .04)]); g.tube('laiton', [(s * .10, yd, 1.10), (s * .10, yd - .05, 1.10)], .012)
g.boite('bois_porte', -.035, .035, yd - .035, yd, .10, 3.36); f.boite('granit', -.98, .98, -.12, MUR, 0, .10)

def devanture(x0, x1):
    """Devanture en applique : allège à panneaux de faïence, soupiraux, vitrines à fins meneaux, enseigne, corniche."""
    y = -.12; w = x1 - x0; pil = [x0, x0 + w * .385, x1 - w * .385 - .16, x1 - .16]; b = 'bois_devanture'
    for x in pil:
        g.boite(b, x, x + .16, y - .05, .30, .0, 3.16); panneau(g, b, x + .025, x + .135, .72, 2.86, y - .05, .02)
        g.boite(b, x - .015, x + .175, y - .075, .2, 0, .20); g.prisme(b, corniche(3.16, .07, .16, y - .04), x - .01, x + .17); console(g, x + .08, 3.74, .56, .17, .14, y - .04, b)
    for a, c in ((pil[0] + .16, pil[1]), (pil[2] + .16, pil[3])):
        g.boite(b, a, c, y, .20, .0, .14); g.boite(b, a, c, y, .20, .62, .72); g.boite(b, a, c, y + .04, .20, .14, .62); m = (a + c) / 2
        for p, q in ((a + .06, m - .52), (m + .52, c - .06)): panneau(g, b, p, q, .19, .57, y + .04, .02); g.boite('faience', p + .035, q - .035, y + .005, y + .05, .23, .53)
        g.boite('ombre', m - .46, m + .46, y + .03, y + .05, .18, .58); cadre = [(m - .46, .18), (m - .46, .58), (m + .46, .58), (m + .46, .18)]
        g.moulure('fer_forge', cadre, [(0, -.02), (0, .025), (-.03, .025), (-.03, -.02)], y + .04, True)
        for i in range(1, 14): g.tube('fer_forge', [(m - .46 + i * .92 / 14, y + .022, .19), (m - .46 + i * .92 / 14, y + .022, .57)], .006, 5)
        g.boite('vitre', a, c, y + .055, y + .065, .72, 3.16); n = 3
        for i in range(n + 1): u = a + (c - a - .045) * i / n; g.boite(b, u, u + .045, y + .01, y + .10, .72, 3.0)
        for z in (.72, 2.42, 2.98): g.boite(b, a, c, y + .012, y + .10, z, z + .05)
        g.boite('parquet', a, c, y + .1, .95, .66, .70); g.boite('voilage', a + .1, c - .1, 1.0, 1.02, .7, 2.1)
    a, c = pil[1] + .16, pil[2]; q = (a + c) / 2                                           # porte de boutique à deux vantaux, en retrait
    for u, v in ((a, q - .005), (q + .005, c)):
        for p in ((u, u + .09, .12, 2.45), (v - .09, v, .12, 2.45), (u, v, .12, .80), (u, v, 2.33, 2.45)): g.boite(b, p[0], p[1], .16, .21, p[2], p[3])
        panneau(g, b, u + .10, v - .10, .24, .70, .16, .03); g.boite('vitre', u, v, .18, .188, .8, 2.33)
    g.boite(b, a, c, .10, .24, 2.45, 2.55); g.boite('vitre', a, c, .18, .188, 2.55, 3.16); g.boite('granit', a, c, y - .06, .3, 0, .12)
    for s in (-1, 1): g.tube('laiton', [(q + s * .06, .16, 1.0), (q + s * .06, .11, 1.03), (q + s * .06, .11, 1.37), (q + s * .06, .16, 1.40)], .011, 8)
    g.boite(b, x0, x1, y, .30, 3.10, 3.74); g.boite('faience', x0 + .30, x1 - .30, y - .012, y + .01, 3.24, 3.60)   # frise d'enseigne en faïence
    panneau_e = [(x0 + .28, 3.22), (x0 + .28, 3.62), (x1 - .28, 3.62), (x1 - .28, 3.22)]; g.moulure(b, panneau_e, [(0, -.01), (0, .035), (-.03, .025), (-.03, -.01)], y, True)
    g.prisme(b, corniche(3.90, .26, .18, y), x0 - .03, x1 + .03)
    for u in (x0, x1): g.boite(b, u - .01, u + .01, y, .3, 0, 3.8)
devanture(-L + .64, -PO - .02); devanture(PO + .02, L - .64)
f.objets('Soubassement', C['01 Soubassement'], MAT); g.objets('Devantures', C['01 Soubassement'], MAT)

# plaques émaillées : numéro et nom de rue (fond bleu, cadre vert)
def plaque(txt, x, z, l, h, corps, y):
    p = Lot(); p.boite('email_vert', x - l / 2, x + l / 2, y - .012, y, z - h / 2, z + h / 2); p.boite('email_bleu', x - l / 2 + .02, x + l / 2 - .02, y - .016, y - .001, z - h / 2 + .02, z + h / 2 - .02)
    p.objets('Plaque ' + txt.split('\n')[0], C['01 Soubassement'], MAT)
    c = bpy.data.curves.new('Texte ' + txt.split('\n')[0], 'FONT'); c.body = txt; c.size = corps; c.extrude = .001; c.align_x = 'CENTER'; c.align_y = 'CENTER'; c.space_line = .85
    o = bpy.data.objects.new(c.name, c); C['01 Soubassement'].objects.link(o); o.location = (x, y - .017, z); o.rotation_euler = (math.pi / 2, 0, 0)
    dg = bpy.context.evaluated_depsgraph_get(); me = bpy.data.meshes.new_from_object(o.evaluated_get(dg)); q = bpy.data.objects.new(c.name + ' ', me); q.matrix_world = o.matrix_world
    q.location = (x, y - .017, z); q.rotation_euler = (math.pi / 2, 0, 0); me.materials.clear(); me.materials.append(MAT['email_blanc']); C['01 Soubassement'].objects.link(q); bpy.data.objects.remove(o)
plaque('1', 1.19, 2.55, .24, .20, .15, -.002); plaque('5e Arrt\nBOULEVARD\nSAINT-MICHEL', -L + .48, 4.98, .52, .36, .085, -.042)


# ─────────────────────────────── garde-corps en fer forgé ───────────────────────────────
def motif(l, h, riche):
    """Un panneau de garde-corps, origine en bas à gauche, dans le plan y=0."""
    r = Lot(); F = 'fer_forge'; fer = lambda p, w=.016, e=.013: r.tube(F, [(x, 0, z) for x, z in p], 1, plat=(w, e)); c = l / 2
    rail = lambda z, w, e: r.boite(F, 0, l, -w / 2, w / 2, z, z + e)
    rail(.055, .022, .012); rail(h - .135, .020, .010); rail(h - .03, .046, .012); r.tube(F, [(0, 0, h - .012), (l, 0, h - .012)], .017, 8)
    for x in (0, l): r.boite(F, x - .008, x + .008, -.008, .008, 0, h - .03)
    k = max(3, round(l / .115)); ra = min(.048, l / k / 2)                                  # frise d'anneaux sous la main courante
    for i in range(k): r.tranches(F, [[(l * (i + .5) / k + q * math.cos(a), y, h - .0815 + q * math.sin(a)) for q, y in ((ra, -.007), (ra, .007), (ra - .008, .007), (ra - .008, -.007))] for a in (2 * math.pi * j / 16 for j in range(16))], True)
    b, t = .067, h - .135; H = t - b
    if riche:
        Cc = courbe(1, 1.2, 34, 2.4); Sc = courbe(1, .4, 36, 2.2, -1)
        for m in (0, 1):
            X = lambda u: c + (u if m else -u)
            z = lambda p, q: (b + H * p, b + H * q)
            def pose(cv, u0, u1, p, q, mir): a, d = sorted((X(u0 * l), X(u1 * l))); fer(caler(cv, a, d, *z(p, q), mir != bool(m)))
            pose(Cc, .02, .30, .16, .88, True); pose(Cc, .29, .485, .02, .56, False); pose(Cc, .33, .485, .60, .99, False); pose(Sc, .06, .25, .36, .70, False)
            pose(Cc, .02, .22, .0, .16, True)
            for u, p, a in ((.30, .57, .9), (.16, .30, -.6)):                               # feuilles en fonte
                x0, z0 = X(u * l), b + H * p; dx, dz = (1 if m else -1) * math.cos(a), math.sin(a)
                r.tranches(F, [[(x0 + dx * s * .075 + dz * w, y * .5, z0 + dz * s * .075 - dx * w) for w, y in ((-e, 0), (0, -.022), (e, 0), (0, .022))] for s, e in ((0, .002), (.25, .013), (.55, .015), (.8, .008), (1, .001))])
        r.boite(F, c - .006, c + .006, -.006, .006, b, t); r.tour(F, (c, 0, b + H * .58), [(.001, -.045), (.012, -.035), (.026, 0), (.012, .035), (.001, .045)], 10)
        r.tranches(F, [[(c + q * (1 + .22 * math.cos(6 * a)) * math.cos(a), y, b + H * .58 + q * (1 + .22 * math.cos(6 * a)) * math.sin(a)) for a in (2 * math.pi * j / 36 for j in range(36))] for q, y in ((.030, .014), (.050, .008), (.050, -.008), (.030, -.014), (.008, -.026))])
    else:
        k = max(3, round(l / .105))
        for i in range(1, k): r.tube(F, [(l * i / k, 0, b), (l * i / k, 0, t)], .007, 6)
        Cc = courbe(1, 1.5, 28, 2.2)
        for i in range(k):
            for m in (0, 1): a = l * (i + m / 2) / k; fer(caler(Cc, a + .004, a + l / k / 2 - .004, b + H * .36, b + H * .64, bool(m)), .012, .007)
    return r

def bibli(nom, lot):
    """Fabrique des maillages partagés, posés ensuite en instances."""
    c = bpy.data.collections.new('modele'); o = lot.objets(nom, c, MAT); r = [(x.data, x.name) for x in o]
    for x in o: bpy.data.objects.remove(x)
    bpy.data.collections.remove(c); return r
def poser(mod, nom, coll, x, y, z, rot=0., sx=1.):
    for me, n in mod:
        o = bpy.data.objects.new(f'{nom}.{n.split(".")[-1]}', me); o.location = (x, y, z); o.rotation_euler = (0, 0, rot); o.scale = (sx, 1, 1); coll.objects.link(o)

GC = C['04 Garde-corps']
def balcon(nom, y, z, h, demi, larg, riche=True):
    """Balcon filant : panneaux répétés en façade, retours aux extrémités."""
    n = round(2 * demi / larg); l = 2 * demi / n; m = bibli(nom, motif(l, h, riche))
    for i in range(n): poser(m, f'{nom} {i + 1:02d}', GC, -demi + i * l, y, z)
    e = bibli(nom + ' retour', motif(-y - .01, h, riche))
    for s in (-1, 1): poser(e, f'{nom} retour', GC, s * demi, y, z, math.pi / 2)
balcon('Balcon noble', -.70, 6.73, 1.02, L - .06, .54); balcon('Balcon attique', -.62, 16.08, 1.0, L - .06, .54)
for n, h in (('entresol', .72), ('trois', .82)):
    m = bibli('Garde-corps ' + n, motif(1.25, h, True))
    for x in AXES: poser(m, 'Garde-corps ' + n, GC, x - .625, .05, N[n][1])


# ─────────────────────────────── croisées ───────────────────────────────
def croisee(l, h, imposte=0., allege=.0, trav=1, rideau=True, mat='bois_croisee'):
    """Porte-fenêtre à deux vantaux : dormant, montants, jet d'eau, petits bois, battement, crémone. Origine : milieu de l'appui, y=0 au nu du dormant."""
    w = Lot(); B = mat; a = l / 2; ht = h - imposte if imposte else h; b = lambda *p: w.boite(B, *p)
    for s in (-1, 1): x = sorted((s * a, s * (a - .05))); b(*x, 0, .07, 0, h)
    b(-a, a, 0, .07, h - .05, h); b(-a, a, 0, .07, 0, .035)
    if imposte:
        b(-a, a, -.025, .07, ht - .05, ht + .03); b(-.03, .03, .005, .06, ht, h); w.boite('vitre', -a, a, .03, .036, ht, h)
        for s in (-1, 1): x0, x1 = sorted((s * .03, s * (a - .05))); [b(*p, .01, .055, ht + .03, h - .05) for p in ((x0, x0 + .035), (x1 - .035, x1))]; b(x0, x1, .01, .055, h - .10, h - .05)
    z1 = ht - .05
    for s in (-1, 1):
        x0, x1 = sorted((s * .004, s * (a - .05)))
        for p in ((x0, x0 + .055), (x1 - .055, x1)): b(*p, .012, .057, .035, z1)
        b(x0, x1, .012, .057, z1 - .06, z1); b(x0, x1, .012, .057, .035, .13 + allege)
        w.prisme(B, [(.02, .10), (-.03, .062), (-.03, .045), (.02, .045)], x0, x1)              # jet d'eau
        if allege: panneau(w, B, x0 + .07, x1 - .07, .15, .10 + allege, .012, .025)
        for i in range(1, trav + 1): z = .13 + allege + (z1 - .19 - allege) * i / (trav + 1); b(x0, x1, .018, .05, z - .013, z + .013)
        w.boite('vitre', x0, x1, .032, .038, .10 + allege, z1 - .03)
    w.prisme(B, [(-.028, .02), (-.02, -.008), (.02, -.008), (.028, .02)], .035, z1, 'z')
    w.tube('laiton', [(.0, -.0, .2), (0, -.0, .21)], .004, 5); w.tube('laiton', [(0, .065, .08), (0, .065, z1 - .04)], .007, 6)
    if rideau:                                                                            # voilages plissés
        for s in (-1, 1):
            n = 44; p = [(s * (.10 + (a - .12) * i / n), .16 + .022 * math.sin(i * 1.25) + .008 * math.sin(i * .5)) for i in range(n + 1)]
            for u, v in zip(p, p[1:]):
                e = lambda q, z: (q[0] + (s * .10 * (1 - min(1, z / h * 1.6)) if rideau == 2 else 0), q[1], z); w.face('voilage', [e(u, .03), e(v, .03), e(v, h - .02), e(u, h - .02)], (0, -1, 0))
    return w
CR = C['03 Croisées']
for n, imp, al, tr in (('entresol', 0, 0, 1), ('noble', .82, .42, 1), ('trois', 0, .0, 2), ('attique', 0, .36, 1)):
    _, ap, h, _, l = N[n]; v = [bibli(f'Croisée {n} {k}', croisee(l, h - ap, imp, al, tr, r)) for k, r in (('nue', 0), ('voilage', 1), ('drapée', 2))]
    for x in AXES: poser(random.choices(v, (3, 4, 3))[0], f'Croisée {n}', CR, x, TAB, ap)


# ─────────────────────────────── toiture en zinc ───────────────────────────────
T = Lot(); Z0 = 20.22; YC = 3.30
def prof(z):
    """Recul du brisis galbé (quart d'ellipse relevé sur l'élévation) à la hauteur z."""
    t = min(1, max(0, (z - Z0) / (FAITE - Z0))); return .16 + (YC - .16) * (1 - math.sqrt(max(0, 1 - t ** 2.3)))
zs = [Z0 + (FAITE - Z0) * math.sin(math.pi / 2 * i / 22) for i in range(23)]
av = [(prof(z), z) for z in zs]; ar = [(D - y, z) for y, z in av][::-1]; crete = (D / 2, 26.55)
coupe = av + [crete] + ar; ab = [0]
for a, b in zip(coupe, coupe[1:]): ab.append(ab[-1] + math.dist(a, b))
XR = L - .30                                                                              # entre les murs pignons
BRIS = [(x, 20.22, 1.42, 2.62) for x in AXES]; OEIL = [((a + b) / 2, 23.98, 1.0, 1.35) for a, b in zip(AXES, AXES[1:])]
nx = round(2 * XR / .5); us = [-XR + 2 * XR * i / nx for i in range(nx + 1)]
for i, (a, b) in enumerate(zip(coupe, coupe[1:])):
    T.face('zinc', [(-XR, *a), (XR, *a), (XR, *b), (-XR, *b)], (0, a[1] - b[1] and (-1 if i < len(av) else 1) * .2, 1) if abs(a[1] - b[1]) < 1 else (0, 0, 1), uv=lambda p, i=i, a=a: (p.x / 2, (ab[i] if abs(p.y - a[0]) + abs(p.z - a[1]) < 1e-5 else ab[i + 1]) / 2))
def libre(x, z): return not any(abs(x - q) < l / 2 + .03 and z0 - .1 < z < z0 + h + .1 for q, z0, l, h in BRIS + OEIL)
for x in us:                                                                              # tasseaux tous les 50 cm, interrompus aux lucarnes
    run = []
    for y, z in coupe + [None and 0 or (None, None)]:
        ok = y is not None and (libre(x, z) or y > YC + .2)
        if ok: run.append((x, y, z))
        elif len(run) > 1:
            T.tranches('zinc', [[(x - .02, p[1] + dy * -.01, p[2] - .01), (x + .02, p[1], p[2] - .01), (x + .014, p[1] + dy * .042, p[2] + dz * .042), (x - .014, p[1] + dy * .042, p[2] + dz * .042)] for p in run for dy, dz in [(lambda t: (-math.cos(t), max(.15, math.sin(t))))(math.pi / 2 * min(1, max(0, (p[2] - Z0) / (FAITE - Z0))) ** 1.6) if p[1] < D / 2 - .1 else (0 if p[1] < D / 2 + .1 else math.cos(math.pi / 2 * min(1, (p[2] - Z0) / (FAITE - Z0)) ** 1.6), max(.15, math.sin(math.pi / 2 * min(1, (p[2] - Z0) / (FAITE - Z0)) ** 1.6)))]]); run = []
        else: run = []
for s in (0, 1):                                                                          # chéneaux, bourrelet de brisis
    Y = lambda y: D - y if s else y
    T.prisme('zinc', [(Y(-.42), 20.02), (Y(-.44), 20.17), (Y(-.40), 20.19), (Y(-.37), 20.07), (Y(.10), 20.07), (Y(.17), 20.30), (Y(.22), 20.30), (Y(.22), 20.0), (Y(-.30), 20.0)], -L, L)
    y = prof(23.38); T.tranches('zinc', [[(x, Y(y - .03) + .06 * math.cos(a), 23.38 + .055 * math.sin(a)) for a in (2 * math.pi * j / 10 for j in range(10))] for x in (-XR, XR)])
T.tranches('zinc', [[(x, D / 2 + .09 * math.cos(a), 26.56 + .07 * math.sin(a)) for a in (2 * math.pi * j / 10 for j in range(10))] for x in (-XR, XR)])

def joues(x, l, z0, z1, yf, lot, mat='zinc', ep=.05):
    """Joues de lucarne : du devant jusqu'au brisis."""
    for s in (-1, 1):
        a, b = sorted((x + s * l / 2, x + s * (l / 2 - ep))); k = 8; q = [z0 + (z1 - z0) * i / k for i in range(k + 1)]
        lot.prisme(mat, [(yf, z0), (yf, z1)] + [(max(yf + .02, prof(z) + .05), z) for z in q[::-1]], a, b)
def lambrequin(u, v):
    """Lambrequin en fonte découpée."""
    b = -1 + .55 * abs(math.sin(math.pi * u * 3.5)); 
    if v < b: return 0
    return .012 + .014 * abs(math.cos(math.pi * u * 7) * math.cos(3 * v)) if not (math.hypot((u * 7 % 2 - 1) * .5, v - .1) < .20) else 0
lu = bibli('Croisée brisis', croisee(1.16, 2.24, 0, .30, 1, 1))
for x, z, l, h in BRIS:                                                                   # lucarnes du brisis
    yf = -.02; joues(x, l, z, z + h, yf, T)
    for s in (-1, 1): a, b = sorted((x + s * .58, x + s * .73)); T.boite('bois_croisee', a, b, yf - .04, yf + .12, z, z + h); panneau(T, 'bois_croisee', a + .025, b - .025, z + .25, z + h - .25, yf - .04, .02)
    T.boite('bois_croisee', x - .73, x + .73, yf - .04, yf + .12, z + 2.32, z + h); T.boite('bois_croisee', x - .73, x + .73, yf - .06, yf + .2, z - .02, z + .08)
    T.prisme('zinc', [(yf + .1, z + h), (yf - .06, z + h), (yf - .10, z + h + .05), (yf - .20, z + h + .09), (yf - .22, z + h + .16), (prof(z + h + .35) + .1, z + h + .32), (prof(z + h) + .1, z + h)], x - .84, x + .84)
    T.relief('bois_croisee', x - .72, z + h - .32, 1.44, .34, lambrequin, yf - .085, 84, 16, .006); poser(lu, 'Croisée brisis', CR, x, yf + .06, z + .08)
m = bibli('Garde-corps brisis', motif(1.16, .86, False))
for x, z, *_ in BRIS: poser(m, 'Garde-corps brisis', GC, x - .58, -.03, z + .08)

def volute_oeil(u, v):
    h = 0
    for a, b, r in ((.80, -.62, .20), (.70, .18, .15)):
        d = math.hypot(abs(u) - a, (v - b) * 1.1)
        if d < r: h = max(h, .03 + .05 * (.5 + .5 * math.cos(9 * d / r + math.atan2(v - b, abs(u) - a))) * (1 - (d / r) ** 6))
    if v > .55: c = math.hypot(u / .30, (v - .60) / .38); h = max(h, .09 * (.65 + .35 * abs(math.cos(6 * math.atan2(u, v - .5)))) * (1 - c * c) ** .5 if c < 1 else 0)
    return h
for x, z, l, h in OEIL:                                                                   # lucarnes en œil du terrasson, cintre plein
    yf = prof(z) - .16; r = l / 2 - .14; zc = z + h - .14 - r; joues(x, l - .06, z, zc + r * .5, yf, T)
    path = [(x - r, z + .08)] + [(x - r * math.cos(t), zc + r * math.sin(t)) for t in (math.pi * i / 18 for i in range(19))] + [(x + r, z + .08)]
    T.moulure('zinc', path, [(0, -.10), (0, .02), (.03, .045), (.09, .045), (.12, .075), (.15, .075), (.17, .03), (.17, -.10)], yf)
    T.boite('zinc', x - r - .22, x + r + .22, yf - .10, yf + .3, z - .02, z + .09)
    an = lambda y, e: [(x - (r + e), y, z)] + [(x - (r + e) * math.cos(t), y, zc + (r + e) * math.sin(t)) for t in (math.pi * i / 18 for i in range(19))] + [(x + r + e, y, z)]
    p, q = an(yf + .08, .16), an(YC + .3, .16)
    for i in range(len(p) - 1): T.face('zinc', [p[i], p[i + 1], q[i + 1], q[i]], (p[i][0] + p[i + 1][0] - 2 * x, 0, (p[i][2] + p[i + 1][2] - 2 * zc) if 0 < i < len(p) - 2 else 0))
    T.relief('zinc', x - .74, z + .04, 1.48, h + .16, volute_oeil, yf - .04, 64, 60, .012)
    e = [(a, yf + .06, b) for a, _, b in an(0, 0)]; T.face('vitre', e, (0, -1, 0)); T.face('ombre', [(a, b + .25, c) for a, b, c in e], (0, -1, 0))
    T.boite('bois_croisee', x - .025, x + .025, yf + .03, yf + .07, z + .06, zc + r); T.boite('bois_croisee', x - r, x + r, yf + .03, yf + .07, zc - .02, zc + .02)
    T.moulure('bois_croisee', path, [(-.045, -.07), (-.045, -.02), (.0, -.02), (.0, -.07)], yf)

def souche(x0, x1, y0, y1, z1, rangs):
    """Souche de cheminée adossée au pignon : brique, chaînes et couronnement en pierre, mitrons en terre cuite."""
    T.boite('brique', x0, x1, y0, y1, 20., z1); 
    for z, e, h in ((z1 - .75, .035, .10), (z1 - .04, .05, .08), (z1 + .04, .10, .10)): T.boite('pierre_moulure', x0 - e, x1 + e, y0 - e, y1 + e, z, z + h)
    n = round((y1 - y0) / .34)
    for i in range(n):
        for k in range(rangs):
            h = .42 + .16 * random.random(); c = (x0 + (x1 - x0) * (k + .5) / rangs, y0 + (y1 - y0) * (i + .5) / n, z1 + .13)
            T.tour('terre_cuite', c, [(.13, 0), (.13, .05), (.105, .07), (.09, h - .06), (.115, h - .05), (.115, h), (.075, h), (.07, h - .2)], 12)
            if random.random() < .4: T.tour('zinc', (c[0], c[1], c[2] + h - .05), [(.07, 0), (.07, .30), (.12, .32), (.03, .42), (.001, .43)], 10)
souche(-L + .02, -L + .62, 1.9, 4.9, 28.3, 1); souche(L - .62, L - .02, 6.9, 9.7, 28.3, 1); souche(3 * P / 2 - .25, 3 * P / 2 + .25, 4.2, 5.6, 28.5, 1)
for s in (-1, 1):                                                                         # pignons mitoyens et leurs solins
    a, b = sorted((s * L, s * (L - .32))); T.prisme('enduit_platre', [(0.02, 20.), *[(y - .12, z + .12) for y, z in av], (D / 2, 26.8), *[(y + .12, z + .12) for y, z in ar], (D - .02, 20.)], a, b)
    T.boite('enduit_platre', a, b, MUR, D - MUR, 0, 20.)
for s in (-1, 1): T.tube('zinc', [(s * (L - .10), -.36, 20.05), (s * (L - .10), -.10, 19.2), (s * (L - .10), -.10, 4.4)], .05, 10); T.tube('fer_forge', [(s * (L - .10), -.12, 4.45), (s * (L - .10), -.12, .15)], .058, 10)
T.objets('Toiture', C['05 Toiture'], MAT, 40)


# ─────────────────────────────── façade sur cour (enduit au plâtre, persiennes) ───────────────────────────────
f = Lot(); XC = [-7.2, -4.4, -1.6, 4.4, 7.2]; ESC = 1.55; K = C['06 Façade cour']
lev = [(0., 4., 1.0, 3.1), (4., 6.75, 4.55, 6.3), (6.75, 11.76, 7.65, 10.4), (11.76, 16.10, 12.65, 15.0), (16.10, 20., 16.95, 19.0)]
esc = lambda a, b: (ESC, 1.3, a + (b - a) * .55, a + (b - a) * .55 + 1.75, .2)
for a, b, ap, h in lev:
    mur(f, 'enduit_platre', -L, L, a, b, [(x, 1.1, ap, h, 0) for x in XC] + [(ESC, 1.3, .1, 2.7, .2) if a == 0 else (ESC, 1.3, a + .75, a + 2.45, .2)], D, 1, tab=.2)
    if a: f.prisme('pierre_moulure', [(D + y * -1, z) for y, z in corniche(a + .1, .10, .16)], -L, L)
    for x in XC: f.boite('pierre_moulure', x - .64, x + .64, D - .05, D + .07, ap - .08, ap)
f.prisme('pierre_moulure', [(D - y, z) for y, z in corniche(20.02, .42, .34)], -L, L)
for x in (-L + .5, 3.0): f.tube('zinc', [(x, D + .36, 20.05), (x, D + .10, 19.3), (x, D + .10, .1)], .055, 10)
f.objets('Cour', K, MAT)
def persienne(l, h):
    w = Lot(); B = 'bois_persienne'
    for a, b, c, d in ((0, .06, 0, h), (l - .06, l, 0, h), (0, l, 0, .1), (0, l, h - .08, h), (0, l, h * .5 - .04, h * .5 + .04)): w.boite(B, a, b, 0, .035, c, d)
    n = int(h / .058)
    for i in range(2, n - 1): z = i * h / n; w.prisme(B, [(.004, z), (.031, z - .034), (.031, z - .024), (.004, z + .010)], .05, l - .05)
    return w
for a, b, ap, h in lev:
    m = bibli('Croisée cour', croisee(1.1, h - ap, 0, 0, 2, 1)); v = bibli('Persienne', persienne(.54, h - ap - .03))
    for x in XC:
        poser(m, 'Croisée cour', K, x, D - .2, ap, math.pi)
        if a:
            for s in (-1, 1): poser(v, 'Persienne', K, x + (.56 if s > 0 else -1.10), D + .025, ap + .015)
    m = bibli('Croisée escalier', croisee(1.3, 1.7 if a else 2.6, 0, .0 if a else .8, 2, 0)); poser(m, 'Croisée escalier', K, ESC, D - .2, a + .75 if a else .1, math.pi)
    if a:
        g = bibli('Garde-corps cour', motif(1.1, min(.85, 1.05 - ap + a + .3), False))
        for x in XC: poser(g, 'Garde-corps cour', GC, x - .55, D - .06, ap)


# ─────────────────────────────── intérieur (plan en enfilade, gros murs, escalier) ───────────────────────────────
f = Lot(); R = L - .32; Y1 = 5.45
planchers = [a for a, *_ in lev] + [20., 23.4]; esx, esy, er = ESC, 9.55, 1.75
for z in planchers:
    for x0, x1, y0, y1 in ((-R, R, MUR, 7.7), (-R, esx - er, 7.7, D - MUR), (esx + er, R, 7.7, D - MUR)):
        if z == 23.4: y0 = max(y0, .8); y1 = min(y1, D - .8)
        f.boite('interieur', x0, x1, y0, y1, z - .32, z - .02); f.boite('parquet', x0, x1, y0, y1, z - .02, z + .003)
def cloison(x0, x1, y0, y1, z0, z1, portes=()):
    """Mur intérieur percé de portes (position le long du mur, largeur)."""
    lx = x1 - x0 > y1 - y0; q = x0 if lx else y0; B = lambda a, b, c, d: f.boite('interieur', *((a, b, y0, y1) if lx else (x0, x1, a, b)), c, d)
    for p, w in sorted(portes): B(q, p - w / 2, z0, z1); B(p - w / 2, p + w / 2, min(z1 - .1, z0 + 2.4), z1); q = p + w / 2
    B(q, x1 if lx else y1, z0, z1)
for (a, *_), b in zip(lev, [q[0] for q in lev[1:]] + [20.]):
    z0, z1 = a + .003, b - .32
    cloison(-R, R, Y1, Y1 + .40, z0, z1, [(-6.4, .9), (-1.28, 1.4), (2.56, .9), (6.4, .9)])       # mur de refend
    for x in (-3 * P / 2, P / 2, 3 * P / 2): cloison(x - .08, x + .08, MUR, Y1, z0, z1, [(1.35, 1.3)])    # enfilade des réceptions
    cloison(-R, R, 7.35, 7.5, z0, z1, [(-7.2, .8), (-4.4, .8), (-1.6, .8), (esx, 1.6), (4.4, .8), (7.2, .8)])
    for x in (-5.8, -3.0, esx - er - .3, esx + er + .3, 5.8): cloison(x - .06, x + .06, 7.5, D - MUR, z0, z1)
    n = 22; h = b - a                                                                     # escalier tournant à noyau évidé
    if a < 16:
        for i in range(n):
            t = lambda j: math.radians(-60 - 300 * j / n); p = [(esx + r * math.cos(t(j)), esy + r * math.sin(t(j))) for r, j in ((.42, i), (er, i), (er, i + 1), (.42, i + 1))]
            f.prisme('parquet', p, a + h * i / n, a + h * (i + 1) / n, 'z')
f.objets('Interieur', C['07 Intérieur'], MAT)

f = Lot()
f.boite('granit', -60, 60, -4.2, 0, -.30, 0); f.boite('granit', -60, 60, -4.5, -4.2, -.3, .0); f.boite('asphalte', -60, 60, -16, -4.5, -.35, -.14); f.boite('granit', -L - 6, L + 6, 0, D + 8, -.30, -.01); f.boite('asphalte', -2000, 2000, -2000, 2000, -.5, -.36)
f.objets('Rue', C['rue'], MAT)

# ─────────────────────────────── export ───────────────────────────────
tri = 0; uniques = {}
for o in IMM.all_objects: o.data.calc_loop_triangles(); k = len(o.data.loop_triangles); tri += k; uniques[o.data.name] = k
print(f'BILAN objets={len(IMM.all_objects)} maillages={len(uniques)} triangles={tri} uniques={sum(uniques.values())}')
if '--sans-export' not in sys.argv:
    bpy.ops.object.select_all(action='DESELECT')
    for o in IMM.all_objects: o.select_set(True)
    bpy.ops.export_scene.gltf(filepath=f'{RACINE}/immeuble_haussmannien.glb', use_selection=True, export_apply=True, export_image_format='AUTO', export_tangents=False,
                              export_draco_mesh_compression_enable=False)

# Patine, propre à Blender (AO + ruissellement) : ajoutée après l'export pour laisser au .glb des matériaux glTF purs
for n, force in (('pierre_taille', .95), ('pierre_moulure', .95), ('enduit_platre', .85), ('zinc', .4)):
    t = MAT[n].node_tree; A = t.nodes.new; lie = t.links.new; b = t.nodes['Principled BSDF']; src = b.inputs['Base Color'].links[0].from_socket
    ao = A('ShaderNodeAmbientOcclusion'); ao.inputs['Distance'].default_value = .7; ao.samples = 6
    co = A('ShaderNodeTexCoord'); mp = A('ShaderNodeMapping'); mp.inputs['Scale'].default_value = (3.2, 3.2, .22); bn = A('ShaderNodeTexNoise'); bn.inputs['Detail'].default_value = 5; bn.inputs['Scale'].default_value = 1.
    r1 = A('ShaderNodeMapRange'); r1.inputs[1].default_value = .97; r1.inputs[2].default_value = .35
    r2 = A('ShaderNodeMapRange'); r2.inputs[1].default_value = .42; r2.inputs[2].default_value = .72; r2.inputs[3].default_value = .4
    mu = A('ShaderNodeMath'); mu.operation = 'MULTIPLY'; m2 = A('ShaderNodeMath'); m2.operation = 'MULTIPLY'; m2.inputs[1].default_value = force
    mx = A('ShaderNodeMix'); mx.data_type = 'RGBA'; mx.blend_type = 'MULTIPLY'; mx.inputs['B'].default_value = (.23, .20, .165, 1)
    geo = A('ShaderNodeNewGeometry')
    lie(geo.outputs['Position'], mp.inputs[0]); lie(mp.outputs[0], bn.inputs['Vector']); lie(ao.outputs['AO'], r1.inputs[0]); lie(bn.outputs[0], r2.inputs[0]); lie(r1.outputs[0], mu.inputs[0]); lie(r2.outputs[0], mu.inputs[1])
    lie(mu.outputs[0], m2.inputs[0]); lie(m2.outputs[0], mx.inputs['Factor']); lie(src, mx.inputs['A']); lie(mx.outputs['Result'], b.inputs['Base Color'])

# vitrage de rendu : transparence nette et reflet de Fresnel
t = MAT['vitre'].node_tree; A = t.nodes.new; tr, gl, fr, mx = A('ShaderNodeBsdfTransparent'), A('ShaderNodeBsdfGlossy'), A('ShaderNodeFresnel'), A('ShaderNodeMixShader')
tr.inputs[0].default_value = (.80, .86, .85, 1); gl.inputs['Roughness'].default_value = .02; fr.inputs[0].default_value = 1.6
for a, b in ((fr.outputs[0], mx.inputs[0]), (tr.outputs[0], mx.inputs[1]), (gl.outputs[0], mx.inputs[2]), (mx.outputs[0], next(n for n in t.nodes if n.type == 'OUTPUT_MATERIAL').inputs[0])): t.links.new(a, b)

# mitoyens : le même immeuble en instances, alignement des balcons et corniches voulu par Haussmann (masqués par défaut)
MI = coll('09 Mitoyens'); MI.hide_render = MI.hide_viewport = True
for i in (-2, -1, 1, 2): o = bpy.data.objects.new(f'Mitoyen {i:+d}', None); o.instance_type = 'COLLECTION'; o.instance_collection = IMM; o.location.x = i * 2 * L; MI.objects.link(o)

# lumière et caméras
w = bpy.data.worlds.new('Ciel'); sc.world = w; w.use_nodes = True; t = w.node_tree; s = t.nodes.new('ShaderNodeTexSky'); s.sky_type = 'MULTIPLE_SCATTERING'
s.sun_elevation = math.radians(38); s.sun_rotation = math.radians(222); s.sun_size = math.radians(1.2); s.sun_intensity = .55; t.links.new(s.outputs[0], t.nodes['Background'].inputs[0]); t.nodes['Background'].inputs[1].default_value = .095
def camera(nom, pos, vise, ortho=0, focale=35, decal=0):
    from mathutils import Vector
    c = bpy.data.cameras.new(nom); o = bpy.data.objects.new(nom, c); sc.collection.objects.link(o); o.location = pos; o.rotation_euler = (Vector(vise) - Vector(pos)).to_track_quat('-Z', 'Y').to_euler()
    c.clip_end = 5000; c.lens = focale; c.shift_y = decal
    if ortho: c.type = 'ORTHO'; c.ortho_scale = ortho
    return o
sc.camera = camera('Face', (0, -34, 9), (0, 0, 9), focale=40, decal=.16)
camera('Rue', (-15.5, -21, 1.7), (-.6, 0, 1.7), focale=26, decal=.33)
camera('Detail balcon', (-7.2, -6.2, 8.1), (-3.6, 0, 8.6), focale=36)
camera('Detail porte', (-2.6, -6.2, 1.7), (-.9, 0, 2.05), focale=32)
camera('Detail toit', (-9, -11, 25), (-3.2, 1, 22.3), focale=40)
camera('Cour', (-11, D + 19, 7), (0, D, 10.5), focale=26)
camera('Plan face', (0, -30, 14.3), (0, 0, 14.3), 31); camera('Plan coupe', (-AXES[4], 6, 14.3), (30, 6, 14.3), 31); camera('Plan cour', (0, D + 30, 14.3), (0, D, 14.3), 31); camera('Plan etage', (0, D / 2, 40), (0, D / 2 + 1e-4, 0), 22)
sc.render.engine = 'CYCLES'; sc.cycles.samples = 96; sc.cycles.use_denoising = True; sc.view_settings.view_transform = 'AgX'; sc.view_settings.look = 'AgX - Medium High Contrast'
sc.render.resolution_x, sc.render.resolution_y = 1400, 1800
if '--sans-export' not in sys.argv: bpy.ops.wm.save_as_mainfile(filepath=f'{RACINE}/immeuble_haussmannien.blend', relative_remap=True, compress=True)
