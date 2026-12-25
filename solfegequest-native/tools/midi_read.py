import struct
def vlq(b,i):
    v=0
    while True:
        c=b[i];i+=1;v=(v<<7)|(c&0x7f)
        if c<0x80: return v,i
def parse(path):
    b=open(path,'rb').read()
    assert b[:4]==b'MThd'
    fmt,ntr,div=struct.unpack('>HHH',b[8:14]); i=14
    tracks=[]; tempos=[]; ts=[]
    for tn in range(ntr):
        assert b[i:i+4]==b'MTrk'; ln=struct.unpack('>I',b[i+4:i+8])[0]; j=i+8; end=j+ln; i=end
        t=0; run=0; on={}; notes=[]; name=''; prog=None
        while j<end:
            dt,j=vlq(b,j); t+=dt; st=b[j]
            if st==0xff:
                ty=b[j+1]; l,k=vlq(b,j+2); data=b[k:k+l]; j=k+l
                if ty==0x51: tempos.append((t,int.from_bytes(data,'big')))
                elif ty==0x58: ts.append((t,data[0],2**data[1]))
                elif ty==3: name=data.decode('latin1')
                continue
            if st in (0xf0,0xf7):
                l,k=vlq(b,j+1); j=k+l; continue
            if st&0x80: run=st; j+=1
            ev=run&0xf0; ch=run&15
            if ev in (0x80,0x90,0xa0,0xb0,0xe0):
                d1,d2=b[j],b[j+1]; j+=2
                if ev==0x90 and d2>0: on.setdefault((ch,d1),[]).append((t,d2))
                elif ev in (0x80,0x90):
                    if on.get((ch,d1)): s,v=on[(ch,d1)].pop(0); notes.append((s/div,(t-s)/div,d1,v,ch))
            else:
                if ev==0xc0: prog=b[j]
                j+=1
        tracks.append({'name':name,'notes':sorted(notes),'prog':prog})
    return div,tracks,tempos,ts
