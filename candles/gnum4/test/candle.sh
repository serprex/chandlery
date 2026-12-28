# upstream's tests, which are the examples of its manual
tools="$tools posix-xsi"
build() {
	# printf has no ', so this is gnulib's
	[ "$(echo "changequote([,])format([%'d], 42)" | gm4)" = 42 ]
	cd ../m4-$version/checks
	ls [0-9]*.* | xargs -n 30 -P 8 sh -c 'mkdir t$$ && cp "$@" t$$ && cd t$$ && sh ../check-them -I ../../examples -m gm4 "$@" >out 2>&1' sh || :
	cat t*/out | grep -E '^[^ ]*: (status was|stdout mis|stderr mis)' | sort >fails
	echo "$(cat t*/out | grep -c ^Checking) ran"
	[ ! -s fails ] || { cat t*/out | grep -v ^Checking; exit 1; }
}
