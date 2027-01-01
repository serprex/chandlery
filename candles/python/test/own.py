# what upstream's tests in candle.sh don't cover: modules that are linked in, processes, & signals
import bz2, compression.zstd as zstd, ctypes, curses, dbm.ndbm, decimal, hashlib, lzma, multiprocessing, os, signal, sqlite3, subprocess, sys, threading, time, zlib
import xml.etree.ElementTree as ET

def double(x): return x * 2

if __name__ == '__main__':
    assert sys.platform == 'waxos'
    data = b'some text ' * 999
    for m in zlib, bz2, lzma, zstd: assert m.decompress(m.compress(data)) == data
    assert sqlite3.connect(':memory:').execute('select 6 * 7').fetchone() == (42,)
    assert str(decimal.Decimal(2).sqrt()) == '1.414213562373095048801688724'
    assert hashlib.sha256(b'').hexdigest().startswith('e3b0c442')
    assert ET.fromstring('<a><b/></a>')[0].tag == 'b'
    libc = ctypes.CDLL(None)
    # each call & callback here has the same types, so they don't use up the functions a program can make
    order = ctypes.CFUNCTYPE(ctypes.c_int, *[ctypes.POINTER(ctypes.c_int)] * 2)
    for _ in range(2000):
        some = (ctypes.c_int * 3)(3, 1, 2)
        libc.qsort(some, 3, 4, order(lambda a, b: a[0] - b[0]))
        assert [*some] == [1, 2, 3]
    # it was never told that free gives nothing, & what abs gives can be ignored. Other wrong types are errors
    libc.malloc.restype = ctypes.c_void_p
    assert libc.free(ctypes.c_void_p(libc.malloc(9))) == 0
    # a union by value, which is passed as its largest member
    class Value(ctypes.Union): _fields_ = [("i", ctypes.c_int), ("p", ctypes.c_void_p)]
    assert libc.sigqueue(os.getpid(), 0, Value(i=7)) == 0
    libc.abs.restype = None
    assert libc.abs(-1) is None
    libc.abs.restype = ctypes.c_double
    for f, args in (libc.abs, (1,)), (libc.free, ()), (libc.strlen, (b'a', 2)), (ctypes.CFUNCTYPE(ctypes.c_int)(1 << 30), ()):
        try: f(*args)
        except TypeError: pass
        else: assert False, f
    assert subprocess.run(['tr', 'a', 'b'], input=b'abc', capture_output=True).stdout == b'bbc'
    assert os.popen('echo hi').read() == 'hi\n'
    if not (pid := os.fork()): os._exit(3)
    assert os.waitstatus_to_exitcode(os.waitpid(pid, 0)[1]) == 3
    got = []
    signal.signal(signal.SIGALRM, lambda *a: got.append(1))
    signal.setitimer(signal.ITIMER_REAL, 0.05)
    time.sleep(0.2)
    assert got
    ts = [threading.Thread(target=got.append, args=(i,)) for i in range(20)]
    for t in ts: t.start()
    for t in ts: t.join()
    assert len(got) == 21
    with multiprocessing.Pool(2) as p: assert p.map(double, [1, 2]) == [2, 4]
    print('own.py is fine')
