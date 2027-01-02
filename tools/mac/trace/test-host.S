// A stand-in for the game: the three functions trace.c hooks, at the game's addresses, with the game's first instructions.
// Each returns a sum of everything it was given, so that a register the hook damages shows.
#ifndef PAD
#define PAD 0
#endif
.section __TEXT,__places,regular,pure_instructions
.p2align 14
.globl _places
_places:
.space PAD
.macro SUM
    add x9, x0, x1, lsl #1
    add x9, x9, x2, lsl #2
    add x9, x9, x3, lsl #3
    add x9, x9, x4, lsl #4
    add x9, x9, x5, lsl #5
    add x9, x9, x6, lsl #6
    add x9, x9, x7, lsl #7
    add x9, x9, x8, lsl #8
    fmov x10, d0
    add x9, x9, x10
    fmov x10, d7
    add x0, x9, x10, lsl #1
.endm
.macro BIG
    stp x28, x27, [sp, #-0x60]!
    stp x26, x25, [sp, #0x10]
    stp x24, x23, [sp, #0x20]
    stp x22, x21, [sp, #0x30]
    stp x20, x19, [sp, #0x40]
    stp x29, x30, [sp, #0x50]
    add x29, sp, #0x50
    mov x28, #0
    mov x21, #0
    SUM
    ldp x29, x30, [sp, #0x50]
    ldp x20, x19, [sp, #0x40]
    ldp x22, x21, [sp, #0x30]
    ldp x24, x23, [sp, #0x20]
    ldp x26, x25, [sp, #0x10]
    ldp x28, x27, [sp], #0x60
    ret
.endm
.globl _add
_add:
    BIG
.org PAD + 0x100bb100c - 0x100baee88
.globl _swap
_swap:
    sub sp, sp, #0x50
    stp x24, x23, [sp, #0x10]
    stp x22, x21, [sp, #0x20]
    stp x20, x19, [sp, #0x30]
    stp x29, x30, [sp, #0x40]
    add x29, sp, #0x40
    mov x19, #0
    SUM
    ldp x29, x30, [sp, #0x40]
    ldp x20, x19, [sp, #0x30]
    ldp x22, x21, [sp, #0x20]
    ldp x24, x23, [sp, #0x10]
    add sp, sp, #0x50
    ret
.org PAD + 0x100bb4f54 - 0x100baee88
.globl _apply
_apply:
    BIG

// u64 call(fn, u64 x[9], double d[2])
.text
.p2align 2
.globl _call
_call:
    stp x29, x30, [sp, #-0x10]!
    mov x29, sp
    mov x16, x0
    mov x17, x1
    ldp d0, d7, [x2]
    ldp x0, x1, [x17]
    ldp x2, x3, [x17, #0x10]
    ldp x4, x5, [x17, #0x20]
    ldp x6, x7, [x17, #0x30]
    ldr x8, [x17, #0x40]
    mov x15, x16
    blr x15
    ldp x29, x30, [sp], #0x10
    ret
