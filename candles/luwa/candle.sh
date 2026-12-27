version=5.5.1
commit=283b9113b1d2ede7917b858054cffd5507eb1787
source="https://github.com/serprex/luwa/archive/$commit.tar.gz d362a2866c15dce820728bbeb27a487788c334b570127d43aa2757121eb67d41"
needs='base wash'
tools='base posix lua'
wants=cwd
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
