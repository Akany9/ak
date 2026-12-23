# Outils de modélisation des armes dans Blender (bmesh). Millimètres ; z : le long du canon, y : haut, x : droite de l'arme ; origine à la poignée.
import math
import bmesh
import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree

MATIERES = ['bruni', 'phosphate', 'noyer', 'stratifie', 'bakelite', 'polymere', 'olive', 'toile', 'cuir', 'acier_nu', 'laiton', 'noir', 'verre', 'marquage', 'noyer_quad', 'poly_quad', 'bakelite_quad', 'jaune', 'caoutchouc', 'rouille', 'usure']
GENRE = {'bruni': 0, 'phosphate': 0, 'acier_nu': 1, 'laiton': 1, 'noyer': 2, 'stratifie': 2, 'noyer_quad': 2, 'olive': 3, 'bakelite': 4, 'polymere': 4, 'poly_quad': 4, 'bakelite_quad': 4, 'verre': 6}   # 0 métal traité, 1 métal nu, 2 bois, 3 peinture sur acier, 4 plastique, 5 sans usure, 6 verre traité : lu par fs_arme.sc
TUILE = {'noyer': 340.0, 'stratifie': 300.0, 'olive': 330.0, 'cuir': 160.0, 'toile': 60.0}      # côté de la tuile en mm (250 sinon)
M = {n: i for i, n in enumerate(MATIERES)}
PARTIES = ('corps', 'chargeur', 'culasse')


def B(x, y, z):
    return Vector((x, z, y))                                       # repère de Blender : canon +Y, haut +Z


def conges(P, r, pas=22.0):
    """Arrondit les angles d'un contour (z, y) quand les côtés voisins laissent la place d'un arc de rayon r ; les autres restent vifs."""
    n, Q = len(P), []
    L = [Vector(p) for p in P]
    for i, p in enumerate(L):
        a, b = L[i - 1] - p, L[(i + 1) % n] - p
        la, lb = a.length, b.length
        if la < 1e-6 or lb < 1e-6:
            continue
        a, b = a / la, b / lb
        tourne = math.pi - math.acos(max(-1.0, min(1.0, a.dot(b))))
        d = r * math.tan(tourne / 2)
        if tourne < 0.12 or tourne > 2.9 or d > 0.48 * min(la, lb):
            Q.append(tuple(p))
            continue
        k = max(1, int(math.ceil(math.degrees(tourne) / pas)))
        c = p + (a + b).normalized() * (r / math.cos(tourne / 2))
        u, v = p + a * d - c, p + b * d - c
        for j in range(k + 1):                                       # arc entre les deux points de tangence
            s = j / k
            w = (u * math.sin((1 - s) * tourne) + v * math.sin(s * tourne)) / math.sin(tourne)
            Q.append(tuple(c + w))
    return Q


