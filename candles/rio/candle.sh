# rio, Plan 9's window system, from 9front, & what runs in it: acme, sam, & small programs
#   ./run.sh -d -l rio      in waxos's dir, with CANDLES set to this one
#   startrio -s '800 600'   on a screen of that size, not the window's
# The right button's menu has New: drag where the window should be with the right button. Shift & the right button is the middle one.
# drawfs/ has the kernel's part, /dev/draw & /dev/mouse, as a program
from=9c
needs=plan9
tools='posix-xsi 9c'
run=startrio
build() {
	b=$PWD
	p=$b/plan9front
	s=$p/sys/src
	to=$root/wasm/bin
	export P9ROOT=/usr/lib/9c
	mkdir -p "$to/aux" "$root/rc/bin" "$root/lib/font/bit" "$root/sys/lib/plumb" "$root/usr/glenda/lib" port k
	cp LICENSE "$root/lib/rio.LICENSE"
	cp src/startrio src/riostart src/riohelp "$p/rc/bin/window" "$p/rc/bin/label" "$p/rc/bin/wloc" "$root/rc/bin/"
	cp "$p"/sys/lib/plumb/* "$root/sys/lib/plumb/"
	echo include basic >"$root/usr/glenda/lib/plumbing"

	# the font & the files it's made of. Those for Japanese are as large as all else
	font() {
		grep -v /jis/ "$p/lib/font/bit/$1" >font.new
		mkdir -p "$root/lib/font/bit/${1%/*}"
		cp font.new "$root/lib/font/bit/$1"
		sed 1d font.new | while read -r from to f f2; do
			f=${1%/*}/${f2:-$f}
			mkdir -p "$root/lib/font/bit/${f%/*}"
			cp "$p/lib/font/bit/$f" "$root/lib/font/bit/${f%/*}/"
		done
	}
	font vga/unicode.font
	font dejavusans/unicode.12.font

	# the kernel's files include theirs from here
	cp drawfs/*.c drawfs/screen.h "$s"/9/port/devdraw.c "$s"/9/port/devmouse.c "$s"/9/port/dev.c "$s"/9/port/parse.c k/
	cp drawfs/lib.h drawfs/error.h port/
	for f in mem dat fns; do : >k/$f.h; done
	(cd k && 9c -o "$to/drawfs" *.c)

	cd "$s/cmd"
	# acme's logf.c includes it, but uses nothing of it
	: >acme/libsec.h
	for d in rio acme sam; do (cd $d && 9c -I . -o "$to/$d" *.c); done
	(cd samterm && 9c -I . -I ../sam -o "$to/aux/samterm" *.c)
	(cd plumb && 9c -I . -o "$to/plumb" plumb.c && 9c -I . -o "$to/plumber" plumber.c fsys.c match.c rules.c)
	for f in clock colors winwatch; do 9c -o "$to/$f" $f.c; done
	for f in catclock life; do 9c -o "$to/$f" ../games/$f.c; done
}
