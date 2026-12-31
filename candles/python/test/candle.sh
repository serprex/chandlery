# own.py, deep.py, & some of upstream's tests. Most of upstream's others pass too, but they take minutes
tools="$tools posix-xsi port"
upstream='grammar builtin dict long float generators coroutines exceptions re json zlib sqlite3 decimal threading_local select poll fork1 struct datetime'
build() {
	eval "$(sed -n '/^version=/p' ../candle.sh)"
	export PYTHONDONTWRITEBYTECODE=1
	python own.py
	# each kind of deep recursion has to end in an error Python can catch
	python deep.py >deep
	[ $(grep -c ': ' deep) = 30 ]
	mkdir up
	cp -R ../cpython-$version/Lib/test up/
	# a module in C, which is loaded. dlopen can't do _Thread_local
	src=../cpython-$version
	sed 's/^_Py_thread_local //' $src/Modules/_ctypes/_ctypes_test.c >ct.c
	cc -c -I /usr/include/python${version%.*} -I $src/Modules/_ctypes ct.c -o up/_ctypes_test.so
	# python -I can't find test, & there's no _testcapi, which this only has numbers from
	. /usr/lib/port.sh
	edit up/test/test_ctypes/test_callbacks.py 's/assert_python_ok("-c", code)/assert_python_ok("-c", code, PYTHONPATH=support.STDLIB_DIR)/'
	edit up/test/test_ctypes/test_structures.py '/^ *import _testcapi$/d
		s/_testcapi\.INT_MAX/0x7fffffff/
		s/_testcapi\.UINT_MAX/0xffffffff/'
	# these pass too many params, or a struct where the function takes 2 doubles, on purpose. That's a TypeError
	for t in first from_param_result_refcount 'issue18060_*'; do skip="$skip -i test_$t"; done
	{
		for t in $upstream; do echo test_$t; done
		(cd up/test/test_ctypes && ls test_*.py | sed 's/^/test_ctypes./; s/\.py$//')
	} | PYTHONPATH=$PWD/up xargs -P 20 -n 1 sh -c 'python -m test '"$skip"' $1 >$1.out 2>&1 || { cat $1.out; exit 1; }' sh
}
