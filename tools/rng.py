"""tools/rng.py START END: the game's code between two addresses, one line of asm per instruction, joined."""
import glob, re, sys
a, b = int(sys.argv[1], 16), int(sys.argv[2], 16); out = {}
for f in sorted(glob.glob('src/recomp/gen/recomp_00*.c')):
    for l in open(f, encoding='utf-8'):
        m = re.search(r'/\* 0x(\w{8}): (.*?) \*/', l)
        if m and a <= int(m.group(1), 16) < b: out[int(m.group(1), 16)] = m.group(2)
print(' | '.join('%X %s' % (k & 0xFFFFFF, v.replace('dword ptr ', '').replace('byte ptr ', 'b').replace('word ptr ', 'w')) for k, v in sorted(out.items())))
