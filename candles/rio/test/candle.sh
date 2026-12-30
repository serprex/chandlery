# The tests of rio. They need a screen, so wick test only builds them. In waxos's dir:
#   CPU=linux ./run.sh -g x.ppm -l rio/test -- rc /test/rio.rc
needs=rio
tools=posix-xsi
build() {
	mkdir -p "$root/test"
	cp rio.rc "$root/test/"
}
