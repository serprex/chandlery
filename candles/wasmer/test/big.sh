# big.sh PAGES: writes a module that starts with that much memory, & says ok with what's at 36 MiB. PAGES is bytes in hex, as wasm has them.
# It has a block whose type is number 256. That's 2 bytes, & who takes it for 1 finds memory.grow after it
hex() { printf "$(printf '\\%03o' $(echo "$*" | sed 's/[^ ][^ ]*/0x&/g'))"; }
hex 00 61 73 6d 01 00 00 00
# 257 types: all are of a func without params, but for number 1, which is fd_write's
hex 01 8a 06 81 02 60 00 00 60 04 7f 7f 7f 7f 01 7f
i=0
while [ $i -lt 255 ]; do hex 60 00 00; i=$((i + 1)); done
hex 02 23 01 16
printf wasi_snapshot_preview1
hex 08
printf fd_write
set -- $1
hex 00 01 03 02 01 00 05 0$(($# + 2)) 01 00 $*
hex 07 13 02 06
printf memory
hex 02 00 06
printf _start
hex 00 01
hex 0a 27 01 25 00 41 00 41 80 80 80 12 36 02 00 41 04 41 03 36 02 00
hex 02 80 02 41 40 1a 0b
hex 41 01 41 00 41 01 41 08 10 00 1a 0b
hex 0b 0c 01 00 41 80 80 80 12 0b 03
echo ok
