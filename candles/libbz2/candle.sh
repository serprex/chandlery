# bzip2's library. It has no programs, bzip2 has those: name it in tools, & build with c17 -l bz2
version=1.0.8
source='https://sourceware.org/pub/bzip2/bzip2-1.0.8.tar.gz ab5a03176ee106d3f0fa90e381da478ddae405918153cca248e682cd0c4a2269'
tools=posix-xsi
build() {
	mkdir -p "$root/usr/include" "$root/usr/lib"
	cd bzip2-$version
	c17 -c -D _XOPEN_SOURCE=800 blocksort.c bzlib.c compress.c crctable.c decompress.c huffman.c randtable.c
	ar -rc "$root/usr/lib/libbz2.a" *.o
	cp bzlib.h "$root/usr/include/"
}
