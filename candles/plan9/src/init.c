/*
 * The first program: sets the environment & namespace, & then runs the
 * command it's given, or the one in /etc/waxos/init, or a shell. When that ends, so does the system.
 * Not Plan 9's own, which also starts services & the network
 */
#include <u.h>
#include <libc.h>
#include <auth.h>

void
main(int argc, char **argv)
{
	char *user, *path, wd[512], cmd[512];
	int fd, n;

	argv0 = "init";
	user = getuser();
	putenv("cputype", "wasm");
	putenv("objtype", "wasm");
	putenv("service", "terminal");
	putenv("sysname", sysname());
	getwd(wd, sizeof wd);
	if(newns(user, nil) < 0)
		fprint(2, "init: %r\n");
	if(argc < 2){
		n = 0;
		if((fd = open("/etc/waxos/init", OREAD)) >= 0){
			n = readn(fd, cmd, sizeof cmd - 1);
			close(fd);
		}
		if(n > 0){
			cmd[n] = 0;
			execl("/bin/rc", "rc", "-lc", cmd, nil);
		}
		execl("/bin/rc", "rc", "-li", nil);
		sysfatal("can't run rc: %r");
	}
	/* a command starts where the system did, not at home */
	chdir(wd);
	path = argv[1];
	if(strchr(path, '/') == nil && path[0] != '#')
		path = smprint("/bin/%s", path);
	exec(path, argv+1);
	fprint(2, "init: %r\n");
	exits("127");
}
