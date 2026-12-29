# jq, which picks from JSON & changes it
#   jq . FILE              prints it indented
#   jq -r '.[].name' FILE  the name of each, as plain text
# localtime & strflocaltime give UTC, as libc has no time zones
version=1.8.2
source='https://github.com/jqlang/jq/releases/download/jq-1.8.2/jq-1.8.2.tar.gz 71b8d6e8f5fe81f6c6d0d110e3892251f6ce76ed095abd315e26e6e1193af3af'
tools='posix-xsi port'
build() {
	. /usr/lib/port.sh
	cd jq-$version
	# cc has it as 800
	edit src/builtin.c "/^# define _XOPEN_SOURCE$/d"
	# waxos.c has the main that runs it
	edit src/main.c "s/^int main(/int jq_main(/"
	# what make has: its version is there already
	od -v -A n -t o1 src/builtin.jq | sed 's/  */ 0/g; s/ \(0[0-7]*\)/\1,/g' >src/builtin.inc
	echo '#define JQ_CONFIG "waxos"' >src/config_opts.inc
	set --
	for f in acos acosh asin asinh atan atan2 atanh cbrt ceil copysign cos cosh drem erf erfc exp exp10 exp2 expm1 fabs fdim floor fma fmax fmin fmod \
		frexp gamma hypot j0 j1 jn ldexp lgamma lgamma_r log log10 log1p log2 logb modf nearbyint nextafter nexttoward pow remainder rint round scalb scalbln \
		significand sin sinh sqrt tan tanh tgamma trunc y0 y1 yn \
		atexit getentropy gettimeofday gmtime gmtime_r localtime localtime_r memmem pthread pthread_key_create pthread_once setenv setlocale strftime strptime \
		timegm tm_tm_gmt_off isatty libonig alloca_h inttypes_h stdint_h sys_time_h sys_types_h unistd_h; do
		set -- "$@" -D "HAVE_$(echo $f | tr a-z A-Z)=1"
	done
	# Oniguruma, for regular expressions, comes with it. Its settings are here too
	: >vendor/oniguruma/src/config.h
	o=vendor/oniguruma/src
	cc -include port/gnu.h -include port/bsd.h -include ../waxos.h "$@" -D IEEE_8087=1 -D USE_DECNUM=1 \
		-D SIZEOF_INT=4 -D SIZEOF_LONG=4 -D SIZEOF_LONG_LONG=8 -D SIZEOF_VOIDP=4 -I . -I src -I vendor -I $o -o "$root/bin/jq" \
		$(ls src/*.c | grep -v inject_errors) ../waxos.c vendor/decNumber/*.c \
		$(ls $o/*.c | grep -vE '/(mktable|regposix|regposerr|koi8|unicode_(egcb|wb|property|fold)_data.*)\.c') -l m
}
