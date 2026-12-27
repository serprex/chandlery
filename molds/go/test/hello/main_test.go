package main

import "testing"

func TestShout(t *testing.T) {
	if s, err := Shout("abc"); s != "ABC" || err != nil {
		t.Fatal(s, err)
	}
}
