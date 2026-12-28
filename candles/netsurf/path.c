// Paths, as SVG has, which NetSurf's framebuffer frontend lacks. FreeType draws them, as it does letters
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <libnsfb.h>
#include <libnsfb_plot.h>
#include <libnsfb_plot_util.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H
#include FT_STROKER_H
#include "utils/errors.h"
#include "netsurf/plot_style.h"
#include "netsurf/plotters.h"
#include "path.h"

// what's farther than this from the window needn't be in its place
#define FAR 16000

static FT_Library lib;

static void fill(nsfb_t *fb, FT_Outline *o, colour c) {
	nsfb_bbox_t box, clip;
	FT_BBox b;
	FT_Outline_Get_CBox(o, &b);
	box.x0 = b.xMin >> 6;
	box.x1 = (b.xMax + 63) >> 6;
	box.y0 = -b.yMax >> 6;
	box.y1 = (-b.yMin + 63) >> 6;
	nsfb_plot_get_clip(fb, &clip);
	if (!nsfb_plot_clip(&clip, &box)) return;
	FT_Bitmap to = { .rows = box.y1 - box.y0, .width = box.x1 - box.x0, .pitch = box.x1 - box.x0, .num_grays = 256, .pixel_mode = FT_PIXEL_MODE_GRAY };
	to.buffer = calloc(to.rows, to.pitch);
	if (!to.buffer) return;
	FT_Outline_Translate(o, -box.x0 * 64L, box.y1 * 64L);
	if (!FT_Outline_Get_Bitmap(lib, o, &to)) nsfb_plot_glyph8(fb, &box, to.buffer, to.pitch, c);
	free(to.buffer);
}
static void stroke(nsfb_t *fb, FT_Outline *path, bool open, const plot_style_t *style, float scale) {
	FT_Stroker s;
	FT_Outline o;
	FT_UInt points, contours;
	// no line is thinner than a pixel
	FT_Fixed half = plot_style_fixed_to_float(style->stroke_width) * scale * 32;
	if (FT_Stroker_New(lib, &s)) return;
	FT_Stroker_Set(s, half < 32 ? 32 : half, FT_STROKER_LINECAP_BUTT, FT_STROKER_LINEJOIN_MITER_FIXED, 4 << 16);
	if (!FT_Stroker_ParseOutline(s, path, open) && !FT_Stroker_GetCounts(s, &points, &contours) &&
		points && points < 32768 && contours < 32768 && !FT_Outline_New(lib, points, contours, &o)) {
		o.n_points = o.n_contours = 0;
		FT_Stroker_Export(s, &o);
		fill(fb, &o, style->stroke_colour);
		FT_Outline_Done(lib, &o);
	}
	FT_Stroker_Done(s);
}
static FT_Pos near(float v) { return (v < -FAR ? -FAR : v > FAR ? FAR : v) * 64; }

nserror waxos_path(nsfb_t *fb, const plot_style_t *style, const float *p, unsigned n, const float t[6]) {
	FT_Outline o;
	int points = 0, contours = 0, start = 0;
	bool open = false, closed = true;
	if (!lib && FT_Init_FreeType(&lib)) return NSERROR_NOMEM;
	// each point takes two numbers at least, & a move is one too
	if (!n) return NSERROR_OK;
	if (n / 2 + 1 > 32767 || FT_Outline_New(lib, n / 2 + 1, n / 2 + 1, &o)) return NSERROR_NOMEM;
	for (unsigned i = 0; i < n;) {
		int op = p[i++], more = op == PLOTTER_PATH_BEZIER ? 3 : op == PLOTTER_PATH_CLOSE ? 0 : 1;
		if (op == PLOTTER_PATH_CLOSE) { closed = true; continue; }
		if (i + more * 2 > n) break;
		if (op == PLOTTER_PATH_MOVE) {
			// the one before ends here. One of only a point is nothing
			if (points - start > 1) {
				o.contours[contours++] = points - 1;
				open |= !closed;
			} else points = start;
			start = points;
			closed = false;
		}
		for (int k = 0; k < more; k++, i += 2) {
			float x = p[i], y = p[i + 1];
			// as FreeType has it, up is more
			o.points[points].x = near(t[0] * x + t[2] * y + t[4]);
			o.points[points].y = -near(t[1] * x + t[3] * y + t[5]);
			o.tags[points++] = more == 3 && k < 2 ? FT_CURVE_TAG_CUBIC : FT_CURVE_TAG_ON;
		}
	}
	if (points - start > 1) {
		o.contours[contours++] = points - 1;
		open |= !closed;
	} else points = start;
	if (contours) {
		o.n_points = points;
		o.n_contours = contours;
		// fill moves what it's given
		if (style->fill_type != PLOT_OP_TYPE_NONE && style->fill_colour != NS_TRANSPARENT) {
			FT_Outline copy;
			if (!FT_Outline_New(lib, points, contours, &copy)) {
				FT_Outline_Copy(&o, &copy);
				fill(fb, &copy, style->fill_colour);
				FT_Outline_Done(lib, &copy);
			}
		}
		if (style->stroke_type != PLOT_OP_TYPE_NONE && style->stroke_colour != NS_TRANSPARENT)
			stroke(fb, &o, open, style, sqrtf(fabsf(t[0] * t[3] - t[1] * t[2])));
	}
	FT_Outline_Done(lib, &o);
	return NSERROR_OK;
}
