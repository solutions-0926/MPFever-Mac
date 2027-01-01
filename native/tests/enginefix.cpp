// engine_fixes.cpp on a piece of memory laid out as the game's code: the change where every word is as known, nothing elsewhere.
#include "../unix/engine_fixes.cpp"
#include <sys/mman.h>
#include <vector>

#if defined(__aarch64__) || defined(__arm64__)
void FixDraws(const GameImage&, void (*)(const char*)) { }      // enginedraws.cpp
#endif
static int g_refuse = -1, g_patches = 0;
int PlatformPatch(void* at, const uint32_t* words, size_t count) { if (g_refuse == g_patches++) return 1; memcpy(at, words, count * 4); return 0; }
#if defined(__aarch64__) || defined(__arm64__)
static char g_said[4000];
static void Say(const char* s) { strncat(g_said, s, sizeof(g_said) - strlen(g_said) - 2); strcat(g_said, "\n"); }
static int g_bad = 0;
static void Check(bool ok, const char* what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) { g_bad++; printf("%s", g_said); } }
// Runs the code at `at` with the registers of r and the stack `sp`; every way out of the code is a jump to mpf_test_out, which
// writes the registers back. So the game's own four instructions and ours are run on the same input and compared.
struct Run { uint64_t x[29], v[2], at, sp, flags, own[13]; double d[8]; };      // (d8 to d15: the callee's to keep, and the game's code sets some of them)
extern "C" { __attribute__((visibility("hidden"))) void mpf_test_run(Run*); __attribute__((visibility("hidden"))) void mpf_test_out(); __attribute__((visibility("hidden"))) extern Run* mpf_test_now; }
Run* mpf_test_now;
#if defined(__APPLE__)
#define ADDR(r, n) "adrp " r ", _" #n "@PAGE\n ldr " r ", [" r ", _" #n "@PAGEOFF]\n"
#else
#define ADDR(r, n) "adrp " r ", " #n "\n ldr " r ", [" r ", :lo12:" #n "]\n"
#endif
__asm__(".text\n.p2align 2\n.globl " ASM_NAME(mpf_test_run) "\n" ASM_NAME(mpf_test_run) ":\n"
    "add x9, x0, #272\n stp x19, x20, [x9]\n stp x21, x22, [x9, #16]\n stp x23, x24, [x9, #32]\n stp x25, x26, [x9, #48]\n stp x27, x28, [x9, #64]\n stp x29, x30, [x9, #80]\n mov x10, sp\n str x10, [x9, #96]\n stp d8, d9, [x9, #104]\n stp d10, d11, [x9, #120]\n stp d12, d13, [x9, #136]\n stp d14, d15, [x9, #152]\n"
    "mov x17, x0\n ldr q5, [x17, #232]\n ldr x16, [x17, #256]\n mov sp, x16\n ldr x16, [x17, #264]\n msr nzcv, x16\n ldr x16, [x17, #248]\n"
    "ldp x0, x1, [x17]\n ldp x2, x3, [x17, #16]\n ldp x4, x5, [x17, #32]\n ldp x6, x7, [x17, #48]\n ldp x8, x9, [x17, #64]\n ldp x10, x11, [x17, #80]\n ldp x12, x13, [x17, #96]\n ldp x14, x15, [x17, #112]\n"
    "ldp x19, x20, [x17, #152]\n ldp x21, x22, [x17, #168]\n ldp x23, x24, [x17, #184]\n ldp x25, x26, [x17, #200]\n ldp x27, x28, [x17, #216]\n br x16\n"
    ".globl " ASM_NAME(mpf_test_out) "\n" ASM_NAME(mpf_test_out) ":\n" ADDR("x17", mpf_test_now)
    "stp x0, x1, [x17]\n stp x2, x3, [x17, #16]\n stp x4, x5, [x17, #32]\n stp x6, x7, [x17, #48]\n stp x8, x9, [x17, #64]\n stp x10, x11, [x17, #80]\n stp x12, x13, [x17, #96]\n stp x14, x15, [x17, #112]\n"
    "stp x19, x20, [x17, #152]\n stp x21, x22, [x17, #168]\n stp x23, x24, [x17, #184]\n stp x25, x26, [x17, #200]\n stp x27, x28, [x17, #216]\n str q5, [x17, #232]\n str x16, [x17, #248]\n"
    "mov x16, sp\n str x16, [x17, #256]\n mrs x16, nzcv\n str x16, [x17, #264]\n"
    "add x9, x17, #272\n ldp x19, x20, [x9]\n ldp x21, x22, [x9, #16]\n ldp x23, x24, [x9, #32]\n ldp x25, x26, [x9, #48]\n ldp x27, x28, [x9, #64]\n ldp x29, x30, [x9, #80]\n ldr x10, [x9, #96]\n mov sp, x10\n ldp d8, d9, [x9, #104]\n ldp d10, d11, [x9, #120]\n ldp d12, d13, [x9, #136]\n ldp d14, d15, [x9, #152]\n ret\n");

