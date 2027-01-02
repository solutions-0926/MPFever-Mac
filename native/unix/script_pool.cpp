// The game's scripts one after the other, for the Mac game (Windows: PatchScriptPool in mpfever_native.cpp, which says why).
//
// The engine updates its Lua scripts (towns, trees, loans, industries...) on a thread pool. With 8 threads or more they share the
// general one: a dozen Lua states work on one step at once, in an order that is another one every time, and most of them begin
// without MPFever's shared draws. The engine itself has the other way, for smaller processors:
//     n = std::thread::hardware_concurrency();  if (n >= 8) the general pool
//     else a pool of its own, with max(1, std::thread::hardware_concurrency() / 2) threads
// Here these two calls, and no other, are answered with 2: a pool of its own with one thread. dyld brings the calls here by their
// name, no code of the game is changed. The place is known by what it does with the answer (compared with 7 or 8, and on the way
// of the smaller processors the same function is asked again), whatever the build. Everybody else gets the processor's number.
// MPFEVER_SCRIPTPOOL=0: the game's own way.
#include "lua_hook.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__aarch64__) || defined(__arm64__)
static const uint32_t *g_from, *g_to;                    // the game's code
static void (*g_tell)(const char*);

static bool Inside(const uint32_t* p) { return p >= g_from && p < g_to; }
static bool Call(uint32_t w) { return w >> 26 == 0x25; }
static const uint32_t* Far(const uint32_t* p, uint32_t w, int low, int bits) { return p + ((int32_t)(w << (32 - low - bits)) >> (32 - bits)); }
static const uint32_t* Called(const uint32_t* p) { return Far(p, *p, 0, 26); }

// p: a call of hardware_concurrency. Where the code goes on with fewer than 8 threads; null: it does not ask that
static const uint32_t* Small(const uint32_t* p)
{
    uint32_t copy = 1;                                   // the registers that hold the answer
    int asked = 0; uint32_t bits = 32;
    for (int k = 1; k <= 16 && Inside(p + k); k++) {
        uint32_t w = p[k];
        if (Call(w) || w == 0xd65f03c0 || w >> 26 == 5) return nullptr;
        if ((w & 0xffe0ffe0) == 0x2a0003e0 && copy >> (w >> 16 & 31) & 1) { copy |= 1u << (w & 31); continue; }      // mov wD,wN
        if ((w & 0xfffffc1f) == 0x71001c1f || (w & 0xfffffc1f) == 0x7100201f) { if (copy >> (w >> 5 & 31) & 1) asked = (int)(w >> 10 & 15); else asked = 0; continue; }     // cmp wN,#7 or #8
        if ((w & 0xfffffc00) == 0x53037c00 && copy >> (w >> 5 & 31) & 1) { bits = w & 31; continue; }                // lsr wD,wN,#3
        if ((w & 0x7e000000) == 0x34000000 && bits < 32 && (w & 31) == bits) return w >> 24 & 1 ? p + k + 1 : Far(p + k, w, 5, 19);      // cbnz: many; cbz: few
        if ((w & 0xff000010) == 0x54000000 && asked) {
            uint32_t c = w & 15;
            bool more = asked == 7 ? c == 8 || c == 12 : c == 2 || c == 10, less = asked == 7 ? c == 9 || c == 13 : c == 3 || c == 11;    // hi gt, hs ge; ls le, lo lt
            if (more) return p + k + 1;
            if (less) return Far(p + k, w, 5, 19);
            return nullptr;
        }
    }
    return nullptr;
}

