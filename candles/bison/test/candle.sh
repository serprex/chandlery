# upstream's tests, 10 at a time. Those for C++, D & Java are skipped, as there's no compiler for them, & a few that want perl or the like
tools="$tools posix-xsi port"
build() {
	cd ../bison-$version
	export top=$PWD
	mkdir t
	sed "s,@CC@,cc -include port/gnu.h -include alloca.h,; s/@BISON_CXX_WORKS@/false/; s/@C_COMPILER_POSIXLY_CORRECT@/true/; s/@EGREP@/grep -E/; s/@[A-Z_a-z0-9]*@//g; /LIBS=/s/=.*/= }/" tests/atlocal.in >t/atlocal
	# it has them say bison, wherever it is
	printf '#!/bin/sh\nBISON_PROGRAM_NAME=bison exec /bin/bison "$@"\n' >t/bison
	chmod +x t/bison
	# tail -1 isn't POSIX
	sed 's/tail -1/tail -n 1/' tests/testsuite >t/testsuite
	i=0
	while [ $i -lt 776 ]; do echo $((i + 1))-$((i + 10 > 776 ? 776 : i + 10)); i=$((i + 10)); done >t/batches
	xargs -n 1 -P 16 sh -c '
		d=t/$1
		mkdir $d && cd $d && cp ../atlocal ../bison .
		printf "%s\n" "at_testdir=$d" "abs_builddir=$top/$d" at_srcdir=../../tests "abs_srcdir=$top/tests" at_top_srcdir=../.. "abs_top_srcdir=$top" \
			at_top_build_prefix=../../ "abs_top_builddir=$top" at_top_builddir=../../ EXEEXT= "AUTOTEST_PATH=$d" SHELL=/bin/sh >atconfig
		sh ../testsuite $1 >out 2>&1 || :' sh <t/batches
	cat t/*/out | sed -n 's/^ *\([0-9]*: .*[^ ]\)  *FAILED.*/\1/p' | sort -n >fails
	echo "$(cat t/*/out | grep -c ' ok *$') passed, $(cat t/*/out | grep -c ' skipped ') skipped"
	[ ! -s fails ] || { cat fails; cat t/*/testsuite.dir/*/testsuite.log | grep -v '^| ' | head -n 300; exit 1; }
}
