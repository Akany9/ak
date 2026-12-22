# Icône de l'application et image de l'écran de chargement (Blender / Cycles) : un piano à queue vu de face dont la
# caisse laquée noire a exactement la forme de l'icône (carré aux bords arrondis, superellipse). En bas, le clavier
# (grandes touches ivoire et ébène, feutre rouge) ; au milieu, le porte-nom à filet doré et le pupitre ; en haut, le
# couvercle à moitié ouvert, en diagonale, qui laisse voir l'intérieur doré (épicéa, barrages, cordes, béquille).
# Matériaux PBR : textures CC0 (couleur, rugosité, normales) + grain fin procédural. Modèle 100 % procédural, sans marque.
# Usage : python app_icon.py <dossier_sortie> [taille] [échantillons]
#   → <dossier>/app_icon.png (fond transparent, ombre portée douce)
# Puis : python make_ico.py <dossier>/app_icon.png ../../res/app.ico et pack_logo.py pour assets/logo.bin
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy  # noqa: E402
from inst_icons import M, _mean, _tex, box, ccw, cyl, light, mats, mesh_from, offset, reset, slab, tube, wall  # noqa: E402

TILT = 12.0                        # caméra légèrement penchée : on voit le chant des touches


# ------------------------------------------------------------------ matériaux PBR (textures CC0 : couleur, rugosité, normales)
def pbr(name, tid, color, metal=0.0, rough=0.4, nstr=0.6, scale=4.0, coat=0.0, bump=0.0, bump_scale=300.0):
    """matériau PBR : texture photographique recolorée vers « color », carte de rugosité et carte de normales ;
    bump > 0 ajoute un grain fin procédural (fonte coulée au sable, peau d'orange du vernis)"""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    b.inputs["Metallic"].default_value = metal
    b.inputs["Roughness"].default_value = rough
    tc = nt.nodes.new("ShaderNodeTexCoord")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (scale, scale, scale)
    nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])

    def img_node(img):
        n = nt.nodes.new("ShaderNodeTexImage")
        n.image = img
        n.projection = "BOX"
        n.projection_blend = 0.3
        nt.links.new(mp.outputs["Vector"], n.inputs["Vector"])
        return n
    diff = _tex(tid, "diff") if tid else None
    if diff is not None:
        dn = img_node(diff)
        mean = _mean(diff)
        tint = nt.nodes.new("ShaderNodeMix")
        tint.data_type = "RGBA"
        tint.blend_type = "MULTIPLY"
        tint.inputs["Factor"].default_value = 1.0
        tint.inputs["B"].default_value = (*[min(6.0, c / max(1e-3, mm)) for c, mm in zip(color, mean)], 1)
        nt.links.new(dn.outputs["Color"], tint.inputs["A"])
        nt.links.new(tint.outputs["Result"], b.inputs["Base Color"])
    else:
        b.inputs["Base Color"].default_value = (*color, 1)
    rimg = _tex(tid, "rough", True) if tid else None
    if rimg is not None:
        mr = nt.nodes.new("ShaderNodeMapRange")
        mr.inputs["To Min"].default_value = rough * 0.6
        mr.inputs["To Max"].default_value = min(1.0, rough * 1.5)
        nt.links.new(img_node(rimg).outputs["Color"], mr.inputs["Value"])
        nt.links.new(mr.outputs["Result"], b.inputs["Roughness"])
    normal = None
    nimg = _tex(tid, "nor", True) if tid else None
    if nimg is not None:
        nm = nt.nodes.new("ShaderNodeNormalMap")
        nm.inputs["Strength"].default_value = nstr
        nt.links.new(img_node(nimg).outputs["Color"], nm.inputs["Color"])
        normal = nm.outputs["Normal"]
    if bump > 0:
        nz = nt.nodes.new("ShaderNodeTexNoise")
        nz.inputs["Scale"].default_value = bump_scale
        nz.inputs["Detail"].default_value = 4
        nt.links.new(tc.outputs["Object"], nz.inputs["Vector"])
        bp = nt.nodes.new("ShaderNodeBump")
        bp.inputs["Strength"].default_value = bump
        bp.inputs["Distance"].default_value = 0.002
        nt.links.new(nz.outputs["Fac"], bp.inputs["Height"])
        if normal is not None:
            nt.links.new(normal, bp.inputs["Normal"])
        normal = bp.outputs["Normal"]
    if coat:
        b.inputs["Coat Weight"].default_value = coat
        b.inputs["Coat Roughness"].default_value = 0.03
    if normal is not None:
        nt.links.new(normal, b.inputs["Normal"])
        if coat:
            nt.links.new(normal, b.inputs["Coat Normal"])   # la peau d'orange est aussi dans le vernis
    return m

