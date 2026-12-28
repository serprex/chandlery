# git, which keeps the history of files, with http & https to reach others'
#   git clone https://github.com/OWNER/REPO
version=2.98.0
source='https://www.kernel.org/pub/software/scm/git/git-2.98.0.tar.gz c11dc31fe699c007d646d1d109be63afceb6da1e0c33b71b6e0e7bab4b95bca7'
# hooks, git submodule & such are for sh. vi & more are what it starts to edit & show
needs='posix-upe cacert'
tools='posix-xsi port zlib mbedtls libcurl'
programs="daemon http-backend sh-i18n--envsubst"
scripts="filter-branch merge-octopus merge-one-file merge-resolve quiltimport request-pull submodule sh-i18n sh-setup"
absent="git-archimport git-cvsexportcommit git-cvsimport git-cvsserver git-difftool git-gui git-http-push git-imap-send git-instaweb git-mergetool
	git-p4 git-send-email git-shell git-svn gitk gitweb"
# objs NAME: the .c files that its Makefile always has in that
objs() { sed -n "s/^$1 += \([a-z].*\)\.o\$/\1.c/p" Makefile; }
build() {
	. /usr/lib/port.sh
	cd git-$version
	edit compat/posix.h "/^#define _XOPEN_SOURCE 600/s/.*/#include \"waxos.h\"/"
	# more shows colours as ^[[m. git config color.pager true has them, for another pager
	edit pager.c "s/^int pager_use_color = 1/int pager_use_color = 0/"
	sh GIT-VERSION-GEN . version-def.h.in version-def.h
	# what needs perl, python, tk or an editor of its own is left out, & so git help has none of it
	sh tools/generate-cmdlist.sh $(for p in $absent; do echo "--exclude-program $p"; done) . command-list.h
	sh tools/generate-configlist.sh . config-list.h
	sh tools/generate-hooklist.sh . hook-list.h
	{
		objs LIB_OBJS
		objs REFTABLE_OBJS
		echo varint.c unix-socket.c unix-stream-server.c sha1dc_git.c sha256/block/sha256.c
		echo compat/fopen.c compat/mmap.c compat/qsort_s.c compat/stub/procinfo.c
	} | tr ' ' '\n' | sort -u >lib
	flags='-include port/bsd.h -I ../include -I . -I compat/regex'
	objects o/lib $flags -- $(cat lib) common-main.c
	objects o/lib $flags -D SHA1DC_NO_STANDARD_INCLUDES -D SHA1DC_INIT_SAFE_HASH_DEFAULT=0 -D 'SHA1DC_CUSTOM_INCLUDE_SHA1_C="git-compat-util.h"' \
		-D 'SHA1DC_CUSTOM_INCLUDE_UBC_CHECK_C="git-compat-util.h"' -- sha1dc/sha1.c sha1dc/ubc_check.c
	objects o/lib $flags -D GAWK -D NO_MBSUPPORT -- compat/regex/regex.c
	objects o/builtin $flags -- git.c $(objs BUILTIN_OBJS)
	objects o/programs $flags -- $(for p in $programs; do echo $p.c; done)
	objects o/http $flags -- http.c http-walker.c remote-curl.c http-fetch.c
	ar -rc libgit.a o/lib/*.o
	link() { cc -o "$root/bin/$1" $2 libgit.a $3 -l z; }
	link git "$(echo o/builtin/*.o)"
	for p in $programs; do link git-$p o/programs/$p.o; done
	http='o/http/http.o o/http/http-walker.o'
	link git-remote-https "o/http/remote-curl.o $http" '-l curl -l mbedtls -l mbedx509 -l mbedcrypto'
	link git-http-fetch "o/http/http-fetch.o $http" '-l curl -l mbedtls -l mbedx509 -l mbedcrypto'
	strip "$root"/bin/*
	# a candle has no links
	printf '#!/bin/sh\nexec git-remote-https "$@"\n' >"$root/bin/git-remote-http"
	for p in receive-pack upload-archive upload-pack; do printf '#!/bin/sh\nexec git %s "$@"\n' $p >"$root/bin/git-$p"; done
	for p in $scripts; do
		sed 's,@SHELL_PATH@,/bin/sh,; s,@DIFF@,diff,; s,@LOCALEDIR@,/usr/share/locale,; s,@USE_GETTEXT_SCHEME@,fallthrough,; s,@PAGER_ENV@,LESS=FRX LV=-c,' \
			git-$p.sh >"$root/bin/git-$p"
	done
	mkdir -p "$root/etc/git/templates"
	cd templates
	for f in hooks/*.sample; do
		sed 's,@PERL_PATH@,perl,' $f >edited
		cat edited >$f
	done
	find description hooks/*.sample info/exclude | pax -r -w "$root/etc/git/templates"
}
