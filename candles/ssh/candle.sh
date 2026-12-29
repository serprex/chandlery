# OpenSSH's programs, but its server: ssh, scp, sftp, ssh-keygen, ssh-agent, ssh-add & ssh-keyscan
#   ssh-keygen                     makes a key. ~/.ssh/id_ed25519.pub is what goes in authorized_keys of a server
#   ssh USER@HOST
# It's built without OpenSSL, so keys are Ed25519, or that with ML-DSA. RSA & ECDSA keys don't work, nor do servers that have no other
# ControlMaster works, but ControlPersist does nothing: the connection ends once the first ssh & those that share it have
version=10.7p2
source='https://cdn.openbsd.org/pub/OpenBSD/OpenSSH/portable/openssh-10.7p2.tar.gz 16f91007ae0b9730bafaa2d5f2ecf085e03e815d2c4283c325b4bfbb20d12460'
needs=posix
tools='posix-xsi port'
# test/ uses these too, to build sshd
prepare() {
	. /usr/lib/port.sh
	# 10.7p2 is 10.7p1, by another name
	cd openssh-10.7p1
	CPPFLAGS=-I$PWD/../include port-configure --prefix=/usr --bindir=/bin --libexecdir=/bin --sysconfdir=/etc/ssh --with-pid-dir=/tmp \
		--without-openssl --without-zlib --disable-pkcs11 --disable-security-key "$@"
	cat ../waxos.h >>config.h
	cat ../waxos.c >openbsd-compat/getrrsetbyname.c
	# <sys/time.h> has a select too
	edit smult_curve25519_ref.c 's/select(/pick(/'
	# what ssh-keygen makes if it isn't told
	edit ssh-keygen.c '/^#define DEFAULT_KEY_TYPE_NAME/s/ecdsa/ed25519/'
	# a terminal has no size in pixels here
	edit clientloop.c 's/ws\.ws_[xy]pixel/0/'
	edit channels.c 's/ws\.ws_[xy]pixel/0/'
	edit sshpty.c '/w\.ws_[xy]pixel/d'
	# sendmsg can't pass files yet. So an ssh that shares a master's connection has its packets go through that, as with -O proxy
	edit mux.c 's/^	switch (muxclient_command) {$/	if (muxclient_command == SSHMUX_COMMAND_OPEN || muxclient_command == SSHMUX_COMMAND_STDIO_FWD) muxclient_command = SSHMUX_COMMAND_PROXY;\n&/'
	# & the first one can't leave its connection to a master in the background
	edit ssh.c 's/^	.. Tidy and check options ..$/	options.control_persist = 0;/'
}
build() {
	programs='ssh scp sftp ssh-keygen ssh-agent ssh-add ssh-keyscan'
	prepare
	make -j 8 $programs
	cp $programs "$root/bin/"
	(cd "$root/bin" && strip $programs)
}
