"""tools/netdiff.py A B: where two copies' worlds (--net-dump) first differ, field by field."""
import struct, sys
def rd(f):
    d = open(f, 'rb').read(); at = 0; w = {}
    while at + 16 <= len(d):
        e, t, s, n = struct.unpack_from('<4I', d, at); at += 16
        b = d[at:at+0x4100]; at += 0x4100; o = {}
        if at + n * 0x13E > len(d): break
        for _ in range(n): o[struct.unpack_from('<I', d, at)[0]] = d[at+4:at+0x13E]; at += 0x13E
        c = d[at:at+442368]; at += 442368; w[e, t] = (s, b, o, c)
    return w
a, b = rd(sys.argv[1]), rd(sys.argv[2]); ks = sorted(set(a) & set(b)); print(len(ks), 'in common')
seen = {}; seed = None
for k in ks:
    x, y = a[k], b[k]
    if x[0] != y[0] and not seed: seed = k; print('seed differs from', k)
    if x[1] != y[1]:
        for i in range(0x4100):
            if x[1][i] != y[1][i]: seen.setdefault(('block', hex(i % 0xD00 & ~3)), (k, i // 0xD00, x[1][i], y[1][i]))
    if x[3] != y[3]:
        for i in range(0, 442368, 12):
            if x[3][i:i+12] != y[3][i:i+12]:
                for j in (0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11):
                    if x[3][i+j] != y[3][i+j]: seen.setdefault(('cell', j), (k, (i//12%192, i//12//192), x[3][i:i+12].hex(), y[3][i:i+12].hex()))
    if x[2].keys() != y[2].keys(): seen.setdefault(('objects', ''), (k, sorted(set(x[2]) ^ set(y[2]))[:5], '', ''))
    for i in x[2]:
        p, q = x[2][i], y[2].get(i)
        if q and p != q:
            for j in range(0x13A):
                if p[j] != q[j]: seen.setdefault(('object', hex(j)), (k, '%d type %d owner %d' % (i, p[0xD4], p[0xF7]), p[j], q[j]))
if len(sys.argv) < 4 or 1:
  for f, v in sorted(seen.items(), key=lambda z: z[1][0])[:60]:
    if f[0] != 'object' or int(f[1] or '0', 16) not in {*range(0xA6, 0xC6), *range(0x120, 0x12E), 0x58, 0x59, 0x5A, 0x138}: print(f, v)
if len(sys.argv) > 3:                       # ... and from an epoch on, without what the picture and the selection put there
    e = int(sys.argv[3]); skip = set(range(0xA6, 0xC6)) | set(range(0x120, 0x12E)) | {0x58, 0x59, 0x5A, 0x5B, 0x138}; n = 0
    for k in ks:
        if k[0] != e: continue
        x, y = a[k], b[k]
        for i in x[2]:
            p, q = x[2][i], y[2].get(i)
            d = [j for j in range(0x13A) if q and p[j] != q[j] and j not in skip]
            if d and n < 45: n += 1; print(k, i, 'type', p[0xD4], 'job', p[0xF4], 'tile', p[0xD8], p[0xD9], {hex(j): (p[j], q[j]) for j in d[:8]})
