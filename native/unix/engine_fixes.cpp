// What the Windows module changes in the engine's computing (mpfever_native.cpp, "order fixes"), in the native Mac game: without the
// same changes a Mac and a Windows game differ. Unlike lua_hook.cpp these places are addresses, so they hold for the builds named
// here only, by the program's UUID, and every word that is changed or that tells the place is compared first. A fix is made
// whole or not at all. docs/NATIVE_INTEGRATION.md says how the places were found.
#include "lua_hook.h"
#include "engine_code.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#if defined(__aarch64__) || defined(__arm64__)
#include <algorithm>
#include "batches.h"

struct Word { uint32_t at, is, becomes; };                     // from the program's start; becomes 0: compared only
struct Jump { uint32_t at; uint32_t reg; void (*to)(); };      // four words at `at` become: ldr x<reg>,#8 ; br x<reg> ; address
struct Fix { const char* build; const char* name; const char* off; const Word* words; size_t count; const Jump* jumps; size_t njumps; };
static const uint8_t* g_game;

// The free ids. A new entity gets the id at the head of the engine's queue (engine+0xd8, a std::deque<int>: blocks of 1024, their
// list at +0xe0..+0xe8, the first at +0xf8, how many at +0x100), and EndModification (1042c7048) appends the ids it freed, the
// first list of what [engine+0x1b0] points to. As on Windows the queue is kept in the ids' order: before the engine appends, the
// queue gets the smaller ones of both, in order, and the list the greater ones.
static void SortFreeIds(uint64_t e)
{
    uint64_t list = At<uint64_t>(e, 0x1b0);
    int32_t *b = At<int32_t*>(list), *n = At<int32_t*>(list, 8), **blocks = At<int32_t**>(e, 0xe0);
    size_t first = At<size_t>(e, 0xf8), have = At<size_t>(e, 0x100), more = (size_t)(n - b);
    auto id = [&](size_t i) -> int32_t& { size_t k = first + i; return i < have ? blocks[k >> 10][k & 1023] : b[i - have]; };
    size_t all = have + more, i = 1;
    while (i < all && id(i - 1) <= id(i)) i++;
    if (i >= all) return;
    int32_t* t = (int32_t*)malloc(all * 4);
    if (!t) return;
    for (i = 0; i < all; i++) t[i] = id(i);
    std::sort(t, t + all);
    for (i = 0; i < all; i++) id(i) = t[i];
    free(t);
}
TAKEN(mpfever_free_ids, mpfever_free_ids_do, "x2");
void mpfever_free_ids_do(Regs* r)
{
    SortFreeIds(r->x[19]);
    uint64_t list = At<uint64_t>(r->x[19], 0x1b0);             // ldr x14,[x19,#432] ; ldp x20,x21,[x14] ; sub x1,x21,x20 ; lsr x14,x9,#10
    r->x[20] = At<uint64_t>(list); r->x[21] = At<uint64_t>(list, 8);
    r->x[1] = r->x[21] - r->x[20]; r->x[14] = r->x[9] >> 10;
    r->pc = (uint64_t)(uintptr_t)(g_game + 0x42c7268);
}

