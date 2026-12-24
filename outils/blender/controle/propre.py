# audit de propreté : par engin, triangles dégénérés, faces en double, sommets inutiles, bords libres rectilignes (tranches), arêtes à plus de 2 faces, taille
import os, sys
ICI = os.path.dirname(os.path.abspath(__file__)); sys.path[0] = ''; sys.path.insert(0, os.path.dirname(ICI)); DM = os.environ.get('MAILLAGES', 'maillages') + '/'; os.makedirs(DM, exist_ok=True)
import bpy,pickle,sys,glob,os,numpy as np
from tole import MATIERES as MT
k,n=map(int,sys.argv[1].split('/'));fs=sorted(glob.glob(DM+'*.pk'))[k::n]
for f in fs:
    d=pickle.load(open(f,'rb'));tot=deg=dbl=orp=multi=nan=0;gros=[]
    for nom,(P,F,M,N) in d['L'].items():
        P=np.asarray(P,float)
        if len(P)==0:continue
        nan+=int((~np.isfinite(P)).any(1).sum())
        q=np.unique(np.round(P/2e-4).astype(np.int64),axis=0,return_inverse=True)[1].ravel()
        vu={};E={};use=np.zeros(len(P),bool);D=0;G=0
        for g,m in zip(F,M):
            tot+=len(g)-2;use[list(g)]=1
            w=[q[i] for i in g];w=[a for a,b in zip(w,w[1:]+w[:1]) if a!=b]
            A=P[list(g)];ar=np.zeros(3)
            for i in range(1,len(A)-1):ar+=np.cross(A[i]-A[0],A[i+1]-A[0])
            if len(set(w))<3 or np.linalg.norm(ar)<2e-8:G+=1;continue
            t=tuple(sorted(w))
            if t in vu:D+=1
            vu[t]=1
            for a,b in zip(w,w[1:]+w[:1]):
                e=(min(a,b),max(a,b));E[e]=E.get(e,0)+1
        deg+=G;dbl+=D;orp+=int((~use).sum());mm=sum(v>2 for v in E.values());multi+=mm
        if D>20 or G>60:gros.append('%s d%d g%d'%(nom,D,G))
    print('%-26s tri %7d degen %5d double %5d orph %6d multi %5d nan %d  %s'%(os.path.basename(f)[:-3],tot,deg,dbl,orp,multi,nan,' | '.join(gros[:6])),flush=True)