EL = 70.0                          # élévation de la caméra (degrés)
YS = 1 / math.sin(math.radians(EL))  # étirement en profondeur : vue inclinée, l'icône reste carrée


def squircle(n=5.0, cnt=240, r=1.0):
    pts = []
    for i in range(cnt):
        a = 2 * math.pi * i / cnt
        c, s = math.cos(a), math.sin(a)
        pts.append((r * math.copysign(abs(c) ** (2 / n), c), r * math.copysign(abs(s) ** (2 / n), s)))
    return ccw(pts)


def clip(poly, a, b, c):
    """garde la partie a·x + b·y + c ≥ 0 (Sutherland–Hodgman)"""
    out = []
    for i in range(len(poly)):
        p, q = poly[i], poly[(i + 1) % len(poly)]
        fp, fq = a * p[0] + b * p[1] + c, a * q[0] + b * q[1] + c
        if fp >= 0:
            out.append(p)
        if (fp >= 0) != (fq >= 0):
            t = fp / (fp - fq)
            out.append((p[0] + t * (q[0] - p[0]), p[1] + t * (q[1] - p[1])))
    return out


def prism(name, poly, zfun, thick, m, bev=0.01):
    """plaque dont la face supérieure suit z = zfun(x, y) (couvercle incliné), épaisseur constante"""
    n = len(poly)
    verts = [(x, y, zfun(x, y) - thick) for x, y in poly] + [(x, y, zfun(x, y)) for x, y in poly]
    faces = [tuple(range(n - 1, -1, -1)), tuple(range(n, 2 * n))]
    for i in range(n):
        j = (i + 1) % n
        faces.append((i, j, n + j, n + i))
    o = mesh_from(name, verts, faces, m)
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(o.data)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)   # normales vers l'extérieur (sinon la laque paraît mate)
    bm.to_mesh(o.data)
    bm.free()
    for p in o.data.polygons:
        p.use_smooth = len(p.vertices) == 4
    if bev:
        md = o.modifiers.new("b", "BEVEL")
        md.width = bev
        md.segments = 4
        md.limit_method = "ANGLE"
        o.modifiers.new("w", "WEIGHTED_NORMAL")
    return o