class Arme:
    def __init__(self, ident, **points):
        self.id = ident
        self.coupes = {p: bmesh.new() for p in PARTIES}              # volumes à retirer : fenêtres, ouïes, stries, âme du canon
        self.bm = {p: bmesh.new() for p in PARTIES}
        self.partie = 'corps'
        self.mat = 'bruni'
        self.points = {'bouche': (0, 60, 500), 'ejection': (-10, 60, 60), 'chargeur': (0, 0, 120), 'levier': (0, 0, 0), 'lunette': (0, 0, 0), 'anneau_av': (0, 0, 0), 'anneau_ar': (0, 0, 0)}
        self.details = {}                                            # rempli par details.py : visibles au premier niveau seulement
        self.apres, self.seuls = [], set()                           # seuls : parties percées volume par volume
        self.cartouche, self.attache, self.places, self.fixe, self.ouvert = '', '', [], False, False   # rempli par chargeurs.py
        self.course = 0.0                                            # recul de la culasse, mm
        self.verrou = 0                                              # 1 : fusil à verrou, 2 : pompe, 3 : arme qu'on casse
        self.points.update(points)

    def _face(self, vs):
        try:
            f = self.bm[self.partie].faces.new(vs)
        except ValueError:
            return None
        f.material_index = M[self.mat]
        f.smooth = True
        return f

    def dans(self, partie, mat=None):
        self.partie = partie
        if mat:
            self.mat = mat
        return self

    def m(self, mat):
        self.mat = mat
        return self

    def plaque(self, profil, large, x=0.0, biseau=1.5, seg=2):
        """Silhouette de côté [(z, y), …] épaissie de `large`, arêtes biseautées."""
        bm = self.bm[self.partie]
        if self.conge:
            q = max(1.4, biseau * 1.15)
            petit = min(max(p[k] for p in profil) - min(p[k] for p in profil) for k in (0, 1))
            profil = conges(profil, min(q if biseau > 3 else 2.2, petit * 0.45), 30.0 if biseau < 3 else 20.0)
        seg = max(seg, 5 if biseau >= 5 else 3 if biseau >= 2.5 else 2)
        d = [bm.verts.new(B(x + large / 2, y, z)) for z, y in profil]
        g = [bm.verts.new(B(x - large / 2, y, z)) for z, y in profil]
        n = len(profil)
        fs = [self._face(d), self._face(g[::-1])]
        fs += [self._face((d[i], g[i], g[(i + 1) % n], d[(i + 1) % n])) for i in range(n)]
        fs = [f for f in fs if f]
        bmesh.ops.recalc_face_normals(bm, faces=fs)
        if biseau > 0:
            ar = list({e for f in fs[:2] for e in f.edges})
            r = bmesh.ops.bevel(bm, geom=ar, offset=min(biseau, large * 0.45), segments=seg, profile=0.5, affect='EDGES', clamp_overlap=True)
            for f in r['faces']:
                f.smooth = True
                f.material_index = M[self.mat]
        return self

    conge = True

    def creux(self, z0, z1, y0, y1, large, x=0.0, biseau=0.0, profil=None):
        """Volume retiré de la partie courante par percer()."""
        b, m, c = self.bm[self.partie], self.mat, self.conge
        self.bm[self.partie], self.mat = self.coupes[self.partie], 'bruni'
        self.conge = min(z1 - z0, y1 - y0) > 5
        self.plaque(profil or [(z0, y0), (z1, y0), (z1, y1), (z0, y1)], large, x, 0)
        self.bm[self.partie], self.mat, self.conge = b, m, c
        return self

    def percer(self):
        """Unit les volumes et retire les creux (booléen exact de Blender) ; sans résultat plausible, la partie reste telle quelle."""
        for p in PARTIES:
            c = self.coupes[p]
            if not c.faces or not self.bm[p].faces:
                continue
            obs = []
            for k, bm in enumerate((self.bm[p], c)):
                me = bpy.data.meshes.new('b%d' % k)
                bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.002)
                bm.to_mesh(me)
                for x in MATIERES:
                    me.materials.append(bpy.data.materials.get(x) or bpy.data.materials.new(x))
                o = bpy.data.objects.new('b%d' % k, me)
                bpy.context.scene.collection.objects.link(o)
                obs.append(o)
            md = obs[0].modifiers.new('b', 'BOOLEAN')
            md.operation, md.solver, md.object = 'DIFFERENCE', 'EXACT', obs[1]
            source = self.bm[p].copy()
            avant = [[f(v.co[k] for v in self.bm[p].verts) for k in range(3)] for f in (min, max)]
            ok = False
            for soi in () if p in self.seuls else (True, False):
                md.use_self = soi
                me = bpy.data.meshes.new_from_object(obs[0].evaluated_get(bpy.context.evaluated_depsgraph_get()))
                V = [v.co for v in me.vertices]
                ok = len(me.polygons) > 0.35 * len(self.bm[p].faces) and all(abs(f(v[k] for v in V) - avant[j][k]) < 2 for j, f in enumerate((min, max)) for k in range(3))
                if ok:
                    self.bm[p].clear()
                    self.bm[p].from_mesh(me)
                    break
            if not ok or self._reintegrer(p, source) > 3:            # union refusée ou trop trouée : chaque volume est percé seul
                self._percer_par_ilot(p, source, obs[1])
                ok = True
            if ok:
                self._nettoyer(p)
            source.free()
            for o in obs:
                bpy.data.objects.remove(o)
        for g in self.apres:                                         # pièces logées dans un évidement : posées une fois les creux retirés
            g(self.dans('corps', 'bruni'))
        return self

    def _nettoyer(self, p):
        """Éclats du booléen : sommets confondus, arêtes nulles, facettes coplanaires. La surface doit rester la même à 0,5 % près, sinon une fente a été rebouchée : on nettoie moins fort."""
        b = self.bm[p]
        aire = lambda m: sum(f.calc_area() for f in m.faces)
        ouvert = lambda m: sum(len(e.link_faces) == 1 for e in m.edges)
        garde, a0, o0 = b.copy(), aire(b), ouvert(b)
        for soude, plan in ((0.12, 1.0), (0.05, 0.4), (0.12, 0), (0.03, 0)):
            bmesh.ops.remove_doubles(b, verts=b.verts, dist=soude)
            bmesh.ops.dissolve_degenerate(b, dist=soude * 0.4, edges=b.edges)
            if plan:
                bmesh.ops.dissolve_limit(b, angle_limit=math.radians(plan), verts=b.verts, edges=b.edges, delimit={'MATERIAL'})
            bmesh.ops.triangulate(b, faces=[f for f in b.faces if len(f.verts) > 4])          # la surface se juge sur les triangles réellement dessinés
            if abs(aire(b) - a0) < 0.005 * a0 and ouvert(b) <= o0 + 8:
                garde.free()
                return
            b.free()
            b = self.bm[p] = garde.copy()
        print('   !', self.id, p, ': nettoyage abandonné')
        garde.free()

    def _percer_par_ilot(self, p, source, outil):
        """Repli : booléen volume par volume, sans union ; un volume dont le perçage échoue reste plein et il est signalé."""
        sortie, vus = self.bm[p], set()
        sortie.clear()
        C = [[f(v.co[k] for v in outil.data.vertices) for k in range(3)] for f in (min, max)]
        for f0 in source.faces:
            if f0 in vus:
                continue
            pile, F = [f0], []
            vus.add(f0)
            while pile:
                f = pile.pop()
                F.append(f)
                for g in {g for e in f.edges for g in e.link_faces} - vus:
                    vus.add(g)
                    pile.append(g)
            b, c = bmesh.new(), {}
            for f in F:
                g = b.faces.new([c.setdefault(v, None) or c.__setitem__(v, b.verts.new(v.co)) or c[v] for v in f.verts])
                g.material_index, g.smooth = f.material_index, True
            me = bpy.data.meshes.new('i')
            b.to_mesh(me)
            b.free()
            V = [v.co for v in me.vertices]
            if all(min(v[k] for v in V) < C[1][k] and max(v[k] for v in V) > C[0][k] for k in range(3)):
                for x in outil.data.materials:
                    me.materials.append(x)
                o = bpy.data.objects.new('i', me)
                bpy.context.scene.collection.objects.link(o)
                md = o.modifiers.new('b', 'BOOLEAN')
                md.operation, md.solver, md.object, md.use_self = 'DIFFERENCE', 'EXACT', outil, True
                n = bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get()))
                bpy.data.objects.remove(o)
                if len(n.polygons) > 0.35 * len(F):
                    me = n
                else:
                    print('   !', self.id, p, ': volume non percé,', len(F), 'faces')
            sortie.from_mesh(me)

    def _reintegrer(self, p, source):
        """Le booléen avale parfois un volume entier : tout îlot visible de la source sans un seul sommet dans le résultat est remis tel quel."""
        bm = self.bm[p]
        ici = KDTree(len(bm.verts))
        for i, v in enumerate(bm.verts):
            ici.insert(v.co, i)
        ici.balance()
        T, creux = BVHTree.FromBMesh(source), BVHTree.FromBMesh(self.coupes[p])
        D = [Vector((x, y, z)).normalized() for x in (-1, 0.1, 1) for y in (-1, 0.2, 1) for z in (-1, 0.15, 1)]
        vus, remis = set(), 0
        for v0 in source.verts:
            if v0 in vus:
                continue
            ilot, pile = [], [v0]
            vus.add(v0)
            while pile:
                v = pile.pop()
                ilot.append(v)
                for e in v.link_edges:
                    w = e.other_vert(v)
                    if w not in vus:
                        vus.add(w)
                        pile.append(w)
            if any(ici.find(v.co)[2] < 0.01 for v in ilot):
                continue
            libre = sum(any(d.dot(v.normal) > 0.1 and T.ray_cast(v.co + v.normal * 0.05, d)[0] is None for d in D) and sum(creux.ray_cast(v.co, d)[0] is None for d in D) > 3 for v in ilot[::max(1, len(ilot) // 40)])
            if libre < 0.3 * len(ilot[::max(1, len(ilot) // 40)]):
                continue
            c = {v: bm.verts.new(v.co) for v in ilot}
            for f in {f for v in ilot for f in v.link_faces}:
                g = bm.faces.new([c[v] for v in f.verts])
                g.material_index, g.smooth = f.material_index, True
            remis += 1
        return remis

    def boite(self, z0, z1, y0, y1, large, x=0.0, biseau=1.2):
        if self.mat == 'noir' and large <= 1.5 and abs(x) > 5:       # fenêtre dans un flanc
            return self.creux(z0, z1, y0, y1, 14, x + math.copysign(0.5, x))
        if self.mat == 'noir' and large > 12 and x == 0 and self.partie == 'corps':   # ouïes des deux côtés
            for s in (-1, 1):
                self.creux(z0, z1, y0, y1, 9, s * large / 2)
            return self
        return self.plaque([(z0, y0), (z1, y0), (z1, y1), (z0, y1)], large, x, biseau)

    def _anneaux(self, R, ferme=True):
        bm = self.bm[self.partie]
        V = [[bm.verts.new(p) for p in r] for r in R]
        fs = []
        for a, b in zip(V, V[1:]):
            k = len(a)
            for i in range(k):
                fs.append(self._face((a[i], a[(i + 1) % k], b[(i + 1) % k], b[i])))
        if ferme:
            fs += [self._face(V[0][::-1]), self._face(V[-1])]
        bmesh.ops.recalc_face_normals(bm, faces=[f for f in fs if f])
        return self

    def tour(self, profil, y=0.0, x=0.0, cotes=28):
        """Révolution autour d'un axe parallèle au canon : [(z, rayon), …]."""
        t = [2 * math.pi * i / cotes for i in range(cotes)]
        return self._anneaux([[B(x + r * math.cos(o), y + r * math.sin(o), z) for o in t] for z, r in profil])

    def sculpte(self, profil, colonnes, rangs, creux, y=0.0, pas=8, fond=0.32):
        """Corps de révolution quadrillé de rainures : [(z, rayon), …] ; `rangs` : hauteurs z des rainures horizontales ; creux : profondeur, mm."""
        def R(z):
            for (a, p), (b, q) in zip(profil, profil[1:]):
                if a <= z <= b:
                    return p + (q - p) * (z - a) / (b - a or 1)
            return profil[-1][1]
        rainure = lambda d, l: max(0.0, 1 - max(0.0, d - l * fond) / (l * (1 - fond)))     # 1 au fond, 0 sur le pavé ; d : distance, l : demi-largeur
        l = 3.4
        Z = sorted({p[0] for p in profil} | {g + k * l for g in rangs for k in (-1, -fond, fond, 1)} | {(a + b) / 2 for a, b in zip(rangs, rangs[1:])})
        Z = [z for z in Z if profil[0][0] <= z <= profil[-1][0]]
        n = colonnes * pas
        A = []
        for z in Z:
            h = max((rainure(abs(z - g), l) for g in rangs), default=0.0)
            dedans = rangs[0] - 9 <= z <= rangs[-1] + 9
            q = R(z)
            a = []
            for i in range(n):
                o = 2 * math.pi * i / n
                k = (i / pas) % 1.0
                v = rainure(min(k, 1 - k) * 2 * math.pi * q / colonnes, l) if dedans else 0.0
                s = q - creux * max(h, v)
                a.append(B(s * math.cos(o), y + s * math.sin(o), z))
            A.append(a)
        return self._anneaux(A)

    def crante(self, a, b, r, dents=24, d=0.7):
        """Molette moletée entre deux points (x, y, z)."""
        a, b = B(*a), B(*b)
        u = (b - a).normalized()
        v = u.orthogonal().normalized()
        w = u.cross(v)
        t = [2 * math.pi * i / (dents * 2) for i in range(dents * 2)]
        an = lambda c, q: [c + (v * math.cos(o) + w * math.sin(o)) * (q - (d if i % 2 else 0)) for i, o in enumerate(t)]
        L = (b - a).length
        return self._anneaux([an(a, r - 0.8), an(a + u * min(0.8, L * 0.2), r), an(b - u * min(0.8, L * 0.2), r), an(b, r - 0.8)])

    def canon(self, z0, z1, y, r0, r1=None, ame=3.9, x=0.0, cotes=24):
        """Tube percé à la bouche."""
        r1 = r1 or r0
        self.tour([(z0, r0), (z1 - 1, r1), (z1, r1 - 0.8)], y, x, cotes)
        b, m = self.bm[self.partie], self.mat
        self.bm[self.partie], self.mat = self.coupes[self.partie], 'noir'
        self.tour([(z1 - 25, ame), (z1 + 5, ame)], y, x, 14)
        self.bm[self.partie], self.mat = b, m
        return self

    def barre(self, a, b, r, r2=None, cotes=16):
        """Cylindre entre deux points (x, y, z)."""
        a, b = B(*a), B(*b)
        u = (b - a).normalized()
        v = u.orthogonal().normalized()
        w = u.cross(v)
        r2 = r if r2 is None else r2
        t = [2 * math.pi * i / cotes for i in range(cotes)]
        return self._anneaux([[c + v * (q * math.cos(o)) + w * (q * math.sin(o)) for o in t] for c, q in ((a, r), (b, r2))])

    def tige(self, pts, r, cotes=8):
        """Fil rond le long de points (x, y, z)."""
        P = [B(*p) for p in pts]
        t = [2 * math.pi * i / cotes for i in range(cotes)]
        R, v = [], None
        for i, p in enumerate(P):
            u = ((P[min(i + 1, len(P) - 1)] - p).normalized() + (p - P[max(i - 1, 0)]).normalized()).normalized()
            v = (u.orthogonal() if v is None else v - u * v.dot(u)).normalized()
            w = u.cross(v)
            R.append([p + v * (r * math.cos(o)) + w * (r * math.sin(o)) for o in t])
        return self._anneaux(R)

    def lame(self, pts, large, ep, x=0.0):
        """Bande de tôle pliée le long de (z, y) : pontet, détente, leviers."""
        P = [Vector(p) for p in pts]
        n = len(P)
        R = []
        for i in range(n):
            u = ((P[min(i + 1, n - 1)] - P[i]).normalized() if i < n - 1 else Vector((0, 0))) + ((P[i] - P[i - 1]).normalized() if i else Vector((0, 0)))
            u.normalize()
            q = Vector((-u.y, u.x)) * (ep / 2)
            c = min(0.45 * ep, large * 0.2, 1.0) / (ep / 2)                                        # arêtes rabattues
            g = large / 2 - min(0.45 * ep, large * 0.2, 1.0)
            R.append([B(x + u, P[i].y + k * q.y, P[i].x + k * q.x) for u, k in ((-g, -1), (g, -1), (large / 2, c - 1), (large / 2, 1 - c), (g, 1), (-g, 1), (-large / 2, 1 - c), (-large / 2, c - 1))])
        return self._anneaux(R)

    def fuseau(self, sections, cotes=18, carre=2.5):
        cotes = max(cotes, 28)
        """Bois taillé : sections [(z, y du centre, demi-hauteur, demi-largeur), …] en superellipse."""
        R = []
        for z, y, h, w in sections:
            r = []
            for i in range(cotes):
                o = 2 * math.pi * (i + 0.5) / cotes
                c, s = math.cos(o), math.sin(o)
                r.append(B(math.copysign(abs(c) ** (2 / carre), c) * w, y + math.copysign(abs(s) ** (2 / carre), s) * h, z))
            R.append(r)
        return self._anneaux(R)

    def section(self, P, z0, z1, ch=0.8, av=(1.0, 1.0), pente0=0.0, pente1=0.0, milieu=()):
        """Contour [(x, y), …] tiré le long du canon, chanfreiné aux deux bouts. av : resserrement (x, y) à l'avant ; pente : recul du bout par mm de hauteur ; milieu : [(z, kx, ky), …]."""
        cx, cy = sum(p[0] for p in P) / len(P), sum(p[1] for p in P) / len(P)
        w, h = max(abs(p[0] - cx) for p in P), max(abs(p[1] - cy) for p in P)
        r = lambda z, kx, ky, p: [B(cx + (x - cx) * kx, cy + (y - cy) * ky, z + p * (y - cy)) for x, y in P]
        a, b = 1 - ch / w, 1 - ch / h
        R = [r(z0, a, b, pente0), r(z0 + ch, 1, 1, pente0)] + [r(z, kx, ky, 0) for z, kx, ky in milieu] + [r(z1 - ch, av[0], av[1], pente1), r(z1, av[0] * a, av[1] * b, pente1)]
        return self._anneaux(R)

    def coupe(self, f):
        """Exécute f(self) dans les creux de la partie courante : la forme sera retirée."""
        b, m, c = self.bm[self.partie], self.mat, self.conge
        self.bm[self.partie], self.mat = self.coupes[self.partie], 'bruni'
        f(self)
        self.bm[self.partie], self.mat, self.conge = b, m, c
        return self

    def trou(self, a, b, r, cotes=14):
        return self.coupe(lambda s: s.barre(a, b, r, cotes=cotes))

    def fentes(self, z0, z1, y, r, n, large=3.0, fond=3.0, x=0.0, phase=0.0):
        """n fentes en long à bouts ronds autour d'un tube d'axe (x, y) et de rayon r."""
        def f(s):
            for i in range(n):
                o = phase + 2 * math.pi * i / n
                c, d = math.cos(o), math.sin(o)
                L = [(z0 + large / 2 - large / 2 * math.cos(t), large / 2 * math.sin(t)) for t in (0, 0.79, 1.57)] + [(z1 - large / 2 + large / 2 * math.cos(t), large / 2 * math.sin(t)) for t in (1.57, 0.79, 0)]
                L += [(z, -v) for z, v in L[::-1][1:-1]]
                s._anneaux([[B(x + q * c - v * d, y + q * d + v * c, z) for z, v in L] for q in (r - fond, r + 2)])
        return self.coupe(f)

    def ressort(self, z0, z1, y, r, fil, tours, x=0.0):
        n = int(tours * 10)
        return self.tige([(x + r * math.cos(i * 0.628), y + r * math.sin(i * 0.628), z0 + (z1 - z0) * i / n) for i in range(n + 1)], fil, 5)

    def objet(self, partie, matieres, details=False):
        bm = (self.details if details else self.bm)[partie]
        if not bm.faces:
            return None
        me = bpy.data.meshes.new(self.id + ('_details_' if details else '_') + partie)
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.002)
        bm.to_mesh(me)
        for x in matieres:
            me.materials.append(x)
        ob = bpy.data.objects.new(me.name, me)
        bpy.context.scene.collection.objects.link(ob)
        return ob


def dome(w, y0, ys, y1, e=2.0, n=7, pied=0.8):
    """Contour (x, y) à flancs droits et dessus bombé : demi-largeur w, bas y0, fin des flancs ys, sommet y1 ; e > 2 : dessus plus plat."""
    A = [(w * abs(math.cos(t)) ** (2 / e), ys + (y1 - ys) * abs(math.sin(t)) ** (2 / e)) for t in [math.pi / 2 * i / n for i in range(n + 1)]]
    D = [(w - pied, y0), (w, y0 + pied)] + A
    return D + [(-x, y) for x, y in A[::-1][1:]] + [(-w, y0 + pied), (-w + pied, y0)]


def alleger(ob, part, marge=1.15):
    """Copie décimée (réduction par contraction d'arêtes de Blender) ; part : fraction des faces gardées."""
    voulu = max(24, part * sum(len(p.vertices) - 2 for p in ob.data.polygons))
    src, me = ob.data, ob.data
    for essai in range(5):                                           # si une passe bute encore : on ressoude plus large et on recommence
        t = sum(len(p.vertices) - 2 for p in me.polygons)
        if t <= voulu * marge:
            break
        bm = bmesh.new()
        bm.from_mesh(me)
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=(0.0, 0.05, 0.3, 0.8, 1.6)[essai])
        bmesh.ops.triangulate(bm, faces=bm.faces)
        bmesh.ops.split_edges(bm, edges=[e for e in bm.edges if len(e.link_faces) > 2])      # une arête à trois faces bloque la contraction
        t = max(1, len(bm.faces))
        n = bpy.data.meshes.new(src.name + '_l')
        for x in src.materials:
            n.materials.append(x)
        bm.to_mesh(n)
        bm.free()
        ob.data = n
        md = ob.modifiers.new('d', 'DECIMATE')
        md.ratio = min(1.0, voulu / t)
        me = bpy.data.meshes.new_from_object(ob.evaluated_get(bpy.context.evaluated_depsgraph_get()))
        ob.modifiers.remove(md)
        ob.data = src
    return me


def rayons(n):
    k = np.arange(n) + 0.5
    phi, th = np.arccos(1 - k / n), np.pi * (1 + 5 ** 0.5) * k      # demi-sphère régulière
    return np.stack([np.cos(th) * np.sin(phi), np.sin(th) * np.sin(phi), np.cos(phi)], 1)


RAYONS = rayons(20)


def extraire(me, occulteur, uvs=None, couche=None, lisse=42.0):
    """Maillage Blender → sommets uniques (position m, normale, uv, occlusion, usure, couche) et triangles, repère du jeu (canon +z, haut +y, droite −x)."""
    bm = bmesh.new()
    bm.from_mesh(me)
    couche_uv = bm.loops.layers.uv.active
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.normal_update()
    cl = math.cos(math.radians(lisse))
    us = {}
    for v in bm.verts:
        a = [e.calc_face_angle_signed(0.0) for e in v.link_edges if len(e.link_faces) == 2]
        us[v.index] = min(1.0, max(0.0, (max(a, default=0) - 0.42) / 0.5))   # arêtes saillantes
    S, idx, cle = [], [], {}
    for f in bm.faces:
        if f.calc_area() < 1e-7:
            continue
        n = f.normal
        ax = max(range(3), key=lambda k: abs(n[k]))
        t = []
        for l in f.loops:
            v = l.vert
            N = Vector((0, 0, 0))
            for g in v.link_faces:
                if g.normal.dot(n) > cl:
                    N += g.normal * g.calc_area() ** 2      # les grandes faces restent planes, les congés tournent
            N = N.normalized() if N.length > 1e-12 else n
            p = v.co
            tuile = TUILE.get(MATIERES[f.material_index], 250.0)
            if uvs:
                uv = l[couche_uv].uv
            else:
                uv = (p.y / tuile, p.z / tuile) if ax == 0 else (p.x / tuile, p.z / tuile) if ax == 1 else (p.y / tuile, p.x / tuile)
            c = couche if couche is not None else f.material_index
            k = (v.index, round(N.x, 2), round(N.y, 2), round(N.z, 2), round(uv[0], 4), round(uv[1], 4), c)
            i = cle.get(k)
            if i is None:
                i = cle[k] = len(S)
                S.append((-p.x, p.z, p.y, -N.x, N.z, N.y, uv[0], uv[1], 0.0, us[v.index], c, p.copy(), N.copy()))
            t.append(i)
        if len(set(t)) == 3:
            idx += t
    bm.free()
    cache = {}
    A = np.zeros((len(S), 11), np.float32)
    for i, s in enumerate(S):
        p, N = s[11], s[12]
        k = (round(p.x, 1), round(p.y, 1), round(p.z, 1), round(N.x, 1), round(N.y, 1), round(N.z, 1))
        o = cache.get(k)
        if o is None:
            u = N.orthogonal().normalized()
            w = N.cross(u)
            q = 0.0
            for r in RAYONS:
                h = occulteur.ray_cast(p + N * 0.35, u * r[0] + w * r[1] + N * r[2], 70.0)
                q += 1.0 if h[0] is None else min(1.0, h[3] / 70.0) ** 0.6
            o = cache[k] = q / len(RAYONS)
        A[i] = (*[c / 1000 for c in s[:3]], *s[3:8], o, s[9], s[10])
    return A, np.array(idx, np.int32)


def occulteur(maillages):
    V, F = [], []
    for me in maillages:
        d = len(V)
        V += [v.co.copy() for v in me.vertices]
        F += [[d + i for i in p.vertices] for p in me.polygons]
    return BVHTree.FromPolygons(V, F)
