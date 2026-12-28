// NetSurf's window on waxos's screen, as a surface of libnsfb
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <waxos/screen.h>
#include "libnsfb.h"
#include "libnsfb_event.h"
#include "libnsfb_plot.h"
#include "libnsfb_plot_util.h"
#include "nsfb.h"
#include "surface.h"
#include "plot.h"
#include "cursor.h"
#include "waxos.h"

static int screen = -1;
static nsfb_bbox_t dirty;	// what the screen doesn't show yet

static void touch(nsfb_t *fb, const nsfb_bbox_t *box) {
	nsfb_bbox_t b = *box, all = { 0, 0, fb->width, fb->height };
	if (!nsfb_plot_clip(&all, &b)) return;
	if (dirty.x0 >= dirty.x1) dirty = b;
	else nsfb_plot_add_rect(&dirty, &b, &dirty);
}
// false when the last picture isn't shown yet
static bool show(nsfb_t *fb) {
	int w = dirty.x1 - dirty.x0, h = dirty.y1 - dirty.y0;
	if (w <= 0 || h <= 0) return true;
	if (waxos_screen_put(screen, fb->ptr + dirty.y0 * fb->linelen + dirty.x0 * 4, dirty.x0, dirty.y0, w, h, fb->linelen) < 0 && errno == EAGAIN)
		return false;
	memset(&dirty, 0, sizeof dirty);
	return true;
}

// ---- keys & the mouse

// libnsfb's key for each of Linux's that has no text
static int special(int code) {
	switch (code) {
	case 1: return NSFB_KEY_ESCAPE;
	case 14: return NSFB_KEY_BACKSPACE;
	case 15: return NSFB_KEY_TAB;
	case 28: case 96: return NSFB_KEY_RETURN;
	case 29: return NSFB_KEY_LCTRL;
	case 42: return NSFB_KEY_LSHIFT;
	case 54: return NSFB_KEY_RSHIFT;
	case 97: return NSFB_KEY_RCTRL;
	case 102: return NSFB_KEY_HOME;
	case 103: return NSFB_KEY_UP;
	case 104: return NSFB_KEY_PAGEUP;
	case 105: return NSFB_KEY_LEFT;
	case 106: return NSFB_KEY_RIGHT;
	case 107: return NSFB_KEY_END;
	case 108: return NSFB_KEY_DOWN;
	case 109: return NSFB_KEY_PAGEDOWN;
	case 111: return NSFB_KEY_DELETE;
	}
	return 0;
}
// false when NetSurf needn't know of it
static bool translate(nsfb_t *fb, const struct waxos_event *ev, nsfb_event_t *event) {
	// what the keys have on them on an American keyboard. There's no text for them while ctrl is down
	static const char plain[] = "\0\0001234567890-=\0\0qwertyuiop[]\0\0asdfghjkl;'`\0\\zxcvbnm,./";
	static int ctrl, wheel;
	int k;
	switch (ev->kind) {
	case EVENT_KEY:
		if (ev->code == 29 || ev->code == 97) ctrl = ev->value != 0;
		k = special(ev->code);
		if (!k && ctrl && ev->code < (int)sizeof plain) k = plain[ev->code];
		if (!k) return false;
		if (k == 'q' && ev->value) {
			event->type = NSFB_EVENT_CONTROL;
			event->value.controlcode = NSFB_CONTROL_QUIT;
			return true;
		}
		event->type = ev->value ? NSFB_EVENT_KEY_DOWN : NSFB_EVENT_KEY_UP;
		event->value.keycode = k;
		return true;
	case EVENT_TEXT:
		// those of enter, tab & such came as keys
		if (ev->value < ' ' || ev->value == 127) return false;
		event->type = NSFB_EVENT_KEY_DOWN;
		event->value.keycode = TEXT_KEY + ev->value;
		return true;
	case EVENT_MOVE:
		event->type = NSFB_EVENT_MOVE_ABSOLUTE;
		event->value.vector.x = ev->code;
		event->value.vector.y = ev->value;
		event->value.vector.z = 0;
		return true;
	case EVENT_BUTTON:
		if (ev->code < 0x110 || ev->code > 0x112) return false;
		event->type = ev->value ? NSFB_EVENT_KEY_DOWN : NSFB_EVENT_KEY_UP;
		event->value.keycode = ev->code == 0x110 ? NSFB_KEY_MOUSE_1 : ev->code == 0x111 ? NSFB_KEY_MOUSE_3 : NSFB_KEY_MOUSE_2;
		return true;
	case EVENT_WHEEL:
		wheel += ev->value;
		if (wheel > -120 && wheel < 120) return false;
		event->type = NSFB_EVENT_KEY_DOWN;
		event->value.keycode = wheel < 0 ? NSFB_KEY_MOUSE_4 : NSFB_KEY_MOUSE_5;
		wheel %= 120;
		return true;
	case EVENT_DRAW:
		touch(fb, &(nsfb_bbox_t){ 0, 0, fb->width, fb->height });
	}
	return false;
}
static long long now(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}
static bool input(nsfb_t *fb, nsfb_event_t *event, int timeout) {
	static struct waxos_event evs[32];
	static int next, n;
	long long end = timeout > 0 ? now() + timeout : 0;
	for (;;) {
		while (next < n)
			if (translate(fb, &evs[next++], event)) return true;
		bool shown = show(fb);
		if (timeout > 0 && (timeout = end - now()) < 0) timeout = 0;
		struct pollfd p = { screen, POLLIN | (shown ? 0 : POLLOUT) };
		int r = poll(&p, 1, timeout);
		if (r < 0 && errno == EINTR) continue;
		if (r <= 0) return false;
		if (!(p.revents & POLLIN)) {
			if (p.revents & POLLOUT) continue;
			// the screen is gone
			event->type = NSFB_EVENT_CONTROL;
			event->value.controlcode = NSFB_CONTROL_QUIT;
			return true;
		}
		ssize_t got = read(screen, evs, sizeof evs);
		next = 0;
		n = got > 0 ? got / (ssize_t)sizeof *evs : 0;
	}
}

