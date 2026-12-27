"""Extract ISO9660 files from the MODE2/2352 data track. usage: extract_disc.py image.bin outdir"""
import sys,struct,os
f=open(sys.argv[1],'rb'); out=os.path.abspath(sys.argv[2])
def sec(n):
    f.seek(n*2352); s=f.read(2352)
    return s[16:2064] if s[15]==1 else s[24:2072]
def rd(l,n): return b''.join(sec(l+i) for i in range((n+2047)//2048))[:n]
p=sec(16); print(p[:6],p[40:72],p[813:830]); r=p[156:190]
def walk(l,n,path):
    d=rd(l,n); i=0
    while i<n:
        L=d[i]
        if not L: i=(i//2048+1)*2048; continue
        e=d[i:i+L]; i+=L; nm=e[33:33+e[32]]
        if nm in(b'\0',b'\1'): continue
        nm=nm.decode('latin1').split(';')[0]
        assert not set(nm)&set('/\\:') and nm!='..'
        a,s=struct.unpack('<I',e[2:6])[0],struct.unpack('<I',e[10:14])[0]
        q=os.path.join(path,nm); y=e[18]
        if e[25]&2: os.makedirs(q,exist_ok=True); walk(a,s,q)
        else:
            open(q,'wb').write(rd(a,s)); print(f'{s:>10} {1900+y}-{e[19]:02}-{e[20]:02} {os.path.relpath(q,out)}')
walk(struct.unpack('<I',r[2:6])[0],struct.unpack('<I',r[10:14])[0],out)
