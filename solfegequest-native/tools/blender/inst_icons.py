# Rendu 3D (Blender / Cycles) des icônes d'instruments de SolfegeQuest.
# Modèles 100 % procéduraux (primitives, tours, extrusions) : aucun modèle ni texture externe.
# Usage : python inst_icons.py [--cutout] <dossier_sortie> [taille] [échantillons] [nom...]
#   --cutout : PNG sans fond (instrument entier, transparence) pour l'intégration ailleurs
#   (module « bpy » de PyPI ou : blender -b -P inst_icons.py -- <dossier_sortie> ...)
# Puis : python pack_atlas.py <dossier_sortie> ../../assets/instart.bin
import math
import os
import sys

import bpy
from mathutils import Vector

ORDER = ["grand", "upright", "epiano", "organ", "synth", "drummachine", "snare", "bongos", "mallets", "kalimba", "steelpan",
         "acoustic", "electric", "bass", "violin", "cello", "harp", "sax", "flute", "trumpet", "accordion", "mic", "sampler"]

# ------------------------------------------------------------------ scène


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.render.film_transparent = True
    sc.render.image_settings.file_format = "PNG"
    sc.render.image_settings.color_mode = "RGBA"
    sc.cycles.use_denoising = True
    try:
        sc.view_settings.view_transform = "Standard"
        sc.view_settings.look = "None"
    except Exception:
        pass
    w = bpy.data.worlds.new("World")
    sc.world = w
    w.use_nodes = True
    nt = w.node_tree
    bg = nt.nodes["Background"]
    # studio : dégradé vertical (haut clair, bas sombre) pour de beaux reflets sur le chrome et la laque
    tc = nt.nodes.new("ShaderNodeTexCoord")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.45
    ramp.color_ramp.elements[0].color = (0.02, 0.02, 0.025, 1)
    ramp.color_ramp.elements[1].position = 0.75
    ramp.color_ramp.elements[1].color = (0.9, 0.92, 1.0, 1)
    mr = nt.nodes.new("ShaderNodeMapRange")
    mr.inputs["From Min"].default_value = -1
    mr.inputs["From Max"].default_value = 1
    nt.links.new(tc.outputs["Generated"], sep.inputs[0])
    nt.links.new(sep.outputs["Z"], ramp.inputs[0])
    # rayons caméra : fond de studio sombre (l'image est opaque) ; reflets : dégradé lumineux
    lp = nt.nodes.new("ShaderNodeLightPath")
    mix = nt.nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    mix.inputs["B"].default_value = (0.012, 0.012, 0.014, 1)
    nt.links.new(ramp.outputs[0], mix.inputs["A"])
    nt.links.new(lp.outputs["Is Camera Ray"], mix.inputs["Factor"])
    nt.links.new(mix.outputs["Result"], bg.inputs["Color"])
    bg.inputs["Strength"].default_value = 0.4
    sc.render.film_transparent = False
    return sc


def light(name, loc, rot, size, energy, color=(1, 1, 1)):
    ld = bpy.data.lights.new(name, "AREA")
    ld.size = size
    ld.energy = energy
    ld.color = color
    ob = bpy.data.objects.new(name, ld)
    bpy.context.scene.collection.objects.link(ob)
    ob.location = loc
    ob.rotation_euler = [math.radians(a) for a in rot]
    return ob


def studio(accent=(1.0, 0.55, 0.2)):
    light("key", (-3, -4, 5), (50, 0, -35), 4, 650)
    light("fill", (4, -3, 2.5), (65, 0, 50), 5, 200, (0.85, 0.9, 1.0))
    light("rim", (1, 5, 4), (-55, 0, 170), 3, 700, accent)   # liseré coloré derrière (comme le trait orange de l'image)


def shadow_floor(z=0.0):
    """sol de studio : surface sombre satinée (visible, l'icône est entièrement remplie)"""
    bpy.ops.mesh.primitive_plane_add(size=60, location=(0, 0, z))
    p = bpy.context.active_object
    p.name = "floor"
    p.data.materials.append(mat("floormat", (0.035, 0.034, 0.036), rough=0.32))
    return p


def world_points(focus=None):
    """sommets réels (maillage évalué : modificateurs et biseaux de courbes compris) ; focus = préfixes de noms"""
    dg = bpy.context.evaluated_depsgraph_get()
    pts = []
    for o in bpy.context.scene.objects:
        if focus and not any(o.name.startswith(f) for f in focus):
            continue
        if o.type in ("MESH", "CURVE") and o.name != "floor":
            oe = o.evaluated_get(dg)
            me = oe.to_mesh()
            mw = oe.matrix_world
            pts.extend(mw @ v.co for v in me.vertices)
            oe.to_mesh_clear()
    return pts


def fit_camera(az=28, el=24, lens=70, margin=1.10, focus=None, zoom=1.0, dx=0.0, dy=0.0, persp=False):
    """cadrage : zoom < 1 resserre sur la partie « focus » pour que l'instrument remplisse l'icône ; dx, dy décalent
    le centre (fractions du cadre)"""
    sc = bpy.context.scene
    pts = world_points(focus) or world_points()
    a, e = math.radians(az), math.radians(el)
    d = Vector((math.sin(a) * math.cos(e), -math.cos(a) * math.cos(e), math.sin(e)))   # de la cible vers la caméra
    fwd = -d
    right = fwd.cross(Vector((0, 0, 1))).normalized()
    up = right.cross(fwd).normalized()
    xs = [p.dot(right) for p in pts]
    ys = [p.dot(up) for p in pts]
    zs = [p.dot(fwd) for p in pts]
    cx, cy = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2
    ext = max(max(xs) - min(xs), max(ys) - min(ys)) * margin * zoom
    cx += dx * ext
    cy += dy * ext
    allz = [p.dot(fwd) for p in world_points()]
    depth = max(allz) - min(allz)
    centre = right * cx + up * cy + fwd * ((min(zs) + max(zs)) / 2)
    cd = bpy.data.cameras.new("cam")
    cd.lens = lens
    cd.sensor_width = 36
    fov = 2 * math.atan(18 / lens)
    dist = (ext / 2) / math.tan(fov / 2) + depth / 2
    cam = bpy.data.objects.new("cam", cd)
    sc.collection.objects.link(cam)
    dist = max(dist, depth + ext)   # la caméra reste devant tout l'instrument
    cam.location = centre + d * dist
    cd.lens = 18 / ((ext / 2) / dist)
    cam.rotation_euler = fwd.to_track_quat("-Z", "Y").to_euler()
    if persp:   # ajustement exact en perspective : tous les sommets dans le cadre, centré par décalage optique
        us, vs = [], []
        for p in world_points():
            r = p - cam.location
            z = r.dot(fwd)
            us.append(r.dot(right) / z)
            vs.append(r.dot(up) / z)
        uc, vc = (min(us) + max(us)) / 2, (min(vs) + max(vs)) / 2
        h = max(max(us) - min(us), max(vs) - min(vs)) / 2 * margin
        cd.lens = 18 / h
        cd.shift_x = cd.lens * uc / 36
        cd.shift_y = cd.lens * vc / 36
    sc.camera = cam
    cd.clip_end = dist * 4

# ------------------------------------------------------------------ matériaux


def mat(name, color, metal=0.0, rough=0.4, coat=0.0, emit=None, estr=0.0, spec=0.5):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*color, 1)
    b.inputs["Metallic"].default_value = metal
    b.inputs["Roughness"].default_value = rough
    if coat:
        b.inputs["Coat Weight"].default_value = coat
        b.inputs["Coat Roughness"].default_value = 0.03
    if emit:
        b.inputs["Emission Color"].default_value = (*emit, 1)
        b.inputs["Emission Strength"].default_value = estr
    return m


def wood_proc(name, c0, c1, scale=14.0, coat=0.6, rough=0.35):
    """bois verni procédural (repli sans textures) : veines (texture d'ondes déformée par du bruit)"""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 3
    noise.inputs["Detail"].default_value = 6
    wave = nt.nodes.new("ShaderNodeTexWave")
    wave.inputs["Scale"].default_value = scale
    wave.inputs["Distortion"].default_value = 3
    wave.inputs["Detail"].default_value = 3
    wave.inputs["Detail Scale"].default_value = 1.5
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.2
    ramp.color_ramp.elements[1].position = 0.9
    ramp.color_ramp.elements[0].color = (*c0, 1)
    ramp.color_ramp.elements[1].color = (*c1, 1)
    nt.links.new(tc.outputs["Object"], noise.inputs["Vector"])
    nt.links.new(tc.outputs["Object"], wave.inputs["Vector"])
    nt.links.new(wave.outputs["Fac"], ramp.inputs[0])
    nt.links.new(ramp.outputs[0], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = rough
    b.inputs["Coat Weight"].default_value = coat
    b.inputs["Coat Roughness"].default_value = 0.05
    return m


# ---- bois réels : textures photographiques CC0 (Poly Haven) projetées en boîte et recolorées vers la teinte voulue
TEX_DIR = os.environ.get("SQ_WOOD_TEX", os.path.join(os.path.dirname(os.path.abspath(__file__)), "textures"))
_TEX_MEAN = {}


def _tex(tid, suf, noncolor=False):
    path = os.path.join(TEX_DIR, "%s_%s.jpg" % (tid, suf))
    if not os.path.exists(path):
        return None
    img = bpy.data.images.load(path, check_existing=True)
    if noncolor:
        img.colorspace_settings.name = "Non-Color"
    return img


def _mean(img):
    if img.name not in _TEX_MEAN:
        px = img.pixels[:]
        n = len(px) // 4
        step = max(1, n // 20000)
        acc = [0.0, 0.0, 0.0]
        cnt = 0
        for k in range(0, n, step):
            for c in range(3):
                acc[c] += px[4 * k + c]
            cnt += 1
        _TEX_MEAN[img.name] = [a / cnt for a in acc]
    return _TEX_MEAN[img.name]


def wood(name, c0, c1, scale=14.0, coat=0.6, rough=0.35):
    """bois verni ; c0/c1 = teintes sombre/claire voulues. Avec les textures CC0 : grain photographique réel
    (choisi selon la clarté), recoloré vers la teinte moyenne voulue ; sinon : veines procédurales."""
    lum = 0.3 * c1[0] + 0.6 * c1[1] + 0.1 * c1[2]
    tid = "lacquered_cherry_wood" if lum < 0.16 else ("oak_veneer_01" if lum < 0.5 else "cherry_veneer")
    diff = _tex(tid, "diff")
    if diff is None:
        return wood_proc(name, c0, c1, scale, coat, rough)
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    mp = nt.nodes.new("ShaderNodeMapping")
    k = scale / 14.0 * 1.6
    mp.inputs["Scale"].default_value = (k, k * 0.35, k)    # grain allongé dans le sens du fil (axe Y)
    nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])

    def img_node(img):
        n = nt.nodes.new("ShaderNodeTexImage")
        n.image = img
        n.projection = "BOX"
        n.projection_blend = 0.25
        nt.links.new(mp.outputs["Vector"], n.inputs["Vector"])
        return n
    dn = img_node(diff)
    mean = _mean(diff)
    want = [(a + 2 * bb) / 3 for a, bb in zip(c0, c1)]
    tint = nt.nodes.new("ShaderNodeMix")
    tint.data_type = "RGBA"
    tint.blend_type = "MULTIPLY"
    tint.inputs["Factor"].default_value = 1.0
    tint.inputs["B"].default_value = (*[min(4.0, w / max(1e-3, mm)) for w, mm in zip(want, mean)], 1)
    nt.links.new(dn.outputs["Color"], tint.inputs["A"])
    nt.links.new(tint.outputs["Result"], b.inputs["Base Color"])
    rimg = _tex(tid, "rough", True)
    if rimg:
        rn = img_node(rimg)
        mr = nt.nodes.new("ShaderNodeMapRange")
        mr.inputs["To Min"].default_value = rough * 0.6
        mr.inputs["To Max"].default_value = min(1.0, rough * 1.4)
        nt.links.new(rn.outputs["Color"], mr.inputs["Value"])
        nt.links.new(mr.outputs["Result"], b.inputs["Roughness"])
    else:
        b.inputs["Roughness"].default_value = rough
    nimg = _tex(tid, "nor", True)
    if nimg:
        nn = img_node(nimg)
        nm = nt.nodes.new("ShaderNodeNormalMap")
        nm.inputs["Strength"].default_value = 0.6
        nt.links.new(nn.outputs["Color"], nm.inputs["Color"])
        nt.links.new(nm.outputs["Normal"], b.inputs["Normal"])
    b.inputs["Coat Weight"].default_value = coat
    b.inputs["Coat Roughness"].default_value = 0.04
    return m


