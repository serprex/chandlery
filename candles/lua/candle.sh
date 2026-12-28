# Lua 5.5 in C, from its repo, which has its tests too. sh is for os.execute & io.popen
version=5.5.1
commit=7579fc9d7ed90240487251dfb69168f8e64e9294 # v5.5.1
source="https://github.com/lua/lua/archive/$commit.tar.gz 93f129a074841f432a77094d41abd04c0224a6b21e376714440665f5a7e3c5a8"
needs='base wash'
tools=posix-c-dev
run=lua
build() {
	# onelua.c includes all the others
	# with LUA_USE_POSIX it would want _setjmp & _longjmp, which Issue 8 took out
	c17 -D LUA_USE_POSIX -D 'LUAI_THROW(L,c)=longjmp((c)->b, 1)' -D 'LUAI_TRY(L,c,f,ud)=if (setjmp((c)->b) == 0) ((f)(L, ud))' \
		-o "$root/bin/lua" "lua-$commit/onelua.c"
}
