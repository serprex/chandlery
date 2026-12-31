# libffi's own tests, & own.c. It fails if one does that isn't in differs.txt, or one there doesn't
tools="$tools posix-xsi posix-c-dev"
build() {
	c17 -o own own.c -l ffi
	./own
	cd ../libffi-$version/testsuite
	change() { sed "$2" "$1" >new; ! cmp -s new "$1"; cat new >"$1"; }
	# these call a function with another type of result than it has, which wasm refuses
	change libffi.call/longjmp.c 's/&ffi_type_sint, args/\&ffi_type_void, args/'
	change libffi.complex/cls_complex_struct.inc 's/((void\*(\*)(Cs))/((void(*)(Cs))/'
	for f in libffi.call/struct_ret_discard libffi.closures/cls_struct_double_spill libffi.closures/cls_struct_float_psave \
		libffi.closures/cls_struct_longdouble_hfa libffi.complex/cls_complex_psave; do
		change $f.c 's/__attribute__ ((noinline))//'
	done
	# not those for other CPUs, or for what libffi can only have there: Go's closures, vectors, & stacks that JS changes
	ls libffi.call/*.c libffi.closures/*.c libffi.complex/*.c libffi.threads/*.c libffi.bhaible/test-c*.c | xargs -n 1 -P 32 sh ../../test/one.sh >got
	echo "$(grep -c '^ok ' got) ok"
	grep -v '^ok ' got | sort -k 2 >bad || :
	cat bad
	sed 's/^[^ ]* //; s/:.*//' bad >fails
	sed '/^#/d; /^$/d; s/[: ].*//' ../../test/differs.txt | sort | diff - fails
}
