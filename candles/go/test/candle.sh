# go builds, runs & tests a program that starts others
source=
tools="$tools posix"
build() {
	set -x
	export HOME=/tmp/home
	mkdir -p $HOME hello
	cd hello
	go version | grep -q "^go version go$version wasip1/wasm"
	[ "$(go env GOROOT)" = /bin/goroot ]
	printf 'module hello\n\ngo 1.27\n' >go.mod
	cat >main.go <<'END'
package main

import (
	"fmt"
	"os"
	"os/exec"
	"strings"
)

func Shout(s string) string {
	c := exec.Command("tr", "a-z", "A-Z")
	c.Stdin = strings.NewReader(s)
	out, err := c.Output()
	if err != nil {
		panic(err)
	}
	return string(out)
}

func main() {
	c := make(chan string)
	go func() { c <- Shout("hello") }()
	fmt.Println(<-c, len(os.Args))
	fmt.Println(exec.Command("sh", "-c", "exit 3").Run())
}
END
	cat >main_test.go <<'END'
package main

import "testing"

func TestShout(t *testing.T) {
	if s := Shout("abc"); s != "ABC" {
		t.Fatal(s)
	}
}
END
	go build
	printf 'HELLO 2\nexit status 3\n' >want
	./hello a | diff want -
	go run . a | diff want -
	go test .
	go vet .
	[ -z "$(gofmt -l .)" ]
	echo 'package main;func main(){x:=1}' >/tmp/bad.go
	st=0
	go build /tmp/bad.go 2>err || st=$?
	[ $st = 1 ]
	grep -q 'declared and not used: x' err
}
