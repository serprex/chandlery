# Runs packages of each kind: cowsay is from the first WASI & version 2 of webc, figlet has files, coreutils has threads, & bash forks & goes back
# with setjmp. pglite is Postgres, which can be at any place in memory, loads libraries, & uses epoll.
# Python calls funcs whose types it finds or makes as it goes. curl here is ours, that gives what the registry would
source='https://cdn.wasmer.io/webcimages/c7e7487ac3a41c18862f0bc76e8af0def0f12c4167d6fce5c1cc1b5d061f6bb7.webc c7e7487ac3a41c18862f0bc76e8af0def0f12c4167d6fce5c1cc1b5d061f6bb7
https://cdn.wasmer.io/webcimages/32ac92c79b31258117ece01da88b3e0a2ca24973fb80a1480f91a3a307763413.webc 32ac92c79b31258117ece01da88b3e0a2ca24973fb80a1480f91a3a307763413
https://cdn.wasmer.io/webcimages/35028c4e6b9fa8cccdffdcab2007d1df3af31b3f2b22fb890d022d7ae723bbd3.webc 35028c4e6b9fa8cccdffdcab2007d1df3af31b3f2b22fb890d022d7ae723bbd3
https://cdn.wasmer.io/webcimages/059606d132e2e6bc1afe3b432ee64dcb1b1b059815c8bb213cf3b24798ef21e1.webc 059606d132e2e6bc1afe3b432ee64dcb1b1b059815c8bb213cf3b24798ef21e1
https://cdn.wasmer.io/webcimages/e06f26011fcc52b8ddee87a9fec7b476f30876c8af26e5540ceca79a1d58da55.webc e06f26011fcc52b8ddee87a9fec7b476f30876c8af26e5540ceca79a1d58da55
https://cdn.wasmer.io/webcimages/bf2038c69ed7fca58e90b948cb86be64c64ee0854098035e40b5bc2f3916aa86.webc bf2038c69ed7fca58e90b948cb86be64c64ee0854098035e40b5bc2f3916aa86
https://cdn.wasmer.io/webcimages/4dd0b5db74b06ecf899f19fae460fd775fbb7a6a93663541786efacd633c7a10.webc 4dd0b5db74b06ecf899f19fae460fd775fbb7a6a93663541786efacd633c7a10
https://cdn.wasmer.io/webcimages/a9fa8202f1bf6a4eca8d31ee5f2b1970c8f45af5c5520cc954d28a133333d8e7.webc a9fa8202f1bf6a4eca8d31ee5f2b1970c8f45af5c5520cc954d28a133333d8e7'
tools="$tools posix-xsi waxwing darkhttpd"
wants=net
build() {
	export HOME=/tmp/home TOP=/build PATH="$PWD/bin:$PATH"
	mkdir -p $HOME bin
	mv curl.sh bin/curl
	chmod +x bin/curl
	bad=0
	# is WANTED COMMAND ..: what it prints
	is() {
		want=$1
		shift
		got=$("$@" 2>&1) || got="$got
status $?"
		[ "$got" = "$want" ] || { echo "$*: got"; echo "$got"; echo "not"; echo "$want"; bad=1; }
	}
	w='wasmer run'
	core="$w -e"
	wasmer get wasmer/coreutils syrusakbary/cowsay syrusakbary/figlet wasmer/bash curl/curl syrusakbary/jq wasmer/pglite python/python 2>/tmp/err || { cat /tmp/err; exit 1; }
	$w syrusakbary/cowsay moo | grep -q '< moo >' || { echo cowsay; bad=1; }
	$w syrusakbary/figlet hi | grep -q '|_| |_|_|' || { echo figlet; bad=1; }
	echo '{"a":[1,2]}' >/tmp/a.json
	(cd /tmp && is '[1,2]' $w syrusakbary/jq -c .a a.json; exit $bad) || bad=1
	is '[1,2]' $w syrusakbary/jq -c .a /tmp/a.json

	# memory: 40 & 300 MiB are more than wasix has room for, so it makes a larger one. 1200 is too much
	sh big.sh '80 05' >/tmp/big.wasm
	is ok $w /tmp/big.wasm
	sh big.sh 'c0 25' >/tmp/big.wasm
	is ok $w /tmp/big.wasm
	sh big.sh '80 96 01' >/tmp/big.wasm
	is "wasix: it starts with 1200 MiB of memory. 1024 is the most this can give it
status 126" $w /tmp/big.wasm

	# files
	d=/tmp/d
	is '' $core mkdir wasmer/coreutils $d
	echo one >$d/a
	is '' $core cp wasmer/coreutils $d/a $d/b
	is '' $core ln wasmer/coreutils -s b $d/c
	is b $core readlink wasmer/coreutils $d/c
	is one $core cat wasmer/coreutils $d/c
	is '' $core mv wasmer/coreutils $d/b $d/e
	is '' $core touch wasmer/coreutils -d 2001-02-03T04:05:06Z $d/e
	is 'Feb  3  2001' sh -c "ls -l $d/e | awk '{ print \$6 \"  \" \$7 \"  \" \$8 }'"
	is 'a
c
e' $core ls wasmer/coreutils $d
	is one $core cat --volume $d:/seen wasmer/coreutils /seen/a
	is '' $core rm wasmer/coreutils -r $d
	[ ! -e $d ] || { echo "$d is still there"; bad=1; }

	# threads, & what they start
	awk 'BEGIN { for (i = 0; i < 100000; i++) print (i * 7919) % 200003 }' >/tmp/n
	sort -n /tmp/n >/tmp/n1
	for i in 1 2 3; do $core sort wasmer/coreutils --parallel=4 -n /tmp/n | cmp - /tmp/n1 || bad=1; done
	is A=1 $core env wasmer/coreutils -i A=1 /bin/env

	is "$(cat bash.out)" $w wasmer/bash bash.in
	$core sleep wasmer/coreutils 9 2>/dev/null &
	p=$!
	sleep 0.5
	kill -TERM $p
	! wait $p || { echo "TERM didn't end it"; bad=1; }

	# sockets
	mkdir /tmp/www
	echo hello >/tmp/www/x
	darkhttpd /tmp/www --port 8765 --addr 127.0.0.1 >/dev/null &
	p=$!
	sleep 0.5
	is hello $w curl/curl -sS http://127.0.0.1:8765/x
	kill $p

	# a database. Its files are a copy of the package's
	c17 -o psql psql.c
	(cd $HOME/.wasmer/packages/4dd0* && find . -type f | sort | xargs cksum) >/tmp/before
	$w wasmer/pglite >/tmp/pg.log 2>&1 &
	p=$!
	./psql 5432 <pg.sql >/tmp/pg.got
	wait $p || { echo "pglite: $?"; tail -n 5 /tmp/pg.log; bad=1; }
	diff pg.out /tmp/pg.got || bad=1
	(cd $HOME/.wasmer/packages/4dd0* && find . -type f | sort | xargs cksum) | cmp - /tmp/before || bad=1
	! ls -d /tmp/wasix.* 2>/dev/null || { echo "a copy is still there"; bad=1; }

	is "$(cat py.out)" $w python/python py.py

	# what isn't right
	is 'wasmer: ../x/y: not a package'\''s name
status 1' $w ../x/y
	is 'wasmer: getting bad/sum
wasmer: bad/sum: what https://cdn.wasmer.io/webcimages/x.webc gives isn'\''t what the registry says
status 1' $w bad/sum
	for n in 0 7 8 9 20 600 1200 5000; do
		dd if="$TOP/c7e7487ac3a41c18862f0bc76e8af0def0f12c4167d6fce5c1cc1b5d061f6bb7.webc" of=/tmp/cut bs=1 count=$n 2>/dev/null
		! /lib/wasmer/bin/webc /tmp/cut /tmp/cut.$n /x 2>/dev/null || { echo "webc took $n bytes"; bad=1; }
	done
	echo hi >/tmp/cut
	is "wasix: it isn't a wasm module. A component isn't either
status 126" $w /tmp/cut
	[ $bad = 0 ] && echo all right
}
