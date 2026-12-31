// MPFever: watches Transport Fever 3 for macOS (Apple silicon, build 27439096) queue and apply its commands. It only
// watches: no command is changed, held or added. It writes ~/mpfever-trace.log. Start it with trace-game.sh.
//
// Found with tools/mac/find-places.pl, in the image's own addresses:
//   100baee88  CommandList::Add(list, entry, done, progress): x0 = &list, x1 = entry (0x38 bytes), x8 = the handle returned
//   100bb100c  CommandList::Swap(list, other)
//   100bb4f54  apply one command: x0 = context (+0x18 the engine), x1 = entry
// entry+0 points to the command; the command's kind is the 32 bit word at +0x958.
typedef unsigned long u64;
typedef unsigned int u32;

extern char** environ;
extern u32 _dyld_image_count(void);
extern const char* _dyld_get_image_name(u32 i);
extern long _dyld_get_image_vmaddr_slide(u32 i);
extern const void* _dyld_get_image_header(u32 i);
extern u32 mach_task_self_;
extern int mach_vm_protect(u32 task, u64 addr, u64 size, int set_max, int prot);
extern void sys_icache_invalidate(void* start, u64 len);
extern int pthread_create(u64* t, const void* attr, void* (*fn)(void*), void* arg);
extern int usleep(u32 us);
extern int open(const char* path, int flags, ...);
extern long write(int fd, const void* p, u64 n);
extern int getpid(void);

struct Line { char s[512]; int n; };
static int g_fd = -1;
static void put(struct Line* l, const char* s) { while (*s && l->n < 480) l->s[l->n++] = *s++; }
static void num(struct Line* l, u64 v, u32 base)
{
    char t[24]; int k = 0;
    do { u32 d = (u32)(v % base); t[k++] = (char)(d < 10 ? '0' + d : 'a' + d - 10); v /= base; } while (v);
    while (k && l->n < 480) l->s[l->n++] = t[--k];
}
static void flush(struct Line* l) { l->s[l->n++] = '\n'; if (g_fd >= 0) write(g_fd, l->s, (u64)l->n); l->n = 0; }

#define NHOOKS 3
enum { ADD, SWAP, APPLY };
static const char* const NAME[NHOOKS] = { "add", "swap", "apply" };
static const u64 ADDR[NHOOKS] = { 0x100baee88UL, 0x100bb100cUL, 0x100bb4f54UL };
// the first four instructions, which the hook replaces and the thunk runs instead
static const u32 WORDS[NHOOKS][4] = {
    { 0xa9ba6ffc, 0xa90167fa, 0xa9025ff8, 0xa90357f6 },
    { 0xd10143ff, 0xa9015ff8, 0xa90257f6, 0xa9034ff4 },
    { 0xa9ba6ffc, 0xa90167fa, 0xa9025ff8, 0xa90357f6 },
};
u64 trace_resume[NHOOKS];

struct Event { u64 time, caller, thread, object; u32 what, kind, extra; volatile u32 ready; };
#define RING 8192
static struct Event g_ring[RING];
static u32 g_head;
static volatile u32 g_tail;
static volatile u32 g_lost;
static u64 g_slide;

static u64 now(void) { u64 v; __asm__ volatile("mrs %0, cntvct_el0" : "=r"(v)); return v; }

__attribute__((used)) void trace_record(u32 what, u64* x0, u64* x1, u64* x2, u64 caller)
{
    u32 i = __atomic_load_n(&g_head, __ATOMIC_RELAXED);
    do { if (i - g_tail >= RING) { __atomic_add_fetch(&g_lost, 1, __ATOMIC_RELAXED); return; } }
    while (!__atomic_compare_exchange_n(&g_head, &i, i + 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED));
    struct Event* e = &g_ring[i % RING];
    u64 thread; __asm__ volatile("mrs %0, tpidrro_el0" : "=r"(thread));
    e->time = now(); e->caller = caller - g_slide; e->thread = thread & ~7UL; e->what = what; e->kind = 0xffffffffu; e->extra = 0;
    e->object = x0 ? (what == APPLY ? x0[3] : x0[0]) : 0;
    if (what == SWAP) { if (x1) e->extra = (u32)((x1[1] - x1[0]) / 0x38); }          // commands in the list given back
    else {
        if (x1 && x1[0]) e->kind = *(u32*)(x1[0] + 0x958);
        if (what == ADD) e->extra = x2 && x2[3] ? 1 : 0;                              // somebody waits for the result
        else if (x1) e->extra = (u32)((x1[2] - x1[1]) / 0x10);                        // entities the command names
    }
    __atomic_store_n(&e->ready, 1, __ATOMIC_RELEASE);
}

