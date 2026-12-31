# What sshd-start makes, & logins. The ssh candle's test has the rest: ciphers, files, agents & forwarded ports
tools="$tools posix-xsi waxwing" source= wants=net
build() {
	t=$PWD
	port=$((20000 + $(od -An -N2 -t u2 /dev/urandom) % 20000))
	export SSHD_DIR=$t/etc
	ssh-keygen -q -N '' -C me -f me
	cp me.pub authorized
	start
	trap 'kill $server' EXIT
	echo "[127.0.0.1]:$port $(cat etc/ssh_host_ed25519_key.pub)" >known
	is "$(on echo hello)" hello
	is "$(on 'echo $HOME $PATH')" '/root /bin'
	echo "ls $t/me.pub" | sftp -q -b - -P $port $flags root@127.0.0.1 | grep -q "^$t/me.pub"
	logins
	refused
	# it keeps its key & settings
	echo '# mine' >>etc/sshd_config
	cp -R etc before
	stop
	start
	diff -r before etc
	is "$(on echo again)" again
}
is() { [ "$1" = "$2" ] || { echo "wanted $2, got $1"; cat log; exit 1; }; }
# there COMMAND ..: waits till it's true
there() {
	n=0
	until "$@" >/dev/null 2>&1; do n=$((n + 1)); [ $n -lt 200 ] || { echo "waited for $*"; cat log; exit 1; }; sleep 0.05; done
}
start() {
	# a test can't write to /root
	sshd-start -p $port -o ListenAddress=127.0.0.1 -o AuthorizedKeysFile=$t/authorized -o StrictModes=no -o PerSourcePenalties=no "$@" 2>log &
	server=$!
	there grep -q listening log
	flags="-F none -i $t/me -o UserKnownHostsFile=$t/known -o BatchMode=yes"
}
stop() {
	kill $server
	wait $server || :
}
on() { ssh -p $port $flags root@127.0.0.1 "$@"; }
# login NAME STATUS: a shell with a terminal, which says which, waits for file go, & exits
login() {
	{ echo "tty >$t/$1.tty; until [ -f $t/go ]; do sleep 0.1; done; exit $2"; sleep 5; } | pty ssh -tt -p $port $flags root@127.0.0.1 >$1.shown
}
# two at once, each on a terminal of its own, that see the same processes
logins() {
	login a 3 & a=$!
	login b 4 & b=$!
	there [ -s a.tty ]
	there [ -s b.tty ]
	[ "$(cat a.tty)" != "$(cat b.tty)" ] || { echo "both are on $(cat a.tty)"; exit 1; }
	is "$(on ps -A -o args | grep -c "^-sh")" 2
	touch go
	st=0
	wait $a || st=$?
	is $st 3
	st=0
	wait $b || st=$?
	is $st 4
}
refused() {
	ssh-keygen -q -N '' -C other -f other
	if ssh -p $port -F none -i other -o UserKnownHostsFile=$t/known -o BatchMode=yes root@127.0.0.1 true 2>out; then echo "it takes any key"; exit 1; fi
	# & no other way is offered
	grep -q 'Permission denied (publickey)' out
	# this can't be done, so it mustn't seem to be
	stop
	start -o ChrootDirectory=/
	if on true 2>out; then echo "ChrootDirectory did nothing"; exit 1; fi
	grep -q 'chroot(' out
	stop
	start
}