def grille(name):
    """grille de micro : métal perforé (damier fin en métal/sombre)"""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    br = nt.nodes.new("ShaderNodeTexBrick")
    br.inputs["Scale"].default_value = 60
    br.inputs["Mortar Size"].default_value = 0.25
    br.inputs["Color1"].default_value = (0.02, 0.02, 0.02, 1)
    br.inputs["Color2"].default_value = (0.02, 0.02, 0.02, 1)
    br.inputs["Mortar"].default_value = (0.85, 0.85, 0.88, 1)
    nt.links.new(tc.outputs["Object"], br.inputs["Vector"])
    nt.links.new(br.outputs["Color"], b.inputs["Base Color"])
    nt.links.new(br.outputs["Fac"], b.inputs["Metallic"])
    b.inputs["Roughness"].default_value = 0.25
    return m


M = {}


def mats():
    M.clear()
    M["lacq"] = mat("lacq", (0.006, 0.006, 0.007), rough=0.08, coat=1.0)
    M["ivory"] = mat("ivory", (0.92, 0.91, 0.87), rough=0.25, coat=0.4)
    M["ebony"] = mat("ebony", (0.01, 0.01, 0.012), rough=0.2, coat=0.6)
    M["chrome"] = mat("chrome", (0.9, 0.9, 0.92), metal=1, rough=0.12)
    M["brushed"] = mat("brushed", (0.75, 0.76, 0.78), metal=1, rough=0.3)
    M["gold"] = mat("gold", (0.95, 0.68, 0.25), metal=1, rough=0.15)
    M["brass"] = mat("brass", (0.98, 0.72, 0.30), metal=1, rough=0.12)
    M["dark"] = mat("dark", (0.025, 0.025, 0.03), rough=0.45)
    M["plastic"] = mat("plastic", (0.06, 0.06, 0.07), rough=0.3, coat=0.3)
    M["white"] = mat("white", (0.9, 0.9, 0.9), rough=0.3, coat=0.3)
    M["head"] = mat("head", (0.92, 0.9, 0.85), rough=0.55)
    M["wood"] = wood("wood", (0.30, 0.10, 0.03), (0.55, 0.24, 0.07))
    M["woodl"] = wood("woodl", (0.55, 0.30, 0.11), (0.78, 0.50, 0.24))
    M["woodd"] = wood("woodd", (0.12, 0.05, 0.02), (0.30, 0.13, 0.05))
    M["rose"] = wood("rose", (0.05, 0.02, 0.01), (0.16, 0.07, 0.03), coat=0.2, rough=0.5)
    M["string"] = mat("string", (0.85, 0.85, 0.85), metal=1, rough=0.2)
    M["led"] = mat("led", (0.05, 1, 0.4), emit=(0.15, 1.0, 0.45), estr=6)
    M["screen"] = mat("screen", (0.0, 0.0, 0.0), rough=0.1, coat=1)
    M["lcd"] = mat("lcd", (0.1, 0.8, 1.0), emit=(0.25, 0.8, 1.0), estr=4)
    M["red"] = mat("red", (0.55, 0.02, 0.03), rough=0.15, coat=1)
    M["tolex"] = mat("tolex", (0.45, 0.03, 0.04), rough=0.6)
    M["blue"] = mat("blue", (0.02, 0.12, 0.6), rough=0.12, coat=1)
    M["felt"] = mat("felt", (0.25, 0.3, 0.9), rough=0.9)
    M["pearl"] = mat("pearl", (0.95, 0.93, 0.88), rough=0.15, coat=1)
    M["grille"] = grille("grille")
    for n, c in (("padO", (1, 0.35, 0.08)), ("padY", (1, 0.75, 0.1)), ("padB", (0.2, 0.6, 1)), ("padW", (0.85, 0.85, 0.85))):
        M[n] = mat(n, c, rough=0.45, emit=c, estr=0.6)

# ------------------------------------------------------------------ primitives


def link(ob, m=None):
    if m is not None:
        ob.data.materials.append(m)
    return ob


def smooth(ob):
    for p in ob.data.polygons:
        p.use_smooth = True


def box(c, s, m, bev=0.02, seg=3):
    bpy.ops.mesh.primitive_cube_add(location=c)
    o = bpy.context.active_object
    o.scale = (s[0] / 2, s[1] / 2, s[2] / 2)
    bpy.ops.object.transform_apply(scale=True)
    if bev > 0:
        md = o.modifiers.new("b", "BEVEL")
        md.width = bev
        md.segments = seg
        md.limit_method = "ANGLE"
        smooth(o)
        o.modifiers.new("w", "WEIGHTED_NORMAL")
    return link(o, m)


def cyl(c, r, h, m, rot=(0, 0, 0), seg=48, bev=0.0):
    bpy.ops.mesh.primitive_cylinder_add(radius=r, depth=h, location=c, vertices=seg, rotation=[math.radians(a) for a in rot])
    o = bpy.context.active_object
    smooth(o)
    if bev > 0:
        md = o.modifiers.new("b", "BEVEL")
        md.width = bev
        md.segments = 3
        md.limit_method = "ANGLE"
        o.modifiers.new("w", "WEIGHTED_NORMAL")
    return link(o, m)


def sph(c, r, m, scale=(1, 1, 1)):
    bpy.ops.mesh.primitive_uv_sphere_add(radius=r, location=c, segments=48, ring_count=24)
    o = bpy.context.active_object
    o.scale = scale
    smooth(o)
    return link(o, m)


def torus(c, R, r, m, rot=(0, 0, 0)):
    bpy.ops.mesh.primitive_torus_add(major_radius=R, minor_radius=r, location=c, rotation=[math.radians(a) for a in rot],
                                     major_segments=64, minor_segments=16)
    o = bpy.context.active_object
    smooth(o)
    return link(o, m)


def mesh_from(name, verts, faces, m):
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.update()
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    smooth(o)
    return link(o, m)


def lathe(name, prof, m, c=(0, 0, 0), seg=64, rot=(0, 0, 0)):
    """surface de révolution autour de Z ; prof = [(rayon, z), ...]"""
    verts, faces = [], []
    n = len(prof)
    for i in range(seg):
        a = 2 * math.pi * i / seg
        for r, z in prof:
            verts.append((r * math.cos(a), r * math.sin(a), z))
    for i in range(seg):
        j = (i + 1) % seg
        for k in range(n - 1):
            faces.append((i * n + k, j * n + k, j * n + k + 1, i * n + k + 1))
    o = mesh_from(name, verts, faces, m)
    o.location = c
    o.rotation_euler = [math.radians(a) for a in rot]
    return o


def slab(name, outline, z0, z1, m, bev=0.02):
    """extrusion d'un contour (x, y) entre z0 et z1, bords arrondis"""
    n = len(outline)
    verts = [(x, y, z0) for x, y in outline] + [(x, y, z1) for x, y in outline]
    faces = [tuple(range(n - 1, -1, -1)), tuple(range(n, 2 * n))]
    for i in range(n):
        j = (i + 1) % n
        faces.append((i, j, n + j, n + i))
    o = mesh_from(name, verts, faces, m)
    for p in o.data.polygons:
        p.use_smooth = len(p.vertices) == 4
    if bev:
        md = o.modifiers.new("b", "BEVEL")
        md.width = bev
        md.segments = 4
        md.limit_method = "ANGLE"
        o.modifiers.new("w", "WEIGHTED_NORMAL")
    return o


def g(t, c, w):
    return math.exp(-((t - c) / w) ** 2)


def env(t):
    """bouts arrondis du contour (0 aux extrémités, ~1 au milieu)"""
    return max(0.0, 1 - (2 * t - 1) ** 6) ** 0.5


def body_outline(widths, y0, y1, n=80):
    """contour symétrique : widths(t) → demi-largeur pour t ∈ [0, 1] de y0 (bas) à y1 (haut)"""
    right, left = [], []
    for i in range(n + 1):
        t = i / n
        y = y0 + (y1 - y0) * t
        w = max(0.002, widths(t))
        right.append((w, y))
        left.append((-w, y))
    return right + left[::-1][1:-1]


def tube(name, pts, r, m, taper=None, res=6):
    """tube le long d'une polyligne (courbe avec profil circulaire ; taper(t) → facteur de rayon)"""
    cu = bpy.data.curves.new(name, "CURVE")
    cu.dimensions = "3D"
    cu.bevel_depth = r
    cu.bevel_resolution = res
    cu.use_fill_caps = True
    sp = cu.splines.new("POLY")
    sp.points.add(len(pts) - 1)
    for i, p in enumerate(pts):
        sp.points[i].co = (*p, 1)
        if taper:
            sp.points[i].radius = taper(i / max(1, len(pts) - 1))
    o = bpy.data.objects.new(name, cu)
    bpy.context.scene.collection.objects.link(o)
    o.data.materials.append(m)
    return o


def bez_pts(p0, p1, p2, p3, n=40):
    out = []
    for i in range(n + 1):
        t = i / n
        u = 1 - t
        out.append(tuple(u ** 3 * a + 3 * u * u * t * b + 3 * u * t * t * c + t ** 3 * d for a, b, c, d in zip(p0, p1, p2, p3)))
    return out


def parent_all(rot=(0, 0, 0), loc=(0, 0, 0)):
    """regroupe les objets créés sous un vide (pour pivoter l'instrument entier)"""
    sc = bpy.context.scene
    e = bpy.data.objects.new("root", None)
    sc.collection.objects.link(e)
    for o in list(sc.objects):
        if o.type in ("MESH", "CURVE") and o.parent is None and o.name != "floor":
            o.parent = e
    e.rotation_euler = [math.radians(a) for a in rot]
    e.location = loc
    bpy.context.view_layer.update()
    return e


def ground_to_floor():
    """pose l'objet sur le sol (z min = 0)"""
    zmin = min(p.z for p in world_points())
    root = bpy.data.objects.get("root")
    if root:
        root.location.z -= zmin
        bpy.context.view_layer.update()

# ------------------------------------------------------------------ éléments communs


def keyboard(x0, y_front, z, width, nwhite, depth=0.55, start=0, black_mat=None):
    w = width / nwhite
    for i in range(nwhite):
        box((x0 + (i + 0.5) * w, y_front + depth / 2, z), (w * 0.94, depth, 0.07), M["ivory"], bev=0.008)
    has_black = [True, True, False, True, True, True, False]
    for i in range(nwhite - 1):
        if has_black[(i + start) % 7]:
            box((x0 + (i + 1) * w, y_front + depth * 0.68, z + 0.06), (w * 0.56, depth * 0.62, 0.08), black_mat or M["ebony"], bev=0.008)


def knob(c, r=0.06, h=0.06, m=None):
    cyl(c, r, h, m or M["brushed"], bev=0.01)
    cyl((c[0], c[1], c[2] + h / 2 + 0.003), r * 0.82, 0.008, M["chrome"])
    box((c[0], c[1] - r * 0.5, c[2] + h / 2 + 0.008), (r * 0.12, r * 0.7, 0.01), M["dark"], bev=0)

# ------------------------------------------------------------------ instruments


def m_upright():
    box((0, 0.3, 0.75), (1.5, 0.6, 1.5), M["lacq"], bev=0.03)
    box((0, 0.0, 0.62), (1.42, 0.05, 0.08), M["lacq"], bev=0.01)
    box((0, -0.2, 0.72), (1.5, 0.55, 0.06), M["lacq"], bev=0.01)
    keyboard(-0.66, -0.43, 0.78, 1.32, 20, depth=0.38)
    box((-0.72, -0.2, 0.85), (0.06, 0.55, 0.25), M["lacq"])
    box((0.72, -0.2, 0.85), (0.06, 0.55, 0.25), M["lacq"])
    box((0, -0.02, 1.15), (1.3, 0.04, 0.55), M["lacq"], bev=0.01)
    box((0, -0.045, 1.2), (0.3, 0.01, 0.06), M["gold"], bev=0.003)
    for x in (-0.6, 0.6):
        box((x, -0.35, 0.33), (0.08, 0.08, 0.66), M["lacq"])
    for dx in (-0.05, 0.05):
        box((dx, -0.05, 0.05), (0.03, 0.12, 0.015), M["gold"], bev=0.004)


