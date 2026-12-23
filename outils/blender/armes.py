# Fabrique les armes dans Blender et les range pour le moteur (assets/armes/armes.wrar), avec matières PBR, occlusion, usure des arêtes et trois niveaux de détail.
#   blender -b -P outils/blender/armes.py -- [--sortie assets/armes/armes.wrar] [--blend armes.blend] [--planche dossier] [--graw <racine data de Ghost Recon> --sortie-graw assets/armes/armes_graw.wrar] [--seules id,id] [--processus 4]
# Matières photographiées (CC0) : outils/blender/photos.sh <dossier>, puis variable ARMES_PHOTOS=<dossier> ; sans elles, matières calculées. En tête de fichier, par couche : métal + 2 × genre (formes.GENRE).
# Outil hors ligne : le jeu ne lit que le fichier produit.
import os
import pickle
import struct
import subprocess
import sys
import tempfile

import bpy
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import arsenal  # noqa: E402
import formes  # noqa: E402
import matieres  # noqa: E402

NIVEAUX = (1.0, 0.2, 0.045)
POINTS = ('bouche', 'ejection', 'chargeur', 'levier', 'lunette', 'anneau_av', 'anneau_ar', 'tuyere')


def option(nom, defaut=None):
    a = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
    return a[a.index(nom) + 1] if nom in a else defaut


def octaedre(n):
    n = n / np.maximum(1e-9, np.abs(n).sum(1, keepdims=True))
    b = n[:, 2] < 0
    s = np.where(n[:, :2] >= 0, 1.0, -1.0)
    p = n[:, :2].copy()
    p[b] = ((1 - np.abs(n[:, 1::-1])) * s)[b]
    return np.rint(np.clip(p, -1, 1) * 127).astype(np.int8)


def emballer(S, I, taille):
    """15 octets de données par sommet : position 3 × 16 bits, normale 2 × 8, uv 2 × demi, occlusion, usure, couche ; un octet de bourrage."""
    n = len(S)
    r = np.zeros(n, [('p', '<i2', 3), ('n', 'i1', 2), ('uv', '<f2', 2), ('a', 'u1', 4)])
    r['p'] = np.rint(np.clip(S[:, :3] / taille, -1, 1) * 32767)
    r['n'] = octaedre(S[:, 3:6])
    r['uv'] = S[:, 6:8]
    r['a'][:, :2] = np.rint(np.clip(S[:, 8:10], 0, 1) * 255)
    r['a'][:, 2] = S[:, 10]
    assert n < 65536
    return struct.pack('<2I', n, len(I)) + r.tobytes() + I.astype('<u2').tobytes() + (b'\0\0' if len(I) % 2 else b'')


def bloc_arme(ident, points, course, verrou, parties):
    """parties : pour corps, chargeur, culasse : liste de NIVEAUX (sommets, triangles) ou None."""
    taille = max(float(np.abs(S[:, :3]).max()) for p in parties if p for S, _ in p) + 1e-4
    b = struct.pack('<24s2f2I', ident.encode(), taille, course / 1000, verrou, sum(1 << i for i, p in enumerate(parties) if p))
    for n in POINTS:
        x, y, z = points.get(n, (0, 0, 0))
        b += struct.pack('<3f', -x / 1000, y / 1000, z / 1000)
    for p in parties:
        for S, I in p or ():
            b += emballer(S, I, taille)
    return b


