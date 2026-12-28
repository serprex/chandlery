# curl's library, for http & https. It has no programs, curl has that: name it, mbedtls & zlib in tools, & build with
# c17 -l curl -l mbedtls -l mbedx509 -l mbedcrypto -l z. It looks for certificates to trust in /etc/ssl/cert.pem, which the candle cacert has
version=8.24.0
source='https://curl.se/download/curl-8.24.0.tar.gz 879678355aba249bff88332d297dae28c606dbd435720faa52d166c2abf15ef4'
tools='posix-xsi port zlib mbedtls'
off='dict file ftp gopher imap ipfs ldap ldaps mqtt pop3 rtsp smtp telnet tftp websockets threaded-resolver'
build() {
	. /usr/lib/port.sh
	mkdir -p "$root/usr/include/curl" "$root/usr/lib"
	cd curl-$version
	# port has gettimeofday, but then all that is built with libcurl would need port too. It has clock_gettime
	ac_cv_func_gettimeofday=no port-configure --disable-shared --with-mbedtls --with-ca-bundle=/etc/ssl/cert.pem --without-ca-path --without-libpsl $(printf -- '--disable-%s ' $off)
	edit lib/curl_config.h '/^#define CURL_OS /s/".*"/"waxos"/'
	# curl is built with the same settings
	cp lib/curl_config.h "$root/usr/include/curl/"
	cc -c -include port/bsd.h -I include -I lib -D HAVE_CONFIG_H -D CURL_STATICLIB -D BUILDING_LIBCURL lib/*.c lib/*/*.c
	ar -rc "$root/usr/lib/libcurl.a" *.o
	cp include/curl/*.h "$root/usr/include/curl/"
}
