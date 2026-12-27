"""tools/build_id.py: a number for what this program does: the lifted game and the
host's sources, whatever the line ends. Two copies may play together when theirs
are the same, a Windows one and a Linux one too (net.c)."""
import glob, hashlib, os, re, sys
top = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
h = hashlib.sha256()
for pat in ('src/recomp/gen/*.c', 'src/recomp/gen/*.h', 'src/runtime/*.c', 'src/runtime/*.h'):
    for f in sorted(glob.glob(os.path.join(top, pat)), key=os.path.basename):
        h.update(os.path.basename(f).encode() + b'\0' + open(f, 'rb').read().replace(b'\r\n', b'\n'))
s = '#define BB_BUILD "%s"\n' % h.hexdigest()
if len(sys.argv) > 1:                       # written only when it is another
    if not os.path.exists(sys.argv[1]) or open(sys.argv[1]).read() != s: open(sys.argv[1], 'w').write(s)
else: print(s, end='')