// Is `to` reached from `at` (jumps followed, no calls), a call of the same function as the one at `first`?
static bool Leads(const uint32_t* at, const uint32_t* first, const uint32_t* to)
{
    const uint32_t *seen[256], *open[64];
    int n = 0, o = 0;
    open[o++] = at;
    while (o) {
        const uint32_t* p = open[--o];
        for (; Inside(p); p++) {
            bool was = false;
            for (int k = 0; k < n; k++) if (seen[k] == p) { was = true; break; }
            if (was || n == 256) break;
            seen[n++] = p;
            uint32_t w = *p;
            if (Call(w) && p != first && Called(p) == Called(first)) { if (!to || p == to) return true; break; }
            const uint32_t* other = nullptr;
            if (w >> 26 == 5) { p = Called(p) - 1; continue; }                               // b
            if ((w & 0xfffffc1f) == 0xd65f0000 || (w & 0xfffffc1f) == 0xd61f0000) break;     // ret, br
            if ((w & 0xff000010) == 0x54000000 || (w & 0x7e000000) == 0x34000000) other = Far(p, w, 5, 19);      // b.cond, cbz
            else if ((w & 0x7e000000) == 0x36000000) other = Far(p, w, 5, 14);               // tbz
            if (other && o < 64) open[o++] = other;
        }
    }
    return false;
}

// A call of hardware_concurrency that comes back to `back`: 1 the scripts' first, 2 the second, 0 another one
static int Which(const uint32_t* back)
{
    const uint32_t* c = back - 1;
    if (!Inside(c) || !Inside(back) || ((uintptr_t)c & 3) || !Call(*c)) return 0;
    const uint32_t* s = Small(c);
    if (s && Leads(s, c, nullptr)) return 1;
    for (const uint32_t* p = c - 400 < g_from ? g_from : c - 400; p < c + 400 && Inside(p); p++) {
        if (p == c || !Call(*p) || Called(p) != Called(c)) continue;
        s = Small(p);
        if (s && Leads(s, p, c)) return 2;
    }
    return 0;
}

__attribute__((unused)) static unsigned Threads(const void* back, unsigned real)
{
    static int said, others;
    if (!g_tell) return real;
    const uint32_t* p = (const uint32_t*)back;
    int k = Which(p);
    char m[400];
    if (k) {
        if (!(__atomic_fetch_or(&said, k, __ATOMIC_RELAXED) & k)) {
            snprintf(m, sizeof(m), "engine: game scripts one after the other: as on Windows (%s, text+%#zx; %u threads)", k == 1 ? "their own pool" : "of one thread", (size_t)((const uint8_t*)p - (const uint8_t*)g_from), real);
            g_tell(m);
        }
        return 2;
    }
    // (should the place look otherwise in some build, the log says what asks)
    if (Inside(p) && __atomic_fetch_add(&others, 1, __ATOMIC_RELAXED) < 12) {
        int len = snprintf(m, sizeof(m), "threads asked for at text+%#zx:", (size_t)((const uint8_t*)p - (const uint8_t*)g_from));
        for (int i = 0; i < 12 && Inside(p + i); i++) len += snprintf(m + len, sizeof(m) - (size_t)len, " %08x", p[i]);
        g_tell(m);
    }
    return real;
}

void FixScriptPool(const GameImage& g, void (*say)(const char*), void (*sayLater)(const char*))
{
    const char* v = getenv("MPFEVER_SCRIPTPOOL");
    if (v && !strcmp(v, "0")) { say("engine: game scripts: the game's own pool (MPFEVER_SCRIPTPOOL=0)"); return; }
    g_from = (const uint32_t*)(uintptr_t)g.text; g_to = g_from + g.textSize / 4;
    g_tell = sayLater;
}
#if defined(__APPLE__)
extern "C" unsigned mpf_real_threads() __asm__("__ZNSt3__16thread20hardware_concurrencyEv");
static unsigned MyThreads() { const void* back = __builtin_return_address(0); return Threads(back, mpf_real_threads()); }
__attribute__((used, section("__DATA,__interpose"))) static const struct { const void* mine; const void* theirs; } put_threads = { (const void*)&MyThreads, (const void*)&mpf_real_threads };
#endif
#else
void FixScriptPool(const GameImage&, void (*say)(const char*), void (*)(const char*)) { say("engine: game scripts: ARM64 builds of the game only"); }
#endif
