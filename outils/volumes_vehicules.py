"""Volumes de touche et de collision des véhicules, MESURÉS sur assets/vehicules/vehicules.wrvh.
    python -I outils/volumes_vehicules.py [id …]     (numpy et scipy ; écrit « volumes » dans coeur/data/vehicules_1987.json)
Chaque ensemble mobile (coque, tourelle, canon, chenilles) est découpé en morceaux convexes : on coupe là où le volume perdu baisse le plus. Un morceau = 21 paires de plans parallèles (mm, repère du véhicule :
gauche +x, haut +y, avant +z, sol à 0), directions DIRS, les mêmes que dans coeur/src/vehicule_volumes.cpp. Les roues restent des cylindres, calculés par le cœur. Contrôle : silhouettes de face, de profil et de dessus."""
import json
import math
import os
import re
import struct
import sys
import zlib
from concurrent.futures import ProcessPoolExecutor

import numpy as np
from scipy.spatial import ConvexHull, QhullError

RACINE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WRVH, SORTIE = RACINE + '/assets/vehicules/vehicules.wrvh', RACINE + '/coeur/data/vehicules_1987.json'
C, D = math.cos(math.pi / 8), math.sin(math.pi / 8)
R = math.sqrt(0.5)
DIRS = np.array([(1, 0, 0), (0, 1, 0), (0, 0, 1), (R, R, 0), (R, -R, 0), (R, 0, R), (R, 0, -R), (0, R, R), (0, R, -R), (C, 0, D), (C, 0, -D), (D, 0, C), (D, 0, -C), (0, C, D), (0, C, -D), (0, D, C), (0, D, -C)] + [(math.sin(a), math.cos(a), 0) for a in (0.13, -0.13, 0.27, -0.27)])   # les quatre dernières : dièdre des ailes
COQUE = set(range(0, 17)) | {61, 72, 73, 74, 75, 89, 90, 91, 92, 119, 120, 121}   # PIECES dans outils/blender/tole.py ; sans roues, rotors, hélices ni habitacle
MOBILES = {1: 0, 2: 1, 3: 2, 4: 3, 5: 4, 6: 5, 7: 6, 8: 7}   # pare-chocs, capot, coffre, portières : rang dans Piece (g1/vehicules.hpp)
ENSEMBLES = {'coque': 0, 'tourelle': 1, 'canon': 2, 'chenille_g': 3, 'chenille_d': 4}   # puis 10 + Piece pour un ouvrant, fermé
PAS, RECOUVRE = 0.06, 0.05


def modeles():
    b = open(WRVH, 'rb').read()
    t = struct.unpack_from('<8I', b, 0)
    c = 32 + t[3] * 8 + t[7]
    for _ in range(t[6]):
        n, = struct.unpack_from('<I', b, c + 36)
        yield b[c:c + 32].split(b'\0')[0].decode(), b[c + 40:c + 40 + n]
        c += 40 + n


def pieces(serre):
    d = zlib.decompress(serre)
    taille, = struct.unpack_from('<f', d, 32)
    n = struct.unpack_from('<I', d, 36)[0]
    ch = struct.unpack_from('<3f', d, 84)
    nc, = struct.unpack_from('<I', d, 96)
    chenille = np.frombuffer(d, '<f4', nc * 2, 100).reshape(nc, 2)
    c, s = 100 + nc * 8, []
    for _ in range(n):
        pid, = struct.unpack_from('<I', d, c)
        x = struct.unpack_from('<10f', d, c + 4)
        c += 44
        lods = []
        for _ in range(3):
            ns, ni = struct.unpack_from('<2I', d, c)
            c += 8
            if not ns:
                lods.append(None)
                continue
            q = np.frombuffer(d, 'u1', ns * 16, c).reshape(16, ns).astype(np.int64)
            c += ns * 16
            v = []
            for j in range(3):
                z = q[2 * j] | q[2 * j + 1] << 8
                a = np.cumsum((z >> 1) ^ -(z & 1))
                v.append(((a + 32768) % 65536 - 32768) / 32767 * taille)
            r = np.frombuffer(d, 'u1', ni * 2, c).reshape(2, ni).astype(np.int64)
            c += ni * 2
            r, haut, I = r[0] | r[1] << 8, 0, []
            for k in r.tolist():
                k = haut - k
                I.append(k)
                haut = max(haut, k + 1)
            lods.append((np.array(v).T, np.array(I).reshape(-1, 3)))
        s.append((pid & 127, x, lods))
    return s, ch, chenille


