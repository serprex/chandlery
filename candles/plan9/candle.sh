# Plan 9's rc, mk, & small tools, from 9front. They run on Plan 9's calls, in the layer p9, so not in waxwing:
#   ./run.sh -l plan9                       rc, in waxos's dir, with CANDLES set to this one
#   ./run.sh -l plan9/test -- rc /test/run.rc    runs its tests
# 9front.patch is what's changed in 9front's source. init.c is ours
from=9c
needs=p9
tools='posix-xsi 9c'
build() {
	b=$PWD
	s=$b/plan9front/sys/src/cmd
	to=$root/wasm/bin
	lib=/usr/lib/9c
	(cd plan9front && patch -p1 <../9front.patch)
	cp src/*.c "$s/"
	mkdir -p "$to" "$root/rc/bin" "$root/rc/lib" "$root/lib" "$root/usr/glenda/lib" "$root/etc/waxos" "$root/sys/lib"
	cp LICENSE "$root/lib/"
	# what 9c will need when it runs there
	cp -R $lib/wasm/* "$root/wasm/"
	cp -R $lib/sys/* "$root/sys/"
	cp plan9front/sys/lib/bclib "$root/sys/lib/"
	cp plan9front/rc/lib/rcmain "$root/rc/lib/"
	for f in broke Kill kill lc slay; do cp "plan9front/rc/bin/$f" "$root/rc/bin/"; done
	cp src/namespace "$root/lib/"
	cp src/profile "$root/usr/glenda/lib/"
	echo /wasm/bin/init >"$root/etc/waxos/start"

	cd "$s"
	rm rc/unix.c
	(cd rc && 9yacc -d syn.y && 9c -DPlan9 -I . -o "$to/rc" *.c)
	(cd grep && 9yacc -d grep.y && 9c -I . -o "$to/grep" *.c)
	(cd mk && 9c -I . -o "$to/mk" *.c)
	# awk has a table of functions that maketab makes from y.tab.h
	(
		cd awk
		mv maketab.c ..
		9yacc -d awkgram.y
		9c -I . -o ../maketab ../maketab.c $lib/host.c
		../maketab >proctab.c
		9c -I . -o "$to/awk" *.c
	)
	for m in diff merge3; do 9c -o "$to/$m" diff/$m.c diff/diff?*.c diff/util.c; done
	(cd exportfs && 9c -I . -o "$to/exportfs" *.c)
	mkdir bc
	(cd bc && 9yacc ../bc.y && 9c -o "$to/bc" y.tab.c)
	for f in ascii basename bind cal cat chgrp chmod cleanname cmp col comm cp date dc dd du echo ecp ed factor fmt freq init join look ls mc mkdir \
		mount mtime mv ns p pr primes ps pwd ramfs read rm sed seq sleep sort split srvfs strings tail tee test time touch tr unicode uniq unmount wc xd yacc; do
		echo $f
	done | xargs -n 1 -P 8 sh -ec '9c -o "$0/$1" "$1.c"' "$to"
}
