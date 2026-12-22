# Illustrations 3D du menu d'accueil (skeuomorphisme d'illustration) : rendus Cycles sans fond (PNG RGBA).
# Modèles procéduraux originaux, mêmes outils que inst_icons.py (matériaux, primitives, cadrage).
#   python home_icons.py <dossier> [taille] [échantillons] [noms...]
# puis : python pack_atlas.py <dossier> ../../assets/homeart.bin 384 --order home
import math
import pathlib
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy  # noqa: E402

import inst_icons as I  # noqa: E402
from inst_icons import M, box, cyl, sph, torus, lathe, slab, tube, bez_pts, mat  # noqa: E402

# ordre des cases de l'atlas (src/inst_art.cpp : art::Home)
ORDER = ["edu", "studio", "comp",
         "cours", "exercices", "outils", "partitions", "glossaire",
         "instruments", "pedalier", "enregistreur", "boite", "console",
         "pistes", "pianoroll", "partition", "mixeur", "accords",
         # chapitres du cours (volet Éducation)
         "ch_bases", "ch_rythme", "ch_mesure", "ch_alter", "ch_gammes", "ch_inter", "ch_harm", "ch_nuances", "ch_oreille"]


def bump(m, scale=80.0, strength=0.15, detail=8.0, dist=0.02, voronoi=False):
    """micro-relief : grain du cuir, du papier, du tolex, peinture martelée (bruit ou Voronoï → Bump → Normal)"""
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    if voronoi:
        tx = nt.nodes.new("ShaderNodeTexVoronoi")
        out = tx.outputs["Distance"]
    else:
        tx = nt.nodes.new("ShaderNodeTexNoise")
        tx.inputs["Detail"].default_value = detail
        out = tx.outputs["Fac"]
    tx.inputs["Scale"].default_value = scale
    bp = nt.nodes.new("ShaderNodeBump")
    bp.inputs["Strength"].default_value = strength
    bp.inputs["Distance"].default_value = dist
    nt.links.new(out, bp.inputs["Height"])
    nt.links.new(bp.outputs["Normal"], b.inputs["Normal"])
    return m


def pbr(name, tid, color=None, scale=3.0, rough=(0.3, 0.7), normal=1.0, coat=0.0, metal=None, sat=1.0):
    """matériau PBR à partir d'un jeu de textures CC0 (Poly Haven, voir fetch_textures.py) : couleur (recolorée
    vers « color » en gardant le détail photographique), rugosité (ramenée dans « rough »), normales, métal.
    Projection en boîte sur les coordonnées objet. Sans les textures : None (l'appelant garde son matériau)."""
    diff = I._tex(tid, "diff")
    if diff is None:
        return None
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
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
    dn = img_node(diff)
    out = dn.outputs["Color"]
    if color is not None:
        mean = I._mean(diff)
        tint = nt.nodes.new("ShaderNodeMix")
        tint.data_type = "RGBA"
        tint.blend_type = "MULTIPLY"
        tint.inputs["Factor"].default_value = 1.0
        tint.inputs["B"].default_value = (*[min(8.0, c / max(1e-3, mm)) for c, mm in zip(color, mean)], 1)
        nt.links.new(out, tint.inputs["A"])
        out = tint.outputs["Result"]
    if sat != 1.0:
        hs = nt.nodes.new("ShaderNodeHueSaturation")
        hs.inputs["Saturation"].default_value = sat
        nt.links.new(out, hs.inputs["Color"])
        out = hs.outputs["Color"]
    nt.links.new(out, b.inputs["Base Color"])
    r = I._tex(tid, "rough", True)
    if r:
        rn = img_node(r)
        mr = nt.nodes.new("ShaderNodeMapRange")
        mr.inputs["To Min"].default_value = rough[0]
        mr.inputs["To Max"].default_value = rough[1]
        nt.links.new(rn.outputs["Color"], mr.inputs["Value"])
        nt.links.new(mr.outputs["Result"], b.inputs["Roughness"])
    nimg = I._tex(tid, "nor", True)
    if nimg:
        nn = img_node(nimg)
        nm = nt.nodes.new("ShaderNodeNormalMap")
        nm.inputs["Strength"].default_value = normal
        nt.links.new(nn.outputs["Color"], nm.inputs["Color"])
        nt.links.new(nm.outputs["Normal"], b.inputs["Normal"])
    mimg = I._tex(tid, "metal", True) if metal is None else None
    if metal is not None:
        b.inputs["Metallic"].default_value = metal
    elif mimg:
        mn = img_node(mimg)
        nt.links.new(mn.outputs["Color"], b.inputs["Metallic"])
    if coat:
        b.inputs["Coat Weight"].default_value = coat
        b.inputs["Coat Roughness"].default_value = 0.08
    return m


def pages_mat():
    """tranche du bloc de pages : feuilles empilées (fines stries irrégulières le long de Z) sur papier réel"""
    m = pbr("pages", "Paper001", (0.92, 0.89, 0.81), scale=2.0, rough=(0.6, 0.85), normal=0.6, metal=0.0) or mat("pages", (0.92, 0.89, 0.81), rough=0.7)
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    wv = nt.nodes.new("ShaderNodeTexWave")
    wv.wave_type = "BANDS"
    wv.bands_direction = "Z"
    wv.inputs["Scale"].default_value = 18
    wv.inputs["Distortion"].default_value = 1.2
    wv.inputs["Detail"].default_value = 3
    nt.links.new(tc.outputs["Object"], wv.inputs["Vector"])
    # assombrit légèrement les interstices entre les feuilles
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.0
    ramp.color_ramp.elements[0].color = (0.45, 0.43, 0.4, 1)
    ramp.color_ramp.elements[1].position = 0.35
    ramp.color_ramp.elements[1].color = (1, 1, 1, 1)
    nt.links.new(wv.outputs["Fac"], ramp.inputs[0])
    base = b.inputs["Base Color"].links[0].from_socket if b.inputs["Base Color"].is_linked else None
    mul = nt.nodes.new("ShaderNodeMix")
    mul.data_type = "RGBA"
    mul.blend_type = "MULTIPLY"
    mul.inputs["Factor"].default_value = 1.0
    if base:
        nt.links.new(base, mul.inputs["A"])
    else:
        mul.inputs["A"].default_value = (0.92, 0.89, 0.81, 1)
    nt.links.new(ramp.outputs[0], mul.inputs["B"])
    nt.links.new(mul.outputs["Result"], b.inputs["Base Color"])
    bp = nt.nodes.new("ShaderNodeBump")
    bp.inputs["Strength"].default_value = 0.35
    bp.inputs["Distance"].default_value = 0.004
    nt.links.new(wv.outputs["Fac"], bp.inputs["Height"])
    if b.inputs["Normal"].is_linked:
        nt.links.new(b.inputs["Normal"].links[0].from_socket, bp.inputs["Normal"])
    nt.links.new(bp.outputs["Normal"], b.inputs["Normal"])
    return m


