// draw FONT ..: draws letters of each font. draw FONT show: prints its H
#include <ft2build.h>
#include FT_FREETYPE_H
#include <stdio.h>
#include <string.h>

static void ok(int bad, const char *what, const char *font) {
	if (!bad) return;
	fprintf(stderr, "%s: %s\n", font, what);
	exit(1);
}
int main(int argc, char **argv) {
	FT_Library lib;
	FT_Face f;
	int show = argc == 3 && !strcmp(argv[2], "show");
	ok(FT_Init_FreeType(&lib), "it doesn't start", "FreeType");
	for (int i = 1; i < argc - show; i++) {
		ok(FT_New_Face(lib, argv[i], 0, &f), "can't open it", argv[i]);
		ok(FT_Set_Pixel_Sizes(f, 0, 16), "it has no size 16", argv[i]);
		static const int how[] = { FT_LOAD_RENDER, FT_LOAD_RENDER | FT_LOAD_FORCE_AUTOHINT, FT_LOAD_RENDER | FT_LOAD_NO_HINTING };
		for (int h = 0; h < 3; h++) {
			for (const char *c = show ? "H" : "AQgi&"; *c; c++) {
				ok(!FT_Get_Char_Index(f, *c), "a letter isn't there", argv[i]);
				ok(FT_Load_Char(f, *c, how[h]), "can't draw a letter", argv[i]);
				FT_Bitmap *b = &f->glyph->bitmap;
				long ink = 0;
				for (unsigned y = 0; y < b->rows; y++) for (unsigned x = 0; x < b->width; x++) ink += b->buffer[y * b->pitch + x];
				ok(ink < 255 * 8 || b->rows > 20, "a letter looks wrong", argv[i]);
				if (!show || h) continue;
				for (unsigned y = 0; y < b->rows; y++, puts(""))
					for (unsigned x = 0; x < b->width; x++) putchar(b->buffer[y * b->pitch + x] > 127 ? '#' : '.');
			}
		}
		FT_Done_Face(f);
	}
	FT_Done_FreeType(lib);
}
