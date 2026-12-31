"""DEFINITIVE EDITION for under the title's logo: letters of our own, with the
sharp ends of a broad brush, as src/runtime/lettering.h. usage: lettering.py [picture.png]"""
import sys, os
from PIL import Image, ImageDraw, ImageFilter
import numpy as np

H = 21                                    # a letter's height in the picture's pixels
S = 16                                    # drawn that much larger
def curve(p, n=10):                       # 'c' before a point: the line bends there
    out = []
    for i, q in enumerate(p):
        if len(q) == 2: out.append(q); continue
        a, b = p[i - 1][-2:], p[(i + 1) % len(p)][-2:]
        a = ((a[0] + q[1]) / 2, (a[1] + q[2]) / 2) if len(p[i - 1]) == 3 else a
        b = ((b[0] + q[1]) / 2, (b[1] + q[2]) / 2) if len(p[(i + 1) % len(p)]) == 3 else b
        for k in range(n + 1):
            t = k / n; out.append(tuple((1 - t) ** 2 * a[j] + 2 * t * (1 - t) * q[1 + j] + t * t * b[j] for j in (0, 1)))
    return out
c = 'c'
# each letter: how wide, its shapes, its holes; 0 the top, 100 the foot, sharp ends go past both
STEM = [(-9, -9), (c, 6, 2), (17, 1), (c, 15, 40), (18, 76), (c, 17, 95), (5, 112), (c, 5, 90), (3, 60), (c, 3, 25), (-9, -9)]
L = {
 'D': (66, [[(-14, -12), (c, 8, 0), (26, 0), (c, 66, 4), (66, 44), (c, 64, 84), (22, 100), (c, 8, 102), (-6, 114), (c, 5, 92), (4, 55), (c, 4, 18), (-14, -12)]],
           [[(18, 14), (c, 49, 14), (49, 46), (c, 47, 76), (19, 86), (c, 16, 50), (18, 14)]]),
 'E': (54, [STEM, [(6, 1), (c, 34, 5), (58, -8), (c, 50, 8), (47, 21), (c, 34, 14), (14, 17)], [(10, 43), (c, 28, 45), (46, 36), (c, 42, 48), (42, 60), (c, 30, 54), (12, 58)],
            [(4, 84), (c, 30, 88), (60, 74), (c, 50, 90), (46, 106), (c, 30, 97), (4, 102)]], []),
 'F': (50, [STEM, [(6, 1), (c, 34, 5), (60, -9), (c, 51, 8), (48, 22), (c, 34, 14), (14, 17)], [(10, 44), (c, 28, 46), (47, 36), (c, 42, 50), (42, 62), (c, 30, 56), (12, 60)]], []),
 'I': (24, [[(-6, -8), (c, 8, 2), (24, -3), (c, 17, 20), (18, 50), (c, 18, 82), (27, 106), (c, 10, 97), (-6, 105), (c, 4, 80), (4, 50), (c, 4, 18), (-6, -8)]], []),
 'N': (68, [[(-12, -13), (c, 6, -2), (18, 2), (c, 14, 50), (16, 80), (c, 14, 98), (2, 113), (c, 4, 80), (3, 40), (c, 0, 8), (-12, -13)],
            [(4, -6), (18, 2), (c, 36, 40), (62, 84), (60, 112), (c, 36, 76), (10, 28)], [(47, 0), (c, 60, -2), (72, -14), (c, 62, 20), (62, 60), (60, 112), (c, 48, 90), (49, 60), (c, 52, 25), (47, 0)]], []),
 'T': (60, [[(-8, -12), (c, 24, 8), (68, -10), (c, 58, 8), (54, 25), (c, 40, 13), (6, 18), (c, 2, 0), (-8, -12)], [(22, 8), (38, 8), (c, 34, 50), (38, 84), (c, 34, 100), (22, 114), (c, 25, 80), (22, 8)]], []),
 'V': (62, [[(-12, -12), (c, 6, -2), (18, 1), (c, 24, 40), (36, 78), (34, 114), (c, 12, 60), (-12, -12)], [(34, 114), (30, 78), (c, 46, 40), (47, 1), (c, 60, -2), (72, -16), (c, 62, 50), (34, 114)]], []),
 'O': (66, [[(34, -4), (c, 68, 0), (67, 48), (c, 66, 100), (30, 104), (c, -4, 100), (-2, 52), (c, 0, 2), (20, -2), (42, -14), (34, -4)]],
           [[(34, 13), (c, 51, 16), (51, 50), (c, 50, 86), (32, 88), (c, 14, 84), (14, 50), (c, 15, 14), (34, 13)]]),
}
def word(text, gap=11, space=34):
    k = H * S / 100
    wide = sum(L[ch][0] + gap if ch != ' ' else space for ch in text)
    pad = 5 * S
    w, h = int(wide * k) + 2 * pad, int(H * S * 1.34) + pad
    im = Image.new('L', (w, h)); d = ImageDraw.Draw(im); x = pad + 2 * S; top = 4 * S
    wob = [0, 1.5, -1, 1, -1.5, .5, 1, -1, 0, 0, -1, 1.5, -.5, 1, -1, .5, 0, 0]
    for i, ch in enumerate(text):
        if ch == ' ': x += space * k; continue
        width, shapes, holes = L[ch]
        for some, v in ((shapes, 255), (holes, 0)):
            for s in some: d.polygon([(x + (a - 0.05 * (b - 50)) * k, top + (b + wob[i % 18]) * k) for a, b in curve(s)], fill=v)
        x += (width + gap) * k
    return im
im = word('DEFINITIVE EDITION')
im = im.crop((0, 0, im.width // S * S, im.height // S * S))
small = np.asarray(im.resize((im.width // S, im.height // S), Image.BOX))
xs = np.where(small.any(0))[0]; ys = np.where(small.any(1))[0]
small = small[ys[0]:ys[-1] + 1, xs[0]:xs[-1] + 1]
q = (small.astype(int) + 8) // 17         # 0 to 15
h, w = q.shape
rows = [''.join('%x' % v for v in r) for r in q]
here = os.path.dirname(os.path.abspath(__file__))
with open(os.path.join(here, '..', 'src', 'runtime', 'lettering.h'), 'w', newline='\n') as f:
    f.write('/* Made by tools/lettering.py: how much of each pixel the letters cover, 0 to f. */\nenum { LETTERS_W = %d, LETTERS_H = %d };\nstatic const char* const k_letters[LETTERS_H] = {\n' % (w, h))
    f.write(''.join('    "%s",\n' % r for r in rows) + '};\n')
print(w, h)
if len(sys.argv) > 1:
    A = np.asarray(Image.open(sys.argv[2]).convert('RGB')).astype(float).copy(); x0 = 320 - w // 2 - 3; y0 = 139
    a = q / 15.0
    for dx, dy, col, k in ((2, 2, (20, 14, 4), .8), (0, 0, None, 1)):
        for y in range(h):
            v = y / (h - 1); g = np.array(col if col else (255, 226 - 24 * v, 128 - 52 * v))
            r = A[y0 + dy + y, x0 + dx:x0 + dx + w]; r[:] = r * (1 - k * a[y][:, None]) + g * k * a[y][:, None]
    Image.fromarray(A.astype('uint8')).crop((160, 20, 480, 220)).resize((1280, 800), 0).save(sys.argv[1])