def xmats():
    M["paper"] = mat("paper", (0.93, 0.91, 0.84), rough=0.62)
    M["ink"] = mat("ink", (0.02, 0.02, 0.025), rough=0.25, coat=0.6)
    M["bookR"] = mat("bookR", (0.50, 0.04, 0.05), rough=0.35, coat=0.5)
    M["bookB"] = mat("bookB", (0.03, 0.12, 0.42), rough=0.35, coat=0.5)
    M["bookG"] = mat("bookG", (0.03, 0.26, 0.12), rough=0.35, coat=0.5)
    M["bookO"] = mat("bookO", (0.70, 0.30, 0.03), rough=0.35, coat=0.5)
    M["cap"] = mat("cap", (0.012, 0.012, 0.016), rough=0.5)
    M["tolexK"] = mat("tolexK", (0.03, 0.028, 0.03), rough=0.75)
    M["cream"] = mat("cream", (0.86, 0.80, 0.66), rough=0.4, coat=0.3)
    M["pedal"] = mat("pedal", (0.75, 0.05, 0.06), metal=0.35, rough=0.22, coat=1)
    M["ledR"] = mat("ledR", (1, 0.1, 0.1), emit=(1, 0.12, 0.08), estr=8)
    M["ledY"] = mat("ledY", (1, 0.8, 0.1), emit=(1, 0.75, 0.1), estr=6)
    M["regB"] = mat("regB", (0.06, 0.35, 0.95), rough=0.18, coat=1)
    M["regG"] = mat("regG", (0.12, 0.72, 0.35), rough=0.18, coat=1)
    M["regP"] = mat("regP", (0.95, 0.20, 0.38), rough=0.18, coat=1)
    M["regO"] = mat("regO", (1.0, 0.55, 0.08), rough=0.18, coat=1)
    M["glow"] = mat("glow", (0.3, 0.9, 0.5), emit=(0.3, 1.0, 0.5), estr=2.5)
    M["keyLit"] = mat("keyLit", (1.0, 0.16, 0.32), rough=0.2, coat=0.6, emit=(1.0, 0.12, 0.3), estr=2.2)
    M["redW"] = mat("redW", (0.75, 0.04, 0.05), rough=0.3, coat=0.6)
    M["cork"] = mat("cork", (0.55, 0.40, 0.24), rough=0.8)
    M["feather"] = mat("feather", (0.05, 0.45, 1.0), rough=0.35, coat=0.4)
    # toile d'ampli : tissage (deux ondes croisées en relief), fils clairs sur fond sombre
    cl = mat("cloth", (0.06, 0.055, 0.05), rough=0.8)
    nt = cl.node_tree
    pb = nt.nodes["Principled BSDF"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    w1 = nt.nodes.new("ShaderNodeTexWave")
    w2 = nt.nodes.new("ShaderNodeTexWave")
    for w, d in ((w1, "X"), (w2, "Z")):
        w.wave_type = "BANDS"
        w.bands_direction = d
        w.inputs["Scale"].default_value = 70
        nt.links.new(tc.outputs["Object"], w.inputs["Vector"])
    mx = nt.nodes.new("ShaderNodeMath")
    mx.operation = "MULTIPLY"
    nt.links.new(w1.outputs["Fac"], mx.inputs[0])
    nt.links.new(w2.outputs["Fac"], mx.inputs[1])
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (0.025, 0.022, 0.02, 1)
    ramp.color_ramp.elements[1].color = (0.17, 0.145, 0.11, 1)
    nt.links.new(mx.outputs[0], ramp.inputs[0])
    nt.links.new(ramp.outputs[0], pb.inputs["Base Color"])
    bp = nt.nodes.new("ShaderNodeBump")
    bp.inputs["Strength"].default_value = 0.6
    bp.inputs["Distance"].default_value = 0.01
    nt.links.new(mx.outputs[0], bp.inputs["Height"])
    nt.links.new(bp.outputs["Normal"], pb.inputs["Normal"])
    M["cloth"] = cl
    # textures PBR réelles (CC0) ; à défaut, reliefs procéduraux
    # livres : reliure toilée (toile de lin réelle, recolorée), dictionnaire en cuir, pages en papier réel
    books = {"bookR": (0.40, 0.035, 0.04), "bookB": (0.03, 0.09, 0.32), "bookG": (0.03, 0.20, 0.09), "bookO": (0.58, 0.24, 0.03)}
    for k, c in books.items():
        M[k] = pbr(k, "book_pattern", c, scale=3.0, rough=(0.55, 0.85), normal=1.6, metal=0.0) or bump(M[k], scale=140, strength=0.35, voronoi=True)
    M["leatherG"] = pbr("leatherG", "leather_white", (0.03, 0.18, 0.08), scale=5.0, rough=(0.3, 0.6), normal=2.2, coat=0.2) or M["bookG"]
    pp = pbr("paper", "Paper001", (0.93, 0.91, 0.85), scale=2.0, rough=(0.55, 0.8), normal=1.0, metal=0.0)
    if pp:
        M["paper"] = pp
    M["pages"] = pages_mat()
    M["tolexK"] = pbr("tolexK", "fabric_leather_02", (0.03, 0.03, 0.032), scale=5.0, rough=(0.4, 0.75), normal=2.0, sat=0.0) or bump(M["tolexK"], scale=90, strength=0.6, voronoi=True)
    M["cloth"] = pbr("cloth", "hessian_230", (0.13, 0.11, 0.085), scale=2.2, rough=(0.7, 0.95), normal=2.0, metal=0.0) or M["cloth"]
    M["cap"] = pbr("cap", "polar_fleece", (0.015, 0.015, 0.02), scale=6.0, rough=(0.6, 0.9), normal=0.8, metal=0.0) or bump(M["cap"], scale=320, strength=0.25, detail=6)
    M["brushed"] = pbr("brushed", "metal_plate_02", (0.74, 0.75, 0.77), scale=1.2, rough=(0.32, 0.48), normal=0.2, metal=1.0, sat=0.0) or M["brushed"]
    if not pp:
        bump(M["paper"], scale=260, strength=0.08, detail=12)      # fibres du papier (sans texture)
    bump(M["pedal"], scale=45, strength=0.18, voronoi=True)        # peinture martelée
    bump(M["cream"], scale=300, strength=0.05)
    bump(M["plastic"], scale=400, strength=0.04)                   # plastique légèrement texturé



SCORES = pathlib.Path(__file__).resolve().parent / "textures" / "scores"


def print_mat(name, page):
    """papier PBR imprimé d'une vraie partition (textures/scores/page_<page>.png, masque d'encre gravé par
    l'application, voir make_score_pages.py) : l'encre assombrit la couleur, est un peu plus satinée que le
    papier et forme un très léger relief. Coordonnées UV 0..1 sur la face imprimée."""
    f = SCORES / f"page_{page}.png"
    if not f.exists():
        return M["paper"]
    m = M["paper"].copy()
    m.name = name
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    uv = nt.nodes.new("ShaderNodeTexCoord")
    tx = nt.nodes.new("ShaderNodeTexImage")
    tx.image = bpy.data.images.load(str(f), check_existing=True)
    tx.image.colorspace_settings.name = "Non-Color"
    tx.interpolation = "Cubic"
    tx.extension = "CLIP"
    nt.links.new(uv.outputs["UV"], tx.inputs["Vector"])
    mask = tx.outputs["Color"]
    # couleur : papier → encre noire légèrement chaude
    src = b.inputs["Base Color"].links[0].from_socket if b.inputs["Base Color"].links else None
    mc = nt.nodes.new("ShaderNodeMix")
    mc.data_type = "RGBA"
    if src is not None:
        nt.links.new(src, mc.inputs["A"])
    else:
        mc.inputs["A"].default_value = (*b.inputs["Base Color"].default_value[:3], 1)
    mc.inputs["B"].default_value = (0.028, 0.025, 0.024, 1)
    nt.links.new(mask, mc.inputs["Factor"])
    nt.links.new(mc.outputs["Result"], b.inputs["Base Color"])
    # rugosité : encre satinée
    rs = b.inputs["Roughness"].links[0].from_socket if b.inputs["Roughness"].links else None
    mr = nt.nodes.new("ShaderNodeMix")
    mr.data_type = "FLOAT"
    if rs is not None:
        nt.links.new(rs, mr.inputs["A"])
    else:
        mr.inputs["A"].default_value = b.inputs["Roughness"].default_value
    mr.inputs["B"].default_value = 0.38
    nt.links.new(mask, mr.inputs["Factor"])
    nt.links.new(mr.outputs["Result"], b.inputs["Roughness"])
    # relief de l'encre par-dessus la normale du papier
    bp = nt.nodes.new("ShaderNodeBump")
    bp.inputs["Strength"].default_value = 0.12
    bp.inputs["Distance"].default_value = 0.0004
    nt.links.new(mask, bp.inputs["Height"])
    if b.inputs["Normal"].links:
        nt.links.new(b.inputs["Normal"].links[0].from_socket, bp.inputs["Normal"])
    nt.links.new(bp.outputs["Normal"], b.inputs["Normal"])
    return m


def decal_mat(name, png, base, inks, rough=0.45, metal=0.0, coat=0.0, base_mat=None):
    """aplat (ou copie de base_mat) + encres sérigraphiées : inks = [(canal 0/1/2, couleur, rugosité)], masques dans
    les canaux R, V, B de textures/scores/<png> (voir make_decals.py). UV 0..1."""
    f = SCORES / png
    if base_mat is not None:
        m = base_mat.copy()
        m.name = name
    else:
        m = I.mat(name, base, metal=metal, rough=rough, coat=coat)
    if not f.exists():
        return m
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    uv = nt.nodes.new("ShaderNodeTexCoord")
    tx = nt.nodes.new("ShaderNodeTexImage")
    tx.image = bpy.data.images.load(str(f), check_existing=True)
    tx.image.colorspace_settings.name = "Non-Color"
    tx.interpolation = "Cubic"
    tx.extension = "CLIP"
    nt.links.new(uv.outputs["UV"], tx.inputs["Vector"])
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(tx.outputs["Color"], sep.inputs["Color"])
    col = b.inputs["Base Color"].links[0].from_socket if b.inputs["Base Color"].links else None
    rgh = b.inputs["Roughness"].links[0].from_socket if b.inputs["Roughness"].links else None
    for ch, c, r in inks:
        mc = nt.nodes.new("ShaderNodeMix")
        mc.data_type = "RGBA"
        if col is not None:
            nt.links.new(col, mc.inputs["A"])
        else:
            mc.inputs["A"].default_value = (*b.inputs["Base Color"].default_value[:3], 1)
        mc.inputs["B"].default_value = (*c, 1)
        nt.links.new(sep.outputs[ch], mc.inputs["Factor"])
        col = mc.outputs["Result"]
        mr = nt.nodes.new("ShaderNodeMix")
        mr.data_type = "FLOAT"
        if rgh is not None:
            nt.links.new(rgh, mr.inputs["A"])
        else:
            mr.inputs["A"].default_value = b.inputs["Roughness"].default_value
        mr.inputs["B"].default_value = r
        nt.links.new(sep.outputs[ch], mr.inputs["Factor"])
        rgh = mr.outputs["Result"]
        if metal:   # l'encre n'est pas métallique
            mm = nt.nodes.new("ShaderNodeMix")
            mm.data_type = "FLOAT"
            mm.inputs["A"].default_value = metal
            mm.inputs["B"].default_value = 0.0
            nt.links.new(sep.outputs[ch], mm.inputs["Factor"])
            nt.links.new(mm.outputs["Result"], b.inputs["Metallic"])
    nt.links.new(col, b.inputs["Base Color"])
    nt.links.new(rgh, b.inputs["Roughness"])
    return m


def uv_quad(name, verts, m, uvs=((0, 0), (1, 0), (1, 1), (0, 1))):
    o = I.mesh_from(name, verts, [(0, 1, 2, 3)], m)
    uvl = o.data.uv_layers.new(name="UVMap")
    for li, uvd in zip(range(4), uvs):
        uvl.data[li].uv = uvd
    return o


def print_plane(name, c, w, h, page, rot=0.0, parent=None):
    """feuille imprimée : plan UV 0..1 posé sur le papier (au-dessus de quelques dixièmes de mm)"""
    v = [(-w / 2, -h / 2, 0), (w / 2, -h / 2, 0), (w / 2, h / 2, 0), (-w / 2, h / 2, 0)]
    o = I.mesh_from(name, v, [(0, 1, 2, 3)], print_mat(name + "_m", page))
    uvl = o.data.uv_layers.new(name="UVMap")
    for li, uvd in zip(range(4), ((0, 0), (1, 0), (1, 1), (0, 1))):
        uvl.data[li].uv = uvd
    o.location = c
    o.rotation_euler[2] = rot
    if parent is not None:
        o.parent = parent
    return o


def staff(x0, x1, y, z, gap=0.05, th=0.006, rot=0.0):
    for k in range(5):
        box((0, 0, 0), (x1 - x0, th, 0.002), M["ink"], bev=0)
        o = bpy.context.active_object
        o.location = ((x0 + x1) / 2, y + (k - 2) * gap, z)
        o.rotation_euler[2] = rot


def note_head(c, r, m=None, tilt=-25):
    o = sph(c, r, m or M["ink"], scale=(1.35, 0.95, 0.45))
    o.rotation_euler[2] = math.radians(tilt)
    return o


def book(c, w, d, h, cover, rot=0.0, pages=True):
    """livre fermé couché : plats + dos du côté -x + bloc de pages"""
    objs = []
    t = h * 0.12
    objs.append(box((c[0], c[1], c[2] - h / 2 + t / 2), (w, d, t), cover, bev=0.01))
    objs.append(box((c[0], c[1], c[2] + h / 2 - t / 2), (w, d, t), cover, bev=0.01))
    objs.append(box((c[0] - w / 2 + t / 2, c[1], c[2]), (t * 1.6, d, h), cover, bev=0.03))
    if pages:
        objs.append(box((c[0] + t * 0.3, c[1], c[2]), (w - t * 1.4, d - 0.05, h - 2 * t + 0.002), M["pages"], bev=0.004))
    # titre doré à chaud sur le plat supérieur
    objs.append(box((c[0] + w * 0.08, c[1], c[2] + h / 2 + 0.001), (w * 0.42, d * 0.1, 0.004), M["gold"], bev=0))
    # filets dorés du dos
    for k in (-0.3, 0.3):
        objs.append(box((c[0] - w / 2 - t * 0.25, c[1] + k * d, c[2]), (0.012, 0.03, h * 0.86), M["gold"], bev=0))
    e = bpy.data.objects.new("bk", None)
    bpy.context.scene.collection.objects.link(e)
    e.location = c
    for o in objs:
        o.parent = e
        o.location = (o.location[0] - c[0], o.location[1] - c[1], o.location[2] - c[2])
    e.rotation_euler[2] = math.radians(rot)
    return e


# ------------------------------------------------------------------ grandes tuiles


def m_edu():
    book((0, 0, 0.13), 1.7, 1.2, 0.26, M["bookB"], rot=4)
    book((0.04, 0.02, 0.38), 1.55, 1.1, 0.24, M["bookR"], rot=-7)
    book((-0.03, 0.0, 0.61), 1.4, 1.0, 0.22, M["bookG"], rot=10)
    # mortier (toque de diplômé)
    cz = 0.72
    lathe("capb", [(0.0, cz), (0.40, cz), (0.43, cz + 0.05), (0.44, cz + 0.28), (0.0, cz + 0.28)], M["cap"])
    b = box((0, 0, cz + 0.31), (1.15, 1.15, 0.05), M["cap"], bev=0.01)
    b.rotation_euler[2] = math.radians(45 + 10)
    cyl((0, 0, cz + 0.345), 0.05, 0.03, M["gold"], bev=0.005)
    # gland : cordon vers le coin avant, puis pendant
    a = math.radians(45 + 10 + 90 + 45)
    edge = (0.81 * math.cos(a) * 0.98, 0.81 * math.sin(a) * 0.98)
    tube("cord", bez_pts((0, 0, cz + 0.35), (edge[0] * 0.5, edge[1] * 0.5, cz + 0.37), (edge[0] * 0.95, edge[1] * 0.95, cz + 0.36),
                         (edge[0], edge[1], cz + 0.33), 24), 0.012, M["gold"])
    tube("hang", [(edge[0], edge[1], cz + 0.33), (edge[0] * 1.02, edge[1] * 1.02, cz + 0.05)], 0.012, M["gold"])
    lathe("tassel", [(0.0, cz - 0.22), (0.07, cz - 0.2), (0.05, cz - 0.02), (0.03, cz + 0.06), (0.0, cz + 0.07)], M["gold"],
          c=(edge[0] * 1.02, edge[1] * 1.02, 0))


def m_studio():
    W, D, H = 1.9, 0.85, 1.35
    box((0, 0, H / 2), (W, D, H), M["tolexK"], bev=0.06)
    # façade : grille + liseré crème
    box((0, -D / 2 - 0.005, H * 0.40), (W - 0.18, 0.02, H * 0.62), M["cream"], bev=0.02)
    box((0, -D / 2 - 0.018, H * 0.40), (W - 0.26, 0.02, H * 0.56), M["cloth"], bev=0.01)
    box((0, -D / 2 - 0.03, H * 0.40 + H * 0.2), (0.42, 0.02, 0.09), M["gold"], bev=0.01)   # plaque de marque
    # panneau de commandes (chrome) en haut de la façade
    py = H * 0.85
    box((0, -D / 2 - 0.01, py), (W - 0.2, 0.03, 0.24), M["brushed"], bev=0.01)
    for i in range(7):
        x = -0.72 + i * 0.22
        cyl((x, -D / 2 - 0.06, py), 0.065, 0.08, M["plastic"], rot=(90, 0, 0), bev=0.01)
        box((x, -D / 2 - 0.105, py + 0.03), (0.012, 0.01, 0.05), M["white"], bev=0)
    sph((0.86, -D / 2 - 0.04, py), 0.04, M["ledR"])
    # coins chromés + poignée
    for sx in (-1, 1):
        for sz in (0, 1):
            sph((sx * (W / 2 - 0.02), -D / 2 + 0.02, sz * H + (0.02 if sz == 0 else -0.02)), 0.07, M["chrome"])
    tube("handle", bez_pts((-0.35, 0, H + 0.01), (-0.32, 0, H + 0.16), (0.32, 0, H + 0.16), (0.35, 0, H + 0.01), 20), 0.04, M["plastic"])
    for sx in (-1, 1):
        cyl((sx * 0.36, 0, H + 0.02), 0.07, 0.05, M["chrome"])


def m_comp():
    """clavier maître compact 25 touches (générique, sans marque) : châssis noir mat, liseré rouge, molettes,
    8 pads en caoutchouc rétroéclairés, écran, encodeur, 8 potentiomètres à anneau lumineux, sérigraphie."""
    W, D = 2.8, 1.4
    def P(px, py):   # pixel de la sérigraphie (2048 × 1024) → coordonnées du modèle
        return (px / 2048 * W - W / 2, (1 - py / 1024) * D - D / 2)
    rubber = I.mat("rubber", (0.045, 0.045, 0.05), rough=0.72)
    body = I.mat("chassis", (0.03, 0.03, 0.033), rough=0.55)
    bump(body, scale=500, strength=0.05)
    trim = I.mat("trim", (0.5, 0.02, 0.03), rough=0.35, emit=(1.0, 0.05, 0.08), estr=0.6)
    yb = P(0, 590)[1]          # bord avant de la façade
    xk0, xk1 = P(380, 0)[0], P(2010, 0)[0]
    # châssis, socle des touches, joues
    box((0, 0, 0.06), (W, D, 0.12), body, bev=0.02)
    box((0, (yb + D / 2) / 2, 0.155), (W + 0.012, D / 2 - yb + 0.012, 0.012), trim, bev=0.004)     # liseré rouge
    box((0, (yb + D / 2) / 2, 0.175), (W, D / 2 - yb, 0.03), body, bev=0.012)                      # façade
    box(((-W / 2 + xk0) / 2 - 0.01, (yb - D / 2) / 2, 0.12), (xk0 + W / 2 - 0.02, -D / 2 - yb + 0.02, 0.12), body, bev=0.02)  # joue gauche
    box(((W / 2 + xk1) / 2, (yb - D / 2) / 2, 0.12), (W / 2 - xk1, -D / 2 - yb + 0.02, 0.12), body, bev=0.01)               # joue droite
    box((-W / 2 + 0.006, (yb - D / 2) / 2, 0.15), (0.012, -D / 2 - yb, 0.012), trim, bev=0)
    # touches (25 : 15 blanches) en retrait
    I.keyboard(xk0 + 0.01, -D / 2 + 0.02, 0.135, xk1 - xk0 - 0.02, 15, depth=yb + D / 2 - 0.04, black_mat=M["ebony"])
    # sérigraphie de la façade
    x0, y0 = -W / 2, yb
    v0 = 1 - 590 / 1024
    uv_quad("panel", [(x0, y0, 0.1905), (W / 2, y0, 0.1905), (W / 2, D / 2, 0.1905), (x0, D / 2, 0.1905)],
            decal_mat("panel_m", "ctrl_panel.png", (0.03, 0.03, 0.033), [(0, (0.8, 0.8, 0.78), 0.5), (1, (0.55, 0.02, 0.03), 0.4)], rough=0.55),
            uvs=((0, v0), (1, v0), (1, 1), (0, 1)))
    # molettes de hauteur et de modulation, dans leurs fentes
    for px in (150, 290):
        x, y = P(px, 790)
        box((x, y, 0.18), (0.12, 0.34, 0.02), M["dark"], bev=0.004)
        cyl((x, y, 0.13), 0.13, 0.08, rubber, rot=(0, 90, 0), bev=0.01)
        for k in range(20):   # stries
            a = math.radians(-60 + k * 6)
            if abs(a) < math.radians(62):
                o = box((x, y + math.sin(a) * 0.13, 0.13 + math.cos(a) * 0.13), (0.082, 0.012, 0.012), rubber, bev=0.003)
                o.rotation_euler[0] = -a
    # boutons de gauche (deux rangées de trois), voyants
    for k in range(6):
        x, y = P(120 + (k % 3) * 150, 240 if k < 3 else 440)
        box((x, y, 0.205), (0.1, 0.055, 0.03), rubber, bev=0.012)
        if k in (1, 3):
            box((x, y - 0.012, 0.221), (0.05, 0.008, 0.002), mat_glow("ledR", (1.0, 0.1, 0.1), 6), bev=0)
    # pads rétroéclairés
    glows = [(0.62, 0.15, 1.0), (0.2, 0.25, 1.0), (0.1, 0.85, 0.9), (0.2, 1.0, 0.35), (1.0, 0.75, 0.1), (1.0, 0.45, 0.1), (1.0, 0.12, 0.15), (0.95, 0.2, 0.8)]
    for k in range(8):
        x, y = P(660 + (k % 4) * 125, 210 if k < 4 else 455)
        box((x, y, 0.197), (0.165, 0.165, 0.016), mat_glow("pg%d" % k, glows[k], 5), bev=0.01)
        box((x, y, 0.222), (0.15, 0.15, 0.05), rubber, bev=0.022)
    # écran, encodeur, + / −
    x0s, y0s = P(1170, 260)
    x1s, y1s = P(1380, 140)
    box(((x0s + x1s) / 2, (y0s + y1s) / 2, 0.194), (x1s - x0s, y1s - y0s, 0.01), M["screen"], bev=0.004)
    box(((x0s + x1s) / 2, y1s - 0.035, 0.2), ((x1s - x0s) * 0.7, 0.025, 0.002), mat_glow("oledB", (0.2, 0.55, 1.0), 4), bev=0)
    for k in range(2):
        box(((x0s + x1s) / 2, y1s - 0.075 - k * 0.03, 0.2), ((x1s - x0s) * (0.5 - 0.15 * k), 0.012, 0.002), mat_glow("oledW", (0.9, 0.95, 1.0), 3), bev=0)
    ex, ey = P(1275, 350)
    cyl((ex, ey, 0.23), 0.085, 0.08, rubber, bev=0.015)
    for dx in (-0.12, 0.12):
        box((ex + dx, ey - 0.13, 0.205), (0.08, 0.06, 0.03), rubber, bev=0.012)
    # potentiomètres à anneau lumineux
    for k in range(8):
        x, y = P(1480 + (k % 4) * 140, 175 if k < 4 else 445)
        cyl((x, y, 0.193), 0.074, 0.008, mat_glow("ring", (1.0, 0.08, 0.1), 5))
        cyl((x, y, 0.24), 0.06, 0.1, rubber, bev=0.012)
        cyl((x, y, 0.291), 0.05, 0.004, M["dark"])
        box((x, y - 0.03, 0.294), (0.01, 0.04, 0.003), I.mat("tick", (0.9, 0.9, 0.9), rough=0.4), bev=0)


def mat_glow(name, c, strength):
    m = bpy.data.materials.get(name)
    if m:
        return m
    return I.mat(name, tuple(v * 0.6 for v in c), rough=0.3, emit=c, estr=strength)


# ------------------------------------------------------------------ Éducation


def m_cours():
    # livre ouvert : couverture + deux pages légèrement relevées vers la reliure
    box((0, 0, 0.03), (2.1, 1.45, 0.06), M["bookR"], bev=0.02)
    for sx in (-1, 1):
        verts, faces = [], []
        nx, ny = 24, 2
        for i in range(nx + 1):
            u = i / nx
            x = sx * (0.02 + u * 0.98)
            z = 0.08 + 0.03 * math.sin(math.pi * min(1.0, u * 1.3)) - 0.03 * (1 - u) ** 8
            for j in range(ny):
                verts.append((x, -0.66 + j * 1.32, z))
        for i in range(nx):
            a, b = i * ny, (i + 1) * ny
            faces.append((a, b, b + 1, a + 1) if sx > 0 else (a, a + 1, b + 1, b))
        o = I.mesh_from("page%d" % sx, verts, faces, print_mat("print%d" % sx, "ode" if sx < 0 else "menuet"))
        uvl = o.data.uv_layers.new(name="UVMap")
        for poly in o.data.polygons:
            for li in poly.loop_indices:
                vi = o.data.loops[li].vertex_index
                i, j = divmod(vi, ny)
                u = i / nx
                # marges : la gravure occupe la page hors de la reliure
                uvl.data[li].uv = ((1 - u) if sx < 0 else u, float(j))
        md = o.modifiers.new("s", "SOLIDIFY")
        md.thickness = 0.05
        md.offset = -1.0
    # signet
    box((0.0, -0.78, 0.1), (0.07, 0.25, 0.01), M["red"], bev=0)


def m_exercices():
    # cible sur pied + fléchette plantée au centre
    rings = [(0.9, M["white"]), (0.75, M["redW"]), (0.6, M["white"]), (0.45, M["redW"]), (0.3, M["white"]), (0.15, M["redW"])]
    for k, (r, m) in enumerate(rings):
        cyl((0, 0, 1.0), r, 0.12 + k * 0.012, m, rot=(90, 0, 0), bev=0.015)
    cyl((0, 0.07, 1.0), 0.93, 0.1, M["woodd"], rot=(90, 0, 0), bev=0.02)
    tube("leg", [(0, 0.12, 0.95), (0, 0.55, 0.0)], 0.04, M["dark"])
    # fléchette (inclinée vers la caméra)
    tip = (0.0, -0.12, 1.0)
    tail = (0.38, -0.95, 1.28)
    tube("shaft", [tip, tail], 0.025, M["chrome"])
    tube("barrel", [(0.07, -0.29, 1.05), (0.19, -0.55, 1.14)], 0.05, M["brass"])
    for k in range(4):
        a = k * math.pi / 2
        verts = [(0, 0, 0), (0.0, -0.22, 0.0), (0.12 * math.cos(a), -0.3, 0.12 * math.sin(a)), (0.12 * math.cos(a), -0.1, 0.12 * math.sin(a))]
        o = I.mesh_from("flight", verts, [(0, 1, 2, 3)], M["feather"])
        o.location = tail
        o.rotation_euler = (0, 0, math.atan2(tail[0] - tip[0], -(tail[1] - tip[1])) * -1)
        o.modifiers.new("s", "SOLIDIFY").thickness = 0.01


def m_outils():
    """métronome mécanique pyramidal façon Maelzel : socle, caisse en bois verni à 4 pans, ouverture frontale avec
    l'échelle graduée 40–208 (laiton gravé), balancier en acier à contrepoids coulissant, clé de remontage."""
    B, T, H = 0.62, 0.17, 2.2          # demi-largeur à la base, au sommet ; hauteur
    box((0, 0, 0.05), (1.5, 1.5, 0.1), M["woodd"], bev=0.025)                         # socle
    lathe("body", [(0.0, 0.1), (B * 1.414, 0.1), (T * 1.414, 0.1 + H), (0.0, 0.1 + H)], M["wood"], seg=4, rot=(0, 0, 45))
    # chapeau
    lathe("cap", [(0.0, 0.1 + H), (T * 1.414 + 0.03, 0.1 + H), (T * 1.414 + 0.03, 0.14 + H), (0.0, 0.3 + H)], M["woodd"], seg=4, rot=(0, 0, 45))

    def face_y(z):   # face avant (y < 0) à la hauteur z
        return -(B - (B - T) * (z - 0.1) / H)
    # ouverture : fond sombre + échelle en laiton gravé
    zb, zt = 0.38, 1.95
    wb, wt = 0.24, 0.11
    lean = math.atan2(B - T, H)
    dn = 0.004
    uv_quad("well", [(-wb, face_y(zb) - dn, zb), (wb, face_y(zb) - dn, zb), (wt, face_y(zt) - dn, zt), (-wt, face_y(zt) - dn, zt)],
            I.mat("well", (0.02, 0.015, 0.012), rough=0.6))
    sw = 0.085
    uv_quad("scale", [(-sw, face_y(zb + 0.05) - 2 * dn, zb + 0.05), (sw, face_y(zb + 0.05) - 2 * dn, zb + 0.05),
                      (sw * 0.75, face_y(zt - 0.05) - 2 * dn, zt - 0.05), (-sw * 0.75, face_y(zt - 0.05) - 2 * dn, zt - 0.05)],
            decal_mat("scale_m", "metro_scale.png", (0.78, 0.6, 0.3), [(0, (0.03, 0.025, 0.02), 0.5)], rough=0.32, metal=1.0))
    # liseré de l'ouverture
    for sx in (-1, 1):
        tube("rim%d" % sx, [(sx * wb, face_y(zb) - 0.01, zb), (sx * wt, face_y(zt) - 0.01, zt)], 0.012, M["gold"])
    # balancier : pivot en bas, tige en acier inclinée, contrepoids trapézoïdal en laiton
    a = math.radians(-9)
    pz = zb + 0.02
    p0 = (0.0, face_y(pz) - 0.05, pz)
    L = 1.75
    # la tige suit le plan de la façade (qui recule vers le haut) en restant 5 cm devant
    p1 = (math.sin(-a) * -L, face_y(pz + math.cos(a) * L) - 0.05, pz + math.cos(a) * L)
    tube("rod", [p0, p1], 0.014, M["chrome"])
    cyl((p0[0], p0[1], p0[2]), 0.045, 0.05, M["gold"], rot=(90, 0, 0), bev=0.008)
    t = 0.55
    wc = tuple(p0[i] + (p1[i] - p0[i]) * t for i in range(3))
    w = lathe("weight", [(0.0, -0.08), (0.1, -0.08), (0.065, 0.08), (0.0, 0.08)], M["gold"], seg=32, c=wc,
              rot=(-math.degrees(lean), -math.degrees(a), 0))
    # clé de remontage sur le flanc droit
    kz = 0.6
    kx = B - (B - T) * (kz - 0.1) / H
    cyl((kx + 0.05, 0, kz), 0.025, 0.1, M["gold"], rot=(0, 90, 0))
    for dz in (-1, 1):
        sph((kx + 0.1, 0, kz + dz * 0.07), 0.07, M["gold"], scale=(0.25, 1.0, 1.0))


def m_partitions():
    for k, (dx, dy, rz) in enumerate(((0.12, 0.10, 9), (-0.05, 0.03, -5), (0.0, -0.06, 2))):
        e = bpy.data.objects.new("sheet", None)
        bpy.context.scene.collection.objects.link(e)
        z = 0.02 + k * 0.012
        p = box((0, 0, z), (1.45, 1.95, 0.008), M["paper"], bev=0.002)
        p.parent = e
        print_plane("pr%d" % k, (0, 0, z + 0.0045), 1.45, 1.95, ("elise", "ode", "menuet")[k], parent=e)
        e.location = (dx, dy, 0)
        e.rotation_euler[2] = math.radians(rz)


def m_glossaire():
    # dictionnaire debout, dos et onglets de lettres
    W, D, H = 0.55, 1.35, 1.75
    pg = box((0, 0, 0), (H, D, W), M["pages"], bev=0.01)      # bloc de pages couché puis redressé : stries verticales
    pg.rotation_euler[1] = math.radians(90)
    pg.location = (0, 0, H / 2)
    for sx in (-1, 1):
        box((sx * (W / 2 + 0.03), 0.0, H / 2), (0.06, D + 0.06, H + 0.06), M["leatherG"], bev=0.02)
    # dos arrondi (côté +y : face visible en biais)
    cyl((0, D / 2 + 0.02, H / 2), W / 2 + 0.06, H + 0.06, M["leatherG"], rot=(0, 0, 0), seg=40)
    bpy.context.active_object.scale = (1, 0.35, 1)
    for z in (0.25, 0.45, 1.3, 1.5):
        box((0, D / 2 + 0.13, z), (W + 0.05, 0.03, 0.035), M["gold"], bev=0.005)
    box((0, D / 2 + 0.135, 0.9), (W * 0.7, 0.02, 0.3), M["redW"], bev=0.01)
    box((0, D / 2 + 0.15, 0.9), (W * 0.5, 0.01, 0.04), M["gold"], bev=0)
    # onglets d'index sur la tranche (côté -y)
    cols = [M["regB"], M["regG"], M["regP"], M["regO"]]
    for k in range(6):
        box((W / 2 - 0.02, -D / 2 - 0.035, 0.3 + k * 0.23), (0.12, 0.07, 0.1), cols[k % 4], bev=0.02)


# ------------------------------------------------------------------ Studio


def m_pedalier():
    W, D, H = 0.9, 1.35, 0.32
    slab("pedal", [(-W / 2, -D / 2), (W / 2, -D / 2), (W / 2, D / 2), (-W / 2, D / 2)], 0, H, M["pedal"], bev=0.06)
    # partie avant inclinée (repose-pied)
    box((0, -0.25, H + 0.002), (W - 0.16, 0.55, 0.01), M["brushed"], bev=0.004)
    cyl((0, -0.32, H + 0.06), 0.11, 0.12, M["chrome"], bev=0.02)
    cyl((0, -0.32, H + 0.13), 0.08, 0.04, M["chrome"], bev=0.01)
    for i in range(3):
        I.knob((-0.28 + i * 0.28, 0.42, H + 0.04), r=0.09, h=0.08, m=M["plastic"])
    sph((0, 0.15, H + 0.02), 0.045, M["ledR"])
    for sx in (-1, 1):
        cyl((sx * (W / 2 + 0.04), 0.35, 0.16), 0.07, 0.1, M["chrome"], rot=(0, 90, 0))
    box((0, 0.13, H + 0.003), (0.3, 0.06, 0.004), M["white"], bev=0)   # sérigraphie


def m_console():
    # table de mixage : pupitre incliné, tranches (potentiomètres, VU, faders)
    W, D = 2.0, 1.4
    slab("desk", [(-W / 2, -D / 2), (W / 2, -D / 2), (W / 2, D / 2), (-W / 2, D / 2)], 0, 0.22, M["plastic"], bev=0.05)
    box((0, 0.0, 0.225), (W - 0.12, D - 0.12, 0.01), M["brushed"], bev=0.005)
    n = 7
    for i in range(n):
        x = -W / 2 + 0.18 + i * (W - 0.36) / (n - 1)
        for k in range(3):
            I.knob((x, 0.45 - k * 0.15, 0.25), r=0.045, h=0.04, m=[M["red"], M["blue"], M["plastic"]][k])
        box((x, -0.32, 0.232), (0.025, 0.55, 0.004), M["dark"], bev=0)
        fy = -0.5 + ((i * 37) % 7) / 7 * 0.36
        box((x, fy, 0.26), (0.11, 0.06, 0.06), M["white"], bev=0.012)
        box((x, fy, 0.292), (0.1, 0.008, 0.004), M["dark"], bev=0)
        for s in range(6):
            lit = s < 2 + (i * 3) % 5
            m = M["led"] if s < 4 else (M["ledY"] if s < 5 else M["ledR"])
            box((x - 0.06, -0.08 - s * 0.035, 0.232), (0.03, 0.022, 0.006), m if lit else M["dark"], bev=0)


# ------------------------------------------------------------------ Composition


def m_pistes():
    box((0, 0, 0.05), (2.1, 1.5, 0.1), M["plastic"], bev=0.04)
    cols = [M["regB"], M["regG"], M["regP"], M["regO"]]
    spans = [(-0.85, 0.2), (-0.55, 0.75), (-0.85, -0.1), (0.05, 0.85)]
    for k, (x0, x1) in enumerate(spans):
        y = 0.5 - k * 0.33
        box(((x0 + x1) / 2, y, 0.16), (x1 - x0, 0.26, 0.1), cols[k], bev=0.035)
        for j in range(int((x1 - x0) / 0.11)):
            xx = x0 + 0.08 + j * 0.11
            yy = y + ((j * 5 + k * 3) % 5 - 2) * 0.035
            box((xx, yy, 0.212), (0.07, 0.025, 0.004), M["white"], bev=0)
    # tête de lecture
    box((0.32, 0.0, 0.2), (0.025, 1.38, 0.2), M["ledR"], bev=0.005)


def m_pianoroll():
    W, D = 2.1, 1.5
    box((0, 0, 0.05), (W, D, 0.1), M["dark"], bev=0.04)
    # clavier vertical à gauche (touches le long de y)
    n = 12
    kh = (D - 0.1) / n
    blk = [1, 3, 6, 8, 10]
    for i in range(n):
        y = -D / 2 + 0.05 + (i + 0.5) * kh
        if i % 12 in blk:
            box((-W / 2 + 0.19, y, 0.15), (0.2, kh * 0.8, 0.06), M["ebony"], bev=0.008)
        else:
            box((-W / 2 + 0.23, y, 0.12), (0.34, kh * 0.94, 0.05), M["ivory"], bev=0.008)
    # grille + notes
    for j in range(9):
        x = -W / 2 + 0.45 + j * 0.19
        box((x, 0, 0.102), (0.006 if j % 4 else 0.012, D - 0.1, 0.004), M["brushed"], bev=0)
    notes = [(0, 4, 2), (2, 7, 1), (3, 9, 2), (5, 5, 3), (6, 11, 1), (7, 2, 1)]
    for st, row, ln in notes:
        x0 = -W / 2 + 0.45 + st * 0.19
        y = -D / 2 + 0.05 + (row + 0.5) * kh
        box((x0 + ln * 0.19 / 2, y, 0.135), (ln * 0.19 - 0.03, kh * 0.78, 0.06), M["regG"], bev=0.02)


def m_partition():
    box((0, 0, 0.01), (1.5, 1.9, 0.02), M["paper"], bev=0.004)
    print_plane("pr", (0, 0, 0.0206), 1.5, 1.9, "ode")
    # grande croche en relief, debout devant la feuille
    hx, hy, hz = 0.32, -0.55, 0.28
    h = sph((hx, hy, hz), 0.2, M["lacq"], scale=(1.35, 0.6, 0.95))
    h.rotation_euler = (0, math.radians(-25), 0)
    sx = hx + 0.22
    cyl((sx, hy, hz + 0.6), 0.035, 1.2, M["lacq"])
    tube("flag", bez_pts((sx, hy, hz + 1.18), (sx + 0.05, hy, hz + 0.9), (sx + 0.38, hy, hz + 0.85), (sx + 0.3, hy, hz + 0.45), 30),
         0.05, M["lacq"], taper=lambda t: 1.0 - 0.6 * t)


def m_mixeur():
    W, D = 1.5, 1.6
    slab("plate", [(-W / 2, -D / 2), (W / 2, -D / 2), (W / 2, D / 2), (-W / 2, D / 2)], 0, 0.14, M["brushed"], bev=0.05)
    for i, pos in enumerate((0.55, 0.25, 0.75)):
        x = -0.45 + i * 0.45
        box((x, -0.05, 0.142), (0.05, 1.2, 0.01), M["dark"], bev=0)
        for t in range(11):
            box((x + 0.1, -0.62 + t * 0.115, 0.142), (0.06 if t % 5 else 0.1, 0.008, 0.004), M["ink"], bev=0)
        fy = -0.62 + pos * 1.15
        box((x, fy, 0.2), (0.24, 0.13, 0.12), M["chrome"], bev=0.03)
        box((x, fy, 0.262), (0.22, 0.012, 0.004), M["dark"], bev=0)
    # VU-mètres à LED en haut
    for i in range(3):
        x = -0.45 + i * 0.45
        for s in range(8):
            lit = s < 3 + i * 2
            m = M["led"] if s < 5 else (M["ledY"] if s < 7 else M["ledR"])
            box((x - 0.14 + s * 0.04, 0.70, 0.148), (0.03, 0.06, 0.01), m if lit else M["dark"], bev=0)


def m_accords():
    W = 1.9
    box((0, 0.12, 0.08), (W + 0.12, 0.95, 0.16), M["lacq"], bev=0.04)
    n = 10
    w = W / n
    lit = {0, 2, 4}            # Do – Mi – Sol
    for i in range(n):
        m = M["keyLit"] if i in lit else M["ivory"]
        z = 0.19 if i in lit else 0.21
        box((-W / 2 + (i + 0.5) * w, -0.05, z), (w * 0.94, 0.7, 0.07), m, bev=0.01)
    has_black = [True, True, False, True, True, True, False]
    for i in range(n - 1):
        if has_black[i % 7]:
            box((-W / 2 + (i + 1) * w, 0.07, 0.27), (w * 0.56, 0.45, 0.08), M["ebony"], bev=0.01)
    # étiquette d'accord lumineuse
    box((0, 0.48, 0.17), (0.5, 0.12, 0.02), M["screen"], bev=0.01)
    for k in range(3):
        box((-0.12 + k * 0.12, 0.48, 0.182), (0.08, 0.06, 0.003), M["lcd"], bev=0)


# ----------------------------------------------------------------------------- chapitres du cours
BRAVURA = str(pathlib.Path(__file__).resolve().parents[2] / "assets" / "Bravura.ttf")


def glyph(ch, c, h, m, depth=0.05, bevel=0.012, rot_z=0.0):
    """Symbole SMuFL (police Bravura, OFL) extrudé, debout face à la caméra, hauteur h, centré en c."""
    font = bpy.data.fonts.load(BRAVURA, check_existing=True)
    bpy.ops.object.text_add(location=(0, 0, 0))
    t = bpy.context.active_object
    t.data.body = ch
    t.data.font = font
    t.data.size = 1.0
    t.data.extrude = depth
    t.data.bevel_depth = bevel
    t.data.bevel_resolution = 4
    t.rotation_euler = (math.radians(90), 0, rot_z)
    bpy.ops.object.convert(target="MESH")
    o = bpy.context.active_object
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=False)
    bpy.ops.object.origin_set(type="ORIGIN_GEOMETRY", center="BOUNDS")
    k = h / max(1e-6, o.dimensions.z)
    o.scale = (k, k, k)
    o.location = c
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    o.data.materials.clear()
    o.data.materials.append(m)
    bpy.ops.object.shade_smooth()
    return o


