// webp A.webp B.ppm: whether they're the same picture, & it's still so once it's packed again
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <webp/decode.h>
#include <webp/encode.h>

static void ok(int good, const char *what) {
	if (good) return;
	fprintf(stderr, "%s\n", what);
	exit(1);
}
static uint8_t *file(const char *name, size_t *n) {
	FILE *f = fopen(name, "rb");
	uint8_t *p = malloc(1 << 20);
	ok(f && p, "can't read a file");
	*n = fread(p, 1, 1 << 20, f);
	fclose(f);
	return p;
}
int main(int argc, char **argv) {
	size_t n, np;
	int w, h, pw, ph, at = 0;
	ok(argc == 3, "it takes two files");
	uint8_t *a = file(argv[1], &n), *b = file(argv[2], &np);
	uint8_t *rgb = WebPDecodeRGB(a, n, &w, &h);
	ok(rgb != NULL, "can't unpack it");
	ok(sscanf((char *)b, "P6 %d %d 255%n", &pw, &ph, &at) == 2 && at, "the other isn't a PPM");
	ok(w == pw && h == ph && np == at + 1 + (size_t)w * h * 3, "the sizes differ");
	// upstream's own was made with other rounding
	for (int i = 0; i < w * h * 3; i++) ok(abs(rgb[i] - b[at + 1 + i]) <= 1, "the pictures differ");

	uint8_t *packed, *again;
	n = WebPEncodeLosslessRGB(rgb, w, h, w * 3, &packed);
	ok(n && n < (size_t)w * h * 3, "can't pack it without loss");
	again = WebPDecodeRGB(packed, n, &pw, &ph);
	ok(again && w == pw && h == ph && !memcmp(rgb, again, (size_t)w * h * 3), "it changed");
	n = WebPEncodeRGB(rgb, w, h, w * 3, 75, &packed);
	again = WebPDecodeRGB(packed, n, &pw, &ph);
	ok(again && w == pw && h == ph, "can't pack it with loss");
	double off = 0;
	for (int i = 0; i < w * h * 3; i++) off += abs(rgb[i] - again[i]);
	ok(off / (w * h * 3) < 8, "too much was lost");
}
