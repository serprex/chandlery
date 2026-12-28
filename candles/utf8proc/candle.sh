# utf8proc, a library that normalizes, folds case of, & splits UTF-8 text to graphemes. It has no programs: name it in tools, & build with
# c17 -l utf8proc
version=2.12.0
source='https://github.com/JuliaStrings/utf8proc/releases/download/v2.12.0/utf8proc-2.12.0.tar.gz a393fbef160835fb315bc3e91ba8d86f7a73a7cec9e6198b6c60b848b498bfeb'
tools=posix-xsi
build() {
	mkdir -p "$root/usr/include" "$root/usr/lib"
	cd utf8proc-$version
	c17 -c -D UTF8PROC_STATIC utf8proc.c
	ar -rc "$root/usr/lib/libutf8proc.a" utf8proc.o
	cp utf8proc.h "$root/usr/include/"
}
