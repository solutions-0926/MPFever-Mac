// What the Windows module changes in the engine's computing (mpfever_native.cpp, "order fixes"), in the native Mac game: without the
// same changes a Mac and a Windows game differ. Unlike lua_hook.cpp these places are addresses, so they hold for the builds named
// here only, by the program's UUID, and every word that is changed or that tells the place is compared first. A fix is made
// whole or not at all. docs/NATIVE_INTEGRATION.md says how the places were found.
#include "lua_hook.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#if defined(__aarch64__) || defined(__arm64__)
#include <algorithm>

// The registers of the game's code at a place taken over; the handler does what the four instructions there did, and says in pc
// where the code goes on. The register the way back is taken in is one the code sets anew before it reads it.
struct Regs { uint64_t x[31], pc, flags, none; uint8_t q[32][16]; };
struct Word { uint32_t at, is, becomes; };                     // from the program's start; becomes 0: compared only
struct Jump { uint32_t at; uint32_t reg; void (*to)(); };      // four words at `at` become: ldr x<reg>,#8 ; br x<reg> ; address
struct Fix { const char* build; const char* name; const char* off; const Word* words; size_t count; const Jump* jumps; size_t njumps; };
static const uint8_t* g_game;

// Both ways the 128 bytes under sp are the function's own on Apple's systems: left alone.
#if defined(__APPLE__)
#define ASM_NAME(n) "_" #n
#else
#define ASM_NAME(n) #n
#endif
#define TAKEN(name, handler, back) \
    extern "C" __attribute__((visibility("hidden"), used)) void handler(Regs*); \
    extern "C" __attribute__((visibility("hidden"))) void name(); \
    __asm__(".text\n.p2align 2\n.globl " ASM_NAME(name) "\n" ASM_NAME(name) ":\n" \
        "sub sp, sp, #928\n" \
        "stp x0, x1, [sp]\n stp x2, x3, [sp, #16]\n stp x4, x5, [sp, #32]\n stp x6, x7, [sp, #48]\n stp x8, x9, [sp, #64]\n" \
        "stp x10, x11, [sp, #80]\n stp x12, x13, [sp, #96]\n stp x14, x15, [sp, #112]\n stp x16, x17, [sp, #128]\n stp x18, x19, [sp, #144]\n" \
        "stp x20, x21, [sp, #160]\n stp x22, x23, [sp, #176]\n stp x24, x25, [sp, #192]\n stp x26, x27, [sp, #208]\n stp x28, x29, [sp, #224]\n" \
        "str x30, [sp, #240]\n mrs x0, nzcv\n str x0, [sp, #256]\n" \
        "add x0, sp, #272\n st1 {v0.16b-v3.16b}, [x0], #64\n st1 {v4.16b-v7.16b}, [x0], #64\n st1 {v8.16b-v11.16b}, [x0], #64\n st1 {v12.16b-v15.16b}, [x0], #64\n" \
        "st1 {v16.16b-v19.16b}, [x0], #64\n st1 {v20.16b-v23.16b}, [x0], #64\n st1 {v24.16b-v27.16b}, [x0], #64\n st1 {v28.16b-v31.16b}, [x0]\n" \
        "mov x0, sp\n bl " ASM_NAME(handler) "\n" \
        "add x0, sp, #272\n ld1 {v0.16b-v3.16b}, [x0], #64\n ld1 {v4.16b-v7.16b}, [x0], #64\n ld1 {v8.16b-v11.16b}, [x0], #64\n ld1 {v12.16b-v15.16b}, [x0], #64\n" \
        "ld1 {v16.16b-v19.16b}, [x0], #64\n ld1 {v20.16b-v23.16b}, [x0], #64\n ld1 {v24.16b-v27.16b}, [x0], #64\n ld1 {v28.16b-v31.16b}, [x0]\n" \
        "ldr x0, [sp, #256]\n msr nzcv, x0\n ldr x30, [sp, #240]\n" \
        "ldp x28, x29, [sp, #224]\n ldp x26, x27, [sp, #208]\n ldp x24, x25, [sp, #192]\n ldp x22, x23, [sp, #176]\n ldp x20, x21, [sp, #160]\n" \
        "ldr x19, [sp, #152]\n ldp x16, x17, [sp, #128]\n ldp x14, x15, [sp, #112]\n ldp x12, x13, [sp, #96]\n ldp x10, x11, [sp, #80]\n" \
        "ldp x8, x9, [sp, #64]\n ldp x6, x7, [sp, #48]\n ldp x4, x5, [sp, #32]\n ldp x2, x3, [sp, #16]\n ldp x0, x1, [sp]\n" \
        "ldr " back ", [sp, #248]\n add sp, sp, #928\n br " back "\n")
