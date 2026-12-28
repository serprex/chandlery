# flex, which writes scanners in C & C++ from patterns. lex has less, but needs nothing else
#   flex -o scan.c scan.l
# A scanner without %option noyywrap or a yywrap of its own is built with c17 -l l, as with lex
version=2.7.27
source='https://github.com/westes/flex/releases/download/v2.7.27/flex-2.7.27.tar.gz f879034ee6878327c88efd6f61a715437113d5a6e072644a652f5461e13a97b3'
needs=gnum4
tools='posix-xsi port gnum4'
build() {
	cd flex-$version
	# bootstrap builds it twice, to have it scan its own scanner. The one upstream made is there
	acl_cv_path_LD=/bin/ld M4=/bin/gm4 port-configure --prefix=/usr --disable-nls --disable-bootstrap
	# Issue 8 took it out
	echo '#define isascii(c) ((unsigned)(c) < 128)' >>src/config.h
	(cd src && make flex)
	cp src/flex "$root/bin/"
	strip "$root/bin/flex"
	mkdir -p "$root/usr/include"
	cp src/FlexLexer.h "$root/usr/include/"
}
