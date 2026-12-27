package main

import (
	"fmt"
	"io"
	"os"
	"os/exec"
	"strings"
)

// Shout has another program do it
func Shout(s string) (string, error) {
	c := exec.Command("tr", "a-z", "A-Z")
	c.Stdin = strings.NewReader(s)
	out, err := c.Output()
	return string(out), err
}

func main() {
	s, err := Shout("hello from go")
	fmt.Println(s, err)
	r, w := io.Pipe()
	go func() { fmt.Fprint(w, "goroutines"); w.Close() }()
	b, _ := io.ReadAll(r)
	fmt.Println(string(b), len(os.Args))
	err = exec.Command("sh", "-c", "exit 3").Run()
	fmt.Println(err)
}
