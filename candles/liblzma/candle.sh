# XZ's library, which packs & unpacks .xz & .lzma, & unpacks .lz. It has no programs, xz has those: name it in tools, & build with c17 -l lzma
version=5.8.5
source='https://github.com/tukaani-project/xz/releases/download/v5.8.5/xz-5.8.5.tar.gz 7393bd41ebac79c9817547f27b599a55db5574978f5902453f5a9e6665fec789'
tools='posix-xsi port'
build() {
	mkdir -p "$root/usr/include" "$root/usr/lib"
	cd xz-$version
	port-configure --disable-shared --disable-nls
	l=src/liblzma
	cp -R $l/api/lzma.h $l/api/lzma "$root/usr/include/"
	# xz is built with the same settings
	cp config.h "$root/usr/include/lzma/"
	# all but those that make tables, & the small ones, which are in place of others
	cc -c -D HAVE_CONFIG_H -D TUKLIB_SYMBOL_PREFIX=lzma_ -I . -I src/common -I $l/api -I $l/common -I $l/check -I $l/lz -I $l/rangecoder \
		-I $l/lzma -I $l/delta -I $l/simple $(ls $l/*/*.c | grep -Ev '_tablegen|_small|_consts_gen') src/common/tuklib_physmem.c src/common/tuklib_cpucores.c
	ar -rc "$root/usr/lib/liblzma.a" *.o
}
