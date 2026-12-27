"""tools/refs.py ADDR...: every instruction that names an address, by function."""
import glob, re, sys
for f in sorted(glob.glob('src/recomp/gen/recomp_00*.c')):
    fn = ''
    for l in open(f, encoding='utf-8'):
        m = re.match(r'void (sub_\w+)\(void\)', l) or re.match(r'\S.*\b(sub_\w{8})\(void\)\s*\{?$', l)
        if m: fn = m.group(1)
        m = re.search(r'/\* 0x00(\w{6}): (.*?) \*/', l)
        if m:
            for a in sys.argv[1:]:
                if '0x' + a.lower() in m.group(2): print(a, fn[-6:], m.group(1), m.group(2).replace('dword ptr ', ''))