// Fresh ids (Windows: InstallFreshIds464, fresh_ids.h). Which ids wait in the queue can differ between two games for some steps: a
// vehicle bought, a line or an entity of its own that a command makes gets a new id, the count of all there ever were, whatever waits.
// (Seen on 2027-01-01: 21 buses bought were 58505 and on in the Windows game, 32703, 32754, ... in the Mac's.) AddEntity (1042c80a8)
// reads the queue's size once, at 42c80e0, nothing called before: who called it is still in x30. The other copy of the world makes the
// entity again from a record (x27, the id at +4): there the queue is passed over when that id is the copy's count.
static const uint32_t FRESH[] = { 0x3b1aedc, 0xbb5ca4, 0xbbaf9c }, FRESH_COPY = 0x42d0614;    // BuyVehicle, CustomEntityCreate, LineCreate
static void (*g_later)(const char*);
static int g_freshSaid;
static bool FreshId(const Regs* r, uint64_t e)
{
    int64_t bytes = At<int64_t>(e, 0x98) - At<int64_t>(e, 0x90), count = bytes / 24;
    uint64_t from = r->x[30] - (uint64_t)(uintptr_t)g_game;
    if (bytes <= 0 || bytes % 24 || !At<uint64_t>(e, 0x100)) return false;
    if (from == FRESH_COPY) return At<int32_t>(r->x[27], 4) == count;
    if (from != FRESH[0] && from != FRESH[1] && from != FRESH[2]) return false;
    if (g_later && __atomic_fetch_add(&g_freshSaid, 1, __ATOMIC_RELAXED) < 30) {
        char m[120];
        snprintf(m, sizeof(m), "fresh id: %s gets %lld (%llu waiting in the queue)", from == FRESH[0] ? "a vehicle bought" : from == FRESH[1] ? "a command's own entity" : "a line",
            (long long)count, (unsigned long long)At<uint64_t>(e, 0x100));
        g_later(m);
    }
    return true;
}
TAKEN(mpfever_fresh_id, mpfever_fresh_id_do, "x11");
void mpfever_fresh_id_do(Regs* r)
{
    uint64_t e = r->x[19];                                     // ldr x9,[x19,#256] ; cbz x9,<the count> ; ldr x8,[x19,#224] ; ldr x10,[x19,#248]
    bool fresh = FreshId(r, e);
    r->x[9] = fresh ? 0 : At<uint64_t>(e, 0x100);
    if (r->x[9]) { r->x[8] = At<uint64_t>(e, 0xe0); r->x[10] = At<uint64_t>(e, 0xf8); }
    r->pc = (uint64_t)(uintptr_t)(g_game + (r->x[9] ? 0x42c80f0 : 0x42c81d0));
}

// The persons and cargo that leave a building (two lists) and the persons that arrive: each list is told to the other systems, which
// draw for one after the other. In the ids' order, as on Windows. The four instructions: ldr x8,[x28,#field] ; cbz x8,<nobody
// listens> ; ldr x0,[x8,#8] ; cbz x0,<an empty function>
static void SortList(uint64_t list) { std::sort(At<int32_t*>(list), At<int32_t*>(list, 8)); }
static void Listeners(Regs* r, uint32_t list, uint32_t field, uint32_t next, uint32_t nobody, uint32_t empty)
{
    SortList((uint64_t)(uintptr_t)StackOf(r) + list);
    uint64_t f = At<uint64_t>(r->x[28], field);
    if (f) r->x[0] = At<uint64_t>(f, 8);
    r->pc = (uint64_t)(uintptr_t)(g_game + (!f ? nobody : r->x[0] ? next : empty));
}
TAKEN(mpfever_leave_b, mpfever_leave_b_do, "x8");
void mpfever_leave_b_do(Regs* r) { Listeners(r, 0x48, 0x30, 0xd44cf8, 0xd44d04, 0xd44d6c); }
TAKEN(mpfever_leave_a, mpfever_leave_a_do, "x8");
void mpfever_leave_a_do(Regs* r) { Listeners(r, 0x30, 0x28, 0xd44d20, 0xd44d28, 0xd44d90); }
TAKEN(mpfever_arrive, mpfever_arrive_do, "x8");
void mpfever_arrive_do(Regs* r) { Listeners(r, 0x70, 0x68, 0xd1c0ec, 0xd1c0f4, 0xd1c158); }

