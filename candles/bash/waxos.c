// What's in here takes the place of lib/sh/fpurge.c
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

// Drops what wasn't written yet, as in a fork, where the parent writes it too. stdio has no call for that, but it does so when a write fails
int fpurge(FILE *f) {
	int fd = fileno(f), flags = fcntl(fd, F_GETFD), kept = fcntl(fd, F_DUPFD_CLOEXEC, 10);
	// with nowhere to keep it, leave it as it is
	if (flags >= 0 && kept < 0) return -1;
	if (kept >= 0) close(fd);
	fflush(f);
	if (kept >= 0) {
		dup2(kept, fd);
		fcntl(fd, F_SETFD, flags);
		close(kept);
	}
	clearerr(f);
	return 0;
}
