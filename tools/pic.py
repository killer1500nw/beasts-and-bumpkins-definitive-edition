"""tools/pic.py STATE OUT.png SCALE ADDR...: the frames of the game's pictures (ADDR holds the picture's address, or =ADDR is it), a row each."""
import struct, sys, zlib, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from peek import M
m = M(sys.argv[1]); z = int(sys.argv[3]); rows = []
o = (8 + 1024 + 768 + 7) & ~7; prim = m.u32(0x20000000 + o + 8 + 72 * 4)
pal = m.u32(prim + 36); P = [tuple(m.b(pal + 8 + 4 * i, 3)) for i in range(256)]
for a in sys.argv[4:]:
    p = int(a[1:], 16) if a[0] == '=' else m.u32(int(a, 16)); n = min(m.u32(p + 0x4c), 64); fr = []
    for i in range(n):
        s = m.u32(p + 0x2fe + 4 * i)
        if not s or s >= 0x26000000: continue
        w, h, bpp, pitch, bits = struct.unpack('<iiiiI', m.b(s + 12, 20)); key = m.u32(s + 40) if m.u32(s + 48) else -1
        fr.append((w, h, [[c if c != key else -1 for c in m.b(bits + y * pitch, w)] for y in range(h)]))
    print(a, n, 'frames', [(w, h) for w, h, _ in fr][:30], 'offset', m.u32(p + 0x54), m.u32(p + 0x58)); rows.append(fr)
W = max(sum(w + 2 for w, _, _ in r) for r in rows); H = sum(max(h for _, h, _ in r) + 2 for r in rows)
img = [[(255, 0, 255)] * W for _ in range(H)]; y0 = 0
for r in rows:
    x0 = 0
    for w, h, px in r:
        for y in range(h):
            for x in range(w):
                img[y0 + y][x0 + x] = P[px[y][x]] if px[y][x] >= 0 else (200, 200, 220)
        x0 += w + 2
    y0 += max(h for _, h, _ in r) + 2
raw = b''.join((b'\0' + b''.join(bytes(c) * z for c in l)) * z for l in img)
ch = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
open(sys.argv[2], 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', W * z, H * z, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw)) + ch(b'IEND', b''))
