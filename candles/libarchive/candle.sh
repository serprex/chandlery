# libarchive, a library that reads & writes archives. It has no programs, bsdtar has those: name it, zlib, liblz4, libbz2 & liblzma in tools, & build with
# c17 -l archive -l z -l lz4 -l bz2 -l lzma. What's packed with zstd can't be read yet
version=3.8.12
source='https://github.com/libarchive/libarchive/releases/download/v3.8.12/libarchive-3.8.12.tar.gz 6f7a14d9988277aa115ef9b6c83a4aaae8e0ff0aa5861ed1e743dbd81f4d7454'
tools='posix-xsi port zlib liblz4 libbz2 liblzma'
build() {
	mkdir -p "$root/usr/include/libarchive" "$root/usr/lib"
	cd libarchive-$version
	# iconv works, but it isn't the one that configure wants if it has no EUC-JP. port's chroot only fails
	am_cv_func_iconv_works=yes ac_cv_func_chroot=no port-configure --disable-shared --without-xml2 --without-expat --without-openssl
	# bsdtar is built with the same settings
	cp config.h "$root/usr/include/libarchive/"
	# all but the files for other systems
	cc -c -include port/bsd.h -I . -I libarchive -D HAVE_CONFIG_H $(ls libarchive/*.c | grep -Ev '_windows|_bhfi|_disk_acl_')
	# with that in it, programs don't need port
	ar -x /usr/lib/libport.a gettimeofday.o
	ar -rc "$root/usr/lib/libarchive.a" *.o
	cp libarchive/archive.h libarchive/archive_entry.h "$root/usr/include/"
}
