// engine_draws.cpp: the draws against a second writing of Microsoft's, taken from the Windows game's instructions; and every place
// taken over, run on a piece of memory laid out as the game's code: the number made, the generator's state, every other register.
#define KNOWN_SUM(w) Sum(g.base + (w).at, (w).size)      // the functions' code is the game's, not here
#include "../unix/engine_draws.cpp"
#include <sys/mman.h>
#include <algorithm>
#include <random>
#include <vector>

static int g_refuse = -1, g_patches = 0;
int PlatformPatch(void* at, const uint32_t* words, size_t count) { if (g_refuse == g_patches++) return 1; memcpy(at, words, count * 4); return 0; }
#if defined(__aarch64__) || defined(__arm64__)
static char g_said[4000];
static void Say(const char* s) { strncat(g_said, s, sizeof(g_said) - strlen(g_said) - 2); strcat(g_said, "\n"); }
static int g_bad = 0;
static void Check(bool ok, const char* what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) { g_bad++; printf("%s", g_said); } }

// ---- as the Windows game's code does it
static uint32_t Step(uint32_t g) { uint64_t a = (uint64_t)g * 0xbc8f, c = (a >> 31) - (a & 0xffffffff80000000ull) + a; return (uint32_t)(c < 0x7fffffff ? c : c + 0x80000001); }
static float WinFloat(uint32_t& g)
{
    uint32_t r;
    do { g = Step(g); r = g - 1; } while (r > 0x7effffff);
    uint32_t q = (uint32_t)((uint64_t)r * 0x2040811 >> 32);
    return (float)(int32_t)((((r - q) >> 1) + q) >> 6) * 0x1p-24f;
}
static double WinDouble(uint32_t& g)
{
    uint64_t v;
    do { g = Step(g); uint64_t a = g - 1; g = Step(g); uint64_t b = g - 1; v = (b << 31) - 2 * b + a; } while ((v >> 53) > 0x1fe);
    uint64_t q = (uint64_t)((unsigned __int128)v * 0x80402010080403ull >> 64);
    return (double)(int64_t)((((v - q) >> 1) + q) >> 8) * 0x1p-53;
}
static uint32_t WinBits(uint32_t& g) { do g = Step(g); while (g - 1 > 0x3fffffff); return g - 1; }
static uint32_t WinInt(uint32_t& g, uint32_t n)                // 0..n-1; 0: all 32 bits
{
    if (!n) { uint32_t a = WinBits(g); return a << 30 | WinBits(g); }
    bool two = n - 1 >= 0x40000000;
    uint32_t mask = two ? 0xffffffff : 0x3fffffff;
    auto raw = [&] { uint32_t a = WinBits(g); return two ? a << 30 | WinBits(g) : a; };
    uint64_t p = (uint64_t)raw() * n;
    if ((mask & (uint32_t)p) < n) { uint32_t t = (mask - n + 1) % n; while ((mask & (uint32_t)p) < t) p = (uint64_t)raw() * n; }
    return (uint32_t)(p >> (two ? 32 : 30));
}
template <class T> static void WinShuffle(std::vector<T>& v, uint32_t& g)
{
    for (uint64_t i = 1; i < v.size(); i++) for (;;) {
        uint64_t r = WinBits(g), n = i + 1;                    // lists shorter than 2^30
        if (r / n >= 0x3fffffff / n && 0x3fffffff % n != i) continue;
        if (r % n != i) std::swap(v[i], v[r % n]);
        break;
    }
}
// Start values as the Windows game makes them: the last hash in 32 bits, the ones before in 64
static uint32_t WinHash(uint32_t v) { uint32_t h = 0x84222325; for (int i = 0; i < 4; i++) { h ^= v & 255; h *= 0x1b3; v >>= 8; } return h; }
static uint64_t WinHash64(uint32_t v) { uint64_t h = 0xcbf29ce484222325ull; for (int i = 0; i < 4; i++) { h ^= v & 255; h *= 0x100000001b3ull; v >>= 8; } return h; }
static uint64_t WinFirst(uint32_t v) { return WinHash64(v) + 0x9e3779b9; }
static uint64_t WinNext(uint64_t s, uint32_t v) { return (WinHash64(v) + ((s >> 2) + (s << 6) + 0x9e3779b9)) ^ s; }
static uint32_t WinLast(uint64_t s, uint32_t v) { return (WinHash(v) + ((uint32_t)s << 6) + (uint32_t)(s >> 2) + 0x9e3779b9u) ^ (uint32_t)s; }
static void Starts()
{
    // the constants the Windows game's compiler made: 10c0310 (10), 1099580 (13), 645d00 (0 for the float 0)
    Check(WinFirst(10) == 0x8cf02ed39a1eeb58ull && ((WinFirst(10) >> 2) + (WinFirst(10) << 6) + 0x9e3779b9) == 0x5f47c09c0c7a0a8full, "a start value's first number: the Windows game's constants");
    Check((uint32_t)WinFirst(13) == 0x3ea6c361 && (uint32_t)((WinFirst(13) >> 2) + (WinFirst(13) << 6) + 0x9e3779b9) == 0x979202d1, "another first number");
    bool ok = true;
    for (uint32_t i = 0; i < 100000; i++) {
        uint32_t a = i % 40, b = i * 2654435761u, c = i % 3 ? i : 0u - i;
        ok &= Seed2(a, b) == WinLast(WinFirst(a), b) && Seed3(a, b, c) == WinLast(WinNext(WinFirst(a), b), c);
    }
    Check(ok && FloatHash(0x80000000) == WinHash(0) && FloatHash(0x3f800000) == WinHash(0x3f800000), "start values: as the Windows game's");
}
static uint32_t Seed(uint32_t i) { return i % 9 == 0 ? Before(0x7fffffff - 1 - i % 1000) : i % 9 == 1 ? Before(0x7f000001 - i % 3) : 1 + i * 2654435761u % 0x7ffffffe; }
static void Draws()
{
    bool f = true, d = true, n = true, l = true, s = true, b = true;
    for (uint32_t i = 0; i < 2000000; i++) {
        uint32_t g = Seed(i), h = g;
        b &= Before(Step(g)) == g && Step(Before(g)) == g;
        Next(g); float x = Turn(Accept(g)), y = WinFloat(h); f &= x == y && g == h && x < 1;
        double u = Wide(g), v = WinDouble(h); d &= u == v && g == h && u < 1;
        uint32_t many = i % 7 == 0 ? 0 : i % 7 == 1 ? 0u - i : i % 7 == 2 ? 0x40000000 + i % 3 - 1 : i % 7 == 3 ? 1 : i % 5000 + 1;
        Range r = { (int32_t)i - 1000, (int32_t)(i - 1000 + many - 1) };
        n &= (uint32_t)DrawInt(nullptr, &g, &r) == i - 1000 + WinInt(h, many) && g == h;
        l &= DrawLong(&g, 5, 5 + i % 62) == 5 + WinInt(h, i % 62 + 1) && g == h;
    }
    for (uint32_t i = 0; i < 3000; i++) {
        std::vector<uint64_t> p(i % 300), q;
        for (size_t k = 0; k < p.size(); k++) p[k] = k * 7 + i;
        q = p;
        uint32_t g = Seed(i), h = g;
        Shuffle((uint8_t*)p.data(), (uint8_t*)(p.data() + p.size()), 8, g); WinShuffle(q, h);
        s &= p == q && g == h;
    }
    Check(b, "the generator, back and forth"); Check(f, "a float: as the Windows game's"); Check(d, "a double: as the Windows game's");
    Check(n, "an int of a range: as the Windows game's"); Check(l, "a 64 bit number of a range"); Check(s, "a shuffle: as the Windows game's");
    Normal m = { 0, 0, 0, 0 };
    uint32_t g = 12345, h = g;
    bool ok = true;
    double sum = 0, square = 0;
    for (int i = 0; i < 100000; i++) {
        double x = DrawNormal(&m, &g, 3, 2);
        if (i % 2) ok &= g == h; else { double a, c; do { a = 2 * WinDouble(h) - 1; c = 2 * WinDouble(h) - 1; } while (a * a + c * c >= 1 || a == 0 || c == 0); ok &= g == h && (x > 3) == (a > 0); }
        sum += x; square += (x - 3) * (x - 3);
    }
    Check(ok && sum / 1e5 > 2.97 && sum / 1e5 < 3.03 && square / 1e5 > 3.9 && square / 1e5 < 4.1, "normal distribution: numbers taken, mean and spread");
}

