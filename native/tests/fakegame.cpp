// Stands in for the game in the tests of the native modules: a program that takes its mathematics from the system's library, as
// the game does. It prints one hash per function over the same inputs everywhere: Windows (winhttp.dll in its import table),
// Linux and macOS (libmpfever preloaded). NOT the game: it proves that the module loads, wakes up and replaces the functions,
// and that every platform computes the same bits; it proves nothing about Transport Fever 3.
//   fakegame            the hashes, then the module's own words (Unix)
//   fakegame --wait     and stays 1.5 s (the Windows module writes its log from a thread)
#include <stdio.h>
#include <string.h>
#if defined(_WIN32)
#include <windows.h>
#include <winhttp.h>
#else
#include <dlfcn.h>
#include <sys/mman.h>
#include <unistd.h>
#endif
typedef unsigned long long u64;
#if defined(_WIN32)
// The Windows module reads a few places of the engine before it compares them with what it knows (PatchScriptPool): the image has
// to be as large as the game's.
__declspec(dllexport) char asLargeAsTheGame[96 << 20];
#endif

#define ONE(X) X(sin) X(cos) X(tan) X(asin) X(acos) X(atan) X(sinh) X(cosh) X(tanh) X(exp) X(exp2) X(log) X(log2) X(log10)
#define ONEF(X) X(sinf) X(cosf) X(tanf) X(asinf) X(acosf) X(atanf) X(tanhf) X(expf) X(exp2f) X(logf) X(log2f) X(log10f)
#define TWO(X) X(atan2) X(pow)
#define TWOF(X) X(atan2f) X(powf)
extern "C" {
#define D(n) double n(double);
ONE(D)
#undef D
#define D(n) float n(float);
ONEF(D)
#undef D
#define D(n) double n(double, double);
TWO(D)
#undef D
#define D(n) float n(float, float);
TWOF(D)
#undef D
}

#if !defined(_WIN32)
// places for the signature test: one that is there once, one twice (never run)
#if defined(__APPLE__)
__asm__(".section __TEXT,__text\n");
#else
__asm__(".text\n");
#endif
__asm__(".byte 0xd6,0x4d,0x50,0x46,0x01,0x4f,0x4e,0x43,0x45,0x91,0x5a,0x33\n"
        ".byte 0xd6,0x4d,0x50,0x46,0x02,0x54,0x57,0x4f,0x58,0x91,0x5a,0x34\n"
        ".byte 0xd6,0x4d,0x50,0x46,0x02,0x54,0x57,0x4f,0x58,0x91,0x5a,0x34\n");
#endif

static u64 seed;
static u64 Next() { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return seed; }
static double Bits(u64 u) { double d; memcpy(&d, &u, 8); return d; }
// a few sizes a game uses, then any number at all (subnormals, infinities, NaN)
static double In(int i)
{
    u64 r = Next();
    double u = (double)(r >> 11) / 9007199254740992.0;       // [0, 1)
    switch (i & 7) {
    case 0: return u * 2 - 1;
    case 1: return u * 20 - 10;
    case 2: return u * 2000 - 1000;
    case 3: return u;
    case 4: return u * 1e6;
    case 5: return u * 1e-6;
    case 6: return (double)(int)(u * 200) / 4 - 25;           // exact values
    default: return Bits(r);
    }
}
static u64 h;
static void Eat(double r)
{
    u64 b; memcpy(&b, &r, 8);
    if (r != r) b = 0x7ff8000000000000ULL;                    // (a NaN's sign and payload differ from processor to processor)
    for (int i = 0; i < 8; i++) { h ^= b & 255; h *= 1099511628211ULL; b >>= 8; }
}
static void Begin(const char* n) { h = 14695981039346656037ULL; seed = 88172645463325252ULL; for (; *n; n++) seed = seed * 31 + (unsigned char)*n; }
static void End(const char* n) { printf("%-7s %016llx\n", n, h); }
enum { N = 60000 };

#if !defined(_WIN32)
// --seed: macOS on ARM64, the module's change of Lua's seed (platform_macos.cpp) on a piece of memory laid out as the game's code there
static int Seed()
{
    int (*f)(const unsigned char*, size_t) = (int (*)(const unsigned char*, size_t))dlsym(RTLD_DEFAULT, "mpfever_test_luaseed");
    if (!f) { printf("seed: not in this module\n"); return 0; }
    const size_t size = 0x3f90000, at = 0x3f833fc;
    unsigned char* m = (unsigned char*)mmap(0, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (m == (unsigned char*)MAP_FAILED) return 1;
    unsigned w[3] = { 0x52800401u, 0x94000113u, 0xb9012260u };
    memcpy(m + at - 4, w, 12);
    int other = f(m, size);                                    // another distance of the call: another build
    bool same = !memcmp(m + at - 4, w, 12);
    w[1] = 0x94000112u;
    memcpy(m + at - 4, w, 12);
    int shortOne = f(m, at), done = f(m, size), again = f(m, size);
    unsigned now[3]; memcpy(now, m + at - 4, 12);
    printf("seed: other %d %s, short %d, done %d %s, again %d\n", other, same ? "unchanged" : "CHANGED", shortOne, done,
        now[0] == w[0] && now[1] == 0x5288ca00u && now[2] == w[2] ? "right" : "WRONG", again);
    return 0;
}
#endif

int main(int argc, char** argv)
{
#if !defined(_WIN32)
    if (argc > 1 && !strcmp(argv[1], "--seed")) return Seed();
#endif
#define R(n) { double (*volatile f)(double) = n; Begin(#n); for (int i = 0; i < N; i++) Eat(f(In(i))); End(#n); }
    ONE(R)
#undef R
#define R(n) { float (*volatile f)(float) = n; Begin(#n); for (int i = 0; i < N; i++) Eat(f((float)In(i))); End(#n); }
    ONEF(R)
#undef R
#define R(n) { double (*volatile f)(double, double) = n; Begin(#n); for (int i = 0; i < N; i++) { double a = In(i), b = In(i >> 3); Eat(f(a, b)); } End(#n); }
    TWO(R)
#undef R
#define R(n) { float (*volatile f)(float, float) = n; Begin(#n); for (int i = 0; i < N; i++) { float a = (float)In(i), b = (float)In(i >> 3); Eat(f(a, b)); } End(#n); }
    TWOF(R)
#undef R
    // (sin and cos of one angle: the compiler may ask for both at once, by another function)
    Begin("sincos");
    for (int i = 0; i < N; i++) { volatile double x = In(i); double a = x; Eat(sin(a)); Eat(cos(a)); }
    End("sincos");
    fflush(stdout);
#if defined(_WIN32)
    HINTERNET s = WinHttpOpen(L"MPFever test", WINHTTP_ACCESS_TYPE_NO_PROXY, 0, 0, 0);     // through the module to the system's
    fprintf(stderr, "WinHttpOpen: %s (error %lu)\n", s ? "ok" : "FAILED", s ? 0 : GetLastError());
    if (s) WinHttpCloseHandle(s);
    if (argc > 1 && !strcmp(argv[1], "--wait")) Sleep(1500);
#else
    const char* (*st)() = (const char* (*)())dlsym(RTLD_DEFAULT, "mpfever_status");
    fprintf(stderr, "%s", st ? st() : "libmpfever is not loaded\n");
    if (argc > 1 && !strcmp(argv[1], "--wait")) usleep(1500000);
#endif
    return 0;
}
