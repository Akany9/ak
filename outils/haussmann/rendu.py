"""python3 rendu.py <fichier.blend> <image de sortie> <caméra> [largeur hauteur échantillons]
Les caméras « Plan … » donnent des dessins géométraux ; les matières coupées y sont pochées en noir."""
import sys, bpy
blend, sortie, cam = sys.argv[1:4]; l, h, n = (list(map(int, sys.argv[4:])) + [1400, 1800, 96][len(sys.argv) - 4:])[:3]
bpy.ops.wm.open_mainfile(filepath=blend); sc = bpy.context.scene; sc.camera = bpy.data.objects[cam]
sc.render.resolution_x, sc.render.resolution_y, sc.cycles.samples = l, h, n; sc.render.filepath = sortie; sc.render.image_settings.file_format = 'PNG' if sortie.endswith('png') else 'JPEG'; sc.render.image_settings.quality = 92
if cam == 'Rue': bpy.data.collections['09 Mitoyens'].hide_render = False
if cam.startswith('Plan'):
    m = bpy.data.materials.new('Géométral'); m.use_nodes = True; t = m.node_tree; N = t.nodes; N.clear(); A = N.new
    g, ao, e, k, s, o = A('ShaderNodeNewGeometry'), A('ShaderNodeAmbientOcclusion'), A('ShaderNodeEmission'), A('ShaderNodeEmission'), A('ShaderNodeMixShader'), A('ShaderNodeOutputMaterial')
    ao.inputs['Distance'].default_value = .5; ao.samples = 8; k.inputs[0].default_value = (.02, .02, .025, 1)
    for a, b in ((ao.outputs['Color'], e.inputs[0]), (g.outputs['Backfacing'], s.inputs[0]), (e.outputs[0], s.inputs[1]), (k.outputs[0], s.inputs[2]), (s.outputs[0], o.inputs[0])): t.links.new(a, b)
    sc.view_layers[0].material_override = m; sc.view_settings.view_transform = 'Standard'; sc.view_settings.look = 'None'
    w = sc.world.node_tree.nodes['Background']; sc.world.node_tree.links.remove(w.inputs[0].links[0]); w.inputs[0].default_value = (.86, .87, .88, 1); w.inputs[1].default_value = 1
    c = sc.camera.data
    if cam == 'Plan etage': c.clip_start = 40 - 8.25
    if cam != 'Plan coupe': bpy.data.collections['08 Rue'].hide_render = True
bpy.ops.render.render(write_still=True)
