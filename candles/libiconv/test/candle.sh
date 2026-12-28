# upstream's tests that compare each encoding with a table of all it has
tools="$tools posix port"
build() {
	cd ../libiconv-$version/tests
	echo "#define ICONV_CONST" >config.h
	echo "#define set_binary_mode(fd, mode)" >binary-io.h
	for t in table-from table-to; do cc -I . -I /usr/include/libiconv -o $t $t.c -l iconv; done
	n=0
	for c in $(sed -n '/^check-extra:/q; s/^	$(SHELL) $(srcdir)\/check-stateless $(srcdir) \([^ ]*\).*/\1/p' Makefile.in); do
		sh ./check-stateless . $c || { echo "$c isn't as it should be"; exit 1; }
		n=$((n + 1))
	done
	[ $n -gt 60 ]
}
