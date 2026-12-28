## Candles

This is waxwing's main index. See [waxwing docs](https://github.com/serprex/waxos/blob/main/candles/docs/candle.md) for more info on candles

## Index

<https://serprex.github.io/chandlery/index> lists candles: `NAME VERSION KEY SIZE ROOT MAGNET`

Packages are torrents, ROOT is its Merkle root. So the index's signature is for packages too

Signed with SLH-DSA-SHA2-128s. Public key for `/etc/wick/chandleries`:

```
main https://serprex.github.io/chandlery/index e764fb8fd559f510aa112848d9b54224e764e81b4c45d46222c3a9824215cc26
```

GitHub actions build packages. Refresh seedbox with:

```
./index.sh seed DIR
```

`./index.sh seed --mirror DIR` also removes packages that are no longer in the index

Then add DIR/torrents/*.torrent to a BitTorrent client, or have `btseed` give them. In a clone of waxos:

```
CANDLES=/path/to/chandlery/candles CPU=linux ./run.sh -l btseed -r DIR:/var/wick
```

It looks in DIR each minute, so nothing has to be restarted after a refresh. Port 6881 has to be open

## Molds

Molds build wasm blobs which can't be built by waxos directly. Language runtimes are patched to use waxos's wider POSIX interface beyond WASI 0.1
