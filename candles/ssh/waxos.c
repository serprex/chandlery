// What's in here takes the place of openbsd-compat/getrrsetbyname.c
#include "includes.h"
#include "getrrsetbyname.h"

// Host keys from DNS, for VerifyHostKeyDNS, which is off by default. There's no resolver for such records, so none is found
int getrrsetbyname(const char *name, unsigned class, unsigned type, unsigned flags, struct rrsetinfo **set) { return ERRSET_FAIL; }
void freerrset(struct rrsetinfo *set) {}

// For KnownHostsCommand. There are no groups but the one each user has
int initgroups(const char *name, gid_t group) { return 0; }
