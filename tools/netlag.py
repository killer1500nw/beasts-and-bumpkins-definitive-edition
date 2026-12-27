"""tools/netlag.py LISTEN TARGET DELAY_MS JITTER_MS KBYTES_S SECONDS [CUT_AT CUT_FOR]: a slow line on this PC."""
import socket, sys, threading, time, random, collections
lp, tp, delay, jit, kb, life = map(float, sys.argv[1:7]); cut = list(map(float, sys.argv[7:9])) or [1e9, 0]
t0 = time.time(); live = []
off = lambda: cut[0] <= time.time() - t0 < sum(cut)
def pump(a, b):
    q = collections.deque(); done = []
    def rd():
        last = 0; free = 0
        try:
            while True:
                d = a.recv(16384)
                if not d: break
                now = time.time(); free = max(free, now) + len(d) / (kb * 1024)
                last = max(last, free + (delay + random.random() * jit) / 1000); q.append((last, d))
                while free - time.time() > .5: time.sleep(.01)
        except OSError: pass
        done.append(1)
    threading.Thread(target=rd, daemon=True).start()
    try:
        while not (done and not q):
            if q and q[0][0] <= time.time(): b.sendall(q.popleft()[1])
            else: time.sleep(.001)
    except OSError: pass
    for s in (a, b):
        try: s.close()
        except OSError: pass
l = socket.socket(); l.bind(('127.0.0.1', int(lp))); l.listen(5); l.settimeout(.1)
while time.time() - t0 < life:
    if off():
        for s in live:
            try: s.shutdown(2)
            except OSError: pass
            s.close()
        live.clear()
    try: a, _ = l.accept()
    except socket.timeout: continue
    if off(): a.close(); continue
    a.settimeout(None); b = socket.create_connection(('127.0.0.1', int(tp)))
    for s in (a, b): s.setsockopt(6, 1, 1)
    live += [a, b]
    for x, y in ((a, b), (b, a)): threading.Thread(target=pump, args=(x, y), daemon=True).start()