def semer(v, tri):
    """Points de la surface, au plus à PAS les uns des autres."""
    a, b, c = v[tri[:, 0]], v[tri[:, 1]], v[tri[:, 2]]
    n = np.ceil(np.maximum(np.maximum(np.linalg.norm(b - a, axis=1), np.linalg.norm(c - a, axis=1)), np.linalg.norm(c - b, axis=1)) / PAS).astype(int).clip(1, 400)
    s = [v]
    for k in np.unique(n):
        if k < 2:
            continue
        m = n == k
        i, j = np.meshgrid(np.arange(k + 1), np.arange(k + 1), indexing='ij')
        g = i + j <= k
        i, j = i[g] / k, j[g] / k
        s.append((a[m][:, None] + (b[m] - a[m])[:, None] * i[None, :, None] + (c[m] - a[m])[:, None] * j[None, :, None]).reshape(-1, 3))
    p = np.concatenate(s)
    return p[np.unique(np.round(p / 0.025).astype(np.int64), axis=0, return_index=True)[1]]


def volume(p, k):
    """Taille d’un morceau convexe : volume, plus un peu d’aire (une aile est mince, son volume ne dirait rien)."""
    if len(p) < 5:
        return 0.0, p
    try:
        h = ConvexHull(p)
        return h.volume + k * h.area, p[h.vertices]
    except QhullError:
        return 0.0, p


def tranches(p, k, n=18):
    """Meilleure coupe en 2 à 5 tranches selon un axe, trouvée exactement : (gain par coupe, morceaux)."""
    v, mieux = volume(p, k)[0], (0, None)
    for a in range(3):
        lo, hi = p[:, a].min(), p[:, a].max()
        m = min(n, int((hi - lo) / 0.12))
        if m < 2:
            continue
        t = np.linspace(lo, hi, m + 1)
        S = [volume(p[(p[:, a] >= t[i] - RECOUVRE) & (p[:, a] <= t[i + 1] + RECOUVRE)], k)[1] for i in range(m)]
        cout = np.zeros((m, m + 1))
        for i in range(m):
            q = S[i]
            for j in range(i + 1, m + 1):
                if j > i + 1:
                    q = np.concatenate([q, S[j - 1]])
                cout[i, j], q = volume(q, k)
        D, d = [], cout[0].copy()
        for c in range(2, 6):
            x = np.full((m + 1, m + 1), np.inf)
            for j in range(c, m + 1):
                x[j, c - 1:j] = d[c - 1:j] + cout[c - 1:j, j]
            D.append(x.argmin(1))
            d = x.min(1)
            if c <= m and (v - d[m]) / (c - 1) > mieux[0]:
                f, j = [m], m
                for y in reversed(D):
                    j = y[j]
                    f.append(j)
                f.append(0)
                mieux = ((v - d[m]) / (c - 1), [p[(p[:, a] >= t[i] - RECOUVRE) & (p[:, a] <= t[j] + RECOUVRE)] for j, i in zip(f, f[1:])])
    return mieux


def decouper(p, maxi, seuil):
    k = 0.02 * float((p.max(0) - p.min(0)).max())
    total = volume(p, k)[0]
    L = [(p, tranches(p, k))]
    while len(L) < maxi:
        i = max(range(len(L)), key=lambda i: L[i][1][0])
        if L[i][1][0] < seuil * total or len(L) + len(L[i][1][1]) - 1 > maxi:
            break
        L[i:i + 1] = [(q, tranches(q, k)) for q in L[i][1][1] if len(q) > 4]
    return [q for q, _ in L]


def plans(p, marge=0.0, rogne=0.0):
    """rogne : part des points laissée dehors de chaque côté ; un rétroviseur ou une antenne n’élargit pas l’habitacle."""
    d = p @ DIRS.T
    if rogne:
        return np.concatenate([np.quantile(d, rogne, axis=0), np.quantile(d, 1 - rogne, axis=0)])
    return np.concatenate([d.min(0) - marge, d.max(0) + marge])


