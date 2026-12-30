"""tools/peek.py STATE: the game's memory in a save state; from Python: M(path).u8/u16/u32/s(va)."""
import ctypes, os, struct, sys
def back(s, lib):
    end = 4 + struct.unpack_from('<I', s, 0)[0]; p = 4; lit = end; was = 0; out = bytearray()
    while p < end:
        v = []
        for _ in range(3):
            x = k = 0
            while True:
                c = s[p]; p += 1; x |= (c & 127) << k; k += 7
                if c < 128: break
            v.append(x)
        at = was + (v[2] >> 1 ^ -(v[2] & 1))
        out += s[lit:lit + v[0]]; lit += v[0]; out += lib[at:at + v[1]]; was = at + v[1]
    return bytes(out + s[lit:])
class M:
    def __init__(self, path):
        d = open(path, 'rb').read(); cab = ctypes.WinDLL('cabinet'); h = ctypes.c_void_p()
        assert cab.CreateDecompressor(3, None, ctypes.byref(h))
        n = struct.unpack_from('<I', d, 8)[0]; o = 16 + 32 + 12; self.sp = []; lib = b''
        small = d[:4] == b'BBS2'                            # without what is in the game's boxes: src/runtime/shrink.c
        if small:
            k = struct.unpack_from('<I', d, o)[0]; o += 4
            for i in range(k):
                lib += open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'game', d[o:o+16].split(b'\0')[0].decode()), 'rb').read(); o += 24
        for i in range(n):
            at, size, packed = struct.unpack_from('<III', d, o); o += 12
            whole, stream = size, 0
            if small: stream = struct.unpack_from('<I', d, o)[0]; o += 8; size = stream or size
            out = ctypes.create_string_buffer(size); got = ctypes.c_size_t()
            assert cab.Decompress(h, d[o:o+packed], ctypes.c_size_t(packed), out, ctypes.c_size_t(size), ctypes.byref(got)), i
            o += packed; self.sp.append((at, back(out.raw, lib) if stream else out.raw)); assert len(self.sp[-1][1]) == whole
    def b(self, a, n):
        for at, m in self.sp:
            if at <= a < at + len(m): return m[a-at:a-at+n]
        raise KeyError(hex(a))
    def u8(self, a): return self.b(a, 1)[0]
    def u16(self, a): return struct.unpack('<H', self.b(a, 2))[0]
    def u32(self, a): return struct.unpack('<I', self.b(a, 4))[0]
    def s(self, a): return self.b(a, 40).split(b'\0')[0].decode('latin1')