def staff_v(x0, x1, z0, gap, y=0.06, r=0.008):
    """Portée verticale : cinq fines tiges chromées derrière les symboles."""
    for k in range(5):
        cyl(((x0 + x1) / 2, y, z0 + k * gap), r, x1 - x0, M["chrome"], rot=(0, 90, 0), seg=16)
    for x in (x0, x1):           # montants qui portent la portée
        cyl((x, y, (0.1 + z0 + 4 * gap) / 2), r * 1.6, z0 + 4 * gap - 0.1, M["chrome"], seg=16)


def note(x, z, h, m, kind="quarter", stem=0.72, y=-0.03):
    """Note composée (la police embarquée n'a que les têtes, hampes et crochets) : tête, hampe, crochet."""
    hd = glyph("\uE0A3" if kind == "half" else "\uE0A4", (x, y, z), h, m, depth=0.08)
    w = hd.dimensions.x
    r = max(0.012, h * 0.07)
    sx = x + w / 2 - r
    cyl((sx, y, z + stem / 2), r, stem, m, seg=16)
    if kind == "eighth":
        fl = glyph("\uE240", (0, y, 0), stem * 0.62, m, depth=0.07)
        fl.location = (sx - r + fl.dimensions.x / 2, y, z + stem - fl.dimensions.z / 2)
    return hd


