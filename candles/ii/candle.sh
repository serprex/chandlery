# ii, an IRC client whose channels are dirs, each with a fifo, in, to write to & a file, out, to read
#   ii -s irc.libera.chat -n NICK &                 makes irc/irc.libera.chat in the home dir. -i DIR has it make that in DIR
#   echo "/j #waxos" >~/irc/irc.libera.chat/in       joins a channel, whose dir is then irc/irc.libera.chat/#waxos
version=2.0
source='https://dl.suckless.org/tools/ii-2.0.tar.gz 4f67afcd208c07939b88aadbf21497a702ad0a07f9b5a6ce861f9f39ffe5425b'
tools=posix-c-dev
build() {
	c17 -o "$root/bin/ii" ii-2.0/ii.c
}
