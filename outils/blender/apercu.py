# Matières de contrôle dans Cycles : mêmes images et même recette d'usure que natif/shaders/fs_vehicule.sc (laque métallisée sous vernis, écaillage aux arêtes, apprêt, métal nu, rouille, coulures, latérite), pour juger un modèle avec ses vraies textures.
import math
import os

PEINTURE = dict(rugosite=.1, rugosite_vernis=.1, reflectance=.33, vernis=.25)       # EXTRAIT de Watch Dogs 2, matériau « Global_Paint »
VERRE = dict(rugosite=.1, reflectance=.5)                             # EXTRAIT, « Global_Glass »

import bpy
import numpy as np
import peintures
from matieres import N
from tole import EXPLICITES, MATIERES, TUILE

ENCRES = np.array([(.74, .72, .64), (.018, .018, .018), (.42, .02, .012), (.5, .5, .5), (.72, .40, .03), (.62, .62, .62)])


class G:
    """Petit graphe de nœuds : chaque opération rend une prise."""
    def __init__(s, t):
        s.t = t

    def n(s, k, **o):
        x = s.t.nodes.new('ShaderNode' + k)
        for a, b in o.items():
            setattr(x, a, b)
        return x

    def lie(s, a, e):
        if isinstance(a, bpy.types.NodeSocket):
            s.t.links.new(a, e)
        else:
            e.default_value = a if not isinstance(e.default_value, bpy.types.bpy_prop_array) or hasattr(a, '__len__') else (a,) * len(e.default_value)

    def m(s, op, a, b=0.0, c=0.0, borne=False):
        x = s.n('Math', operation=op, use_clamp=borne)
        for e, q in zip(x.inputs, (a, b, c)):
            s.lie(q, e)
        return x.outputs[0]

    def add(s, *a):
        r = a[0]
        for b in a[1:]:
            r = s.m('ADD', r, b)
        return r

    def mul(s, *a):
        r = a[0]
        for b in a[1:]:
            r = s.m('MULTIPLY', r, b)
        return r

    def pas(s, a, b, x):
        q = s.n('MapRange', interpolation_type='SMOOTHSTEP')
        s.lie(x, q.inputs[0])
        q.inputs[1].default_value, q.inputs[2].default_value = a, b
        return q.outputs[0]

    def mix(s, a, b, f):
        x = s.n('Mix')
        s.lie(f, x.inputs[0])
        s.lie(a, x.inputs[2])
        s.lie(b, x.inputs[3])
        return x.outputs[0]

    def teint(s, a, b, f, mode='MIX'):
        x = s.n('Mix', data_type='RGBA', blend_type=mode)
        s.lie(f, x.inputs[0])
        for q, e in ((a, x.inputs[6]), (b, x.inputs[7])):
            s.lie((*q, 1) if isinstance(q, tuple) else q, e)
        return x.outputs[2]

    def sep(s, c):
        x = s.n('SeparateColor')
        s.lie(c, x.inputs[0])
        return x.outputs[:3]


def _image(nom, a, srgb=False):
    im = bpy.data.images.new(nom, N, N)
    im.colorspace_settings.name = 'sRGB' if srgb else 'Non-Color'
    a = np.repeat(a[..., None], 3, -1) if a.ndim == 2 else a
    im.pixels.foreach_set(np.concatenate([a, np.ones((N, N, 1))], -1).astype(np.float32).ravel())
    im.pack()
    return im


