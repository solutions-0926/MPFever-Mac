// memmove for the build with clang-cl: it may turn a copy loop into this call, and the module links without a C runtime.
// (MSVC does not need it; build.bat leaves this file out.)
typedef unsigned long long size_type;
extern "C" void* memmove(void* d, const void* s, size_type n)
{
    volatile unsigned char* a = (volatile unsigned char*)d;
    const volatile unsigned char* b = (const volatile unsigned char*)s;
    if (a < b) for (size_type i = 0; i < n; i++) a[i] = b[i];
    else while (n--) a[n] = b[n];
    return d;
}
