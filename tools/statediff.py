"""Dwords that differ between two save states and look like addresses of the process they were made in:
python tools/statediff.py A.bbstate B.bbstate"""
import ctypes, struct, sys
from ctypes import wintypes as w
cab = ctypes.WinDLL('cabinet')
def load(p):
    d = open(p, 'rb').read(); n = struct.unpack_from('<I', d, 8)[0]; at = 60; out = {}
    h = ctypes.c_void_p(); assert cab.CreateDecompressor(3, None, ctypes.byref(h))
    for _ in range(n):
        va, size, packed = struct.unpack_from('<3I', d, at); at += 12
        buf = ctypes.create_string_buffer(size); got = ctypes.c_size_t()
        assert cab.Decompress(h, d[at:at+packed], ctypes.c_size_t(packed), buf, ctypes.c_size_t(size), ctypes.byref(got)); at += packed
        out[va] = buf.raw
    return out
def host(v): return 0x10000 <= v < 0x80000000 and not 0x400000 <= v < 0x800000 and not 0x1FC00000 <= v < 0x26000000
def native(v): return 0x800000 <= v < 0x1FC00000 or 0x60000000 <= v < 0x7FFF0000
a, b = load(sys.argv[1]), load(sys.argv[2])
for va in a:
    if va not in b: print('span %08X only in A' % va); continue
    x, y = a[va], b[va]; n = min(len(x), len(y)); c = 0; k = 0
    for i in range(0, n - 3, 4):
        p, q = struct.unpack_from('<I', x, i)[0], struct.unpack_from('<I', y, i)[0]
        if p != q:
            c += 1
            if native(p) and native(q) and not 0x559300 <= va + i < 0x559e00 and k < 200: k += 1; print('  %08X: %08X %08X' % (va + i, p, q))
    print('span %08X %d bytes (%d), %d dwords differ' % (va, len(x), len(y), c))
