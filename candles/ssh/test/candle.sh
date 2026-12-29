# ssh & the others talk to an sshd, which is built here with what's in sshd.c
tools="$tools posix-xsi port waxwing" wants=net
build() {
	t=$PWD
	(
		cd ..
		. ./candle.sh
		mkdir empty
		prepare --with-privsep-user=root --with-privsep-path=/build/empty
		cc -c -I . -I openbsd-compat -I openbsd-compat/include -I ../include -D HAVE_CONFIG_H -o waxos.o "$t/sshd.c"
		make -j 8 LIBS=waxos.o sshd sshd-session sshd-auth sftp-server
	) >log 2>&1 || { tail -n 30 log; exit 1; }
	src=$t/../openssh-10.7p1
	keys
	serve
	trap 'kill $server' EXIT
	commands
	files
	agent
	shared
	terminal
}
is() { [ "$1" = "$2" ] || { echo "wanted $2, got $1"; exit 1; }; }
fails() { if "$@" >out 2>&1; then echo "this should fail: $*"; exit 1; fi; }
# there COMMAND ..: waits till it's true
there() {
	n=0
	until "$@" >/dev/null 2>&1; do n=$((n + 1)); [ $n -lt 200 ] || { echo "waited for $*"; cat sshd.log; exit 1; }; sleep 0.05; done
}
keys() {
	ssh-keygen -q -N '' -C me -f me
	ssh-keygen -q -t ed25519 -N '' -C other -f other
	ssh-keygen -q -t ed25519 -N '' -C host -f host
	# with a passphrase
	ssh-keygen -q -t ed25519 -N 'open sesame' -C locked -f locked
	fails ssh-keygen -y -P wrong -f locked
	is "$(ssh-keygen -y -P 'open sesame' -f locked)" "$(cat locked.pub)"
	# one that isn't from here
	cp $src/regress/ed25519_openssh.prv theirs
	chmod 600 theirs
	is "$(ssh-keygen -y -f theirs | cut -d ' ' -f 1,2)" "$(cut -d ' ' -f 1,2 $src/regress/ed25519_openssh.pub)"
	# signatures of files
	echo hello >hello
	echo "me $(cat me.pub)" >signers
	ssh-keygen -q -Y sign -f me -n file hello
	ssh-keygen -q -Y verify -f signers -I me -n file -s hello.sig <hello
	fails sh -c 'echo bye | ssh-keygen -q -Y verify -f signers -I me -n file -s hello.sig'
}
serve() {
	port=$((20000 + $(od -An -N2 -t u2 /dev/urandom) % 20000))
	cat me.pub locked.pub >authorized
	cat >sshd_config <<-END
		ListenAddress 127.0.0.1
		Port $port
		HostKey $t/host
		AuthorizedKeysFile $t/authorized
		StrictModes no
		PidFile none
		PerSourcePenalties no
		AgentSocketPath shared:/tmp
		SshdSessionPath $src/sshd-session
		SshdAuthPath $src/sshd-auth
		Subsystem sftp $src/sftp-server
		Ciphers $(ssh -Q cipher | paste -s -d , -)
		KexAlgorithms $(ssh -Q kex | paste -s -d , -)
		MACs $(ssh -Q mac | paste -s -d , -)
	END
	cat >config <<-END
		Host via
			ProxyJump wax
		Host wax via
		HostName 127.0.0.1
		Port $port
		User root
		IdentityFile $t/me
		IdentitiesOnly yes
		UserKnownHostsFile $t/known
		StrictHostKeyChecking yes
		BatchMode yes
		ConnectTimeout 20
	END
	grep -v IdentityFile config >keyless
	$src/sshd -D -e -f $t/sshd_config 2>sshd.log &
	server=$!
	there grep -q listening sshd.log
}
on() { ssh -F config "$@"; }
commands() {
	# a host it doesn't know, then one with another key
	: >known
	fails on wax true
	grep -q 'Host key verification failed' out
	echo "[127.0.0.1]:$port $(cat other.pub)" >known
	fails on wax true
	grep -q 'IDENTIFICATION HAS CHANGED' out
	ssh-keyscan -q -p $port 127.0.0.1 >known
	is "$(cut -d ' ' -f 3 known)" "$(cut -d ' ' -f 2 host.pub)"

	is "$(on wax echo hello)" hello
	st=0
	on wax 'echo no >&2; exit 7' 2>err || st=$?
	is "$st $(tail -n 1 err)" "7 no"
	# a key it doesn't take
	fails ssh -F keyless -i other wax true
	grep -q 'Permission denied' out
	# lots of bytes each way, with each cipher & key exchange it has. New keys are agreed on during the first
	head -c 3000000 /dev/urandom >big
	on -o RekeyLimit=1M wax cat <big | cmp - big
	head -c 300000 big >some
	for c in $(ssh -Q cipher); do on -c $c wax cat <some | cmp - some; done
	for k in $(ssh -Q kex); do on -o KexAlgorithms=$k wax cat <some | cmp - some; done
	for m in $(ssh -Q mac); do on -c aes128-ctr -m $m wax cat <some | cmp - some; done
}
files() {
	mkdir -p dir/sub
	echo a >dir/a
	echo b >'dir/sub/b c'
	chmod 700 dir/a
	scp -q -F config -r -p dir wax:$t/up
	scp -q -F config -r -p wax:$t/up down
	diff -r dir down
	[ -x down/a ]
	scp -q -F config big wax:$t/big.up
	cmp big big.up
	printf '%s\n' "cd $t" 'mkdir made' 'put big made/big' 'rename made/big made/large' 'get made/large big.down' 'ls -l made' 'rm made/large' 'rmdir made' >batch
	sftp -q -F config -b batch wax >out
	grep -q '3000000 .*made/large' out
	cmp big big.down
	[ ! -e made ]
}
agent() {
	eval "$(ssh-agent -s -a $t/agent)" >/dev/null
	printf '#!/bin/sh\necho open sesame\n' >ask
	chmod +x ask
	SSH_ASKPASS=$t/ask SSH_ASKPASS_REQUIRE=force ssh-add -q locked </dev/null
	is "$(ssh-add -L)" "$(cat locked.pub)"
	rm locked
	# also from the server
	is "$(ssh -F keyless -A -i locked.pub wax ssh-add -L)" "$(cat locked.pub)"
	ssh-agent -k >/dev/null
	unset SSH_AUTH_SOCK
	fails ssh -F keyless -i locked.pub wax true
}
# one connection for more than one ssh, & ports that are forwarded
shared() {
	on -f -N -M -S $t/master wax
	is "$(on -S $t/master wax echo shared)" shared
	on -S $t/master -O check wax 2>&1 | grep -q 'Master running'
	on -S $t/master -O forward -L $((port + 1)):127.0.0.1:$port wax
	is "$(on -p $((port + 1)) -o HostKeyAlias="[127.0.0.1]:$port" wax echo through)" through
	is "$(on -S $t/master -W 127.0.0.1:$port wax </dev/null | head -c 8)" SSH-2.0-
	on -S $t/master -O exit wax 2>/dev/null
	# as in the config of those who always share
	for i in 1 2; do is "$(on -S $t/auto -o ControlMaster=auto -o ControlPersist=60 wax echo $i)" $i; done
	is "$(on via echo jumped)" jumped
}
terminal() {
	printf 'stty size; tty; exit 3\n' >typed
	st=0
	{ sleep 1; cat typed; sleep 1; } | pty -s 31x77 ssh -F config -tt wax sh >shown || st=$?
	is $st 3
	grep -q '31 77' shown
	grep -q /dev/ shown
}
