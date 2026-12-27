## Candles

This is waxwing's main index. See [waxwing docs](https://github.com/serprex/waxos/blob/main/candles/docs/candle.md) for more info on candles

## Index

https://serprex.github.io/chandlery/waxwing/index lists candles: `NAME VERSION KEY SIZE ROOT MAGNET`

Packages are distributed as torrents, ROOT is its Merkle root.

GitHub actions build packages. Refresh seedbox with:

```
curl -fsS https://serprex.github.io/chandlery/waxwing/index | sed 's/.*&dn=//' | while read -r f; do
	[ -f "$f" ] || gh run download -R serprex/chandlery -n "$f" </dev/null
done
```

## Molds

Molds build wasm blobs which can't be built by waxos directly. Language runtimes are patched to use waxos's wider POSIX interface beyond WASI 0.1
