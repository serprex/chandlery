# Go, with the go command, gofmt & the source of its std
#   go run hello.go
#   go build                 in a dir with a go.mod. What's built is wasm that runs here, GOOS=wasip1 GOARCH=wasm
# It comes built, by molds/go/build.sh in chandlery. Its std is patched to have processes, pipes, locks & signals, which WASI has none of. There's no cgo.
# What it built before is in ~/.cache/go-build. The first build takes longer, as std is compiled then
version=1.27.5
source="https://github.com/serprex/chandlery/releases/download/go-$version/go-$version-waxos.tar.gz e83ad80c339ddc55f424414c03bf4410843fcda6492889a6950fd0ece6a6dad4"
needs=wash
tools=posix
build() {
	# go only runs tools that are 755, & has them in its own root. A candle has those only in bin, so all of it goes there
	to=/bin/goroot
	# go finds the rest by where it is
	for n in go gofmt; do printf '#!/bin/sh\nexec %s/bin/%s "$@"\n' $to $n >"$root/bin/$n"; done
	# moved, as waxos has little room for another copy
	mv go "$root$to"
}
