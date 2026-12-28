# Links, a web browser. Escape has its menu, g goes to a URL, / finds text, z goes back, & q quits
#   links http://example.com       in the terminal. links FILE.html shows a file in the current dir
#   links -g http://example.com    on the screen, with pictures & the mouse. -mode 1024x768 has more room than its 800x600
#   links -dump http://example.com     prints a page as text
# Certificates are checked against Mozilla's list, in /etc/ssl/cert.pem. A page whose certificate is bad isn't shown: Links asks first
version=2.30
source='https://links.twibright.com/download/links-2.30.tar.gz 7f0d54f4f7d1f094c25c9cbd657f98bc998311122563b1d757c9aeb1d3423b9e'
needs=cacert
tools='waxwing port zlib libpng libjpeg mbedtls'
run=links
build() {
	cd links-2.30
	# a terminal has UTF-8 when nothing says otherwise
	sed '/^int get_default_charset/,/^}/s/i = 0;$/i = get_cp_index(cast_uchar "UTF-8");/' language.c >l.c
	mv l.c language.c
	# its own list of certificates is older
	sed '/define HAVE_BUILTIN_SSL_CERTIFICATES/d' links.h >l.h
	mv l.h links.h
	# all but the files for other systems. waxos.c has the screen, & ssl.c https
	set -- $(ls *.c | grep -Ev '^(dos|vms|hpux|framebuf)\.c$')
	cc -include port/bsd.h -I ../include -I . -D HAVE_CONFIG_H -o "$root/bin/links" ../waxos.c ../ssl.c "$@" -l png -l jpeg -l mbedtls -l mbedx509 -l mbedcrypto -l z -l m
}
