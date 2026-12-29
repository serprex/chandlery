# top, by William LeFebvre, which shows the programs that run & what CPU time they take
#   top            h lists its keys, q quits
#   top -b         prints all once, for scripts. -d 3 -s 5 does so 3 times, 5 seconds apart
# waxos doesn't say how much memory each has, nor keep load averages, so those aren't there
version=3.8beta1
source='https://downloads.sourceforge.net/unixtop/top-3.8beta1.tar.gz 6c683e9cb092078cbc1b2233b15fa8bd3d35a00874e6ba27cf54370d1d64fa4d'
needs=posix
tools='posix-xsi port ncurses'
run=top
build() {
	. /usr/lib/port.sh
	cd top-$version
	edit top.c '/[iu]_loadave(system_info/d'
	# m_waxos.c gives the room for files in place of memory
	edit display.c 's/"Memory: "/"Files:  "/'
	# <errno.h> is there already, & errno is of each thread
	edit commands.c '/^extern int  *errno;/d'
	# wasm traps when a function is called as one of another type
	edit commands.c '/^void$/{N;s/^void\ncmd_quit/int\ncmd_quit/;}'
	# it shows seconds, so there is nothing to round
	edit display.c '/uptime += 30;/d'
	# termios has no VWERASE here. It is ctrl+W
	edit screen.c 's/old_settings.c_cc.VWERASE./23/'
	# ncurses has it
	edit screen.c 's/^char PC;/extern &/'
	awk -f sigconv.awk /usr/include/signal.h >sigdesc.h
	cc -I .. -I . -o "$root/bin/top" color.c commands.c display.c hash.c screen.c top.c username.c utils.c version.c ../m_waxos.c -l ncursesw
}
