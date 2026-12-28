# answer.sh ASKED PAGE [HEADER]: one answer over http, PAGE.gz. What it was asked goes to the file ASKED
cr=$(printf '\r')
while IFS= read -r l && [ "$l" != "$cr" ]; do printf '%s\n' "${l%"$cr"}"; done >$1.part
printf 'HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nContent-Encoding: gzip\r\nConnection: close\r\n%s\r\n' "${3:+$3$cr
}"
cat $2.gz
mv $1.part $1
