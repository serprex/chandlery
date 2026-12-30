#include <u.h>
#include <libc.h>
#include <auth.h>

// There's no factotum yet, so a server that wants a login isn't mounted
int
amount(int fd, char *mntpt, int flags, char *aname)
{
	int afd;

	afd = fauth(fd, aname);
	if(afd >= 0){
		close(afd);
		werrstr("the server wants a login");
		return -1;
	}
	return mount(fd, -1, mntpt, flags, aname);
}
