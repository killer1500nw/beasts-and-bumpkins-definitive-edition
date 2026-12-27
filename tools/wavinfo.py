"""Loudness per second of a wav: python tools/wavinfo.py F.wav"""
import sys, wave, array
f = wave.open(sys.argv[1]); a = array.array('h', f.readframes(f.getnframes())); n = f.getframerate() * f.getnchannels()
print(f.getframerate(), f.getnchannels(), '%.1fs' % (len(a) / n), 'clipped', sum(abs(v) >= 32767 for v in a))
print(' '.join('%d' % (sum(v * v for v in a[i:i+n:7]) / max(1, len(a[i:i+n:7]))) ** .5 for i in range(0, len(a), n)))
