# curl, which sends & gets over http & https
#   curl https://example.com           prints it
#   curl -LO https://example.com/FILE  keeps it in the current dir, from where it moved to if it did
# Certificates are checked against Mozilla's list, in /etc/ssl/cert.pem. --cacert FILE has others, & -k checks none
from=libcurl
needs=cacert
tools='posix-xsi port zlib mbedtls libcurl'
build() {
	cd curl-$version
	# curlinfo.c is a program of its own
	cc -include port/bsd.h -I /usr/include/curl -I include -I lib -I src -D HAVE_CONFIG_H -D CURL_STATICLIB \
		-o "$root/bin/curl" $(ls src/*.c | grep -v curlinfo) src/toolx/*.c -l curl -l mbedtls -l mbedx509 -l mbedcrypto -l z
}