def materiaux():
    """Une matière par couche ; E.couleurs entre par le nœud « teinte », l'âge et la saleté par les nœuds « age » et « sale »."""
    C = peintures.toutes()
    im = {}
    for nom, (c, h, r, _) in zip(MATIERES, C):
        z = np.sqrt(np.clip(1 - ((h * 2 - 1) ** 2).sum(-1, keepdims=True), 0, 1)) * .5 + .5
        im[nom] = (_image(nom + '_c', c, nom not in ('usure', 'marquage')), _image(nom + '_n', np.concatenate([h, z], -1)), _image(nom + '_r', r))
    for nom, q in zip(MATIERES, C):
        m = bpy.data.materials.new(nom)
        m.use_nodes = True
        g = G(m.node_tree)
        bs = next(x for x in m.node_tree.nodes if x.type == 'BSDF_PRINCIPLED')
        uv = g.n('UVMap', uv_map='UV').outputs[0]
        t = TUILE.get(nom, 1.0)
        def img(k, i, e=1.0, d=0.0, etire=None):
            x = g.n('TexImage')
            x.image = im[k][i]
            p = g.n('Mapping')
            g.lie(uv, p.inputs[0])
            p.inputs['Scale'].default_value = etire or (e, e, e)
            p.inputs['Location'].default_value = (d, d, 0)
            g.lie(p.outputs[0], x.inputs[0])
            return x.outputs[0]
        val = {}
        for k in ('age', 'sale'):
            val[k] = g.n('Value', name=k).outputs[0]
        age, sale = val['age'], val['sale']
        at = g.n('Attribute', attribute_name='etat').outputs[0]
        arete, encre = g.sep(at)[0], g.n('Attribute', attribute_name='encre').outputs[0]
        geo = g.n('NewGeometry')
        P = g.n('SeparateXYZ')
        g.lie(geo.outputs['Position'], P.inputs[0])
        Nz = g.n('SeparateXYZ')
        g.lie(geo.outputs['Normal'], Nz.inputs[0])
        alt, haut = P.outputs[2], g.m('MAXIMUM', Nz.outputs[2], 0.0)
        ao = g.n('AmbientOcclusion', samples=4)
        ao.inputs['Distance'].default_value = .22
        occ = ao.outputs[1]
        br = g.n('TexNoise')
        br.inputs['Scale'].default_value, br.inputs['Detail'].default_value = 1.9, 2.0
        g.lie(geo.outputs['Position'], br.inputs['Vector'])
        tache = br.outputs[0]
        T = 1.0 if nom in EXPLICITES else t
        u = g.sep(img('usure', 0, T / .62))
        u2 = g.sep(img('usure', 0, T / 2.7, .37))
        coule = g.sep(img('usure', 0, etire=(T * 1.9, T * .16, 1)))[2]
        c, rug, met, ver = img(nom, 0), img(nom, 2), q[3], 0.0
        nm = g.n('NormalMap', uv_map='UV')
        g.lie(img(nom, 1), nm.inputs['Color'])
        g.lie(1.0, nm.inputs['Strength'])
        laque = nom in ('peinture', 'peinture2')
        if laque:
            te = g.n('RGB', name='teinte').outputs[0]
            mil = g.n('Value', name='mat').outputs[0]
            c = g.teint(te, g.teint((0, 0, 0), c, 1.0), 1.0, 'MULTIPLY')
            x = g.n('Mix', data_type='RGBA', blend_type='MULTIPLY')
            x.inputs[0].default_value = 1
            g.lie(c, x.inputs[6])
            x.inputs[7].default_value = (4.63, 4.63, 4.63, 1)
            c = x.outputs[2]
            farine = g.mul(age, g.add(.25, g.mul(.75, haut)), g.add(.55, g.mul(.9, u2[2])))
            c = g.teint(c, (.30, .29, .27), g.mul(.22, farine))
            met = g.mix(0.0, .30, mil)                                 # laque non métallique, comme dans Watch Dogs 2
            rug = g.mix(g.mix(g.add(PEINTURE['rugosite'] - .06, g.mul(.12, rug)), g.m('MAXIMUM', rug, .62), mil), .60, g.mul(.75, farine))      # civils : laque de Watch Dogs 2 ; militaires : mate
            ver = g.mul(g.mix(1.0, .10, mil), g.m('SUBTRACT', 1.0, g.mul(.85, farine)))
        if nom == 'marquage':
            c = encre
            rug = .55
        tole = laque or nom in ('chassis', 'jante', 'chrome', 'interieur')
        gravier = g.mul(g.m('EXPONENT', g.mul(alt, -2.6)), .5)
        nu = 0.0
        puce = g.add(g.mul(arete, g.add(.20, g.mul(.75, age)), g.add(.45, g.mul(1.1, u[1]))), g.mul(u[1], u2[1], g.add(g.mul(.55, age), gravier)), g.mul(u[0], .45, age), g.mul(u[1], .40, age, g.pas(.50, .62, tache)))
        if tole:
            s0 = .75 if nom == 'chrome' else .52
            app, nu = g.pas(s0, s0 + .06, puce), g.pas(s0 + .12, s0 + .24, puce)
            if laque:
                c = g.teint(c, (.17, .065, .045), app)
                ver = g.mul(ver, g.m('SUBTRACT', 1.0, app))
                rug = g.mix(rug, .72, app)
                met = g.mix(met, 0.0, app)
            c = g.teint(c, (.42, .41, .40), nu)
            met, rug = g.mix(met, 1.0, nu), g.mix(rug, .36, nu)
        if tole or nom in ('acier', 'fonte'):
            ro = g.mul(g.pas(.56, .82, g.add(g.mul(tache, .55), g.mul(g.m('SUBTRACT', 1.0, occ), .30), g.mul(gravier, .75), g.mul(age, .42), -.34, g.mul(nu, g.add(.15, g.mul(.5, age))), g.mul(u[1], .22))), g.add(.25, g.mul(.75, age)))
            if nom == 'chrome':
                ro = g.mul(ro, .45)
            rs = g.mul(g.pas(.55, .95, coule), g.pas(.35, .8, age), g.add(.25, g.mul(.6, tache)), .55)
            c = g.teint(c, g.teint(c, (.62, .40, .26), 1.0, 'MULTIPLY'), rs)
            c = g.teint(c, img('rouille', 0, T / .5), ro)
            un = g.m('SUBTRACT', 1.0, ro)
            met, rug, ver = g.mul(met, un), g.mix(rug, .9, ro), g.mul(ver, un)
        inter = .25 if nom in ('interieur', 'garniture', 'skai', 'cadran', 'cadran2', 'cadran3', 'symboles', 'mousse', 'moquette', 'gaine', 'ebonite') else .5 if nom == 'plastique' else .35 if nom in ('verre', 'phare', 'feu_rouge', 'feu_orange') else 1.0
        terre = g.mul(sale, inter, g.add(g.mul(g.m('EXPONENT', g.mul(alt, -2.0)), 1.45), g.mul(.34, haut), g.mul(.55, g.m('SUBTRACT', 1.0, occ))), g.add(.35, g.mul(.95, g.mix(u[2], tache, .5)), g.mul(.35, coule)))
        cr = g.pas(.10, .75, terre)
        c = g.teint(c, img('terre', 0, T / .7), g.mul(cr, .93))
        un = g.m('SUBTRACT', 1.0, cr)
        rug, met, ver = g.mix(rug, .95, cr), g.mul(met, un), g.mul(ver, un)
        g.lie(c, bs.inputs['Base Color'])
        g.lie(rug, bs.inputs['Roughness'])
        g.lie(met, bs.inputs['Metallic'])
        g.lie(ver, bs.inputs['Coat Weight'])
        bs.inputs['Coat Roughness'].default_value = PEINTURE['rugosite_vernis']
        if nom != 'marquage':
            g.lie(nm.outputs[0], bs.inputs['Normal'])
        if nom == 'verre':                                            # vitre : reflet, teinte légère, poussière
            fr = g.n('Fresnel')                                        # vitre mince : même reflet des deux côtés (sinon, vue de l'habitacle, elle réfléchit totalement)
            fr.inputs[0].default_value = 1.5
            geo = g.n('NewGeometry')
            g.lie(g.add(1.5, g.mul(-.8333, geo.outputs['Backfacing'])), fr.inputs[0])
            g.lie(g.add(.24, g.mul(.9, fr.outputs[0]), g.mul(.6, cr)), bs.inputs['Alpha'])
            bs.inputs['Specular IOR Level'].default_value = VERRE['reflectance']
            bs.inputs['Roughness'].default_value = VERRE['rugosite']
        if nom == 'marquage':                                         # encre : bord net du champ de distance, mangée par l'écaillage
            g.lie(g.mul(g.pas(.46, .54, img(nom, 2)), g.m('SUBTRACT', 1.0, g.pas(.40, .52, g.add(puce, g.mul(u2[1], .35, age))))), bs.inputs['Alpha'])