static uint8_t* g_mem;
// a way out: which one is told in x16
static void Out(uint32_t at)
{
    uint32_t w[6] = { 0xd2800010 | (at & 0xffff) << 5, 0xf2a00010 | (at >> 16) << 5, 0x58000051, 0xd61f0220 };
    uint64_t to = (uint64_t)(uintptr_t)&mpf_test_out;
    memcpy(w + 4, &to, 8);
    memcpy(g_mem + at, w, 24);
}
static void Lock(bool on) { mprotect(g_mem, 0x4d70000, PROT_READ | (on ? PROT_EXEC : PROT_WRITE)); }
alignas(16) static uint8_t g_stack[65536 + 4096];
static uint8_t* const SP = g_stack + 65536;
static void Go(Run* r, uint32_t at)
{
    for (int i = 0; i < 29; i++) r->x[i] = 0x1111000000000000ull + (uint64_t)i;
    r->v[0] = 77; r->v[1] = 88; r->at = (uint64_t)(uintptr_t)(g_mem + at); r->sp = (uint64_t)(uintptr_t)SP; r->flags = 0x60000000;
    for (int i = 0; i < 128; i++) SP[-1 - i] = (uint8_t)i;       // the function's own bytes under sp
}
static bool Same(const Run& a, const Run& b, int but)
{
    bool ok = a.at == b.at && a.sp == b.sp && a.flags == b.flags && !memcmp(a.v, b.v, 16);
    for (int i = 0; i < 29; i++) if (i != but && (i < 16 || i > 18) && a.x[i] != b.x[i]) { printf("  x%d %llx %llx\n", i, (unsigned long long)a.x[i], (unsigned long long)b.x[i]); ok = false; }
    for (int i = 0; i < 128; i++) if (SP[-1 - i] != (uint8_t)i) ok = false;
    return ok;
}
// ways out too near to the next one: a branch to one further on
static const uint32_t MOVED[][2] = { { 0xd44e00, 0xd44d04 }, { 0xd44e20, 0xd44d20 }, { 0xd1c200, 0xd1c0f4 }, { 0xd1c220, 0xd1c0ec }, { 0xd44e40, 0xd44cf8 } };
static void Exec(Run* r)
{
    mpf_test_now = r; mpf_test_run(r);
    for (auto& k : MOVED) if (r->at == k[0]) r->at = k[1];
}

