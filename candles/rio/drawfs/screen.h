/* devdraw.c & devmouse.c with each other, & with screen.c */
typedef struct Cursor Cursor;
extern Cursor cursor;
extern QLock	drawlock;

void	absmousetrack(int, int, int, ulong);
void	mousetrack(int, int, int, ulong);
Point	mousexy(void);
void	mouseaccelerate(int);
void	mouseresize(void);
void	mouseredraw(void);
void	mousectl(Cmdbuf*);
int	m3mouseputc(Queue*, int);
int	m5mouseputc(Queue*, int);
int	mouseputc(Queue*, int);

Memdata*	attachscreen(Rectangle*, ulong*, int*, int*, int*);
void	flushmemscreen(Rectangle);
void	arrowmoved(void);
void	getcolor(ulong, ulong*, ulong*, ulong*);
int	setcolor(ulong, ulong, ulong, ulong);
void	blankscreen(int);
void	setcursor(Cursor*);
/* it's only drawn on what's shown, so there's nothing to put back */
#define	cursoron()
#define	cursoroff()
#define	ishwimage(i)	0

void	deletescreenimage(void);
void	resetscreenimage(void);
void	drawflush(void);

/* for drawfs.c */
void	screeninit(char*);
int	screenevent(int*);	/* whether it was for the screen or mouse */
void	screenproc(void*);
extern int	screenfd;
extern QLock	big;		/* who has it is in the kernel's part */
extern Dev	drawdevtab, mousedevtab, kbddevtab;
void	kbdevent(int*);
