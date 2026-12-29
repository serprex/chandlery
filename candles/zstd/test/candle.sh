# zstd unpacks what upstream's tests have, refuses the damaged ones, & packs & unpacks files. host.zst was made on Linux
tools="$tools posix"
build() {
	d=../zstd-$version/tests
	for f in $d/golden-decompression/*.zst; do zstd -qdc $f >/dev/null || { echo "$f is good"; exit 1; }; done
	for f in $d/golden-decompression-errors/*.zst; do
		if zstd -qdc $f >/dev/null 2>&1; then echo "$f is not good"; exit 1; fi
	done
	for f in $d/golden-compression/*; do
		for l in 1 3 19; do zstd -qc -$l $f | zstd -dc | cmp - $f; done
	done
	cp candle.sh text
	cp /bin/zstd wasm
	: >empty
	cat text wasm >both
	for f in text wasm empty; do
		cp $f $f.was
		for l in -1 -3 -19 --fast=5; do
			zstd -qc $l $f >$f$l.zst
			zstdcat $f$l.zst | cmp - $f
		done
		zstd -q --rm $f
		[ ! -e $f ]
		zstd -qt $f.zst
		unzstd -q $f.zst
		cmp $f $f.was
	done
	zstdcat text-1.zst empty-3.zst wasm-19.zst | cmp - both
	zstd <both | zstd -d | cmp - both
	# in threads
	zstd -q -T4 -B524288 -c both >threads.zst
	zstd -dc threads.zst | cmp - both
	zstdmt -qc both | unzstd -c | cmp - both
	# with a dictionary, made of pieces of the program
	mkdir pieces
	(cd pieces && split -a 3 -b 1024 ../wasm)
	zstd -q --train -r pieces --maxdict=16384 -o dict
	zstd -q -D dict -c text >dict.zst
	zstd -D dict -dc dict.zst | cmp - text
	if zstd -qdc dict.zst >/dev/null 2>&1; then echo "it needs no dictionary"; exit 1; fi
	if zstd -qt text 2>/dev/null; then echo "zstd -t: text is not packed"; exit 1; fi
	head -c 5000 wasm-3.zst >cut.zst
	if zstd -qt cut.zst 2>/dev/null; then echo "a cut file works"; exit 1; fi
	awk "BEGIN { while (n++ < 2000) print n }" >want
	zstdcat host.zst | cmp - want
}