def regler(E, c, age=.45, sale=.30):
    lin = lambda h: tuple((((h >> s & 255) / 255) ** 2.2) for s in (16, 8, 0)) + (1,)
    from details import MILITAIRE
    mil = c['categorie'] in MILITAIRE or c['genre'] in ('avion', 'helico', 'bateau', 'affut')
    for nom in MATIERES:
        t = bpy.data.materials[nom].node_tree.nodes
        t['age'].outputs[0].default_value, t['sale'].outputs[0].default_value = age, sale
        if 'teinte' in t:
            t['teinte'].outputs[0].default_value = lin(E.couleurs[0] if nom == 'peinture' else E.second)
            t['mat'].outputs[0].default_value = 1.0 if mil else 0.0
    ENCRES[3] = lin(E.second)[:3]


def ciel(w, tourne=0.0):
    """Ciel photographié (Poly Haven, CC0, route de terre d'Afrique du Sud) si CIEL est donné ; sinon dégradé."""
    t = w.node_tree
    f = os.environ.get('CIEL', '')
    if not os.path.exists(f):
        t.nodes['Background'].inputs[0].default_value = (.6, .68, .8, 1)
        return False
    e, p, k = t.nodes.new('ShaderNodeTexEnvironment'), t.nodes.new('ShaderNodeMapping'), t.nodes.new('ShaderNodeTexCoord')
    e.image = bpy.data.images.load(f)
    p.inputs['Rotation'].default_value = (0, 0, tourne)
    t.links.new(k.outputs['Generated'], p.inputs[0])
    t.links.new(p.outputs[0], e.inputs[0])
    t.links.new(e.outputs[0], t.nodes['Background'].inputs[0])
    return True
