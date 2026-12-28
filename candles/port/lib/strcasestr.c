#include <string.h>
#include <strings.h>
#include <port/bsd.h>
char *strcasestr(const char *s, const char *what) {
	size_t n = strlen(what);
	for (;; s++) {
		if (!strncasecmp(s, what, n)) return (char *)s;
		if (!*s) return NULL;
	}
}