// The animals' generator: the standard's mt19937 (its 10000th number is given there), a float of its upper 24 bits, and an int as the
// Windows game's code at fef71e has it. Each of the four kinds of place, called as the code at one of them would, on one state after the other.
static uint32_t WinInt32(std::mt19937& e, uint32_t n)
{
    uint64_t p = e() * (uint64_t)n;
    if ((uint32_t)p <= n - 1) { uint32_t t = (0u - n) % n; while (t > (uint32_t)p) p = e() * (uint64_t)n; }
    return (uint32_t)(p >> 32);
}
static void AnimalDraws()
{
    alignas(16) static uint8_t m[8192];
    Regs& r = *(Regs*)m;
    uint64_t sp = (uint64_t)(uintptr_t)m + 928 + 160;
    uint32_t* state = &At<uint32_t>(sp, 108);
    size_t seed = 0, keep = 0, turn = 0, pair[2] = { 0, 0 };
    for (size_t i = 0; i < COUNT; i++) {
        if (SITES[i].at == 0xca182c) seed = i; else if (SITES[i].at == 0xca1b38) keep = i; else if (SITES[i].at == 0xca1b5c) turn = i;
        else if (SITES[i].at == 0xe1c158) pair[0] = i; else if (SITES[i].at == 0xe1c2ec) pair[1] = i;
    }
    auto at = [&](size_t i) { r.x[30] = (uint64_t)(uintptr_t)g_code + WayAt(i) + 8; mpfever_draw_do(&r); };
    auto low = [&](int q, int k) { float f; memcpy(&f, r.q[q] + 4 * k, 4); return f; };
    std::mt19937 first;
    first.discard(9999);
    Mt one; one.Start(5489); for (int i = 0; i < 9999; i++) one.Next();
    bool ok = first() == 4123659995u && one.Next() == 4123659995u;
    for (uint32_t step = 36000; step < 36050; step++) {
        uint32_t context[11] = { 0 };
        context[10] = step;
        memset(&r, 0, sizeof(r));
        r.x[1] = (uint64_t)(uintptr_t)context; r.x[8] = 12345;
        at(seed);
        std::mt19937 e(WinLast(WinFirst(0), step));
        for (uint32_t i = 0; i < 3000; i++) {
            if (i % 3 == 0) {
                r.x[8] = Step(*state);                         // what the game's code makes of the mark
                at(keep); r.x[8]--; at(turn);
                ok &= low(1, 0) == (float)(int32_t)(e() >> 8) * 0x1p-24f;
            } else if (i % 3 == 1) {
                size_t k = pair[i & 1];
                r.x[0] = r.x[20] = (uint64_t)(uintptr_t)state;
                *state = Step(Step(*state));
                at(k);
                float x = (float)(int32_t)(e() >> 8) * 0x1p-24f, y = (float)(int32_t)(e() >> 8) * 0x1p-24f;
                ok &= low(SITES[k].to, 0) == x && low(SITES[k].to, 1) == y;
            } else {
                uint32_t n = i % 2 ? 1 + i % 40 : 0xfffffff0u - i * 1000003;
                Range a = { 0, (int32_t)(n - 1) };
                ok &= (uint32_t)DrawInt(nullptr, state, &a) == WinInt32(e, n);
            }
        }
    }
    uint32_t other = MARK, g = MARK;
    Range a = { 0, 99 };
    ok &= (uint32_t)DrawInt(nullptr, &other, &a) == WinInt(g, 100) && other == g;             // the mark elsewhere is a number as any
    Check(ok, "the animals' draws: as mt19937 on Windows");
}

