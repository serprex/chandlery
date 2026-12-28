# cc's options, & what its headers & library have
tools="$tools waxwing"
build() {
	cc -include port/gnu.h -include port/bsd.h -o t t.c
	./t
	pty -s 12x40 ./t size </dev/null | tr -d '\r' >size
	is "$(cat size)" "12 40"

	# the names of .o files, & headers next to a .c file & in the current dir
	mkdir -p "a b" c
	echo '#define A 1' >"a b/x.h"
	echo '#define B 2' >b.h
	printf '#include "x.h"\nint a(void) { return A + B; }\n' >"a b/a.c"
	printf 'int a(void);\nint main(void) { return a() + C; }\n' >c/m.c
	cc -c -include b.h -D C=4 "a b/a.c" c/m.c
	cc -o m a.o m.o
	st=0
	./m || st=$?
	is $st 7
	cc -include b.h -D C=5 -o m.c.x "a b/a.c" c/m.c
	st=0
	./m.c.x || st=$?
	is $st 8

	# port.sh: files with the same name, a flag with a space, & paths from here
	. /usr/lib/port.sh
	mkdir -p l/x l/y inc
	echo '#define ONE 1' >inc/one.h
	printf '#include <one.h>\nint x(void) { return ONE + sizeof S; }\n' >l/x/f.c
	printf 'int x(void);\nint main(void) { return x(); }\n' >l/y/f.c
	objects l/o -I inc -D 'S="a b"' -include b.h -- l/x/f.c ./l/y/f.c
	is "$(ls l/o | xargs)" "l-x-f.o l-y-f.o"
	cc -o l/t l/o/*.o
	st=0
	./l/t || st=$?
	is $st 5
	if objects l/o -I inc l/x/f.c 2>err; then exit 1; fi
	if objects l/o -- bad/none.c 2>err; then exit 1; fi
	edit l/x/f.c 's/ONE/2 * &/; s/S;/S + 1;/'
	is "$(sed -n 2p l/x/f.c)" 'int x(void) { return 2 * ONE + sizeof S + 1; }'
	if edit l/x/f.c 's/THREE/3/' 2>err; then exit 1; fi

	# port-configure: a function that's there, & one that isn't
	mkdir conf
	cd conf
	cat >configure <<'X'
#!/bin/sh
for f in fcntl nosuch; do
	cat >c.c <<Y
char $f ();
int main (void)
{
return $f ();
}
Y
	if $CC -o c c.c 2>err; then echo "$f"; fi
done
echo "$*"
X
	chmod +x configure
	is "$(port-configure --x | xargs)" "fcntl --build=wasm32-unknown-none --host=wasm32-unknown-none --disable-dependency-tracking --x"

	# port-check
	printf '%s\n' '#define HAVE_FCNTL 1' '#define HAVE_SYS_PARAM_H 1' '#define HAVE_NOSUCH 1' '/* #undef HAVE_POLL */' '#define HAVE_POLL_H 0' >c.h
	echo '#undef HAVE_UNISTD_H #undef HAVE_NEITHER #undef HAVE_FCNTL' >c.in
	if port-check c.h c.in >out; then exit 1; fi
	is "$(sort out | xargs)" "+ HAVE_POLL + HAVE_POLL_H - HAVE_NOSUCH ? HAVE_UNISTD_H"
	printf "d_fcntl='define'\ni_sysfile='undef'\n" >config.sh
	is "$(port-check config.sh)" "+ i_sysfile"
	cd ..

	# an error has the file's own line, & cc c17's status
	printf '\nint x = nope;\n' >bad.c
	if cc -c -include b.h bad.c 2>err; then exit 1; fi
	grep -q '/bad.c:2: ' err
	if cc -c bad.c 2>err; then exit 1; fi
	grep -q '^bad.c:2: ' err
	is "$(ls /tmp | grep '^cc')" ""

	# what can't be left out is an error
	for x in 'struct s { char a; int b; } A((packed));' 'struct s { char a; int b; } A((__packed__)) x;' 'typedef struct { char a; } A((aligned(16))) t;' \
		'struct s { char a; } A((aligned));' 'struct A((packed)) s { char a; int b; };' 'void f(void) A((constructor));' 'A((unused, constructor)) void f(void) { }'; do
		echo "$x" | sed 's/A((/__attribute__((/' >bad.c
		if cc -c -include port/gnu.h bad.c 2>err; then echo "cc took $x"; exit 1; fi
	done
	cat err
}
is() { [ "$1" = "$2" ] || { echo "wanted $2, got $1"; exit 1; }; }
