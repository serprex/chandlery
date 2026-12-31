// In place of Programs/python.c. A program has 1 MiB of stack, too little for Python when it recurses through C, so it gets more.
// The kernel also has a limit, of 2M locals & temporaries for a thread. Python's interpreter has 2000, so stacks() in candle.sh has each call of it
// take 12 KiB, & this is full after about 800
#include "Python.h"
#include <stdlib.h>
enum { SIZE = 10 << 20 };
extern _Thread_local uintptr_t stack_low; // in ceval.c
void stack_to(char *); // in stack.wa
static _Noreturn void run(int argc, char **argv) { exit(Py_BytesMain(argc, argv)); }
int main(int argc, char **argv) {
	char *low = malloc(SIZE);
	if (low) {
		stack_low = (uintptr_t)low;
		stack_to(low + SIZE);
	}
	run(argc, argv);
}
