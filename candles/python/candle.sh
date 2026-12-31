# CPython, with most of its library. Modules in C are linked in. There's no pip, ssl, readline, or tkinter
#   python FILE.py       or -c 'print(1)', or by itself for a prompt
# sh is for os.system & subprocess. ctypes has to be told the right types: a call with wrong ones, or too many, is a TypeError.
# Only a function whose restype was never set can have no result: then ctypes gives 0. With restype None it can give an int or a pointer.
# CDLL(None) has libc, & CDLL of an .o file made by c17 has what's in that
version=3.15.3
source="https://github.com/python/cpython/archive/refs/tags/v$version.tar.gz bb2fa99ef74684419b75463a854c8c057307dec7751fc27b91efa0a1961b4ed5
https://www.sqlite.org/2026/sqlite-autoconf-3510200.tar.gz fbd89f866b1403bb66a143065440089dd76100f2238314d92274a082d4f2b7bb"
needs='base wash posix'
tools='posix-xsi port zlib libbz2 liblzma libexpat libzstd libffi ncurses'
run=python
short=${version%.*}
flags="-include ../include/waxos.h -D Py_BUILD_CORE -D Py_BUILD_CORE_BUILTIN -D NDEBUG -I . -I Include -I Include/internal
	-I Include/internal/mimalloc -I Python -I Modules/_io -I Modules/_hacl -I Modules/_hacl/include -I Modules/_multiprocessing"
# what its Makefile gives only to some files: names.h is for core & getpath.c
names() {
	{
		printf '#define %s "%s"\n' PREFIX /usr EXEC_PREFIX /usr VERSION $short VPATH . PLATLIBDIR lib PYTHONFRAMEWORK '' \
			SOABI cpython-$(echo $short | tr -d .) ABIFLAGS '' PLATFORM waxos
		echo '#define PYTHONPATH NULL'
	} >names.h
	# what configure doesn't find, as these are in port, or are for modules it leaves out
	for x in FFI_CLOSURE_ALLOC FFI_PREP_CIF_VAR FFI_PREP_CLOSURE_LOC GETHOSTBYNAME GETHOSTBYADDR NCURSESW CURSES_H NCURSES_H PANEL_H PANELW TERM_H \
		CURSES_FILTER CURSES_GETMOUSE CURSES_HAS_KEY CURSES_IMMEDOK CURSES_IS_PAD CURSES_IS_TERM_RESIZED CURSES_RESIZETERM CURSES_RESIZE_TERM CURSES_SYNCOK CURSES_TYPEAHEAD CURSES_USE_ENV CURSES_WCHGAT CURSES_ESCDELAY CURSES_SET_ESCDELAY CURSES_TABSIZE CURSES_SET_TABSIZE; do echo "#define HAVE_$x 1"; done >>pyconfig.h
	printf '#define %s 1\n' PY_SQLITE_HAVE_SERIALIZE _Py_FFI_SUPPORT_C_COMPLEX >>pyconfig.h
}

