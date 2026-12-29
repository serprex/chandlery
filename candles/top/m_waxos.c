// What top asks of the system, see machine.h
#include "os.h"
#include <errno.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/statvfs.h>
#include <time.h>
#include "machine.h"
#include "utils.h"

// The first program with a pid of at least this, see op_proc in waxos's os/os.wa. Gives an errno
static _Import("waxos", "proc") int wax_proc(int pid, void *buf, int len, int *size);
typedef struct {
	int pid, ppid, state, argz;
	long long start, cpu, mem; // in ns, & start is since 1970
	char args[4096];
} Info;

typedef struct {
	int pid, ppid, nice, state;
	long long start, cpu;
	double pcpu; // 100 is all of one core
	char *command;
} Proc;

enum { RUN = 1, SLEEP, STOP, STATES };
static char *state_names[] = { "", " running, ", " sleeping, ", " stopped, ", NULL };
static char *states[] = { "", "run", "sleep", "stop" };
static char *cpu_names[] = { "busy", "idle", NULL };
static char *file_names[] = { "K used, ", "K free", NULL };
static char *orders[] = { "cpu", "time", "pid", "command", NULL };
static int state_counts[STATES], cpu_states[2];
static long files[2];

static Info info;
static Proc *procs, *last; // in order of pid. last is what procs was the time before
static Proc **shown;
static int nprocs, nlast, room, lastroom;
static long long now, before;

static long long clock_ns(int clock) {
	struct timespec t;
	clock_gettime(clock, &t);
	return t.tv_sec * 1000000000LL + t.tv_nsec;
}

int machine_init(struct statics *s) {
	int size;
	s->procstate_names = state_names;
	s->cpustate_names = cpu_names;
	s->memory_names = file_names;
	s->order_names = orders;
	s->flags.fullcmds = 1;
	s->flags.idle = 1;
	s->flags.warmup = 1;
	// waxos started when its first program did. In a box that one can't be seen
	if (!wax_proc(1, &info, sizeof info, &size) && info.pid == 1) s->boottime = info.start / 1000000000;
	return 0;
}

void get_system_info(struct system_info *si) {
	struct statvfs v;
	if (!statvfs("/", &v)) {
		files[0] = (v.f_blocks - v.f_bfree) * (v.f_frsize / 1024);
		files[1] = v.f_bfree * (v.f_frsize / 1024);
	}
	si->last_pid = -1;
	si->cpustates = cpu_states;
	si->memory = files;
}

static int by_pid(const Proc *a, const Proc *b) { return (a->pid > b->pid) - (a->pid < b->pid); }
static int by_time(const Proc *a, const Proc *b) { return (a->cpu < b->cpu) - (a->cpu > b->cpu); }
static int by_cpu(const Proc *a, const Proc *b) {
	int c = (a->pcpu < b->pcpu) - (a->pcpu > b->pcpu);
	return c ? c : by_time(a, b);
}
static int by_command(const Proc *a, const Proc *b) { return strcmp(a->command, b->command); }
static int (*compares[])(const Proc *, const Proc *) = { by_cpu, by_time, by_pid, by_command };
static int order;
static int compare(const void *a, const void *b) {
	const Proc *p = *(Proc *const *)a, *q = *(Proc *const *)b;
	int c = compares[order](p, q);
	return c ? c : by_pid(p, q);
}

// The program's name, or with full all its args
static char *command(int full) {
	int n = info.argz < (int)sizeof info.args ? info.argz : (int)sizeof info.args - 1;
	char *a = info.args, *slash;
	a[n] = 0;
	if (full) {
		while (n && !a[n - 1]) n--;
		for (int i = 0; i < n; i++) if (!a[i]) a[i] = ' ';
	} else if ((slash = strrchr(a, '/')) && slash[1]) a = slash + 1;
	if (!(a = strdup(a))) { perror("top"); exit(EX_OSERR); }
	return printable(a);
}

static void *grown(void *p, int n, size_t size) {
	if (!(p = realloc(p, n * size))) { perror("top"); exit(EX_OSERR); }
	return p;
}

caddr_t get_process_info(struct system_info *si, struct process_select *sel, int index) {
	static Proc **next;
	Proc *t = last;
	int n = lastroom, k = 0, size;
	long long busy = 0, all;

	for (int i = 0; i < nlast; i++) free(last[i].command);
	last = procs, nlast = nprocs, lastroom = room;
	procs = t, nprocs = 0, room = n;
	before = now;
	now = clock_ns(CLOCK_MONOTONIC);
	long long real = clock_ns(CLOCK_REALTIME);
	memset(state_counts, 0, sizeof state_counts);

	for (int pid = 0; !wax_proc(pid, &info, sizeof info, &size); pid = info.pid + 1) {
		if (nprocs == room) procs = grown(procs, room = room ? room * 2 : 64, sizeof *procs);
		Proc *p = &procs[nprocs++];
		*p = (Proc){ info.pid, info.ppid, getpriority(PRIO_PROCESS, info.pid) };
		p->state = info.state == 'R' ? RUN : info.state == 'T' ? STOP : SLEEP;
		p->start = info.start;
		p->cpu = info.cpu;
		p->command = command(sel->fullcmd);
		state_counts[p->state]++;
		while (k < nlast && last[k].pid < p->pid) k++;
		// what a new one used is all since the last time. So is that of a pid that is used again
		int old = k < nlast && last[k].pid == p->pid && last[k].start == p->start;
		long long used = p->cpu - (old ? last[k].cpu : 0);
		long long span = before ? now - before : real - p->start;
		if (used < 0) used = 0;
		p->pcpu = span > 0 ? 100.0 * used / span : 0;
		// before the first time there's nothing to tell what was used since
		if (before) busy += used;
	}
	all = before ? (now - before) * sysconf(_SC_NPROCESSORS_ONLN) : 0;
	// what ended since then isn't counted
	cpu_states[0] = all > 0 ? busy < all ? busy * 1000 / all : 1000 : 0;
	cpu_states[1] = 1000 - cpu_states[0];

	shown = grown(shown, nprocs + 1, sizeof *shown);
	n = 0;
	for (int i = 0; i < nprocs; i++) {
		Proc *p = &procs[i];
		if (!sel->idle && p->state != RUN && p->pcpu < 0.05) continue;
		if (sel->uid != -1 && sel->uid != 0) continue;
		if (sel->command && !strstr(p->command, sel->command)) continue;
		shown[n++] = p;
	}
	order = index;
	qsort(shown, n, sizeof *shown, compare);
	si->p_total = nprocs;
	si->P_ACTIVE = n;
	si->procstates = state_counts;
	next = shown;
	return (caddr_t)&next;
}

static char header[] = "  PID X          PPID NICE STATE   TIME    CPU COMMAND";
char *format_header(char *user) {
	memcpy(header + 6, user, strlen(user));
	return header;
}

char *format_next_process(caddr_t handle, char *(*user)(int)) {
	static char line[MAX_COLS + 1];
	Proc *p = *(*(Proc ***)handle)++;
	snprintf(line, sizeof line, "%5d %-8.8s %6d %4d %-5s %6s %5.1f%% %s", p->pid, user(0), p->ppid, p->nice,
		states[p->state], format_time(p->cpu / 1000000000), p->pcpu, p->command);
	return line;
}

// All are root's
int proc_owner(int pid) { return kill(pid, 0) && errno == ESRCH ? -1 : 0; }
