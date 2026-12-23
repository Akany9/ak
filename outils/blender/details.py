# Petits détails posés sur les armes : inscriptions, vis, goupilles, rivets, boutons, leviers, stries, quadrillage. Chaque détail est projeté par lancer de rayon sur la pièce la plus extérieure et la suit (corps, chargeur ou culasse).
# Lettres de sélecteur, dénominations et emplacements : usages publics des modèles réels ; numéros de série inventés, aucun logo de fabricant. DÉCLARÉ.
import math

import bmesh
import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree

import formes

# face regardée → (départ du rayon, direction de lecture, haut, normale sortante), en (x, y, z) de l'arme
FACES = {
    'D': (lambda a, b: (400, b, a), (0, 0, 1), (0, 1, 0), (1, 0, 0)),          # côté droit : (z, y)
    'G': (lambda a, b: (-400, b, a), (0, 0, -1), (0, 1, 0), (-1, 0, 0)),       # côté gauche : (z, y)
    'H': (lambda a, b: (a, 600, b), (1, 0, 0), (0, 0, 1), (0, 1, 0)),          # dessus : (x, z)
    'A': (lambda a, b: (a, b, -2500), (1, 0, 0), (0, 1, 0), (0, 0, -1)),       # arrière : (x, y)
}
CARACTERES = {}


def lettres(texte):
    """Texte → triangles du plan (police intégrée de Blender), hauteur de capitale 1, centré."""
    if texte not in CARACTERES:
        c = bpy.data.curves.new('t', 'FONT')
        c.body, c.align_x, c.align_y, c.resolution_u, c.size = texte, 'CENTER', 'CENTER', 1, 1.42
        o = bpy.data.objects.new('t', c)
        bpy.context.scene.collection.objects.link(o)
        me = bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get()))
        CARACTERES[texte] = ([(v.co.x, v.co.y) for v in me.vertices], [tuple(p.vertices) for p in me.polygons])
        bpy.data.objects.remove(o)
        bpy.data.curves.remove(c)
        bpy.data.meshes.remove(me)
    return CARACTERES[texte]