#define THUNK(n, i0, i1, i2, i3) \
    ".p2align 2\n.globl _trace_thunk_" #n "\n_trace_thunk_" #n ":\n" \
    "  stp x29, x30, [sp, #-0xe0]!\n  mov x29, sp\n" \
    "  stp x0, x1, [sp, #0x10]\n  stp x2, x3, [sp, #0x20]\n  stp x4, x5, [sp, #0x30]\n  stp x6, x7, [sp, #0x40]\n  str x8, [sp, #0x50]\n" \
    "  stp q0, q1, [sp, #0x60]\n  stp q2, q3, [sp, #0x80]\n  stp q4, q5, [sp, #0xa0]\n  stp q6, q7, [sp, #0xc0]\n" \
    "  mov x4, x30\n  mov x3, x2\n  mov x2, x1\n  mov x1, x0\n  mov w0, #" #n "\n  bl _trace_record\n" \
    "  ldp q0, q1, [sp, #0x60]\n  ldp q2, q3, [sp, #0x80]\n  ldp q4, q5, [sp, #0xa0]\n  ldp q6, q7, [sp, #0xc0]\n" \
    "  ldp x0, x1, [sp, #0x10]\n  ldp x2, x3, [sp, #0x20]\n  ldp x4, x5, [sp, #0x30]\n  ldp x6, x7, [sp, #0x40]\n  ldr x8, [sp, #0x50]\n" \
    "  ldp x29, x30, [sp], #0xe0\n" \
    "  .long " #i0 ", " #i1 ", " #i2 ", " #i3 "\n" \
    "  adrp x16, _trace_resume@PAGE\n  add x16, x16, _trace_resume@PAGEOFF\n  ldr x16, [x16, #(8 * " #n ")]\n  br x16\n"
__asm__(".text\n"
    THUNK(0, 0xa9ba6ffc, 0xa90167fa, 0xa9025ff8, 0xa90357f6)
    THUNK(1, 0xd10143ff, 0xa9015ff8, 0xa90257f6, 0xa9034ff4)
    THUNK(2, 0xa9ba6ffc, 0xa90167fa, 0xa9025ff8, 0xa90357f6));
extern void trace_thunk_0(void);
extern void trace_thunk_1(void);
extern void trace_thunk_2(void);

static int patch(u64 addr, const u32* words)
{
    u64 page = addr & ~0x3FFFUL, size = ((addr + 16 - page) + 0x3FFFUL) & ~0x3FFFUL;
    int r = mach_vm_protect(mach_task_self_, page, size, 0, 1 | 2 | 0x10);     // read, write, a copy of this process's own
    if (r) return r;
    for (int i = 0; i < 4; i++) ((volatile u32*)addr)[i] = words[i];
    r = mach_vm_protect(mach_task_self_, page, size, 0, 1 | 4);                // read, execute
    sys_icache_invalidate((void*)addr, 16);
    return r;
}

// one line for each of the first 60 events of a kind from the same place; after that they are only counted
struct Key { u32 what, kind; u64 caller, thread, count; };
#define KEYS 512
static struct Key g_key[KEYS];
static int g_keys;

