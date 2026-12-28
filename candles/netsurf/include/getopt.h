// NetSurf asks for getopt_long, but has no long options
#include <unistd.h>
struct option { const char *name; int has_arg, *flag, val; };
#define getopt_long(argc, argv, opts, longs, index) getopt(argc, argv, opts)