class Poseur:
    def __init__(self, a):
        self.a = a
        a.details = {p: bmesh.new() for p in formes.PARTIES}
        self.arbres = {p: BVHTree.FromBMesh(b) for p, b in a.bm.items() if len(b.faces)}

    def pose(self, f, a, b):
        """Partie touchée et point de surface."""
        d, _, _, n = FACES[f]
        o, u = formes.B(*d(a, b)), -formes.B(*n)
        t = [(h[3], p, h[0]) for p, t in self.arbres.items() for h in [t.ray_cast(o, u)] if h[0] is not None]
        if not t:
            return None
        _, p, q = min(t, key=lambda x: x[0])
        return p, q

    def plan(self, f, a, b, q):
        """Point (a, b) de la face à la profondeur de q."""
        d, _, _, n = FACES[f]
        N = formes.B(*n)
        P = formes.B(*d(a, b))
        return P - N * N.dot(P - q)

    def face(self, p, vs, mat):
        bm = self.a.details[p]
        try:
            g = bm.faces.new(vs)
        except ValueError:
            return None
        g.material_index = formes.M[mat]
        return g

    def relief(self, f, pts, h=1.2, mat='bruni', biseau=0.35, enfonce=1.5, centre=None):
        """Polygone (coordonnées de la face) en saillie de h."""
        c = centre or (sum(p[0] for p in pts) / len(pts), sum(p[1] for p in pts) / len(pts))
        r = self.pose(f, *c)
        if r is None:
            return self
        p, q = r
        bm, N = self.a.details[p], formes.B(*FACES[f][3])
        cc = self.plan(f, *c, q)
        P = [self.plan(f, *x, q) for x in pts]
        s = max((x - cc).length for x in P)
        k = max(0.55, 1 - biseau / max(0.5, s * 0.7))
        R = [[bm.verts.new(x - N * enfonce) for x in P], [bm.verts.new(x + N * (h - min(biseau, h * 0.6))) for x in P], [bm.verts.new(cc + (x - cc) * k + N * h) for x in P]]
        n = len(P)
        F = [self.face(p, R[2], mat)]
        for u, v in zip(R, R[1:]):
            F += [self.face(p, (u[i], u[(i + 1) % n], v[(i + 1) % n], v[i]), mat) for i in range(n)]
        F = [x for x in F if x]
        m = F[0].calc_center_median()
        F[0].normal_update()
        if F[0].normal.dot(N) < 0:
            for x in F:
                x.normal_flip()
        del m
        return self

    def rond(self, f, a, b, r, h=0.8, mat='bruni', cotes=12):
        return self.relief(f, [(a + r * math.cos(2 * math.pi * i / cotes), b + r * math.sin(2 * math.pi * i / cotes)) for i in range(cotes)], h, mat, min(0.6, r * 0.25))

    def vis(self, f, a, b, r=3.2, h=0.7, mat='bruni', angle=0.5):
        """Tête de vis fendue : la fente est une bande sombre posée au ras."""
        self.rond(f, a, b, r, h, mat)
        c, s = math.cos(angle), math.sin(angle)
        L, e = r * 0.82, max(0.28, r * 0.13)
        r0 = self.pose(f, a, b)
        if r0:
            p, q = r0
            N = formes.B(*FACES[f][3])
            v = [self.a.details[p].verts.new(self.plan(f, a + x * c - y * s, b + x * s + y * c, q) + N * (h + 0.04)) for x, y in ((-L, -e), (L, -e), (L, e), (-L, e))]
            g = self.face(p, v, 'noir')
            g.normal_update()
            if g.normal.dot(N) < 0:
                g.normal_flip()
        return self

    def texte(self, f, a, b, haut, t, mat='marquage', tourne=False, sortie=0.12):
        """Inscription qui épouse la surface ; haut : hauteur des capitales en mm ; tourne : lecture le long du canon pour les faces H et A."""
        r = self.pose(f, a, b)
        if r is None:
            return self
        p, q = r
        N = formes.B(*FACES[f][3])
        sens = -1 if f == 'G' else 1
        V, F = lettres(t)
        T = self.arbres[p]
        vs = []
        for x, y in V:
            x, y = x * haut, y * haut
            P = self.plan(f, a + (y if tourne else x * sens), b + (-x if tourne else y), q)
            h = T.ray_cast(P + N * 60, -N)
            vs.append(self.a.details[p].verts.new((h[0] if h[0] is not None and abs((h[0] - P).dot(N)) < 5 else P) + N * sortie))
        for g in F:
            g = self.face(p, [vs[i] for i in g], mat)
            if g:
                g.normal_update()
                if g.normal.dot(N) < 0:
                    g.normal_flip()
        return self

    def stries(self, f, a0, a1, n, b0, b1, h=0.6, mat='bruni', part=0.45):
        """n nervures régulières entre a0 et a1."""
        e = (a1 - a0) / n
        for i in range(n):
            z = a0 + e * (i + 0.5)
            self.relief(f, [(z - e * part / 2, b0), (z + e * part / 2, b0), (z + e * part / 2, b1), (z - e * part / 2, b1)], h, mat, 0.2, 0.6)
        return self

    def levier(self, f, a0, b0, a1, b1, l0=4, l1=3, h=2.0, mat='bruni', axe=True):
        """Levier plat de (a0, b0), son pivot, à (a1, b1)."""
        d = math.hypot(a1 - a0, b1 - b0)
        u, v = (a1 - a0) / d, (b1 - b0) / d
        T = [(math.cos(o), math.sin(o)) for o in [math.pi / 2 + math.pi * i / 6 for i in range(7)]]
        P = [(a0 + l0 * (c * u - s * v), b0 + l0 * (c * v + s * u)) for c, s in T] + [(a1 + l1 * (-c * u + s * v), b1 + l1 * (-c * v - s * u)) for c, s in T]
        self.relief(f, P, h, mat, 0.4, centre=(a0, b0))
        return self.vis(f, a0, b0, l0 * 0.62, h + 0.5, mat, 1.1) if axe else self

    def etoile(self, f, a, b, r, h=0.6, mat='bakelite'):
        P = [(a + (r if i % 2 == 0 else r * 0.42) * math.sin(math.pi * i / 5), b + (r if i % 2 == 0 else r * 0.42) * math.cos(math.pi * i / 5)) for i in range(10)]
        return self.relief(f, P, h, mat, 0.2)

    def deux(self, nom, *a, **k):
        for f in 'DG':
            getattr(self, nom)(f, *a, **k)
        return self


def serie(ident):
    """Numéro de série inventé, stable d'une fabrication à l'autre."""
    return str(1000 + sum((i + 7) * 131 * ord(c) for i, c in enumerate(ident)) % 8999)


def hausse(p, z0, z1, n, x=0, haut=2.4):
    """Graduations de portée sur la planche de hausse."""
    for i in range(n):
        z = z0 + (z1 - z0) * (i + 0.5) / n
        p.texte('H', x + (3.2 if i % 2 else -3.2), z, haut, str(i + 1))
        p.stries('H', x - 5.5, x + 5.5, 1, z + 1.5, z + 1.9, 0.12, 'marquage', 0.9)


def plaque_de_couche(p, haut, bas):
    p.vis('A', 0, haut - 12, 4.4, 0.7, angle=0.2).vis('A', 0, bas + 14, 4.4, 0.7, angle=1.2)
    p.stries('A', -14, 14, 1, (haut + bas) / 2 - 12, (haut + bas) / 2 + 12, 0.5, 'bruni', 0.8)


