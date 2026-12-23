# Fabrique les armes dans Blender et les range pour le moteur (assets/armes/armes.wrar), avec matières PBR, occlusion, usure des arêtes et trois niveaux de détail.
#   blender -b -P outils/blender/armes.py -- [--sortie assets/armes/armes.wrar] [--blend armes.blend] [--planche dossier] [--graw <racine data de Ghost Recon> --sortie-graw assets/armes/armes_graw.wrar] [--seules id,id] [--processus 4] [--matieres ancien.wrar] [--matieres-blend ancien.blend]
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

NIVEAUX = (1.0, 0.2, 0.05)
# Budget de triangles par modèle et par niveau, DÉCLARÉ (aucun document du projet n'en donne) : armes longues et lanceurs, puis armes de poing, optiques, grenades et douilles.
BUDGET = ((20000, 3000, 1000), (12000, 2000, 600))
POING = ('makarov', 'tt33', 'browning_hp', 'star_bm', 'm1911a1', 'p38', 'beretta_m9', 'webley_mk6')
POINTS = ('bouche', 'ejection', 'chargeur', 'levier', 'lunette', 'anneau_av', 'anneau_ar', 'tuyere')


def option(nom, defaut=None):
    a = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
    return a[a.index(nom) + 1] if nom in a else defaut


def budget(ident):
    return BUDGET[ident in POING or ident[:4] in ('opt_', 'gren', 'doui', 'cart', 'lame')]


def triangles(me):
    return sum(len(p.vertices) - 2 for p in me.polygons)


def plafonner(a, obs, fins):
    """Ramène le niveau 0 sous le budget en contractant d'abord les petites arêtes du corps ; les détails et inscriptions restent intacts."""
    trop = sum(triangles(o.data) for o in obs + fins if o) - budget(a.id)[0]
    if trop > 0:
        o = obs[0]
        t = triangles(o.data)
        o.data = formes.alleger(o, (t - trop - 60) / t, 1.0)
    total = sum(triangles(o.data) for o in obs + fins if o)
    assert total <= budget(a.id)[0], (a.id, total)


def parts(a, obs):
    """Fraction gardée à chaque niveau : NIVEAUX, plafonnée par le budget."""
    t = sum(triangles(o.data) for o in obs if o)
    return [1.0] + [min(f, b / t) for f, b in zip(NIVEAUX[1:], budget(a.id)[1:])]