def plinth(w, d=0.5, h=0.1, m=None):
    box((0, 0.05, h / 2), (w, d, h), m or M["lacq"], bev=0.03)


def m_ch_bases():          # clé de sol dorée sur sa portée
    plinth(1.5)
    staff_v(-0.7, 0.7, 0.42, 0.17)
    glyph("\uE050", (0, -0.02, 0.86), 1.55, M["gold"], depth=0.07)


def m_ch_rythme():         # blanche, noire, croche
    plinth(1.9)
    staff_v(-0.9, 0.9, 0.3, 0.17)
    for i, (k, m) in enumerate((("half", M["lacq"]), ("quarter", M["gold"]), ("eighth", M["lacq"]))):
        note(-0.56 + i * 0.56, 0.385 + 0.085 * i, 0.17, m, k, stem=0.6)


def m_ch_mesure():         # chiffrage 4/4 en laiton
    plinth(1.3)
    staff_v(-0.6, 0.6, 0.35, 0.2)
    glyph("\uE084", (0, -0.03, 0.95), 0.42, M["brass"], depth=0.09)
    glyph("\uE084", (0, -0.03, 0.55), 0.42, M["brass"], depth=0.09)


def m_ch_alter():          # dièse laqué rouge et bémol chromé
    plinth(1.5)
    glyph("\uE262", (-0.28, -0.05, 0.7), 1.05, M["red"], depth=0.1)
    glyph("\uE260", (0.36, 0.12, 0.66), 0.95, M["chrome"], depth=0.08)