def kalach(p, i, sel=('АВ', 'ОД'), an='1974', garde='bakelite'):
    y = 62
    p.deux('rond', -34, 34, 2.8).deux('rond', -34, 52, 2.8).deux('rond', 134, 34, 2.8).deux('rond', 142, 46, 2.8).deux('rond', 122, 30, 2.4)
    p.deux('rond', 32, 36, 2.3, 0.9, 'acier_nu').deux('rond', 56, 40, 2.3, 0.9, 'acier_nu')
    p.rond('D', 8, y - 13, 6.5, 2.4).vis('D', 8, y - 13, 4, 3.0).relief('D', [(78, 41), (90, 39), (90, 48), (80, 49)], 3.4, 'bruni', 0.7)       # sélecteur : pivot, ergot
    p.texte('D', 98, 53, 5, sel[0]).texte('D', 98, 33, 5, sel[1]).rond('D', 92, 58, 1.4, 0.3, 'noir').rond('D', 92, 33, 1.4, 0.3, 'noir')
    p.texte('G', 122, 56, 4.6, serie(i)).texte('G', 122, 48, 3.8, an).texte('G', 60, 58, 4.4, {'akm': 'АКМ', 'akms': 'АКМС', 'ak74': 'АК-74', 'type_56': '56'}.get(i, i.upper()))
    p.deux('relief', [(100, 33), (112, 33), (112, 46), (100, 46)], 0.7, 'bruni', 0.6)                                                               # renfoncement au-dessus du chargeur
    p.texte('G', 6, y + 18, 3.6, serie(i)[1:]).texte('G', 40, 30, 3, serie(i))
    hausse(p, 172, 224, 10)
    p.relief('D', [(208, y + 32), (218, y + 32), (218, y + 40), (208, y + 40)], 3, 'bruni').relief('G', [(208, y + 32), (218, y + 32), (218, y + 40), (208, y + 40)], 3, 'bruni')
    p.levier('D', 176, y + 14, 200, y + 9, 5, 3.5, 2.2)                                                                                            # clavette du tube d'emprunt
    p.deux('rond', 440, y - 3, 2.2).deux('rond', 452, y - 3, 2.2)
    p.deux('vis', 2, -22, 4.0, 0.8, 'acier_nu')
    p.vis('H', 0, -56, 3.6)


def pistolet(p, i):
    a = p.a
    y = a.points['bouche'][1]
    L = {'makarov': (('G', 70, y - 2, 3.2, 'ПМ ' + serie(i)), ('G', 30, y - 13, 3, '1976')), 'tt33': (('G', 78, y - 3, 3.2, 'СССР 1941'), ('G', 40, y - 13, 3, 'ТТ ' + serie(i))),
         'browning_hp': (('G', 74, y + 1, 2.6, "FABRIQUE NATIONALE D'ARMES DE GUERRE"), ('G', 74, y - 3.5, 2.6, 'HERSTAL BELGIQUE'), ('D', 74, y - 2, 3, serie(i)), ('G', 116, y - 13, 2.8, 'CAL. 9 mm')),
         'star_bm': (('G', 72, y, 3, 'STAR  EIBAR  ESPAÑA'), ('G', 72, y - 5, 2.8, 'CAL. 9 mm P'), ('D', 74, y - 2, 3, serie(i))),
         'm1911a1': (('G', 82, y, 2.8, 'M 1911 A1  U.S. ARMY'), ('D', 60, y - 15, 2.6, 'UNITED STATES PROPERTY'), ('D', 104, y - 15, 2.6, 'No ' + serie(i) + '27')),
         'p38': (('G', 46, y - 3, 5, 'P.38'), ('G', 74, y - 3, 3.4, serie(i)), ('G', 84, y - 14, 2.8, serie(i) + ' a')), 'beretta_m9': (('G', 60, y - 4, 2.8, 'U.S. 9mm M9 - ' + serie(i)), ('D', 60, y - 4, 2.6, 'PB'))}[i]
    for t in L:
        p.texte(*t)
    ar = min(z for z, _ in ((v.co.y, 0) for v in a.bm['culasse'].verts))
    q, r, b = {'browning_hp': (62, 40, 0), 'm1911a1': (42, 24, -1), 'star_bm': (28, 6, -3), 'tt33': (46, 24, -6), 'p38': (32, 10, -7)}.get(i, (44, 24, 0))          # relevé sur les documents
    p.levier('G', q, y - 14 + b, r, y - 9.5 + b, 3.2, 3, 2.2).stries('G', r - 3, r + 6, 5, y - 12 + b, y - 7 + b, 2.6, 'bruni', 0.5)                                      # arrêtoir de culasse
    if i != 'tt33':
        s = {'makarov': y - 1, 'p38': y + 3, 'beretta_m9': y + 5}.get(i, y - 10)
        if i == 'm1911a1':
            ar, s = -30, 13
        p.levier('G', ar + 9, s, ar + 21, s - 5, 3.6, 2.8, 2.6).rond('G', ar + 23, s + 3, 1.1, 0.25, 'marquage')                                       # sûreté, point rouge ou blanc
    if i in ('browning_hp', 'star_bm', 'm1911a1', 'tt33', 'beretta_m9'):
        b, q = {'browning_hp': (13, -11), 'm1911a1': (20, -16), 'star_bm': (13, -8), 'tt33': (22, -16)}.get(i, (16, -14))                            # relevé sur les documents
        p.rond('G', b, q, 3.8, 2.2).rond('G', b, q, 2.6, 2.6).rond('D', b, q, 3, 0.8)                                             # poussoir du chargeur
    p.rond('D', 44, y - 14, 2.6, 1.2)
    c = (sum(z for z, _ in a.plaquettes) / len(a.plaquettes))
    if i in ('makarov', 'tt33'):
        for f in 'DG':
            p.rond(f, c, -36, 10.5, 0.5, 'bakelite' if i == 'makarov' else 'polymere', 20).etoile(f, c, -36, 8.4, 0.9, 'bakelite' if i == 'makarov' else 'polymere')
        if i == 'tt33':
            p.deux('texte', c, -20, 3.4, 'СССР')
    elif i in ('m1911a1', 'star_bm'):
        p.deux('vis', 0 if i == 'm1911a1' else -20, 0 if i == 'm1911a1' else 7, 3, 1.0).deux('vis', -24 if i == 'm1911a1' else -42, -75 if i == 'm1911a1' else -68, 3, 1.0, 'bruni', 1.0)
    elif i == 'browning_hp':
        p.deux('vis', -32, -32, 2.6, 0.8)
    elif i == 'p38':
        for f in 'DG':
            for k in range(11):
                b = -14 - k * 5.4
                z = c + 8 + (b + 14) * 0.16
                p.relief(f, [(z - 24, b), (z + 4, b), (z + 4, b + 2.6), (z - 24, b + 2.6)], 0.8, 'bakelite', 0.4)
    p.relief('H', [(-2.6, ar + 11), (-0.7, ar + 11), (-0.7, ar + 18), (-2.6, ar + 18)], 1.6, 'bruni', 0.2).relief('H', [(0.7, ar + 11), (2.6, ar + 11), (2.6, ar + 18), (0.7, ar + 18)], 1.6, 'bruni', 0.2)


