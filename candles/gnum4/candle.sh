# GNU m4. The program is gm4, as m4 is the one of POSIX. Flex & bison run it
version=1.4.21
source='https://ftp.gnu.org/gnu/m4/m4-1.4.21.tar.gz 38ae59f7a30bf9c108193cc5c25fbb06014f21e230c7ede2eff614f7b7c37ed8'
needs=wash
tools='posix-xsi port'
run=gm4
build() {
	. /usr/lib/port.sh
	cd m4-$version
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
	port-configure --prefix=/usr --disable-nls
	printf '#include <strings.h>\n#define posix_spawn_file_actions_addchdir_np posix_spawn_file_actions_addchdir\n' >>lib/config.h
	# make has no ::, which is only for RCS & SCCS here. "built" is what automake has all make first
	for f in lib/Makefile src/Makefile; do
		edit $f '/^%:: /d'
		echo 'built: $(BUILT_SOURCES)' >>$f
	done
	(cd lib && make built && make all-am)
	(cd src && make m4)
	cp src/m4 "$root/bin/gm4"
	strip "$root/bin/gm4"
}