def m_ch_gammes():         # xylophone : la gamme en lames de bois
    n = 8
    for side in (-1, 1):
        box((0, side * 0.32 + 0.0, 0.05), (1.95, 0.07, 0.1), M["woodd"], bev=0.02)
    for i in range(n):
        L = 0.95 - i * 0.06
        x = -0.84 + i * 0.24
        box((x, 0, 0.14 + 0.0), (0.2, L, 0.07), M["rose"], bev=0.015)
        o = bpy.context.active_object
        o.scale[1] = 1.0
    for k, (x, a) in enumerate(((0.25, 18), (0.6, -14))):
        tube("mallet%d" % k, [(x - 0.1, -0.7, 0.42), (x + 0.05, -0.05, 0.26)], 0.016, M["woodl"])
        sph((x + 0.07, 0.03, 0.25), 0.07, M["cream"])


def m_ch_inter():          # deux notes : un intervalle
    plinth(1.4)
    staff_v(-0.65, 0.65, 0.32, 0.15)
    note(-0.3, 0.395, 0.15, M["lacq"], "quarter", stem=0.55)
    note(0.3, 0.77, 0.15, M["gold"], "quarter", stem=0.55)


def m_ch_harm():           # accord parfait : trois têtes de note superposées (Do – Mi – Sol)
    plinth(1.3)
    staff_v(-0.6, 0.6, 0.32, 0.16)
    hd = None
    for k in range(3):
        hd = glyph("\uE0A4", (0, -0.03, 0.48 + k * 0.16), 0.155, M["gold"] if k == 1 else M["lacq"], depth=0.09)
    w = hd.dimensions.x
    cyl((w / 2 - 0.013, -0.03, 0.48 + 0.5), 0.013, 1.0, M["lacq"], seg=16)


