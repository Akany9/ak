# Volumes simples des conteneurs et des objets qu'ils contiennent. Millimètres, repère du jeu : x vers la gauche de l'objet (à droite quand on lui fait face), y vers le haut, z vers celui qui l'ouvre ; origine au sol, au centre.
# Trois niveaux de détail construits exprès (pas de décimation) : 0 chanfreins, rivets et inscriptions ; 1 sans chanfreins ; 2 pavés seuls.
import math
import random

import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
from mathutils.geometry import tessellate_polygon

MATIERES = ['pin', 'bois_olive', 'bois_brun', 'tole_olive', 'tole_grise', 'tole_pale', 'blindage', 'mousse', 'acier', 'laiton', 'caoutchouc', 'sangle', 'toile', 'carton', 'cuir', 'plastique', 'encre', 'jaune', 'rouge', 'blanc', 'culots', 'bande', 'rouille', 'usure']
GENRE = {'pin': 2, 'bois_olive': 2, 'bois_brun': 2, 'tole_olive': 3, 'tole_grise': 3, 'tole_pale': 3, 'blindage': 3, 'acier': 1, 'laiton': 1, 'plastique': 4, 'caoutchouc': 4}   # mêmes genres que les armes (fs_arme.sc) ; 5 sinon
TUILE = {'pin': 420.0, 'bois_olive': 380.0, 'bois_brun': 300.0, 'tole_olive': 900.0, 'tole_grise': 800.0, 'tole_pale': 900.0, 'blindage': 500.0, 'mousse': 160.0, 'sangle': 45.0, 'toile': 70.0, 'carton': 300.0, 'culots': 80.0, 'bande': 112.0}   # côté de la tuile en mm (250 sinon)
M = {n: i for i, n in enumerate(MATIERES)}
AXES = {'x': 0, 'y': 1, 'z': 2}


def rot(axe, deg):
    return Matrix.Rotation(math.radians(deg), 3, axe.upper())