def m_organ():
    box((0, 0.35, 0.65), (1.7, 0.8, 1.3), M["wood"], bev=0.03)
    box((0, 0.35, 1.32), (1.8, 0.9, 0.06), M["wood"], bev=0.02)
    box((0, -0.1, 0.8), (1.6, 0.5, 0.06), M["woodd"], bev=0.01)
    keyboard(-0.7, -0.32, 0.86, 1.4, 20, depth=0.34)
    box((0, 0.0, 1.0), (1.6, 0.4, 0.05), M["woodd"], bev=0.01)
    keyboard(-0.7, -0.15, 1.05, 1.4, 20, depth=0.3)
    cols = [M["woodd"], M["woodd"], M["white"], M["white"], M["plastic"], M["white"], M["plastic"], M["plastic"], M["white"]]
    for i in range(9):
        box((-0.4 + i * 0.1, -0.02, 1.2 + 0.05 * (i % 3)), (0.05, 0.05, 0.2), cols[i], bev=0.01)
    for x in (-0.55, 0.0, 0.55):   # pédalier
        box((x, -0.45, 0.04), (0.4, 0.3, 0.06), M["woodd"])


def m_synth():
    # façon image 1 : contrôleur noir, écran LED vert, potentiomètres, plaque translucide inclinée derrière
    box((0, 0.25, 0.12), (2.0, 0.9, 0.24), M["plastic"], bev=0.04)
    box((0, 0.52, 0.28), (2.0, 0.36, 0.1), M["plastic"], bev=0.03)
    keyboard(-0.92, -0.18, 0.26, 1.84, 21, depth=0.5)
    box((-0.6, 0.52, 0.335), (0.5, 0.18, 0.02), M["screen"], bev=0.005)
    for i in range(5):
        cyl((-0.78 + i * 0.09, 0.52, 0.348), 0.02, 0.01, M["led"])
    for i in range(6):
        knob((-0.2 + i * 0.17, 0.55, 0.36), r=0.045, h=0.05)
    for i in range(4):
        box((-0.2 + i * 0.17 + 0.08, 0.43, 0.34), (0.08, 0.05, 0.02), M["chrome"], bev=0.006)
    for i in range(2):
        box((-0.92 + i * 0.12, 0.3, 0.3), (0.06, 0.2, 0.02), M["plastic"], bev=0.005)


def m_drummachine(sampler=False):
    box((0, 0, 0.08), (1.4, 1.5, 0.16), M["plastic"], bev=0.05)
    box((-0.25, 0.48, 0.17), (0.7, 0.3, 0.02), M["screen"], bev=0.01)
    if sampler:
        for i in range(30):
            h = 0.02 + 0.2 * abs(math.sin(i * 1.7)) * (1 - i / 34)
            box((-0.55 + i * 0.02, 0.48, 0.185), (0.008, h, 0.005), M["lcd"], bev=0)
    else:
        for i in range(4):
            box((-0.47 + i * 0.15, 0.48, 0.185), (0.1, 0.14, 0.005), M["lcd"], bev=0.004)
    for i in range(2):
        knob((0.32 + i * 0.22, 0.5, 0.2), r=0.07, h=0.06)
    pc = [M["padO"], M["padY"], M["padB"], M["padW"]]
    for r in range(3):
        for c in range(4):
            box((-0.48 + c * 0.32, 0.1 - r * 0.3, 0.18), (0.27, 0.25, 0.05), pc[(r + c) % 4], bev=0.03)


def m_snare(shell=None):
    shell = shell or M["red"]
    cyl((0, 0, 0.35), 0.7, 0.6, shell)
    for z in (0.06, 0.64):
        torus((0, 0, z + 0.03), 0.715, 0.02, M["chrome"])
        lathe("hoop", [(0.70, z - 0.03), (0.73, z - 0.03), (0.73, z + 0.03), (0.70, z + 0.03)], M["chrome"])
    cyl((0, 0, 0.655), 0.705, 0.01, M["head"])
    for i in range(8):
        a = 2 * math.pi * i / 8 + 0.2
        x, y = 0.72 * math.cos(a), 0.72 * math.sin(a)
        cyl((x, y, 0.35), 0.022, 0.5, M["chrome"])
        box((x * 1.02, y * 1.02, 0.35), (0.06, 0.06, 0.12), M["chrome"], bev=0.02)
    for s in (-1, 1):   # baguettes
        p0 = Vector((s * 0.9, -0.2, 1.1))
        p1 = Vector((s * -0.1, 0.05, 0.72))
        tube("stick", [tuple(p0), tuple(p1)], 0.022, M["woodl"], taper=lambda t: 1 - 0.45 * t)
        sph(tuple(p1), 0.02, M["woodl"])


def m_bongos():
    for x, r, h in ((-0.42, 0.36, 0.75), (0.42, 0.44, 0.85)):
        lathe("shell", [(r * 0.75, 0), (r * 0.78, 0.1), (r, h), (0.0001, h)], M["wood"], c=(x, 0, 0))
        cyl((x, 0, h + 0.005), r * 0.98, 0.01, M["head"])
        torus((x, 0, h), r, 0.025, M["chrome"])
        torus((x, 0, h - 0.08), r * 0.98, 0.015, M["chrome"])
    box((0, 0, 0.5), (0.2, 0.12, 0.12), M["chrome"], bev=0.02)


def m_mallets():
    box((0, 0.35, 0.3), (2.0, 0.08, 0.06), M["woodd"])
    box((0, -0.35, 0.3), (2.0, 0.08, 0.06), M["woodd"])
    for i in range(9):
        L = 1.1 - i * 0.07
        x = -0.85 + i * 0.21
        box((x, 0, 0.36), (0.17, L, 0.05), M["rose"], bev=0.01)
        cyl((x, 0, 0.15), 0.035, 0.3 - i * 0.01, M["brushed"])
    for x in (-0.95, 0.95):
        box((x, 0, 0.15), (0.06, 0.8, 0.3), M["woodd"])
    for dx in (0.2, 0.5):
        tube("m", [(dx, -0.9, 0.9), (dx - 0.2, -0.1, 0.43)], 0.012, M["woodl"])
        sph((dx, -0.9, 0.9), 0.07, M["felt"])


def m_steelpan():
    steel = mat("steel", (0.8, 0.8, 0.82), metal=1, rough=0.22)
    lathe("skirt", [(0.75, 0.0), (0.76, 0.35), (0.78, 0.45)], M["red"])
    torus((0, 0, 0.45), 0.78, 0.02, steel)
    lathe("bowl", [(0.78, 0.45), (0.7, 0.42), (0.45, 0.33), (0.2, 0.29), (0.0001, 0.28)], steel)
    for i in range(8):
        a = 2 * math.pi * i / 8
        sph((0.5 * math.cos(a), 0.5 * math.sin(a), 0.385), 0.13, M["brushed"], scale=(1, 0.75, 0.12))
    sph((0, 0, 0.29), 0.12, M["brushed"], scale=(1, 0.8, 0.12))


def m_flute():
    cyl((0, 0, 0), 0.06, 2.6, M["chrome"], rot=(0, 90, 0))
    cyl((-1.05, 0, 0.055), 0.03, 0.02, M["dark"])
    for i in range(9):
        x = -0.3 + i * 0.16
        cyl((x, 0, 0.065), 0.045, 0.025, M["chrome"])
        cyl((x, 0, 0.08), 0.03, 0.01, M["pearl"])
    tube("rod", [(-0.35, -0.07, 0.04), (1.0, -0.07, 0.04)], 0.012, M["chrome"])
    parent_all(rot=(0, -32, -12), loc=(0, 0, 0.3))


# ---- outils de contour (modélisation d'après des proportions réelles)


def chaikin(pts, it=4, closed=True, keep=()):
    """lissage de Chaikin ; les indices de « keep » restent des angles vifs (coins du violon)"""
    for _ in range(it):
        out = []
        n = len(pts)
        rng = range(n) if closed else range(n - 1)
        if not closed:
            out.append(pts[0])
        for i in rng:
            a, b = pts[i], pts[(i + 1) % n]
            if i in keep:
                out.append(a)
            else:
                out.append((0.75 * a[0] + 0.25 * b[0], 0.75 * a[1] + 0.25 * b[1]))
            out.append((0.25 * a[0] + 0.75 * b[0], 0.25 * a[1] + 0.75 * b[1]))
        if not closed:
            out.append(pts[-1])
        keep = tuple(2 * k for k in keep)
        pts = out
    return pts


def ccw(pts):
    a = sum(pts[i][0] * pts[(i + 1) % len(pts)][1] - pts[(i + 1) % len(pts)][0] * pts[i][1] for i in range(len(pts)))
    return pts if a > 0 else pts[::-1]


def mirror_half(half):
    """demi-contour droit (de bas en haut, x ≥ 0) → contour fermé symétrique"""
    return [(x, y) for x, y in half] + [(-x, y) for x, y in half[::-1][1:-1]]


def offset(pts, d):
    """contour décalé vers l'intérieur (d > 0) ; pts dans le sens trigonométrique"""
    n = len(pts)
    out = []
    for i in range(n):
        a, b, c = pts[i - 1], pts[i], pts[(i + 1) % n]
        t = Vector((c[0] - a[0], c[1] - a[1]))
        if t.length < 1e-9:
            out.append(b)
            continue
        t.normalize()
        nrm = Vector((-t.y, t.x))
        out.append((b[0] + nrm.x * d, b[1] + nrm.y * d))
    return out


def wall(name, outline, z0, z1, thick, m):
    """paroi (éclisse) : contour extrudé sans fond ni dessus, épaissie"""
    n = len(outline)
    verts = [(x, y, z0) for x, y in outline] + [(x, y, z1) for x, y in outline]
    faces = [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)]
    o = mesh_from(name, verts, faces, m)
    sd = o.modifiers.new("s", "SOLIDIFY")
    sd.thickness = thick
    sd.offset = 1
    bv = o.modifiers.new("b", "BEVEL")
    bv.width = thick * 0.4
    bv.segments = 3
    bv.limit_method = "ANGLE"
    return o


def outline_tube(name, outline, z, r, m):
    pts = [(x, y, z) for x, y in outline] + [(outline[0][0], outline[0][1], z)]
    return tube(name, pts, r, m, res=2)

# ---- piano à queue de concert (274 × 156 cm, éclisse en « S »)


def grand_outline():
    pts = [(-0.76, 0.0), (0.76, 0.0), (0.76, 0.42)]
    pts += bez_pts((0.76, 0.42, 0), (0.74, 0.95, 0), (0.05, 1.05, 0), (0.0, 1.62, 0), 16)[1:]
    pts = [(p[0], p[1]) for p in pts[:3]] + [(p[0], p[1]) for p in pts[3:]]
    tail = bez_pts((0.0, 1.62, 0), (-0.04, 2.15, 0), (-0.76, 2.22, 0), (-0.76, 1.75, 0), 14)[1:]
    pts += [(p[0], p[1]) for p in tail]
    return ccw([(x, y * 1.2) for x, y in chaikin(pts, 2)])   # 1,52 × 2,66 : proportions d'un 274 × 156 cm