def m_ch_nuances():        # mezzo-forte et soufflet de crescendo
    plinth(1.8)
    glyph("\uE52D", (-0.4, -0.03, 0.5), 0.7, M["lacq"], depth=0.09)
    for sgn in (-1, 1):
        tube("hp%d" % sgn, [(0.12, -0.02, 0.5), (0.85, -0.02, 0.5 + sgn * 0.22)], 0.022, M["chrome"])


def _pill(name, cx, cz, hy, hz, depth, m, n=2.8, dome=0.0, side=1, flare=0.06, bev=0.04, seg=6):
    """prisme à section en superellipse (plan y-z), épaisseur en x ; face extérieure (côté `side`) bombée"""
    ring = []
    for k in range(72):
        t = 2 * math.pi * k / 72
        c, s_ = math.cos(t), math.sin(t)
        z = math.copysign(abs(s_) ** (2 / n), s_) * hz
        y = math.copysign(abs(c) ** (2 / n), c) * hy * (1 + flare * (-z / hz))   # un peu plus large en bas
        ring.append((y, z))
    vs, fs = [], []
    for sgn in (-1, 1):
        for y, z in ring:
            vs.append((sgn * depth / 2, y, z))
    N = len(ring)
    for k in range(N):
        fs.append((k, (k + 1) % N, N + (k + 1) % N, N + k))
    vs.append((-depth / 2 - (dome if side < 0 else 0), 0, 0))
    vs.append((depth / 2 + (dome if side > 0 else 0), 0, 0))
    c0, c1 = len(vs) - 2, len(vs) - 1
    for k in range(N):
        fs.append(((k + 1) % N, k, c0))
        fs.append((N + k, N + (k + 1) % N, c1))
    me = bpy.data.meshes.new(name)
    me.from_pydata(vs, [], fs)
    me.update()
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    o.location = (cx, 0, cz)
    md = o.modifiers.new("b", "BEVEL")
    md.width = bev
    md.segments = seg
    md.limit_method = "ANGLE"
    md.angle_limit = math.radians(40)
    for pl in me.polygons:
        pl.use_smooth = True
    o.modifiers.new("w", "WEIGHTED_NORMAL")
    me.materials.append(m)
    return o


def knit_mat(name, color, scale=420.0, strength=0.35):
    """maille tricotée : deux trames d'ondes croisées (coordonnées objet) → relief et légère variation de teinte"""
    m = mat(name, color, rough=0.92)
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    w1 = nt.nodes.new("ShaderNodeTexWave")
    w2 = nt.nodes.new("ShaderNodeTexWave")
    w2.bands_direction = "Y"
    w1.bands_direction = "Z"
    for w in (w1, w2):
        w.inputs["Scale"].default_value = scale
        w.inputs["Distortion"].default_value = 0.6
        w.inputs["Detail"].default_value = 1.0
        nt.links.new(tc.outputs["Object"], w.inputs["Vector"])
    mul = nt.nodes.new("ShaderNodeMath")
    mul.operation = "MULTIPLY"
    nt.links.new(w1.outputs["Fac"], mul.inputs[0])
    nt.links.new(w2.outputs["Fac"], mul.inputs[1])
    bp = nt.nodes.new("ShaderNodeBump")
    bp.inputs["Strength"].default_value = strength
    bp.inputs["Distance"].default_value = 0.01
    nt.links.new(mul.outputs[0], bp.inputs["Height"])
    nt.links.new(bp.outputs["Normal"], b.inputs["Normal"])
    mix = nt.nodes.new("ShaderNodeMixRGB")
    mix.inputs["Color1"].default_value = (*[c * 0.62 for c in color], 1)
    mix.inputs["Color2"].default_value = (*color, 1)
    nt.links.new(mul.outputs[0], mix.inputs["Fac"])
    nt.links.new(mix.outputs[0], b.inputs["Base Color"])
    return m


def _about_y(objs, pivot, ang):
    """fait pivoter des objets autour d'un axe y passant par `pivot` (angle en degrés)"""
    a = math.radians(ang)
    for o in objs:
        x, y, z = o.location
        dx, dz = x - pivot[0], z - pivot[2]
        o.location = (pivot[0] + dx * math.cos(a) + dz * math.sin(a), y, pivot[2] - dx * math.sin(a) + dz * math.cos(a))
        o.rotation_euler[1] += a


_KNIT = {}


