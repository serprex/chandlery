# clang & clang++ build programs, & they run
source=
tools="$tools posix"
build() {
	set -x
	cat >a.c <<'END'
#include <math.h>
#include <stdio.h>
int add(int, int);
int main(int argc, char **argv) { printf("%d %.3f %s\n", add(2, 3), sqrt(argc + 1), argv[1]); }
END
	echo 'int add(int a, int b) { return a + b; }' >b.c
	clang -O2 -c a.c b.c
	clang a.o b.o -o a
	[ "$(./a x)" = '5 1.732 x' ]
	# from a library, with debug info
	llvm-ar rcs libb.a b.o
	llvm-nm libb.a | grep -q ' T add$'
	clang -g a.c -L . -l b -o a
	[ "$(./a y)" = '5 1.732 y' ]
	cat >p.cc <<'END'
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
int main() {
	std::map<std::string, int> m{{"b", 2}, {"a", 1}};
	for (auto &[k, v] : m) std::cout << k << v << ' ';
	try { throw std::runtime_error("thrown"); } catch (std::exception &e) { std::cout << e.what() << '\n'; }
}
END
	clang++ -O2 -fwasm-exceptions p.cc -l unwind -o p
	[ "$(./p)" = 'a1 b2 thrown' ]
	st=0
	echo 'int main() { return 0' | clang -x c - 2>err || st=$?
	[ $st = 1 ]
	grep -q "expected ';' after return statement" err
}
