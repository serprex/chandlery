# expat, a library that reads XML as a stream. It has no programs: name it in tools, & build with c17 -l expat
version=2.11.0
source='https://github.com/libexpat/libexpat/releases/download/R_2_11_0/expat-2.11.0.tar.gz b3e3fcbb629e4d357a9cc0af5b146b85959bcf1cefe87e529d2c0a9234be737f'
tools='posix-xsi port'
build() {
	mkdir -p "$root/usr/include" "$root/usr/lib"
	cd expat-$version
	# it finds its default of 1024 with test -o, which Issue 8 took out
	port-configure --disable-shared --with-getentropy --enable-xml-context=1024 --without-xmlwf --without-examples --without-tests --without-docbook
	cc -c -include port/bsd.h -I . -I lib lib/xcs.c lib/xmlparse.c lib/xmltok.c lib/xmlrole.c lib/random_getentropy.c
	# with that in it, programs don't need port
	ar -x /usr/lib/libport.a gettimeofday.o
	ar -rc "$root/usr/lib/libexpat.a" *.o
	cp expat_config.h lib/expat.h lib/expat_external.h "$root/usr/include/"
}