def ecrire(chemin, taille, couches, tex, armes):
    os.makedirs(os.path.dirname(chemin) or '.', exist_ok=True)
    with open(chemin, 'wb') as f:
        f.write(struct.pack('<4s6I', b'WRAR', 1, taille, len(couches), len(tex[0]), len(tex[1]), len(armes)) + struct.pack('<%df' % len(couches), *[c[3] + 2 * (c[4] if len(c) > 4 else 5) for c in couches]))
        for t in tex:
            f.write(t)
        for a in armes:
            f.write(a)
    print(chemin, os.path.getsize(chemin) // 1024, 'Ko')


def user(t, bs, genre):
    """Usure des arêtes dans Blender, même principe que fs_arme.sc : arête convexe × écaillage photographié → matière mise à nu."""
    if 'usure_0' not in bpy.data.images:
        im = bpy.data.images.new('usure_0', matieres.N, matieres.N)
        im.colorspace_settings.name = 'Non-Color'
        c = matieres.usure()
        im.pixels.foreach_set(np.concatenate([c, np.ones(c.shape[:2] + (1,))], -1).astype(np.float32).ravel())
        im.pack()
    N, L = t.nodes.new, t.links.new
    x, sep, geo, ar, ad, ra, mc, mr, mm = N('ShaderNodeTexImage'), N('ShaderNodeSeparateColor'), N('ShaderNodeNewGeometry'), N('ShaderNodeMapRange'), N('ShaderNodeMath'), N('ShaderNodeMapRange'), N('ShaderNodeMix'), N('ShaderNodeMix'), N('ShaderNodeMix')
    x.image = bpy.data.images['usure_0']
    L(x.outputs[0], sep.inputs[0])
    L(geo.outputs['Pointiness'], ar.inputs[0])
    ar.inputs[1].default_value, ar.inputs[2].default_value = 0.51, 0.58
    ad.operation = 'MULTIPLY_ADD'                                 # arête × (0,45 + écailles) + rayures
    ad2 = N('ShaderNodeMath')
    ad2.operation = 'MULTIPLY_ADD'
    ad2.inputs[1].default_value, ad2.inputs[2].default_value = 0.9, 0.35
    L(sep.outputs[1], ad2.inputs[0])
    L(ar.outputs[0], ad.inputs[0])
    L(ad2.outputs[0], ad.inputs[1])
    L(sep.outputs[0], ad.inputs[2])
    L(ad.outputs[0], ra.inputs[0])
    ra.inputs[1].default_value, ra.inputs[2].default_value, ra.inputs[4].default_value = 0.42, 0.95, {0: 0.75, 2: 0.45, 3: 0.85, 4: 0.3}[genre]
    nu = {0: (0.42, 0.41, 0.39, 1), 2: (0.36, 0.22, 0.12, 1), 3: (0.16, 0.16, 0.16, 1), 4: (0.2, 0.19, 0.18, 1)}[genre]
    mc.data_type = 'RGBA'
    for n, e, v in ((mc, 'Base Color', nu), (mr, 'Roughness', 0.34 if genre in (0, 3) else 0.7), (mm, 'Metallic', 1.0 if genre in (0, 3) else 0.0)):
        i = 6 if n is mc else 2
        L(ra.outputs[0], n.inputs[0])
        s = bs.inputs[e]
        if s.links:
            L(s.links[0].from_socket, n.inputs[i])
        else:
            n.inputs[i].default_value = s.default_value
        n.inputs[i + 1].default_value = v
        L(n.outputs[2 if n is mc else 0], s)


def materiaux(couches, dossier):
    """Mêmes images dans Blender : une matière par nom."""
    r = []
    for nom, (c, n, ru, me, _) in zip(formes.MATIERES, couches):
        m = bpy.data.materials.new(nom)
        m.use_nodes = True
        t = m.node_tree
        bs = next(x for x in t.nodes if x.type == 'BSDF_PRINCIPLED')
        for k, (img, srgb) in enumerate(((c, True), (np.concatenate([n, np.sqrt(np.clip(1 - ((n * 2 - 1) ** 2).sum(-1, keepdims=True), 0, 1)) * 0.5 + 0.5], -1), False), (np.repeat(ru[..., None], 3, -1), False))):
            im = bpy.data.images.new('%s_%d' % (nom, k), matieres.N, matieres.N)
            im.colorspace_settings.name = 'sRGB' if srgb else 'Non-Color'
            im.pixels.foreach_set(np.concatenate([img, np.ones(img.shape[:2] + (1,))], -1).astype(np.float32).ravel())
            im.pack()
            x = t.nodes.new('ShaderNodeTexImage')
            x.image = im
            if k == 1:
                nm = t.nodes.new('ShaderNodeNormalMap')
                t.links.new(x.outputs[0], nm.inputs['Color'])
                t.links.new(nm.outputs[0], bs.inputs['Normal'])
            else:
                t.links.new(x.outputs[0], bs.inputs['Base Color' if k == 0 else 'Roughness'])
        bs.inputs['Metallic'].default_value = float(me)
        if formes.GENRE.get(nom, 5) in (0, 2, 3, 4):
            user(t, bs, formes.GENRE[nom])
        r.append(m)
    return r


def uv_boite(me):
    uv = me.uv_layers.new(name='UV')
    for p in me.polygons:
        ax = max(range(3), key=lambda k: abs(p.normal[k]))
        tuile = formes.TUILE.get(formes.MATIERES[p.material_index], 250.0)
        for i in p.loop_indices:
            c = me.vertices[me.loops[i].vertex_index].co
            uv.data[i].uv = (c.y / tuile, c.z / tuile) if ax == 0 else (c.x / tuile, c.z / tuile) if ax == 1 else (c.y / tuile, c.x / tuile)


def paralleles(armes, n):
    """Répartit occlusion, simplification et emballage sur n processus Blender ; rend les blocs dans l'ordre."""
    d = tempfile.mkdtemp()
    P = []
    for i in range(n):
        c = [sys.executable, os.path.abspath(__file__)] if 'python' in os.path.basename(sys.executable) else [bpy.app.binary_path, '-b', '-P', os.path.abspath(__file__)]
        P.append(subprocess.Popen(c + ['--', '--seules', ','.join(a.id for a in armes[i::n]), '--blocs', '%s/%d' % (d, i)]))
    if any([p.wait() for p in P]):
        sys.exit('un processus de fabrication a échoué')
    R = {}
    for i in range(n):
        with open('%s/%d' % (d, i), 'rb') as f:
            R.update(pickle.load(f))
        os.remove('%s/%d' % (d, i))
    os.rmdir(d)
    return [R[a.id] for a in armes]


def principal():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    seules, blocs, n = option('--seules'), option('--blocs'), int(option('--processus', '1'))
    couches = [None] * len(formes.MATIERES) if blocs else matieres.toutes()
    mats = [bpy.data.materials.new(x) for x in formes.MATIERES] if blocs else materiaux(couches, None)
    armes = arsenal.tout(seules and seules.split(','))
    if n > 1:
        faits = paralleles(armes, n)
    sortie, total, x = [], 0, 0.0
    for a in armes:
        obs = [a.objet(p, mats) for p in formes.PARTIES]
        fins = [a.objet(p, mats, True) for p in formes.PARTIES]
        if n > 1:
            for o in obs + fins:
                if o:
                    uv_boite(o.data)
                    w = o.modifiers.new('n', 'WEIGHTED_NORMAL')
                    w.weight, w.keep_sharp = 100, False
                    o.location = (x, 0, 0)
            x += 250.0
            continue
        occ = formes.occulteur([o.data for o in obs if o])
        parties = []
        for o, fin in zip(obs, fins):
            if o is None:
                parties.append(None)
                continue
            N = []
            for f in NIVEAUX:
                me = o.data if f == 1.0 else formes.alleger(o, max(f, min(1.0, 24 / max(1, len(o.data.polygons)))))
                S, I = formes.extraire(me, occ)
                if f == 1.0 and fin:                                # les détails ne servent que de près
                    S2, I2 = formes.extraire(fin.data, occ)
                    S, I = np.concatenate([S, S2]), np.concatenate([I, I2 + len(S)])
                if len(I) == 0:
                    S, I = N[-1]
                N.append((S, I))
            parties.append(N)
        total += sum(len(n[0][1]) // 3 for n in parties if n)
        sortie.append(bloc_arme(a.id, a.points, a.course, a.verrou, parties))
        P = np.concatenate([n[0][0] for n in parties if n])
        dim = P[:, 2].max() - P[:, 2].min()
        cote = arsenal.COTES.get(a.id, (0, 0))[0] / 1000
        print('%-20s %6d triangles, %4.0f mm%s' % (a.id, sum(len(n[0][1]) // 3 for n in parties if n), dim * 1000, '  (publié %d)' % (cote * 1000) if cote else ''))
        for o in obs + fins:
            if o:
                uv_boite(o.data)
                o.location = (x, 0, 0)
        x += 250.0
    if blocs:
        with open(blocs, 'wb') as f:
            pickle.dump({a.id: b for a, b in zip(armes, sortie)}, f)
        return
    if n > 1:
        sortie = faits
    else:
        print(len(armes), 'modèles,', total, 'triangles au niveau 0')
    if option('--sortie'):
        ecrire(option('--sortie'), matieres.N, couches, matieres.comprimer(couches), sortie)
    if option('--blend'):
        bpy.context.scene.unit_settings.scale_length = 0.001
        bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(option('--blend')), compress=True)
    if option('--graw'):
        import graw
        graw.convertir(option('--graw'), option('--sortie-graw', 'assets/armes/armes_graw.wrar'))


if __name__ == '__main__':
    principal()
