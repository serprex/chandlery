# Zstandard's zstd, unzstd, zstdcat & zstdmt, which uses all cores
from=libzstd
needs=wash
tools='posix-xsi port libzstd'
build() {
	. /usr/lib/port.sh
	cd zstd-$version/programs
	# it only counts cores on systems it knows, but sysconf works here too
	edit util.c '/^#elif defined(__NetBSD__)/s/$/ || defined(__unix__)/'
	cc -D __unix__ -D XXH_NAMESPACE=ZSTD_ -D ZSTD_MULTITHREAD -D ZSTD_LEGACY_SUPPORT=0 -o "$root/bin/zstd" *.c -l zstd
	# elsewhere these are links, & zstd goes by the name it's called with
	while read -r name flags; do printf '#!/bin/sh\nexec zstd %s "$@"\n' "$flags" >"$root/bin/$name"; done <<-E
		unzstd -d
		zstdcat -dcfq
		zstdmt -T0
	E
}
