"""tools/statelook.py STATE [player...]: the things of each village in a save state."""
import ctypes, struct, sys, collections
c = ctypes.windll.cabinet
def load(path):
    b = open(path, 'rb').read(); mem = {}; at = 60
    n = struct.unpack_from('<I', b, 8)[0]; h = ctypes.c_void_p(); assert c.CreateDecompressor(3, None, ctypes.byref(h))
    for _ in range(n):
        a, size, packed = struct.unpack_from('<3I', b, at); at += 12
        out = ctypes.create_string_buffer(size); got = ctypes.c_size_t()
        assert c.Decompress(h, b[at:at+packed], packed, out, size, ctypes.byref(got)); at += packed; mem[a] = out.raw
    return mem
def rd(mem, va, n):
    for a, d in mem.items():
        if a <= va < a + len(d): return d[va-a:va-a+n]
if __name__ == '__main__':
    m = load(sys.argv[1]); base = struct.unpack('<I', rd(m, 0x553F90, 4))[0]
    names = {}
    for p in map(int, sys.argv[2:] or '01234'):
        k = collections.defaultdict(list)
        for i in range(5000):
            o = rd(m, base + i*0x13A, 0x13A)
            if struct.unpack_from('<I', o)[0] and o[0xF7] == p: k[o[0xD4]].append((o[0xD8], o[0xD9]))
        print('village', p, 'block', rd(m, 0x554FBC + p*0xD00, 0x60).hex(' ', 4))
        for t in sorted(k): print('  type', t, len(k[t]), k[t][:7])