struct Engine { uint8_t b[0x200]; };
static void Ids(GameImage& g, bool fixed)
{
    (void)g;
    // the queue across two blocks, the freed ids in a list; then the whole in order, the engine appending the list's part
    static int32_t block[3][1024];
    for (int have : { 0, 1, 5, 1500 }) for (int more : { 0, 1, 4, 700 }) {
        int32_t* blocks[3] = { block[0], block[1], block[2] };
        std::vector<int32_t> freed((size_t)more), was;
        size_t first = 900;
        for (int i = 0; i < have; i++) { size_t k = first + (size_t)i; was.push_back(block[k >> 10][k & 1023] = (i * 7919 + 13) % 100003); }
        for (int i = 0; i < more; i++) was.push_back(freed[(size_t)i] = 100003 - (i * 104729 + 5) % 99991);
        uint64_t list[2] = { (uint64_t)(uintptr_t)freed.data(), (uint64_t)(uintptr_t)(freed.data() + more) };
        Engine e; memset(&e, 0, sizeof(e));
        At<uint64_t>((uint64_t)(uintptr_t)&e, 0x1b0) = (uint64_t)(uintptr_t)list; At<uint64_t>((uint64_t)(uintptr_t)&e, 0xe0) = (uint64_t)(uintptr_t)blocks;
        At<uint64_t>((uint64_t)(uintptr_t)&e, 0xf8) = first; At<uint64_t>((uint64_t)(uintptr_t)&e, 0x100) = (uint64_t)have;
        Run r; Go(&r, 0x42c7258); r.x[19] = (uint64_t)(uintptr_t)&e; r.x[9] = first; Exec(&r);
        Run o = r; Go(&o, 0x42c7258); o.x[19] = (uint64_t)(uintptr_t)&e; o.x[9] = first;
        o.x[20] = list[0]; o.x[21] = list[1]; o.x[1] = list[1] - list[0]; o.x[14] = first >> 10; o.at = 0x42c7268;
        if (!Same(r, o, fixed ? 2 : -1)) Check(false, "free ids: the registers as the game's own code leaves them");
        std::vector<int32_t> now;
        for (int i = 0; i < have; i++) { size_t k = first + (size_t)i; now.push_back(block[k >> 10][k & 1023]); }
        now.insert(now.end(), freed.begin(), freed.end());
        if (fixed) std::sort(was.begin(), was.end());
        if (now != was) Check(false, "free ids: the queue and what is appended to it, in order");
    }
}
static void Lists(bool fixed)
{
    struct { uint32_t at, list, field, next, nobody, empty; } T[] = { { 0xd44ce8, 0x48, 0x30, 0xd44cf8, 0xd44d04, 0xd44d6c }, { 0xd44d10, 0x30, 0x28, 0xd44d20, 0xd44d28, 0xd44d90 }, { 0xd1c0dc, 0x70, 0x68, 0xd1c0ec, 0xd1c0f4, 0xd1c158 } };
    for (auto& t : T) for (int kind = 0; kind < 3; kind++) {
        int32_t ids[6] = { 50, 3, 900, 7, 7, 1 }, order[6] = { 1, 3, 7, 7, 50, 900 }, as[6];
        memcpy(as, ids, 24);
        uint64_t slot[2] = { 0, kind == 2 ? 0x5555u : 0u }, self[20] = { 0 };
        self[t.field / 8] = kind ? (uint64_t)(uintptr_t)slot : 0;
        At<uint64_t>((uint64_t)(uintptr_t)SP, t.list) = (uint64_t)(uintptr_t)ids; At<uint64_t>((uint64_t)(uintptr_t)SP, t.list + 8) = (uint64_t)(uintptr_t)(ids + 6);
        Run r; Go(&r, t.at); r.x[28] = (uint64_t)(uintptr_t)self; Exec(&r);
        Run o; Go(&o, t.at); o.x[28] = (uint64_t)(uintptr_t)self; if (kind) o.x[0] = slot[1];
        o.at = kind == 0 ? t.nobody : kind == 1 ? t.empty : t.next;
        if (!Same(r, o, 8)) Check(false, "a list told: the registers as the game's own code leaves them");
        if (memcmp(ids, fixed ? order : as, 24)) Check(false, "a list told: in the ids' order");
    }
}
// AddEntity's question for the queue's size: what each caller gets, with and without ids waiting
static void Fresh(bool fixed)
{
    Engine e;
    auto set = [&](uint64_t waiting) {
        memset(&e, 0, sizeof(e));
        uint64_t p = (uint64_t)(uintptr_t)&e;
        At<uint64_t>(p, 0x90) = 0x1000; At<uint64_t>(p, 0x98) = 0x1000 + 24 * 58505; At<uint64_t>(p, 0xe0) = 0xe0e0; At<uint64_t>(p, 0xf8) = 0xf8f8; At<uint64_t>(p, 0x100) = waiting;
    };
    for (uint64_t waiting : { 0, 192 }) {                      // through the code itself: an entity of the engine's own
        set(waiting);
        Run r; Go(&r, 0x42c80e0); r.x[19] = (uint64_t)(uintptr_t)&e; Exec(&r);
        Run o; Go(&o, 0x42c80e0); o.x[19] = (uint64_t)(uintptr_t)&e; o.x[9] = waiting;
        if (waiting) { o.x[8] = 0xe0e0; o.x[10] = 0xf8f8; }
        o.at = waiting ? 0x42c80f0 : 0x42c81d0;
        if (!Same(r, o, fixed ? 11 : -1)) Check(false, "a new id: the registers as the game's own code leaves them");
    }
    if (!fixed) return;
    struct { uint32_t from; int32_t record; bool fresh; } T[] = { { 0x3b1aedc, 0, true }, { 0xbb5ca4, 0, true }, { 0xbbaf9c, 0, true }, { 0xbb721c, 0, false }, { 0x42d0614, 58505, true }, { 0x42d0614, 32703, false } };
    for (auto& t : T) for (uint64_t waiting : { 0, 192 }) {
        set(waiting);
        int32_t record[2] = { 0, t.record };
        Regs r; memset(&r, 0, sizeof(r));
        r.x[19] = (uint64_t)(uintptr_t)&e; r.x[27] = (uint64_t)(uintptr_t)record; r.x[30] = (uint64_t)(uintptr_t)(g_mem + t.from);
        mpfever_fresh_id_do(&r);
        uint32_t to = (uint32_t)(r.pc - (uint64_t)(uintptr_t)g_mem);
        if (to != (waiting && !t.fresh ? 0x42c80f0u : 0x42c81d0u) || At<uint64_t>((uint64_t)(uintptr_t)&e, 0x100) != waiting) { printf("  from %x waiting %d to %x\n", t.from, (int)waiting, to); Check(false, "a new id: fresh for a vehicle bought, a line, and their copies only"); }
    }
}
// The animals' update as it begins: each animal's entry taken out and made again, in the list's order; then as the game's own code
static std::vector<uint64_t> g_calls;
static void Out1(uint64_t s, uint64_t e, uint32_t id) { g_calls.push_back(s ^ e ^ id); }
static void In1(uint64_t s, uint64_t e, uint32_t id) { g_calls.push_back(~(s ^ e ^ id)); }
static void AnimalsBegin(bool fixed)
{
    for (int n : { 0, 1, 300 }) {
        std::vector<int32_t> list((size_t)n * 4 + 4);
        for (int i = 0; i < n; i++) list[(size_t)i * 4] = (i * 7919) % 1009;
        uint64_t of[1] = { (uint64_t)(uintptr_t)list.data() }, system[2] = { 0, (uint64_t)(uintptr_t)of };
        g_calls.clear();
        g_animalOut = Out1; g_animalIn = In1;
        Run r; Go(&r, 0xc9ed14); r.x[0] = (uint64_t)(uintptr_t)system; r.x[1] = 0x77770000; r.x[2] = (uint64_t)n; Exec(&r);
        Run o; Go(&o, 0xc9ed14); o.x[0] = o.x[20] = (uint64_t)(uintptr_t)system; o.x[1] = o.x[19] = 0x77770000; o.x[2] = o.x[25] = (uint64_t)n; o.at = 0xc9ed24;
        if (!Same(r, o, fixed ? 8 : -1)) Check(false, "the animals: the registers as the game's own code leaves them");
        bool ok = g_calls.size() == (fixed ? 2 * (size_t)n : 0);
        for (size_t i = 0; ok && i < g_calls.size(); i++) { uint64_t c = system[0] ^ o.x[0] ^ 0x77770000 ^ (uint64_t)list[i / 2 * 4]; ok = g_calls[i] == (i % 2 ? ~c : c); }
        if (!ok) Check(false, "the animals: each entry made again");
    }
}
// Shared maintenance: the script's table, which depots it opens, and the place where a depot's owner is known
static void Maintenance(bool fixed)
{
    auto says = [](const char* q, const char* a) { const char* r = MaintAnswer(q); if (a ? !r || strcmp(r, a) : r != nullptr) { printf("  %s: %s\n", q, r ? r : "nil"); Check(false, "shared maintenance: the script's questions"); } };
    auto depot = [&](int32_t id, int32_t owner, bool open) {      // owner 0: the depot has none
        uint64_t record[4] = { 1, 2, 3, 4 };
        Run r; Go(&r, 0xde9294); r.x[21] = (uint64_t)(uintptr_t)record; r.x[22] = owner ? (uint64_t)(uintptr_t)&owner : 0; r.x[27] = (uint64_t)id;
        memset(SP + 264, 0x55, 40);
        Run o = r; o.at = 0xde92a4; if (open) o.x[22] = 0;
        Exec(&r);
        if (!Same(r, o, fixed ? 8 : -1)) Check(false, "a depot's owner: the registers as the game's own code leaves them");
        uint64_t left[5]; memcpy(left, SP + 264, 40);
        if (record[0] || record[1] || record[2] || record[3] != 4 || left[0] != 0x5555555555555555 || left[1] || left[2] || left[3] || left[4] != 0x5555555555555555) Check(false, "a depot's owner: the lists begun empty");
    };
    g_maintNow = g_maintNext = -1;
    if (!fixed) { g_maintOn = 0; says("S", "off"); says("T 5", nullptr); depot(30, 7, false); return; }
    says("S", "on"); says("T 1533997343", "send");
    depot(30, 7, false);
    says("D 1533997343 1 1 2 7 0 9 1 2 30 1 40 0", "ok"); says("T 1533997343", nullptr); says("T 6", "send");
    depot(30, 7, false); MaintBatch(false);                       // (not before the next batch)
    depot(30, 7, true); depot(40, 9, false); depot(35, 7, false); depot(35, 9, true); depot(35, 11, true); depot(35, 0, false);
    for (const char* bad : { "D 6 1 1 1 7", "D 6 1 1 65", "D 6 1 1 0 2 40 1 30 1", "D 6 1 1 0 -1", "D" }) if (strcmp(bad, "D")) says(bad, "bad"); else says(bad, nullptr);
    says("T 1533997343", nullptr); depot(30, 7, true);
    says("D 4294967295 0 1 0 0", "ok"); MaintBatch(false); says("T 4294967295", nullptr); depot(30, 7, false);
    says("D 8 1 0 0 0", "ok"); MaintBatch(false); depot(30, 7, false);
    says("D 9 1 1 0 0", "ok"); MaintBatch(true); says("T 10", nullptr); says("D 10 1 1 0 0", "wait"); depot(30, 7, false);      // a game's load
    MaintBatch(false); depot(30, 7, false); says("T 9", "send"); says("D 10 1 1 0 0", "ok"); MaintBatch(false); depot(30, 7, true);
}
// The batches of steps: the stop points in the mod's files, the ends at multiples of the speed, even runs of still batches, a load
static char g_dir[] = "/tmp/mpfbatchXXXXXX";
static void Put(const char* name, const char* text)
{
    char p[200]; snprintf(p, sizeof(p), "%s/%s", g_dir, name);
    FILE* f = fopen(p, "wb"); if (f) { fputs(text, f); fclose(f); }
}
static void Told(const char* want)
{
    char p[200], t[100] = ""; snprintf(p, sizeof(p), "%s/native_stop_state.txt", g_dir);
    FILE* f = fopen(p, "rb"); if (f) { size_t n = fread(t, 1, 99, f); t[n] = 0; fclose(f); }
    if (strcmp(t, want)) { printf("  told %s, not %s", t, want); Check(false, "batches: what the mod is told"); }
}
static void BatchesAlone()
{
    Batches b; BatchInit(&b, nullptr);
    auto is = [&](uint32_t S, uint32_t sp, uint32_t asked, bool load, double now, uint32_t want, int line) { uint32_t n = BatchSteps(&b, S, sp, asked, load, now); if (n != want) { printf("  line %d: step %u makes %u, not %u\n", line, S, n, want); Check(false, "batches: the steps"); } };
#define IS(...) is(__VA_ARGS__, __LINE__)
    IS(100, 4, 0, true, 0, 0);  IS(100, 4, 0, false, 1, 4);              // a load makes none; no session: the game's own
    IS(101, 0, 3, false, 1, 3);
    Put("native_stop.txt", "110 7\n"); IS(104, 4, 0, false, 2, 4);      // a stop point, but no sign of life
    Put("bridge_alive.txt", "1"); IS(101, 4, 0, false, 3, 3);  Told("7 101 3 110\n");
    IS(104, 4, 0, false, 3.2, 4); IS(108, 4, 0, false, 3.4, 2); Told("7 108 2 110\n"); IS(110, 4, 0, false, 3.6, 0); Told("7 110 0 110\n");
    Put("native_stop.txt", "120 8"); IS(110, 4, 0, false, 3.8, 0);       // being written: the last one stays (2 still batches)
    Put("native_stop.txt", "120 8\n"); IS(110, 4, 0, false, 4, 2); IS(112, 1, 0, false, 4.2, 1); IS(113, 0, 0, false, 4.4, 0);
    IS(113, 1, 0, false, 4.6, 0); IS(113, 1, 0, false, 4.8, 1);          // one still batch: one more
    IS(114, 4, 9, false, 5, 6);                                          // exact steps: up to the stop point, no more
    Put("native_stop.txt", "-1 9\n"); IS(120, 2, 0, false, 5.2, 2); Told("9 120 2 -1\n");
    Put("native_stop.txt", "122 10\n"); IS(122, 2, 0, false, 12.9, 0); IS(122, 2, 0, false, 13.1, 2);   // 10 s without a sign of life
    Put("bridge_alive.txt", "2"); IS(124, 2, 0, false, 14, 0); IS(50, 2, 0, false, 14.2, 2); IS(300, 2, 0, true, 15, 0); IS(300, 2, 0, false, 15.2, 0);
#undef IS
    close(b.state);
    for (const char* n : { "native_stop.txt", "native_stop_state.txt", "bridge_alive.txt" }) { char p[200]; snprintf(p, sizeof(p), "%s/%s", g_dir, n); unlink(p); }
}
// the two places in the game's code, with a small engine behind them
static void Steps(bool fixed)
{
    uint64_t record[9 * 3] = { 0 }, list[40] = { 0 }, lists[3] = { 0 }, engine[40] = { 0 }, time[4] = { 0 }, state[8] = { 0 }, game[2]; uint32_t entity = 77, speed[2] = { 9, 0 };
    auto at = [](void* p) { return (uint64_t)(uintptr_t)p; };
    At<uint32_t>(at(record), 72 + 64) = 500; list[15] = at(record); lists[2] = at(list); engine[15] = at(lists);
    time[1] = at(engine); time[2] = at(&entity); state[5] = at(time); game[1] = at(state);
    if (fixed) {                                                    // the thread's first batch: the one a game's load makes
        BatchInit(&g_batches, nullptr); g_maintNext = 1; g_maintNow = 0; speed[1] = 4;
        Run r; Go(&r, 0x11a6b8); r.x[8] = at(speed); r.x[19] = at(game); r.x[24] = 0; Exec(&r);
        Check((uint32_t)r.x[22] == 0 && r.at == 0x11a870 && g_maintNow == -1 && g_maintNext == -1 && g_maintBlock, "the batch at a load: no step, no table");
    }
    for (uint32_t place : { 0x11a6b8u, 0x11a860u }) for (uint32_t sp : { 0u, 1u, 4u }) for (uint32_t asked : { 0u, 2u }) {
        speed[1] = sp; uint32_t n = sp > asked ? sp : asked;
        if (fixed) { BatchInit(&g_batches, nullptr); g_maintNext = 1; g_maintNow = 0; }
        Run r; Go(&r, place); r.x[8] = at(speed); r.x[19] = at(game); r.x[24] = asked; Run o = r; Exec(&r);
        o.x[22] = n; o.x[8] = sp; o.at = n ? 0x11a6c8 : 0x11a870; r.flags = o.flags;
        if (!Same(r, o, fixed ? 9 : -1)) Check(false, "a batch: the registers as the game's own code leaves them");
        if (fixed && (g_batches.last != 500 || g_maintNow != 1 || g_maintNext != -1)) Check(false, "a batch: the step read, the new table in use");
    }
}
int main()
{
    if (!mkdtemp(g_dir)) return 2;
    setenv("MPFEVER_DIR", g_dir, 1);
    BatchesAlone();
    const size_t size = 0x4d70000;
    uint8_t* m = (uint8_t*)mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (m == (uint8_t*)MAP_FAILED) return 2;
    g_mem = m;
    GameImage g;
    memset(&g, 0, sizeof(g));
    g.base = m; g.size = size; g.text = m; g.textSize = size;
    auto word = [&](uint32_t at) { uint32_t w; memcpy(&w, m + at, 4); return w; };
    auto lay = [&] { for (const Fix& f : FIXES) for (size_t i = 0; i < f.count; i++) memcpy(m + f.words[i].at, &f.words[i].is, 4); };
    auto all = [&](bool changed) { for (const Fix& f : FIXES) for (size_t i = 0; i < f.count; i++) if (word(f.words[i].at) != (changed && f.words[i].becomes ? f.words[i].becomes : f.words[i].is)) return false; return true; };
    auto made = [&] {
        for (const Fix& f : FIXES) {
            for (size_t i = 0; i < f.count; i++) if (f.words[i].becomes && word(f.words[i].at) != f.words[i].becomes) return false;
            for (size_t i = 0; i < f.njumps; i++) { uint64_t to; memcpy(&to, m + f.jumps[i].at + 8, 8); if (word(f.jumps[i].at) != (0x58000040 | f.jumps[i].reg) || to != (uint64_t)(uintptr_t)f.jumps[i].to) return false; }
        }
        return true;
    };
    auto run = [&] { g_said[0] = 0; g_patches = 0; FixEngine(g, Say); };
    lay(); strcpy(g.id, "00000000000000000000000000000000"); run();
    Check(all(false) && strstr(g_said, "not known"), "another build: nothing changed");
    strcpy(g.id, MAC_40464); run();
    Check(made() && !strstr(g_said, "NOT"), "the known build: every fix made");
    run();
    Check(made() && strstr(g_said, "NOT fixed: the code there is another"), "a second time: left as it is");
    for (const Fix& f : FIXES) for (size_t i = 0; i < f.count; i++) {
        lay(); uint32_t other = f.words[i].is ^ 1; memcpy(m + f.words[i].at, &other, 4); run();
        for (size_t k = 0; k < f.count; k++) if (k != i && word(f.words[k].at) != f.words[k].is) { Check(false, f.name); }
        if (word(f.words[i].at) != other) Check(false, "the other word");
    }
    Check(true, "one other word: that fix is left out whole");
    lay(); run(); int patches = g_patches;
    for (int k = 0; k < 24; k++) {
        lay(); g_refuse = k; run(); g_refuse = -1;
        int off = 0;
        for (const char* p = g_said; (p = strstr(p, "the system refused")); p++) off++;
        for (const Fix& f : FIXES) for (size_t i = 0; i < f.count; i++) if (f.words[i].becomes && word(f.words[i].at) != f.words[i].becomes && word(f.words[i].at) != f.words[i].is) Check(false, "a word half changed");
        if (off > 1 || (k < patches && off != 1)) Check(false, "refused by the system: said once");
    }
    Check(true, "refused by the system: said, and that fix undone");
    // the four instructions of each place taken over, the game's own and ours, on the same input
    for (int fixed = 0; fixed < 2; fixed++) {
        lay();
        if (fixed) run();
        for (uint32_t at : { 0x42c80f0u, 0x42c81d0u, 0x42c7268u, 0xd44d28u, 0xd44d6cu, 0xd44d90u, 0xd1c158u, 0xc9ed24u, 0xde92a4u, 0x11a6c8u, 0x11a870u }) Out(at);
        for (auto& k : MOVED) { uint32_t b = 0x14000000 | (k[0] - k[1]) / 4; memcpy(m + k[1], &b, 4); Out(k[0]); }
        Lock(true); __builtin___clear_cache((char*)m + 0xd1c000, (char*)m + 0xd45000); __builtin___clear_cache((char*)m + 0x42c7000, (char*)m + 0x42c9000);
        __builtin___clear_cache((char*)m + 0xc9e000, (char*)m + 0xca0000); __builtin___clear_cache((char*)m + 0xde9000, (char*)m + 0xdea000);
        if (fixed) {                                                // the two functions asked for the step, and the thread's first batch
            Lock(false); const uint32_t two[2] = { 0x52800040, 0xd65f03c0 }, one[2] = { 0x52800020, 0xd65f03c0 }; memcpy(m + 0x66260, two, 8); memcpy(m + 0x663a4, one, 8);
            Lock(true); __builtin___clear_cache((char*)m + 0x66000, (char*)m + 0x67000);
        }
        __builtin___clear_cache((char*)m + 0x11a000, (char*)m + 0x11b000);
        Ids(g, fixed); Steps(fixed); Lists(fixed); Fresh(fixed); AnimalsBegin(fixed); Maintenance(fixed);
        Lock(false);
        Check(true, fixed ? "our code at the places taken over: lists in order, registers and stack as the game's" : "the game's own instructions there, as the test takes them");
    }
    lay(); g.textSize = 0x1000; run();
    Check(all(false) && strstr(g_said, "outside the code"), "a program too small: nothing read or changed");
    rmdir(g_dir);
    printf(g_bad ? "FAILED\n" : "all passed\n");
    return g_bad != 0;
}
#else
int main() { printf("ok   ARM64 only\n"); return 0; }
#endif
