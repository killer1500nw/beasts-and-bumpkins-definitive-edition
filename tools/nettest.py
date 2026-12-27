"""tools/nettest.py PORT: what a stranger might send a host. The host must live on and refuse it all."""
import socket, struct, sys, os, time, random
port = int(sys.argv[1]); random.seed(3)
def conn():
    s = socket.create_connection(('127.0.0.1', port), 5); s.settimeout(3); return s
def frame(t, b=b''): return struct.pack('<IB', len(b), t) + b
def drain(s):
    try:
        n = 0
        while True:
            d = s.recv(65536)
            if not d: return n, 'closed'
            n += len(d)
    except socket.timeout: return n, 'open'
    except OSError as e: return n, 'reset'
tests = {
 'noise': os.urandom(4000), 'huge length': struct.pack('<IB', 0xFFFFFFFF, 2), 'http': b'GET / HTTP/1.0\r\n\r\n',
 'order before hello': frame(8, b'\0'*36), 'hello, wrong build': frame(2, b'BBN1' + b'\0'*4 + b'\0'*32 + b'x'*24), 'short hello': frame(2, b'BBN1'),
 'pings': b''.join(frame(11, os.urandom(4)) for _ in range(500)), 'empty': b'' }
for n, d in tests.items():
    s = conn(); 
    try: s.sendall(d)
    except OSError: pass
    print('%-20s %s' % (n, drain(s))); s.close()
many = [conn() for _ in range(30)]; print('30 at once: ok'); time.sleep(1); [s.close() for s in many]
