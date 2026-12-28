# zlib, a library that packs & unpacks gzip, zlib & raw deflate. It has no programs: name it in tools, & build with c17 -l z
version=1.4
source='https://github.com/madler/zlib/releases/download/v1.4/zlib-1.4.tar.gz 02dd159783677a749c04adbdd02b55b8a2bcc7e054f51b76b549199a916ad584'
tools='posix-xsi port'
build() {
	mkdir -p "$root/usr/include" "$root/usr/lib"
	cd zlib-$version
	CC=cc ./configure --static
	make libz.a
	cp libz.a "$root/usr/lib/"
	cp zlib.h zconf.h "$root/usr/include/"
}
