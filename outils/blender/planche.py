# Planche de contrôle : rend chaque arme d'un .blend produit par armes.py (Cycles, processeur). python planche.py <fichier.blend> <dossier> [id,id] [--gauche]
import math
import sys

import bpy

bpy.ops.wm.open_mainfile(filepath=sys.argv[1])
sc = bpy.context.scene
G = {}
COTE = -1 if '--gauche' in sys.argv else 1
for o in sc.objects:
    if o.type == 'MESH':
        G.setdefault(o.name.replace('_details', '').rsplit('_', 1)[0], []).append(o)
        o.hide_render = True
        o.location = (0, 0, 0)
sc.render.engine = 'CYCLES'
sc.cycles.samples = 24
sc.cycles.use_denoising = False
sc.render.resolution_x, sc.render.resolution_y = 1100, 400
sc.view_settings.view_transform = 'Standard'
w = bpy.data.worlds.new('w')
sc.world = w
w.use_nodes = True
w.node_tree.nodes['Background'].inputs[0].default_value = (0.75, 0.8, 0.9, 1)
w.node_tree.nodes['Background'].inputs[1].default_value = 0.9
for r, e in (((0.8, 0.2, 0.9), 4.0), ((1.2, 0.3, -2.0), 1.5)):
    l = bpy.data.lights.new('l', 'SUN')
    l.energy = e
    o = bpy.data.objects.new('l', l)
    o.rotation_euler = r
    sc.collection.objects.link(o)
cam = bpy.data.objects.new('c', bpy.data.cameras.new('c'))
cam.data.type = 'ORTHO'
cam.data.clip_end = 1e5
cam.data.clip_start = 0.1
sc.collection.objects.link(cam)
sc.camera = cam
for nom, L in G.items():
    if len(sys.argv) > 3 and nom not in sys.argv[3].split(','):
        continue
    P = [v.co for o in L for v in o.data.vertices]
    a, b = [min(p[i] for p in P) for i in range(3)], [max(p[i] for p in P) for i in range(3)]
    for o in L:
        o.hide_render = False
    cam.data.ortho_scale = max((b[1] - a[1]) * 1.06, (b[2] - a[2]) * 3.0)
    cam.location = (3000 * COTE, (a[1] + b[1]) / 2 - 500, (a[2] + b[2]) / 2 + 700)
    cam.rotation_euler = (math.radians(90 - 13), 0, math.radians(90 - 9.4) if COTE > 0 else math.radians(-90 + 9.4))
    sc.render.filepath = sys.argv[2] + '/' + nom + '.png'
    bpy.ops.render.render(write_still=True)
    for o in L:
        o.hide_render = True
