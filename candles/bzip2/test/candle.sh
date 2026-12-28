# bzip2 packs its own samples as upstream did, & unpacks them. It also packs what isn't text, & notices damage
tools="$tools posix"
build() {
	d=../bzip2-$version
	# upstream's Makefile has these levels
	for i in 1 2 3; do
		bzip2 -$i <$d/sample$i.ref | cmp - $d/sample$i.bz2
		s=
		[ $i != 3 ] || s=-s
		bzip2 -d $s <$d/sample$i.bz2 | cmp - $d/sample$i.ref
	done
	cp candle.sh text
	cp /bin/bzip2 wasm
	: >empty
	cat text wasm >both
	for f in text wasm empty; do
		cp $f $f.was
		bzip2 $f
		[ ! -e $f ]
		bzip2 -t $f.bz2
		bunzip2 -k $f.bz2
		cmp $f $f.was
	done
	bzcat text.bz2 empty.bz2 wasm.bz2 | cmp - both
	if bzip2 -t text 2>/dev/null; then echo "bzip2 -t: text is not packed"; exit 1; fi
	# without its end, the first block is still whole
	head -c 72000 $d/sample2.bz2 >cut.bz2
	if bzip2 -t cut.bz2 2>/dev/null; then echo "a cut file works"; exit 1; fi
	bzip2recover cut.bz2 2>/dev/null
	bzcat rec00001cut.bz2 >block
	[ -s block ]
	head -c $(wc -c <block) $d/sample2.ref | cmp - block
}
