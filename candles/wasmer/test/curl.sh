#!/bin/sh
# stands in for curl: says where packages are as the registry does, & gives them from $TOP
sums='syrusakbary/cowsay c7e7487ac3a41c18862f0bc76e8af0def0f12c4167d6fce5c1cc1b5d061f6bb7
syrusakbary/figlet 32ac92c79b31258117ece01da88b3e0a2ca24973fb80a1480f91a3a307763413
wasmer/coreutils 35028c4e6b9fa8cccdffdcab2007d1df3af31b3f2b22fb890d022d7ae723bbd3
wasmer/bash 059606d132e2e6bc1afe3b432ee64dcb1b1b059815c8bb213cf3b24798ef21e1
curl/curl e06f26011fcc52b8ddee87a9fec7b476f30876c8af26e5540ceca79a1d58da55
syrusakbary/jq bf2038c69ed7fca58e90b948cb86be64c64ee0854098035e40b5bc2f3916aa86
wasmer/pglite 4dd0b5db74b06ecf899f19fae460fd775fbb7a6a93663541786efacd633c7a10
python/python a9fa8202f1bf6a4eca8d31ee5f2b1970c8f45af5c5520cc954d28a133333d8e7
bad/sum 0000000000000000000000000000000000000000000000000000000000000000'
to= data=
for a; do
	case $last in -o) to=$a ;; --data-raw) data=$a ;; esac
	last=$a
done
if [ -n "$to" ]; then
	f=$TOP/${last##*/}
	[ -f "$f" ] || f=$0
	exec cp "$f" "$to"
fi
name=$(echo "$data" | sed 's/.*name:\\"\([^\\]*\).*/\1/')
sum=$(echo "$sums" | sed -n "s,^$name ,,p")
file=$sum
[ "$name" != bad/sum ] || file=x
echo '{"data":{"getPackage":{"lastVersion":{"version":"1","distribution":{"webcDownloadUrl":"https://cdn.wasmer.io/webcimages/'$file'.webc","webcSha256Hash":"'$sum'"}}}}}'
