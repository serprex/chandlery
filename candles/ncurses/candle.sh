# ncurses, a library for programs that draw on the terminal, with panels, menus, & forms. It has no programs: name it in tools, & build with
# c17 -D _XOPEN_SOURCE=800 -l ncursesw, with -l panelw, -l menuw, or -l formw before that if they're used
# The terminals it knows are in the library, so programs need no terminfo files. Others are looked for in /usr/share/terminfo.
# waxos sets TERM to vt100, which has no colors. Programs have them with TERM=xterm-256color, & show more than ASCII
# with LC_ALL=C.UTF-8, if they call setlocale
version=6.6
source='https://invisible-island.net/archives/ncurses/ncurses-6.6.tar.gz 355b4cbbed880b0381a04c46617b7656e362585d52e9cf84a67e2009b749ff11'
tools='posix-xsi port'
terminals='vt100 vt220 ansi dumb linux xterm xterm-color xterm-16color xterm-256color xterm-direct screen screen-256color
	tmux tmux-256color rxvt-256color putty konsole-256color st-256color foot alacritty kitty ghostty'
flags='-I ../../include -I ../ncurses -I . -I ../include -D HAVE_CONFIG_H -D BUILDING_NCURSES -D NDEBUG -D NCURSES_STATIC'
c() { cc $flags "$@"; }
# what its configure & make do in include/
headers() {
	for f in curses.h MKterm.h.awk ncurses_dll.h termcap.h unctrl.h; do sed -f ../../headers.sed $f.in >$f; done
	{ sh ./MKkey_defs.sh Caps Caps-ncurses; cat curses.wide curses.tail; } >>curses.h
	sh ./MKhashsize.sh Caps Caps-ncurses >hashsize.h
	sh ./MKncurses_def.sh ncurses_defs >ncurses_def.h
	sh ./MKparametrized.sh Caps Caps-ncurses >parametrized.h
	awk -f MKterm.h.awk Caps Caps-ncurses >term.h
	sh ./edit_cfg.sh ../../include/ncurses_cfg.h term.h
}
# & in ncurses/, but for fallback.c
sources() {
	caps='../include/Caps ../include/Caps-ncurses'
	c -o make_hash -D USE_BUILD_CC tinfo/make_hash.c
	awk -f tinfo/MKcodes.awk bigstrings=1 $caps >codes.c
	awk -f tinfo/MKnames.awk bigstrings=1 $caps >names.c
	echo | awk -f base/MKunctrl.awk bigstrings=1 >unctrl.c
	sh -e tinfo/MKcaptab.sh awk 1 tinfo/MKcaptab.awk $caps >comp_captab.c
	sh -e tinfo/MKuserdefs.sh awk 1 $caps >comp_userdefs.c
	sh -e tty/MKexpanded.sh "cc -E $flags" >expanded.c
	sh -e base/MKlib_gen.sh "cc -E $flags" awk generated <../include/curses.h >lib_gen.c
	USE_SIGWINCH=1 sh tinfo/MKkeys_list.sh $caps | sort >keys.list
	awk -f base/MKkeyname.awk use_sigwinch=1 bigstrings=1 keys.list >lib_keyname.c
	c -o make_keys -D USE_BUILD_CC tinfo/make_keys.c
	./make_keys keys.list >init_keytry.h
}
# library DIR NAME FILE.c ..   makes DIR/libNAME.a of files in the current dir
library() {
	to=$1/lib$2.a
	shift 2
	rm -rf o
	mkdir o
	for f; do
		shift
		set -- "$@" "../$f"
	done
	(cd o && cc $flags -I ../../ncurses -I .. -I ../../include -I ../../menu -I ../../../include -c "$@" && ar -rc "$to" *.o)
}
# fallback.c has the terminals. A first library without them is for tic & infocmp, which make it & aren't kept
fallback() {
	mkfallback() { sh tinfo/MKfallback.sh /usr/share/terminfo terminfo.src tic infocmp "$@" >fallback.c; }
	# backspace is DEL, as it is in waxos & most terminals now
	XTERM_KBS=DEL sh ../misc/gen_edit.sh >edit.sed
	# kitty & ghostty set TERM to xterm-kitty & xterm-ghostty, which terminfo.src doesn't have
	echo 's/^kitty|/&xterm-kitty|/; s/^ghostty|/&xterm-ghostty|/' >>edit.sed
	sed -f edit.sed ../misc/terminfo.src >terminfo.src
	mkfallback
	mkdir ../first
	library "$PWD/../first" ncursesw $files
	(
		cd ../progs
		sh ./MKtermsort.sh awk ../include/Caps >termsort.h
		c -o ../first/tic tic.c dump_entry.c tparm_type.c transform.c ../first/libncursesw.a
		c -o ../first/infocmp infocmp.c dump_entry.c ../first/libncursesw.a
	)
	PATH=$PWD/../first:$PATH
	mkfallback $terminals
}
build() {
	mkdir -p "$root/usr/include" "$root/usr/lib"
	cd ncurses-$version
	(cd include && headers)
	cd ncurses
	sources
	# all but those for other systems, traces, & tests of ncurses itself
	files=$(ls *.c base/*.c tinfo/*.c tty/*.c widechar/*.c | grep -Ev '^report_|/(lib_driver|sigaction|lib_win32con|lib_win32util|make_hash|make_keys|tinfo_driver|widechars)\.c$')
	files="$files fallback.c trace/lib_trace.c trace/varargs.c trace/visbuf.c"
	fallback
	library "$root/usr/lib" ncursesw $files
	# it asks for the terminal's size with ioctl. With that in it, programs don't need port
	ar -x /usr/lib/libport.a ioctl.o
	ar -r "$root/usr/lib/libncursesw.a" ioctl.o
	for l in panel menu form; do
		cd ../$l
		library "$root/usr/lib" ${l}w $(ls *.c | grep -v _trace)
		cp $l.h "$root/usr/include/"
	done
	cd ../include
	cp curses.h ncurses_dll.h term.h term_entry.h termcap.h unctrl.h ../menu/eti.h "$root/usr/include/"
	echo '#include <curses.h>' >"$root/usr/include/ncurses.h"
}
