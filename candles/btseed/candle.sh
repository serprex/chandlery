# btseed, a daemon that gives the packages in /var/wick to BitTorrent peers, as btget. ./index.sh seed DIR gets them, where DIR is that /var/wick
# Its run is the daemon, at port 6881. More flags can follow
version=1
tools=waxwing
wants='net /etc/resolv.conf /var/wick'
run=btseed
build() {
	wa sha256.wa sha256.o
	c17 -D _XOPEN_SOURCE=800 -o "$root/bin/btseed" btseed.c sha256.o
}
