# Lecture des maillages .diesel de Ghost Recon Advanced Warfighter 2 pour Blender (outil hors ligne ; rien n'est embarqué dans le jeu ni versionné).
# EXTRAIT : blocs (type, référence, taille) ; objet 62212d88 ; sommets 7ab072d3 par flux séparés ; triangles 4c507a13 ; lien géométrie 5ed2532f et 03b634bd.
import struct

NOEUD, OBJET, SOMMETS, FACES, LIEN, PASSE = 0x0FFCD100, 0x62212D88, 0x7AB072D3, 0x4C507A13, 0x5ED2532F, 0x03B634BD
TAILLES = {1: 4, 2: 8, 3: 12, 4: 16, 5: 4, 7: 8}   # format → octets par sommet (2 et 3 : flottants ; 7 : quatre entiers 16 bits)


def blocs(b):
    m, n = struct.unpack_from('<I4xI', b, 0)
    p = 12
    if m != 0xFFFFFFFF:
        n, p = m, 4
    for _ in range(n):
        t, r, s = struct.unpack_from('<3I', b, p)
        yield t, r, b[p + 12:p + 12 + s]
        p += 12 + s


def sommets(d):
    n, k = struct.unpack_from('<2I', d, 0)
    flux = [struct.unpack_from('<2I', d, 8 + 8 * i) for i in range(k)]
    p, r = 8 + 8 * k, {'n': n}
    for f, sens in flux:
        t = TAILLES[f] * n
        r[sens] = list(struct.iter_unpack('<4H' if f == 7 else '<%df' % (TAILLES[f] // 4), d[p:p + t]))
        p += t
    assert p <= len(d), 'flux de sommets inconnu'
    return r


def faces(d):
    n = struct.unpack_from('<I', d, 4)[0]
    v = struct.unpack_from('<%dH' % n, d, 8)
    return [v[i:i + 3] for i in range(0, n, 3) if len(set(v[i:i + 3])) == 3]


def lire(chemin):
    """→ {nom: {'m': matrice 4 lignes de 3 (axes x, y, z puis position), 'parent': réf, 'p': [...], 'uv': [...], 'os':…, 'f': [...]}}, en centimètres, canon +y, haut +z."""
    B = {r: (t, d) for t, r, d in blocs(open(chemin, 'rb').read())}
    sortie, refs = {}, {}
    for r, (t, d) in B.items():
        if t not in (NOEUD, OBJET):
            continue
        z = d.index(0)
        p = z + 1
        nb = struct.unpack_from('<I', d, p)[0]                     # animations liées
        p += 4 + 12 * nb
        m = struct.unpack_from('<16f', d, p + 64)                  # une matrice identité précède
        o = {'nom': d[:z].decode('latin1'), 'ref': r, 'm': [m[0:3], m[4:7], m[8:11]], 'pos': m[12:15], 'reste': d[p + 128:], 'type': t}
        sortie[o['nom']] = o
        refs[r] = o
    for o in sortie.values():
        d = o.pop('reste')
        o['parent'] = next((refs[r]['nom'] for k in (12, 13) if len(d) >= k + 4 for r in [struct.unpack_from('<I', d, k)[0]] if r in refs and refs[r] is not o), None)
        o['lies'] = [r for k in range(16, len(d) - 3) for r in [struct.unpack_from('<I', d, k)[0]] if r in B and r > 0xFFFF]
        for r in o['lies']:
            if B[r][0] == LIEN:
                a = struct.unpack_from('<2I', B[r][1], 0)
                S = sommets(B[a[0]][1])
                o['p'], o['uv'], o['f'] = S.get(1), S.get(7), faces(B[a[1]][1])
                o['os'], o['poids'] = S.get(15), S.get(17)
    return sortie


if __name__ == '__main__':
    import sys
    for c in sys.argv[1:]:
        print(c)
        for n, o in lire(c).items():
            e = ''
            if o.get('p'):
                P = o['p']
                e = '%d sommets %d faces ' % (len(P), len(o['f'])) + ' '.join('%.1f..%.1f' % (min(q[i] for q in P), max(q[i] for q in P)) for i in range(3))
            print('  %-26s < %-14s pos %s %s' % (n, o['parent'], ' '.join('%.1f' % x for x in o['pos']), e))
