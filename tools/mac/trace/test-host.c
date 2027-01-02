#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
typedef unsigned long u64;
extern u64 add(void), swap(void), apply(void), call(void* f, const u64* x, const double* d);
static char g_command[0x1000];
static int g_wrong;

static void* work(void* number)
{
    u64 n = (u64)number;
    u64 list[3] = { 0x1000, 0x1000 + 2 * 0x38, 0 }, entry[7] = { (u64)g_command, 0x2000, 0x2030, 0 }, done[4] = { 0, 0, 0, 1 }, context[4] = { 0, 0, 0, 0xe000 };
    u64 holder = (u64)list;
    void* f[3] = { (void*)add, (void*)swap, (void*)apply };
    for (int i = 0; i < 3000; i++) for (int k = 0; k < 3; k++) {
        u64 x[9] = { k == 2 ? (u64)context : (u64)&holder, k == 1 ? (u64)list : (u64)entry, (u64)done, n + 3, n + 4, n + 5, n + 6, n + 7, n + 8 };
        double d[2] = { 1.5 + i, 2.5 + (double)n };
        u64 b0, b7; memcpy(&b0, d, 8); memcpy(&b7, d + 1, 8);
        u64 want = b0 + (b7 << 1);
        for (int j = 0; j < 9; j++) want += x[j] << j;
        if (call(f[k], x, d) != want) __atomic_add_fetch(&g_wrong, 1, __ATOMIC_RELAXED);
        if (i % 500 == 0) usleep(1000);
    }
    return 0;
}

int main(void)
{
    *(unsigned*)(g_command + 0x958) = 53;
    pthread_t t[4];
    for (u64 i = 0; i < 4; i++) pthread_create(&t[i], 0, work, (void*)i);
    for (int i = 0; i < 4; i++) pthread_join(t[i], 0);
    usleep(3000000);
    printf("host sees %s\n", getenv("VK_DRIVER_FILES") ? getenv("VK_DRIVER_FILES") : "no driver");
    printf("wrong results: %d\n", g_wrong);
    return g_wrong ? 1 : 0;
}
