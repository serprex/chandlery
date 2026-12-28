# port, what C programs from elsewhere want that POSIX doesn't have. It's only for builds: name it in tools, & have cc in place of c17.
# port.sh there has functions for recipes: . /usr/lib/port.sh
version=1
needs=posix-xsi
tools=posix-xsi
build() {
	mkdir -p "$root/usr/include" "$root/usr/lib"
	cp cc port-check port-configure "$root/bin/"
	cp port.sh "$root/usr/lib/"
	cp -R include/port "$root/usr/include/"
	mkdir o
	(cd o && c17 -c -D _XOPEN_SOURCE=800 -I ../include -I ../include/port ../lib/*.c && ar -rc "$root/usr/lib/libport.a" *.o)
}
