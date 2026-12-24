# fusionner.py : reporte ouvrants, commandes, coffres et volant mesurés dans coeur/data/vehicules_1987.json
import os, sys
ICI = os.path.dirname(os.path.abspath(__file__)); sys.path[0] = ''; sys.path.insert(0, os.path.dirname(ICI)); DM = os.environ.get('MAILLAGES', 'maillages') + '/'; os.makedirs(DM, exist_ok=True)
import commandes as CO;W={}
import json,re,pickle,glob,os
S=DM
p=os.path.join(ICI,'../../../coeur/data/vehicules_1987.json');L=open(p).read().split('\n');n=0;v=0;vus=set()
for i,l in enumerate(L):
    m=re.match(r'\s*\{"id": "(\w+)".*"genre"',l)
    if not m or not os.path.exists(S+m[1]+'.pk'):continue
    vus.add(m[1]);d=pickle.load(open(S+m[1]+'.pk','rb'));f=d['fiche']
    l=re.sub(r', "ouvrants": \{.*?\}(?=\}|, ")','',l)
    if d['c']['genre'] in('helico','avion'):
        j=json.dumps([[round(float(x),3) for x in q] for q in d['c']['sieges']]);l,k=re.subn(r'"sieges": \[\[.*?\]\]','"sieges": '+j,l);assert k==1,m[1]
    if f:
        j=l.rstrip(',');assert j.endswith('}');l=j[:-1]+', "ouvrants": '+json.dumps(f)+'}'+(',' if l.endswith(',') else '');n+=1;v+=len(f)
    l=re.sub(r', "commandes": \{.*?\}(?=\}|, ")','',l)
    l=re.sub(r', "coffres": \[\{.*?\}\](?=\}|, ")','',l)
    q=json.load(open(S+m[1]+'.cof')) if os.path.exists(S+m[1]+'.cof') else []
    if q:
        assert not any(x.get('manque') for x in q),m[1]
        j=l.rstrip(',');assert j.endswith('}');l=j[:-1]+', "coffres": '+json.dumps(q)+'}'+(',' if l.endswith(',') else '')
    if d.get('cmd'):
        j=l.rstrip(',');assert j.endswith('}');l=j[:-1]+', "commandes": '+json.dumps(d['cmd'])+'}'+(',' if l.endswith(',') else '')
    l=re.sub(r', "(?:volant|guidon)": \[[^\]]*\]','',l);w,gu=CO.prise(d['L'],d['piv'],d['axes'],'"genre": "deux-roues"' in l or '"genre": "deux_roues"' in l or d['c']['genre'].startswith('deux') or d['c']['id'].startswith('quad'))
    if w:
        j=l.rstrip(',');l=j[:-1]+', "volant": '+json.dumps(w)+'}'+(',' if l.endswith(',') else '');W[m[1]]=(w,gu)
        if gu:j=l.rstrip(',');l=j[:-1]+', "guidon": '+json.dumps(gu)+'}'+(',' if l.endswith(',') else '')
    l=re.sub(r', "(suit|plis)": \{.*?\}(?=\}|, ")','',l)               # pour le rendu : ce qu'un ouvrant emporte (hors vitres de portière, toujours portées), articulation des portes pliantes
    for k,q in (('suit',{a:b for a,b in d['suit'].items() if a[2:]!=b[6:]}),('plis',{a:[round(float(x),4) for x in b[1]] for a,b in d.get('plis',{}).items() if a.startswith('pli_')})):
        if q:j=l.rstrip(',');l=j[:-1]+', "%s": '%k+json.dumps(q)+'}'+(',' if l.endswith(',') else '')
    L[i]=l
print(W)
s='\n'.join(L);json.loads(s);open(p,'w').write(s);print(len(vus),'engins',n,'avec ouvrants',v,'ouvrants')
