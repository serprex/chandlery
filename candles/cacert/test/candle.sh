# the list is whole: over 100 certificates, each in base64 from its first line to its last
tools="$tools posix-xsi" source=
build() {
	awk '
		/^-----BEGIN CERTIFICATE-----$/ { if (in_) bad = 1; in_ = 1; lines = 0; next }
		/^-----END CERTIFICATE-----$/ { if (!in_ || !lines) bad = 1; in_ = 0; n++; next }
		in_ { lines++; if (!/^[A-Za-z0-9+\/]+=*$/) bad = 1 }
		END { exit bad || in_ || n <= 100 }
	' /etc/ssl/cert.pem
}