// ---- Runs code with every register given, until it comes to the place left for it
struct Run { uint64_t x[31], sp, flags, at; alignas(16) uint8_t q[32][16]; uint64_t own[24]; };
static_assert(sizeof(Run) == 976, "as below");
extern "C" { __attribute__((visibility("hidden"))) void mpf_test_run(Run*); __attribute__((visibility("hidden"))) void mpf_test_out(); __attribute__((visibility("hidden"))) extern Run* mpf_test_now; }
Run* mpf_test_now;
#if defined(__APPLE__)
#define ADDR(r, n) "adrp " r ", _" #n "@PAGE\n ldr " r ", [" r ", _" #n "@PAGEOFF]\n"
#else
#define ADDR(r, n) "adrp " r ", " #n "\n ldr " r ", [" r ", :lo12:" #n "]\n"
#endif
#define XS(op, a, b) \
    op " x" #a ", x" #b ", [x17, #8*" #a "]\n"
#define ALL_X(op) XS(op, 0, 1) XS(op, 2, 3) XS(op, 4, 5) XS(op, 6, 7) XS(op, 8, 9) XS(op, 10, 11) XS(op, 12, 13) XS(op, 14, 15) XS(op, 19, 20) XS(op, 21, 22) XS(op, 23, 24) XS(op, 25, 26) XS(op, 27, 28) XS(op, 29, 30)
#define ALL_Q(op) op " {v0.16b-v3.16b}, [x16], #64\n" op " {v4.16b-v7.16b}, [x16], #64\n" op " {v8.16b-v11.16b}, [x16], #64\n" op " {v12.16b-v15.16b}, [x16], #64\n" \
    op " {v16.16b-v19.16b}, [x16], #64\n" op " {v20.16b-v23.16b}, [x16], #64\n" op " {v24.16b-v27.16b}, [x16], #64\n" op " {v28.16b-v31.16b}, [x16]\n"