def fusil(p, i, t, y=52, bagues=True):
    but = min(v.co.y for v in p.a.bm['corps'].verts)
    bz = p.a.points['anneau_ar']
    for f, z, b, h, s in t:
        p.texte(f, z, b, h, s)
    p.texte('G', 128, y + 9, 3.6, serie(i)).texte('D', 132, y + 9, 3.0, serie(i)[1:])
    p.deux('rond', 122, y - 22, 5.2, 0.7).deux('vis', 122, y - 22, 3.4, 1.0)                                                                       # vis traversière
    p.vis('D', -14, y - 14, 2.6).vis('G', 26, 24, 2.4)
    hausse(p, 184, 238, 8, 0, 2.6)
    p.deux('relief', [(196, y + 12), (204, y + 12), (204, y + 20), (196, y + 20)], 3, 'bruni')
    h = [v for v in p.a.bm['corps'].verts if v.co.y < but + 8]
    plaque_de_couche(p, max(v.co.z for v in h), min(v.co.z for v in h))
    p.texte('D', but + 70, bz[1] + 50, 6, 'A ' + serie(i)[:2], 'noir')
    p.vis('G', -30, y - 20, 2.4)


def detailler(a):
    """Pose les détails du modèle ; sans entrée connue, l'arme reste telle quelle."""
    i = a.id
    p = Poseur(a)
    n = serie(i)
    if i in ('akm', 'akms', 'ak74', 'type_56'):
        kalach(p, i, ('L', 'D') if i == 'type_56' else ('АВ', 'ОД'), {'akms': '1971', 'ak74': '1981', 'type_56': '1968'}.get(i, '1974'))
        if 'anneau_ar' in a.points and i != 'akms':
            b = {'akm': (57, -42), 'type_56': (35, -62), 'ak74': (64, -28)}[i]
            plaque_de_couche(p, *b)
            p.vis('D', -52, 40, 2.8).vis('G', -52, 40, 2.8)
        if i == 'ak74':
            p.deux('stries', -255, -140, 1, 12, 20, 0.4, 'stratifie', 0.9)
    elif i == 'r4_galil':
        kalach(p, i, ('A', 'R'), '1980')
        p.texte('G', -14, 58, 4.6, 'S').texte('G', -2, 58, 4.6, 'A').texte('G', 10, 58, 4.6, 'R').levier('G', -2, 48, 12, 44, 4.5, 3.4, 2.4).texte('G', 88, 40, 3.4, 'R4  5,56 mm')
        p.deux('stries', 200, 366, 14, 36, 58, 0.9, 'polymere', 0.5)
    elif i in ('makarov', 'tt33', 'browning_hp', 'star_bm', 'm1911a1', 'p38', 'beretta_m9'):
        pistolet(p, i)
    elif i == 'webley_mk6':
        p.texte('G', 100, 47, 3, 'WEBLEY').texte('G', 100, 42, 2.8, 'MARK VI  PATENTS').texte('D', 100, 44, 3, n).levier('G', -12, 40, -26, 56, 5, 3.4, 2.4).vis('G', 4, 22, 3).vis('G', 26, 14, 2.6).vis('D', 4, 22, 3).deux('vis', -38, -30, 3.6, 0.8).texte('D', 20, 50, 3, '1915')
    elif i == 'vz_58':
        p.texte('D', 40, 42, 5, '1').texte('D', 66, 42, 5, '30').levier('D', 52, 42, 40, 50, 5, 3.4, 2.4).texte('G', 110, 52, 4, 'vz. 58').texte('G', 110, 45, 3.6, n + '  66').deux('rond', 32, 34, 2.4, 0.8, 'acier_nu').deux('rond', 150, 36, 2.8).deux('rond', -34, 40, 2.8).deux('vis', -2, -20, 3.6, 0.8, 'acier_nu')
        hausse(p, 122, 172, 8)
        plaque_de_couche(p, 36, -72)
    elif i == 'r1_fal':
        p.texte('G', 88, 50, 4, 'R1  7,62 mm').texte('G', 88, 43, 3.6, n).texte('G', 18, 38, 4.4, 'S').texte('G', 6, 30, 4.4, 'R').texte('G', 34, 32, 4.4, 'A').levier('G', 20, 30, 34, 24, 4.5, 3.2, 2.6)
        p.deux('rond', 40, 38, 2.6, 0.8, 'acier_nu').deux('rond', 112, 34, 4, 0.9).vis('D', 112, 34, 3, 1.2).deux('rond', 186, 50, 3).vis('G', -20, 62, 3).rond('D', -40, 56, 4, 1.4)
        p.levier('G', 204, 40, 190, 30, 4, 3, 2.2).deux('vis', 262, 52, 3.6).deux('stries', 126, 186, 4, -70, 26, 0.7, 'phosphate', 0.35).deux('vis', -20, -30, 3.4)
        plaque_de_couche(p, 57, -62)
    elif i == 'hk_g3a3':
        p.texte('G', 150, 58, 4, 'G3A3').texte('G', 178, 58, 3.6, n).texte('G', 8, 27, 5, 'S').texte('G', 22, 32, 5, 'E').texte('G', 36, 26, 5, 'F').levier('G', 20, 21, 34, 14, 4.5, 3.2, 2.6)
        p.deux('rond', -36, 44, 4.2, 1.2).deux('rond', -36, 78, 4.2, 1.2).deux('rond', 50, 22, 2.4, 0.8, 'acier_nu').deux('rond', 74, 28, 3, 1.0).rond('D', 108, 20, 4, 1.6)
        p.deux('stries', 138, 198, 4, -72, 26, 0.7, 'phosphate', 0.35).deux('stries', -250, -120, 8, 20, 50, 0.6, 'polymere', 0.4).texte('D', 74, 82, 3.2, 'Kal. 7,62 mm x 51')
        for k in range(4):
            p.texte('G', -46 + k * 6, 103, 2.8, '1234'[k])
    elif i == 'm16a2':
        p.texte('G', 104, 42, 3.4, 'M16A2').texte('G', 104, 36, 3, 'CAL. 5.56 MM').texte('G', 104, 30, 3, n + '041').texte('G', 14, 50, 2.8, 'SAFE').texte('G', 26, 40, 2.8, 'SEMI').texte('G', 14, 32, 2.8, 'BURST').levier('G', 12, 42, 0, 42, 4.4, 3.2, 2.6)
        p.rond('D', 78, 36, 4.6, 2.2).stries('D', 74, 82, 4, 32.5, 39.5, 2.7, 'phosphate', 0.5).levier('G', 72, 52, 76, 40, 5, 4, 2.4).deux('rond', -36, 44, 3.4, 1).deux('rond', 142, 44, 3.4, 1).deux('rond', 34, 38, 2, 0.7, 'acier_nu').deux('rond', 50, 44, 2, 0.7, 'acier_nu')
        p.rond('D', 8, 116, 7, 3).stries('D', 2, 14, 6, 111, 121, 3.4, 'phosphate', 0.5).relief('D', [(92, 58), (106, 58), (112, 76), (92, 76)], 5, 'phosphate', 1.2).rond('D', 34, 78, 6, 4)
        p.deux('stries', 84, 128, 4, -110, 6, 0.6, 'phosphate', 0.4)
    elif i == 'sks_45':
        fusil(p, i, (('G', 60, 62, 4, n), ('G', 90, 62, 3.6, '1954 г.'), ('D', 128, 54, 3, n[1:])))
        p.levier('D', 6, 6, -4, -4, 3.4, 2.6, 2.2).deux('rond', 142, 56, 2.8)
    elif i == 'svd_dragunov':
        p.texte('G', 172, 52, 4.4, 'СВД').texte('G', 172, 44, 3.6, n + '  1978').rond('D', 24, 49, 6, 2.2).vis('D', 24, 49, 4, 2.8).relief('D', [(24, 46), (92, 40), (92, 47), (28, 53)], 1.8, 'bruni', 0.5).relief('D', [(82, 40), (92, 39), (92, 48), (84, 49)], 3.4)
        p.texte('D', 104, 53, 4.4, 'П').texte('D', 104, 34, 4.4, 'О').deux('rond', 36, 36, 2.3, 0.9, 'acier_nu').deux('rond', 60, 40, 2.3, 0.9, 'acier_nu').deux('rond', 200, 40, 2.8).deux('rond', -8, 36, 2.8)
        p.relief('G', [(30, 34), (120, 34), (112, 46), (38, 46)], 4, 'bruni', 0.8).deux('stries', 140, 200, 3, -40, 22, 0.8, 'bruni', 0.4)
        hausse(p, 250, 306, 10)
    elif i in ('m1_garand', 'm1_carbine'):
        fusil(p, i, (('H', 0, 6, 2.6, 'U.S. RIFLE'), ('H', 0, 0, 2.6, 'CAL. .30 M1')) if i == 'm1_garand' else (('H', 0, 4, 2.4, 'U.S. CARBINE'), ('H', 0, -2, 2.4, 'CAL. .30 M1')), 54 if i == 'm1_garand' else 46)
        p.deux('rond', 34, 70 if i == 'm1_garand' else 60, 7.5, 4, 'bruni').deux('stries', 27, 41, 6, 65 if i == 'm1_garand' else 55, 75 if i == 'm1_garand' else 65, 4.4, 'bruni', 0.5)
    elif i in ('lee_enfield_no4', 'smle_mk3', 'kar98k', 'gewehr_98', 'mosin_m44', 'mosin_m1891', 'mosin_9130', 'hunting_bolt_308'):
        T = {'lee_enfield_no4': (('G', 60, 58, 3.6, 'No 4 MK I'), ('G', 92, 58, 3.2, '1943')), 'smle_mk3': (('D', -56, 24, 3, 'SHT. L.E.'), ('D', -56, 18, 3, 'III  1917')), 'kar98k': (('G', 70, 58, 4, 'Mod. 98'), ('H', 0, 132, 3.4, '1941')), 'gewehr_98': (('G', 70, 58, 4, 'Gew. 98'), ('H', 0, 132, 3.4, '1915')),
             'mosin_m44': (('H', 0, 134, 3.2, '1944 г.'), ('H', 0, 126, 3, n)), 'mosin_m1891': (('H', 0, 134, 3.2, '1915 г.'), ('H', 0, 126, 3, n)), 'mosin_9130': (('H', 0, 134, 3.2, '1939 г.'), ('H', 0, 126, 3, n)), 'hunting_bolt_308': (('G', 190, 50, 3.4, 'CAL. .308 WIN'),)}[i]
        fusil(p, i, T, 50 if i == 'hunting_bolt_308' else 52)
        b = min(v.co.y for v in a.bm['corps'].verts)
        if i in ('kar98k', 'gewehr_98'):
            p.deux('rond', b + 105, -34, 9, 0.7, 'bruni', 18).deux('rond', b + 105, -34, 4, 0.9, 'noir').levier('G', 118, 60, 104, 60, 4, 3.4, 3)          # disque de démontage, arrêtoir de culasse
        elif i == 'smle_mk3':
            p.rond('D', b + 62, -38, 12.5, 0.6, 'laiton', 24).texte('D', b + 62, -35, 4, 'R.A.', 'noir').texte('D', b + 62, -42, 3.4, n, 'noir').levier('G', -8, 48, -18, 58, 4, 3, 2.6)
        elif i == 'lee_enfield_no4':
            p.levier('G', -8, 48, -18, 58, 4, 3, 2.6).deux('rond', b + 100, -40, 5, 0.6, 'laiton')
        elif i[:5] == 'mosin':
            for f in 'DG':
                for z, h in ((b + 110, -26), (330, 28)):
                    p.relief(f, [(z - 13, h - 5), (z + 13, h - 5), (z + 13, h + 5), (z - 13, h + 5)], 0.6, 'bruni', 0.5).relief(f, [(z - 9, h - 2.4), (z + 9, h - 2.4), (z + 9, h + 2.4), (z - 9, h + 2.4)], 0.8, 'noir', 0.1)
            p.vis('D', 98, -4, 2.6).vis('G', 98, -4, 2.6)
    elif i == 'bar_m1918':
        p.texte('H', 0, 180, 2.8, 'M1918A2').texte('H', 0, 172, 2.6, 'CAL. .30').texte('H', 0, 164, 2.8, n).levier('G', 26, 30, 14, 38, 4.5, 3.2, 2.6).texte('G', 8, 44, 3.6, 'S').texte('G', 20, 46, 3.6, 'A').texte('G', 34, 42, 3.6, 'F').deux('rond', 46, 26, 3, 0.8, 'acier_nu').deux('vis', 200, 30, 4).deux('stries', 250, 372, 18, 14, 42, 0.6, 'noyer', 0.45)
        plaque_de_couche(p, 48, -88)
    elif i in ('rpd', 'pkm', 'ss77', 'mg42', 'mg42_59', 'm60', 'dp28', 'bren_mk2'):
        y = a.points['bouche'][1]
        T = {'rpd': ('РПД', '1955'), 'pkm': ('ПКМ', '1977'), 'ss77': ('SS-77', '7,62 mm'), 'mg42': ('MG 42', '1943'), 'mg42_59': ('MG 42/59', '7,62 mm'), 'm60': ('MACHINE GUN 7.62 MM M60', 'U.S.'), 'dp28': ('ДП', '1943'), 'bren_mk2': ('BREN MK II', '1943')}[i]
        z = {'rpd': 60, 'pkm': 60, 'mg42': 10, 'mg42_59': 10, 'm60': -90, 'bren_mk2': 180, 'dp28': 170}.get(i, 70)
        p.texte('G', z, y - 2, 5, T[0]).texte('G', z, y - 10, 4, n + '  ' + T[1]).texte('D', z - 20, y - 16, 4, n)
        for k in (-26, 40, 160, 205):
            p.deux('rond', k, y - 24 if i != 'bren_mk2' else y - 50, 3, 0.8)
        p.deux('rond', 34, y - 20, 2.6, 0.9, 'acier_nu').levier('G', 8, y - 26, 24, y - 28, 4.5, 3.4, 2.4).vis('D', -14, y - 20, 3.4).vis('G', 120, y - 20, 3.4)
        p.deux('vis', -2, -24, 3.6, 0.8)
        p.stries('H', -14, 14, 1, 30 if i != 'm60' else -120, 34 if i != 'm60' else -116, 0.8, 'bruni', 0.9)
    elif i == 'uzi':
        p.texte('G', 24, 24, 4, 'A').texte('G', 12, 24, 4, 'R').texte('G', 0, 24, 4, 'S').relief('G', [(6, 27), (18, 27), (18, 32), (6, 32)], 3, 'polymere').texte('G', -96, 70, 4, 'UZI  9 mm').texte('G', -96, 38, 4, n)
        p.deux('rond', -38, 37, 6, 1.2).deux('rond', -38, 37, 3, 1.6).deux('rond', -66, 31, 4, 1.2).deux('rond', 56, 38, 2.4, 0.8).deux('rond', -140, 30, 4, 1.4).deux('stries', -24, 14, 12, -52, 12, 0.5, 'polymere', 0.4).stries('A', -9, 9, 5, -40, 10, 0.8, 'phosphate', 0.4).relief('G', [(4, -58), (14, -58), (14, -48), (4, -48)], 2.4, 'phosphate')
    elif i in ('fbp_m948', 'mat_49', 'sten_mk2', 'mp40', 'thompson', 'skorpion_vz61', 'ppsh41'):
        y = a.points['bouche'][1]
        T = {'fbp_m948': (120, 'F.B.P.  m/948', '9 mm'), 'mat_49': (40, 'MAT Mle 49  9 m/m', '1954'), 'sten_mk2': (150, 'STEN MK II', ''), 'mp40': (160, 'MP 40', '1941'), 'thompson': (50, 'SUBMACHINE GUN CAL .45 M1A1', 'U.S.'), 'skorpion_vz61': (40, 'vz. 61', '7,65'), 'ppsh41': (60, 'ППШ-41', '1943')}[i]
        p.texte('G', T[0], y + 4, 4, T[1]).texte('G', T[0], y - 4, 3.6, n + '  ' + T[2])
        p.deux('rond', 24, y - 28, 2.6, 0.9).deux('rond', 62, y - 28, 2.6, 0.9).deux('rond', -18, y - 24, 2.8)
        if i == 'thompson':
            p.levier('G', 8, y - 24, 20, y - 20, 4, 3, 2.6).texte('G', 24, y - 14, 2.8, 'FIRE').texte('G', -4, y - 14, 2.8, 'SAFE').levier('G', 40, y - 24, 54, y - 20, 4, 3, 2.6).texte('G', 56, y - 14, 2.8, 'FULL AUTO')
        elif i == 'skorpion_vz61':
            p.texte('G', 6, y - 14, 4, '1').texte('G', 18, y - 14, 4, '0').texte('G', 30, y - 14, 4, '20').levier('G', 18, y - 24, 30, y - 21, 4, 3, 2.4).vis('G', -4, -40, 3.6).vis('D', -4, -40, 3.6)
        elif i == 'ppsh41':
            p.vis('D', 180, y - 30, 3.6).vis('G', 180, y - 30, 3.6).rond('D', 216, y - 90, 12, 1.4)
            plaque_de_couche(p, 2, -100)
        elif i == 'mp40':
            p.deux('stries', 266, 296, 4, -190, -20, 0.6, 'bruni', 0.4).deux('rond', 281, y - 44, 5, 1.6).texte('D', 286, y - 60, 3.4, n)
        elif i == 'mat_49':
            p.deux('stries', 182, 208, 3, y - 24, y + 22, 1.4, 'phosphate', 0.5).deux('rond', 215, y + 6, 2.6, 0.6, 'noir').texte('D', 0, y + 12, 3.4, n)
        elif i == 'sten_mk2':
            p.rond('G', 50, 24, 6, 2.2).texte('G', 50, 34, 3.6, 'A  R')
    elif i == 'remington_870':
        p.texte('G', 40, 52, 4, 'MODEL 870').texte('G', 90, 52, 3.4, '12 GA').texte('G', 60, 40, 3.4, n + 'V').deux('rond', 56, 28, 3, 0.8, 'acier_nu').deux('rond', 124, 28, 3, 0.8, 'acier_nu').rond('D', 72, 22, 4, 1.8).rond('G', 72, 22, 4, 1.2, 'marquage').deux('stries', 270, 400, 13, 20, 40, 0.8, 'noyer', 0.45)
    elif i in ('double_barrel_12ga', 'sawed_off_12ga'):
        p.texte('G', 40, 44, 3.6, 'CAL. 12').texte('D', 40, 44, 3.6, n).deux('vis', 14, 34, 3).deux('vis', 60, 36, 3).deux('vis', -30, 40, 2.6).levier('H', 0, 34, 2, -8, 6, 4, 3).stries('H', -4, 4, 2, 8, 24, 0.6, 'bruni', 0.4)
    elif i == 'm79':
        p.texte('G', -14, 44, 3.4, 'M79').texte('G', -14, 37, 3, 'LAUNCHER GRENADE 40 MM').texte('D', -14, 42, 3.4, n).deux('rond', 10, 50, 5, 1).deux('vis', -30, 40, 3)
    elif i in ('rpg7', 'rpg_2', 'panzerfaust', 'bazooka_m9', 'm20_bazooka', 'm72_law', 'carl_gustaf_m2', 'sa7_grail'):
        y = a.points['bouche'][1]
        z0 = a.points['tuyere'][2]
        T = {'rpg7': ((-80, 7, 'РПГ-7В'), (60, 5, n)), 'rpg_2': ((120, 7, 'РПГ-2'), (190, 5, n)), 'panzerfaust': ((-160, 9, 'Achtung! Feuerstrahl!'), (60, 6, '60 m')), 'bazooka_m9': ((-300, 9, 'LAUNCHER ROCKET 2.36 INCH M9'), (300, 7, 'U.S. ' + n)), 'm20_bazooka': ((-300, 10, 'LAUNCHER ROCKET 3.5 INCH M20'), (300, 8, 'U.S. ' + n)),
             'm72_law': ((180, 8, 'ROCKET HE 66MM ANTI-TANK M72'), (-280, 6, 'DANGER  BACKBLAST')), 'carl_gustaf_m2': ((300, 10, 'CARL GUSTAF M2  84 mm'), (-240, 7, 'BACKBLAST AREA')), 'sa7_grail': ((-300, 9, '9К32  СТРЕЛА-2'), (380, 7, n))}[i]
        for z, h, t in T:
            for f in 'DG':
                p.texte(f, z, y + (0 if i != 'm72_law' else -4), h, t, 'marquage')
        p.deux('texte', z0 + 60, y, 6, '!  X', 'marquage')
        if i == 'm72_law':
            for k, t in enumerate(('1 PULL PIN  2 EXTEND', '3 AIM  4 SQUEEZE BAR')):
                p.texte('G', 60, y + 14 - k * 9, 5, t)
            p.stries('H', -7, 7, 7, -90, -44, 0.8, 'bruni', 0.5)
        if i == 'rpg7':
            p.texte('D', a.points['bouche'][2] + 90, y, 7, 'ПГ-7В').texte('G', a.points['bouche'][2] + 90, y, 7, 'ПГ-7В').deux('rond', 34, y - 28, 3, 0.9).rond('G', 0, y - 30, 4, 2.4).deux('vis', -4, -30, 3.4).deux('vis', -142, -20, 3.4).texte('D', -100, y + 32, 4, '7')
        if i in ('carl_gustaf_m2', 'sa7_grail'):
            p.deux('rond', 40, y - 46, 3.4, 1).deux('vis', 90, y - 48, 3.4)
    elif i == 'grenade_f1':
        p.texte('D', 45.5, 0, 2.2, 'УЗРГМ').texte('G', 30, -5, 3.2, '386-81 Т', 'jaune')
    elif i == 'grenade_mk2':
        p.relief('D', [(26, -7), (34, -5), (34, 5), (26, 7)], 0.4, 'jaune', 0.2).relief('G', [(26, -7), (34, -5), (34, 5), (26, 7)], 0.4, 'jaune', 0.2).texte('D', 48, 0, 2.2, 'M204A2', 'noir')          # bande jaune autour du puits de l'allumeur
    elif i == 'grenade_m67':
        for f in 'DG':                                              # inscription du plan, sur l'équateur
            p.texte(f, -11, 5, 2.6, 'GRENADE, HAND', 'jaune').texte(f, -11, 0.8, 2.6, 'FRAG, DELAY', 'jaune').texte(f, -11, -3.4, 2.6, 'M67  COMP B', 'jaune')
        p.texte('D', 46, 0, 2.2, 'M213', 'noir').texte('G', 12, 0, 2.6, 'MA-76H', 'jaune')
    elif i == 'grenade_m24':
        p.texte('D', 38, 7, 5.6, 'Vor Gebrauch').texte('D', 38, -1, 5, 'Sprengkapsel').texte('D', 38, -8.5, 5, 'einsetzen').texte('G', -120, 0, 4, 'brb 41', 'noir').texte('G', 36, 0, 5, 'StG 24')
    elif i[:4] == 'opt_':
        T = {'opt_pso1': (52, 34, 4, 'ПСО-1', '4x24'), 'opt_pgo7': (10, 44, 4, 'ПГО-7В', '2,7x13'), 'opt_suit': (0, 48, 3.4, 'SIGHT UNIT', 'L2A1 TRILUX'), 'opt_hensoldt': (-8, 34, 3, 'HENSOLDT', 'ZF 4x24'), 'opt_chasse4x': (-8, 34, 3, '4x32', 'MADE IN JAPAN'), 'opt_zf39': (-8, 34, 3, 'ZF39', '4x')}[i]
        z, y, h, u, v = T
        p.texte('G', z, y + h, h, u).texte('G', z, y - h * 0.7, h * 0.8, v).texte('G', z, y - h * 2.2, h * 0.7, n)
        s = max(v.co.z for v in a.bm['corps'].verts)
        c = [v.co.y for v in a.bm['corps'].verts if v.co.z > s - 0.5]
        c = sum(c) / len(c)
        p.vis('H', 0, c, 2.6)
        for k in range(12):                                         # chiffres du tambour vertical
            o = math.pi / 6 * k
            p.texte('H', 6.6 * math.sin(o), c + 6.6 * math.cos(o), 1.7, str((k + 1) % 11), 'marquage')
    elif i[:7] == 'douille':
        p.texte('A', 0, 0 + 3.2 * (max(v.co.x for v in a.bm['corps'].verts) / 6), 1.1, {'douille_762x39': '539 77', 'douille_762x51': 'RG 80', 'douille_545x39': '60 81', 'douille_9x19': '9mm', 'douille_12': '12'}[i], 'noir')
    return a
