# libarchive's programs: bsdtar, bsdcpio, bsdcat & bsdunzip
#   bsdtar -xf FILE       unpacks tar, zip, 7z, rar, cpio, iso, ar & more, by what's in it. What's packed with zstd can't be read yet
#   bsdtar -caf a.zip .   packs, as what the name ends with
#   bsdunzip a.zip        does what unzip does
from=libarchive
tools='posix-xsi port zlib liblz4 libbz2 liblzma libarchive'
build() {
	cd libarchive-$version
	for d in tar cpio cat unzip; do
		cc -I /usr/include/libarchive -I libarchive -I libarchive_fe -I $d -D HAVE_CONFIG_H \
			-o "$root/bin/bsd$d" $(ls $d/*.c | grep -v _windows) libarchive_fe/*.c -l archive -l z -l lz4 -l bz2 -l lzma
	done
}
