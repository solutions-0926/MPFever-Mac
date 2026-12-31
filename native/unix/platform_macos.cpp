// macOS: the program's Mach-O image as dyld has it, and the one place of the engine known in a Mac build (PlatformPlaces).
#include "lua_hook.h"
#include "steam.h"
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>
#include <mach-o/loader.h>
#include <libkern/OSCacheControl.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

bool PlatformGameImage(GameImage* g)
{
    memset(g, 0, sizeof(*g));
    const struct mach_header_64* h = nullptr;
    for (uint32_t i = 0; i < _dyld_image_count(); i++) {      // (with DYLD_INSERT_LIBRARIES the program is not always image 0)
        const struct mach_header_64* m = (const struct mach_header_64*)_dyld_get_image_header(i);
        if (m && m->magic == MH_MAGIC_64 && m->filetype == MH_EXECUTE) { h = m; strlcpy(g->path, _dyld_get_image_name(i), sizeof(g->path)); break; }
    }
    if (!h) return false;
    g->base = (const uint8_t*)h;
    unsigned long size = 0;
    g->text = getsectiondata(h, "__TEXT", "__text", &size);
    g->textSize = g->text ? size : 0;
    const uint8_t* at = (const uint8_t*)(h + 1);
    uint64_t from = 0, to = 0;
    for (uint32_t i = 0; i < h->ncmds; i++) {
        const struct load_command* c = (const struct load_command*)at;
        if (c->cmd == LC_SEGMENT_64) {
            const struct segment_command_64* s = (const struct segment_command_64*)at;
            // (the image's own addresses begin at __TEXT, which is where the header lies)
            if (!strcmp(s->segname, "__TEXT")) from = s->vmaddr;
            if (s->vmaddr + s->vmsize > to) to = s->vmaddr + s->vmsize;
        }
        if (c->cmd == LC_UUID) {
            static const char hex[] = "0123456789abcdef";
            const uint8_t* u = ((const struct uuid_command*)c)->uuid;
            for (int k = 0; k < 16; k++) { g->id[2 * k] = hex[u[k] >> 4]; g->id[2 * k + 1] = hex[u[k] & 15]; }
        }
        at += c->cmdsize;
    }
    g->size = (size_t)(to - from);
    return g->textSize != 0;
}

int PlatformPatch(void* at, const uint32_t* words, size_t count)
{
    uintptr_t page = (uintptr_t)getpagesize(), from = (uintptr_t)at & ~(page - 1), to = ((uintptr_t)at + count * 4 + page - 1) & ~(page - 1);
    int r = mach_vm_protect(mach_task_self(), from, to - from, 0, VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY);
    if (r) return r;
    memcpy(at, words, count * 4);
    r = mach_vm_protect(mach_task_self(), from, to - from, 0, VM_PROT_READ | VM_PROT_EXECUTE);
    sys_icache_invalidate(at, count * 4);
    return r;
}

// The program's pointers to other libraries' functions lie in its sections __got, __auth_got and __la_symbol_ptr, filled by dyld: the
// one that holds SteamAPI_Shutdown gets our function. Told by its value; a program that does not call it has none.
void* PlatformHookSteamShutdown(void* library, void* ours)
{
    void* original = dlsym(library, "SteamAPI_Shutdown");
    if (!original) return nullptr;
    const struct mach_header_64* h = nullptr;
    intptr_t slide = 0;
    for (uint32_t i = 0; i < _dyld_image_count() && !h; i++) {
        const struct mach_header_64* m = (const struct mach_header_64*)_dyld_get_image_header(i);
        if (m && m->magic == MH_MAGIC_64 && m->filetype == MH_EXECUTE) { h = m; slide = _dyld_get_image_vmaddr_slide(i); }
    }
    if (!h) return nullptr;
    int done = 0;
    const uint8_t* at = (const uint8_t*)(h + 1);
    for (uint32_t i = 0; i < h->ncmds; i++, at += ((const struct load_command*)at)->cmdsize) {
        if (((const struct load_command*)at)->cmd != LC_SEGMENT_64) continue;
        const struct segment_command_64* s = (const struct segment_command_64*)at;
        const struct section_64* c = (const struct section_64*)(s + 1);
        for (uint32_t k = 0; k < s->nsects; k++, c++) {
            uint32_t type = c->flags & SECTION_TYPE;
            if (type != S_NON_LAZY_SYMBOL_POINTERS && type != S_LAZY_SYMBOL_POINTERS) continue;
            void** p = (void**)((intptr_t)c->addr + slide);
            for (uint64_t n = 0; n < c->size / sizeof(void*); n++) {
                if (p[n] != original) continue;
                uintptr_t page = (uintptr_t)getpagesize(), from = (uintptr_t)&p[n] & ~(page - 1);
                bool locked = (s->flags & SG_READ_ONLY) != 0;        // (__DATA_CONST: dyld closed it after filling it)
                if (locked && mach_vm_protect(mach_task_self(), from, page, 0, VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY)) continue;
                __atomic_store_n(&p[n], ours, __ATOMIC_SEQ_CST);
                if (locked) mach_vm_protect(mach_task_self(), from, page, 0, VM_PROT_READ);
                done++;
            }
        }
    }
    return done ? original : nullptr;
}

