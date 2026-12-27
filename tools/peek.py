"""tools/peek.py STATE: the game's memory in a save state; from Python: M(path).u8/u16/u32/s(va)."""
import ctypes, struct, sys
class M:
    def __init__(self, path):
        d = open(path, 'rb').read(); cab = ctypes.WinDLL('cabinet'); h = ctypes.c_void_p()
        assert cab.CreateDecompressor(3, None, ctypes.byref(h))
        n = struct.unpack_from('<I', d, 8)[0]; o = 16 + 32 + 12; self.sp = []
        for i in range(n):
            at, size, packed = struct.unpack_from('<III', d, o); o += 12
            out = ctypes.create_string_buffer(size); got = ctypes.c_size_t()
            assert cab.Decompress(h, d[o:o+packed], ctypes.c_size_t(packed), out, ctypes.c_size_t(size), ctypes.byref(got)), i
            o += packed; self.sp.append((at, out.raw))
    def b(self, a, n):
        for at, m in self.sp:
            if at <= a < at + len(m): return m[a-at:a-at+n]
        raise KeyError(hex(a))
    def u8(self, a): return self.b(a, 1)[0]
    def u16(self, a): return struct.unpack('<H', self.b(a, 2))[0]
    def u32(self, a): return struct.unpack('<I', self.b(a, 4))[0]
    def s(self, a): return self.b(a, 40).split(b'\0')[0].decode('latin1')
