# GNU bison, which writes parsers in C, C++, D & Java from a grammar. yacc has less, but needs nothing else
#   bison -d -o parse.c parse.y    writes parse.c & parse.h
version=3.8.2
source='https://ftp.gnu.org/gnu/bison/bison-3.8.2.tar.gz 06c9e13bdf7eb24d4ceb6b59205a4f67c2c7e7213119644430fe82fbd14a0abb'
needs=gnum4
tools='posix-xsi port gnum4'
build() {
	cd bison-$version
	# gnulib in lib/ has what a system may lack. It asks for waxos's own code in these
	for f in fpending freadahead freading fpurge fseterr getlocalename_l-unsafe; do
		[ ! -f lib/$f.c ] || : >lib/$f.c
	done
	cat ../waxos.c >lib/getprogname.c
	# what its tests get wrong:
	# - one for strstr has alarm stop a loop, which it doesn't here
	# - headers of only macros have no #line to be found by
	# - else it has its own posix_spawn, which wants to know what is in posix_spawnattr_t
	export acl_cv_path_LD=/bin/ld gl_cv_func_strstr_linear=no \
		gl_cv_next_limits_h='"/usr/include/limits.h"' gl_cv_next_float_h='"/usr/include/float.h"' \
		gl_cv_func_posix_spawn_secure_exec=yes gl_cv_func_posix_spawnp_secure_exec=yes \
		ac_cv_func_posix_spawn_file_actions_addchdir_np=yes gl_cv_onwards_func_posix_spawn_file_actions_addchdir_np=yes
	M4=/bin/gm4 port-configure --prefix=/usr --disable-nls
	printf '#include <strings.h>\n#define posix_spawn_file_actions_addchdir_np posix_spawn_file_actions_addchdir\n' >>lib/config.h
	# "built" is what automake has all make first
	echo 'built: $(BUILT_SOURCES)' >>Makefile
	make built
	make src/bison
	cp src/bison "$root/bin/"
	strip "$root/bin/bison"
	mkdir -p "$root/usr/share/bison"
	cp -R data/m4sugar data/skeletons data/xslt data/bison-default.css "$root/usr/share/bison/"
}