// The town street field: StreetField::At (104288eac) keeps its answer for a cell of 50 m in a std::map, and which point asked first
// since the world was loaded decides it. "tbnz w9,#7,<not found>" at the end of the lookup becomes "b": every call computes the
// answer at the point asked, as with TownField464. (The engine's own insert finds the cell there already and keeps the map as it is.)
static const Word TOWN_FIELD[] = {
    { 0x4288ee0, 0x52a84908, 0 },                              // mov w8,#50.0f
    { 0x4288ef8, 0x1e300035, 0 },                              // fcvtms w21,s1
    { 0x4288f0c, 0xf8420ef8, 0 },                              // ldr x24,[x23,#32]!    the map's root
    { 0x4288f10, 0xb40004b8, 0 },                              // cbz x24,<not found>
    { 0x4288f38, 0xb9401d4b, 0 },                              // ldr w11,[x10,#28]     the node's cell
    { 0x4288f48, 0xb940214b, 0 },                              // ldr w11,[x10,#32]
    { 0x4288f60, 0x54000220, 0 },                              // b.eq <not found>
    { 0x4288f8c, 0x373800c9, 0x14000006 },                     // tbnz w9,#7,<not found> -> b <not found>
    { 0x4288f90, 0x3cc24100, 0 },                              // ldur q0,[x8,#36]      the answer kept
};
// The seeds drawn from GameTime.tickCount (+0x3c: the frames drawn, another number on every PC): the same component's updateCount
// (+0x40: the simulation's steps). The word before each is the component's place (umaddl x8,w10,w9,x8; the accounts' a cbnz).
static const Word SEEDS[] = {
    { 0xaa522c, 0x9ba92148, 0 }, { 0xaa5230, 0xb9403d08, 0xb9404108 },        // init_streets_util: towns connected
    { 0xab5cc0, 0x9ba92148, 0 }, { 0xab5cc4, 0xb9403d15, 0xb9404115 },        // a town made
    { 0xb26bf4, 0x9ba92148, 0 }, { 0xb26bf8, 0xb9403d08, 0xb9404108 },        // the towns' streets
    { 0xc8a964, 0xb5007c29, 0 }, { 0xc8a968, 0xb9403d08, 0xb9404108 },        // AccountSystem
    { 0xcd4c84, 0x9ba92148, 0 }, { 0xcd4c88, 0xb9403d08, 0xb9404108 },        // LandVehicleMoveSystem's shuffle
    { 0xc2ed48, 0x9ba92148, 0 }, { 0xc2ed4c, 0xf94113fb, 0 }, { 0xc2ed50, 0xb9403d08, 0xb9404108 },    // make_proposal: the streets of a construction
    { 0x3b10ccc, 0x9ba92148, 0 }, { 0x3b10cd0, 0xb9403d08, 0xb9404108 },      // the vehicles' horns
};
// AnimalMoveSystem: "cmp w25,#129 ; b.cc <all in one piece>": always in one piece (the pieces' number is the PC's)
static const Word ANIMALS[] = {
    { 0xc9ee8c, 0x5400668d, 0 }, { 0xc9ee90, 0x7102073f, 0 }, { 0xc9ee94, 0x540000e3, 0x14000007 }, { 0xc9eeb0, 0x910343e0, 0 }, { 0xc9eebc, 0xaa1903e3, 0 },
};
// The animals' figures (Windows: InstallAnimCache464). AnimalMoveSystem keeps an entry per animal, its box and its model's group, made from
// its components when it is told they changed: in the copy of the world from the copy's old ones. So it is made again: EntityToBeRemoved
// (c9e7b0), then EntityAdded (c9d52c: the system, the engine, the entity) for each, as the update (c9ecec) begins. Windows does it once a
// batch of steps, here it is every step: the same where a batch is one step (speed 1), and an entry that was right stays as it is.
typedef void (*EntityFn)(uint64_t system, uint64_t engine, uint32_t entity);
static EntityFn g_animalOut, g_animalIn;
static void Animals(uint64_t system, uint64_t engine, int32_t n)
{
    if (n <= 0 || n > 262144) return;
    const uint8_t* list = At<const uint8_t*>(At<uint64_t>(system, 8));                          // 16 bytes each, the entity first
    uint32_t* ids = (uint32_t*)malloc((size_t)n * 4);
    if (!ids) return;
    for (int32_t i = 0; i < n; i++) memcpy(ids + i, list + (size_t)i * 16, 4);
    for (int32_t i = 0; i < n; i++) { g_animalOut(system, engine, ids[i]); g_animalIn(system, engine, ids[i]); }
    free(ids);
}
TAKEN(mpfever_animals, mpfever_animals_do, "x8");
void mpfever_animals_do(Regs* r)
{
    memset(r->q[8] + 4, 0, 12); memcpy(r->q[8], r->q[0], 4);    // fmov s8,s0 ; mov x25,x2 ; mov x19,x1 ; mov x20,x0
    r->x[25] = r->x[2]; r->x[19] = r->x[1]; r->x[20] = r->x[0];
    Animals(r->x[0], r->x[1], (int32_t)r->x[2]);
    r->pc = (uint64_t)(uintptr_t)(g_game + 0xc9ed24);
}
static const Word ANIMAL_FIGURES[] = {
    { 0xc9ecec, 0x6db82beb, 0 }, { 0xc9ed14, 0x1e204008, 0 }, { 0xc9ed18, 0xaa0203f9, 0 }, { 0xc9ed1c, 0xaa0103f3, 0 }, { 0xc9ed20, 0xaa0003f4, 0 }, { 0xc9ed24, 0xf9401408, 0 },
    { 0xc9d52c, 0xd10543ff, 0 }, { 0xc9d550, 0xaa0203f5, 0 }, { 0xc9d554, 0xaa0103f6, 0 }, { 0xc9d558, 0xaa0003fa, 0 }, { 0xc9d55c, 0x91016000, 0 },
    { 0xc9e7b0, 0xd10103ff, 0 }, { 0xc9e7c4, 0xaa0203f4, 0 }, { 0xc9e7c8, 0xaa0103f5, 0 }, { 0xc9e7cc, 0x91016000, 0 },
};
static const Jump ANIMAL_FIGURES_AT[] = { { 0xc9ed14, 8, mpfever_animals } };
static const Word FREE_IDS[] = {
    { 0x42c7228, 0xa94fa269, 0 }, { 0x42c7238, 0xa94e2e6a, 0 }, { 0x42c7258, 0xf940da6e, 0 }, { 0x42c725c, 0xa94055d4, 0 }, { 0x42c7260, 0xcb1402a1, 0 }, { 0x42c7264, 0xd34afd2e, 0 }, { 0x42c7268, 0xd37df1c0, 0 }, { 0x42c7274, 0xf8606942, 0 },
};
static const Jump FREE_IDS_AT[] = { { 0x42c7258, 14, mpfever_free_ids } };
static const Word FRESH_IDS[] = {
    { 0x42c80a8, 0xa9bb67fa, 0 }, { 0x42c80bc, 0x910103fd, 0 }, { 0x42c80c0, 0xf940d808, 0 }, { 0x42c80c8, 0xaa0003f3, 0 }, { 0x42c80d4, 0x54000061, 0 }, { 0x42c80dc, 0x36002208, 0 }, { 0x42c80e0, 0xf9408269, 0 }, { 0x42c80e4, 0xb4000769, 0 }, { 0x42c80e8, 0xf9407268, 0 }, { 0x42c80ec, 0xf9407e6a, 0 }, { 0x42c80f0, 0xd347fd4b, 0 }, { 0x42c813c, 0xf9404a68, 0 }, { 0x42c8140, 0x52800309, 0 }, { 0x42c81d0, 0xaa1303e0, 0 }, { 0x42c81d4, 0xa9c92014, 0 }, { 0x42c81d8, 0xf9400809, 0 }, { 0x42c81e4, 0xb201f3eb, 0 }, { 0x3b1aed8, 0x941eb474, 0 }, { 0xbb5ca0, 0x94dc4902, 0 }, { 0xbbaf98, 0x94dc3444, 0 }, { 0x42d0610, 0x97ffdea6, 0 }, { 0x42d0614, 0xb9400768, 0 }, { 0x42d0618, 0x6b08001f, 0 },
};
static const Jump FRESH_IDS_AT[] = { { 0x42c80e0, 11, mpfever_fresh_id } };
static const Word LEAVE[] = {
    { 0xd44cdc, 0xa944a7e8, 0 }, { 0xd44ce0, 0xeb09011f, 0 }, { 0xd44ce4, 0x54000100, 0 }, { 0xd44ce8, 0xf9401b88, 0 }, { 0xd44cec, 0xb40000c8, 0 }, { 0xd44cf0, 0xf9400500, 0 }, { 0xd44cf4, 0xb40003c0, 0 }, { 0xd44cf8, 0x9100c3e8, 0 }, { 0xd44cfc, 0x91006101, 0 }, { 0xd44d00, 0x97ff6f35, 0 }, { 0xd44d04, 0xa94327e8, 0 }, { 0xd44d08, 0xeb09011f, 0 }, { 0xd44d0c, 0x540000e0, 0 }, { 0xd44d10, 0xf9401788, 0 }, { 0xd44d14, 0xb40000a8, 0 }, { 0xd44d18, 0xf9400500, 0 }, { 0xd44d1c, 0xb40003a0, 0 }, { 0xd44d20, 0x9100c3e1, 0 }, { 0xd44d24, 0x97ff6f2c, 0 },
};
static const Jump LEAVE_AT[] = { { 0xd44ce8, 8, mpfever_leave_b }, { 0xd44d10, 8, mpfever_leave_a } };
static const Word ARRIVE[] = {
    { 0xd1c0cc, 0xf9401ffc, 0 }, { 0xd1c0d0, 0xa94727e8, 0 }, { 0xd1c0d4, 0xeb09011f, 0 }, { 0xd1c0d8, 0x540000e0, 0 }, { 0xd1c0dc, 0xf9403788, 0 }, { 0xd1c0e0, 0xb40000a8, 0 }, { 0xd1c0e4, 0xf9400500, 0 }, { 0xd1c0e8, 0xb4000380, 0 }, { 0xd1c0ec, 0x9101c3e1, 0 }, { 0xd1c0f0, 0x94001239, 0 },
};
static const Jump ARRIVE_AT[] = { { 0xd1c0dc, 8, mpfever_arrive } };
// TransportVehicleSystem's maintenance update (100de8c04, Windows 114cb70), two rules of the Windows module.
// Wear (InstallVehicleWear464): a vehicle wears where its owner is the savegame's company, "cset w28,eq"; now every company's does.
static const Word WEAR[] = {
    { 0xdea1ec, 0xb40000c0, 0 }, { 0xdea1f0, 0xb9400008, 0 }, { 0xdea1f4, 0xf9400be9, 0 }, { 0xdea1f8, 0x6b09011f, 0 }, { 0xdea1fc, 0x1a9f17fc, 0x5280003c }, { 0xdea200, 0x14000002, 0 }, { 0xdea204, 0x5280001c, 0 },
};
// Shared maintenance (InstallSharedMaint464): a depot takes its own company's vehicles; one that its company opened takes everyone's, as
// a depot without an owner does (x22, its PlayerOwned component, is cleared before the list of its vehicles is made). Which ones are
// open the simulation's script says through os.getenv (mpfever_eco.lua, E.maintSync), at each step, after the engine's lists of that
// step. A new table counts from the next batch of steps on, and none from a game's load until its own script gives one (MaintBatch).
struct MaintTable { uint32_t tok; int32_t on, def, companies, depots, company[64][2], depot[8192][2]; };
static MaintTable g_maint[2];
static int g_maintNow = -1, g_maintNext = -1, g_maintOn, g_maintBlock, g_maintSaid;      // (-1: none, the engine's own rule)
static int g_batchesOn;                                          // the batches are counted (below); else a table counts at once
static bool Number(const char*& p, int32_t& v)
{
    char* end; long long n = strtoll(p, &end, 10);
    if (end == p || n < INT32_MIN || n > (long long)UINT32_MAX) return false;
    p = end; v = (int32_t)n; return true;
}
static bool ReadTable(const char* p, MaintTable& t)
{
    int32_t tok;
    if (!Number(p, tok) || !Number(p, t.on) || !Number(p, t.def) || !Number(p, t.companies) || t.companies < 0 || t.companies > 64) return false;
    t.tok = (uint32_t)tok;
    for (int i = 0; i < t.companies; i++) if (!Number(p, t.company[i][0]) || !Number(p, t.company[i][1])) return false;
    if (!Number(p, t.depots) || t.depots < 0 || t.depots > 8192) return false;
    for (int i = 0; i < t.depots; i++) if (!Number(p, t.depot[i][0]) || !Number(p, t.depot[i][1]) || (i && t.depot[i - 1][0] >= t.depot[i][0])) return false;
    return true;
}
static bool DepotOpen(const MaintTable& t, int32_t depot, int32_t owner)
{
    int lo = 0, hi = t.depots - 1;
    while (lo <= hi) { int m = (lo + hi) / 2; if (t.depot[m][0] == depot) return t.depot[m][1] != 0; if (t.depot[m][0] < depot) lo = m + 1; else hi = m - 1; }
    for (int i = 0; i < t.companies; i++) if (t.company[i][0] == owner) return t.company[i][1] != 0;
    return t.def != 0;
}
// What the script asks (the name after "\1MPFM"): S is this here, T <token> is this the table in use, D <table> a new one
const char* MaintAnswer(const char* s)
{
    int now = __atomic_load_n(&g_maintNow, __ATOMIC_ACQUIRE), next = now == 0;
    if (!strcmp(s, "S")) return g_maintOn ? "on" : "off";
    if (g_maintNext >= 0) now = g_maintNext;                     // (the one given last)
    if (!strncmp(s, "T ", 2)) return !g_maintOn || g_maintBlock || (now >= 0 && g_maint[now].tok == (uint32_t)strtoul(s + 2, nullptr, 10)) ? nullptr : "send";
    if (strncmp(s, "D ", 2) || !g_maintOn) return nullptr;
    if (g_maintBlock) return "wait";
    MaintTable& t = g_maint[next];
    g_maintNext = -1;
    if (!ReadTable(s + 2, t)) return "bad";
    if (g_batchesOn) g_maintNext = next; else __atomic_store_n(&g_maintNow, next, __ATOMIC_RELEASE);
    if (g_later && g_maintSaid++ < 20) {
        char m[200];
        snprintf(m, sizeof(m), "shared maintenance: table %u from the simulation's script: %s, %d company rule(s), %d depot(s) with their own setting, the others %s", t.tok, t.on ? "on" : "OFF", t.companies, t.depots, t.def ? "open" : "private");
        g_later(m);
    }
    return "ok";
}
static void MaintBatch(bool loading)
{
    if (loading) { g_maintNext = -1; __atomic_store_n(&g_maintNow, -1, __ATOMIC_RELEASE); }
    else if (g_maintNext >= 0) { __atomic_store_n(&g_maintNow, g_maintNext, __ATOMIC_RELEASE); g_maintNext = -1; }
    g_maintBlock = loading;
}
TAKEN(mpfever_maint, mpfever_maint_do, "x8");
void mpfever_maint_do(Regs* r)
{
    memset((void*)(uintptr_t)r->x[21], 0, 24); memset(StackOf(r) + 272, 0, 24);      // stp xzr,xzr,[x21] ; str xzr,[x21,#16] ; the same at [sp,#272]
    int now = __atomic_load_n(&g_maintNow, __ATOMIC_ACQUIRE);
    if (r->x[22] && now >= 0 && g_maint[now].on && DepotOpen(g_maint[now], (int32_t)r->x[27], At<int32_t>(r->x[22]))) r->x[22] = 0;
    r->pc = (uint64_t)(uintptr_t)(g_game + 0xde92a4);
}
static const Word MAINT[] = {
    { 0xde9264, 0x8b20c916, 0 }, { 0xde9268, 0x1400000b, 0 }, { 0xde926c, 0xd2800016, 0 }, { 0xde9270, 0x14000009, 0 }, { 0xde9290, 0x8b2a4916, 0 },
    { 0xde9294, 0xa9007ebf, 0 }, { 0xde9298, 0xf9000abf, 0 }, { 0xde929c, 0xa9117fff, 0 }, { 0xde92a0, 0xf90093ff, 0 }, { 0xde92a4, 0xf94023fa, 0 }, { 0xde92a8, 0xf9403be8, 0 }, { 0xde92b0, 0xf9003ffb, 0 },
    { 0xde92e4, 0xb40000d6, 0 }, { 0xde92e8, 0xb9400748, 0 }, { 0xde92ec, 0x37ffff68, 0 }, { 0xde92f0, 0xb94002c9, 0 }, { 0xde92f4, 0x6b09011f, 0 },
};
static const Jump MAINT_AT[] = { { 0xde9294, 8, mpfever_maint } };
// GameSim::Step (10011a080, Windows 156920): the steps of a batch, max(the speed, the exact steps asked for), in two places (the speed's
// component lies in a list or in a page); now BatchSteps (batches.h) says how many. Its only caller is the simulation's loop (1000eea98),
// on a thread made anew for each game loaded, before the loop's first wait: a thread's first batch is the one made at a load.
// The step: GameTime's updateCount, by the two functions the game itself asks with (100066260 a component's place, 1000663a4 an entity's).
static Batches g_batches;
static uint32_t StepNow(uint64_t state)
{
    uint64_t time = At<uint64_t>(state, 40), engine = At<uint64_t>(time, 8), type = (uint64_t)(uintptr_t)(g_game + 0x56374a0);
    uint32_t entity = At<uint32_t>(At<uint64_t>(time, 16));
    int32_t kind = ((int32_t (*)(uint64_t, uint64_t*))(uintptr_t)(g_game + 0x66260))(engine + 72, &type);
    int32_t i = ((int32_t (*)(uint64_t, uint32_t, int32_t))(uintptr_t)(g_game + 0x663a4))(engine, entity, kind);
    uint64_t list = At<uint64_t>(At<uint64_t>(engine, 120), (uint64_t)kind * 8);
    uint64_t at = i <= 0x3fffffff ? At<uint64_t>(list, 120) + (uint64_t)i * 72 : At<uint64_t>(At<uint64_t>(list, 144), (uint64_t)(((uint32_t)i - 0x40000000) >> 5) * 16) + ((uint32_t)i & 31) * 72;
    return At<uint32_t>(at, 64);
}
// (x8 holds where the speed stands: the way here and back is taken in x9, set anew at both places it goes on at)
TAKEN(mpfever_steps, mpfever_steps_do, "x9");
void mpfever_steps_do(Regs* r)
{
    static thread_local bool begun;
    bool loading = !begun;
    begun = true;
    MaintBatch(loading && g_batches.loadOn);
    uint32_t speed = At<uint32_t>(r->x[8], 4);
    uint32_t n = BatchSteps(&g_batches, StepNow(At<uint64_t>(r->x[19], 8)), speed, (uint32_t)r->x[24], loading, BatchClock());
    r->x[8] = speed; r->x[22] = n;
    r->pc = (uint64_t)(uintptr_t)(g_game + (n ? 0x11a6c8 : 0x11a870));
}
static const Word STEPS[] = {
    { 0x11a648, 0xb8ff8118, 0 }, { 0x11a64c, 0x7101071f, 0 }, { 0x11a660, 0xf9400668, 0 }, { 0x11a664, 0xf9401508, 0 }, { 0x11a668, 0xa940a115, 0 }, { 0x11a66c, 0xb9400116, 0 },
    { 0x11a6b0, 0xf9403d08, 0 }, { 0x11a6b4, 0x8b20cd08, 0 }, { 0x11a6b8, 0xb9400508, 0 }, { 0x11a6bc, 0x6b18011f, 0 }, { 0x11a6c0, 0x1a98c116, 0 }, { 0x11a6c4, 0x34000d76, 0 }, { 0x11a6c8, 0xd343fe88, 0 },
    { 0x11a85c, 0x8b2a4d08, 0 }, { 0x11a860, 0xb9400508, 0 }, { 0x11a864, 0x6b18011f, 0 }, { 0x11a868, 0x1a98c116, 0 }, { 0x11a86c, 0x35fff2f6, 0 }, { 0x11a870, 0xf9400668, 0 }, { 0x11a874, 0xf9400d00, 0 }, { 0x11a878, 0xb9420901, 0 }, { 0x11a87c, 0x52800002, 0 },
    { 0xeebb8, 0x9400ad32, 0 }, { 0xeebd4, 0xf9401508, 0 }, { 0xeebd8, 0xa940a119, 0 }, { 0xeebe4, 0x91012320, 0 }, { 0xeebec, 0x97fddd9d, 0 },
    { 0x66260, 0xd10183ff, 0 }, { 0x66270, 0xaa0103f3, 0 }, { 0x66274, 0xaa0003f4, 0 }, { 0x66278, 0xf9400028, 0 }, { 0x6627c, 0xf9400508, 0 }, { 0x66310, 0x51000500, 0 },
    { 0x663a4, 0xd10203ff, 0 }, { 0x663b4, 0xf9404808, 0 }, { 0x663bc, 0x9b292029, 0 }, { 0x66470, 0xb9400500, 0 },
};
static const Jump STEPS_AT[] = { { 0x11a6b8, 9, mpfever_steps }, { 0x11a860, 9, mpfever_steps } };
static const char MAC_40464[] = "70a1052008dc3f2ab339c17d98fe7661";
#define WORDS(w) w, sizeof(w) / sizeof(*w)
#define NONE nullptr, 0
static const Fix FIXES[] = {
    { MAC_40464, "town street field", "MPFEVER_NOTOWNFIELD", WORDS(TOWN_FIELD), NONE },
    { MAC_40464, "seeds from the steps", "MPFEVER_NOORDER", WORDS(SEEDS), NONE },
    { MAC_40464, "free ids", "MPFEVER_NOORDER", WORDS(FREE_IDS), WORDS(FREE_IDS_AT) },
    { MAC_40464, "fresh ids", "MPFEVER_FRESHIDS", WORDS(FRESH_IDS), WORDS(FRESH_IDS_AT) },
    { MAC_40464, "persons leaving", "MPFEVER_NOORDER", WORDS(LEAVE), WORDS(LEAVE_AT) },
    { MAC_40464, "persons arriving", "MPFEVER_NOORDER", WORDS(ARRIVE), WORDS(ARRIVE_AT) },
    { MAC_40464, "animals in one piece", "MPFEVER_NOANIMALSERIAL", WORDS(ANIMALS), NONE },
    { MAC_40464, "animals' figures", "MPFEVER_ANIMALCACHE", WORDS(ANIMAL_FIGURES), WORDS(ANIMAL_FIGURES_AT) },
    { MAC_40464, "vehicle wear, every company's", "MPFEVER_ALLWEAR", WORDS(WEAR), NONE },
    { MAC_40464, "shared maintenance", "MPFEVER_SHAREDMAINT", WORDS(MAINT), WORDS(MAINT_AT) },
    { MAC_40464, "stop points and the same batches of steps", "MPFEVER_STOPPOINT", WORDS(STEPS), WORDS(STEPS_AT) },
};