const char* PlatformName()
{
#if defined(__arm64__) || defined(__aarch64__)
    return "macos-arm64";
#else
    return "macos-x64";
#endif
}

#if defined(__arm64__) || defined(__aarch64__)
// Lua's string hash seed (lua_newstate): the time and memory addresses, so every game goes through its tables in another order; the
// Windows module makes it constant too (PatchLuaSeed). Game build 26129055 for Apple Silicon. The place was found in that file and
// patched in the running game on macOS 26.3.1 by the probes of this repository's branch mac-wine-support (mac/native/PORTING.md):
// "bl luaS_hash" becomes "movz w0,#0x4650". The three instructions are compared first, the call's distance with them: another build
// does not have them there, and is left alone.
static const size_t SEED_AT = 0x3f833fc;
static const uint32_t SEED_WORDS[3] = { 0x52800401u /* mov w1,#0x20 */, 0x94000112u /* bl luaS_hash */, 0xb9012260u /* str w0,[x19,#0x120] */ };
static const uint32_t SEED_CONST = 0x5288ca00u;

// 1: done, 0: not this build, -1: macOS refused the change (then nothing is changed)
static int LuaSeed(const uint8_t* base, const uint8_t* text, size_t size)
{
    const uint8_t* p = base + SEED_AT;
    if (p - 4 < text || p + 8 > text + size) return 0;
    if (memcmp(p - 4, SEED_WORDS, sizeof(SEED_WORDS))) return 0;
    mach_vm_size_t page = (mach_vm_size_t)getpagesize();
    mach_vm_address_t at = (mach_vm_address_t)p & ~(page - 1);
    if (mach_vm_protect(mach_task_self(), at, page, 0, VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY) != KERN_SUCCESS) return -1;
    *(volatile uint32_t*)p = SEED_CONST;
    sys_icache_invalidate((void*)p, 4);
    return mach_vm_protect(mach_task_self(), at, page, 0, VM_PROT_READ | VM_PROT_EXECUTE) == KERN_SUCCESS ? 1 : -1;
}
// for the tests: the same on memory of theirs
extern "C" __attribute__((visibility("default"))) int mpfever_test_luaseed(const uint8_t* image, size_t size) { return LuaSeed(image, image, size); }

void PlatformPlaces(const GameImage& g, void (*say)(const char*))
{
    const char* off = getenv("MPFEVER_LUASEED");
    if (off && !strcmp(off, "0")) { say("Lua string hash seed: the game's own (MPFEVER_LUASEED=0)"); return; }
    int r = LuaSeed(g.base, g.text, g.textSize);
    say(r > 0 ? "Lua string hash seed: fixed (game build 26129055)" : r ? "Lua string hash seed: NOT fixed (macOS did not allow the change)" : "Lua string hash seed: NOT fixed (not the known game build)");
}
#else
void PlatformPlaces(const GameImage&, void (*)(const char*)) {}      // no Intel build of the game exists
#endif

bool PlatformOwnFolder(char* dir, size_t n)
{
    Dl_info i;
    if (!dladdr((void*)&PlatformOwnFolder, &i) || !i.dli_fname) return false;
    const char* s = strrchr(i.dli_fname, '/');
    size_t len = s ? (size_t)(s - i.dli_fname) + 1 : 0;
    if (len == 0 || len >= n) return false;
    memcpy(dir, i.dli_fname, len);
    dir[len] = 0;
    return true;
}
