# expat's own tests, & one of its examples with the library as it's installed
tools="$tools posix-xsi port"
build() {
	. /usr/lib/port.sh
	d=../expat-$version
	c17 -o elements $d/examples/elements.c -l expat
	echo '<a><b x="1">text</b><c/></a>' | ./elements >out
	printf 'a\n\tb\n\tc\n' | cmp - out
	if echo '<a><b></a>' | ./elements >out 2>&1; then echo "<a><b></a> is not XML"; exit 1; fi
	grep -q 'mismatched tag' out
	# its tests look inside the library, so they have one of their own, made with XML_TESTING. The settings are those that were installed
	cp /usr/include/expat_config.h $d/
	# one test wants 1 GiB, which CPU=wasm doesn't have. On mingw it makes do with less, so have it do that here too
	edit $d/tests/basic_tests.c 's/^#if defined(__MINGW32__) .*/#if 1/'
	cc -include port/bsd.h -D XML_TESTING -I $d -I $d/lib -o runtests $d/tests/*.c \
		$d/lib/xcs.c $d/lib/xmlparse.c $d/lib/xmltok.c $d/lib/xmlrole.c $d/lib/random_getentropy.c -l m
	./runtests
}
