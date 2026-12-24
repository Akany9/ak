# coffres.py k|ids : mesure les rangements (archétype, angle, ancres), écrit <id>.cof et contrôle chaque ancre
import os, sys
ICI = os.path.dirname(os.path.abspath(__file__)); sys.path[0] = ''; sys.path.insert(0, os.path.dirname(ICI)); DM = os.environ.get('MAILLAGES', 'maillages') + '/'; os.makedirs(DM, exist_ok=True)
import bpy,pickle,glob,json,coffres
D=DM
A=sys.argv[1:];P=sorted(glob.glob(D+'*.pk'));P=P[int(A[0])::4] if A[0].isdigit() else [D+a+'.pk' for a in A]
for p in P:
    d=pickle.load(open(p,'rb'));c=d['c']
    try:F=coffres.fiche(d['L'],c,d['table'],d.get('fixes'))
    except Exception as e:print('ECHEC',c['id'],repr(e));continue
    json.dump(F,open(p[:-2]+'cof','w'));E=coffres.controler(d['L'],c,F)
    for f in F:print(c['id'],f['archetype'],'MANQUE' if f.get('manque') else (f['open_angle_deg'],f['longueur_max'],[tuple(a) for a in list(f['anchors'].values())[:2]]))
    for e in E:print('   !!',c['id'],e)
