export HOME=/tmp/home PATH=$PATH:/go/bin
mkdir -p $HOME
cd /test/hello
go version
go build && ./hello a
go run . || echo "run gave $?"
# how long it took isn't always the same
go test . | awk '{ print $1, $2 }'
go vet . && echo vetted
echo 'package main;func main(){x:=1}' >/tmp/bad.go
go build /tmp/bad.go || echo "build gave $?"
gofmt /tmp/bad.go
