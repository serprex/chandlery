# LZ4's lz4, unlz4 & lz4cat
from=liblz4
needs=wash
tools='posix-xsi liblz4'
build() {
	cd lz4-$version/programs
	c17 -I ../lib -D XXH_NAMESPACE=LZ4_ -D _XOPEN_SOURCE=800 -D __unix__ -o "$root/bin/lz4" *.c -l lz4
	# elsewhere these are links, & lz4 goes by the name it's called with
	printf '#!/bin/sh\nexec lz4 -d "$@"\n' >"$root/bin/unlz4"
	printf '#!/bin/sh\nexec lz4 -dcfmq "$@"\n' >"$root/bin/lz4cat"
}
