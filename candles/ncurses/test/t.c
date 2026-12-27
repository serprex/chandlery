// Draws with colors, a panel, a menu, or a form, & shows which keys it gets
#include <curses.h>
#include <form.h>
#include <locale.h>
#include <menu.h>
#include <panel.h>
#include <string.h>
#include <termios.h>

static void draw(void) {
	int c;
	printw("size %dx%d colors %d\n", LINES, COLS, COLORS);
	addwstr(L"wide \u00e9\u4e2d\n");
	attrset(A_BOLD | COLOR_PAIR(1));
	addstr("red\n");
	attrset(A_NORMAL);
	WINDOW *w = newwin(3, 9, 5, 25);
	new_panel(w);
	box(w, 0, 0);
	mvwaddstr(w, 1, 1, "a panel");
	update_panels();
	doupdate();
	// a line for each key, as only what changes is written
	while ((c = getch()) != 'q') {
		if (c == KEY_RESIZE) printw("now %dx%d\n", LINES, COLS);
		else printw("key %s\n", keyname(c));
		if (c == 's') tcsetwinsize(0, &(struct winsize){20, 50});
		update_panels();
		doupdate();
	}
}
static void choose(void) {
	ITEM *items[] = {new_item("one", "1st"), new_item("two", "2nd"), new_item("three", "3rd"), 0};
	MENU *m = new_menu(items);
	int c;
	post_menu(m);
	refresh();
	while ((c = getch()) != '\n') menu_driver(m, c == KEY_DOWN ? REQ_DOWN_ITEM : REQ_UP_ITEM);
	unpost_menu(m);
	mvprintw(6, 0, "chose %s", item_name(current_item(m)));
	refresh();
	getch();
}
static void fill(void) {
	FIELD *fields[] = {new_field(1, 10, 0, 7, 0, 0), new_field(1, 10, 2, 7, 0, 0), 0};
	set_field_type(fields[1], TYPE_REGEXP, "^[0-9]+ *$");
	FORM *f = new_form(fields);
	int c;
	post_form(f);
	refresh();
	while ((c = getch()) != '\n') form_driver(f, c == '\t' ? REQ_NEXT_FIELD : c);
	// letters don't match the 2nd one's type
	c = form_driver(f, REQ_VALIDATION);
	mvprintw(6, 0, "%s: %.3s,%.3s", c == E_OK ? "good" : "bad", field_buffer(fields[0], 0), field_buffer(fields[1], 0));
	refresh();
	getch();
}

int main(int argc, char **argv) {
	setlocale(LC_ALL, "");
	initscr();
	cbreak();
	noecho();
	keypad(stdscr, TRUE);
	if (has_colors()) {
		start_color();
		init_pair(1, COLOR_RED, COLOR_BLACK);
	}
	if (!strcmp(argv[1], "draw")) draw();
	else if (!strcmp(argv[1], "choose")) choose();
	else fill();
	endwin();
	puts("ended");
	return 0;
}
