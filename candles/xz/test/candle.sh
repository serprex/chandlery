# xz unpacks what upstream's tests have, refuses the damaged ones, & packs & unpacks files. host.xz was made on Linux
tools="$tools posix"
build() {
	d=../xz-$version/tests/files
	for f in $d/good-*; do xz -dc $f >/dev/null || { echo "$f is good"; exit 1; }; done
	# a check it doesn't know is only a warning
	for f in $d/bad-* $d/unsupported-*; do
		if xz -dc $f >/dev/null 2>&1; then echo "$f is not good"; exit 1; fi
	done
	xz -dcqQ $d/unsupported-check.xz >/dev/null
	cp candle.sh text
	cp /bin/xz wasm
	: >empty
	cat text wasm >both
	for f in text wasm empty; do
		cp $f $f.was
		# 9 takes 674 MiB, which is too much with CPU=wasm
		for l in 0 6 6e; do
			xz -kc -$l $f >$f.$l.xz
			xzcat $f.$l.xz | cmp - $f
		done
		xz $f
		[ ! -e $f ]
		xz -t $f.xz
		unxz $f.xz
		cmp $f $f.was
		lzma $f
		lzcat $f.lzma | cmp - $f.was
		unlzma $f.lzma
		cmp $f $f.was
	done
	xzcat text.0.xz empty.6.xz wasm.6e.xz | cmp - both
	# more than one block, each packed in a thread of its own
	xz -0 -T 4 --block-size=65536 -c wasm >blocks.xz
	xz -dc -T 4 blocks.xz | cmp - wasm
	xz --robot -l blocks.xz | awk '$1 == "file" { exit !($3 > 1) }'
	if xz -t text 2>/dev/null; then echo "xz -t: text is not packed"; exit 1; fi
	awk "BEGIN { while (n++ < 2000) print n }" >want
	xzcat host.xz | cmp - want
}
