## Candles

This is waxwing's main index. See [waxwing docs](https://github.com/serprex/waxos/blob/main/candles/docs/candle.md) for more info on candles

## Index

<https://serprex.github.io/chandlery/index> lists candles: `NAME VERSION KEY SIZE ROOT MAGNET`

It's signed with SLH-DSA-SHA2-128s, which is post-quantum. This line in `/etc/wick/chandleries` has the public key:

```
main https://serprex.github.io/chandlery/index e764fb8fd559f510aa112848d9b54224e764e81b4c45d46222c3a9824215cc26
```

Packages are distributed as torrents, ROOT is its Merkle root. So the index's signature is for packages too.

GitHub actions sign with secret `INDEX_KEY` of environment `github-pages`, which only main can use

GitHub actions build packages. Refresh seedbox with:

```
./index.sh seed DIR
```

Then add DIR/torrents/*.torrent to a BitTorrent client, with DIR as where they are saved. A magnet isn't enough to seed the first copy, as its info comes from other peers

## Molds

Molds build wasm blobs which can't be built by waxos directly. Language runtimes are patched to use waxos's wider POSIX interface beyond WASI 0.1
