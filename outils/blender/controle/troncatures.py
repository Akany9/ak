# troncatures : bords libres en l'air (aucune autre surface à moins de 12 mm), vus du dehors, par matière et pièce
import os, sys
ICI = os.path.dirname(os.path.abspath(__file__)); sys.path[0] = ''; sys.path.insert(0, os.path.dirname(ICI)); DM = os.environ.get('MAILLAGES', 'maillages') + '/'; os.makedirs(DM, exist_ok=True)
import bpy,pickle,sys,glob,os,numpy as np
from tole import MATIERES as MT
from mathutils.bvhtree import BVHTree
from mathutils import Vector as Ve
A=sys.argv[1:]
if '/' in A[0]:k,n=map(int,A[0].split('/'));fs=sorted(glob.glob(DM+'*.pk'))[k::n]
else:fs=[DM+a+'.pk' for a in A]
det=len(fs)<4
D=[Ve(v).normalized() for v in((1,0,0),(-1,0,0),(0,1,0),(0,0,1),(0,0,-1),(1,1,1),(-1,1,1),(1,1,-1),(-1,1,-1),(1,.3,0),(-1,.3,0),(0,.3,1),(0,.3,-1))]
for f in fs:
    d=pickle.load(open(f,'rb'));P=[];F=[];T=[];b=0
    for nom,(p,g,M,N) in d['L'].items():
        P.append(np.asarray(p,float));F+=[tuple(i+b for i in q) for q in g];T+=[(nom,MT[m]) for m in M];b+=len(p)
    P=np.concatenate(P);q=np.unique(np.round(P/3e-4).astype(np.int64),axis=0,return_inverse=True)[1].ravel()
    E={}
    for i,g in enumerate(F):
        w=[q[j] for j in g]
        for a,b_,x,y in zip(w,w[1:]+w[:1],g,g[1:]+g[:1]):
            if a!=b_:E.setdefault((min(a,b_),max(a,b_)),[]).append((i,x,y))
    B=BVHTree.FromPolygons(P.tolist(),F);R={}
    for e,v in E.items():
        if len(v)!=1:continue
        i,x,y=v[0];a,c=P[x],P[y];l=np.linalg.norm(a-c)
        if l<.02:continue
        m=(a+c)/2;cen=P[list(F[i])].mean(0);o=m-cen;o-=(o@(a-c))/(l*l)*(a-c);n_=np.linalg.norm(o)
        if n_<1e-6:continue
        o=o/n_;s=m+o*.0
        # surface voisine hors de la face
        near=[z for z in B.find_nearest_range(Ve(m),.012) if z[2]!=i and not set(q[j] for j in F[z[2]])&{q[x],q[y]}]
        if near:continue
        s=Ve(m+o*.004)
        if not any(B.ray_cast(s,w)[2] is None for w in D):continue
        t=T[i];r=R.setdefault(t,[0,[]]);r[0]+=l;r[1].append((l,m))
    tot=sorted(((k,v) for k,v in R.items() if v[0]>.25),key=lambda z:-z[1][0])
    print('%-24s'%os.path.basename(f)[:-3],'  '.join('%s/%s %.1fm'%(k[0],k[1],v[0]) for k,v in tot[:9]),flush=True)
    if det:
        for k,v in tot[:12]:
            C={}
            for l,m in v[1]:C.setdefault(tuple(np.round(m/.25)*.25),[0])[0]+=l
            print('   ',k,[(tuple(float(round(x,2)) for x in p),round(w[0],2)) for p,w in sorted(C.items(),key=lambda z:-z[1][0])[:6]])