__asm__(".text\n.p2align 2\n.globl " ASM_NAME(mpf_test_run) "\n" ASM_NAME(mpf_test_run) ":\n"
    "add x9, x0, #784\n stp x19, x20, [x9]\n stp x21, x22, [x9, #16]\n stp x23, x24, [x9, #32]\n stp x25, x26, [x9, #48]\n stp x27, x28, [x9, #64]\n stp x29, x30, [x9, #80]\n mov x10, sp\n str x10, [x9, #96]\n"
    "stp d8, d9, [x9, #104]\n stp d10, d11, [x9, #120]\n stp d12, d13, [x9, #136]\n stp d14, d15, [x9, #152]\n"
    "mov x17, x0\n add x16, x17, #272\n" ALL_Q("ld1") "ldr x16, [x17, #256]\n msr nzcv, x16\n ldr x16, [x17, #248]\n mov sp, x16\n" ALL_X("ldp")
    "ldr x16, [x17, #128]\n ldr x17, [x17, #264]\n br x17\n"
    ".globl " ASM_NAME(mpf_test_out) "\n" ASM_NAME(mpf_test_out) ":\n" ADDR("x17", mpf_test_now)
    "str x16, [x17, #128]\n mov x16, sp\n str x16, [x17, #248]\n" ALL_X("stp") "mrs x16, nzcv\n str x16, [x17, #256]\n add x16, x17, #272\n" ALL_Q("st1")
    "add x9, x17, #784\n ldp x19, x20, [x9]\n ldp x21, x22, [x9, #16]\n ldp x23, x24, [x9, #32]\n ldp x25, x26, [x9, #48]\n ldp x27, x28, [x9, #64]\n ldp x29, x30, [x9, #80]\n ldr x10, [x9, #96]\n mov sp, x10\n"
    "ldp d8, d9, [x9, #104]\n ldp d10, d11, [x9, #120]\n ldp d12, d13, [x9, #136]\n ldp d14, d15, [x9, #152]\n ret\n");

