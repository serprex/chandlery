# bzip2, bunzip2, bzcat & bzip2recover, which gets the blocks that are still whole out of a damaged file
from=libbz2
needs=wash
tools='posix-xsi port libbz2'
build() {
	. /usr/lib/port.sh
	cd bzip2-$version
	cc -o "$root/bin/bzip2" bzip2.c -l bz2
	# at the end of a file it takes any errno for an error, but stdio can set that when nothing failed
	edit bzip2recover.c 's/errno != 0/ferror(bs->handle)/'
	cc -o "$root/bin/bzip2recover" bzip2recover.c
	# elsewhere these are links, & bzip2 goes by the name it's called with
	printf '#!/bin/sh\nexec bzip2 -d "$@"\n' >"$root/bin/bunzip2"
	printf '#!/bin/sh\nexec bzip2 -dc "$@"\n' >"$root/bin/bzcat"
}