def build():
    ol = squircle()
    inner = offset(ol, 0.08)
    # caisse : dos plein et éclisse épaisse qui forme le cadre de l'icône
    slab("back", ol, -0.25, 0.0, M["lacq"], bev=0.02)
    wall("rim", ol, -0.25, 0.12, 0.08, M["lacq"])
    # ---- clavier (bas)
    ky0, ky1 = -0.88, -0.06
    kw = 0.82
    nwhite = 8
    w = 2 * kw / nwhite
    slab("keywell", clip(inner, 0, -1, ky1 + 0.02), 0.0, 0.02, M["felt"], bev=0)
    for i in range(nwhite):
        box((-kw + (i + 0.5) * w, (ky0 + ky1) / 2, 0.065), (w * 0.94, ky1 - ky0, 0.09), M["ivory"], bev=0.012)
    for k in (1, 2, 4, 5, 6):   # do ré mi fa sol la si do : dièses après do, ré, fa, sol, la
        box((-kw + k * w, ky1 - 0.25, 0.13), (w * 0.56, 0.50, 0.11), M["ebony"], bev=0.014)
    box((0, ky1 + 0.012, 0.08), (2 * kw, 0.03, 0.03), M["redfelt"], bev=0.004)   # feutre rouge sous le porte-nom
    for side in (-1, 1):   # joues du clavier
        cheek = clip(clip(inner, side * 1.0, 0, -kw), 0, -1, ky1 + 0.10)
        if len(cheek) > 2:
            slab("cheek", cheek, 0.0, 0.19, M["lacq"], bev=0.02)
    # ---- porte-nom (filet doré, sans inscription) et pupitre
    box((0, 0.02, 0.17), (2 * kw + 0.10, 0.16, 0.12), M["lacq"], bev=0.02)
    box((0, -0.045, 0.232), (0.9, 0.006, 0.004), M["gold"], bev=0)
    box((0, 0.17, 0.30), (1.0, 0.10, 0.05), M["lacq"], bev=0.018)
    for x in (-0.36, 0.36):
        box((x, 0.14, 0.26), (0.04, 0.05, 0.06), M["lacq"], bev=0.01)
    # ---- intérieur doré (haut) : table d'harmonie, barrages, cadre, cordes
    top = clip(inner, 0, 1, -0.10)
    slab("board", top, 0.0, 0.03, M["woodl"], bev=0)
    ang = math.radians(22)   # barrages (bois plus sombre), en biais, découpés dans la table d'harmonie
    ux, uy = math.cos(ang), math.sin(ang)
    for i in range(8):
        c0 = -1.0 + i * 0.28
        strip = clip(clip(top, ux, -uy, -(c0 - 0.018)), -ux, uy, c0 + 0.018)
        if len(strip) > 2:
            slab("brace%d" % i, strip, 0.03, 0.05, M["woodd2"], bev=0.004)
    plate = clip(clip(offset(ol, 0.16), 0, 1, -0.22), -1, 0, 0.86)
    slab("plate", plate, 0.06, 0.085, M["gold"], bev=0.01)
    for i in range(46):   # cordes : du sommier (bas) vers le fond, en éventail
        x0 = -0.78 + i * (1.56 / 45)
        x1 = x0 * 0.92 + 0.05
        tube("s%d" % i, [(x0, 0.24, 0.10), (x1, 0.86 - 0.12 * abs(x0) ** 3, 0.10)], 0.0035, M["string"], res=1)
    for i in range(40):   # chevilles
        cyl((-0.78 + i * 0.04, 0.27, 0.11), 0.008, 0.03, M["chrome"], seg=10)
    # ---- couvercle à moitié ouvert : charnière le long du bord gauche/haut, bord libre en diagonale qui se soulève
    a, b = (-0.95, 0.10), (0.62, 0.98)   # diagonale (bord libre)
    nx, ny = (b[1] - a[1]), -(b[0] - a[0])
    L = math.hypot(nx, ny)
    nx, ny = nx / L, ny / L          # normale de la diagonale vers le bas-droit (côté intérieur visible)
    lid_poly = clip(offset(ol, 0.03), -nx, -ny, nx * a[0] + ny * a[1])
    dmax = max(-(nx * (x - a[0]) + ny * (y - a[1])) for x, y in lid_poly)

    def lz(x, y):   # haut près de la diagonale (bord soulevé), bas vers la charnière
        d = -(nx * (x - a[0]) + ny * (y - a[1]))
        return 0.20 + 0.42 * (1 - d / dmax)
    prism("lid", lid_poly, lz, 0.035, M["lacq"], bev=0.012)
    # béquille : de l'intérieur au dessous du bord du couvercle
    px, py = 0.30, 0.50
    tube("prop", [(px + 0.18, py - 0.10, 0.10), (px, py, lz(px, py) - 0.04)], 0.016, M["lacq"])


