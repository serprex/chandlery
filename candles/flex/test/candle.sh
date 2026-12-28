# upstream's tests, but for those in C++ & those that look at flex's messages. bison is there as some scanners are for its parsers
tools="$tools posix-xsi port bison"
build() {
	cd ../flex-$version/tests
	# config.h is only there for these to include. testmaker.sh has a command of GNU sed
	: >config.h
	sed 's/filter=m4/filter=gm4/; s,-e "/###/Q0",-n -e "/###/q" -e p,' testmaker.sh >m && cat m >testmaker.sh
	# upstream's names for tests never have it make these for a reentrant scanner, so nobody saw that
	sed 's/\(yytables_[a-z]*(.*\)yyscanner)/\1lexer)/' testmaker.m4 >m && cat m >testmaker.m4
	cat >one.sh <<-'T'
		# one.sh NAME: builds the test NAME, & runs it
		set -e
		n=$1 in=
		c="cc -include port/gnu.h -I ../src -I ."
		scan() { flex -o $1.c $1.l; }
		case $n in
		bison_*)
			bison -d -p test -o ${n}_parser.c ${n}_parser.y
			flex -o ${n}_scanner.c --header-file=${n}_scanner.h ${n}_scanner.l
			$c -o $n ${n}_parser.c ${n}_scanner.c ${n}_main.c ;;
		header_*) scan ${n}_scanner && $c -o $n ${n}_scanner.c ${n}_main.c ;;
		multiple_*) scan ${n}_1 && scan ${n}_2 && $c -o $n ${n}_1.c ${n}_2.c ${n}_main.c ;;
		top) scan top && $c -o top top.c top_main.c ;;
		*)
			[ -f $n.l ] || sh testmaker.sh $n.l
			case $n in posixlycorrect*) export POSIXLY_CORRECT=1 ;; tableopts*) in='-i ./tableopts.txt' ;; esac
			scan $n
			$c -o $n $n.c -l l ;;
		esac
		case $n in *.direct) sh testwrapper-direct.sh ./$n ;; *) sh testwrapper.sh -d . $in -r ./$n ;; esac
	T
	{
		for r in *.rules; do
			for b in nr r c99; do
				case $r$b in tableopts* | lexcompat.rulesr | lexcompat.rulesc99 | posixlycorrect.rulesr | posixlycorrect.rulesc99) ;; *) echo ${r%.rules}_$b ;; esac
			done
		done
		for k in opt ser ver; do for b in nr r; do for o in Ca Ce Cf CxF Cm Cem Cae Caef CaexF Cam Caem; do echo tableopts_${k}_${b}_$o; done; done; done
		printf '%s\n' bison_nr bison_yylloc bison_yylval header_nr header_r multiple_scanners_nr multiple_scanners_r top
		# these have a main of their own
		ls *.l | sed 's/\.l$//' | grep -Ev '^(bison|header|multiple|flex_debug|pthread|top$|yywrap)'
	} >names
	xargs -n 1 -P 16 sh -c 'timeout 40 sh one.sh $1 >$1.out 2>&1 || echo $1' sh <names | sort >fails
	echo "$(($(wc -l <names) - $(wc -l <fails))) passed"
	[ ! -s fails ] || { while read -r n; do echo "== $n"; tail -n 8 $n.out; done <fails; exit 1; }
}
