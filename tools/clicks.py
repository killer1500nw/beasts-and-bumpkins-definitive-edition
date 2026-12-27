"""tools/clicks.py SEED FROM_MS TO_MS: random play: villagers, ground, building tiles, pages, scrolling."""
import random, sys
random.seed(int(sys.argv[1])); t, end = int(sys.argv[2]), int(sys.argv[3]); o = []
while t < end and len(o) < 200:
    k = random.random()
    if k < .12: o += ['--click', '%d,445@%d' % (random.choice((20, 62, 103)), t), '--move', '%d,%d@%d' % (random.randint(200, 800), random.randint(80, 400), t + 250)]
    elif k < .17: o += ['--click', '%d,15@%d' % (random.choice((125, 150, 227, 253)), t), '--key', 'ESCAPE@%d' % (t + 500)]
    elif k < .20: o += ['--key', '%s@%d+300' % (random.choice(('A', 'D', 'W', 'S')), t)]
    elif k < .24: o += ['--key', '%s@%d' % (random.choice(('G', 'C', 'F', 'H', 'HOME', 'K', 'X', 'Z', 'V', 'B', 'N', 'P', 'O', 'F1', 'F2', 'F3', 'F4', 'F6', 'F7', 'TAB')), t)]
    elif k < .29: o += ['--wheel', '%d@%d' % (random.choice((-2, -1, -1, 1, 1, 3)), t)]
    elif k < .32: o += ['--key', 'HOME@%d' % t]
    elif k < .50:
        o += ['--drag', '200,60,760,400@%d' % t, '--rclick', '%d,%d@%d' % (random.randint(200, 800), random.randint(80, 400), t + 500)]; t += 500
    elif k < .70: o += ['--rclick', '%d,%d@%d' % (random.randint(200, 800), random.randint(80, 400), t)]
    elif k < .76:                                        # hold to place, take one away again
        x, y = random.randint(250, 600), random.randint(120, 330)
        o += ['--click', '%d,445@%d' % (random.choice((185, 226, 267, 390)), t), '--drag', '%d,%d,%d,%d@%d' % (x, y, x + random.randint(-150, 200), y + random.randint(-60, 80), t + 300), '--rclick', '%d,%d@%d' % (x, y, t + 1300), '--rclick', '%d,%d@%d' % (random.randint(200, 800), random.randint(80, 400), t + 1600)]; t += 1700
    elif k < .80: o += ['--key', 'DEL@%d' % t]
    elif k < .83: o += [random.choice(('--click', '--rclick')), '%d,%d@%d' % (random.randint(20, 150), random.randint(50, 130), t)]
    else: o += ['--click', '%d,%d@%d' % (random.randint(190, 800), random.randint(60, 420), t)]
    t += random.randint(350, 700)
print(' '.join(o))
