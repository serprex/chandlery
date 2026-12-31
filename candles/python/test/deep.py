# C recursion of each kind ends in RecursionError, in main & in a thread
import threading, sys, json, pickle, ast, copy, os
def nest(n, f, x):
    for i in range(n): x = f(x)
    return x
def attr():
    class A:
        def __getattr__(s, n): return getattr(s, n + "x")
    A().y
def rep():
    class B:
        def __repr__(s): return repr(s)
    repr(B())
big = 200000
tests = {
 'attr': attr, 'repr self': rep,
 'repr list': lambda: repr(nest(big, lambda x: [x], [])),
 'json out': lambda: json.dumps(nest(big, lambda x: [x], [])),
 'json in': lambda: json.loads('[' * big + ']' * big),
 'pickle': lambda: pickle.dumps(nest(big, lambda x: [x], [])),
 'compare': lambda: nest(big, lambda x: [x], []) == nest(big, lambda x: [x], []),
 'hash': lambda: hash(nest(big, lambda x: (x,), ())),
 'compile': lambda: compile('-' * big + '1', 'x', 'eval'),
 'compile +': lambda: compile('+'.join(['a'] * big), 'x', 'eval'),
 'ast': lambda: compile(ast.Expression(nest(5000, lambda x: ast.UnaryOp(ast.USub(), x, lineno=1, col_offset=0), ast.Constant(1, lineno=1, col_offset=0))), 'x', 'eval'),
 'isinstance': lambda: isinstance(1, nest(big, lambda x: (x,), (str,))),
 'deepcopy': lambda: copy.deepcopy(nest(big, lambda x: [x], [])),
 'free': lambda: nest(big, lambda x: [x], []) and None,
 'free mixed': lambda: nest(big, lambda x: {'a': (x,)}, []) and None,
}
def go(where):
    for n, f in tests.items():
        if len(sys.argv) > 1 and n not in sys.argv[1:]: continue
        print(where, n, end=': ', flush=True)
        try: f(); print('fine', flush=True)
        except (RecursionError, MemoryError, SyntaxError) as e: print(type(e).__name__, str(e)[:70], flush=True)
go('main')
t = threading.Thread(target=go, args=('thread',)); t.start(); t.join()
