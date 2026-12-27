"""Annotated disassembly of the game.  dis.py ADDR[:N] ...  |  dis.py -i Import...  (functions calling an import)  |  dis.py -x ADDR (references)"""
import sys,os,json,bisect,pefile
from capstone import Cs,CS_ARCH_X86,CS_MODE_32
H=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
p=pefile.PE(os.path.join(H,'game','BEASTS.EXE')); m=p.get_memory_mapped_image(); B=0x400000
imp={i.address:(i.name or b'#').decode() for d in p.DIRECTORY_ENTRY_IMPORT for i in d.imports}
cat=json.load(open(os.path.join(H,'work','functions.json')))['functions']
st=sorted(f['address'] for f in cat if f.get('entry_kind')!='alias')
md=Cs(CS_ARCH_X86,CS_MODE_32)
import re
def note(o):
    r=[]
    for h in re.findall(r'0x[0-9a-f]{6}\b',o):
        v=int(h,16)
        if v in imp: r.append(imp[v])
        elif 0x482000<=v<0x48e000:
            s=m[v-B:v-B+60].split(b'\0')[0]
            if len(s)>2 and all(32<=c<127 for c in s): r.append(repr(s.decode()))
    return '   ; '+' '.join(r) if r else ''
def fn(a): 
    i=bisect.bisect_right(st,a)-1; return st[i], st[i+1] if i+1<len(st) else 0x481a00
def show(a,n=400):
    s,e=fn(a)
    print('== sub_%08X (%d bytes)'%(s,e-s))
    for k,(x,_,mn,o) in enumerate(md.disasm_lite(m[a-B:e-B],a)):
        if k>=n: print('  ...'); break
        print('%x %s %s%s'%(x,mn,o,note(o)))
if __name__=='__main__':
    A=sys.argv[1:]
    if A[0] in('-i','-x'):
        want=[hex(k)[2:] for k,v in imp.items() if v in A[1:]] if A[0]=='-i' else [a.replace('0x','').lstrip('0') for a in A[1:]]
        for w in want:
            v=int(w,16); b=v.to_bytes(4,'little'); i=-1; hits=set()
            while (i:=m.find(b,i+1,0x81a00))>=0 and i<0x81a00: hits.add('%x(sub_%x)'%(i+B,fn(i+B)[0]))
            for q in range(0x1000,0x81a00):
                if m[q] in(0xe8,0xe9) and q+5+int.from_bytes(m[q+1:q+5],'little',signed=True)==v-B: hits.add('call@%x(sub_%x)'%(q+B,fn(q+B)[0]))
            print(imp.get(v,w),*sorted(hits))
    else:
        for a in A:
            a,_,n=a.partition(':'); show(int(a,16),int(n or 400))
