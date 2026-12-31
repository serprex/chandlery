# wasmer, which runs programs made for WASI & WASIX: wasmer run syrusakbary/cowsay moo
# It's ours, with nothing of Wasmer's own. wasmer gets packages, webc unpacks them, & wasix runs them
version=0.1
source=
needs='curl waxwing'
tools='posix-xsi posix-c-dev base'
build() {
	l=layers/posix-c-dev/ld
	cp -R /layers .
	mkdir -p "$root/lib/wasmer/bin"
	cp $l/link.wa link.wa
	# a guest has memory from 0, so all that wasix has starts at BASE: its stack of 1 MiB, then its data. Programs get all their memory
	# when they start, & fork copies it, so BASE is 32 MiB, which most fit in. For others wasix makes one that starts higher, from wasix.any
	base() {
		sed "s/^const STACK=0x100000\$/const STACK=$(($1 + 1048576))/" link.wa >$l/link.wa
		wa ld.wa hild
		chmod +x hild
		c17 -c -D START=$1 wasix.c load.c
		./hild wasix.o load.o /usr/lib/libc.a
	}
	base $((32 << 20)) >"$root/lib/wasmer/bin/wasix"
	# the low byte of each address has to differ
	base $((1 << 30)) >low
	base $(((1 << 30) + 65552)) >high
	c17 -D DELTA=65552 -o any any.c
	./any low high >"$root/lib/wasmer/bin/wasix.any"
	c17 -o "$root/lib/wasmer/bin/webc" webc.c
	cp wasmer "$root/bin/"
}
