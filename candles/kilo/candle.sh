# kilo, a small text editor. It colors C & C++. A file that isn't there is made when it's saved
#   kilo FILE     ctrl+S saves, ctrl+Q quits & ctrl+F finds, where arrows go to the next or last match, enter stays there & escape goes back
commit=323d93b29bd89a2cb446de90c4ed4fea1764176e
version=0.0.1
source="https://github.com/antirez/kilo/archive/$commit.tar.gz 79e62c23fdf369fa0cbbeaab9fd8ae2848dcc0156faf6efc89ea274528b39723"
tools='posix-c-dev port'
build() {
	# the terminal always gives enter as a newline, even with ICRNL off
	sed 's/ENTER = 13/ENTER = 10/' "kilo-$commit/kilo.c" >kilo.c
	cc -include port/gnu.h -o "$root/bin/kilo" kilo.c
}
