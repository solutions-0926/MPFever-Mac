// Linux: the program's ELF headers as the loader has them (dl_iterate_phdr).
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "lua_hook.h"
#include "steam.h"
#include <dlfcn.h>
#include <elf.h>
#include <link.h>
#include <errno.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#if defined(__x86_64__)
// Steam's runtime for native games has an older C library than the machine that builds this: dlsym and dladdr as every x86-64
// glibc since 2.2.5 has them (they moved from libdl to libc in 2.34).
__asm__(".symver dladdr,dladdr@GLIBC_2.2.5");
__asm__(".symver dlsym,dlsym@GLIBC_2.2.5");
#endif

static int First(struct dl_phdr_info* info, size_t, void* arg)
{
    GameImage* g = (GameImage*)arg;       // (the first entry is the program itself)
    g->base = (const uint8_t*)info->dlpi_addr;
    for (int i = 0; i < info->dlpi_phnum; i++) {
        const ElfW(Phdr)& p = info->dlpi_phdr[i];
        const uint8_t* at = (const uint8_t*)(info->dlpi_addr + p.p_vaddr);
        if (p.p_type == PT_LOAD && (p.p_flags & PF_X) && (p.p_flags & PF_R) && p.p_memsz > g->textSize) { g->text = at; g->textSize = p.p_memsz; }
        if (p.p_type == PT_LOAD && p.p_vaddr + p.p_memsz > g->size) g->size = p.p_vaddr + p.p_memsz;
        if (p.p_type != PT_NOTE) continue;
        for (size_t o = 0; o + sizeof(ElfW(Nhdr)) <= p.p_memsz;) {
            const ElfW(Nhdr)* n = (const ElfW(Nhdr)*)(at + o);
            size_t name = o + sizeof(*n), desc = name + ((n->n_namesz + 3u) & ~3u), next = desc + ((n->n_descsz + 3u) & ~3u);
            if (next > p.p_memsz) break;
            if (n->n_type == NT_GNU_BUILD_ID && n->n_namesz == 4 && !memcmp(at + name, "GNU", 4) && n->n_descsz * 2 < sizeof(g->id)) {
                static const char hex[] = "0123456789abcdef";
                for (unsigned k = 0; k < n->n_descsz; k++) { g->id[2 * k] = hex[at[desc + k] >> 4]; g->id[2 * k + 1] = hex[at[desc + k] & 15]; }
                g->id[2 * n->n_descsz] = 0;
            }
            o = next;
        }
    }
    return 1;
}

bool PlatformGameImage(GameImage* g)
{
    memset(g, 0, sizeof(*g));
    ssize_t n = readlink("/proc/self/exe", g->path, sizeof(g->path) - 1);
    if (n <= 0) return false;
    g->path[n] = 0;
    dl_iterate_phdr(First, g);
    return g->textSize != 0;
}

int PlatformPatch(void* at, const uint32_t* words, size_t count)
{
    uintptr_t page = (uintptr_t)sysconf(_SC_PAGESIZE), from = (uintptr_t)at & ~(page - 1), to = ((uintptr_t)at + count * 4 + page - 1) & ~(page - 1);
    if (mprotect((void*)from, to - from, PROT_READ | PROT_WRITE)) return errno;
    memcpy(at, words, count * 4);
    int r = mprotect((void*)from, to - from, PROT_READ | PROT_EXEC) ? errno : 0;
    __builtin___clear_cache((char*)at, (char*)at + count * 4);
    return r;
}

const char* PlatformName()
{
#if defined(__x86_64__)
    return "linux-x64";
#elif defined(__aarch64__)
    return "linux-arm64";
#else
#error "MPFever's native library: x86-64 or ARM64"
#endif
}

void PlatformPlaces(const GameImage&, void (*)(const char*)) {}      // no native Linux build has been looked at

// This library comes before the game's own ones (LD_PRELOAD): the game's call of SteamAPI_Shutdown finds this function by its name.
extern "C" void MpfSteamShutdownHook();
extern "C" void MpfSteamNetSetShutdown(void*);
extern "C" __attribute__((visibility("default"))) void SteamAPI_Shutdown()
{
    void (*next)() = (void (*)())dlsym(RTLD_NEXT, "SteamAPI_Shutdown");
    if (next) { MpfSteamNetSetShutdown((void*)next); MpfSteamShutdownHook(); }
}
void* PlatformHookSteamShutdown(void* library, void*) { return dlsym(library, "SteamAPI_Shutdown"); }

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