static uint8_t* g_mem;
static const size_t SIZE = 0x4d70000;
alignas(16) static uint8_t g_stack[16384];
static uint8_t* const SP = g_stack + 8192;
static bool Same(const Run& a, const Run& b, const Site& s, const char* what)
{
    bool ok = a.sp == b.sp && a.flags == b.flags;
    for (int i = 0; i < 31; i++) if (i != 17 && i != 18 && a.x[i] != b.x[i]) { printf("  x%d %llx, not %llx\n", i, (unsigned long long)a.x[i], (unsigned long long)b.x[i]); ok = false; }
    for (int i = 0; i < 32; i++) if (memcmp(a.q[i], b.q[i], 16)) { printf("  q%d\n", i); ok = false; }
    for (int i = 0; i < 128; i++) if (SP[-1 - i] != (uint8_t)i) { printf("  under sp %d\n", i); ok = false; break; }
    if (!ok) { printf("  %s at %#x\n", what, s.at); g_bad++; }
    return ok;
}
static Run Fresh(const Site& s)
{
    Run r;
    memset(&r, 0, sizeof(r));
    for (int i = 0; i < 31; i++) r.x[i] = 0x1111000000000000ull + (uint64_t)i;
    for (int i = 0; i < 32; i++) memset(r.q[i], 0x40 + i, 16);
    r.sp = (uint64_t)(uintptr_t)SP; r.flags = 0x60000000; r.at = (uint64_t)(uintptr_t)(g_mem + s.at);
    for (int i = 0; i < 128; i++) SP[-1 - i] = (uint8_t)i;
    return r;
}
static int g_base = -1; static uint64_t g_baseIs;
template <int N> struct Many { uint64_t v[N]; bool operator==(const Many& o) const { return !memcmp(v, o.v, sizeof(v)); } };
struct Big { uint64_t v[7]; bool operator==(const Big& o) const { return !memcmp(v, o.v, 56); } };
template <class T> static void Lists(const Site& s, int first, int end, uint32_t& kept)
{
    for (size_t n : { 2, 3, 40, 1000 }) for (uint32_t i = 0; i < 20; i++) {
        std::vector<T> v(n), w;
        for (size_t k = 0; k < n; k++) { memset(&v[k], 0, sizeof(T)); uint32_t t = (uint32_t)(k + i); memcpy(&v[k], &t, 4); }
        w = v;
        uint32_t g = Seed(i);
        kept = g;
        WinShuffle(w, g);
        Run r = Fresh(s);
        if (g_base >= 0) r.x[g_base] = g_baseIs;
        r.x[first] = (uint64_t)(uintptr_t)v.data();
        if (end >= 0) { r.x[end] = r.x[first] + n * sizeof(T); if (s.kind == MIX_A) r.x[9] = r.x[end] - sizeof(T); } else r.x[19] = r.x[first] + (n - 1) * sizeof(T);
        Run o = r;
        mpf_test_now = &r; mpf_test_run(&r);
        if (s.kind == MIX || s.kind == MIX_AT) o.x[s.is & 31] = r.x[end] - sizeof(T);
        else if (s.kind == MIX_A) { o.x[21] = 0; o.x[24] = o.x[26] = o.x[9]; } else { o.x[22] = 0; o.x[24] = o.x[s.kind == MIX_B ? 21 : 26] = o.x[19]; }
        Same(r, o, s, "a shuffle");
        if (!(v == w) || kept != g) { printf("  another order at %#x\n", s.at); g_bad++; }
    }
}
static void Place(const Site& s)
{
    alignas(16) static uint8_t there[2048];
    uint8_t* base = s.base == 31 ? SP : s.base == 29 ? SP + 1024 : there;
    uint32_t& kept = *(uint32_t*)(base + s.off);
    if (s.kind == MIX_A) return Lists<Big>(s, 20, 23, kept);
    if (s.kind == MIX_B) return Lists<uint32_t>(s, 26, -1, kept);
    if (s.kind == MIX_C) return Lists<uint32_t>(s, 27, -1, kept);
    if (s.kind == MIX || s.kind == MIX_AT) {
        int end = (int)(s.is >> 5 & 31);
        static uint32_t seed;
        uint32_t* at = &kept;
        if (s.kind == MIX_AT) { At<uint32_t*>((uint64_t)(uintptr_t)SP, (uint64_t)s.off) = &seed; at = &seed; }
        g_base = s.base < 31 ? s.base : -1; g_baseIs = (uint64_t)(uintptr_t)base;
        switch (s.is >> 10 & 0xfff) {
        case 4: Lists<uint32_t>(s, s.raw, end, *at); break;
        case 8: Lists<uint64_t>(s, s.raw, end, *at); break;
        case 24: Lists<Many<3>>(s, s.raw, end, *at); break;
        case 32: Lists<Many<4>>(s, s.raw, end, *at); break;
        default: printf("  size at %#x\n", s.at); g_bad++;
        }
        g_base = -1;
        return;
    }
    if (s.kind == WAITING || s.kind == PLACES || s.kind == ROAD) {
        size_t words = s.kind == ROAD ? 5 : 1;
        for (size_t n : { 0, 1, 2, 77, 900 }) {
            std::vector<int32_t> v(n * words), w;
            for (size_t k = 0; k < n; k++) for (size_t i = 0; i < words; i++) v[k * words + i] = i ? (int32_t)(k * 10 + i) : (int32_t)(k * 7919 % 1009);
            w = v;
            for (size_t i = 1; i < n; i++) for (size_t k = i; k && w[(k - 1) * words] > w[k * words]; k--) std::swap_ranges(&w[k * words], &w[k * words] + words, &w[(k - 1) * words]);
            uint64_t first = (uint64_t)(uintptr_t)v.data(), end = first + v.size() * 4, list[3] = { first, end, 0 };
            Run r = Fresh(s), o;
            if (s.kind == WAITING) r.x[0] = (uint64_t)(uintptr_t)list;
            if (s.kind == PLACES) { At<uint64_t>(r.sp, 88) = first; At<uint64_t>(r.sp, 96) = end; }
            if (s.kind == ROAD) { r.x[s.base] = (uint64_t)(uintptr_t)list - 8; r.x[s.raw] = end; list[1] = 7; }
            o = r;
            if (s.kind == PLACES) memset(o.q[0], 0, 16);
            mpf_test_now = &r; mpf_test_run(&r);
            Same(r, o, s, "a list");
            if (v != w || list[1] != end || (s.kind == WAITING && At<uint64_t>(r.sp, 144) != r.x[0])) { printf("  another order at %#x\n", s.at); g_bad++; }
        }
        return;
    }
    if (s.kind == LANES) {
        for (size_t n : { 2, 5, 300 }) {
            std::vector<uint32_t> records(n * 5);
            std::vector<uint64_t> v, w;                        // {index, weight}
            for (size_t k = 0; k < n; k++) records[k * 5] = (uint32_t)(k * 7919 % 100003);
            for (size_t k = 0; k < n; k++) v.push_back((uint64_t)(k + 5) << 32 | k);
            w = v;
            std::sort(w.begin(), w.end(), [&](uint64_t a, uint64_t b) { return records[(uint32_t)a * 5] < records[(uint32_t)b * 5]; });
            uint32_t g = kept = Seed((uint32_t)n);
            WinShuffle(w, g);
            uint64_t list = (uint64_t)(uintptr_t)records.data(), system[2] = { 0, (uint64_t)(uintptr_t)&list };
            Run r = Fresh(s);
            At<uint64_t>(r.sp, 128) = (uint64_t)(uintptr_t)v.data(); r.x[27] = (uint64_t)(uintptr_t)(v.data() + n); r.x[20] = r.x[27] - 8; r.x[26] = (uint64_t)(uintptr_t)system;
            Run o = r;
            o.x[22] = 0; o.x[23] = o.x[24] = o.x[20];
            mpf_test_now = &r; mpf_test_run(&r);
            Same(r, o, s, "the vehicles");
            if (v != w || kept != g) { printf("  another order at %#x\n", s.at); g_bad++; }
        }
        return;
    }
    if (IsSeed(s.kind)) {                                      // the registers as the Mac game's code has them: a number is its own hash
        auto wide = [](uint32_t v) { return (uint64_t)(int64_t)(int32_t)v; };
        static uint32_t self[11];
        auto more = [](uint64_t v) { return (v << 6) + (v >> 2) + 0x9e3779b9; };
        for (uint32_t i = 0; i < 400; i++) {
            uint32_t a = s.kind == SEED_K || s.kind == SEED_3 ? (uint32_t)s.off : i % 5 ? i * 7919 : 0u - i, b = i % 7 ? i * 104729 : 0u - 1 - i, c = i % 11 ? i : 0xffffffffu;
            uint64_t want = 0;
            uint64_t s1 = wide(a) + 0x9e3779b9, s2 = (wide(b) + more(s1)) ^ s1;
            Run r = Fresh(s);
            if (s.base >= 0 && s.base != 31) r.x[s.base] = (uint64_t)(uintptr_t)base;
            At<uint64_t>((uint64_t)(uintptr_t)base, (uint64_t)(int64_t)s.off & ~7ull) = 0;
            if (s.kind == SEED_K) { r.x[s.raw] = (uint32_t)(b + more(s1)); want = WinLast(WinFirst(a), b); }
            if (s.kind == SEED_2) { r.x[s.raw] = s1; r.x[s.state] = (uint32_t)(b + more(s1)); want = WinLast(WinFirst(a), b); }
            if (s.kind == SEED_RATE) { r.x[s.raw] = s1; want = WinNext(WinFirst(a), s.on); }      // 64 bits: a number modulo 10000 follows
            if (s.kind == SEED_PAIR) {
                static uint32_t id[2];
                self[2] = a; id[0] = b; id[1] = i * 40503;
                r.x[0] = (uint64_t)(uintptr_t)self; r.x[1] = (uint64_t)(uintptr_t)id;
                uint64_t before = WinNext(WinFirst(a), b), h = 0xcbf29ce484222325ull;
                for (int k = 0; k < 2; k++) h = (h ^ (id[1] >> 8 * k & 255)) * 0x100000001b3ull;
                want = before ^ (h + more(before));
            }
            if (s.kind == SEED_MT) { self[10] = b; r.x[19] = a; r.x[1] = (uint64_t)(uintptr_t)self; want = MARK; }
            if (s.kind == SEED_3 || s.kind == SEED_TOWN) { r.x[s.raw] = s2; r.x[s.state] = (uint32_t)(c + more(s2)); want = WinLast(WinNext(WinFirst(a), b), c); }
            if (s.kind == SEED_TOWN) At<uint64_t>((uint64_t)(uintptr_t)base, (uint64_t)(int64_t)s.off) = s1;
            if (s.kind == SEED_1) { r.x[s.raw] = i + 1; want = WinHash(i + 1) % 0x7fffffff; if (!want) want = 1; }
            if (s.kind == SEED_XY) {
                float x = i ? (float)i * 1.37f - 100 : -0.0f, y = i % 9 ? 3000 - (float)i * 2.5f : 0;
                uint32_t xs, ys;
                memcpy(r.q[s.raw], &x, 4);
                if (s.state >= 0) memcpy(r.q[s.state], &y, 4); else memcpy(&kept, &y, 4);
                x += 0; memcpy(&xs, &x, 4); memcpy(&ys, &y, 4);
                want = (uint32_t)((WinHash(xs) + 7) * (WinHash(ys) + 11) + s.on);
            }
            Run o = r;
            if (s.to >= 0) o.x[s.to] = want;
            mpf_test_now = &r; mpf_test_run(&r);
            if (!Same(r, o, s, "a start value")) return;
            if ((s.kind == SEED_1 || s.kind == SEED_MT) && kept != want) { printf("  another state at %#x\n", s.at); g_bad++; return; }
        }
        return;
    }
    if (s.kind == KEEP_2) {
        for (uint32_t i = 0; i < 400; i++) {
            uint32_t g = Seed(i), h = g;
            Run r = Fresh(s);
            r.x[s.raw] = g = Step(g); r.x[s.state] = kept = Step(g);
            Run o = r;
            WinFloat(h); o.x[s.raw] = h; WinFloat(h); o.x[s.state] = h;
            mpf_test_now = &r; mpf_test_run(&r);
            if (!Same(r, o, s, "two draws")) return;
            if (kept != h) { printf("  another state at %#x\n", s.at); g_bad++; return; }
        }
        return;
    }
    if (s.kind == CELL || s.kind == EDGE) {                    // the Windows game's order: y, x; the float, the edge
        std::vector<uint64_t> edges(5000);
        for (size_t k = 0; k < edges.size(); k++) edges[k] = k * 0x100000007ull;
        for (uint32_t i = 0; i < 400; i++) {
            uint32_t g = Seed(i), h = g;
            Run r = Fresh(s);
            Range x = { s.kind == CELL ? -(int32_t)i : 0, (int32_t)(i * 11) }, y = { 7, 7 + (int32_t)i };
            r.x[0] = r.x[2] = (uint64_t)(uintptr_t)&x; r.x[1] = (uint64_t)(uintptr_t)&g;
            if (s.kind == CELL) At<Range>(r.sp, 0x338) = y; else { At<uint64_t>(r.sp, 216) = (uint64_t)(uintptr_t)edges.data(); r.x[21] = r.x[1]; }
            Run o = r;
            uint32_t want = 0;
            if (s.kind == CELL) { o.x[0] = 7 + WinInt(h, i + 1); want = (uint32_t)x.from + WinInt(h, i * 12 + 1); }
            else { WinFloat(h); o.x[25] = h; o.x[0] = WinInt(h, i * 11 + 1); o.x[23] = edges[o.x[0]]; }
            mpf_test_now = &r; mpf_test_run(&r);
            if (!Same(r, o, s, "two draws of one call")) return;
            if (g != h || (s.kind == CELL && At<uint32_t>(r.sp, 192) != want)) { printf("  another number or state at %#x\n", s.at); g_bad++; return; }
        }
        return;
    }
    for (uint32_t i = 0; i < 400; i++) {
        uint32_t g = Seed(i), h = g, first = 0;
        if (s.kind == SWAP_2) { WinFloat(g); first = h; h = g; }
        for (int k = 0; k < (s.kind == WIDE || s.kind == PAIR ? 2 : 1); k++) g = Step(g);      // as the game's code before it did
        Run r = Fresh(s);
        if (s.base >= 0 && s.base != 31) r.x[s.base] = (uint64_t)(uintptr_t)base;
        kept = s.base >= 0 ? g : 7;
        if (s.state >= 0) r.x[s.state] = g;
        if (s.raw >= 0) r.x[s.raw] = g - 1;
        Run o = r;
        if (s.kind == TURN) { while (g - 1 > 0x7effffff) g = Step(g); r.x[s.raw] = o.x[s.raw] = g - 1; }      // KEEP was there
        mpf_test_now = &r; mpf_test_run(&r);
        uint8_t* to = s.to >= 0 ? o.q[s.to] : nullptr;
        if (to) memset(to, 0, 16);
        if (s.kind == WIDE) { double d = WinDouble(h); memcpy(to, &d, 8); }
        else if (s.kind == SWAP_1) { WinFloat(h); uint32_t later = h; float f = WinFloat(later); memcpy(to, &f, 4); }
        else if (s.kind == SWAP_2) { float f = WinFloat(first); WinFloat(h); memcpy(to, &f, 4); }
        else { float f = WinFloat(h); if (to) memcpy(to, &f, 4); if (s.kind == PAIR) { f = WinFloat(h); memcpy(to + 4, &f, 4); } }
        if (s.state >= 0) o.x[s.state] = h;
        if (s.raw >= 0) o.x[s.raw] = h - 1;
        if (!Same(r, o, s, "a draw")) return;
        if (kept != (s.base >= 0 ? h : 7)) { printf("  another state at %#x\n", s.at); g_bad++; return; }
    }
}
int main()
{
    Draws(); Starts();
    g_mem = (uint8_t*)mmap(nullptr, SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (g_mem == (uint8_t*)MAP_FAILED) return 2;
    GameImage g;
    memset(&g, 0, sizeof(g));
    g.base = g_mem; g.size = SIZE; g.text = g_mem; g.textSize = SIZE;
    auto lay = [&] { for (const Whole1& w : WHOLE) memset(g_mem + w.at, 0x5a, w.size); for (const Site& s : SITES) memcpy(g_mem + s.at, &s.is, 4); };
    auto same = [&] {
        for (const Whole1& w : WHOLE) for (uint32_t i = 0; i < w.size; i++) if (g_mem[w.at + i] != 0x5a) return false;
        for (const Site& s : SITES) if (memcmp(g_mem + s.at, &s.is, 4)) return false;
        return true;
    };
    auto run = [&] { g_said[0] = 0; g_patches = 0; FixDraws(g, Say); };
    std::vector<uint32_t> at;
    for (const Site& s : SITES) at.push_back(s.at);
    std::sort(at.begin(), at.end());
    Check(std::adjacent_find(at.begin(), at.end()) == at.end(), "every place once");
    for (size_t i = 0; i < COUNT; i++) {
        lay(); uint32_t other = SITES[i].is ^ 1; memcpy(g_mem + SITES[i].at, &other, 4); run();
        if (!strstr(g_said, "NOT fixed: the code there is another")) Check(false, "one other word");
        memcpy(g_mem + SITES[i].at, &SITES[i].is, 4);
        if (!same()) Check(false, "one other word: nothing changed");
    }
    Check(true, "one other word: nothing changed");
    lay(); run();
    int patches = g_patches;
    Check(strstr(g_said, "roads in order") && patches == (int)COUNT + 4, "every place changed");
    for (int k = 0; k < patches; k++) { lay(); g_refuse = k; run(); g_refuse = -1; if (!same() || !strstr(g_said, "the system refused")) Check(false, "refused by the system"); }
    Check(true, "refused by the system: everything as it was");
    setenv("MPFEVER_NODRAWS", "1", 1); lay(); run(); unsetenv("MPFEVER_NODRAWS");
    Check(same() && strstr(g_said, "off (MPFEVER_NODRAWS)"), "switched off: nothing changed");
    setenv("MPFEVER_NOSEEDS", "1", 1); lay(); run(); unsetenv("MPFEVER_NOSEEDS");
    bool left = strstr(g_said, "start values off") != nullptr;
    for (const Site& s : SITES) left &= (memcmp(g_mem + s.at, &s.is, 4) == 0) == IsSeed(s.kind);
    Check(left, "start values switched off: only the draws changed");
    lay(); run();
    // where each place goes on: the way out, a branch to a jump. Only the right one is there: another is no instruction.
    uint32_t land[4] = { 0x58000051, 0xd61f0220 };             // ldr x17,#8 ; br x17
    uint64_t to = (uint64_t)(uintptr_t)&mpf_test_out;
    memcpy(land + 2, &to, 8); memcpy(g_mem + 0x1000000, land, 16);
    for (const Site& s : SITES) {
        uint32_t a = After(s), was, b = Branch(a, 0x1000000, 0x14000000);
        memcpy(&was, g_mem + a, 4); memcpy(g_mem + a, &b, 4);
        mprotect(g_mem, SIZE, PROT_READ | PROT_EXEC);
        for (uint32_t c : { s.at, a, (uint32_t)0x1000000, WHOLE[0].at, WHOLE[1].at, WHOLE[2].at, WHOLE[3].at }) __builtin___clear_cache((char*)g_mem + c, (char*)g_mem + c + 1024);
        Place(s);
        mprotect(g_mem, SIZE, PROT_READ | PROT_WRITE);
        memcpy(g_mem + a, &was, 4);
    }
    AnimalDraws();
    Check(!g_bad, "every place run: the number, the generator's state, the other registers and the stack");
    mprotect(g_mem, SIZE, PROT_READ | PROT_EXEC);
    __builtin___clear_cache((char*)g_mem + WHOLE[2].at, (char*)g_mem + WHOLE[2].at + 16);
    uint32_t a = 99, b = 99;
    Range r = { -5, 5 };
    Normal m = { 0, 0, 0, 0 }, n = m;
    bool ok = ((int32_t(*)(void*, uint32_t*, const Range*))(g_mem + WHOLE[0].at))(nullptr, &a, &r) == DrawInt(nullptr, &b, &r) && a == b
        && ((uint64_t(*)(uint32_t*, uint64_t, uint64_t))(g_mem + WHOLE[1].at))(&a, 0, 61) == DrawLong(&b, 0, 61) && a == b
        && ((double(*)(Normal*, uint32_t*, double, double))(g_mem + WHOLE[2].at))(&m, &a, 1, 2) == DrawNormal(&n, &b, 1, 2) && a == b && m.kept == n.kept;
    mprotect(g_mem, SIZE, PROT_READ | PROT_WRITE);
    Check(ok, "the functions replaced");
    lay(); g.textSize = 0x1000; run();
    Check(same() && strstr(g_said, "outside the code"), "a program too small: nothing read or changed");
    printf(g_bad ? "FAILED\n" : "all passed\n");
    return g_bad != 0;
}
#else
int main() { printf("ok   ARM64 only\n"); return 0; }
#endif
