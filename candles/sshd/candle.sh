# OpenSSH's server. Its run is sshd-start, which makes a host key & /etc/ssh/sshd_config if there are none, & listens at port 2222
#   CPU=linux ./run.sh -l sshd
#   HOSTFWD=,hostfwd=tcp:127.0.0.1:2222-:2222 ./run.sh -l sshd     in QEMU
#   ssh -p 2222 root@127.0.0.1                                     from this computer
# Who has a key in /root/.ssh/authorized_keys can log in. There are no passwords
# With CPU=linux other computers can reach it too, unless a firewall is in the way: 127.0.0.1 in waxos is only for programs in there.
# waxos has no user but root, so what talks to those who haven't logged in yet runs as root as well
from=ssh
needs=ssh
tools='posix-xsi port'
run=sshd-start
build() {
	. /usr/lib/port.sh
	# 10.7p2 is 10.7p1, by another name
	cd openssh-10.7p1
	CPPFLAGS=-I$PWD/../include port-configure --prefix=/usr --bindir=/bin --sbindir=/bin --libexecdir=/bin --sysconfdir=/etc/ssh --with-pid-dir=/tmp \
		--with-default-path=/bin --without-openssl --without-zlib --disable-pkcs11 --disable-security-key
	cat ../waxos.h >>config.h
	cat ../waxos.c >openbsd-compat/getrrsetbyname.c
	# <sys/time.h> has a select too
	edit smult_curve25519_ref.c 's/select(/pick(/'
	# a terminal has no size in pixels here
	edit channels.c 's/ws\.ws_[xy]pixel/0/'
	edit sshpty.c '/w\.ws_[xy]pixel/d'
	# there's no chroot, & no user with fewer rights, for what runs before login. ChrootDirectory still fails, as it should
	edit sshd.c 's/^	need_chroot = ((getuid() == 0 || geteuid() == 0) ||$/	need_chroot = (0 ||/'
	for f in sshd-session.c sshd-auth.c; do edit $f 's/^	privsep_chroot = (getuid() == 0 || geteuid() == 0);$/	privsep_chroot = 0;/'; done
	programs='sshd sshd-session sshd-auth sftp-server'
	make -j 8 $programs
	cp $programs ../sshd-start "$root/bin/"
	(cd "$root/bin" && strip $programs)
}
