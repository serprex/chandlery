# The tests of plan9. They need p9, so wick test only builds them, & doesn't run them: see ../candle.sh
needs=plan9
tools='posix-xsi 9c'
build() {
	mkdir -p "$root/test" "$root/wasm/bin"
	cp *.rc "$root/test/"
	9c -o "$root/wasm/bin/ctest" c.c
	9c -o "$root/wasm/bin/threadtest" thread.c
	# 9front's own tests, for 9front.rc. They run the program x in the dir above theirs as ../$O.x
	# It's named bin as wick lets only files in a bin run
	s=../plan9front/sys/src
	to=$root/test/9front/bin
	mkdir -p "$to/diff" "$to/cmd" "$root/adm/timezone" "$root/lib/ndb"
	cp $s/cmd/diff/test/* "$to/diff/"
	for f in date test zones; do cp $s/cmd/test/$f.rc "$to/cmd/"; done
	for f in date pow strchr; do 9c -o "$to/$f" $s/libc/test/$f.c; done
	9c -o "$to/x.seconds" $s/cmd/seconds.c
	for f in date diff merge3 test; do
		printf '#!/bin/rc\nexec /bin/%s $*\n' $f >"$to/x.$f"
	done
	cp ../plan9front/adm/timezone/* "$root/adm/timezone/"
	# test.rc wants a file here that isn't empty
	echo '# for test.rc' >"$root/lib/ndb/common"
}
