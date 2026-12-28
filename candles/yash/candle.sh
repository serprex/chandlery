# yash, a shell that follows POSIX closely, & has arrays, [[ & more besides. As sh, or with -o posixly-correct, it's only the POSIX one
version=2.62
source='https://github.com/magicant/yash/releases/download/2.62/yash-2.62.tar.gz 4ee4871dd041fe73e269351d68c1fccecfc892d99ef125473c30335f6df0d3ee'
needs=posix
tools='posix-xsi port'
run=yash
build() {
	cd yash-$version
	CC=cc ./configure --prefix=/usr --disable-lineedit --disable-nls --disable-socket --disable-ulimit
	make yash
	cp yash "$root/bin/"
}
