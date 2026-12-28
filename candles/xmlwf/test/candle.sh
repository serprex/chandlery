# xmlwf reads files & what's piped to it, writes canonical XML, & refuses what isn't well-formed
tools="$tools posix" source=
build() {
	mkdir out
	# is STATUS ARGS..: xmlwf exits with that. What it prints is in said
	is() {
		want=$1 got=0
		shift
		xmlwf "$@" >said 2>&1 || got=$?
		[ $got = $want ] || { echo "xmlwf $*: exited with $got, not $want"; cat said; exit 1; }
	}
	xmlwf -v | grep -F "expat_$version"
	cat >good.xml <<-'X'
		<?xml version="1.0"?>
		<!DOCTYPE a [<!ENTITY e "from e">]>
		<a z="1" b='2'><!-- gone --><c/>&e; &lt;<![CDATA[<&]]></a>
	X
	printf '<a b="2" z="1"><c></c>from e &lt;&lt;&amp;</a>' >want
	is 0 -d out good.xml
	[ ! -s said ]
	cmp out/good.xml want
	is 0 -r -d out good.xml
	cmp out/good.xml want
	is 0 -d out <good.xml
	cmp out/STDIN want

	printf '<a>\n<b></a>\n' >bad.xml
	is 2 bad.xml
	grep -q '^bad.xml:2:.*mismatched tag' said
	is 2 -d out bad.xml
	[ ! -e out/bad.xml ]
	# only -k goes on to the next
	is 2 bad.xml bad.xml
	[ $(wc -l <said) = 1 ]
	is 2 -k bad.xml good.xml bad.xml
	[ $(wc -l <said) = 2 ]

	# -x reads other files, & nothing does without it
	echo '<!DOCTYPE a [<!ENTITY e SYSTEM "part.xml">]><a>&e;</a>' >whole.xml
	echo '<b>' >part.xml
	is 0 whole.xml
	is 2 -x whole.xml
	grep -q '^part.xml:' said
	# prefixes have to be declared, with -n
	echo '<x:a/>' >prefix.xml
	is 0 prefix.xml
	is 2 -n prefix.xml
	# expat doesn't have this encoding, & -w only adds it on Windows
	printf '<?xml version="1.0" encoding="windows-1252"?><a>\200</a>' >euro.xml
	is 2 euro.xml
	grep -q 'unknown encoding' said

	# a few MiB, & the same in entities, which is an attack
	awk 'BEGIN { print "<a>"; while (n++ < 100000) print "<b c=\"" n "\">some text</b>"; print "</a>" }' >big.xml
	is 0 big.xml
	is 0 -r big.xml
	awk 'BEGIN {
		print "<!DOCTYPE a [<!ENTITY e0 \"0123456789\">"
		while (n++ < 9) { s = "&e" n - 1 ";"; print "<!ENTITY e" n " \"" s s s s s s s s s s "\">" }
		print "]><a>&e9;</a>"
	}' >laughs.xml
	is 2 laughs.xml
	grep -q 'amplification' said
	is 4 -Z
}
