# roues.py : tout ce qui traverse le volume balayé par une roue ; toute pièce ouverte qui descend sous le sol
import os, sys
ICI = os.path.dirname(os.path.abspath(__file__)); sys.path[0] = ''; sys.path.insert(0, os.path.dirname(ICI)); DM = os.environ.get('MAILLAGES', 'maillages') + '/'; os.makedirs(DM, exist_ok=True)
import sys,pickle,glob,numpy as np
from multiprocessing import Pool
import bpy,ouvrants
from tole import MATIERES as M
D=DM
def un(p):
    d=pickle.load(open(p,'rb'));c=d['c'];i=c['id'];L=d['L'];R=[]
    # sol
    for n,(P,F,m,_) in L.items():
        t=d['table'].get(n) or d['table'].get(d['suit'].get(n))
        if not t:continue
        I=np.unique([k for f in F for k in f]);Q=P[I].astype(float);b=min(float((Q@r.T+o)[:,1].min()) for r,o in (ouvrants.pose(t,u) for u in (.25,.5,.75,1)))
        if b<.005 and Q[:,1].min()>b+.03 or n=='secours' and b<Q[:,1].min()-.15:R.append('  SOL %s %s descend a %.2f'%(i,n,b))
    if c['genre']!='roues' and c['genre']!='remorque' or not c['z']:return R
    for k,z in enumerate(c['z']):
        nr='roue_av' if k==0 else 'roue_ar'
        if nr not in L:continue
        W=L[nr][0][np.unique([q for f in L[nr][1] for q in f])].astype(float);w=c['voie_av' if k==0 and 'voie_av' in c else 'voie']/2
        if not w:continue
        rm=np.hypot(W[:,1],W[:,2]).max();x0,x1=W[:,0].min()+w,W[:,0].max()+w
        rp=np.hypot(W[:,1],W[:,2]);bande=W[rp>rm*.85];x0,x1=bande[:,0].min()+w,bande[:,0].max()+w
        for n,(P,F,m,_) in L.items():
            if n.startswith(('roue','a_','maillon','galet','barb','poul','volant','secours')):continue
            A=np.array([(f[0],f[j],f[j+1],q) for f,q in zip(F,m) for j in range(1,len(f)-1)])
            if not len(A):continue
            T=P[A[:,:3]].astype(float)
            for sg in (1,-1):
                X=T*(sg,1,1);ok=(X[:,:,0].max(1)>x0)&(X[:,:,0].min(1)<x1)&(np.abs(X[:,:,2]-z).min(1)<rm+.5)
                X,B=X[ok],A[ok]
                if not len(X):continue
                g=np.array([(a,b,1-a-b) for a in np.linspace(0,1,9) for b in np.linspace(0,1,9) if a+b<=1.001])
                Y=np.einsum('gk,nkj->ngj',g,X);r=np.hypot(Y[:,:,1]-c['rayon'],Y[:,:,2]-z)
                h=(Y[:,:,0]>x0+.005)&(Y[:,:,0]<x1-.005)&(r<rm-.004)&(r>c['rayon']*.72)
                for q in set(B[h.any(1),3]):
                    s=h&(B[:,3]==q)[:,None];y=Y[s];pen=(rm-r[s]).max()
                    R.append('  ROUE %s essieu%d %s %s/%s penetre %.3f  x%.2f..%.2f y%.2f..%.2f z%+.2f..%+.2f (%d)'%(i,k,'g' if sg>0 else 'd',n,M[q],pen,y[:,0].min(),y[:,0].max(),y[:,1].min(),y[:,1].max(),(y[:,2]-z).min(),(y[:,2]-z).max(),s.any(1).sum()))
    return R
if __name__=='__main__':
    P=sorted(glob.glob(D+'*.pk'));P=[p for p in P if len(sys.argv)<2 or p.split('/')[-1][:-3] in sys.argv[1:]]
    with Pool(4) as q:
        for R in q.imap(un,P):
            for r in R:print(r)
