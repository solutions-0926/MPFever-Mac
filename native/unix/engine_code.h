// For the files that change the game's code (engine_fixes.cpp, engine_draws.cpp), ARM64 only: a place of the game's code goes on in one
// of ours with every register as it is there, and back.
#pragma once
#include <stdint.h>
#include <string.h>

#if defined(__aarch64__) || defined(__arm64__)
// The registers of the game's code at a place taken over; the handler does what the four instructions there did, and says in pc
// where the code goes on. The register the way back is taken in is one the code sets anew before it reads it.
struct Regs { uint64_t x[31], pc, flags, none; uint8_t q[32][16]; };
static_assert(sizeof(Regs) == 784, "as the code below lays them out");

// Both ways the 128 bytes under sp are the function's own on Apple's systems: left alone.
#if defined(__APPLE__)
#define ASM_NAME(n) "_" #n
#else
#define ASM_NAME(n) #n
#endif
#define SAVE_ALL \
    "sub sp, sp, #928\n" \
    "stp x0, x1, [sp]\n stp x2, x3, [sp, #16]\n stp x4, x5, [sp, #32]\n stp x6, x7, [sp, #48]\n stp x8, x9, [sp, #64]\n" \
    "stp x10, x11, [sp, #80]\n stp x12, x13, [sp, #96]\n stp x14, x15, [sp, #112]\n stp x16, x17, [sp, #128]\n stp x18, x19, [sp, #144]\n" \
    "stp x20, x21, [sp, #160]\n stp x22, x23, [sp, #176]\n stp x24, x25, [sp, #192]\n stp x26, x27, [sp, #208]\n stp x28, x29, [sp, #224]\n" \
    "str x30, [sp, #240]\n mrs x0, nzcv\n str x0, [sp, #256]\n" \
    "add x0, sp, #272\n st1 {v0.16b-v3.16b}, [x0], #64\n st1 {v4.16b-v7.16b}, [x0], #64\n st1 {v8.16b-v11.16b}, [x0], #64\n st1 {v12.16b-v15.16b}, [x0], #64\n" \
    "st1 {v16.16b-v19.16b}, [x0], #64\n st1 {v20.16b-v23.16b}, [x0], #64\n st1 {v24.16b-v27.16b}, [x0], #64\n st1 {v28.16b-v31.16b}, [x0]\n"
#define LOAD_ALL \
    "add x0, sp, #272\n ld1 {v0.16b-v3.16b}, [x0], #64\n ld1 {v4.16b-v7.16b}, [x0], #64\n ld1 {v8.16b-v11.16b}, [x0], #64\n ld1 {v12.16b-v15.16b}, [x0], #64\n" \
    "ld1 {v16.16b-v19.16b}, [x0], #64\n ld1 {v20.16b-v23.16b}, [x0], #64\n ld1 {v24.16b-v27.16b}, [x0], #64\n ld1 {v28.16b-v31.16b}, [x0]\n" \
    "ldr x0, [sp, #256]\n msr nzcv, x0\n ldr x30, [sp, #240]\n" \
    "ldp x28, x29, [sp, #224]\n ldp x26, x27, [sp, #208]\n ldp x24, x25, [sp, #192]\n ldp x22, x23, [sp, #176]\n ldp x20, x21, [sp, #160]\n" \
    "ldr x19, [sp, #152]\n ldp x16, x17, [sp, #128]\n ldp x14, x15, [sp, #112]\n ldp x12, x13, [sp, #96]\n ldp x10, x11, [sp, #80]\n" \
    "ldp x8, x9, [sp, #64]\n ldp x6, x7, [sp, #48]\n ldp x4, x5, [sp, #32]\n ldp x2, x3, [sp, #16]\n ldp x0, x1, [sp]\n"
#define TAKEN(name, handler, back) \
    extern "C" __attribute__((visibility("hidden"), used)) void handler(Regs*); \
    extern "C" __attribute__((visibility("hidden"))) void name(); \
    __asm__(".text\n.p2align 2\n.globl " ASM_NAME(name) "\n" ASM_NAME(name) ":\n" SAVE_ALL "mov x0, sp\n bl " ASM_NAME(handler) "\n" LOAD_ALL \
        "ldr " back ", [sp, #248]\n add sp, sp, #928\n br " back "\n")
static uint8_t* StackOf(Regs* r) { return (uint8_t*)r + 928; }
template <class T> static T& At(uint64_t p, uint64_t o = 0) { return *(T*)(uintptr_t)(p + o); }
#endif
