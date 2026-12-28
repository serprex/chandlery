# xmlwf, which tells if XML is well-formed
#   xmlwf FILE ..       prints where each is not. It stops after the first that isn't, but for -k
#   xmlwf -d DIR FILE   also writes it to DIR as canonical XML
from=libexpat
tools='posix-xsi libexpat'
build() {
	cd expat-$version/xmlwf
	c17 -D _XOPEN_SOURCE=800 -I ../lib -o "$root/bin/xmlwf" xmlwf.c xmlfile.c codepage.c readfilemap.c ../lib/xcs.c -l expat -l m
}
