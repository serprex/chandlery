# xz, unxz, xzcat, lzma, unlzma & lzcat
from=liblzma
needs=wash
tools='posix-xsi port liblzma'
build() {
	cd xz-$version
	# its own getopt_long, as POSIX has none
	cp lib/getopt.in.h lib/getopt.h
	cc -D HAVE_CONFIG_H -D LOCALEDIR='""' -I /usr/include/lzma -I src/common -I lib -o "$root/bin/xz" src/xz/*.c lib/getopt*.c \
		$(ls src/common/tuklib_*.c | grep -Ev 'physmem|cpucores|cgroup') -l lzma
	# elsewhere these are links, & xz goes by the name it's called with
	while read -r name flags; do printf '#!/bin/sh\nexec xz %s "$@"\n' "$flags" >"$root/bin/$name"; done <<-E
		unxz -d
		xzcat -dc
		lzma --format=lzma
		unlzma --format=lzma -d
		lzcat --format=lzma -dc
	E
}