static uint32_t* Code(const GameImage& g, uint32_t at) { return (uint32_t*)(uintptr_t)(g.base + at); }
static const char* Compare(const GameImage& g, const Fix& f)
{
    for (size_t i = 0; i < f.count; i++) {
        const uint8_t* p = g.base + f.words[i].at;
        if (p < g.text || p + 4 > g.text + g.textSize) return "outside the code";
        if (*Code(g, f.words[i].at) != f.words[i].is) return "the code there is another";
    }
    return nullptr;
}
static const char* Make(const GameImage& g, const Fix& f)
{
    int r = 0;
    for (size_t i = 0; i < f.count && !r; i++)
        if (f.words[i].becomes) r = PlatformPatch(Code(g, f.words[i].at), &f.words[i].becomes, 1);
    for (size_t i = 0; i < f.njumps && !r; i++) {
        const Jump& j = f.jumps[i];
        uint32_t w[4] = { 0x58000040 | j.reg, 0xd61f0000 | j.reg << 5 };
        uint64_t to = (uint64_t)(uintptr_t)j.to;
        memcpy(w + 2, &to, 8);
        r = PlatformPatch(Code(g, j.at), w, 4);
    }
    if (!r) return nullptr;
    for (size_t i = 0; i < f.count; i++)                       // whole or not at all: every word as it was
        if (*Code(g, f.words[i].at) != f.words[i].is) PlatformPatch(Code(g, f.words[i].at), &f.words[i].is, 1);
    return "the system refused the change";
}

