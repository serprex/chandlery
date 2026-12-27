# btget gets files from btseed, which it finds by a DHT node, node.c, all on this waxos's own 127.0.0.1
tools="$tools waxwing posix-c-dev btget" source= wants=net
build() {
	bad() { echo "$*"; cat log nodelog; exit 1; }
	# until COMMAND works
	wait_for() {
		n=0
		until "$@" 2>/dev/null; do
			n=$((n + 1))
			[ $n -lt 900 ] || bad "it never came: $*"
			sleep 0.1
		done
	}
	for f in node ask; do c17 -D _XOPEN_SOURCE=800 -o $f $f.c; done
	bytes() { printf "$(printf '\\%03o' $(echo "$1" | sed 's/../0x& /g'))"; }
	# torrent NAME ROOT: makes its .torrent, as index.sh does but for piece layers, & info/NAME
	torrent() {
		{
			printf 'd9:file treed%s:%sd0:d6:lengthi%se11:pieces root32:' ${#1} "$1" $(($(wc -c <"$1")))
			bytes $2
			printf 'eee12:meta versioni2e4:name%s:%s12:piece lengthi1048576ee' ${#1} "$1"
		} >info/$1
		{ printf d4:info; cat info/$1; printf e; } >d/torrents/$1.torrent
	}
	sum() { sha256 "$1" | cut -c 1-64; }
	# get NAME ROOT: with btget
	get() { btget -d 127.0.0.1:7000 -l 127.0.0.1:7009 magnet:?xt=urn:btmh:1220$(sum info/$1) $(($(wc -c <$1))) $2; }
	mkdir -p d/torrents info
	# 2 pieces, & one of less than a block, whose root is its hash
	awk 'BEGIN { while (n++ < 180000) print n }' >big
	echo hello >small
	echo jello >wrong
	big=42e18554009ec64c782c5f3b6b95583662dd2170de7c815d7d7649d6f9945477
	small=$(sum small)
	torrent big $big
	torrent small $small
	torrent wrong $small
	echo junk >d/torrents/junk.torrent
	cp big small wrong d/
	./node 7000 >nodelog 2>&1 &
	node=$!
	wait_for grep -q ready nodelog
	btseed -d 127.0.0.1:7000 -p 7001 d >log 2>&1 &
	seed=$!
	wait_for grep -q '^+ big' log
	wait_for grep -q '^+ small' log
	wait_for grep -q 'wrong.torrent has a file with another Merkle root' log
	wait_for grep -q "junk.torrent isn't a torrent" log
	! grep -q '^+ wrong' log || bad "it gives a file that's wrong"
	# both were told of, & nothing else
	wait_for eval '[ $(grep -c told nodelog) = 2 ]'
	get big $big >f || bad "btget didn't get big"
	cmp big f
	get small $small >f || bad "btget didn't get small"
	cmp small f
	# more than one at once
	all=
	for i in 1 2 3; do get big $big >f$i & all="$all $!"; done
	for p in $all; do wait $p || bad "btget didn't get big, with others there"; done
	for i in 1 2 3; do cmp big f$i; done
	./ask 7001 $(sum info/big) $big || bad "ask"
	cmp meta info/big
	[ "$(sum hashes)" = $big ] || bad "hashes of pieces that don't give the root"
	# a torrent that's gone is no longer given, & a new one is. It looks each minute
	cp small new
	torrent new $small
	cp new d/
	rm d/torrents/big.torrent d/big
	wait_for grep -q '^- big' log
	wait_for grep -q '^+ new' log
	s=0
	./ask 7001 $(sum info/big) $big || s=$?
	[ $s = 3 ] || bad "it still gives big"
	kill $seed $node
	# what can't be
	for x in "-p 0" "-p x" "-x" "a b"; do
		s=0
		btseed $x >f 2>&1 || s=$?
		[ $s = 2 ] || bad "$x: it took that"
	done
}
