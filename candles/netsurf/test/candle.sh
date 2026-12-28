# netsurf shows pictures of each kind, runs scripts, & sends what's typed in a form, with the cookie it was given
tools="$tools waxwing cacert dejavu" source= wants='net screen'
build() {
	mkdir home
	export HOME=$PWD/home
	pictures 0 0 &
	jobs=$!
	pictures 1 31280 &
	jobs="$jobs $!"
	web
	for j in $jobs; do wait $j; done
}
# In pictures.html are 6 pictures of 60x60: PNG, JPEG, GIF, WebP, BMP, & SVG. Below are two halves, 40 high, & what a script gives a colour.
# pictures JS PIXELS: with scripts or not, & how many pixels have that colour
pictures() {
	{ sleep 3; quit; } | headless -g pictures$1.ppm timeout 30 netsurf --enable_javascript=$1 file://$PWD/pictures.html
	want="ff0000 3600 00ff01 3600 0000ff 3600 ffff00 3600 ff00ff 3600 ff8000 3600 123456 15640 654321 15640 00c0c0"
	is "$(colors pictures$1.ppm $want)" "$want $2"
}
web() {
	c17 -o serve serve.c
	echo '<title>next</title><body style="background: #00ff00">' | deflate >next.gz
	./serve port2 sh answer.sh asked2 next &
	servers=$!
	there port2
	echo "<meta charset=utf-8><title>first</title><form action='http://127.0.0.1:$(cat port2)/next'>
		<input name=q style='position: absolute; top: 0; left: 0; width: 300px; height: 50px'></form>" | deflate >first.gz
	./serve port1 sh answer.sh asked1 first 'Set-Cookie: a=1; Max-Age=9999' &
	servers="$servers $!"
	there port1
	{
		there asked1
		sleep 2
		# é is typed as one character, & the arrow goes left of the last
		printf '%s\n' 'move 100 55' 'button 272 1' 'button 272 0' 'text 97' 'text 45' 'text 61' 'text 48' 'text 63' 'key 105 1' 'key 105 0' 'text 233' 'key 28 1' 'key 28 0'
		there asked2
		sleep 2
		quit
	} | headless -g next.ppm timeout 60 netsurf "http://127.0.0.1:$(cat port1)/"
	wait $servers
	is "$(head -n 1 asked2)" "GET /next?q=a-%3D0%C3%A9%3F HTTP/1.1"
	is "$(grep '^Cookie:' asked2)" "Cookie: a=1"
	set -- $(colors next.ppm 00ff00)
	[ $2 -gt 400000 ] || { echo "the next page isn't green"; exit 1; }
	grep -q '127.0.0.1.*a	1' home/.netsurf/Cookies || { echo "the cookie wasn't kept"; exit 1; }
}
is() { [ "$1" = "$2" ] || { echo "wanted $2, got $1"; exit 1; }; }
# waits till a file has something in it
there() {
	n=0
	until [ -s $1 ]; do n=$((n + 1)); [ $n -lt 300 ] || { echo "waited for $1" >&2; exit 1; }; sleep 0.1; done
}
quit() { printf '%s\n' 'key 29 1' 'key 16 1' 'key 16 0' 'key 29 0'; }
# colors PPM COLOR ..: each, & how many pixels are it. What isn't a color, as the count that's wanted, is left out
colors() {
	f=$1
	shift
	od -An -v -t x1 $f | awk -v all="$*" '{ for (i = 1; i <= NF; i++) if (++n > 15) { p = p $i; if (n % 3 == 0) { c[p]++; p = "" } } }
		END { k = split(all, a, " "); for (i = 1; i <= k; i++) if (length(a[i]) == 6) printf "%s%s %d", (i > 1 ? " " : ""), a[i], c[a[i]]; print "" }'
}
