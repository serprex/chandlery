import asyncio, ctypes, hashlib, math, os, sqlite3, subprocess, sys, threading, zlib
from ctypes import CFUNCTYPE, POINTER, c_double, c_float, c_int, c_longlong

def deep(n): return n and deep(n - 1) + 1
try: deep(10**6)
except RecursionError: print("too deep")
print(math.factorial(20), hashlib.sha256(b"x").hexdigest()[:8], zlib.decompress(zlib.compress(b"hi")))
db = sqlite3.connect(":memory:")
db.create_function("twice", 1, lambda x: x * 2)
print(db.execute("select twice(21)").fetchone())

# C that calls Python, by funcs whose types are only known now
c = ctypes.CDLL(None)
c.pow.restype, c.pow.argtypes = c_double, [c_double, c_double]
print(c.pow(2, 10))
a = (c_int * 5)(5, 3, 1, 4, 2)
c.qsort(a, 5, 4, CFUNCTYPE(c_int, POINTER(c_int), POINTER(c_int))(lambda x, y: x[0] - y[0]))
print(list(a))
print(CFUNCTYPE(c_double, c_double, c_longlong, c_float, c_int)(lambda *a: sum(a))(1.5, 2**40, .25, -1))
def calls():
	for i in range(50):
		# types change, so places in the table are used again for others
		assert CFUNCTYPE(c_int, c_int)(lambda x: x + i)(2) == i + 2
		assert CFUNCTYPE(c_double, c_int, c_double)(lambda x, y: x + y)(i, .5) == i + .5
	done.append(1)
done = []
ts = [threading.Thread(target=calls) for _ in range(4)]
for t in ts: t.start()
for t in ts: t.join()
print(len(done))

async def upper(r, w):
	w.write((await r.readline()).upper())
	await w.drain()
	w.close()
async def main():
	s = await asyncio.start_server(upper, "127.0.0.1", 0)
	async def ask(i):
		r, w = await asyncio.open_connection(*s.sockets[0].getsockname())
		w.write(b"hi%d\n" % i)
		x = await r.readline()
		w.close()
		return x
	print((await asyncio.gather(*map(ask, range(20))))[19])
	s.close()
asyncio.run(main())
print(subprocess.run([sys.executable, "-c", "print(6*7); exit(3)"], capture_output=True))
