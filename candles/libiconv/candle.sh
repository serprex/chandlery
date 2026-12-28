# GNU libiconv, a library that changes text from one encoding to another. waxos's own iconv only knows ASCII & UTF-8.
# It has no programs: name it in tools, & build with cc -I /usr/include/libiconv -l iconv
version=1.19
source='https://ftp.gnu.org/gnu/libiconv/libiconv-1.19.tar.gz 88dd96a8c0464eca144fc791ae60cd31cd8ee78321e67397e25fc095c4a19aa6'
tools='posix-xsi port'
build() {
	mkdir -p "$root/usr/include/libiconv" "$root/usr/lib"
	cd libiconv-$version
	port-configure --disable-shared --disable-nls
	cc -c -D HAVE_CONFIG_H -I . -I include -I lib -I libcharset/include lib/iconv.c libcharset/lib/localcharset.c
	ar -rc "$root/usr/lib/libiconv.a" iconv.o localcharset.o
	# waxwing has an iconv.h too
	cp include/iconv.h "$root/usr/include/libiconv/"
}