settings() {
	# test has no -a & -o since Issue 8, & never had ==
	edit configure '/test .* -[ao] /{
		s/ -a / \&\& test /g
		s/ -o / || test /g
	}
	s/^\([	 ]*\)-o /\1|| test /
	s/^\([	 ]*\)-a /\1\&\& test /
	/test .* == /s/ == / = /g
	s/ -a \\$/ \&\& test \\/
	s/^    MACHDEP="$ac_md_system$ac_md_release"/    MACHDEP=waxos/'
	port-configure --without-ensurepip --disable-shared --disable-test-modules --with-system-expat --without-mimalloc
}
patches() {
	# only GNU C drops the comma before no args
	edit Parser/pegen.h 's/msg, \.\.\.) \(_PyPegen\|\\\)/...) \1/
		s/msg, ##__VA_ARGS__/__VA_ARGS__/'
	# C17 can't initialize an array with no length in a struct
	edit Objects/dictobject.c '/^static PyDictKeysObject empty_keys_struct = {/{
		s/.*/static struct {\
	Py_ssize_t dk_refcnt;\
	uint8_t dk_log2_size, dk_log2_index_bytes, dk_kind;\
	uint32_t dk_version;\
	Py_ssize_t dk_usable, dk_nentries;\
	char dk_indices[8];\
} empty_keys_struct = {/
	}
	s/^#define Py_EMPTY_KEYS .*/#define Py_EMPTY_KEYS ((PyDictKeysObject *)\&empty_keys_struct)/'
	# waxos has no thread to give this to, only a process or a group
	edit Modules/fcntlmodule.c '/F_OWNER_TID/d'
	# what it doesn't count is 0
	edit Modules/resource.c 's/PyLong_FromLong(ru\.ru_[a-z]*)/PyLong_FromLong(0)/'
	edit Modules/_hacl/Lib_Memzero0.c '/#warning/d'
	# descriptors can't be sent to another process, so multiprocessing has to use spawn
	edit Lib/multiprocessing/reduction.py "s/hasattr(socket, 'SCM_RIGHTS')/False/"
	stacks
	numbers
	wrongs
	# those configure left out. _remote_debugging reads memory of other processes
	edit Modules/Setup.stdlib '/^_remote_debugging /d
		s/^#\(_ctypes\|_decimal\|_zstd\|_curses\|_curses_panel\|_sqlite3\) /\1 /'
}
# Python has to know where each thread's stack ends, as what's past that is other memory. C that recurses with little in memory would get to the
# kernel's limit of 256K calls first. So where Python looks how deep it is, DEEPER uses some of the stack, till the func returns
stacks() {
	# 0 is right for a main thread whose stack wasn't moved
	edit Python/ceval.c 's/^#if defined(_Py_LINKER_THREAD_STACK_SIZE)/_Thread_local uintptr_t stack_low;\
&/
		s/^    \*base = top_addr - Py_C_STACK_SIZE;/    *base = stack_low;/
		s/^    if (_Py_EnterRecursiveCallTstate(tstate, "")) {/    (void)alloca(10 << 10); \/\/ it has 2000 locals\
&/
		s/^int Py_EnterRecursiveCall(/int (Py_EnterRecursiveCall)(/'
	edit Python/thread_pthread.h 's/^    void \*arg;/&\
    size_t size;/
		s/^    void \*func_arg = callback->arg;/&\
    extern _Thread_local uintptr_t stack_low;\
    stack_low = (uintptr_t)\&callback + 256 - callback->size;/
		s/^    callback->arg = arg;/&\
    callback->size = tss;/'
	# a call can take more than the 8 KiB it's set for
	edit Include/internal/pycore_pythonrun.h 's/_PyOS_LOG2_STACK_MARGIN 11/_PyOS_LOG2_STACK_MARGIN 14/'
	edit Include/ceval.h 's/^PyAPI_FUNC(int) Py_EnterRecursiveCall(.*/&\
#define Py_EnterRecursiveCall(where) (DEEPER, Py_EnterRecursiveCall(where))/'
	edit Include/internal/pycore_ceval.h 's/^extern _PyInterpreterFrame\* _PyEval_GetFrame(void);/#define _Py_EnterRecursiveCallTstate(tstate, where) (DEEPER, _Py_EnterRecursiveCallTstate(tstate, where))\
#define _Py_EnterRecursiveCall(where) (DEEPER, _Py_EnterRecursiveCall(where))\
&/'
	# these look in a loop
	edit Objects/exceptions.c 's/if (_Py_EnterRecursiveCall(/if ((_Py_EnterRecursiveCall)(/'
	edit Python/crossinterp_data_lookup.h 's/if (!_Py_EnterRecursiveCallTstate(/if (!(_Py_EnterRecursiveCallTstate)(/'
	edit Python/Python-ast.c 's/if (_Py_EnterRecursiveCall(/if ((_Py_EnterRecursiveCall)(/
		s/^    int isinstance;/&\
    DEEPER, DEEPER, DEEPER, DEEPER;/'
	edit Objects/object.c 's/^    intptr_t margin = _Py_RecursionLimit_GetMargin(tstate);/    DEEPER;\
&/'
}
# _PyStackRef is a struct of one number, & c17 has all structs in memory. The interpreter is much faster, & takes less stack, with only the number
numbers() {
	edit Include/internal/pycore_structs.h '/^typedef union _PyStackRef {/,/^} _PyStackRef;/c\
typedef uintptr_t _PyStackRef;'
	number='s/(_PyStackRef){ *\.bits = \(.*[^ ]\) *}/((_PyStackRef)(\1))/
		s/^static const _PyStackRef PyStackRef_NULL = .*/#define PyStackRef_NULL ((_PyStackRef)PyStackRef_NULL_BITS)/
		s/^static const _PyStackRef \(PyStackRef_[A-Z]*\) = { *\.bits = \(.*[^ ]\) *};/#define \1 ((_PyStackRef)(\2))/
		s/\([])A-Za-z]\)\.bits/\1/g'
	for f in list gc tuple; do edit Include/internal/pycore_$f.h '/^union _PyStackRef;/d
		s/union _PyStackRef \*/uintptr_t */'; done
	for f in Include/internal/pycore_stackref.h Python/ceval.c Objects/dictobject.c; do edit $f "$number"; done
}
# ctypes raises TypeError for a call with wrong types, which would end the program. It takes a function to give an int if the program never
# said what it gives, so then it's also tried as one with no result. One it said gives nothing is also tried as one that gives an int
wrongs() {
	edit Modules/_ctypes/_ctypes.c 's/^                       info->flags,/                       info->flags | (self->restype || info->argtypes ? 0 : FUNCFLAG_GUESS),/'
	edit Modules/_ctypes/ctypes.h 's/^#define FUNCFLAG_PYTHONAPI .*/&\
#define FUNCFLAG_GUESS 0x1000/
		# wasm has no more params
		s/^\( *#define CTYPES_MAX_ARGCOUNT\) 1024/\1 1000/'
	edit Modules/_ctypes/callproc.c 's/^    ffi_cif cif;/&\
    ffi_status called;/
		s/^ *ffi_call(&cif, (void \*)pProc, resmem, avalues);/    called = ffi_try_call(\&cif, (void *)pProc, resmem, avalues);\
    if (called == FFI_BAD_ARGTYPE \&\& (restype == \&ffi_type_void || (flags \& FUNCFLAG_GUESS))) {\
        cif.rtype = restype == \&ffi_type_void ? \&ffi_type_sint : \&ffi_type_void;\
        cif.call = NULL;\
        *(ffi_arg *)resmem = 0;\
        called = ffi_try_call(\&cif, (void *)pProc, resmem, avalues);\
    }/
		s/^    if ((flags & FUNCFLAG_PYTHONAPI) && PyErr_Occurred())/    if (called != FFI_OK) {\
        if (called == FFI_BAD_ARGTYPE)\
            PyErr_SetString(PyExc_TypeError, "the function has other types than argtypes, restype, \& the arguments say");\
        else\
            PyErr_SetString(PyExc_RuntimeError, "no room to call a function of these types");\
        return -1;\
    }\
&/'
}
# static FILE: the lines of a Setup file for modules that are linked in
static() { awk '/^\*/ { on = $1 == "*static*"; next } on && NF && !/^#/' "$1"; }
# inittab SETUP..: config.c, which lists those modules
inittab() {
	for f; do static "$f"; done | awk '
		FNR == NR { name[++n] = $1; next }
		{ print }
		/ADDMODULE MARKER 1/ { for (i = 1; i <= n; i++) print "extern PyObject* PyInit_" name[i] "(void);" }
		/ADDMODULE MARKER 2/ { for (i = 1; i <= n; i++) print "{\"" name[i] "\", PyInit_" name[i] "}," }' - Modules/config.c.in
}
# sources SETUP: their C files
sources() { static "$1" | awk '{ for (i = 2; i <= NF; i++) if ($i ~ /\.c$/) print "Modules/" $i }' | sort -u; }
# core: the C files that all three programs have
core() {
	awk '/^(PEGEN_OBJS|POBJS|TOKENIZER_OBJS|PYTHON_OBJS|OBJECT_OBJS)=/ { on = 1 }
		on { for (i = 1; i <= NF; i++) if ($i ~ /^[A-Za-z].*\.o$/) print substr($i, 1, length($i) - 1) "c" }
		!/\\$/ { on = 0 }' Makefile.pre.in
	echo Parser/myreadline.c Python/dynload_shlib.c Modules/main.c Modules/gcmodule.c Modules/getbuildinfo.c
	sources Modules/Setup.bootstrap
}
# compile DIR FLAGS FILE..: 8 files to each cc, & 16 of those at a time. FLAGS are for only these files
compile() {
	to=$1 with=$2
	shift 2
	mkdir -p $to
	echo "$@" | tr ' ' '\n' | xargs -P 16 -n 8 sh -c 'set -e
		for f; do n=$(echo "${f%.c}" | tr / -); cc -c '"$(echo $flags $with)"' -o "'$to'/$n.o" "$f"; done' sh
}
link() { out=$1; shift; cc -o "$out" "$@" -l m; }
freeze() {
	inittab Modules/Setup.bootstrap >small.c
	compile o/core '-include names.h' $(core)
	compile o/small '' small.c Programs/_freeze_module.c Modules/getpath_noop.c
	link freeze o/core/*.o o/small/*.o
	mkdir -p Python/frozen_modules
	for n in importlib._bootstrap importlib._bootstrap_external zipimport; do
		./freeze $n Lib/$(echo $n | tr . /).py Python/frozen_modules/$n.h
	done
	./freeze getpath Modules/getpath.py Python/frozen_modules/getpath.h
	compile o/boot '-include names.h' Programs/_bootstrap_python.c Modules/getpath.c
	link boot o/core/*.o o/small/small.o o/boot/*.o
	echo none >pybuilddir.txt
	awk '/^\t\$\(FREEZE_MODULE\) / { sub(/\$\(srcdir\)\//, "", $3); print $2, $3, $4 }' Makefile.pre.in >tofreeze
	while read -r args; do ./boot Programs/_freeze_module.py $args; done <tofreeze
}
interpreter() {
	inittab Modules/Setup.bootstrap Modules/Setup.stdlib >Modules/config.c
	hacl=$(for f in Hash_MD5 Hash_SHA1 Hash_SHA2 Hash_SHA3 Hash_Blake2s Hash_Blake2b HMAC Streaming_HMAC; do echo Modules/_hacl/Hacl_$f.c; done)
	mpd=Modules/_decimal
	compile o/mpd "-I $mpd/libmpdec -D CONFIG_32=1 -D ANSI=1" $mpd/_decimal.c $(ls $mpd/libmpdec/*.c | grep -Ev '/(mpsignal|bench.*)\.c$')
	compile o/dbm '-D USE_NDBM' Modules/_dbmmodule.c
	sql=../sqlite-autoconf-3510200
	compile o/sql "-I $sql" $(ls Modules/_sqlite/*.c)
	(cd $sql && cc -c -include port/bsd.h -D SQLITE_OMIT_LOAD_EXTENSION -D SQLITE_OMIT_WAL -D SQLITE_MAX_MMAP_SIZE=0 \
		-D SQLITE_ENABLE_FTS5 -D SQLITE_ENABLE_MATH_FUNCTIONS sqlite3.c)
	compile o/path '-include names.h' Modules/getpath.c
	cp ../main.c Programs/python.c
	wa ../stack.wa o/stack.o
	compile o/python '' Programs/python.c Modules/config.c Python/frozen.c Modules/_hacl/Lib_Memzero0.c $hacl \
		$(sources Modules/Setup.stdlib | grep -Ev '/(_decimal|_sqlite)/|_dbmmodule')
	link python o/core/*.o o/mpd/*.o o/dbm/*.o o/sql/*.o o/path/*.o o/python/*.o o/stack.o $sql/sqlite3.o -l z -l bz2 -l lzma -l expat -l zstd -l ffi -l panelw -l ncursesw
}
library() {
	to=$root/usr/lib/python$short
	mkdir -p "$to/lib-dynload" "$root/bin"
	# what sysconfig says of the build
	./python -S -m sysconfig --generate-posix-vars
	./python Tools/build/generate-build-details.py $(cat pybuilddir.txt)/build-details.json
	cp $(cat pybuilddir.txt)/_sysconfig* $(cat pybuilddir.txt)/build-details.json "$to/"
	(cd Lib && find . -type f ! -path '*/__pycache__/*' ! -path './test/*' ! -path './idlelib/*' ! -path './tkinter/*' ! -path './turtledemo/*' \
		! -path './ensurepip/*' ! -name turtle.py ! -path '*/_ios_support.py' ! -path '*/_android_support.py' ! -path './pydoc_data/_pydoc.css.orig' |
		pax -r -w "$to")
	# for modules in C, with port's cc
	mkdir -p "$root/usr/include/python$short"
	(cd Include && find . -name '*.h' ! -path './internal/*' | pax -r -w "$root/usr/include/python$short")
	cp pyconfig.h "$root/usr/include/python$short/"
	# without this dir python warns at each start. A candle can't have an empty one
	echo 'Modules in C can be here, as NAME.so, which cc -c -I /usr/include/python'$short' -o NAME.so NAME.c makes' >"$to/lib-dynload/README"
	cp python "$root/bin/python$short"
	strip "$root/bin/python$short"
	# without these the first import of asyncio takes seconds. They aren't checked against the .py files, as a candle doesn't keep times
	(cd "$to" && find . -name '*.py' | xargs -P 16 -n 40 env PYTHONHOME="$root/usr" "$root/bin/python$short" -m compileall -q \
		--invalidation-mode unchecked-hash -s . -p "/usr/lib/python$short")
	for n in python python3; do printf '#!/bin/sh\nexec python%s "$@"\n' $short >"$root/bin/$n"; done
}
build() {
	. /usr/lib/port.sh
	cd cpython-$version
	settings
	names
	patches
	freeze
	interpreter
	library
}
