"""Primitives géométriques : tout solide est fermé et orienté vers l'extérieur, UV en mètres (projection boîte)."""
import math
from collections import defaultdict
import bpy, bmesh
from mathutils import Vector as V

TAILLE = dict(pierre_taille=4, pierre_moulure=2, zinc=2, enduit_platre=3, fer_forge=.5, bois_croisee=1, bois_porte=1, bois_devanture=1,
              bois_persienne=1, brique=.96, terre_cuite=.5, faience=.6, granit=4, asphalte=3)


class Lot:
    """Accumule des faces par matériau, puis produit un objet par matériau."""
    def __init__(s): s.d = defaultdict(lambda: ([], [], []))

    def face(s, mat, pts, vers=None, uv=None):
        pts = [V(p) for p in pts]; n = V((0, 0, 0))
        for a, b in zip(pts, pts[1:] + pts[:1]): n += a.cross(b)
        if n.length < 1e-10: return
        if vers is not None and n.dot(V(vers)) < 0: pts.reverse(); n = -n
        v, f, u = s.d[mat]; i = len(v); v.extend(pts); f.append(range(i, i + len(pts))); T = TAILLE.get(mat, 1)
        if uv: u.extend(uv(p) for p in pts)
        else:
            k = max(range(3), key=lambda k: abs(n[k]))
            u.extend(tuple(c / T for c in ((p.y, p.z), (p.x, p.z), (p.x, p.y))[k]) for p in pts)

    def solide(s, mat, faces, uv=None):
        """faces cohérentes entre elles ; le volume signé décide du sens."""
        vol = 0
        for f in faces:
            a = V(f[0])
            for b, c in zip(f[1:], f[2:]): vol += a.dot(V(b).cross(V(c)))
        for f in faces: s.face(mat, f if vol > 0 else f[::-1], uv=uv)

    def boite(s, mat, x0, x1, y0, y1, z0, z1, uv=None):
        if mat.startswith('bois'):                       # assemblages à recouvrement : retraits < 1 mm contre les faces coplanaires
            s.k = getattr(s, 'k', 0) + 1; e = s.k % 9 * 1e-4; x0 += e; x1 -= e; y0 += e; y1 -= e; z0 += e; z1 -= e
        p = [(x, y, z) for z in (z0, z1) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))]
        s.solide(mat, [[p[i] for i in f] for f in ((3, 2, 1, 0), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7))], uv)

    def tranches(s, mat, anneaux, ferme=False):
        """Relie des sections successives (listes de points de même longueur)."""
        f = []; n = len(anneaux[0]); m = len(anneaux)
        for i in range(m if ferme else m - 1):
            a, b = anneaux[i], anneaux[(i + 1) % m]
            f += [[a[j], a[(j + 1) % n], b[(j + 1) % n], b[j]] for j in range(n)]
        if not ferme: f += [anneaux[0][::-1], anneaux[-1]]
        s.solide(mat, f)

    def prisme(s, mat, poly, a0, a1, axe='x'):
        """Extrude un polygone 2D : axe x → (y,z), y → (x,z), z → (x,y)."""
        P = dict(x=lambda a, p: (a, *p), y=lambda a, p: (p[0], a, p[1]), z=lambda a, p: (*p, a))[axe]
        s.tranches(mat, [[P(a, p) for p in poly] for a in (a0, a1)])

    def moulure(s, mat, chemin, profil, y=0., ferme=False):
        """Balaye un profil (écart latéral u, saillie w) le long d'un chemin (x,z) du plan de façade, onglets compris."""
        q = [V(p) for p in chemin]; an = []; m = len(q)
        for i, p in enumerate(q):
            a = q[i - 1] if i or ferme else None; b = q[(i + 1) % m] if i < m - 1 or ferme else None
            n = [V((-(t.y), t.x)) for t in ((p - a).normalized() if a is not None else None, (b - p).normalized() if b is not None else None) if t is not None]
            k = sum(n, V((0, 0))).normalized(); k = k / max(.3, k.dot(n[0]))
            an.append([(p.x + k.x * u, y - w, p.y + k.y * u) for u, w in profil])
        s.tranches(mat, an, ferme)

    def tube(s, mat, pts, r, cotes=6, plat=None):
        """Tige le long d'un chemin 3D ; r constant ou fonction de t ; plat=(largeur, épaisseur) → fer plat dans le plan xz."""
        q = [V(p) for p in pts]; an = []
        for i, p in enumerate(q):
            t = (q[min(i + 1, len(q) - 1)] - q[max(i - 1, 0)]).normalized(); y = V((0, 1, 0))
            if abs(t.y) > .9: y = V((1, 0, 0))
            n = t.cross(y).normalized(); b = t.cross(n); k = r(i / (len(q) - 1)) if callable(r) else r
            if plat: an.append([p + n * a * plat[1] / 2 * k + b * c * plat[0] / 2 for a, c in ((-1, -1), (1, -1), (1, 1), (-1, 1))])
            else: an.append([p + (n * math.cos(a) + b * math.sin(a)) * k for a in (2 * math.pi * j / cotes for j in range(cotes))])
        s.tranches(mat, an)

    def tour(s, mat, c, profil, cotes=12):
        """Solide de révolution, profil (rayon, z)."""
        s.tranches(mat, [[(c[0] + r * math.cos(a), c[1] + r * math.sin(a), c[2] + z) for a in (2 * math.pi * j / cotes for j in range(cotes))] for r, z in profil])

    def relief(s, mat, x0, z0, l, h, f, y=0., nx=40, nz=40, e=.02, force=1.):
        """Bas-relief sculpté : saillie f(u,v) avec u,v dans [-1,1] ; seules les mailles sorties du nu sont gardées."""
        g = [[f(2 * i / nx - 1, 2 * j / nz - 1) * force for i in range(nx + 1)] for j in range(nz + 1)]
        P = lambda i, j: (x0 + l * i / nx, y - g[j][i] + e * .5, z0 + h * j / nz)
        for j in range(nz):
            for i in range(nx):
                q = ((i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1))
                if max(g[b][a] for a, b in q) > e * .5: s.face(mat, [P(*k) for k in q], (0, -1, 0))

    def objets(s, nom, coll, mats, angle=35):
        r = []
        for mat, (v, f, u) in s.d.items():
            me = bpy.data.meshes.new(f'{nom}.{mat}'); me.from_pydata(v, [], f); l = me.uv_layers.new(name='UVMap')
            l.uv.foreach_set('vector', [c for p in u for c in p])
            bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-4)
            bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=1e-5); bm.to_mesh(me); bm.free()
            me.shade_smooth(); me.set_sharp_from_angle(angle=math.radians(angle)); me.materials.append(mats[mat])
            o = bpy.data.objects.new(f'{nom}.{mat}', me); coll.objects.link(o); r.append(o)
        return r


def courbe(long, k0, k1, n=1.6, sens=1, pas=30):
    """Volute de ferronnerie : courbure k0 au milieu croissant vers ±(k0+k1) ; sens=1 → C, sens=-1 → S. Renvoie des points centrés."""
    def moitie(d):
        x = z = 0; a = math.pi / 2 if d > 0 else -math.pi / 2; p = []
        for i in range(pas):
            t = (i + .5) / pas; k = (k0 + k1 * t ** n) * (d if sens > 0 else 1)
            a += k * long / 2 / pas; x += math.cos(a) * long / 2 / pas; z += math.sin(a) * long / 2 / pas; p.append((x, z))
        return p
    return moitie(-1)[::-1] + [(0, 0)] + moitie(1)


def caler(pts, x0, x1, z0, z1, miroir=False):
    """Ajuste une courbe dans un cadre."""
    a, b = min(p[0] for p in pts), max(p[0] for p in pts); c, d = min(p[1] for p in pts), max(p[1] for p in pts)
    f = lambda t: 1 - t if miroir else t
    return [(x0 + f((x - a) / (b - a)) * (x1 - x0), z0 + (z - c) / (d - c) * (z1 - z0)) for x, z in pts]