def m_grand():
    ol = grand_outline()
    inner = offset(ol, 0.04)
    wall("rim", ol, 0.62, 0.98, 0.04, M["lacq"])
    slab("bottom", ol, 0.60, 0.66, M["lacq"], bev=0.01)
    slab("board", inner, 0.66, 0.78, M["woodl"], bev=0)                  # table d'harmonie (épicéa)
    plate = slab("plate", offset(ol, 0.10), 0.80, 0.83, M["gold"], bev=0.01)   # cadre en fonte doré
    for i in range(5):   # ouvertures du cadre
        cyl((-0.45 + i * 0.16, 1.0 + 0.12 * (i % 2), 0.832), 0.06, 0.004, M["woodl"])
    for i in range(34):   # cordes : des pointes d'accroche (fond) aux chevilles (avant)
        x = -0.66 + i * 0.039
        yb = 2.25 - 1.3 * (x + 0.66) / 1.3
        box((x, (0.28 + yb) / 2, 0.86), (0.004, yb - 0.28, 0.004), M["string"], bev=0)
    box((0, 0.22, 0.86), (1.4, 0.06, 0.05), M["lacq"], bev=0.01)   # étouffoirs
    box((0, 0.17, 0.85), (1.42, 0.08, 0.02), M["gold"], bev=0.005)  # sommier
    # couvercle relevé à ~40° sur sa charnière (côté basses), tenu par la béquille
    lid = slab("lid", ol, 0.0, 0.03, M["lacq"], bev=0.008)
    lid.data.transform(__import__("mathutils").Matrix.Translation((0.76, 0, 0)))
    lid.location = (-0.76, 0, 0.98)
    lid.rotation_euler = (0, math.radians(-40), 0)
    tube("prop", [(0.5, 1.1, 0.98), (0.42, 1.1, 1.84)], 0.012, M["lacq"])
    # pupitre incliné
    desk = box((0, 0.33, 1.13), (0.95, 0.025, 0.32), M["lacq"], bev=0.008)
    desk.rotation_euler = (math.radians(-18), 0, 0)
    box((0, 0.27, 0.985), (0.95, 0.06, 0.02), M["lacq"], bev=0.005)
    # clavier : bloc, joues, cylindre (fallboard) ouvert, nom en laiton
    box((0, -0.12, 0.68), (1.62, 0.34, 0.1), M["lacq"], bev=0.01)
    keyboard(-0.72, -0.27, 0.755, 1.44, 26, depth=0.25)
    for x in (-0.78, 0.78):
        box((x, -0.12, 0.78), (0.08, 0.34, 0.16), M["lacq"], bev=0.02)
    box((0, 0.03, 0.82), (1.48, 0.05, 0.12), M["lacq"], bev=0.01)
    box((0, 0.004, 0.835), (0.14, 0.004, 0.018), M["gold"], bev=0)
    # pieds galbés à roulettes laiton, lyre et 3 pédales
    for x, y in ((-0.68, 0.05), (0.68, 0.05), (-0.55, 2.4)):
        lathe("leg", [(0.0001, 0.06), (0.05, 0.06), (0.055, 0.1), (0.045, 0.3), (0.055, 0.5), (0.075, 0.58), (0.075, 0.62), (0.0001, 0.62)], M["lacq"], c=(x, y, 0))
        sph((x, y, 0.035), 0.035, M["gold"])
        cyl((x, y, 0.07), 0.04, 0.02, M["gold"])
    for dx in (-0.09, 0.09):
        box((dx, 0.35, 0.33), (0.03, 0.04, 0.55), M["lacq"], bev=0.008)
    box((0, 0.35, 0.08), (0.3, 0.12, 0.05), M["lacq"], bev=0.01)
    for dx in (-0.07, 0, 0.07):
        box((dx, 0.27, 0.07), (0.035, 0.12, 0.012), M["gold"], bev=0.004)

# ---- guitares


def interp(cps, t):
    """interpolation de Catmull-Rom sur [(t, v), ...]"""
    for i in range(len(cps) - 1):
        if cps[i][0] <= t <= cps[i + 1][0]:
            p0 = cps[max(0, i - 1)][1]
            p1, p2 = cps[i][1], cps[i + 1][1]
            p3 = cps[min(len(cps) - 1, i + 2)][1]
            u = (t - cps[i][0]) / (cps[i + 1][0] - cps[i][0])
            return 0.5 * ((2 * p1) + (-p0 + p2) * u + (2 * p0 - 5 * p1 + 4 * p2 - p3) * u * u + (-p0 + 3 * p1 - 3 * p2 + p3) * u ** 3)
    return cps[-1][1]


def dread_outline():
    # dreadnought : 508 mm de long, bas 397 mm, taille 273 mm, haut 292 mm (→ demi-largeurs normalisées)
    cps = [(0, 0.0), (0.015, 0.2), (0.06, 0.33), (0.17, 0.39), (0.3, 0.375), (0.45, 0.30), (0.55, 0.27), (0.66, 0.285),
           (0.78, 0.29), (0.88, 0.255), (0.95, 0.19), (0.99, 0.1), (1.0, 0.0)]
    half = [(max(0.0, interp(cps, i / 60)), i / 60) for i in range(61)]
    return ccw(mirror_half(half))


def strat_outline():
    pts = [(0, -0.01), (0.22, 0.01), (0.37, 0.10), (0.42, 0.28), (0.37, 0.44), (0.30, 0.54), (0.33, 0.66), (0.37, 0.82), (0.34, 0.96),
           (0.27, 0.98), (0.20, 0.86), (0.13, 0.74), (0.09, 0.70), (-0.09, 0.70), (-0.14, 0.76), (-0.20, 0.94), (-0.25, 1.06), (-0.32, 1.06),
           (-0.37, 0.92), (-0.36, 0.72), (-0.31, 0.58), (-0.38, 0.46), (-0.43, 0.28), (-0.38, 0.10), (-0.22, 0.01)]
    return ccw(chaikin(pts, 4))


def pguard_outline():
    pts = [(0.30, 0.14), (0.33, 0.32), (0.27, 0.50), (0.25, 0.62), (0.16, 0.70), (0.09, 0.69), (-0.09, 0.69), (-0.16, 0.78), (-0.24, 0.80),
           (-0.27, 0.66), (-0.20, 0.52), (-0.24, 0.36), (-0.12, 0.2), (0.12, 0.26)]
    return ccw(chaikin(pts, 3))


def m_guitar(kind):
    """kind 0 : folk dreadnought ; 1 : électrique double pan coupé (3 micros) ; 2 : basse 4 cordes"""
    L = 1.5 if kind == 0 else 1.25
    thick = 0.30 if kind == 0 else 0.13
    base = dread_outline() if kind == 0 else strat_outline()
    ol = [(x * L, y * L) for x, y in base]
    if kind == 0:
        top = wood("spruce", (0.78, 0.58, 0.34), (0.92, 0.74, 0.48), coat=0.9, rough=0.25)
        wall("sides", ol, 0.0, thick - 0.012, 0.025, M["wood"])
        slab("back", ol, 0.0, 0.02, M["wood"], bev=0.004)
        slab("top", ol, thick - 0.02, thick, top, bev=0.006)
        outline_tube("binding", ol, thick - 0.004, 0.012, M["ivory"])
        sh = 0.62 * L
        cyl((0, sh, thick + 0.0005), 0.13, 0.002, M["dark"], seg=64)
        for r, w in ((0.16, 0.008), (0.175, 0.004), (0.19, 0.008)):
            torus((0, sh, thick), r, w, M["woodd"])
        pg = [(0.12 + 0.13 * math.cos(a), sh - 0.05 + 0.17 * math.sin(a)) for a in [i * 2 * math.pi / 40 for i in range(40)]]
        slab("pickguard", [(x, y) for x, y in pg if x > 0.07] or pg, thick, thick + 0.004, mat("tort", (0.08, 0.02, 0.01), rough=0.2, coat=1), bev=0)
        br = 0.22 * L
        box((0, br, thick + 0.015), (0.48, 0.1, 0.03), M["rose"], bev=0.01)
        box((0, br + 0.025, thick + 0.032), (0.2, 0.01, 0.012), M["ivory"], bev=0.002)
        for i in range(6):
            cyl((-0.06 + i * 0.024, br - 0.02, thick + 0.035), 0.008, 0.012, M["ivory"])
        bridge_y, nut_y = br + 0.025, L + 0.95
    else:
        bodym = M["red"] if kind == 1 else mat("sunburst", (0.02, 0.10, 0.45), rough=0.1, coat=1)
        slab("body", ol, 0.0, thick, bodym, bev=0.035)
        pg = [(x * L, y * L) for x, y in pguard_outline()]
        slab("guard", pg, thick, thick + 0.006, M["white"] if kind == 1 else mat("tort2", (0.04, 0.02, 0.01), rough=0.2, coat=1), bev=0.002)
        if kind == 1:
            for i, y in enumerate((0.36, 0.52, 0.66)):
                b = box((0.0, y * L, thick + 0.02), (0.2, 0.06, 0.03), M["white"], bev=0.012)
                b.rotation_euler = (0, 0, math.radians(-8 if i == 0 else 0))
                for k in range(6):
                    cyl((-0.06 + k * 0.024, y * L, thick + 0.036), 0.006, 0.004, M["chrome"])
            box((0, 0.2 * L, thick + 0.012), (0.24, 0.12, 0.016), M["chrome"], bev=0.004)
            for i, (x, y) in enumerate(((0.2, 0.30), (0.25, 0.22), (0.27, 0.13))):
                lathe("knob", [(0.0001, 0.05), (0.03, 0.05), (0.034, 0.0), (0.0001, 0.0)], M["white"], c=(x * L, y * L, thick))
            box((0.24 * L, 0.42 * L, thick + 0.01), (0.012, 0.06, 0.02), M["white"], bev=0.003)
        else:
            for k, (x, y) in enumerate(((-0.05, 0.50), (0.06, 0.46))):
                box((x * L, y * L, thick + 0.02), (0.11, 0.05, 0.03), M["dark"], bev=0.01)
            box((0, 0.2 * L, thick + 0.012), (0.2, 0.1, 0.016), M["chrome"], bev=0.004)
            for x, y in ((0.2, 0.25), (0.25, 0.15)):
                lathe("knob", [(0.0001, 0.05), (0.035, 0.05), (0.038, 0.0), (0.0001, 0.0)], M["chrome"], c=(x * L, y * L, thick))
        bridge_y, nut_y = 0.2 * L + 0.02, L * 0.7 + (1.6 if kind == 2 else 1.2)
    # manche : touche en palissandre, frettes en maillechort, repères nacrés, sillet en os
    neck0 = (0.7 * L if kind else L * 0.98)
    nl = nut_y - neck0
    nw0, nw1 = (0.115, 0.095) if kind != 2 else (0.12, 0.09)
    zf = thick + (0.02 if kind == 0 else 0.03)
    neckm = M["woodl"] if kind == 1 else M["wood"]
    q = [(nw0 / 2 + 0.008, neck0 - 0.06), (nw1 / 2 + 0.006, nut_y), (-nw1 / 2 - 0.006, nut_y), (-nw0 / 2 - 0.008, neck0 - 0.06)]
    slab("neck", ccw(q), zf - 0.06, zf - 0.008, neckm, bev=0.012)
    fb = [(nw0 / 2, neck0 - 0.06), (nw1 / 2, nut_y), (-nw1 / 2, nut_y), (-nw0 / 2, neck0 - 0.06)]
    slab("fret", ccw(fb), zf - 0.008, zf + 0.008, M["rose"] if kind != 1 else M["woodl"], bev=0.002)
    scale = (nut_y - bridge_y)
    for f in range(1, 22):
        y = nut_y - scale * (1 - 2 ** (-f / 12))
        if y < neck0 - 0.05:
            break
        w = nw1 + (nw0 - nw1) * (nut_y - y) / nl
        box((0, y, zf + 0.01), (w, 0.006, 0.006), M["string"], bev=0)
        if f in (3, 5, 7, 9, 15, 17):
            cyl((0, y + scale * 0.02, zf + 0.0085), 0.009, 0.002, M["pearl"])
        if f == 12:
            for dx in (-0.025, 0.025):
                cyl((dx, y + scale * 0.02, zf + 0.0085), 0.009, 0.002, M["pearl"])
    box((0, nut_y, zf + 0.012), (nw1, 0.012, 0.016), M["ivory"], bev=0.002)
    # tête : 3+3 (folk), 6 en ligne (électrique), 4 en ligne (basse)
    ns = 4 if kind == 2 else 6
    if kind == 0:
        hd = [(0.06, nut_y), (0.085, nut_y + 0.32), (-0.085, nut_y + 0.32), (-0.06, nut_y)]
        slab("head", ccw(hd), zf - 0.03, zf - 0.005, M["rose"], bev=0.008)
        for i in range(3):
            for sgn in (-1, 1):
                y = nut_y + 0.07 + i * 0.09
                cyl((sgn * 0.11, y, zf - 0.02), 0.014, 0.06, M["chrome"], rot=(0, 90, 0))
                box((sgn * 0.15, y, zf - 0.02), (0.02, 0.05, 0.035), M["chrome"], bev=0.01)
                cyl((sgn * 0.03, y, zf), 0.01, 0.03, M["chrome"])
    else:
        hd = chaikin([(0.05, nut_y), (0.07, nut_y + 0.12), (0.1, nut_y + 0.38), (0.06, nut_y + 0.44), (-0.03, nut_y + 0.4), (-0.06, nut_y + 0.12), (-0.05, nut_y)], 3)
        slab("head", ccw(hd), zf - 0.02, zf + 0.0, neckm, bev=0.006)
        for i in range(ns):
            y = nut_y + 0.06 + i * (0.06 if ns == 6 else 0.085)
            cyl((-0.06 if ns == 6 else -0.075, y, zf - 0.01), 0.014 if ns == 6 else 0.02, 0.05, M["chrome"], rot=(0, 90, 0))
            box((-0.11 if ns == 6 else -0.13, y, zf - 0.01), (0.04, 0.025 if ns == 6 else 0.045, 0.012), M["chrome"], bev=0.004)
            cyl((0.01, y, zf + 0.01), 0.008, 0.025, M["chrome"])
    # cordes
    for i in range(ns):
        sp = (nw1 - 0.02) / (ns - 1)
        xs = -(nw1 - 0.02) / 2 + i * sp
        xb = xs * 1.4
        tube("str", [(xb, bridge_y, thick + 0.04), (xs, nut_y, zf + 0.022)], 0.0025 + (0.002 if kind == 2 else 0.0006 * (ns - 1 - i)), M["string"], res=1)
    parent_all(rot=(90, -32, 12))



