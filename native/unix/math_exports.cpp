// The C library's mathematical functions, computed by MPFever's own code (../mpf_math.cpp) in the game of a session.
//
// The same reason as on Windows (PatchMath in mpfever_native.cpp): the last digits of pow, exp, sin... depend on the C library's
// version, and with glibc on the processor too (it picks versions with fused multiply-add where the processor has them). Here the
// system's loader does the work, by names: on Linux the symbols of a preloaded library come first; on macOS dyld replaces the
// calls listed in __DATA,__interpose. In any other process each call goes on to the system's function.
// What a program has inlined or linked statically is out of reach: this narrows the differences, it does not prove there are none.
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dlfcn.h>
#include <stdlib.h>

#define F1(T) (T x)
#define ONE(X) \
    X(double, sin) X(double, cos) X(double, tan) X(double, asin) X(double, acos) X(double, atan) X(double, sinh) X(double, cosh) X(double, tanh) \
    X(double, exp) X(double, exp2) X(double, log) X(double, log2) X(double, log10) \
    X(float, sinf) X(float, cosf) X(float, tanf) X(float, asinf) X(float, acosf) X(float, atanf) X(float, tanhf) \
    X(float, expf) X(float, exp2f) X(float, logf) X(float, log2f) X(float, log10f)
#define TWO(X) X(double, atan2) X(double, pow) X(float, atan2f) X(float, powf)

#define DECL1(T, n) extern "C" T mpf_##n(T);
#define DECL2(T, n) extern "C" T mpf_##n(T, T);
ONE(DECL1) TWO(DECL2)

bool SessionOn();
bool MathOn()
{
    static int on = -1;
    if (on < 0) { const char* v = getenv("MPFEVER_MATH"); on = SessionOn() && !(v && v[0] == '0') ? 1 : 0; }
    return on == 1;
}

#define COUNT(T, n) +1
int g_mathNames = 0 ONE(COUNT) TWO(COUNT) + 2;      // (and sincos, sincosf)

#if defined(__APPLE__)
// (a call from this library itself is not replaced: it reaches the system's function)
#define NAME(n) mine_##n
#define NEXT1(T, n) extern "C" T n(T); static inline T Next_##n(T x) { return n(x); }
#define NEXT2(T, n) extern "C" T n(T, T); static inline T Next_##n(T x, T y) { return n(x, y); }
#define PUT static
#define REPLACE(n, orig) __attribute__((used, section("__DATA,__interpose"))) static const struct { const void* mine; const void* theirs; } put_##n = { (const void*)&NAME(n), (const void*)&orig };
#else
#if defined(__x86_64__)
__asm__(".symver dlsym,dlsym@GLIBC_2.2.5");         // (see platform_linux.cpp)
#endif
#define NAME(n) n
#define NEXT1(T, n) static inline T Next_##n(T x) { typedef T (*F)(T); static F f = (F)dlsym(RTLD_NEXT, #n); return f ? f(x) : mpf_##n(x); }
#define NEXT2(T, n) static inline T Next_##n(T x, T y) { typedef T (*F)(T, T); static F f = (F)dlsym(RTLD_NEXT, #n); return f ? f(x, y) : mpf_##n(x, y); }
#define PUT extern "C" __attribute__((visibility("default")))
#define REPLACE(n, orig)
#endif

#define DEF1(T, n) NEXT1(T, n) PUT T NAME(n)(T x) { return MathOn() ? mpf_##n(x) : Next_##n(x); } REPLACE(n, n)
#define DEF2(T, n) NEXT2(T, n) PUT T NAME(n)(T x, T y) { return MathOn() ? mpf_##n(x, y) : Next_##n(x, y); } REPLACE(n, n)
ONE(DEF1) TWO(DEF2)

// sin and cos of one angle: compilers join the two calls into one of another name.
#if defined(__APPLE__)
struct Pair { double s, c; };
struct Pairf { float s, c; };
extern "C" Pair __sincos_stret(double);
extern "C" Pairf __sincosf_stret(float);
static Pair mine_sincos(double x) { if (!MathOn()) return __sincos_stret(x); Pair p = { mpf_sin(x), mpf_cos(x) }; return p; }
static Pairf mine_sincosf(float x) { if (!MathOn()) return __sincosf_stret(x); Pairf p = { mpf_sinf(x), mpf_cosf(x) }; return p; }
REPLACE(sincos, __sincos_stret)
REPLACE(sincosf, __sincosf_stret)
#else
#define PAIR(T, n, S, C) PUT void n(T x, T* s, T* c) { \
    typedef void (*F)(T, T*, T*); \
    if (!MathOn()) { static F f = (F)dlsym(RTLD_NEXT, #n); if (f) { f(x, s, c); return; } } \
    *s = mpf_##S(x); *c = mpf_##C(x); }
PAIR(double, sincos, sin, cos)
PAIR(float, sincosf, sinf, cosf)
#endif