def matieres_du_wrar(chemin):
    """Reprend telles quelles les textures compressées d'un armes.wrar déjà fait (les photographies d'origine ne sont plus toutes en ligne)."""
    with open(chemin, 'rb') as f:
        magie, version, taille, n, a, b, _ = struct.unpack('<4s6I', f.read(28))
        assert magie == b'WRAR' and version in (1, 2) and n == len(formes.MATIERES) and taille == matieres.N
        genres = f.read(4 * n)
        return genres, (f.read(a), f.read(b), f.read(b // 2))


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


def bloc_arme(ident, points, course, verrou, parties, cartouche='', lame='', places=(), fixe=False, ouvert=False):
    """parties : pour corps, chargeur, culasse : liste de NIVEAUX (sommets, triangles) ou None. places (version 2) : x, y, z, tangage de la lame s'il y en a une, puis des cartouches, du fond vers la bouche."""
    taille = max(float(np.abs(S[:, :3]).max()) for p in parties if p for S, _ in p) + 1e-4
    b = struct.pack('<24s2f2I', ident.encode(), taille, course / 1000, verrou, sum(1 << i for i, p in enumerate(parties) if p))
    for n in POINTS:
        x, y, z = points.get(n, (0, 0, 0))
        b += struct.pack('<3f', -x / 1000, y / 1000, z / 1000)
    b += struct.pack('<24s24s2I', cartouche.encode(), lame.encode(), len(places), fixe + 2 * ouvert)
    for x, y, z, o in places:
        b += struct.pack('<4f', -x / 1000, y / 1000, z / 1000, o)
    for p in parties:
        for S, I in p or ():
            b += emballer(S, I, taille)
    return b


def ecrire(chemin, taille, couches, tex, armes, genres=None):
    os.makedirs(os.path.dirname(chemin) or '.', exist_ok=True)
    with open(chemin, 'wb') as f:
        f.write(struct.pack('<4s6I', b'WRAR', 2, taille, len(formes.MATIERES), len(tex[0]), len(tex[1]), len(armes)) + (genres or struct.pack('<%df' % len(couches), *[c[3] + 2 * (c[4] if len(c) > 4 else 5) for c in couches])))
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


def ranger(a, obs, fins, x):
    """Dans le .blend : une collection par arme, avec ses niveaux 1 et 2 dans des sous-collections masquées."""
    sc = bpy.context.scene
    c = bpy.data.collections.new(a.id)
    sc.collection.children.link(c)
    P = parts(a, obs)
    for o in obs + fins:
        if o:
            for k in list(o.users_collection):
                k.objects.unlink(o)
            c.objects.link(o)
    c['triangles'] = sum(triangles(o.data) for o in obs + fins if o)
    for n in (1, 2):
        s = bpy.data.collections.new('%s_LOD%d' % (a.id, n))
        c.children.link(s)
        for p, o in zip(formes.PARTIES, obs):
            if o:
                q = bpy.data.objects.new('%s_%s_LOD%d' % (a.id, p, n), formes.alleger(o, max(P[n], min(1.0, 24 / max(1, len(o.data.polygons))))))
                uv_boite(q.data)
                q.data.name = q.name
                q.location = (x, 0, 0)
                s.objects.link(q)
        s.hide_render = s.hide_viewport = True
    for n, p in a.points.items():
        if n in POINTS and tuple(p) != (0, 0, 0):
            c['point_' + n] = [float(v) for v in formes.B(*p)]


def garnir(armes):
    """Dans le .blend : chaque chargeur est un objet à part, ses cartouches lui sont attachées. Sa propriété « balles » (0 : vide) montre celles qui restent, du fond vers la bouche."""
    for a in armes:
        if not a.places or 'cart_' + a.cartouche[5:] + '_corps' not in bpy.data.objects:
            continue
        c = bpy.data.collections[a.id]
        p = bpy.data.objects.get(a.id + '_chargeur')
        if a.fixe:                                                  # cartouches apportées à la main : présentées sous l'arme
            p = bpy.data.objects.new(a.id + '_recharge', None)
            p.empty_display_size, p.location = 20, (bpy.data.objects[a.id + '_corps'].location.x, 0, -110)
            c.objects.link(p)
        P = list(a.places)
        if a.attache:
            x, y, z, o = P.pop(0)
            q = bpy.data.objects.new(a.id + '_lame', bpy.data.objects[a.attache + '_corps'].data)
            q.parent, q.location = p, formes.B(x, y, z)
            c.objects.link(q)
        p['balles'] = len(P)
        p.id_properties_ui('balles').update(min=0, max=len(P), description='Cartouches restantes')
        for i, (x, y, z, o) in enumerate(P):
            q = bpy.data.objects.new('%s_balle_%02d' % (a.id, i + 1), bpy.data.objects[a.cartouche + '_corps'].data)
            q.parent, q.location, q.rotation_euler = p, formes.B(x, y, z), (o, 0, 0)
            c.objects.link(q)
            for n in ('hide_viewport', 'hide_render'):
                d = q.driver_add(n).driver
                v = d.variables.new()
                v.name, v.targets[0].id, v.targets[0].data_path = 'n', p, '["balles"]'
                d.type, d.expression = 'SCRIPTED', 'n <= %d' % i


def eclairer(sc):
    """Deux soleils et un ciel clair, pour juger les modèles sans rien régler."""
    w = bpy.data.worlds.new('Ciel')
    sc.world = w
    if w.node_tree is None:
        w.use_nodes = True
    g = next(x for x in w.node_tree.nodes if x.type == 'BACKGROUND')
    g.inputs[0].default_value, g.inputs[1].default_value = (0.75, 0.8, 0.9, 1), 0.9
    for nom, r, e in (('Soleil', (0.8, 0.2, 0.9), 4), ('Contre-jour', (1.2, 0.3, -2), 1.5)):
        l = bpy.data.lights.new(nom, 'SUN')
        l.energy = e
        o = bpy.data.objects.new(nom, l)
        o.rotation_euler, o.location = r, (0, -800, 1200)
        sc.collection.objects.link(o)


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
    reprise, modele = option('--matieres'), option('--matieres-blend')
    couches = [None] * len(formes.MATIERES) if blocs or reprise else matieres.toutes()
    if modele and not blocs:                                         # matières d'un .blend précédent, images comprises
        with bpy.data.libraries.load(os.path.abspath(modele)) as (la, ici):
            ici.materials = list(formes.MATIERES)
        mats = list(ici.materials)
    else:
        mats = [bpy.data.materials.new(x) for x in formes.MATIERES] if blocs or reprise else materiaux(couches, None)
    armes = arsenal.tout(seules and seules.split(','))
    if n > 1:
        faits = paralleles(armes, n)
    sortie, total, x = [], 0, 0.0
    for a in armes:
        obs = [a.objet(p, mats) for p in formes.PARTIES]
        fins = [a.objet(p, mats, True) for p in formes.PARTIES]
        plafonner(a, obs, fins)
        if n > 1:
            if option('--blend'):
                ranger(a, obs, fins, x)
            for o in obs + fins:
                if o:
                    uv_boite(o.data)
                    w = o.modifiers.new('n', 'WEIGHTED_NORMAL')
                    w.weight, w.keep_sharp = 100, False
                    o.location = (x, 0, 0)
            x += 250.0
            continue
        occ = formes.occulteur([o.data for o in obs if o])
        parties, P_ = [], parts(a, obs)
        for o, fin in zip(obs, fins):
            if o is None:
                parties.append(None)
                continue
            N = []
            for f in P_:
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
        sortie.append(bloc_arme(a.id, a.points, a.course, a.verrou, parties, a.cartouche, a.attache, a.places, a.fixe, a.ouvert))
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
        genres, tex = matieres_du_wrar(reprise) if reprise else (None, matieres.comprimer(couches))
        ecrire(option('--sortie'), matieres.N, couches, tex, sortie, genres)
    if option('--blend'):
        sc = bpy.context.scene
        sc.unit_settings.system, sc.unit_settings.length_unit, sc.unit_settings.scale_length = 'METRIC', 'MILLIMETERS', 0.001
        garnir(armes)
        eclairer(sc)
        bpy.ops.outliner.orphans_purge(do_recursive=True)
        bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(option('--blend')), compress=True)
    if option('--graw'):
        import graw
        graw.convertir(option('--graw'), option('--sortie-graw', 'assets/armes/armes_graw.wrar'))


if __name__ == '__main__':
    principal()