# ---- saxophone alto, à l'échelle (1 unité = 30 cm) : hauteur ≈ 72 cm, corps 471 mm, pavillon Ø 120 mm,
# perce conique de Ø 12 mm (bocal) à Ø 70 mm (culasse), 20 trous de clé sur le corps + 1 sur le bocal


def m_sax():
    U = 1 / 0.30
    r_at = lambda t: (0.006 + 0.029 * t) * U            # rayon de perce (m → unités), t = 0 haut du corps … 1 culasse
    top, bot, bow_x = 2.05, 0.32, 0.30
    body = [(0.0, 0.0, top - (top - bot) * i / 30) for i in range(31)]
    bow = bez_pts((0.0, 0, bot), (0.0, 0, 0.02), (bow_x + 0.04, 0, 0.02), (bow_x + 0.04, 0, bot), 18)[1:]
    up = bez_pts((bow_x + 0.04, 0, bot), (bow_x + 0.04, 0, 0.5), (bow_x + 0.07, 0, 0.62), (bow_x + 0.1, 0, 0.72), 10)[1:]
    path = body + bow + up
    tube("body", path, 1.0, M["brass"], taper=lambda t: r_at(min(1.0, t * 1.15)), res=10)
    # pavillon évasé : Ø 120 mm, bord roulé
    bx, bz, tilt = bow_x + 0.1, 0.72, 12
    rb = 0.06 * U
    lathe("bell", [(r_at(1.0), 0.0), (r_at(1.0) * 1.05, 0.12), (rb * 0.6, 0.3), (rb * 0.9, 0.4), (rb, 0.44), (rb * 0.96, 0.445)],
          M["brass"], c=(bx, 0, bz), rot=(0, tilt, 0))
    ta = math.radians(tilt)
    torus((bx + 0.44 * math.sin(ta), 0, bz + 0.44 * math.cos(ta)), rb, 0.012, M["brass"], rot=(0, tilt, 0))
    # bocal (Ø 12 → 18 mm) avec clé d'octave, bec et ligature
    neck = bez_pts((0, 0, top), (0, 0, top + 0.28), (-0.2, 0, top + 0.36), (-0.36, 0, top + 0.3), 16)
    tube("neck", neck, 1.0, M["brass"], taper=lambda t: r_at(0) * (1.3 - 0.45 * t))
    lathe("mp", [(0.022, 0.0), (0.028, 0.08), (0.03, 0.14), (0.016, 0.22), (0.0001, 0.22)], M["plastic"], c=(-0.36, 0, top + 0.3), rot=(0, -112, 0))
    cyl((-0.12, -0.03, top + 0.34), 0.022, 0.012, M["brass"], rot=(70, 0, 0))
    # plateaux (cheminées + tampons) le long du corps, de plus en plus grands vers le bas
    for i in range(17):
        t = 0.06 + i * 0.052
        k = min(len(body) - 1, int(t * (len(body) - 1)))
        p = path[k]
        rr = r_at(t)
        rc = rr * 0.55 + 0.02
        if i % 3 != 2:   # face joueur
            cyl((p[0], -(rr + 0.012), p[2]), rc, 0.03, M["brass"], rot=(90, 0, 0))
        else:            # côté
            cyl((p[0] + rr + 0.012, 0, p[2]), rc, 0.03, M["brass"], rot=(0, 90, 0))
    # touches nacrées : 3 main gauche (haut), 3 main droite (bas)
    for t in (0.17, 0.26, 0.35, 0.56, 0.65, 0.74):
        p = path[int(t * (len(body) - 1))]
        rr = r_at(t)
        cyl((p[0] - 0.01, -(rr + 0.05), p[2]), 0.032, 0.012, M["brass"], rot=(90, 0, 0))
        cyl((p[0] - 0.01, -(rr + 0.058), p[2]), 0.026, 0.008, M["pearl"], rot=(90, 0, 0))
    # tringles (axes des clés) et garde-clés de la culasse
    tube("rod1", [(r_at(t) * 0.7 + 0.02, -(r_at(t) * 0.7 + 0.02), top - (top - bot) * t) for t in [i / 20 for i in range(2, 19)]], 0.008, M["brass"])
    tube("rod2", [(-(r_at(t) * 0.7 + 0.02), -(r_at(t) * 0.7 + 0.02), top - (top - bot) * t) for t in [i / 20 for i in range(8, 19)]], 0.008, M["brass"])
    tube("guard", bez_pts((bow_x * 0.5, -0.24, 0.62), (bow_x * 0.9, -0.3, 0.58), (bow_x + 0.15, -0.3, 0.4), (bow_x + 0.15, -0.22, 0.3), 12), 0.01, M["brass"])
    for z in (0.95, 1.08):   # clés de pavillon (si / si♭ graves)
        cyl((bx + 0.22, 0.0, z - 0.12), 0.07, 0.035, M["brass"], rot=(0, 102, 0))
    parent_all(rot=(0, 0, -24))

# ---- harpe de concert, à l'échelle en mètres : 1,85 m, profondeur 1 m, table de 55 cm à la base,
# cordes rouges (do) et bleues (fa), console en « S », colonne à chapiteau, socle à 7 pédales


def m_harp():
    """harpe à pédales de concert (en mètres) : 1,85 m de haut, ~1 m de profondeur, table de 55 cm à la base ;
    colonne cannelée à chapiteau, console en « S » avec chevilles et disques à fourchettes, table d'épicéa avec
    barre de cordes, 40 cordes (do rouges, fa bleus, basses filées), socle à 7 pédales"""
    gold = M["gold"]
    woodm = wood("maple_h", (0.36, 0.14, 0.04), (0.62, 0.32, 0.10), scale=26, coat=1.0, rough=0.22)
    spruce = wood("spruce_h", (0.80, 0.62, 0.36), (0.92, 0.76, 0.50), scale=40, coat=0.8, rough=0.3)
    # socle : coffre à pédales sur 4 pieds, 7 pédales dans leurs encoches
    lathe("base", [(0.0001, 0.04), (0.27, 0.04), (0.30, 0.07), (0.29, 0.15), (0.24, 0.17), (0.0001, 0.17)], woodm)
    torus((0, 0, 0.16), 0.255, 0.012, gold)
    for a in (45, 135, 225, 315):
        r = math.radians(a)
        sph((0.24 * math.cos(r), 0.24 * math.sin(r), 0.035), 0.04, gold, scale=(1, 1, 0.9))
    for i in range(7):
        a = math.radians(-66 + i * 22 + (8 if i > 2 else 0))
        b = box((0.30 * math.sin(a), -0.30 * math.cos(a), 0.09), (0.028, 0.1, 0.014), M["brass"], bev=0.005)
        b.rotation_euler = (0, 0, a)
        box((0.33 * math.sin(a), -0.33 * math.cos(a), 0.1), (0.04, 0.025, 0.02), M["brass"], bev=0.006).rotation_euler = (0, 0, a)
    # colonne cannelée (pilier creux qui loge les tringles des pédales), pied évasé, chapiteau à couronne
    col0, colz0, colz1 = -0.38, 0.16, 1.62
    lathe("colfoot", [(0.075, 0.0), (0.07, 0.05), (0.05, 0.1), (0.045, 0.16), (0.0001, 0.16)], gold, c=(col0, 0, colz0 - 0.02))
    lathe("column", [(0.042, 0.0), (0.04, 0.3), (0.037, 1.2), (0.04, 1.4), (0.0001, 1.4)], gold, c=(col0, 0, colz0 + 0.12))
    for k in range(10):   # cannelures
        a = 2 * math.pi * k / 10
        tube("flute", [(col0 + 0.041 * math.cos(a), 0.041 * math.sin(a), colz0 + 0.2), (col0 + 0.038 * math.cos(a), 0.038 * math.sin(a), colz0 + 1.45)], 0.005, M["brass"], res=1)
    lathe("capital", [(0.04, 0.0), (0.06, 0.03), (0.075, 0.08), (0.09, 0.12), (0.085, 0.15), (0.06, 0.17), (0.065, 0.2), (0.08, 0.23),
                      (0.07, 0.27), (0.0001, 0.27)], gold, c=(col0, 0, colz1))
    for k in range(8):   # feuilles d'acanthe stylisées
        a = 2 * math.pi * k / 8
        sph((col0 + 0.08 * math.cos(a), 0.08 * math.sin(a), colz1 + 0.11), 0.03, gold, scale=(0.6, 0.6, 1.4))
    sph((col0, 0, colz1 + 0.3), 0.045, gold)
    # caisse : de la base (large, 55 cm) vers le haut arrière (étroite) ; dos arrondi, table d'épicéa plate
    sb0, sb1 = Vector((-0.12, 0, 0.2)), Vector((0.52, 0, 1.58))
    ax = (sb1 - sb0).normalized()
    nrm = Vector((-ax.z, 0, ax.x))
    seg, ring = 28, 18
    verts, faces = [], []
    wid = lambda t: 0.275 * (1 - t) + 0.055 * t
    dep = lambda t: 0.17 * (1 - t) + 0.05 * t
    for i in range(seg + 1):
        t = i / seg
        c = sb0.lerp(sb1, t)
        for j in range(ring + 1):
            a = math.pi * j / ring
            verts.append(tuple(c + Vector((0, -math.cos(a) * wid(t), 0)) - nrm * (math.sin(a) * dep(t))))
    for i in range(seg):
        for j in range(ring):
            a0 = i * (ring + 1) + j
            faces.append((a0, a0 + 1, a0 + ring + 2, a0 + ring + 1))
    mesh_from("back", verts, faces, woodm)
    sv, sf = [], []
    for i in range(seg + 1):
        t = i / seg
        c = sb0.lerp(sb1, t) + nrm * 0.002
        sv += [tuple(c + Vector((0, -wid(t), 0))), tuple(c + Vector((0, wid(t), 0)))]
    for i in range(seg):
        sf.append((2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2))
    mesh_from("soundboard", sv, sf, spruce)
    for sgn in (-1, 1):   # filets dorés le long des bords de la table
        tube("edge", [tuple(sb0.lerp(sb1, t) + nrm * 0.006 + Vector((0, sgn * wid(t) * 0.97, 0))) for t in (0.0, 0.5, 1.0)], 0.006, gold, res=2)
    tube("rib", [tuple(sb0.lerp(sb1, t) + nrm * 0.012) for t in (0.01, 0.99)], 0.016, woodm, taper=lambda t: 1.4 - 0.7 * t)
    # console en S, plaques d'action dorées, chevilles et disques à fourchettes
    neck = bez_pts((col0, 0, colz1 + 0.24), (-0.05, 0, 2.0), (0.2, 0, 1.45), (0.56, 0, 1.66), 48)
    tube("neck", neck, 0.05, woodm, taper=lambda t: 1.25 - 0.45 * math.sin(t * math.pi), res=8)
    for sgn in (-1, 1):
        tube("plate", [(x, sgn * 0.045, z - 0.01) for x, _, z in neck[5:44]], 0.012, gold, res=2)
    nstr = 40
    gut = mat("gut", (0.93, 0.89, 0.80), rough=0.35)
    wound = mat("wound", (0.75, 0.55, 0.38), metal=1, rough=0.25)   # basses filées (cuivre argenté)
    for i in range(nstr):
        t = 0.05 + 0.9 * i / (nstr - 1)
        tn = neck[int(4 + t * 39)]
        z_top = tn[2] - 0.05
        cyl((tn[0], -0.065, tn[2] + 0.015), 0.006, 0.05, M["chrome"], rot=(90, 0, 0))          # cheville d'accord
        cyl((tn[0], -0.06, z_top - 0.035), 0.011, 0.008, M["brass"], rot=(90, 0, 0))          # disque à fourchettes
        u = max(0.02, min(0.98, (tn[0] - sb0.x) / (sb1.x - sb0.x)))
        sp = sb0.lerp(sb1, u) + nrm * 0.02
        bass = i < 8
        m = wound if bass else (M["red"] if i % 7 == 0 else (M["blue"] if i % 7 == 3 else gut))
        r = 0.0045 if bass else 0.0032 - 0.0012 * (i - 8) / (nstr - 9)
        tube("st", [(tn[0], 0, z_top), (sp.x, 0, sp.z)], r, m, res=1)
    parent_all(rot=(0, 0, 58))   # table d'harmonie et cordes face à la caméra


