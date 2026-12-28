# upstream's tests: what gperf writes is as it was, & c17 compiles it to programs that find the words
tools="$tools posix-sw-dev posix-xsi"
# without clang
source=${source%%
*}
build() {
	cd ../gperf-$version/tests
	# its name is in what it writes
	cp /bin/gperf ../src/
	sed 's/@srcdir@/./; s/@OBJEXT@/o/; s/@[A-Z_]*@//' Makefile.in >Makefile
	make -s CC=c17 check
}
