# libwebp, a library that reads & writes WebP pictures. It has no programs: name it in tools, & build with c17 -l webp -l m.
# Those that move need -l webpdemux to read & -l webpmux to write, before -l webp
version=1.6.0
source='https://storage.googleapis.com/downloads.webmproject.org/releases/webp/libwebp-1.6.0.tar.gz e4ab7009bf0629fd11982d4c2aa83964cf244cffba7347ecd39019a9e38c4564'
tools='posix-xsi port'
build() {
	. /usr/lib/port.sh
	mkdir -p "$root/usr/include/webp" "$root/usr/lib"
	cd libwebp-$version
	objects o -I . -- src/dec/*.c src/dsp/*.c src/enc/*.c src/utils/*.c sharpyuv/*.c
	objects demux -I . -- src/demux/*.c
	objects mux -I . -- src/mux/*.c
	ar -rc "$root/usr/lib/libwebp.a" o/*.o
	ar -rc "$root/usr/lib/libwebpdemux.a" demux/*.o
	ar -rc "$root/usr/lib/libwebpmux.a" mux/*.o
	for h in types decode encode demux mux mux_types; do cp src/webp/$h.h "$root/usr/include/webp/"; done
}
