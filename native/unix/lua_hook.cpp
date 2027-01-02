// The multiplayer page of the game's main menu, in a native ARM64 build. As in winhttp.dll (LuaLoadDetour, mpfever_native.cpp): the
// menu runs in a Lua state no mod reaches, so lua_load is wrapped; when the engine loads gui/menu/main_menu.tl, one statement is
// put in front of its source that loads mpfever_1::/mpfever_menu.lua. The four statements below are that file's, letter by letter
// (tests/check_repo.py compares them).
//
// No address is written here. lua_load is known by what it does, whatever the build:
//     cmp x3,#0 ; adrp+add (or adr) xN,"?" ; csel ..,xN,x3      if (!chunkname) chunkname = "?";
// then either  bl ; bl ; .. mov w1,#2                  luaZ_init, luaD_protectedparser, then the globals' place in the registry
// or, luaZ_init and luaH_getint built into it (the Mac game, build 40464),
//     bl ; cbz w0 ; .. cmp wN,#1 ; .. cmp wN,#2    luaD_protectedparser, then one upvalue?, then the array part's size
// or, the first two built into it,  ldrh ; add #1 ; strh   L->nny++, the beginning of luaD_protectedparser
// and by being called from at least two places. Exactly one such function: hooked. None or several: nothing is touched.
// Its first four instructions are replaced by a jump and run from a copy; they must not depend on where they stand.
#include "lua_hook.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__aarch64__) || defined(__arm64__)
static const char MENU_PREFIX[] = "do local s, m = _ug_filePathRequireStack, _currentModIdTr local n = s and #s local ok, e = pcall(require, \"mpfever_1::/mpfever_menu.lua\") if not ok then if s then for i = #s, n + 1, -1 do s[i] = nil end end _currentModIdTr = m print(\"[MPFEVER-MENU] \" .. tostring(e)) end end ";
static const char PAUSE_PREFIX[] = "do local s, m = _ug_filePathRequireStack, _currentModIdTr local n = s and #s local ok, e = pcall(require, \"mpfever_1::/mpfever_pause.lua\") if not ok then if s then for i = #s, n + 1, -1 do s[i] = nil end end _currentModIdTr = m print(\"[MPFEVER-PAUSE] \" .. tostring(e)) end end ";
static const char EARLY_PREFIX[] = "do local s, m = _ug_filePathRequireStack, _currentModIdTr local n = s and #s local ok, e = pcall(require, \"mpfever_1::/mpfever_early.lua\") if not ok then if s then for i = #s, n + 1, -1 do s[i] = nil end end _currentModIdTr = m print(\"[MPFEVER-EARLY] \" .. tostring(e)) end end local mpfeverFile = function(...) ";
static const char EARLY_SUFFIX[] = "\nend local t = mpfeverFile(...) local w = package.loaded[\"mpfever_early_wrap\"] if w then t = w(t) end return t";

typedef const char* (*LuaReader)(void* L, void* ud, size_t* size);
typedef int (*LuaLoadF)(void* L, LuaReader reader, void* data, const char* chunkname, const char* mode);
static void (*g_say)(const char*);

