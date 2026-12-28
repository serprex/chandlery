version=5.5.1
commit=daf5fbe1f8113f3cdb69ebf7054cf743cd1a19e2
source="https://github.com/serprex/luwa/archive/$commit.tar.gz e73f880f721db9b2f5c49318768d63c72ae20e339282ef05314319fa4395ed2e"
needs='base wash'
tools='base posix lua'
run=luwa
build() {
	mkdir "$root/lib"
	wa luwa.wa "$root/bin/luwa"
	# compiles the prelude, with the compiler mkcomp.lua makes
	wa luac.wa /tmp/luac
	chmod +x /tmp/luac
	export LUAC='/tmp/luac /tmp/comp.wasm'
	cd "luwa-$commit"
	lua rt/mkcomp.lua /tmp/comp.wasm
	lua rt/mkrt.lua "$root/lib/luwa.wasm"
}
