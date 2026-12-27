import struct
d=open(__file__.replace('tools/rd.py','').replace('rd.py','../')+'game/BEASTS.EXE','rb').read()
pe=struct.unpack_from('<I',d,0x3c)[0]; n=struct.unpack_from('<H',d,pe+6)[0]; o=pe+24+struct.unpack_from('<H',d,pe+20)[0]
S=[struct.unpack_from('<IIII',d,o+40*i+8) for i in range(n)]
def rd(va,l):
    r=va-0x400000
    for vs,rva,rs,ro in S:
        if rva<=r<rva+max(vs,rs): return d[ro+r-rva:ro+r-rva+l]
def sw(idxva,cnt,first,lo,hi):
    idx=rd(idxva,cnt); k=max(idx)
    for base in range(idxva-4*(k+1)-3,idxva-4*(k+1)+1):
        t=struct.unpack('<%dI'%(k+1),rd(base,4*(k+1)))
        if all(lo<x<hi for x in t): break
    by={}
    for i,c in enumerate(idx): by.setdefault(c,[]).append(i+first)
    for c,v in sorted(by.items()): print('%X'%t[c], ' '.join(hex(x) for x in v))
