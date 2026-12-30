// What layers/p9 gives programs, see sys_names in its sys.wa. A call gives 0, or what it is that went wrong, & then errstr has it too
#define CALL(name) static _Import("plan9", #name) int sys_##name
CALL(errstr)(char*, int, char*, int);
CALL(open)(char*, int, int, int*);
CALL(create)(char*, int, int, ulong, int*);
CALL(close)(int);
CALL(pread)(int, void*, long, vlong, long*);
CALL(pwrite)(int, void*, long, vlong, long*);
CALL(seek)(int, vlong, int, vlong*);
CALL(dup)(int, int, int*);
CALL(pipe)(int*);
CALL(fd2path)(int, char*, int);
CALL(chdir)(char*, int);
CALL(remove)(char*, int);
CALL(stat)(char*, int, uchar*, int, int*);
CALL(fstat)(int, uchar*, int, int*);
CALL(wstat)(char*, int, uchar*, int);
CALL(fwstat)(int, uchar*, int);
CALL(fork)(int*, int);
CALL(rfork)(int);
CALL(exec)(char*, int, char*, int);
CALL(await)(char*, int, int*);
CALL(sleep)(long);
CALL(alarm)(ulong, long*);
CALL(notify)(int);
CALL(sigtake)(char*, int);
CALL(rendezvous)(void*, void*, void**);
CALL(bind)(char*, int, char*, int, int);
CALL(mount)(int, int, char*, int, int, char*, int);
CALL(unmount)(char*, int, char*, int);
CALL(fauth)(int, char*, int, int*);
static _Import("plan9", "exits") void sys_exits(char*, int);
static _Import("wasi_snapshot_preview1", "args_sizes_get") int sys_args_sizes(int*, int*);
static _Import("wasi_snapshot_preview1", "args_get") int sys_args(char**, char*);
static _Import("wasi_snapshot_preview1", "clock_time_get") int sys_clock(int, vlong, vlong*);

// what noted, notejmp, & procfork share. Each process has its own
typedef struct Notes Notes;
struct Notes {
	void	(*f)(void*, char*);	// what notify was given
	int	busy;			// f runs, & other notes wait
	jmp_buf	back;			// where noted goes
};
extern _Thread_local Notes _notes;
extern void (*_onexits)(char*);	// procfork has a process it made end by this