// The game's first four instructions and the way back, written once at the start (a page of its own: nothing else runs from it).
#if defined(__APPLE__)
#define SYM "_mpfever_lua_load"
__asm__(".section __TEXT,__text\n"
#else
#define SYM "mpfever_lua_load"
__asm__(".text\n"
#endif
        ".p2align 14\n.globl " SYM "\n" SYM ":\n.space 0x4000, 0\n");
extern "C" __attribute__((visibility("hidden"))) int mpfever_lua_load(void* L, LuaReader reader, void* data, const char* chunkname, const char* mode);

struct MenuReader { LuaReader reader; void* data; int stage; const char* held; size_t heldSize; const char* prefix; const char* suffix; };

static const char* MenuReaderFn(void* L, void* ud, size_t* size)
{
    MenuReader* m = (MenuReader*)ud;
    if (m->stage == 0) {
        size_t n = 0;
        const char* blk = m->reader(L, m->data, &n);
        if (!blk || n == 0 || blk[0] == 0x1B) { m->stage = 2; m->suffix = nullptr; *size = n; return blk; }   // empty or precompiled: untouched
        m->held = blk; m->heldSize = n; m->stage = 1;
        *size = strlen(m->prefix);
        return m->prefix;
    }
    if (m->stage == 1) { m->stage = 2; *size = m->heldSize; return m->held; }
    if (m->stage == 3) { *size = 0; return nullptr; }
    const char* blk = m->reader(L, m->data, size);
    if ((!blk || *size == 0) && m->suffix) { m->stage = 3; *size = strlen(m->suffix); return m->suffix; }     // the file's end: the suffix, once
    return blk;
}

static bool EndsWith(const char* s, const char* tail)
{
    size_t a = strlen(s), b = strlen(tail);
    return a >= b && !memcmp(s + a - b, tail, b);
}
static bool IsZero(const char* name) { const char* v = getenv(name); return v && !strcmp(v, "0"); }

static const struct { const char *file, *prefix, *suffix, *off, *what; } FILES[] = {
    { "gui/menu/main_menu.tl", MENU_PREFIX, nullptr, nullptr, "main menu: multiplayer page added" },
    { "gui/main/pause_menu.tl", PAUSE_PREFIX, nullptr, nullptr, "pause menu: MPFever card hook added" },
    { "gui/main/pause_menu_tool.tl", PAUSE_PREFIX, nullptr, "MPFEVER_PAUSEHOST", "pause menu: MPFever card hook added on its frame" },
    { "game_mechanics/achievements/achievements.script.tl", EARLY_PREFIX, EARLY_SUFFIX, "MPFEVER_EARLYRNG", "simulation scripts: MPFever's shared draws put before them" },
};
enum { NFILES = sizeof(FILES) / sizeof(FILES[0]) };
static int g_said[NFILES], g_first, g_menus;

static int LuaLoadDetour(void* L, LuaReader reader, void* data, const char* chunkname, const char* mode)
{
    char m[400];
    if (chunkname) {
        if (!__atomic_exchange_n(&g_first, 1, __ATOMIC_RELAXED)) { snprintf(m, sizeof(m), "lua_load: called, first file %.200s", chunkname); g_say(m); }
        for (int i = 0; i < NFILES; i++) {
            if (!EndsWith(chunkname, FILES[i].file) || (FILES[i].off && IsZero(FILES[i].off))) continue;
            MenuReader r = { reader, data, 0, nullptr, 0, FILES[i].prefix, FILES[i].suffix };
            int e = mpfever_lua_load(L, MenuReaderFn, &r, chunkname, mode);
            if (!__atomic_exchange_n(&g_said[i], 1, __ATOMIC_RELAXED)) {
                snprintf(m, sizeof(m), "%s (%.200s)%s", FILES[i].what, chunkname, e ? ": the file was NOT accepted" : r.held ? "" : ": NOT done, the file is precompiled or empty");
                g_say(m);
            }
            return e;
        }
        // (should the menu's file have another name in some build, the log says which)
        if (strstr(chunkname, "gui/menu/") && __atomic_fetch_add(&g_menus, 1, __ATOMIC_RELAXED) < 40) { snprintf(m, sizeof(m), "menu file: %.200s", chunkname); g_say(m); }
    }
    return mpfever_lua_load(L, reader, data, chunkname, mode);
}

static uint32_t Rd(uint32_t w) { return w & 31; }
static uint32_t Rn(uint32_t w) { return w >> 5 & 31; }
static uint32_t Rm(uint32_t w) { return w >> 16 & 31; }
static bool IsBl(uint32_t w) { return w >> 26 == 0x25; }
static size_t Target(uint32_t w, size_t i) { return i + (size_t)(intptr_t)((int32_t)(w << 6) >> 6); }      // the word a bl at word i calls

// Is the "cmp x3,#0" at word i the one of lua_load? 0: no, 1: its beginning alone looks like it, 2: yes
static int Pattern(const GameImage& g, const uint32_t* t, size_t n, size_t i)
{
    if (i < 16 || i + 64 > n) return 0;
    uint32_t page = 32, str = 32;
    uintptr_t at = 0;
    bool chosen = false;
    for (size_t k = i - 3; k < i + 12 && !chosen; k++) {
        uint32_t w = t[k];
        int64_t far = (int64_t)(int32_t)((w >> 5 & 0x7ffff) << 13) >> 11 | (w >> 29 & 3);
        uintptr_t s = 0;
        if ((w & 0x9f000000) == 0x90000000) {                                    // adrp
            page = Rd(w); at = ((uintptr_t)&t[k] & ~(uintptr_t)0xfff) + (uintptr_t)(far * 4096);
        } else if ((w & 0x9f000000) == 0x10000000) s = (uintptr_t)&t[k] + (uintptr_t)far;     // adr: the linker's short form of both
        else if ((w & 0xffc00000) == 0x91000000 && page < 32 && Rn(w) == page) s = at + (w >> 10 & 0xfff);   // add
        else if (k > i && (w & 0xffe00c00) == 0x9a800000 && str < 32)              // csel, eq or ne
            chosen = ((w >> 12 & 15) == 0 && Rn(w) == str && Rm(w) == 3) || ((w >> 12 & 15) == 1 && Rn(w) == 3 && Rm(w) == str);
        if (s >= (uintptr_t)g.base && s + 2 <= (uintptr_t)g.base + g.size && !memcmp((const void*)s, "?", 2)) str = Rd(w);
    }
    if (!chosen) return 0;
    int calls = 0;
    for (size_t k = i; k < i + 64; k++) {
        if (IsBl(t[k])) calls++;
        if (t[k] == 0x52800041 && calls >= 2) return 2;                          // mov w1,#2
    }
    for (size_t k = i + 1; k < i + 12; k++) {
        if (!IsBl(t[k])) continue;                                               // the first call alone counts
        if ((t[k + 1] & 0x7e00001f) != 0x34000000) break;                        // cbz or cbnz w0
        bool one = false;
        for (size_t j = k + 2; j < k + 28; j++) {
            if ((t[j] & 0xfffffc1f) == 0x7100041f) one = true;                   // cmp wN,#1
            if (one && (t[j] & 0xfffffc1f) == 0x7100081f) return 2;              // cmp wN,#2
        }
        break;
    }
    for (size_t k = i - 12; k < i + 12; k++) {
        if ((t[k] & 0xffc003e0) != 0x79400000) continue;                         // ldrh wN,[x0,#nny]
        uint32_t reg = Rd(t[k]);
        bool more = false;
        for (size_t j = k + 1; j < k + 14; j++) {
            if (t[j] == (0x11000400 | reg << 5 | reg)) more = true;              // add wN,wN,#1
            if (more && t[j] == (t[k] & ~0x00400000u)) return 2;                 // strh wN,[x0,#nny]
        }
    }
    return 1;
}

// Does the instruction mean the same elsewhere? (no b, bl, b.cond, cbz, tbz, adr, adrp, ldr from its own place, br, ret)
static bool Movable(uint32_t w)
{
    return !((w & 0x1c000000) == 0x14000000 || (w & 0x1f000000) == 0x10000000 || (w & 0x3b000000) == 0x18000000);
}

static void* Find(const GameImage& g, char* why, size_t size)
{
    const uint32_t* t = (const uint32_t*)g.text;
    size_t n = g.textSize / 4, cmp = 0;
    int found = 0;
    int like = 0, len = 0;
    char near_[300] = "";
    for (size_t i = 0; i < n; i++) {
        int p = t[i] == 0xf100007f ? Pattern(g, t, n, i) : 0;
        if (p && ++like <= 12) len += snprintf(near_ + len, sizeof(near_) - (size_t)len, " %#zx%s", (size_t)((const uint8_t*)&t[i] - g.base), p == 2 ? "!" : "");
        if (p == 2) { cmp = i; found++; }
    }
    if (found != 1) { snprintf(why, size, "%d places are like it, %d begin like it:%s", found, like, near_); return nullptr; }
    // its first instruction: the one the engine calls
    enum { BACK = 16 };
    int calls[BACK + 1] = { 0 };
    for (size_t i = 0; i < n; i++) {
        if (!IsBl(t[i])) continue;
        size_t d = cmp - Target(t[i], i);
        if (d <= BACK) calls[d]++;
    }
    int entry = -1;
    for (int d = 0; d <= BACK; d++) if (calls[d]) { if (entry >= 0) { snprintf(why, size, "its beginning is not certain"); return nullptr; } entry = d; }
    if (entry < 4 || calls[entry] < 2) { snprintf(why, size, "nothing calls it as expected"); return nullptr; }
    const uint32_t* f = t + cmp - (size_t)entry;
    for (int k = 0; k < 4; k++) if (!Movable(f[k])) { snprintf(why, size, "its first instructions cannot be moved: %08x %08x %08x %08x", f[0], f[1], f[2], f[3]); return nullptr; }
    snprintf(why, size, "program+%#zx, called from %d places", (size_t)((const uint8_t*)f - g.base), calls[entry]);
    return (void*)(uintptr_t)f;
}

// Lua's string hash seed. lua_newstate makes it from the time and from memory addresses, so pairs() goes through a table with string
// keys in another order in every game, and the towns' scripts decide in that order: the Windows module makes it constant
// (PatchLuaSeed), and here it becomes the same constant, or a Mac's and a Windows game would still differ. No address either: the
// place ends with  str wN,[xM,#0x120]  (g->seed = makeseed(L)), and before it
//  A. luaS_hash is built in: 16 rounds "lsl #5 ; add ..,lsr #2 ; add wA,wA,.. ; eor wN,wA,wN", or
//  B. it is called for 32 bytes ("mov w1,#0x20 ; .. ; bl"), after a call of time, which gets a 0.
// Exactly one such place: its last two instructions before the store become the constant. Otherwise nothing is touched, and the log
// has the words there.
static const uint32_t SEED = 0x4D504656;                                         // 'MPFV'

static bool Branches(uint32_t w) { return (w & 0x1c000000) == 0x14000000 && w != 0xd503201f; }      // (not nop)
static bool Writes(uint32_t w, uint32_t r) { return (w & 0x0e000000) != 0x0e000000 && Rd(w) == r; }     // (as far as told here: not the floating point ones)
// Is the store at word p the one of the seed? 0: no, 1: like it, but its end is not known, 2: A, 3: B
static int SeedPlace(const uint32_t* t, size_t p, size_t* first, size_t* second)
{
    if (p < 220 || (t[p] & 0xfffffc00) != 0xb9012000) return 0;
    uint32_t v = Rd(t[p]);
    size_t a, b, rounds = 0;
    for (size_t k = p - 150; k < p; k++) if ((t[k] & 0xffe0fc00) == 0x0b400800) rounds++;                    // add wA,wB,wC,lsr #2
    // (the compiler may put a few instructions of what follows in between: none that jumps or writes the seed's register)
    if (rounds >= 12) {
        for (b = p - 1; !((t[b] & 0xffe0fc00) == 0x4a000000 && Rd(t[b]) == v); b--) if (b < p - 12 || Writes(t[b], v) || Branches(t[b])) return 1;
        uint32_t sum = Rn(t[b]) == v ? Rm(t[b]) : Rm(t[b]) == v ? Rn(t[b]) : 32;
        for (a = b - 1; !((t[a] & 0x7f000000) == 0x0b000000 && Rd(t[a]) == sum); a--) if (a < b - 12 || Writes(t[a], v) || Branches(t[a])) return 1;
        *first = a; *second = b;
        return 2;
    }
    if (rounds || v != 0) return 0;
    for (b = p - 1; !IsBl(t[b]); b--) if (b < p - 16 || Writes(t[b], 0) || Branches(t[b])) return 0;
    for (a = b - 1; t[a] != 0x52800401; a--) if (a < b - 12 || Writes(t[a], 0) || Branches(t[a])) return 0;
    size_t c = a - 1, z;
    while (c > a - 20 && !IsBl(t[c])) if (Branches(t[c--])) return 0;
    if (!IsBl(t[c])) return 0;
    for (z = c - 1; t[z] != 0xd2800000 && t[z] != 0xaa1f03e0; z--) if (z < c - 40 || Writes(t[z], 0) || Branches(t[z])) return 0;    // mov x0,#0
    *first = a; *second = b;
    return 3;
}

void FixLuaSeed(const GameImage& g, void (*say)(const char*))
{
    char m[1290];
    if (IsZero("MPFEVER_LUASEED")) { say("Lua string hash seed: the game's own (MPFEVER_LUASEED=0)"); return; }
    uint32_t* t = (uint32_t*)(uintptr_t)g.text;
    size_t n = g.textSize / 4, s = 0, a = 0, b = 0, like = 0;
    int kinds[4] = { 0 };
    for (int want = 2; want <= 3 && kinds[2] != 1; want++) {                     // (B counts only when there is no A)
        if (want == 3 && kinds[2]) break;
        kinds[1] = kinds[want] = 0;
        for (size_t p = 0; p < n; p++) {
            size_t x = 0, y = 0;
            int k = SeedPlace(t, p, &x, &y);
            if (k == 1) { kinds[1]++; like = p; }
            if (k == want) { kinds[want]++; s = p; a = x; b = y; }
        }
    }
    if (kinds[2] + kinds[3] == 1) {
        uint32_t v = Rd(t[s]), low = 0x52800000 | (SEED & 0xffff) << 5 | v, high = 0x72a00000 | (SEED >> 16) << 5 | v;    // movz, movk
        size_t place = (size_t)((const uint8_t*)&t[a] - g.base);
        int r = PlatformPatch(&t[a], &low, 1);
        if (!r) r = PlatformPatch(&t[b], &high, 1);
        if (r) snprintf(m, sizeof(m), "Lua string hash seed: NOT fixed, the system refused the change (%d)", r);
        else snprintf(m, sizeof(m), "Lua string hash seed: fixed at program+%#zx (same table order on every game)", place);
        say(m);
        return;
    }
    int len = snprintf(m, sizeof(m), "Lua string hash seed: NOT fixed: %d places are like it, %d end otherwise", kinds[2] + kinds[3], kinds[1]);
    if (kinds[1]) {
        len += snprintf(m + len, sizeof(m) - (size_t)len, "; the last at program+%#zx:", (size_t)((const uint8_t*)&t[like] - g.base));
        for (size_t k = like - 40; k < like + 4 && k < n && len < (int)sizeof(m) - 12; k++) len += snprintf(m + len, sizeof(m) - (size_t)len, " %08x", t[k]);
    }
    say(m);
}

void InstallLuaHook(const GameImage& g, void (*say)(const char*), void (*sayLater)(const char*))
{
    char why[400], m[500];
    if (IsZero("MPFEVER_MENUHOOK")) { say("lua_load: not hooked (MPFEVER_MENUHOOK=0): no multiplayer page in the menu"); return; }
    void* f = Find(g, why, sizeof(why));
    if (!f) { snprintf(m, sizeof(m), "lua_load: NOT hooked, no multiplayer page in the menu: %s", why); say(m); return; }
    uint32_t back[8], jump[4] = { 0x58000050 /* ldr x16,#8 */, 0xd61f0200 /* br x16 */ };
    memcpy(back, f, 16);
    memcpy(back + 4, jump, 8);
    uint64_t to = (uint64_t)(uintptr_t)f + 16;
    memcpy(back + 6, &to, 8);
    to = (uint64_t)(uintptr_t)&LuaLoadDetour;
    memcpy(jump + 2, &to, 8);
    g_say = sayLater;
    int r = PlatformPatch((void*)(uintptr_t)&mpfever_lua_load, back, 8);
    if (!r) r = PlatformPatch(f, jump, 4);
    if (r) snprintf(m, sizeof(m), "lua_load: NOT hooked, the system refused the change (%d)", r);
    else snprintf(m, sizeof(m), "lua_load: hooked at %s", why);
    say(m);
}
#else
void FixLuaSeed(const GameImage&, void (*say)(const char*)) { say("Lua string hash seed: the game's own: ARM64 builds of the game only"); }
void InstallLuaHook(const GameImage&, void (*say)(const char*), void (*)(const char*)) { say("lua_load: not hooked: ARM64 builds of the game only"); }
#endif