static void* writer(void* unused)
{
    (void)unused;
    u64 freq; __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(freq));
    u64 start = now(), summary = start;
    struct Line l; l.n = 0;
    for (;;) {
        usleep(100000);
        while (g_ring[g_tail % RING].ready) {
            struct Event* p = &g_ring[g_tail % RING];
            __atomic_thread_fence(__ATOMIC_ACQUIRE);
            struct Event e = *p;
            p->ready = 0;
            __atomic_store_n(&g_tail, g_tail + 1, __ATOMIC_RELEASE);
            int k = 0;
            while (k < g_keys && !(g_key[k].what == e.what && g_key[k].kind == e.kind && g_key[k].caller == e.caller && g_key[k].thread == e.thread)) k++;
            if (k == g_keys) {
                if (g_keys == KEYS) continue;
                g_keys++; g_key[k].what = e.what; g_key[k].kind = e.kind; g_key[k].caller = e.caller; g_key[k].thread = e.thread;
            }
            if (++g_key[k].count > 60) continue;
            put(&l, "ms "); num(&l, (e.time - start) * 1000 / freq, 10);
            put(&l, " "); put(&l, NAME[e.what]);
            if (e.what != SWAP) { put(&l, " kind "); num(&l, e.kind, 10); }
            put(&l, " from "); num(&l, e.caller, 16);
            put(&l, " thread "); num(&l, e.thread, 16);
            put(&l, " object "); num(&l, e.object, 16);
            put(&l, " extra "); num(&l, e.extra, 10);
            flush(&l);
        }
        if (now() - summary < freq * 10) continue;
        summary = now();
        put(&l, "summary at ms "); num(&l, (summary - start) * 1000 / freq, 10); put(&l, " lost "); num(&l, g_lost, 10); flush(&l);
        for (int k = 0; k < g_keys; k++) {
            put(&l, "  "); num(&l, g_key[k].count, 10); put(&l, " x "); put(&l, NAME[g_key[k].what]);
            if (g_key[k].what != SWAP) { put(&l, " kind "); num(&l, g_key[k].kind, 10); }
            put(&l, " from "); num(&l, g_key[k].caller, 16); put(&l, " thread "); num(&l, g_key[k].thread, 16); flush(&l);
        }
    }
    return 0;
}

__attribute__((constructor)) static void trace_init(void)
{
    // the game's image, or nothing: this library may also be handed to programs the game starts
    long image = -1;
    for (u32 i = 0; i < _dyld_image_count(); i++) {
        const char* name = _dyld_get_image_name(i); const char* want = "/TransportFever3";
        int n = 0, w = 0; while (name[n]) n++; while (want[w]) w++;
        int k = 0; while (n >= w && k < w && name[n - w + k] == want[k]) k++;
        if (k == w) { image = i; break; }
    }
    if (image < 0) return;
    char path[512]; int n = 0; const char* home = "/tmp";
    for (char** e = environ; *e; e++) if ((*e)[0] == 'H' && (*e)[1] == 'O' && (*e)[2] == 'M' && (*e)[3] == 'E' && (*e)[4] == '=') home = *e + 5;
    while (*home && n < 480) path[n++] = *home++;
    for (const char* t = "/mpfever-trace.log"; *t; t++) path[n++] = *t;
    path[n] = 0;
    g_fd = open(path, 0x0001 | 0x0008 | 0x0200, 0644);                          // write, append, create
    struct Line l; l.n = 0;
    put(&l, "MPFever trace 1, process "); num(&l, (u64)getpid(), 10); flush(&l);
    g_slide = (u64)_dyld_get_image_vmaddr_slide((u32)image);

    // the build: its uuid, before any address of it is touched
    const u32* h = (const u32*)_dyld_get_image_header((u32)image);
    const u32* c = h + 8; int same = 0;
    static const unsigned char want[16] = { 0x70, 0xa1, 0x05, 0x20, 0x08, 0xdc, 0x3f, 0x2a, 0xb3, 0x39, 0xc1, 0x7d, 0x98, 0xfe, 0x76, 0x61 };
    for (u32 i = 0; i < h[4]; i++, c = (const u32*)((const char*)c + c[1]))
        if (c[0] == 0x1b) { const unsigned char* u = (const unsigned char*)(c + 2); same = 1; for (int k = 0; k < 16; k++) if (u[k] != want[k]) same = 0; }
    if (!same) { put(&l, "another build of the game: nothing touched"); flush(&l); return; }
    for (int i = 0; i < NHOOKS; i++) {
        const u32* f = (const u32*)(ADDR[i] + g_slide);
        for (int k = 0; k < 4; k++) if (f[k] != WORDS[i][k]) { put(&l, "place differs: "); put(&l, NAME[i]); put(&l, ", nothing touched"); flush(&l); return; }
    }
    void* thunk[NHOOKS] = { (void*)&trace_thunk_0, (void*)&trace_thunk_1, (void*)&trace_thunk_2 };
    for (int i = 0; i < NHOOKS; i++) {
        u64 t = (u64)thunk[i];
        u32 w[4] = { 0x58000050u, 0xd61f0200u, (u32)t, (u32)(t >> 32) };       // ldr x16, #8; br x16; the thunk's address
        trace_resume[i] = ADDR[i] + g_slide + 16;
        int r = patch(ADDR[i] + g_slide, w);
        put(&l, "hook "); put(&l, NAME[i]); put(&l, r ? " FAILED " : " set "); num(&l, (u64)(u32)r, 10); flush(&l);
    }
    u64 id; pthread_create(&id, 0, writer, 0);
}