def knit_images(n=512, cells=16):
    """tuile de maille tricotée (points en V, fils bicolores) : hauteur/teinte (R, G) + normales, générées en numpy"""
    if _KNIT:
        return _KNIT["h"], _KNIT["n"]
    import numpy as np
    v, u = np.mgrid[0:n, 0:n].astype(np.float32) / n * cells
    cu, cv = u % 1.0, v % 1.0
    row = np.floor(v).astype(np.int32)
    h = np.zeros((n, n), np.float32)
    tint = np.zeros((n, n), np.float32)
    for cx, ang in ((0.28, 38.0), (0.72, -38.0)):           # deux jambes du point en V
        a = math.radians(ang)
        dx, dy = cu - cx, cv - 0.5
        along = dx * math.sin(a) + dy * math.cos(a)
        across = dx * math.cos(a) - dy * math.sin(a)
        r2 = (along / 0.34) ** 2 + (across / 0.16) ** 2
        lobe = np.sqrt(np.clip(1 - r2, 0, 1))
        fib = 0.82 + 0.18 * np.sin(across * 90.0)            # fibres du fil
        h = np.maximum(h, lobe * fib)
        tint = np.where(lobe > 0.05, ((row + (1 if ang > 0 else 0)) % 2) * 0.6 + 0.4 * np.sin(along * 20) ** 2, tint)
    gy, gx = np.gradient(h)
    st = 6.0
    nx, ny, nz = -gx * st * n / cells / 4, -gy * st * n / cells / 4, np.ones_like(h)
    ln = np.sqrt(nx * nx + ny * ny + nz * nz)
    def mk(name, r, g, b, noncolor):
        img = bpy.data.images.new(name, n, n, alpha=False, float_buffer=False)
        if noncolor:
            img.colorspace_settings.name = "Non-Color"
        px = np.stack([r, g, b, np.ones_like(r)], -1).astype(np.float32)
        img.pixels.foreach_set(px.ravel())
        img.pack()
        return img
    _KNIT["h"] = mk("knit_h", h, tint, np.zeros_like(h), True)
    _KNIT["n"] = mk("knit_n", nx / ln * 0.5 + 0.5, ny / ln * 0.5 + 0.5, nz / ln * 0.5 + 0.5, True)
    return _KNIT["h"], _KNIT["n"]


def knit_pbr(name, color, light, scale=(90.0, 18.0)):
    """maille PBR sur UV : couleur (creux sombres, fils clairs), rugosité et normales tirées de la tuile"""
    hi, ni = knit_images()
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (scale[0], scale[1], 1)
    nt.links.new(tc.outputs["UV"], mp.inputs["Vector"])
    th, tn = nt.nodes.new("ShaderNodeTexImage"), nt.nodes.new("ShaderNodeTexImage")
    th.image, tn.image = hi, ni
    for t in (th, tn):
        nt.links.new(mp.outputs["Vector"], t.inputs["Vector"])
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(th.outputs["Color"], sep.inputs["Color"])
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (*[c * 0.25 for c in color], 1)
    ramp.color_ramp.elements[1].position = 0.55
    ramp.color_ramp.elements[1].color = (*color, 1)
    nt.links.new(sep.outputs["Red"], ramp.inputs[0])
    mix = nt.nodes.new("ShaderNodeMix")          # fils clairs mêlés aux fils de couleur
    mix.data_type = "RGBA"
    fm = nt.nodes.new("ShaderNodeMath")
    fm.operation = "MULTIPLY"
    fm.inputs[1].default_value = 0.35
    nt.links.new(sep.outputs["Green"], fm.inputs[0])
    nt.links.new(fm.outputs[0], mix.inputs["Factor"])
    nt.links.new(ramp.outputs["Color"], mix.inputs[6])
    mix.inputs[7].default_value = (*light, 1)
    nt.links.new(mix.outputs[2], b.inputs["Base Color"])
    rr = nt.nodes.new("ShaderNodeMapRange")
    rr.inputs["To Min"].default_value = 0.95
    rr.inputs["To Max"].default_value = 0.72
    nt.links.new(sep.outputs["Red"], rr.inputs["Value"])
    nt.links.new(rr.outputs["Result"], b.inputs["Roughness"])
    b.inputs["Sheen Weight"].default_value = 0.25
    b.inputs["Sheen Tint"].default_value = (*light, 1)
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nm.inputs["Strength"].default_value = 1.2
    nt.links.new(tn.outputs["Color"], nm.inputs["Color"])
    nt.links.new(nm.outputs["Normal"], b.inputs["Normal"])
    return m


def alu_pbr(name, color):
    """aluminium anodisé microbillé : métal, rugosité variable, micro-relief en normales"""
    m = mat(name, color, metal=1.0, rough=0.3)
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    nz = nt.nodes.new("ShaderNodeTexNoise")
    nz.inputs["Scale"].default_value = 18.0
    nz.inputs["Detail"].default_value = 4
    rr = nt.nodes.new("ShaderNodeMapRange")
    rr.inputs["To Min"].default_value = 0.26
    rr.inputs["To Max"].default_value = 0.36
    nt.links.new(nz.outputs["Fac"], rr.inputs["Value"])
    nt.links.new(rr.outputs["Result"], b.inputs["Roughness"])
    gr = nt.nodes.new("ShaderNodeTexNoise")
    gr.inputs["Scale"].default_value = 2200.0
    bp = nt.nodes.new("ShaderNodeBump")
    bp.inputs["Strength"].default_value = 0.05
    bp.inputs["Distance"].default_value = 0.002
    nt.links.new(gr.outputs["Fac"], bp.inputs["Height"])
    nt.links.new(bp.outputs["Normal"], b.inputs["Normal"])
    return m


def rubber_pbr(name, color):
    m = mat(name, color, rough=0.55)
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    gr = nt.nodes.new("ShaderNodeTexNoise")
    gr.inputs["Scale"].default_value = 900.0
    bp = nt.nodes.new("ShaderNodeBump")
    bp.inputs["Strength"].default_value = 0.08
    bp.inputs["Distance"].default_value = 0.002
    nt.links.new(gr.outputs["Fac"], bp.inputs["Height"])
    nt.links.new(bp.outputs["Normal"], b.inputs["Normal"])
    b.inputs["Coat Weight"].default_value = 0.15
    b.inputs["Coat Roughness"].default_value = 0.4
    return m


def cushion_ring(name, cx, cz, side, m, hy=0.40, hz=0.42, iy=0.17, iz=0.25, depth=0.28, NT=96, NP=40):
    """coussin en anneau : section arrondie entre un contour en superellipse et une ouverture ovale ; UV le long de l'anneau"""
    def se(t, a, b, n, flare=0.0):
        c, s_ = math.cos(t), math.sin(t)
        z = math.copysign(abs(s_) ** (2 / n), s_) * b
        y = math.copysign(abs(c) ** (2 / n), c) * a * (1 + flare * (-z / b))
        return y, z
    vs, uv_grid, fs = [], [], []
    for i in range(NT):
        t = 2 * math.pi * i / NT
        oy, oz = se(t, hy, hz, 3.0, 0.04)
        iy_, iz_ = se(t, iy, iz, 2.2)
        for k in range(NP):
            ph = 2 * math.pi * k / NP
            c, s_ = math.cos(ph), math.sin(ph)
            cr = math.copysign(abs(c) ** (2 / 2.6), c)
            sr = math.copysign(abs(s_) ** (2 / 2.6), s_)
            f = 0.5 + 0.5 * cr
            # face côté oreille plus bombée que la face collée à la coque
            x = sr * depth / 2 * (1.0 if sr * side < 0 else 0.85)
            vs.append((cx + x, iy_ + (oy - iy_) * f, cz + iz_ + (oz - iz_) * f))
    for i in range(NT):
        for k in range(NP):
            a, b2 = i * NP + k, ((i + 1) % NT) * NP + k
            c2, d = ((i + 1) % NT) * NP + (k + 1) % NP, i * NP + (k + 1) % NP
            fs.append((a, b2, c2, d) if side > 0 else (a, d, c2, b2))
    me = bpy.data.meshes.new(name)
    me.from_pydata(vs, [], fs)
    uvl = me.uv_layers.new(name="UVMap")
    for pl in me.polygons:
        pl.use_smooth = True
        for li in pl.loop_indices:
            vi = me.loops[li].vertex_index
            i, k = divmod(vi, NP)
            uu, vv = i / NT, k / NP
            uvl.data[li].uv = (uu, vv)
    # couture : corrige les UV qui bouclent (dernière rangée → 1.0)
    for pl in me.polygons:
        us = [uvl.data[li].uv[0] for li in pl.loop_indices]
        vs2 = [uvl.data[li].uv[1] for li in pl.loop_indices]
        if max(us) - min(us) > 0.5:
            for li in pl.loop_indices:
                if uvl.data[li].uv[0] < 0.5:
                    uvl.data[li].uv[0] += 1.0
        if max(vs2) - min(vs2) > 0.5:
            for li in pl.loop_indices:
                if uvl.data[li].uv[1] < 0.5:
                    uvl.data[li].uv[1] += 1.0
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    o.modifiers.new("sub", "SUBSURF").levels = 1
    me.materials.append(m)
    return o