class Volume:
    def __init__(self, n, graine=1):
        self.n, self.S, self.T, self.alea = n, [], [], random.Random(graine)
        self.R, self.o = Matrix.Identity(3), Vector((0, 0, 0))

    def a(self, o=(0, 0, 0), R=None):
        """Repère courant : tout ce qui suit est tourné puis déplacé."""
        self.R, self.o = R or Matrix.Identity(3), Vector(o)
        return self

    def som(self, p, n, uv, us, mat):
        self.S.append((self.R @ Vector(p) + self.o, self.R @ Vector(n), uv, us, M[mat]))
        return len(self.S) - 1

    def tri(self, a, b, c):
        """Le sens suit les normales des sommets."""
        A, B, C = self.S[a], self.S[b], self.S[c]
        g = (B[0] - A[0]).cross(C[0] - A[0])
        if g.length < 1e-6:
            return
        self.T.append((a, b, c) if g.dot(A[1] + B[1] + C[1]) > 0 else (a, c, b))

    def quad(self, a, b, c, d):
        self.tri(a, b, c)
        self.tri(a, c, d)

    def decalage(self, mat):
        return (self.alea.random(), self.alea.random()) if GENRE.get(mat) == 2 or mat in ('carton', 'mousse', 'cuir') else (0.0, 0.0)

    def pave(self, x0, x1, y0, y1, z0, z1, mat, fil=None, ch=2.5, sans='', maille=260.0, use=1.0):
        """Pavé chanfreiné. fil : axe des fibres du bois ; sans : faces omises, parmi x X y Y z Z (majuscule : côté positif) ; faces découpées pour que l'ombre des coins ne s'étale pas."""
        lo, hi = Vector((min(x0, x1), min(y0, y1), min(z0, z1))), Vector((max(x0, x1), max(y0, y1), max(z0, z1)))
        D = hi - lo
        c = 0.0 if self.n else min(ch, 0.3 * min(D))
        pas = maille * (1.0, 2.5, 9e9)[self.n]
        L = []
        for k in range(3):
            a, b = lo[k] + c, hi[k] - c
            g = [a, b]
            m = min(14.0, 0.2 * (b - a))
            if self.n < 2 and b - a > 34:
                a, b = a + m, b - m
                q = max(1, int(math.ceil((b - a) / pas)))
                g = [g[0]] + [a + (b - a) * i / q for i in range(q + 1)] + [g[1]]
            L.append(g)
        t, f = TUILE.get(mat, 250.0), AXES[fil] if fil else max(range(3), key=lambda k: D[k])
        du, dv = self.decalage(mat)
        G = {}
        for ax in range(3):
            b, d = [k for k in range(3) if k != ax]
            u, v = (d, b) if d == f else (b, d)
            for s, nom in ((-1, 'xyz'[ax]), (1, 'XYZ'[ax])):
                if nom in sans:
                    continue
                N = [0.0, 0.0, 0.0]
                N[ax] = float(s)
                lig = []
                for i, p in enumerate(L[b]):
                    col = []
                    for j, q in enumerate(L[d]):
                        P = [0.0, 0.0, 0.0]
                        P[ax], P[b], P[d] = hi[ax] if s > 0 else lo[ax], p, q
                        bord = i in (0, len(L[b]) - 1) or j in (0, len(L[d]) - 1)
                        serre = len(L[b]) == 2 or len(L[d]) == 2
                        w = 0.0 if self.n else (0.3 if serre else 0.8) * use if bord else 0.0
                        col.append(self.som(P, N, (P[u] / t + du, P[v] / t + dv), w, mat))
                    lig.append(col)
                for i in range(len(lig) - 1):
                    for j in range(len(lig[0]) - 1):
                        self.quad(lig[i][j], lig[i + 1][j], lig[i + 1][j + 1], lig[i][j + 1])
                G[ax, s] = (b, d, lig, u, v)
        if not c:
            return self
        for (a1, s1), (b1, d1, L1, u1, v1) in list(G.items()):       # chanfreins : normales des deux faces voisines, la lumière tourne sans facette
            for (a2, s2), (b2, d2, L2, _, _) in list(G.items()):
                if a2 <= a1:
                    continue
                r = 3 - a1 - a2                                      # axe de l'arête
                def bord(L_, b, d, ax, s):
                    if ax == b:
                        return L_[-1 if s > 0 else 0]
                    return [l[-1 if s > 0 else 0] for l in L_]
                A, B_ = bord(L1, b1, d1, a2, s2), bord(L2, b2, d2, a1, s1)
                assert len(A) == len(B_), r
                C = []
                for i, j in zip(A, B_):
                    p, n = self.S[j][0], self.S[j][1]
                    e = self.S[i][2]
                    e = (e[0], e[1] + c * 1.4 / t) if u1 == r else (e[0] + c * 1.4 / t, e[1])
                    self.S.append((p, n, e, 1.0 * use, M[mat]))
                    C.append(len(self.S) - 1)
                for k in range(len(A) - 1):
                    self.quad(A[k], A[k + 1], C[k + 1], C[k])
        for sx in (-1, 1):                                           # coins
            for sy in (-1, 1):
                for sz in (-1, 1):
                    s3, I = (sx, sy, sz), []
                    for ax in range(3):
                        if (ax, s3[ax]) in G:
                            b, d, L_, _, _ = G[ax, s3[ax]]
                            q = self.S[L_[-1 if s3[b] > 0 else 0][-1 if s3[d] > 0 else 0]]
                            self.S.append((q[0], q[1], q[2], use, M[mat]))
                            I.append(len(self.S) - 1)
                    if len(I) == 3:
                        self.tri(*I)
        return self

    def tour(self, a, b, profil, mat, cotes=16, us=0.0):
        """Révolution autour de l'axe a → b : profil [(distance le long de l'axe, rayon), …]."""
        a, b = Vector(a), Vector(b)
        z = (b - a).normalized()
        x = z.orthogonal().normalized()
        y = z.cross(x)
        q = max(5, int(cotes * (1.0, 0.6, 0.4)[self.n]))
        t = TUILE.get(mat, 250.0)
        L = []
        for (h0, r0), (h1, r1) in zip(profil, profil[1:]):
            l = math.hypot(h1 - h0, r1 - r0)
            if l < 1e-6:
                continue
            nr, nz = (h1 - h0) / l, -(r1 - r0) / l
            L.append(((h0, r0), (h1, r1), nr, nz))
        cum = 0.0
        for i, ((h0, r0), (h1, r1), nr, nz) in enumerate(L):
            def nor(j):                                              # lissage entre deux tronçons peu inclinés l'un sur l'autre
                if 0 <= j < len(L) and L[j][2] * nr + L[j][3] * nz > 0.7:
                    s = Vector((L[j][2] + nr, L[j][3] + nz)).normalized()
                    return s.x, s.y
                return nr, nz
            A, B_ = [], []
            l = math.hypot(h1 - h0, r1 - r0)
            for k in range(q + 1):
                w = 2 * math.pi * k / q
                e = x * math.cos(w) + y * math.sin(w)
                for (h, r), (m, o), lst, d in (((h0, r0), nor(i - 1), A, 0.0), ((h1, r1), nor(i + 1), B_, l)):
                    lst.append(self.som(a + z * h + e * r, (e * m + z * o).normalized(), (w * max(r0, r1) / t, (cum + d) / t), us, mat))
            for k in range(q):
                self.quad(A[k], A[k + 1], B_[k + 1], B_[k])
            cum += l
        return self

    def cyl(self, a, b, r, mat, cotes=12, ch=0.0, us=0.15):
        h = (Vector(b) - Vector(a)).length
        c = 0.0 if self.n else ch
        return self.tour(a, b, [(0, 0), (0, r - c)] + ([(c, r), (h - c, r)] if c else [(0, r), (h, r)]) + [(h, r - c), (h, 0)], mat, cotes, us)

    def tige(self, P, r, mat, cotes=8, us=0.1):
        """Fil rond ou corde le long des points P."""
        P = [Vector(p) for p in P]
        q = max(3, (cotes, 5, 3)[self.n])
        if self.n == 2 and len(P) > 4:
            P = P[::2] + ([P[-1]] if len(P) % 2 == 0 else [])
        t = TUILE.get(mat, 250.0)
        u = None
        A, cum = None, 0.0
        for i, p in enumerate(P):
            d = (P[min(i + 1, len(P) - 1)] - P[max(i - 1, 0)]).normalized()
            u = d.orthogonal().normalized() if u is None else (u - d * u.dot(d)).normalized()
            w = d.cross(u)
            cum += (p - P[i - 1]).length if i else 0.0
            C = []
            for k in range(q + 1):
                g = 2 * math.pi * k / q
                n = u * math.cos(g) + w * math.sin(g)
                C.append(self.som(p + n * r, n, (cum / t, g * r / t), us, mat))
            if A:
                for k in range(q):
                    self.quad(A[k], A[k + 1], C[k + 1], C[k])
            A = C
        return self

    def profil(self, P, e0, e1, plan, mat, fil=None, us=0.25):
        """Contour découpé, éventuellement creusé d'encoches, épaissi de e0 à e1. plan 'zy' : points (z, y), épaisseur selon x ; 'xz' : (x, z), selon y ; 'xy' : (x, y), selon z."""
        i, j = AXES[plan[0]], AXES[plan[1]]
        k = 3 - i - j
        P = [tuple(map(float, p)) for p in P]
        if sum(p[0] * q[1] - q[0] * p[1] for p, q in zip(P, P[1:] + P[:1])) < 0:
            P = P[::-1]
        t = TUILE.get(mat, 250.0)
        f = AXES[fil] if fil else i
        du, dv = self.decalage(mat)
        T = tessellate_polygon([[Vector((p[0], p[1], 0)) for p in P]])
        def pt(p, e):
            q = [0.0, 0.0, 0.0]
            q[i], q[j], q[k] = p[0], p[1], e
            return q
        for e, s in ((e0, -1.0), (e1, 1.0)):
            N = [0.0, 0.0, 0.0]
            N[k] = s
            ids = [self.som(pt(p, e), N, ((p[0] if f != j else p[1]) / t + du, (p[1] if f != j else p[0]) / t + dv), 0.0, mat) for p in P]
            for a in T:
                self.tri(*[ids[q] for q in a])
        cum = 0.0
        for p, q in zip(P, P[1:] + P[:1]):
            l = math.hypot(q[0] - p[0], q[1] - p[1])
            if l < 1e-6:
                continue
            N = [0.0, 0.0, 0.0]
            N[i], N[j] = (q[1] - p[1]) / l, -(q[0] - p[0]) / l
            ids = [self.som(pt(r, e), N, ((cum + d) / t + du, e / t + dv), us if not self.n else 0.0, mat) for r, e, d in ((p, e0, 0), (q, e0, l), (q, e1, l), (p, e1, 0))]
            self.quad(*ids)
            cum += l
        return self

    def texte(self, s, h, o, droite, haut, mat, police=None):
        """Inscription au pochoir, posée à 0,6 mm de la surface ; au premier niveau seulement."""
        if self.n:
            return self
        c = bpy.data.curves.new('t', 'FONT')
        c.body, c.size, c.align_x, c.align_y, c.resolution_u, c.fill_mode, c.offset = s, 1.0, 'CENTER', 'CENTER', 1, 'FRONT', 0.018
        ob = bpy.data.objects.new('t', c)
        bpy.context.scene.collection.objects.link(ob)
        me = bpy.data.meshes.new_from_object(ob.evaluated_get(bpy.context.evaluated_depsgraph_get()))
        k = h / 0.72
        o, d, u = Vector(o), Vector(droite), Vector(haut)
        n = d.cross(u)
        t = TUILE.get(mat, 250.0)
        V = [self.som(o + d * v.co.x * k * 0.92 + u * v.co.y * k + n * 0.6, n, (v.co.x * k / t, v.co.y * k / t), 0.0, mat) for v in me.vertices]
        me.calc_loop_triangles()
        for l in me.loop_triangles:
            self.tri(*[V[i] for i in l.vertices])
        bpy.data.objects.remove(ob)
        bpy.data.curves.remove(c)
        bpy.data.meshes.remove(me)
        return self

    def panneau(self, P, mat):
        """Surface peinte : triangle ou quadrilatère, sens trigonométrique vu de face."""
        P = [Vector(p) for p in P]
        n = (P[1] - P[0]).cross(P[2] - P[0]).normalized()
        u = (P[1] - P[0]).normalized()
        w = n.cross(u)
        t = TUILE.get(mat, 250.0)
        I = [self.som(p + n * 0.5, n, ((p - P[0]).dot(u) / t, (p - P[0]).dot(w) / t), 0.0, mat) for p in P]
        for k in range(1, len(I) - 1):
            self.tri(I[0], I[k], I[k + 1])
        return self

    # ---- pièces de quincaillerie
    def rivets(self, P, r=5.0, n=(0, 0, 1), mat='acier'):
        if self.n == 0:
            for p in P:
                p = Vector(p)
                self.tour(p, p + Vector(n), [(0, r), (r * 0.35, r * 0.8), (r * 0.5, 0)], mat, 7, 0.5)
        return self

    def grenouillere(self, x, y, z, h=70.0, l=34.0):
        """Fermeture à genouillère sur la face avant, à cheval sur le joint du couvercle : partie basse seulement."""
        self.pave(x - l / 2, x + l / 2, y - h, y - 8, z, z + 4, 'acier', ch=1)
        self.pave(x - l / 2 + 5, x + l / 2 - 5, y - h + 10, y - 14, z + 4, z + 12, 'acier', ch=2)
        self.tige([(x - l / 2 + 7, y - 20, z + 8), (x - l / 2 + 7, y + 6, z + 9), (x + l / 2 - 7, y + 6, z + 9), (x + l / 2 - 7, y - 20, z + 8)], 2.2, 'acier', 6)
        return self.rivets([(x - l / 2 + 6, y - h + 5, z + 4), (x + l / 2 - 6, y - h + 5, z + 4)], 3.5)

    def corde(self, sx, y, z, l=170.0, chute=70.0):
        """Poignée de corde sur un bout de caisse : sx, abscisse signée de la face."""
        s = 1 if sx > 0 else -1
        k = (12, 6, 3)[self.n]
        self.tige([(sx + s * (4 + 34 * math.sin(math.pi * i / k)), y - chute * math.sin(math.pi * i / k), z + l * (i / k - 0.5)) for i in range(k + 1)], 9.0, 'toile', 7)
        if self.n == 0:
            for q in (-0.5, 0.5):
                self.tour((sx, y, z + l * q), (sx + s, y, z + l * q), [(0, 19), (10, 16), (18, 9), (20, 0)], 'toile', 9, 0.0)
        return self

    def anse(self, sx, y, z, l=130.0):
        """Poignée d'acier rabattue sur un bout de cantine."""
        s = 1 if sx > 0 else -1
        self.pave(sx, sx + s * 4, y - 14, y + 16, z - l / 2 - 14, z + l / 2 + 14, 'acier', ch=1)
        return self.tige([(sx + s * 8, y + 4, z - l / 2), (sx + s * 12, y - 46, z - l / 2 + 8), (sx + s * 12, y - 46, z + l / 2 - 8), (sx + s * 8, y + 4, z + l / 2)], 5.0, 'acier', 8)

    def charniere(self, x, y, z, l=60.0, axe='x'):
        d = Vector((l / 2, 0, 0)) if axe == 'x' else Vector((0, l / 2, 0)) if axe == 'y' else Vector((0, 0, l / 2))
        p = Vector((x, y, z))
        return self.cyl(p - d, p + d, 6.0, 'acier', 8)

    def triangles(self):
        return len(self.T)

    def tableaux(self, occ=None, portee=320.0):
        """Sommets (position m, normale, uv, occlusion, usure, couche) et indices ; occlusion lancée dans occ."""
        A = np.zeros((len(self.S), 11), np.float32)
        cache = {}
        for i, (p, n, uv, us, m) in enumerate(self.S):
            o = 1.0
            if occ:
                k = (round(p.x), round(p.y), round(p.z), round(n.x, 1), round(n.y, 1), round(n.z, 1))
                o = cache.get(k)
                if o is None:
                    n = n.normalized()
                    u = n.orthogonal().normalized()
                    w = n.cross(u)
                    o = 0.0
                    for r in RAYONS:
                        d = u * r[0] + w * r[1] + n * r[2]
                        h = occ.ray_cast(p + n * 1.5 + d * 0.5, d, portee)
                        o += 1.0 if h[0] is None else min(1.0, h[3] / portee) ** 0.5
                    o = cache[k] = o / len(RAYONS)
            A[i] = (p.x / 1000, p.y / 1000, p.z / 1000, n.x, n.y, n.z, uv[0], uv[1], o, us, m)
        A[:, 6:8] -= np.floor(A[:, 6:8].min(0)) if len(A) else 0
        return A, np.array(self.T, np.int32).ravel()


def _rayons(n):
    R = []
    for i in range(n):
        z = math.sqrt(1 - (i + 0.5) / n)                             # densité en cosinus
        s, a = math.sqrt(1 - z * z), i * 2.399963
        R.append((s * math.cos(a), s * math.sin(a), z))
    return R


RAYONS = _rayons(28)


def occulteur(volumes, sol=True):
    V, F = [], []
    for v in volumes:
        d = len(V)
        V += [s[0] for s in v.S]
        F += [[d + i for i in t] for t in v.T]
    if sol:
        d = len(V)
        V += [Vector((x, -1.0, z)) for x, z in ((-9e3, -9e3), (9e3, -9e3), (9e3, 9e3), (-9e3, 9e3))]
        F.append([d + 3, d + 2, d + 1, d])
    return BVHTree.FromPolygons(V, F)
