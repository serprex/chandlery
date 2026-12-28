# zlib's own test: strings, files, large buffers, & a dictionary
tools="$tools posix-xsi"
build() {
	c17 -D _XOPEN_SOURCE=800 -o example "../zlib-$version/test/example.c" -l z
	./example
}