def scene(size, samples):
    sc = reset()
    sc.render.resolution_x = sc.render.resolution_y = size
    sc.cycles.samples = samples
    sc.render.film_transparent = True
    mats()
    M["lacq"] = pbr("lacq2", None, (0.004, 0.004, 0.005), rough=0.07, coat=1.0, bump=0.035, bump_scale=900)
    M["woodl"] = pbr("spruce", "ash_veneer", (0.80, 0.56, 0.26), rough=0.45, nstr=0.7, scale=2.0, coat=0.35)
    M["woodd2"] = pbr("brace", "oak_veneer_01", (0.42, 0.24, 0.09), rough=0.5, nstr=0.6, scale=4)
    M["gold"] = pbr("castgold", "metal_plate_02", (0.82, 0.58, 0.24), metal=1, rough=0.32, nstr=0.35, scale=3, bump=0.1, bump_scale=420)
    M["string"] = pbr("steelstr", None, (0.78, 0.76, 0.72), metal=1, rough=0.25)
    M["felt"] = pbr("felt", "polar_fleece", (0.03, 0.03, 0.035), rough=0.95, nstr=1.0, scale=14)
    M["redfelt"] = pbr("redfelt", "polar_fleece", (0.45, 0.03, 0.04), rough=0.95, nstr=1.0, scale=20)
    M["ivory"] = pbr("ivory2", None, (0.93, 0.91, 0.86), rough=0.22, coat=0.5, bump=0.012, bump_scale=160)
    M["ebony"] = pbr("ebony2", "lacquered_cherry_wood", (0.012, 0.011, 0.011), rough=0.2, nstr=0.3, scale=6, coat=0.7)
    sc.world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.10
    build()
    # ombre portée douce derrière l'icône
    bpy.ops.mesh.primitive_plane_add(size=3.4, location=(0, 0, -0.26))
    fl = bpy.context.active_object
    fl.name = "floor"
    fl.is_shadow_catcher = True
    fl.visible_glossy = False
    fl.visible_diffuse = False
    # éclairage : clé en haut à gauche, contre-jour chaud à droite (intérieur doré), débouchage froid
    light("key", (-2.5, 2.5, 4.5), (-28, -28, 0), 3.0, 520)
    light("rim", (3.0, 2.0, 2.2), (-40, 55, 0), 2.0, 260, (1.0, 0.8, 0.55))
    light("fill", (1.5, -3.0, 3.5), (40, 15, 0), 4.0, 140, (0.85, 0.9, 1.0))
    # boîte à lumière en dégradé, visible seulement dans les reflets : bande lumineuse dans la laque du couvercle
    V = __import__("mathutils").Vector
    lidc = V((-0.6, 0.8, 0.30))
    loc = lidc + V((-0.39, 0.86, 0.41)).normalized() * 3.4   # direction miroir (vue → couvercle)
    bpy.ops.mesh.primitive_plane_add(size=1, location=loc)
    sb = bpy.context.active_object
    sb.name = "softbox"
    sb.scale = (6.0, 2.4, 1)
    sb.rotation_euler = (lidc - loc).to_track_quat("Z", "Y").to_euler()   # face au couvercle
    em = bpy.data.materials.new("softbox")
    em.use_nodes = True
    nt = em.node_tree
    nt.nodes.remove(nt.nodes["Principled BSDF"])
    tc = nt.nodes.new("ShaderNodeTexCoord")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.15
    ramp.color_ramp.elements[0].color = (0, 0, 0, 1)
    ramp.color_ramp.elements[1].position = 0.85
    ramp.color_ramp.elements[1].color = (1.0, 0.96, 0.9, 1)
    es = nt.nodes.new("ShaderNodeEmission")
    es.inputs["Strength"].default_value = 2.2
    nt.links.new(tc.outputs["Generated"], sep.inputs[0])
    nt.links.new(sep.outputs["Y"], ramp.inputs[0])
    nt.links.new(ramp.outputs[0], es.inputs["Color"])
    nt.links.new(es.outputs[0], nt.nodes["Material Output"].inputs["Surface"])
    sb.data.materials.append(em)
    sb.visible_camera = False
    sb.visible_diffuse = False
    sb.visible_shadow = False
    # caméra orthographique de face, à peine penchée
    cd = bpy.data.cameras.new("cam")
    cd.type = "ORTHO"
    cd.ortho_scale = 2.30
    cam = bpy.data.objects.new("cam", cd)
    sc.collection.objects.link(cam)
    t = math.radians(TILT)
    cam.location = (0, -math.sin(t) * 10, math.cos(t) * 10)
    cam.rotation_euler = (t, 0, 0)
    sc.camera = cam


def main():
    argv = sys.argv
    argv = argv[argv.index("--") + 1:] if "--" in argv else argv[1:]
    out = argv[0] if argv else "out"
    size = int(argv[1]) if len(argv) > 1 else 1024
    samples = int(argv[2]) if len(argv) > 2 else 128
    os.makedirs(out, exist_ok=True)
    scene(size, samples)
    bpy.context.scene.render.filepath = os.path.join(out, "app_icon.png")
    bpy.ops.render.render(write_still=True)
    print("rendu : app_icon", flush=True)


if __name__ == "__main__":
    main()
