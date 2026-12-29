# upstream's tests, but for those of local time, & the math functions of waxos.h
tools="$tools posix-xsi"
build() {
	cd ../jq-$version
	# what they want that isn't POSIX
	mkdir bin
	printf '#!/bin/sh\nd=/tmp/mktemp.$$\nmkdir "$d" && echo "$d"\n' >bin/mktemp
	printf '#!/bin/sh\ncommand -v "$@"\n' >bin/which
	printf '#!/bin/sh\nexec awk "BEGIN { for (i = $1; i <= $2; i++) print i }"\n' >bin/seq
	chmod +x bin/*
	PATH=$PWD/bin:$PATH
	export JQ=/bin/jq
	# libc has no time zones: localtime is gmtime
	sed '/r=$(TZ=.*strflocaltime/,/^  fi/d' tests/shtest >m
	[ $(($(wc -l <tests/shtest) - $(wc -l <m))) = 22 ]
	cat m >tests/shtest
	all='mantest jqtest shtest utf8test base64test uritest optionaltest onigtest manonigtest'
	for t in $all; do
		{ sh tests/$t >$t.out 2>&1 && : >$t.ok; } &
	done
	wait
	bad=
	for t in $all; do
		if [ -f $t.ok ]; then echo "$t: $(grep 'tests passed' $t.out || echo passed)"
		else
			bad=1
			echo "$t failed"
			grep '^[*][*][*]' $t.out || :
			tail -n 30 $t.out
		fi
	done
	[ ! "$bad" ]
	jq -nce '[(100 | significand), (3 | exp10), (5 | gamma | exp | round), (-0.5 | lgamma_r | .[1]), drem(5; 3), scalb(3; 4)] | ., . == [1.5625, 1000, 24, -1, -1, 48]'
}
