# FreeType, a library that draws the letters of fonts. It has no programs: name it in tools, & build with c17 -l freetype -l m. dejavu has fonts
version=2.15.0
source='https://download.savannah.gnu.org/releases/freetype/freetype-2.15.0.tar.gz 9186627467a616d9a9e3e574748ac0c45fa77398e6364edef3041a8ba8d92f64'
tools='posix-xsi port'
build() {
	. /usr/lib/port.sh
	mkdir -p "$root/usr/include" "$root/usr/lib"
	cd freetype-$version
	# each module has one file that includes its others
	set --
	for m in autofit:autofit bdf:bdf cache:ftcache cff:cff cid:type1cid gzip:ftgzip hvf:hvf lzw:ftlzw pcf:pcf pfr:pfr psaux:psaux \
		pshinter:pshinter psnames:psnames raster:raster sdf:sdf sfnt:sfnt smooth:smooth svg:svg truetype:truetype type1:type1 \
		type42:type42 winfonts:winfnt; do
		set -- "$@" src/${m%:*}/${m#*:}.c
	done
	for f in base init system debug bbox bdf bitmap cid fstype gasp glyph gxval mm otval patent pfr stroke synth type1 winfnt; do
		set -- "$@" src/base/ft$f.c
	done
	objects o -I include -D FT2_BUILD_LIBRARY -- "$@"
	ar -rc "$root/usr/lib/libfreetype.a" o/*.o
	cp -R include/ft2build.h include/freetype "$root/usr/include/"
	rm -r "$root/usr/include/freetype/internal"
}
