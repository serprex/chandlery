# cacert, the certificates Mozilla trusts, in /etc/ssl/cert.pem. It has no programs: name it in needs, & look there
# https://curl.se/docs/caextract.html has new ones
version=2026-12-03
source='https://curl.se/ca/cacert-2026-12-03.pem e356a5219f234da64b8589947e3a6f1ed9fc0906358c8d354d804bf3c0ff2f12'
tools=posix-xsi
build() {
	mkdir -p "$root/etc/ssl"
	cp cacert-$version.pem "$root/etc/ssl/cert.pem"
}
