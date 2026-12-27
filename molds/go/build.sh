#!/bin/sh
# Go for waxos: all of it, with the go command, as go.dev's own archives have it. Everyone who runs this gets the same bytes
#   molds/go/build.sh
# waxos.patch makes Go's wasip1 port use what waxos has & WASI doesn't: processes, pipes, locks, modes, signals & the current dir.
# Its std is patched too, so programs built with it can do the same. Those only import from waxos what they use
. "$(dirname "$0")/../lib.sh"
. "$here/version"
name=go-$version-waxos$release
fresh "$work/$name"
cd "$work/$name"
unpack "$(fetch "https://dl.google.com/go/go$version.linux-amd64.tar.gz" $sum)" host
unpack "$(fetch "https://dl.google.com/go/go$version.linux-amd64.tar.gz" $sum)" src
(cd src && patch -p1 --no-backup-if-mismatch <"$here/waxos.patch")
mkdir made home
(
	cd src/src
	# the host's go, but with the patched source
	env -i PATH="$PATH" HOME="$work/$name/home" GOROOT="$work/$name/src" GOTOOLCHAIN=local GOENV=off GOTELEMETRY=off CGO_ENABLED=0 GOOS=wasip1 GOARCH=wasm \
		../../host/bin/go build -trimpath -ldflags='-s -w' -o ../../made/ \
		cmd/go cmd/gofmt cmd/asm cmd/cgo cmd/compile cmd/cover cmd/fix cmd/link cmd/preprofile cmd/vet
)
mkdir -p go/bin go/pkg/tool/wasip1_wasm
# Go's own tests take more room than all else
tar -C src -cf - --exclude='*_test.go' --exclude=testdata --exclude=./bin --exclude=./pkg/tool --exclude=./test --exclude=./api --exclude=./doc --exclude=./misc . | tar -C go -xf -
mv made/go made/gofmt go/bin/
mv made/* go/pkg/tool/wasip1_wasm/
# there's no way to get another toolchain for waxos
sed -i 's/^GOTOOLCHAIN=.*/GOTOOLCHAIN=local/' go/go.env
grep -q '^GOTOOLCHAIN=local$' go/go.env
pack $name go
