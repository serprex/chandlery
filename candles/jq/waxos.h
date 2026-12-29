// jq has these as ({ }) of GNU C. What it gives them can be evaluated twice
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

// Functions of math that jq has for programs, but POSIX doesn't
#include <math.h>
static double drem(double x, double y) { return remainder(x, y); }
static double exp10(double x) { return pow(10, x); }
static double gamma(double x) { return lgamma(x); }
static double lgamma_r(double x, int *sign) {
	x = lgamma(x);
	*sign = signgam;
	return x;
}
static double scalb(double x, double y) {
	if (isnan(x) || isnan(y)) return x + y;
	if (isinf(y)) return y > 0 ? x * y : x / -y;
	if (rint(y) != y) return NAN;
	return scalbn(x, y > 9999 ? 9999 : y < -9999 ? -9999 : (int)y);
}
static double significand(double x) { return x == 0 || !isfinite(x) ? x : scalbn(x, -ilogb(x)); }
