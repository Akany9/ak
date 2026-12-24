# cache.py k|ids : maillages montés, une fois par modèle
import os, sys
ICI = os.path.dirname(os.path.abspath(__file__)); sys.path[0] = ''; sys.path.insert(0, os.path.dirname(ICI)); DM = os.environ.get('MAILLAGES', 'maillages') + '/'; os.makedirs(DM, exist_ok=True)
import pickle,traceback,numpy as np,vehicules as v,ouvrants,os
D=DM
R=v.recettes();A=sys.argv[1:];C=v.catalogue()
if A[0].isdigit():
    C=sorted(C,key=lambda c:c['id'])[int(A[0])::4]
    if len(A)>1:C=[c for c in C if not os.path.exists(D+c['id']+'.pk')]
else:C=[c for c in C if c['id'] in A]
for c in C:
    try:
        E=R[c['id']][0](c);E.couleurs,E.second,E.motif=R[c['id']][1:];v.finir(E,c)
        L={}
        for n,q in E.L.items():
            if not q[1]:continue
            L[n]=(np.concatenate(q[0]).astype(np.float32),[tuple(int(i) for i in f) for f in q[1]],np.array(q[2],np.int16),np.array(q[3],np.int8))
        d=dict(c=c,L=L,piv={k:np.array(x) for k,x in E.pivots.items()},axes={k:np.array(x) for k,x in E.axes.items()},suit=dict(getattr(E,'suit',{})),parents=dict(getattr(E,'parents_',{})),table=ouvrants.table(E,c),fiche=ouvrants.fiche(E,c),chenille=getattr(E,'chenille',None))
        import commandes;d['cmd']=commandes.fiche(E);print('    CMD',c['id'],len(d['cmd']),'/',len(getattr(E,'gestes_',{})),'manque',*[n for n in getattr(E,'gestes_',{}) if n not in d['cmd']],flush=True);d['plis']=dict(getattr(E,'plis_',{}));d['reste']=E.reste_;d['emports']=getattr(E,'emports_',[]);d['bouches']=getattr(E,'bouches_',{});d['fixes']=getattr(E,'fixes_',None);d['butees']=E.butees_
        print('#',c['id'],flush=True)
        for x in E.reste_:print('    RESTE',*x,flush=True)
        for k,x in E.butees_.items():print('    BUTEE',k,*x,'gardé %s'%E.courses_.get(k),flush=True)
        pickle.dump(d,open(D+c['id']+'.pk','wb'))
    except Exception as e:print('ECHEC',c['id'],repr(e)[:200],traceback.format_exc().splitlines()[-3].strip(),flush=True)