void FixEngine(const GameImage& g, void (*say)(const char*), void (*later)(const char*))
{
    g_later = later;
    int known = 0;
    g_game = g.base;
    g_animalIn = (EntityFn)(uintptr_t)(g.base + 0xc9d52c); g_animalOut = (EntityFn)(uintptr_t)(g.base + 0xc9e7b0);
    for (const Fix& f : FIXES) {
        if (strcasecmp(f.build, g.id)) continue;
        known++;
        char m[200];
        const char* e = getenv(f.off);
        if (e && *e && (*e == '0' || !strncmp(f.off, "MPFEVER_NO", 10))) {          // (the others are turned off with 0, as on Windows)
            snprintf(m, sizeof(m), "engine: %s: off (%s)", f.name, f.off); say(m); continue; }
        const char* why = Compare(g, f);
        if (!why) why = Make(g, f);
        if (why) snprintf(m, sizeof(m), "engine: %s: NOT fixed: %s", f.name, why);
        else snprintf(m, sizeof(m), "engine: %s: as on Windows", f.name);
        if (!why && f.words == MAINT) g_maintOn = 1;
        if (!why && f.words == STEPS) { g_batchesOn = 1; BatchInit(&g_batches, later); }
        say(m);
    }
    if (known) FixDraws(g, say);
    if (!known) say("engine: no fixes: this build of the game is not known");
}
#else
void FixEngine(const GameImage&, void (*say)(const char*), void (*)(const char*)) { say("engine: no fixes: ARM64 builds of the game only"); }
const char* MaintAnswer(const char* s) { return strcmp(s, "S") ? nullptr : "off"; }
#endif
#if defined(__APPLE__)
// The game's Lua asks the C library for a variable: the names that begin with "\1MPFM" are questions of MPFever's script.
static char* MyGetenv(const char* name) { return name && !strncmp(name, "\1MPFM", 5) ? (char*)MaintAnswer(name + 5) : getenv(name); }
__attribute__((used, section("__DATA,__interpose"))) static const struct { const void* mine; const void* theirs; } put_getenv = { (const void*)&MyGetenv, (const void*)&getenv };
#endif