def m_ch_oreille():        # casque circum-auriculaire bleu ciel, aux cotes du plan (1 unité = 100 mm), sans logo
    alu = alu_pbr("alu", (0.50, 0.66, 0.78))
    knit = knit_pbr("knit", (0.28, 0.52, 0.74), (0.86, 0.92, 0.96), scale=(15.0, 3.2))
    knitB = knit_pbr("knitB", (0.28, 0.52, 0.74), (0.86, 0.92, 0.96), scale=(22.0, 1.4))
    knitD = knit_mat("knitD", (0.13, 0.18, 0.22), scale=160.0, strength=0.8)
    rub = rubber_pbr("rubber", (0.30, 0.40, 0.47))
    inner = mat("inner", (0.10, 0.13, 0.15), rough=0.9)
    HX, HZ = 0.80, 0.93           # charnières (haut des coques), d'après la vue de face
    TILT = 20                     # les coques au repos rentrent vers le bas
    for sx in (-1, 1):
        objs = []
        cz = HZ - 0.47            # centre de la coque (hauteur 87 mm, profondeur 84 mm)
        objs.append(_pill("cup%d" % sx, sx * (HX + 0.02), cz, 0.42, 0.44, 0.18, alu, n=3.0, dome=0.06, side=sx, flare=0.04, bev=0.085, seg=10))
        # coussin épais (28 mm) en anneau, ouverture ovale profonde ; au fond, la maille ajourée
        objs.append(cushion_ring("cush%d" % sx, sx * (HX - 0.205), cz, sx, knit))
        objs.append(_pill("rec%d" % sx, sx * (HX - 0.085), cz, 0.19, 0.27, 0.02, knitD, n=2.2, side=-sx, flare=0.0, bev=0.006, seg=2))
        # micro-perforations (fentes) en haut et en bas de la coque
        objs.append(box((sx * (HX + 0.02), -0.02, cz - 0.455), (0.03, 0.07, 0.02), inner, bev=0.008))
        if sx > 0:   # dessus de la coque droite : couronne (avant), bouton oblong (arrière), fentes de micro aux extrémités
            top = cz + 0.44
            capW = mat("capW", (0.93, 0.94, 0.95), rough=0.22, coat=0.6)
            objs.append(cyl((HX + 0.02, -0.21, top + 0.01), 0.09, 0.02, inner, seg=64))              # gorge
            objs.append(cyl((HX + 0.02, -0.21, top + 0.035), 0.078, 0.05, alu, seg=96, bev=0.006))  # jupe
            for k in range(48):                                                                   # crans fins
                a = math.radians(k * 7.5)
                r = 0.079
                objs.append(box((HX + 0.02 + r * math.cos(a), -0.21 + r * math.sin(a), top + 0.035), (0.005, 0.005, 0.044), alu, bev=0))
            objs.append(_pill("crowncap", 0, 0, 0.062, 0.062, 0.012, capW, n=2.0, dome=0.006, side=1, flare=0.0, bev=0.004, seg=3))
            cc = objs[-1]
            cc.rotation_euler = (0, math.radians(-90), 0)
            cc.location = (HX + 0.02, -0.21, top + 0.064)
            # bouton oblong en relief dans sa gorge
            g = _pill("btnGroove", 0, 0, 0.042, 0.085, 0.02, inner, n=2.0, side=1, flare=0.0, bev=0.006, seg=3)
            g.rotation_euler = (0, math.radians(-90), 0)
            g.location = (HX + 0.02, 0.19, top + 0.005)
            bt = _pill("btn", 0, 0, 0.035, 0.078, 0.035, alu, n=2.0, dome=0.008, side=1, flare=0.0, bev=0.012, seg=4)
            bt.rotation_euler = (0, math.radians(-90), 0)
            bt.location = (HX + 0.02, 0.19, top + 0.02)
            objs += [g, bt]
        for yy in (-0.30, 0.30):     # fentes de micro sur le dessus
            sl = _pill("mic", 0, 0, 0.012, 0.03, 0.02, inner, n=2.0, side=1, flare=0.0, bev=0.004, seg=2)
            sl.rotation_euler = (0, math.radians(-90), 0)
            sl.location = (sx * (HX + 0.02), yy, cz + 0.425)
            objs.append(sl)
        # rotule et tige en acier
        objs.append(torus((sx * (HX + 0.02), 0, HZ - 0.03), 0.045, 0.012, alu))          # logement de la tige
        objs.append(cyl((sx * (HX + 0.02), 0, HZ - 0.035), 0.04, 0.02, inner, seg=32))
        objs.append(cyl((sx * (HX + 0.02), 0, HZ + 0.005), 0.024, 0.08, M["chrome"], seg=32))
        _about_y(objs, (sx * HX, 0, HZ), sx * TILT)
        cyl((sx * HX, 0, HZ + 0.06), 0.028, 0.11, M["chrome"], seg=24)
        cyl((sx * HX, 0, HZ + 0.125), 0.05, 0.03, rub, seg=32)
    # arceau : superellipse (largeur hors tout 168,6 mm, hauteur 187,3 mm), fourche en Y de 40 mm
    # arceau : superellipse (largeur hors tout 168,6 mm, hauteur 187,3 mm), fourche en Y de 40 mm
    R, C, V, n = HX + 0.02, HZ + 0.12, 1.873 - (HZ + 0.12) - 0.03, 1.85
    def P(t):
        c, s_ = math.cos(math.radians(t)), math.sin(math.radians(t))
        return math.copysign(abs(c) ** (2 / n), c) * R, C + abs(s_) ** (2 / n) * V
    def off(t):
        u = min(t, 180 - t)
        k = max(0.0, min(1.0, (u - 2) / 16))
        return 0.20 * (k * k * (3 - 2 * k))
    for sg in (-1, 1):
        pts = []
        for t in range(0, 181, 1):
            x, z = P(t)
            pts.append((x, sg * off(t), z))
        tube("rail%d" % sg, pts, 0.032, rub)
    vs, fs = [], []
    ts = list(range(10, 171, 2))
    for i, t in enumerate(ts):
        x, z = P(t)
        w = max(0.0, off(t) - 0.01)
        k = 0.99
        vs += [(x * k, -w, C + (z - C) * k), (x * k, w, C + (z - C) * k)]
        if i:
            jj = 2 * i
            fs.append((jj - 2, jj - 1, jj + 1, jj))
    me = bpy.data.meshes.new("canopy")
    me.from_pydata(vs, [], fs)
    uvl = me.uv_layers.new(name="UVMap")
    for pl in me.polygons:
        for li in pl.loop_indices:
            vi = me.loops[li].vertex_index
            uvl.data[li].uv = ((vi // 2) / max(1, len(ts) - 1), vi % 2)
    o = bpy.data.objects.new("canopy", me)
    bpy.context.scene.collection.objects.link(o)
    sd = o.modifiers.new("s", "SOLIDIFY")
    sd.thickness = 0.035
    sd.offset = 0.0
    for pl in me.polygons:
        pl.use_smooth = True
    me.materials.append(knitB)

BUILDERS = {
    "edu": m_edu, "studio": m_studio, "comp": m_comp,
    "cours": m_cours, "exercices": m_exercices, "outils": m_outils, "partitions": m_partitions, "glossaire": m_glossaire,
    "instruments": I.m_grand, "pedalier": m_pedalier, "enregistreur": I.m_mic, "boite": I.m_drummachine, "console": m_console,
    "pistes": m_pistes, "pianoroll": m_pianoroll, "partition": m_partition, "mixeur": m_mixeur, "accords": m_accords,
    "ch_bases": m_ch_bases, "ch_rythme": m_ch_rythme, "ch_mesure": m_ch_mesure, "ch_alter": m_ch_alter,
    "ch_gammes": m_ch_gammes, "ch_inter": m_ch_inter, "ch_harm": m_ch_harm, "ch_nuances": m_ch_nuances,
    "ch_oreille": m_ch_oreille,
}
# angle de vue (azimut, élévation)
VIEW = {
    "edu": (24, 22), "studio": (26, 14), "comp": (24, 38),
    "cours": (0, 48), "exercices": (24, 12), "outils": (24, 10), "partitions": (8, 52), "glossaire": (40, 12),
    "instruments": (20, 24), "pedalier": (22, 36), "enregistreur": (20, 18), "boite": (18, 38), "console": (14, 40),
    "pistes": (14, 44), "pianoroll": (16, 44), "partition": (14, 34), "mixeur": (12, 44), "accords": (10, 40),
    "ch_bases": (18, 10), "ch_rythme": (16, 10), "ch_mesure": (18, 10), "ch_alter": (20, 12), "ch_gammes": (14, 40),
    "ch_inter": (18, 10), "ch_harm": (18, 10), "ch_nuances": (16, 12), "ch_oreille": (22, 30),
}
EXPOSURE = {"ch_oreille": -0.3, "partitions": 0.0, "partition": 0.05, "cours": 0.1, "exercices": 0.15}
ACCENT = {
    "edu": (0.3, 0.6, 1.0), "studio": (0.3, 1.0, 0.6), "comp": (1.0, 0.35, 0.5),
}


def render(name, out, size, samples):
    sc = I.reset()
    sc.render.resolution_x = sc.render.resolution_y = size
    sc.cycles.samples = samples
    I.mats()
    xmats()
    BUILDERS[name]()
    if not bpy.data.objects.get("root"):
        I.parent_all()
    I.ground_to_floor()
    I.studio(ACCENT.get(name, (1.0, 0.6, 0.3)))
    sc.render.film_transparent = True
    # sol « attrape-ombres » : ombres de contact réelles conservées dans le PNG transparent
    bpy.ops.mesh.primitive_plane_add(size=60, location=(0, 0, 0))
    fl = bpy.context.active_object
    fl.name = "floor"
    fl.is_shadow_catcher = True
    sc.cycles.use_denoising = True
    sc.cycles.max_bounces = 10
    sc.cycles.glossy_bounces = 6
    sc.view_settings.view_transform = "AgX" if "AgX" in [i.identifier for i in sc.view_settings.bl_rna.properties["view_transform"].enum_items] else "Standard"
    try:
        sc.view_settings.look = "AgX - Medium High Contrast"
    except Exception:
        pass
    sc.view_settings.exposure = EXPOSURE.get(name, 0.35)   # modèles plus lumineux sur les tuiles en verre sombre
    az, el = VIEW.get(name, (20, 24))
    I.fit_camera(az, el, lens=70, margin=1.06, persp=True)
    sc.render.filepath = os.path.join(out, name + ".png")
    bpy.ops.render.render(write_still=True)


def main():
    argv = sys.argv
    argv = argv[argv.index("--") + 1:] if "--" in argv else argv[1:]
    out = argv[0] if argv else "out"
    size = int(argv[1]) if len(argv) > 1 else 384
    samples = int(argv[2]) if len(argv) > 2 else 64
    names = argv[3:] or ORDER
    os.makedirs(out, exist_ok=True)
    for n in names:
        render(n, out, size, samples)
        print("rendu :", n, flush=True)


if __name__ == "__main__":
    main()