# ---- trompette en si♭, à l'échelle (1 unité = 22 cm) : 48 cm de long, pavillon Ø 123 mm, perce 11,65 mm


def m_trumpet():
    U = 1 / 0.22
    rb = 0.00583 * U * 1.25
    tube("lead", [(-1.05, 0, 0.5), (0.25, 0, 0.5)], rb, M["brass"], taper=lambda t: 0.85 + 0.15 * t)
    tube("loop", bez_pts((0.25, 0, 0.5), (0.55, 0, 0.5), (0.55, 0, 0.27), (0.25, 0, 0.27), 20)
         + bez_pts((0.25, 0, 0.27), (-0.2, 0, 0.27), (-0.4, 0, 0.27), (-0.6, 0, 0.27), 4)[1:]
         + bez_pts((-0.6, 0, 0.27), (-0.92, 0, 0.27), (-0.92, 0, 0.62), (-0.6, 0, 0.62), 20)[1:], rb, M["brass"])
    tube("bellpipe", [(-0.6, 0, 0.62), (0.55, 0, 0.62)], rb, M["brass"], taper=lambda t: 1 + 1.4 * t ** 3)
    R = 0.0615 * U
    lathe("bell", [(rb * 2.4, 0), (rb * 3.2, 0.2), (R * 0.45, 0.38), (R * 0.8, 0.47), (R, 0.5), (R * 0.97, 0.505)], M["brass"],
          c=(0.55, 0, 0.62), rot=(0, 90, 0))
    torus((1.05, 0, 0.62), R, 0.01, M["brass"], rot=(0, 90, 0))
    for i in range(3):   # pistons : chemises, chapeaux, boutons nacrés, coulisses
        x = -0.24 + i * 0.13
        cyl((x, 0, 0.44), 0.05, 0.44, M["brass"], bev=0.006)
        cyl((x, 0, 0.67), 0.055, 0.025, M["brass"], bev=0.004)
        cyl((x, 0, 0.21), 0.055, 0.025, M["brass"], bev=0.004)
        cyl((x, 0, 0.73), 0.016, 0.1, M["chrome"])
        cyl((x, 0, 0.79), 0.045, 0.02, M["pearl"], bev=0.004)
        tube("slide", bez_pts((x, 0.0, 0.33), (x, -0.25, 0.33), (x, -0.25, 0.25), (x, 0.0, 0.25), 10), rb * 0.9, M["brass"])
    tube("hook", bez_pts((-0.24, -0.06, 0.6), (-0.28, -0.12, 0.66), (-0.32, -0.1, 0.7), (-0.3, -0.05, 0.69), 8), 0.008, M["brass"])
    lathe("mp", [(rb * 0.9, 0), (0.035, 0.1), (0.06, 0.17), (0.055, 0.18), (0.0001, 0.18)], M["chrome"], c=(-1.05, 0, 0.5), rot=(0, -90, 0))
    for x in (-0.8, 0.2):
        tube("brace", [(x, 0, 0.5), (x, 0, 0.62)], 0.012, M["brass"])
    parent_all(rot=(0, 0, -15))

# ---- accordéon 41 touches / 120 basses, à l'échelle (≈ 46 × 20 × 44 cm), soufflet entrouvert


def m_accordion():
    U = 1 / 0.38
    H, D = 0.44 * U, 0.20 * U
    tw, bw = 0.10 * U, 0.09 * U
    nf, fw = 11, 0.022 * U
    x0 = -0.5 * (tw + bw + nf * fw)
    red = mat("celluloid", (0.62, 0.03, 0.05), rough=0.12, coat=1.0)
    box((x0 + tw / 2, 0, H / 2), (tw, D, H), red, bev=0.04)
    xb = x0 + tw
    for i in range(nf):
        x = xb + (i + 0.5) * fw
        box((x, 0, H / 2), (fw * 0.55, D * 0.98, H * 0.98), M["plastic"], bev=0.01)
        box((x + fw * 0.5, 0, H / 2), (fw * 0.25, D, H), M["white"], bev=0.004)
        for z in (0.03, H - 0.03):
            box((x + fw * 0.5, -D / 2, z), (fw * 0.3, 0.012, 0.05), M["chrome"], bev=0.004)
    box((xb + nf * fw + bw / 2, 0, H / 2), (bw, D * 0.95, H * 0.94), red, bev=0.04)
    box((x0 + tw / 2, -D / 2 - 0.005, H * 0.82), (tw * 0.8, 0.01, H * 0.25), M["chrome"], bev=0.01)
    for i in range(6):
        box((x0 + tw * 0.2 + i * tw * 0.12, -D / 2 - 0.012, H * 0.97), (tw * 0.08, 0.02, 0.03), M["white"], bev=0.005)
    kx = x0 - 0.06
    nk = 24
    kh = (H * 0.86) / nk
    box((kx + 0.02, 0, H / 2), (0.08, D * 0.86, H * 0.9), M["plastic"], bev=0.01)
    has_black = [True, True, False, True, True, True, False]
    for i in range(nk):
        z = H * 0.06 + (i + 0.5) * kh
        box((kx - 0.03, 0.02, z), (0.06, D * 0.62, kh * 0.92), M["ivory"], bev=0.006)
        if i < nk - 1 and has_black[i % 7]:
            box((kx - 0.065, 0.06, z + kh / 2), (0.04, D * 0.4, kh * 0.55), M["ebony"], bev=0.005)
    bxr = xb + nf * fw + bw + 0.01
    dot = mat("dot", (0.3, 0.3, 0.32), rough=0.4)
    for r in range(6):
        for c in range(12):
            z = H * 0.12 + c * H * 0.066 + r * 0.01
            sph((bxr, -D * 0.32 + r * D * 0.11, z), 0.02, dot if (r == 2 and c in (4, 8)) else M["pearl"], scale=(0.5, 1, 1))
    box((bxr - 0.02, D / 2 + 0.01, H / 2), (bw * 0.6, 0.015, H * 0.75), mat("leather", (0.12, 0.06, 0.03), rough=0.6), bev=0.01)
    parent_all(rot=(0, 0, 62))


def m_kalimba():
    """kalimba à caisse, 17 lames (échelle : 1 unité = 10 cm) : 18,5 × 13,5 × 4,5 cm, table en koa, lames d'acier
    à ressort (6 mm) disposées en V, gravures des notes, barre de pression vissée, sillet métallique, rosace"""
    koa = wood("koa", (0.42, 0.20, 0.07), (0.70, 0.42, 0.16), scale=18, coat=0.9, rough=0.25)
    side = wood("mahog", (0.22, 0.08, 0.03), (0.40, 0.16, 0.06), scale=18, coat=0.8, rough=0.3)
    W, Hh, T = 1.85, 1.35, 0.45
    box((0, 0, T / 2 - 0.02), (W, Hh, T - 0.04), side, bev=0.12, seg=6)
    box((0, 0, T - 0.03), (W - 0.04, Hh - 0.04, 0.06), koa, bev=0.1, seg=6)
    # rosace
    cyl((0, -0.38, T + 0.0005), 0.16, 0.002, M["dark"], seg=64)
    torus((0, -0.38, T), 0.175, 0.014, M["woodd"])
    torus((0, -0.38, T), 0.205, 0.006, M["ivory"])
    # sillet (barre de chevalet arrière), barre de pression vissée, chevalet avant (tige d'acier)
    yb = 0.38
    box((0, yb + 0.06, T + 0.05), (1.5, 0.12, 0.1), M["woodd"], bev=0.03)
    cyl((0, yb, T + 0.075), 0.025, 1.6, M["chrome"], rot=(0, 90, 0))
    box((0, yb + 0.16, T + 0.06), (1.5, 0.06, 0.06), M["brushed"], bev=0.012)
    for x in (-0.55, 0, 0.55):
        cyl((x, yb + 0.16, T + 0.095), 0.03, 0.02, M["chrome"])
        box((x, yb + 0.16, T + 0.106), (0.04, 0.006, 0.004), M["dark"], bev=0)
    # 17 lames : la plus longue au centre, alternance gauche/droite en raccourcissant (gamme diatonique)
    n = 17
    order = [0]
    for k in range(1, 9):
        order += [k, -k]
    lens = {}
    for rank, off in enumerate(order):
        lens[off] = 0.92 - rank * 0.032
    tine = mat("tine", (0.85, 0.86, 0.88), metal=1, rough=0.18)
    for off in range(-8, 9):
        x = off * 0.085
        L = lens[off]
        y1 = yb + 0.2
        y0 = y1 - L
        # légère inclinaison : la lame monte du sillet vers la pointe
        tb = box((x, (y0 + y1) / 2, T + 0.11), (0.06, L, 0.012), tine, bev=0.006)
        tb.rotation_euler = (math.radians(-3.5), 0, 0)
        sph((x, y0 + 0.01, T + 0.11 - L * 0.03), 0.03, tine, scale=(1, 0.8, 0.2))
        if off in (0, -3, 3, -6, 6):
            cyl((x, y0 + 0.08, T + 0.125 - L * 0.03), 0.012, 0.002, M["dark"])
    parent_all(rot=(0, 0, 0))


def m_mic():
    """micro de studio à grande membrane (échelle : 1 unité = 10 cm) : corps nickelé Ø 5,5 cm, panier à double grille
    ajourée, capsule dorée, suspension antichoc (élastiques croisés), pied à embase ronde"""
    nickel = mat("nickel", (0.78, 0.76, 0.70), metal=1, rough=0.28)
    blk = mat("rubber", (0.02, 0.02, 0.022), rough=0.6)
    # pied
    lathe("base", [(0.0001, 0.0), (0.7, 0.0), (0.72, 0.03), (0.66, 0.1), (0.12, 0.14), (0.06, 0.16), (0.0001, 0.16)], M["plastic"])
    cyl((0, 0, 0.9), 0.045, 1.5, M["chrome"])
    cyl((0, 0, 1.25), 0.065, 0.12, M["plastic"], bev=0.01)
    cyl((0, 0, 1.68), 0.05, 0.08, M["chrome"])
    # corps (lathe) : culot XLR, fût, bague, panier
    z0 = 1.95
    lathe("body", [(0.0001, 0.0), (0.2, 0.0), (0.26, 0.04), (0.275, 0.12), (0.275, 1.0), (0.29, 1.02), (0.29, 1.08), (0.0001, 1.08)],
          nickel, c=(0, 0, z0))
    torus((0, 0, z0 + 0.06), 0.27, 0.012, M["chrome"])
    # panier : deux couches de grille réellement ajourée (modificateur Wireframe)
    prof = [(0.28, 0.0), (0.3, 0.1), (0.305, 0.3), (0.29, 0.48), (0.24, 0.62), (0.14, 0.72), (0.0001, 0.75)]
    for k, (sc, dens) in enumerate(((1.0, 40), (0.94, 28))):
        o = lathe("grille%d" % k, [(r * sc, z * sc) for r, z in prof], nickel if k == 0 else M["dark"], c=(0, 0, z0 + 1.08 + 0.01 * k), seg=dens)
        # subdivision verticale de la grille
        me = o.data
        import bmesh
        bm = bmesh.new()
        bm.from_mesh(me)
        bmesh.ops.subdivide_edges(bm, edges=bm.edges[:], cuts=2 if k == 0 else 1, use_grid_fill=True)
        bm.to_mesh(me)
        bm.free()
        wf = o.modifiers.new("w", "WIREFRAME")
        wf.thickness = 0.007 if k == 0 else 0.005
        wf.use_even_offset = True
    torus((0, 0, z0 + 1.08), 0.285, 0.018, nickel)
    torus((0, 0, z0 + 1.08 + 0.3), 0.305, 0.012, nickel)   # cerclage central du panier
    # capsule : membrane dorée vue à travers la grille
    cyl((0, 0, z0 + 1.42), 0.2, 0.025, mat("capsule", (0.95, 0.7, 0.25), metal=1, rough=0.12), rot=(90, 0, 0))
    torus((0, 0, z0 + 1.42), 0.205, 0.015, M["dark"], rot=(90, 0, 0))
    cyl((0, 0, z0 + 1.2), 0.025, 0.22, M["dark"])
    # suspension antichoc : bagues internes, cadre externe, élastiques croisés, rotule vers le pied
    zi = (z0 + 0.25, z0 + 0.85)
    for z in zi:
        torus((0, 0, z), 0.3, 0.018, blk)
        torus((0, 0, z), 0.48, 0.022, M["plastic"])
    for k in range(4):
        a = math.pi / 2 * k + math.pi / 4
        x0, y0 = 0.47 * math.cos(a), 0.47 * math.sin(a)
        tube("post", [(x0, y0, zi[0]), (x0, y0, zi[1])], 0.016, M["plastic"])
        for z in zi:
            for d in (-0.5, 0.5):
                b = a + d
                tube("cord", [(0.47 * math.cos(b), 0.47 * math.sin(b), z), (0.3 * math.cos(a), 0.3 * math.sin(a), z + 0.05 * d)], 0.009, blk, res=2)
    tube("yoke", bez_pts((0, -0.48, zi[0]), (0, -0.48, z0 - 0.2), (0, 0, z0 - 0.15), (0, 0, 1.72), 16), 0.03, M["plastic"])
    parent_all(rot=(0, 0, 20))


