# Maillages de Ghost Recon Advanced Warfighter 2 repris pour les armes communes aux deux arsenaux : RPG‑7, Beretta 92, douilles.
# Le fichier produit dérive des données du jeu : il reste chez l'utilisateur (assets/armes/armes_graw.wrar est ignoré par git). Géométrie et textures EXTRAITES ; rugosité déduite du canal spéculaire, DÉCLARÉ.
import os

import bpy
import numpy as np

import arsenal
import diesel
import formes
import matieres

T = 1024


def image(chemin, mode):
    from PIL import Image
    if mode == 'dds16':                                              # carte de relief : deux octets par texel
        b = open(chemin, 'rb').read()
        w, h = np.frombuffer(b, '<u4', 2, 12)[::-1]
        return np.frombuffer(b, np.uint8, w * h * 2, 128).reshape(h, w, 2).astype(np.float32) / 255
    im = Image.open(chemin).convert('RGBA')
    return np.asarray(im.resize((T, T)), np.float32) / 255


def agrandir(a):
    while a.shape[0] < T:
        a = a.repeat(2, 0).repeat(2, 1)
        a = (a + np.roll(a, 1, 0) + np.roll(a, 1, 1) + np.roll(a, (1, 1), (0, 1))) / 4
    return a


def couche(racine, nom):
    d = os.path.join(racine, 'textures/atlas_weapons', nom)
    c = image(os.path.join(d, 'diffuse_set0', nom + '_df.dds'), 'dxt')
    n = agrandir(image(os.path.join(d, 'bump_set0', nom + '_bm.dds'), 'dds16'))
    n = np.where(np.abs(n - 0.5) < 0.006, 0.5, n)
    return np.clip(c[..., :3] ** 0.85 * 1.5, 0, 1), n, np.clip(0.66 - 0.9 * c[..., 3], 0.18, 0.7), 0.35


def maillage(nom, o, garder=None, deplacer=(0, 0, 0), echelle=1.0, local=False):
    """Objet .diesel → maillage de Blender en millimètres ; garder : os retenus."""
    R, t = o['m'], o['pos']
    P = [tuple(10 * x for x in p) for p in o['p']] if local else [tuple(10 * echelle * (sum(p[i] * R[i][k] for i in range(3)) + t[k]) + deplacer[k] for k in range(3)) for p in o['p']]
    cle, V, ou = {}, [], []
    for p in P:
        k = tuple(round(x, 2) for x in p)
        if k not in cle:
            cle[k] = len(V)
            V.append(p)
        ou.append(cle[k])
    F, U = [], []
    for f in o['f']:
        if garder and o['os'][f[0]][0] not in garder:
            continue
        g = [ou[i] for i in f]
        if len(set(g)) == 3:
            F.append(g)
            U += [o['uv'][i] for i in f]
    me = bpy.data.meshes.new(nom)
    me.from_pydata(V, [], F)
    uv = me.uv_layers.new(name='UV')
    for i, (a, b) in enumerate(U):
        uv.data[i].uv = (a, b + 1)
    return me


def convertir(racine, sortie):
    from armes import NIVEAUX, bloc_arme, ecrire
    W = os.path.join(racine, 'objects/weapons')
    lire = lambda f: diesel.lire(os.path.join(W, f + '.diesel'))
    rpg, gre = lire('rpg7/rpg7')['gfx_rpg7_lod0'], lire('rpg7/rpg7_grenadereload')['gfx_rpg7grenade_lod0']
    ber, mag = lire('beretta/beretta')['gfx_beretta_body_loda'], lire('beretta/beretta_mag')['gfx_beretta_mag_loda']
    nos = {a.id: a for a in arsenal.tout()}
    c = matieres.matiere('laiton')
    tuile = lambda x: agrandir(x)
    couches = [couche(racine, 'rpg7') + (3,), couche(racine, 'beretta') + (0,), (tuile(np.clip(c[0], 0, 1)), tuile(c[1] if c[1].ndim == 3 else matieres.normale(c[1])), tuile(c[2][..., None])[..., 0], c[3], 1)]
    db, e = (0, 96, -24), 0.9                                         # Beretta : poignée et axe du canon ramenés aux nôtres ; chargeur : chaîne align → clip_ejection → mag_align
    ch = (db[0] - 6 * e, db[1] - 18 * e, db[2] - 19 * e)
    r7 = nos['rpg7'].points
    A = [('rpg7', 0, [[maillage('corps', rpg)], [maillage('obus', gre, None, (0, -4, 66))], None], dict(r7, bouche=(0, 66, 174), chargeur=(0, 66, 174), tuyere=(0, 66, -775), ejection=(0, 66, -775), anneau_av=(-24, 52, 120), anneau_ar=(-24, 52, -470))),
         ('beretta_m9', 1, [[maillage('corps', ber, {0, 1, 2, 3, 5}, db, e)], [maillage('mag', mag, None, ch, e)], [maillage('culasse', ber, {4}, db, e)]], nos['beretta_m9'].points)]
    for d, f, o in (('douille_762x39', '762_casing', 0.78), ('douille_762x51', '762_casing', 1.0), ('douille_545x39', '556_casing', 0.88), ('douille_9x19', '9mm_casing', 1.0)):
        L = lire('casings/' + f)
        me = maillage(d, next(x for x in L.values() if x.get('p')), local=True)
        for v in me.vertices:
            v.co.y *= o
        A.append((d, 2, [[me], None, None], nos[d].points))
    blocs = []
    for ident, k, parties, points in A:
        occ = formes.occulteur([m for p in parties if p for m in p])
        r = []
        for p in parties:
            if not p:
                r.append(None)
                continue
            ob = bpy.data.objects.new(ident, p[0])
            bpy.context.scene.collection.objects.link(ob)
            r.append([formes.extraire(ob.data if f == 1.0 else formes.alleger(ob, f), occ, uvs=ident[0] != 'd', couche=k) for f in NIVEAUX])
        blocs.append(bloc_arme(ident, points, nos[ident].course, nos[ident].verrou, r))
        Z = np.concatenate([n[0][0] for n in r if n])
        print('%-18s %6d triangles, z %4.0f à %4.0f, y %4.0f à %4.0f mm' % (ident, sum(len(n[0][1]) // 3 for n in r if n), Z[:, 2].min() * 1000, Z[:, 2].max() * 1000, Z[:, 1].min() * 1000, Z[:, 1].max() * 1000))
    ecrire(sortie, T, couches, matieres.comprimer(couches), blocs)