static uint8_t* StackOf(Regs* r) { return (uint8_t*)r + 928; }
template <class T> static T& At(uint64_t p, uint64_t o = 0) { return *(T*)(uintptr_t)(p + o); }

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
static const Word FREE_IDS[] = {
    { 0x42c7228, 0xa94fa269, 0 }, { 0x42c7238, 0xa94e2e6a, 0 }, { 0x42c7258, 0xf940da6e, 0 }, { 0x42c725c, 0xa94055d4, 0 }, { 0x42c7260, 0xcb1402a1, 0 }, { 0x42c7264, 0xd34afd2e, 0 }, { 0x42c7268, 0xd37df1c0, 0 }, { 0x42c7274, 0xf8606942, 0 },
};
static const Jump FREE_IDS_AT[] = { { 0x42c7258, 14, mpfever_free_ids } };
static const Word LEAVE[] = {
    { 0xd44cdc, 0xa944a7e8, 0 }, { 0xd44ce0, 0xeb09011f, 0 }, { 0xd44ce4, 0x54000100, 0 }, { 0xd44ce8, 0xf9401b88, 0 }, { 0xd44cec, 0xb40000c8, 0 }, { 0xd44cf0, 0xf9400500, 0 }, { 0xd44cf4, 0xb40003c0, 0 }, { 0xd44cf8, 0x9100c3e8, 0 }, { 0xd44cfc, 0x91006101, 0 }, { 0xd44d00, 0x97ff6f35, 0 }, { 0xd44d04, 0xa94327e8, 0 }, { 0xd44d08, 0xeb09011f, 0 }, { 0xd44d0c, 0x540000e0, 0 }, { 0xd44d10, 0xf9401788, 0 }, { 0xd44d14, 0xb40000a8, 0 }, { 0xd44d18, 0xf9400500, 0 }, { 0xd44d1c, 0xb40003a0, 0 }, { 0xd44d20, 0x9100c3e1, 0 }, { 0xd44d24, 0x97ff6f2c, 0 },
};
static const Jump LEAVE_AT[] = { { 0xd44ce8, 8, mpfever_leave_b }, { 0xd44d10, 8, mpfever_leave_a } };
static const Word ARRIVE[] = {
    { 0xd1c0cc, 0xf9401ffc, 0 }, { 0xd1c0d0, 0xa94727e8, 0 }, { 0xd1c0d4, 0xeb09011f, 0 }, { 0xd1c0d8, 0x540000e0, 0 }, { 0xd1c0dc, 0xf9403788, 0 }, { 0xd1c0e0, 0xb40000a8, 0 }, { 0xd1c0e4, 0xf9400500, 0 }, { 0xd1c0e8, 0xb4000380, 0 }, { 0xd1c0ec, 0x9101c3e1, 0 }, { 0xd1c0f0, 0x94001239, 0 },
};
static const Jump ARRIVE_AT[] = { { 0xd1c0dc, 8, mpfever_arrive } };
static const char MAC_40464[] = "70a1052008dc3f2ab339c17d98fe7661";
#define WORDS(w) w, sizeof(w) / sizeof(*w)
#define NONE nullptr, 0
static const Fix FIXES[] = {
    { MAC_40464, "town street field", "MPFEVER_NOTOWNFIELD", WORDS(TOWN_FIELD), NONE },
    { MAC_40464, "seeds from the steps", "MPFEVER_NOORDER", WORDS(SEEDS), NONE },
    { MAC_40464, "free ids", "MPFEVER_NOORDER", WORDS(FREE_IDS), WORDS(FREE_IDS_AT) },
    { MAC_40464, "persons leaving", "MPFEVER_NOORDER", WORDS(LEAVE), WORDS(LEAVE_AT) },
    { MAC_40464, "persons arriving", "MPFEVER_NOORDER", WORDS(ARRIVE), WORDS(ARRIVE_AT) },
    { MAC_40464, "animals in one piece", "MPFEVER_NOANIMALSERIAL", WORDS(ANIMALS), NONE },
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

void FixEngine(const GameImage& g, void (*say)(const char*))
{
    int known = 0;
    g_game = g.base;
    for (const Fix& f : FIXES) {
        if (strcasecmp(f.build, g.id)) continue;
        known++;
        char m[200];
        const char* e = getenv(f.off);
        if (e && *e) { snprintf(m, sizeof(m), "engine: %s: off (%s)", f.name, f.off); say(m); continue; }
        const char* why = Compare(g, f);
        if (!why) why = Make(g, f);
        if (why) snprintf(m, sizeof(m), "engine: %s: NOT fixed: %s", f.name, why);
        else snprintf(m, sizeof(m), "engine: %s: as on Windows", f.name);
        say(m);
    }
    if (!known) say("engine: no fixes: this build of the game is not known");
}
#else
void FixEngine(const GameImage&, void (*say)(const char*)) { say("engine: no fixes: ARM64 builds of the game only"); }
#endif
