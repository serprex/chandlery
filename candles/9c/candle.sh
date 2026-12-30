# 9c, which compiles Plan 9's C for waxos's own Plan 9, the layer p9. It has 9front's libraries & headers. It's only for builds: name it in tools
#   9c -o prog prog.c       what that makes runs on p9, not here
#   9c .. /usr/lib/9c/host.c    makes one that runs here instead, for programs that builds need
#   9yacc -d gram.y         Plan 9's yacc
# 9c is waxos's c17 with 9c.patch, which has what Plan 9's C needs. 9front.patch is what's changed in 9front's source, & libc/ & libthread/ are what's written for wasm.
# newns.c, getpid.c & getppid.c are from the 4th edition. amount.c is ours, as there's no factotum
commit=c813cfa1981b3566a34b4d614fa5ec2aaee53819
version=20251010
source="https://git.9front.org/plan9front/plan9front/$commit/snap.tar.gz 928685b9eb184d14332ea3965ce2c654a5762c4b64c305c5b821d86268a400ba"
tools='posix-xsi posix-c-dev base'
build() {
	b=$PWD
	s=$b/plan9front/sys/src
	to=$root/usr/lib/9c
	export P9ROOT="$to"
	(cd plan9front && patch -p1 <../9front.patch)
	mkdir -p "$to/wasm/include" "$to/wasm/lib" "$to/sys/include" "$to/sys/lib" o/c o/ucd
	cp LICENSE host.c "$to/"
	cp u.h "$to/wasm/include/"
	for f in 9p ar auth bio complete ctype cursor draw event fcall frame geometry keyboard libc memdraw memlayer mouse plumb pool regexp stdio String \
		thread; do cp "plan9front/sys/include/$f.h" "$to/sys/include/"; done
	cp plan9front/sys/lib/yaccpar plan9front/sys/lib/yaccpars "$to/sys/lib/"

	# all of layers, as c17's linker includes files of base
	cp -R /layers .
	(cd layers/posix-c-dev/c17 && patch -p1 <"$b/9c.patch")
	wa layers/posix-c-dev/c17/link.wa link.o
	(cd layers/posix-c-dev/c17 && yacc -d c.y && lex c.l && c17 -o "$root/bin/9c" *.c "$b/link.o")
	PATH=$root/bin:$PATH

	# lib NAME FILE ..: makes libNAME.a
	lib() {
		n=$1
		shift
		mkdir -p "o/$n"
		(cd "o/$n" && 9c -c "$@" && ar -rc "$to/wasm/lib/lib$n.a" *.o)
	}
	# but DIR NAME ..: all of DIR's .c files but those
	but() (
		d=$1
		shift
		for f in "$d"/*.c; do
			n=${f##*/}
			case " $* " in *" ${n%.c} "*) ;; *) echo "$f" ;; esac
		done
	)
	wa libc/thread.wa o/c/thread.o
	# without what libc/ has, & what's for the network, logins, & profiles
	lib c $(but "$s/libc/port" crypt cycles execl fabs floor getcallerpc hangup lock memmove memset netcrypt netmkaddr profile sqrt) \
		$(but "$s/libc/9sys" abort announce callmain dial getnetconninfo getpid getppid idn nsec privalloc pushssl pushtls sbrk setnetmtpt syslog) \
		"$s"/libc/fmt/*.c "$b"/libc/*.c
	lib bio "$s"/libbio/*.c
	lib regexp "$s"/libregexp/*.c
	lib String "$s"/libString/*.c
	lib auth "$b/newns.c" "$b/amount.c" "$s/libauth/procsetuser.c"
	lib stdio "$s"/libstdio/*.c
	# sched.c & main.c are ours
	cp libthread/*.c "$s/libthread/"
	lib thread $(but "$s/libthread" 386 amd64 arm arm64 mips power power64 example test tprimes)
	lib 9p $(but "$s/lib9p" ftest ramfs)
	lib draw $(but "$s/libdraw" test warptest)
	lib memdraw $(but "$s/libmemdraw" arctest convolvetest drawtest mkcmap warptest)
	lib memlayer "$s"/libmemlayer/*.c
	lib geometry "$s"/libgeometry/*.c
	lib frame "$s"/libframe/*.c
	lib plumb "$s"/libplumb/*.c
	lib complete "$s"/libcomplete/*.c

	# the rest of libc has tables that a program makes from Unicode's files. Without the cast it reads outside of its array
	sed "s|\"/lib/ucd/|\"$b/plan9front/lib/ucd/|; s/mydecomp\[\([a-z]*\)\]>>16/(uint)mydecomp[\1]>>16/" "$s/libc/ucd/mkrunetype.c" >mkrunetype.c
	9c -o mkrunetype mkrunetype.c host.c
	(cd "$s/libc/ucd" && "$b/mkrunetype")
	(cd o/ucd && 9c -c "$s"/libc/ucd/rune*.c && ar -r "$to/wasm/lib/libc.a" *.o)

	sed 's|"/sys/lib/|"/usr/lib/9c/sys/lib/|' "$s/cmd/yacc.c" >yacc.c
	9c -o "$root/bin/9yacc" yacc.c host.c
}
