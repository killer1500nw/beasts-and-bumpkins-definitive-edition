"""tools/advisor.py OUT.h [PREVIEW.png BASE.png]: what makes the royal advisor of a face of the game's:
cap and plume, gray hair and beard, ermine and chain. Drawn here, of nothing but shapes; the face
itself comes from the player's game when it runs. Needs Pillow and numpy."""
import sys, math
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
W, H, UP, Z = 102, 118, 16, 8           # UP: rows above the game's picture; drawn Z times as large
rng = np.random.RandomState(7)
out = np.zeros((H, W, 4), float)
yy, xx = np.mgrid[0:H, 0:W].astype(float); yy -= UP
def smooth(points, n=14):               # a closed curve through them
    p = np.array(points, float); r = []
    for i in range(len(p)):
        a, b, c, d = p[i - 1], p[i], p[(i + 1) % len(p)], p[(i + 2) % len(p)]
        for t in np.linspace(0, 1, n, endpoint=False):
            r.append(.5 * ((2 * b) + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    return r
def mask(points, curve=True):
    im = Image.new('L', (W * Z, H * Z)); q = smooth(points) if curve else points
    ImageDraw.Draw(im).polygon([(x * Z, (y + UP) * Z) for x, y in q], fill=255)
    return np.asarray(im.resize((W, H), Image.BOX), float) / 255
def line(points, width):
    im = Image.new('L', (W * Z, H * Z)); d = ImageDraw.Draw(im); n = len(points)
    for i in range(n - 1):
        (x, y), (u, v) = points[i], points[i + 1]
        for t in np.linspace(0, 1, 40):
            r = (width if not callable(width) else width((i + t) / (n - 1))) * Z / 2; a, b = (x + (u - x) * t) * Z, (y + (v - y) * t + UP) * Z
            d.ellipse((a - r, b - r, a + r, b + r), fill=255)
    return np.asarray(im.resize((W, H), Image.BOX), float) / 255
def bend(points, n=8):
    p = [points[0]] + list(points) + [points[-1]]; r = []
    for i in range(1, len(p) - 2):
        a, b, c, d = map(lambda q: np.array(q, float), p[i - 1:i + 3])
        for t in np.linspace(0, 1, n, endpoint=False): r.append(tuple(.5 * ((2 * b) + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3)))
    return r + [tuple(points[-1])]
def ramp(v, colors):                    # 0 dark to 1 light
    c = np.array(colors, float); v = np.clip(v, 0, 1) * (len(c) - 1); i = np.minimum(v.astype(int), len(c) - 2); f = (v - i)[..., None]
    return c[i] * (1 - f) + c[i + 1] * f
def round_(m, soft):                    # light on it as on something round, from the upper left
    im = Image.fromarray((m * 255).astype('uint8')); b = np.asarray(im.filter(ImageFilter.GaussianBlur(soft)), float) / 255
    gy, gx = np.gradient(b); return .5 + (gx * .7 + gy) * soft * .9
def put(m, rgb, edge=None):
    if edge is not None:
        g = np.asarray(Image.fromarray((m * 255).astype('uint8')).filter(ImageFilter.MaxFilter(3)), float) / 255
        put((g > .5) * 1., np.ones((H, W, 3)) * edge)
    m = (m > .5)[..., None]; out[..., :3] = np.where(m, rgb, out[..., :3]); out[..., 3:] = np.where(m, 1, out[..., 3:])
grain = rng.rand(H, W) - .5
PURPLE = [(38, 0, 44), (74, 0, 78), (110, 2, 114), (146, 4, 148), (186, 40, 190)]
GOLD = [(96, 44, 0), (176, 88, 0), (232, 140, 8), (255, 190, 40), (255, 240, 130)]
GRAY = [(58, 56, 60), (96, 94, 98), (138, 136, 140), (180, 178, 186), (226, 226, 238)]
ERMINE = [(120, 116, 128), (176, 172, 184), (214, 212, 222), (240, 240, 248)]
# robe and ermine
robe = mask([(3, 103), (5, 95), (14, 88), (30, 82), (51, 86), (72, 82), (88, 88), (97, 95), (99, 103)], True)
put(robe, ramp(round_(robe, 5) * .8 + .1 * np.sin(xx * .55 + yy * .2) + grain * .16, PURPLE), (24, 0, 28))
for s in (-1, 1):
    m = mask([(51 + s * x, y) for x, y in ((13, 74), (22, 78), (35, 82), (43, 89), (41, 97), (30, 96), (20, 95), (10, 103), (1, 103), (3, 95), (9, 86))])
    put(m, ramp(round_(m, 4) + .22 + grain * .2 - .1 * (np.sin(xx * 1.3 + yy * .9) > .75), ERMINE), (52, 48, 58))
    for x, y in ((18, 84), (28, 86), (37, 90), (22, 91), (32, 92), (11, 92)):
        put(line([(51 + s * x, y - 1.6), (51 + s * (x + .4), y + 1.4)], lambda t: 1.5 + t * 1.3), np.ones((H, W, 3)) * (30, 26, 32))
# chain and medal
for s in (-1, 1):
    c = bend([(51 + s * 26, 83), (51 + s * 19, 91), (51 + s * 9, 96), (51, 97)], 7)
    for k, (x, y) in enumerate(c[::2]): m = line([(x, y), (x + .1, y)], 3.4); put(m, ramp(round_(m, 1.2) + .1, GOLD), (70, 30, 0))
m = line([(51, 97), (51.1, 97)], 10); put(m, ramp(round_(m, 2.4) + .05, GOLD), (70, 30, 0))
m = line([(51, 97), (51.1, 97)], 4.6); put(m, ramp(round_(m, 1.4), [(70, 0, 0), (150, 0, 8), (220, 24, 24), (255, 150, 130)]))
# hair by the ears
for s in (-1, 1):
    m = mask([(50.5 + s * x, y) for x, y in ((14, 20), (20.5, 21), (21.5, 28), (20, 35), (17.4, 37), (16, 30), (13.6, 26))])
    put(m, ramp(.5 + .3 * np.sin(xx * 1.9 - s * yy * .7) + grain * .4, GRAY), (40, 38, 42))
m = mask([(33, 20), (51, 17), (69, 20), (67, 26), (60, 26.5), (51, 27.5), (42, 26.5), (35, 26)])
put(m, ramp(.45 + .3 * np.sin(xx * 1.7) + grain * .4, GRAY))
# beard, moustache, brows
m = mask([(43.5, 66), (47, 68.5), (51, 67.5), (55, 68.5), (59, 66), (60.5, 73), (57, 82), (53, 89), (50.5, 92), (48.5, 88), (45, 81), (42, 73)])
put(m, ramp(.48 + .32 * np.sin((xx - 51) * 1.5 * (1 + (yy - 66) / 30) + np.sin(yy * .35)) + (74 - yy) * .008 + grain * .3, GRAY), (44, 42, 46))
for s in (-1, 1):
    c = bend([(51 + s * .8, 58), (51 + s * 6, 59), (51 + s * 12, 62.5), (51 + s * 17, 61.5), (51 + s * 20, 57)])
    m = line(c, lambda t: 5.2 * (1 - t) ** .7 + 1.3); put(m, ramp(.62 + .28 * np.sin(yy * 2.1 + s * xx * .6) + grain * .3, GRAY), (52, 48, 52))
    c = bend([(51 + s * 3.4, 30.6), (51 + s * 8, 28), (51 + s * 13.5, 30.5)])
    m = line(c, lambda t: 3.2 - 1.2 * t); put(m, ramp(.6 + .3 * np.sin(xx * 2.4) + grain * .4, GRAY))
# plume (behind the band), cap, band
c = bend([(68, 20), (77, 10), (85, -1), (92, -9), (97, -7), (96, 1)])
m = line(c, lambda t: 3 + 9 * math.sin(math.pi * min(1, t * 1.08)) ** .8)
put(m, ramp(.72 + .3 * np.sin((xx + yy * .55) * 1.55) + grain * .2 - (yy > 6) * .1, [(110, 104, 120), (170, 166, 182), (220, 218, 230), (255, 255, 255)]), (56, 50, 62))
put(line(c[:-6], 1.1), np.ones((H, W, 3)) * (150, 140, 150))
cap = mask([(29, 20), (22, 12), (22, 1), (33, -9), (50, -13), (67, -11), (79, -3), (83, 8), (79, 18), (72, 22), (51, 17)])
fold = .13 * np.sin((xx - 51) * .33 * (1 + (18 - yy) * .012) + .6) + .1 * np.sin(np.hypot(xx - 78, yy - 20) * .55)
put(cap, ramp(round_(cap, 8) * .95 + .03 + fold + grain * .15, PURPLE), (24, 0, 28))
band = mask([(28, 17), (39, 14), (51, 13), (63, 14), (74, 17), (73, 25), (62, 22), (51, 21), (40, 22), (29, 25)])
put(band, ramp(.55 + .33 * np.cos((yy - 18 - ((xx - 51) / 23) ** 2 * 3.4) * .62 + .6) + grain * .14, GOLD), (76, 34, 0))
for x, y, c in ((51, 17, 'r'), (41, 18, 'g'), (61, 18, 'g'), (32.5, 20.6, 'r'), (69.5, 20.6, 'r')):
    m = line([(x, y), (x + .1, y)], 5.6 if x == 51 else 4)
    put(m, ramp(round_(m, 1.5), [(70, 0, 0), (160, 0, 8), (232, 24, 24), (255, 170, 150)] if c == 'r' else [(0, 50, 20), (0, 110, 44), (30, 190, 80), (190, 255, 200)]), (76, 34, 0))
# few colors, a letter each
a = out[..., 3] > .5; im = Image.fromarray(np.where(a[..., None], out[..., :3], 0).clip(0, 255).astype('uint8'))
c = out[..., :3].clip(0, 255)
pal = np.array([k for r in (PURPLE, GOLD, GRAY, ERMINE) for i in range(len(r) - 1) for k in (r[i], tuple(np.mean(r[i:i + 2], 0)))] +
               [r[-1] for r in (PURPLE, GOLD, GRAY, ERMINE)] + [(255, 255, 255), (24, 0, 28), (52, 48, 58), (76, 34, 0), (30, 26, 32), (110, 104, 120), (150, 140, 150),
                (90, 0, 4), (160, 0, 8), (232, 24, 24), (255, 160, 140), (0, 60, 24), (0, 110, 44), (30, 190, 80), (190, 255, 200)]).astype(int)
ix = ((c[:, :, None] - pal[None, None]) ** 2).sum(-1).argmin(-1)
L = [chr(c) for c in range(35, 127) if chr(c) not in '\\?"'][:len(pal)]
rows = [''.join(L[ix[y, x]] if a[y, x] else ' ' for x in range(W)) for y in range(H)]
with open(sys.argv[1], 'w', newline='\n') as f:
    f.write('/* What makes the royal advisor of a face of the game\'s (ddraw.c): tools/advisor.py drew it. */\nenum { ADV_W = %d, ADV_H = %d, ADV_UP = %d };\n' % (W, H, UP))
    f.write('static const char k_adv_letters[] = "%s";\nstatic const uint32_t k_adv_color[] = {' % ''.join(L)); f.write(', '.join('0x%02X%02X%02X' % tuple(c) for c in pal)); f.write(' };\n')
    f.write('static const char* const k_adv[ADV_H] = {\n' + ''.join('    "%s",\n' % r for r in rows) + '};\n')
if len(sys.argv) > 3:
    b = Image.open(sys.argv[3]).convert('RGB'); c = Image.new('RGB', (W, H), (16, 90, 16)); c.paste(b, (0, UP))
    n = np.asarray(c).copy(); n[a] = pal[ix[a]]; c = Image.fromarray(n); o = Image.new('RGB', (W * 7 + W * 2, H * 7)); o.paste(c.resize((W * 7, H * 7), 0), (0, 0)); o.paste(c.resize((W * 2, H * 2), 0), (W * 7, 0)); o.save(sys.argv[2])