def silhouettes(p, V):
    """Part de la silhouette vraie non couverte, part de vide comptée pleine : trois vues."""
    r = []
    for a in range(3):
        u, w = [k for k in range(3) if k != a]
        o = p.min(0) - 0.2
        n = np.ceil((p.max(0) + 0.2 - o) / 0.08).astype(int)
        vrai = np.zeros((n[u], n[w]), bool)
        k = ((p - o) / 0.08).astype(int)
        vrai[k[:, u], k[:, w]] = True
        x, y = np.meshgrid(np.arange(n[u]), np.arange(n[w]), indexing='ij')
        O = np.zeros((x.size, 3))
        O[:, u], O[:, w] = o[u] + (x.ravel() + 0.5) * 0.08, o[w] + (y.ravel() + 0.5) * 0.08
        faux = np.zeros(x.size, bool)
        for q in V:
            t0, t1 = np.full(x.size, -1e9), np.full(x.size, 1e9)
            for j, e in enumerate(DIRS):
                s, lo, hi = O @ e, q[j], q[j + 21]
                if abs(e[a]) < 1e-9:
                    t1[(s < lo) | (s > hi)] = -1e9
                else:
                    A, B = (lo - s) / e[a], (hi - s) / e[a]
                    t0, t1 = np.maximum(t0, np.minimum(A, B)), np.minimum(t1, np.maximum(A, B))
            faux |= t0 <= t1
        faux = faux.reshape(vrai.shape)
        r.append((float((vrai & ~faux).sum() / vrai.sum()), float((faux & ~vrai).sum() / vrai.sum())))
    return r


def faire(m):
    nom, serre = m
    P, ch, chenille = pieces(serre)
    groupes = {'coque': [], 'tourelle': [], 'canon': []}
    chars = any(k == 23 for k, _, _ in P)
    for k, x, l in P:
        g = 'tourelle' if k == 30 else 'canon' if k == 34 else 'coque' if k in COQUE else None
        q = l[1] or l[0] or l[2]
        if g and q:
            groupes[g].append(semer(*q))
    S, tout = [], []
    for g, maxi, seuil in (('coque', 16, 0.01), ('tourelle', 4, 0.03), ('canon', 2, 0.10)):
        if not groupes[g]:
            continue
        p = np.concatenate(groupes[g])
        tout.append(p)
        S += [(g, plans(q, 0, 0.01 if g == 'coque' and len(q) > 800 else 0)) for q in decouper(p, maxi, seuil)]
    if chars and len(chenille) > 2:
        l = [l for k, _, l in P if k == 23][0]
        q = (l[0] or l[1])[0]
        x0, x1 = q[:, 0].min(), q[:, 0].max()
        for g, s in (('chenille_g', 1), ('chenille_d', -1)):
            p = np.array([(s * (abs(ch[1]) + e), y, z) for z, y in chenille for e in (x0, x1)])
            S.append((g, plans(p, 0.02)))
            tout.append(p)
    for k, _, l in P:
        q = l[1] or l[0] or l[2]
        if k in MOBILES and q and not chars:
            S += [(10 + MOBILES[k], plans(m)) for m in (decouper(semer(*q), 3, 0.05) if k < 3 else [q[0]])]                # un pare-chocs enveloppant est un U : trois morceaux
    p = np.concatenate(tout)
    return nom, [[ENSEMBLES.get(g, g), *np.round(v * 1000).astype(int).tolist()] for g, v in S], silhouettes(p, [v for g, v in S if not isinstance(g, int)]), (p.min(0), p.max(0))


if __name__ == '__main__':
    veut = sys.argv[1:]
    M = [m for m in modeles() if not veut or m[0] in veut]
    with ProcessPoolExecutor(4) as x:
        T = list(x.map(faire, M))
    lignes = open(SORTIE).read().split('\n')
    for n, v, s, b in T:
        i, = [i for i, x in enumerate(lignes) if x.lstrip().startswith(f'{{"id": "{n}"') and '"dim"' in x]
        x = re.sub(r', "volumes": \[\[.*?\]\]', '', lignes[i])
        f = x.rindex('}')
        lignes[i] = x[:f] + ', "volumes": ' + json.dumps(v, separators=(',', ':')) + x[f:]
        print(f'{n:26s} {len(v):2d} volumes ; silhouette manquée / en trop, profil dessus face : ' + ', '.join(f'{a * 100:.0f} / {c * 100:.0f} %' for a, c in s), np.round(b[0], 1), np.round(b[1], 1))
    x = '\n'.join(lignes)
    json.loads(x)
    open(SORTIE, 'w').write(x)
