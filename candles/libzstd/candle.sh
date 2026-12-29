# Zstandard's library. It has no programs, zstd has those: name it in tools, & build with c17 -l zstd
version=1.6.0
source='https://github.com/meta/zstd/releases/download/v1.6.0/zstd-1.6.0.tar.gz 2ba599ae2a257976278e7e71e998433a387bfd18aa7b78678229fd5d84f5e9b8'
tools=posix-xsi
build() {
	mkdir -p "$root/usr/include" "$root/usr/lib"
	cd zstd-$version/lib
	c17 -c -D _XOPEN_SOURCE=800 -D __inline=inline -D XXH_NAMESPACE=ZSTD_ -D ZSTD_MULTITHREAD -D ZSTD_LEGACY_SUPPORT=0 common/*.c compress/*.c decompress/*.c dictBuilder/*.c
	ar -rc "$root/usr/lib/libzstd.a" *.o
	cp zstd.h zstd_errors.h zdict.h "$root/usr/include/"
}