// ---- the surface

static int geometry(nsfb_t *fb, int width, int height, enum nsfb_format_e format) {
	// the screen keeps the size it's opened with
	if (fb->ptr) return -1;
	if (width > 0) fb->width = width;
	if (height > 0) fb->height = height;
	// red first, as the screen has it
	fb->format = NSFB_FMT_XBGR8888;
	select_plotters(fb);
	fb->linelen = fb->width * 4;
	return 0;
}
static int initialise(nsfb_t *fb) {
	screen = waxos_screen(fb->width, fb->height, O_CLOEXEC | O_NONBLOCK);
	if (screen < 0) {
		fprintf(stderr, "netsurf: %s\n", errno == ENODEV ? "there's no screen here" : errno == EBUSY ? "another program has the screen" : "can't open the screen");
		return -1;
	}
	// NetSurf draws its own arrow
	waxos_screen_mouse(screen, MOUSE_HIDDEN);
	fb->ptr = calloc(fb->height, fb->linelen);
	return fb->ptr ? 0 : -1;
}
static int finalise(nsfb_t *fb) {
	if (screen >= 0) close(screen);
	screen = -1;
	free(fb->ptr);
	fb->ptr = NULL;
	return 0;
}
// what's in box is about to be drawn
static int claim(nsfb_t *fb, nsfb_bbox_t *box) {
	struct nsfb_cursor_s *c = fb->cursor;
	if (c && c->plotted && nsfb_plot_bbox_intersect(box, &c->savloc)) {
		touch(fb, &c->savloc);
		nsfb_cursor_clear(fb, c);
	}
	return 0;
}
static int update(nsfb_t *fb, nsfb_bbox_t *box) {
	struct nsfb_cursor_s *c = fb->cursor;
	if (c && !c->plotted && c->pixel) {
		nsfb_cursor_plot(fb, c);
		touch(fb, &c->savloc);
	}
	touch(fb, box);
	return 0;
}
static int cursor(nsfb_t *fb, struct nsfb_cursor_s *c) {
	if (!c || !c->plotted) return true;
	touch(fb, &c->savloc);
	nsfb_cursor_clear(fb, c);
	nsfb_cursor_plot(fb, c);
	touch(fb, &c->savloc);
	return true;
}
const nsfb_surface_rtns_t waxos_rtns = {
	.initialise = initialise,
	.finalise = finalise,
	.geometry = geometry,
	.input = input,
	.claim = claim,
	.update = update,
	.cursor = cursor,
};

char *waxos_kept(const char *name) {
	const char *home = getenv("HOME");
	if (!home || !*home) home = "/tmp";
	size_t n = strlen(home) + strlen(name) + sizeof "/.netsurf/";
	char *path = malloc(n);
	if (!path) return NULL;
	snprintf(path, n, "%s/.netsurf", home);
	mkdir(path, 0700);
	snprintf(path, n, "%s/.netsurf/%s", home, name);
	return path;
}
