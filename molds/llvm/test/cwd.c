#include <stdio.h>
#include <unistd.h>

// paths are from where it was started, & then from where it went
int main(void) {
	char dir[256];
	printf("%s %d\n", getcwd(dir, sizeof dir), access("cwd.c", F_OK));
	chdir("..");
	printf("%d %d\n", access("cwd.c", F_OK), access("test/cwd.c", F_OK));
}
