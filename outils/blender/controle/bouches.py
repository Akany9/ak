# bouches.py : reporte dans coeur/data/vehicules_1987.json les bouches des armes et les points d'emport, mesurés sur les maillages montés par cache.py (MAILLAGES=dossier des .pk)
import json, os, pickle, re
import numpy as np
ICI = os.path.dirname(os.path.abspath(__file__)); DM = os.environ.get('MAILLAGES', 'maillages') + '/'; JS = os.path.join(ICI, '../../../coeur/data/vehicules_1987.json')
GROS = re.compile(r'^(canon|obusier|kpvt|dshk|zu_|quad|yakb|mg151|ak_230|mortier)')


def tubes(V, F, nom):
    """Pièces d'un seul tenant, longues dans l'axe : (centre de la bouche, longueur, largeur)."""
    _, w = np.unique(np.round(V, 4), axis=0, return_inverse=True); w = w.ravel(); q = list(range(w.max() + 1))
    def f(a):
        while q[a] != a: q[a] = q[q[a]]; a = q[a]
        return a
    for t in F:
        for k in t[1:]: q[f(w[k])] = f(w[t[0]])
    r = np.array([f(x) for x in w]); R = []
    for k in np.unique(r):
        c = V[r == k]; e = c.max(0) - c.min(0); m = c[c[:, 2] > c[:, 2].max() - .004]; l = max((m.max(0) - m.min(0))[:2])
        if e[2] > .5 or (e[2] > .35 and l > .02): R.append(([round(float((m[:, 0].max() + m[:, 0].min()) / 2), 3), round(float((m[:, 1].max() + m[:, 1].min()) / 2), 3), round(float(c[:, 2].max()), 3)], float(e[2]), float(l), nom))
    return R


def mesurer(v, d):
    A, P = v['armes'], d['piv']
    if v['genre'] == 'avion':
        b = d['bouches'][0]; c = [round(float(x), 3) for x in np.mean(b, 0)]; return dict(tourelle=c, canon=c, armes=[b])
    pt = [round(float(x), 3) for x in P['tourelle']]; pc = [round(float(x), 3) for x in P['canon']]
    T = [t for n in ('canon', 'tourelle') if n in d['L'] for t in tubes(*d['L'][n][:2], n)]
    if A[0] == 'mortier_81': return dict(tourelle=pt, canon=pc, armes=[[[pc[0], pc[1], round(pc[2] + 1.25, 3)]]])
    C = sorted([t for t in T if t[3] == 'canon'], key=lambda t: -t[0][2]); B = []
    for i, a in enumerate(A):
        if i == 0:
            loin = [t for t in C if t[2] > .06][0] if a == 'mortier_60' else C[0]
            g = [t for t in C if abs(t[0][2] - loin[0][2]) < .02 and (a != 'mortier_60' or t is loin)]
        else:                                                         # mitrailleuse : tube fin, le plus avancé qui ne soit pas du canon ; sur le masque d'abord, sinon sur le toit
            g = [t for t in C if .015 < t[2] < .045 and t[0][0] < -.05 and t[0] not in B[0]][:1] or [t for t in sorted(T, key=lambda t: -t[0][2]) if t[3] == 'tourelle' and .015 < t[2] < .03 and t[1] > .5][:1]
        u = []
        for t in g:
            if t[0] not in u and all(abs(t[0][0] - o[0]) + abs(t[0][1] - o[1]) > .01 for o in u): u.append(t[0])
        assert u, (v['id'], a); B.append(u)
    return dict(tourelle=pt, canon=pc, armes=B)


L = open(JS).read().split('\n')
for i, l in enumerate(L):
    m = re.match(r'\s*\{"id": "(\w+)".*"genre"', l)
    if not m or not os.path.exists(DM + m[1] + '.pk'): continue
    v = json.loads(l.strip().rstrip(','))
    if not v.get('armes') and not v.get('emports'): continue
    d = pickle.load(open(DM + m[1] + '.pk', 'rb')); fin = ',' if l.rstrip().endswith(',') else ''
    if v.get('emports'):
        e = [[*q[:3], *[round(float(x), 3) for x in q[3:]]] for q in d['emports']]; assert len(e) == len(v['emports']), m[1]
        l, n = re.subn(r'"emports": \[\[.*?\]\]', '"emports": ' + json.dumps(e), l); assert n == 1
    l = re.sub(r', "bouches": \{.*?\}', '', l)
    if v.get('armes'):
        b = mesurer(v, d); l = l.rstrip().rstrip(',')[:-1] + ', "bouches": ' + json.dumps(b) + '}' + fin; print(m[1], [len(x) for x in b['armes']], [x[0] for x in b['armes']])
    L[i] = l
s = '\n'.join(L); json.loads(s); open(JS, 'w').write(s)