# ---- violon et violoncelle d'après un plan de luthier (cotes en millimètres)
#   violon 4/4 : caisse 356, bouts 168 / 112 / 208, éclisses 30, voûtes 15,5, diapason 195, manche 130, volute 108
#   violoncelle 4/4 : caisse 750, bouts 342 / 238 / 432, éclisses 120, voûtes 25, diapason 400, manche 280
VIOLIN_HALF = [  # demi-contour (x = demi-largeur, y depuis le talon) ; coins aux indices 9 (bas) et 16 (haut)
    (0, 0), (40, 2), (70, 12), (90, 30), (102, 55), (104, 80), (101, 104), (93, 122), (85, 133), (84, 141),
    (68, 148), (59, 163), (56, 188), (58, 210), (64, 221), (72, 226), (77, 232),
    (78, 242), (83, 258), (84, 274), (81, 292), (73, 313), (58, 332), (36, 347), (0, 356)]
CELLO_SCALE = (342 / 168 + 238 / 112 + 432 / 208) / 3, 750 / 356


def vc_outline(cello):
    h = VIOLIN_HALF
    if cello:
        sx, sy = CELLO_SCALE
        h = [(x * sx, y * sy) for x, y in h]
    full = [(x, y) for x, y in h] + [(-x, y) for x, y in h[::-1][1:-1]]
    n = len(h)
    keep = (9, 16, 2 * n - 2 - 9, 2 * n - 2 - 16)
    return ccw(chaikin(full, 3, keep=keep))


def arch_plate(name, ol, L, z0, edge, A, m, up=True, rings=18):
    """plaque voûtée : chaque point du contour est relié à l'axe (0, y) ; hauteur = voûte transversale (avec gorge
    près du bord) × voûte longitudinale ; up=False pour le fond (voûte vers le bas)"""
    def f(t):   # profil transversal : bombé au centre, gorge (creux) vers 88 %, remonte au bord
        dome = math.cos(min(1.0, t) * math.pi / 2) ** 1.4
        channel = -0.05 * math.exp(-((t - 0.88) / 0.05) ** 2)
        return max(-0.04, dome + channel)

    def g(y):
        u = min(1.0, max(0.0, y / L))
        return math.sin(math.pi * u) ** 0.45
    sgn = 1 if up else -1
    verts, faces = [], []
    n = len(ol)
    for x, y in ol:
        for k in range(rings + 1):
            t = k / rings
            px, py = x * t, y
            h = A * f(t) * g(py)
            verts.append((px, py, z0 + sgn * (edge + h)))
    for i in range(n):
        j = (i + 1) % n
        for k in range(rings):
            a, b = i * (rings + 1) + k, j * (rings + 1) + k
            faces.append((a, b, b + 1, a + 1) if up else (a, a + 1, b + 1, b))
    o = mesh_from(name, verts, faces, m)
    return o


def surf_z(x, y, ol_half_w, L, z0, edge, A):
    """hauteur de la table au point (x, y) (approximation avec la demi-largeur locale)"""
    w = max(1e-3, ol_half_w(y))
    t = min(1.0, abs(x) / w)
    dome = math.cos(t * math.pi / 2) ** 1.4
    return z0 + edge + A * dome * math.sin(math.pi * min(1, max(0, y / L))) ** 0.45


def m_violin(cello=False):
    S = 0.005   # mm → unités de la scène
    if cello:
        L, rib, A, stop, neck_l, fb_l, br_h, br_w = 750, 120, 25, 400, 280, 580, 90, 92
        var = wood("varnishc", (0.12, 0.03, 0.008), (0.32, 0.09, 0.02), scale=30, coat=1.0, rough=0.22)
    else:
        L, rib, A, stop, neck_l, fb_l, br_h, br_w = 356, 30, 15.5, 195, 130, 270, 33, 41
        var = wood("varnish", (0.16, 0.045, 0.01), (0.40, 0.13, 0.03), scale=30, coat=1.0, rough=0.22)
    ol = vc_outline(cello)
    half = VIOLIN_HALF if not cello else [(x * CELLO_SCALE[0], y * CELLO_SCALE[1]) for x, y in VIOLIN_HALF]
    hw = lambda y: interp([(yy, xx) for xx, yy in half], y)
    edge = 3.5 if not cello else 4.5
    # éclisses (retrait de 2,5 mm : débord des tables), fond et table voûtés, filet
    wall("ribs", [(x * S, y * S) for x, y in offset(ol, 2.5 if not cello else 3.5)], 0, rib * S, 1.2 * S, var)
    back = arch_plate("back", [(x * S, y * S) for x, y in ol], L * S, 0.0, edge * S, A * 0.95 * S, var, up=False)
    top = arch_plate("top", [(x * S, y * S) for x, y in ol], L * S, rib * S, edge * S, A * S,
                     wood("spruce_v", (0.16, 0.045, 0.01), (0.40, 0.13, 0.03), scale=60, coat=1.0, rough=0.2))
    for o in (back, top):
        o.modifiers.new("ws", "WEIGHTED_NORMAL")
    for z0, sg in ((rib * S, 1), (0.0, -1)):   # tranches des tables (débord arrondi)
        slab("edge", [(x * S, y * S) for x, y in ol], z0 - (0 if sg > 0 else edge * S), z0 + (edge * S if sg > 0 else 0), var, bev=1.4 * S)
    pur = [(x * S, y * S, rib * S + edge * S + 0.4 * S) for x, y in offset(ol, 4.0 if not cello else 6.0)]
    tube("purfling", pur + [pur[0]], 0.8 * S, M["ebony"], res=1)
    # ouïes en S : œil haut, œil bas, crans au niveau du chevalet
    ybr = L - stop
    zs = lambda x, y: surf_z(x, y, hw, L, rib, edge, A) + 0.3
    k = 1 if not cello else CELLO_SCALE[0]
    for sg in (-1, 1):
        p = bez_pts((sg * 40 * k, ybr + 40 * (L / 356), 0), (sg * 35 * k, ybr + 15 * (L / 356), 0),
                    (sg * 58 * k, ybr - 5 * (L / 356), 0), (sg * 52 * k, ybr - 32 * (L / 356), 0), 20)
        tube("fhole", [(x * S, y * S, zs(x, y) * S) for x, y, _ in p], 1.6 * S * k, M["dark"],
             taper=lambda t: 0.5 + 0.8 * math.sin(t * math.pi), res=2)
        for (x, y, _), r in ((p[0], 3.2), (p[-1], 4.2)):
            cyl((x * S, y * S, zs(x, y) * S), r * S * k, 0.6 * S, M["dark"])
        for d in (-4, 4):   # crans
            box(((p[10][0] + d * k) * S, p[10][1] * S, zs(p[10][0], p[10][1]) * S), (2.5 * S * k, 0.6 * S, 0.5 * S), M["dark"], bev=0)
    # chevalet (érable) : pieds sur la table, sommet arrondi, cœur ajouré
    zt = surf_z(0, ybr, hw, L, rib, edge, A)
    bo = [(-br_w / 2, 0), (-br_w * 0.3, 0), (-br_w * 0.26, br_h * 0.12), (br_w * 0.26, br_h * 0.12), (br_w * 0.3, 0), (br_w / 2, 0),
          (br_w * 0.42, br_h * 0.45), (br_w * 0.46, br_h * 0.7)] + \
         [(br_w * 0.43 * math.cos(a), br_h * 0.82 + br_h * 0.18 * math.sin(a)) for a in [i * math.pi / 10 for i in range(1, 10)]] + \
         [(-br_w * 0.46, br_h * 0.7), (-br_w * 0.42, br_h * 0.45)]
    bridge = slab("bridge", [(x * S, z * S) for x, z in ccw(bo)], -1.2 * S, 1.2 * S, mat("maple", (0.86, 0.70, 0.46), rough=0.5), bev=0.4 * S)
    bridge.rotation_euler = (math.radians(90), 0, 0)
    bridge.location = (0, ybr * S, (zt - 4 * A / 15.5 * 0.2) * S)
    cyl((0, (ybr - 1.3) * S, (zt + br_h * 0.55) * S), br_w * 0.06 * S, 0.5 * S, M["dark"], rot=(90, 0, 0))
    # cordier (ébène) avec tendeur, sillet de talon, bouton
    tp_l, tp_w = (110, 40) if not cello else (220, 70)
    ztp = rib + edge + A * 0.75 + (6 if not cello else 14)
    slab("tail", [(x * S, y * S) for x, y in ccw([(tp_w * 0.25, 8), (tp_w / 2, tp_l), (-tp_w / 2, tp_l), (-tp_w * 0.25, 8)])],
         ztp * S, (ztp + (4 if not cello else 8)) * S, M["ebony"], bev=1.2 * S)
    tube("gut", [(0, 8 * S, ztp * S), (0, -2 * S, (rib * 0.5) * S)], 1.2 * S, M["dark"])
    box((0, 1 * S, (rib + edge) * S), (tp_w * 0.6 * S, 4 * S, 6 * S), M["ebony"], bev=1 * S)
    if not cello:   # mentonnière à gauche du cordier
        cr = [(30 * math.cos(a) - 48, 30 + 22 * math.sin(a)) for a in [i * 2 * math.pi / 32 for i in range(32)]]
        slab("chin", [(x * S, y * S) for x, y in ccw(cr)], (rib + edge + 7) * S, (rib + edge + 16) * S, M["ebony"], bev=3.5 * S)
    else:   # pique
        cyl((0, -120 * S, rib / 2 * S), 5 * S, 260 * S, M["chrome"], rot=(90, 0, 0))
        lathe("endbtn", [(0.0001, 0), (14 * S, 0), (12 * S, 20 * S), (0.0001, 20 * S)], M["ebony"], c=(0, 0, rib / 2 * S), rot=(90, 0, 0))
    # manche, talon, touche (déborde sur la table), sillet, chevillier, chevilles, volute
    z_fb = rib + edge + A + (8 if not cello else 18)
    nut_y = L + neck_l
    fb0 = nut_y - fb_l
    fw0, fw1 = (24, 42) if not cello else (32, 72)
    slab("neck", [(x * S, y * S) for x, y in ccw([(fw1 / 2 - 2, L - 5), (fw0 / 2 - 1, nut_y), (-fw0 / 2 + 1, nut_y), (-fw1 / 2 + 2, L - 5)])],
         (rib + edge) * S, (z_fb - 1) * S, var, bev=6 * S)
    slab("fb", [(x * S, y * S) for x, y in ccw([(fw1 / 2, fb0), (fw0 / 2, nut_y), (-fw0 / 2, nut_y), (-fw1 / 2, fb0)])],
         z_fb * S, (z_fb + (5 if not cello else 9)) * S, M["ebony"], bev=1.5 * S)
    box((0, nut_y * S, (z_fb + 6) * S), (fw0 * S, 5 * S, 3 * S), M["ebony"], bev=1 * S)
    pb_l = 70 if not cello else 150
    pw = fw0 * 0.95
    box((0, (nut_y + pb_l / 2) * S, (z_fb - 6) * S), (pw * S, pb_l * S, (pw * 1.1) * S), var, bev=4 * S)
    box((0, (nut_y + pb_l / 2) * S, (z_fb - 4) * S), (pw * 0.5 * S, pb_l * 0.85 * S, (pw * 1.2) * S), M["dark"], bev=1 * S)
    for i in range(4):
        sg = -1 if i % 2 else 1
        y = nut_y + pb_l * (0.18 + 0.2 * i)
        cyl((sg * pw * 0.9 * S, y * S, (z_fb - 6) * S), (3 if not cello else 6) * S, pw * 1.2 * S, M["ebony"], rot=(0, 90, 0))
        sph((sg * pw * 1.6 * S, y * S, (z_fb - 6) * S), (9 if not cello else 18) * S, M["ebony"], scale=(0.35, 1, 1.25))
    sr = (19 if not cello else 40)
    yc, zc = nut_y + pb_l + sr * 0.9, z_fb - 6
    spiral = [(0, (yc + sr * math.sin(a) * (1 - a / 16)) * S, (zc + sr * math.cos(a) * (1 - a / 16)) * S) for a in [i * 0.15 for i in range(90)]]
    tube("scroll", spiral, pw * 0.5 * S, var, taper=lambda t: 1.0 - 0.6 * t, res=6)
    # cordes : du cordier au chevillier en passant sur le chevalet et le sillet
    for i in range(4):
        u = (i - 1.5) / 1.5
        gauge = [0.8, 0.65, 0.55, 0.4][i] * (1 if not cello else 2.0)
        tube("str", [(u * tp_w * 0.3 * S, tp_l * S, (ztp + 4) * S), (u * br_w * 0.3 * S, ybr * S, (zt + br_h * 0.98 - abs(u) * 2) * S),
                     (u * fw0 * 0.35 * S, nut_y * S, (z_fb + 8) * S), (u * pw * 0.2 * S, (nut_y + 20 + i * 12) * S, (z_fb - 4) * S)],
             gauge * S, M["string"], res=1)
    if cello:
        parent_all(rot=(90, -10, 10))
    else:
        parent_all(rot=(90, -30, 12))


def m_epiano():
    """piano électrique de scène 73 touches (≈ 105 × 56 × 23 cm ; 1 unité = 50 cm) : caisse en vinyle noir grainé,
    coins chromés, capot noir incliné, réglette d'aluminium brossé avec feutre rouge, 2 boutons (volume, basses),
    4 pieds chromés vissés et pédale de sustain"""
    U = 1 / 0.5
    W, D, H = 1.05 * U, 0.56 * U, 0.23 * U
    leg_h = 0.62 * U
    z0 = leg_h
    tolex = mat("tolex", (0.018, 0.018, 0.02), rough=0.65)
    tn = tolex.node_tree
    bump = tn.nodes.new("ShaderNodeBump")
    noise = tn.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 400
    noise.inputs["Detail"].default_value = 2
    bump.inputs["Strength"].default_value = 0.25
    tn.links.new(noise.outputs["Fac"], bump.inputs["Height"])
    tn.links.new(bump.outputs["Normal"], tn.nodes["Principled BSDF"].inputs["Normal"])
    felt = mat("felt_red", (0.55, 0.02, 0.03), rough=0.95)
    # caisse basse (bac du clavier) et capot (couvercle de la harpe) incliné vers l'arrière
    box((0, 0, z0 + 0.11 * U / 2 + 0.0), (W, D, 0.11 * U), tolex, bev=0.03)
    lid_y0 = -D / 2 + 0.2 * U
    lid = [(-W / 2, lid_y0), (W / 2, lid_y0), (W / 2, D / 2), (-W / 2, D / 2)]
    o = slab("lid", ccw(lid), 0, 0.12 * U, tolex, bev=0.035)
    o.location = (0, 0, z0 + 0.11 * U)
    for sx in (-1, 1):   # coins chromés
        for sy in (-1, 1):
            sph((sx * (W / 2 - 0.02), sy * (D / 2 - 0.02), z0 + 0.22 * U), 0.05, M["chrome"], scale=(1, 1, 0.6))
            sph((sx * (W / 2 - 0.02), sy * (D / 2 - 0.02), z0 + 0.02), 0.05, M["chrome"], scale=(1, 1, 0.6))
    # réglette (aluminium brossé) avec feutre rouge et boutons à gauche
    rail_y = lid_y0 - 0.025 * U
    box((0, rail_y, z0 + 0.15 * U), (W - 0.04, 0.05 * U, 0.06 * U), M["brushed"], bev=0.008)
    box((0, rail_y - 0.03 * U, z0 + 0.125 * U), (W - 0.1, 0.012 * U, 0.03 * U), felt, bev=0.002)
    for i in range(2):
        x = -W / 2 + 0.06 * U + i * 0.06 * U
        lathe("knob", [(0.0001, 0.035 * U), (0.018 * U, 0.035 * U), (0.02 * U, 0.0), (0.0001, 0.0)], M["plastic"],
              c=(x, rail_y, z0 + 0.18 * U))
    # clavier 73 touches (mi grave → mi aigu : 43 blanches), joues en vinyle
    kw = W - 0.09 * U
    keyboard(-kw / 2, -D / 2 + 0.01, z0 + 0.12 * U, kw, 43, depth=0.15 * U, start=2)
    for sx in (-1, 1):
        box((sx * (W / 2 - 0.022 * U), -D / 2 + 0.1 * U, z0 + 0.14 * U), (0.04 * U, 0.2 * U, 0.06 * U), tolex, bev=0.02)
    # pieds chromés vissés (coniques), pédale de sustain et tige
    for sx in (-1, 1):
        for sy in (-1, 1):
            lathe("leg", [(0.0001, 0.0), (0.011 * U, 0.0), (0.012 * U, 0.02 * U), (0.016 * U, leg_h), (0.0001, leg_h)], M["chrome"],
                  c=(sx * (W / 2 - 0.08 * U), sy * (D / 2 - 0.08 * U), 0))
            cyl((sx * (W / 2 - 0.08 * U), sy * (D / 2 - 0.08 * U), 0.008), 0.022 * U, 0.016, M["plastic"])
    box((0.05 * U, -D / 2 + 0.05 * U, 0.03 * U), (0.12 * U, 0.26 * U, 0.04 * U), M["plastic"], bev=0.02)
    box((0.05 * U, -D / 2 + 0.0 * U, 0.06 * U), (0.08 * U, 0.14 * U, 0.012 * U), M["chrome"], bev=0.01).rotation_euler = (math.radians(-12), 0, 0)
    tube("rod", [(0.05 * U, -D / 2 + 0.15 * U, 0.05 * U), (0.05 * U, -0.02 * U, z0)], 0.006 * U, M["chrome"])


BUILDERS = {
    "grand": m_grand, "upright": m_upright, "epiano": m_epiano, "organ": m_organ, "synth": m_synth,
    "drummachine": lambda: m_drummachine(False), "sampler": lambda: m_drummachine(True),
    "snare": m_snare, "bongos": m_bongos, "mallets": m_mallets, "kalimba": m_kalimba, "steelpan": m_steelpan,
    "acoustic": lambda: m_guitar(0), "electric": lambda: m_guitar(1), "bass": lambda: m_guitar(2),
    "violin": lambda: m_violin(False), "cello": lambda: m_violin(True), "harp": m_harp, "sax": m_sax, "flute": m_flute,
    "trumpet": m_trumpet, "accordion": m_accordion, "mic": m_mic,
}
# cadrage « icône » : (azimut, élévation, parties ciblées, zoom, décalage x, décalage y) — l'instrument remplit le carré
HERO = {
    "grand": (30, 30, None, 0.84, 0.0, 0.0),
    "upright": (0, 14, None, 0.86, 0.0, 0.08),
    "epiano": (22, 30, ["lid", "knob"], 1.0, 0.0, -0.12),
    "organ": (0, 18, None, 0.80, 0.0, 0.08),
    "synth": (0, 52, None, 0.60, -0.08, 0.03),
    "drummachine": (0, 70, None, 0.94, 0.0, 0.0),
    "sampler": (0, 70, None, 0.94, 0.0, 0.0),
    "snare": (0, 44, None, 0.92, 0.0, 0.04),
    "bongos": (0, 32, None, 0.86, 0.0, 0.05),
    "mallets": (0, 50, None, 0.78, 0.0, 0.04),
    "kalimba": (0, 64, None, 0.90, 0.0, 0.0),
    "steelpan": (0, 50, None, 0.94, 0.0, 0.04),
    "acoustic": (0, 6, ["top"], 0.78, 0.04, 0.12),
    "electric": (0, 6, ["body"], 0.86, 0.04, 0.1),
    "bass": (0, 6, ["body"], 0.86, 0.04, 0.1),
    "violin": (0, 6, ["top", "edge"], 0.92, 0.0, 0.08),
    "cello": (0, 6, ["top", "edge"], 0.95, 0.0, 0.06),
    "harp": (20, 12, None, 0.82, 0.04, 0.04),
    "sax": (22, 10, ["bell", "body"], 0.86, 0.04, -0.02),
    "flute": (0, 16, None, 0.52, 0.06, 0.0),
    "trumpet": (15, 22, None, 0.72, 0.08, 0.02),
    "accordion": (20, 16, None, 0.95, 0.0, 0.02),
    "mic": (20, 12, ["grille", "body"], 0.78, 0.0, 0.18),
}


# détourages (PNG sans fond, instrument entier) : angle de vue trois-quarts (azimut, élévation)
CUTOUT = {"grand": (35, 28), "upright": (25, 14), "epiano": (25, 26), "organ": (25, 18), "synth": (20, 34), "drummachine": (15, 48),
          "sampler": (15, 48), "snare": (20, 28), "bongos": (20, 24), "mallets": (20, 40), "kalimba": (12, 45), "steelpan": (15, 40),
          "acoustic": (0, 8), "electric": (0, 8), "bass": (0, 8), "violin": (0, 8), "cello": (0, 8), "harp": (20, 12), "sax": (25, 12),
          "flute": (20, 30), "trumpet": (20, 22), "accordion": (25, 18), "mic": (20, 14)}


def render(name, out, size, samples, cutout=False):
    sc = reset()
    sc.render.resolution_x = sc.render.resolution_y = size
    sc.cycles.samples = samples
    mats()
    BUILDERS[name]()
    if not bpy.data.objects.get("root"):
        parent_all()
    ground_to_floor()
    studio()
    if cutout:   # PNG sans fond : ni sol ni ombre, transparence réelle, instrument entier avec une petite marge
        sc.render.film_transparent = True
        az, el = CUTOUT.get(name, (20, 24))
        fit_camera(az, el, lens=70, margin=1.06, persp=True)
    else:
        shadow_floor(0)
        az, el, focus, zoom, dx, dy = HERO.get(name, (20, 26, None, 0.8, 0.0, 0.0))
        fit_camera(az, el, lens=70, margin=1.0, focus=focus, zoom=zoom, dx=dx, dy=dy)
    sc.render.filepath = os.path.join(out, name + ".png")
    bpy.ops.render.render(write_still=True)


def main():
    argv = sys.argv
    argv = argv[argv.index("--") + 1:] if "--" in argv else argv[1:]
    cutout = "--cutout" in argv
    argv = [a for a in argv if a != "--cutout"]
    out = argv[0] if argv else "out"
    size = int(argv[1]) if len(argv) > 1 else 256
    samples = int(argv[2]) if len(argv) > 2 else 64
    names = argv[3:] or ORDER
    os.makedirs(out, exist_ok=True)
    for n in names:
        render(n, out, size, samples, cutout)
        print("rendu :", n, flush=True)


if __name__ == "__main__":
    main()
