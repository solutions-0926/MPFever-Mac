// macOS: the program's Mach-O image as dyld has it. Nothing is written to the game's memory: its code pages are signed.
#include "platform.h"
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>
#include <mach-o/loader.h>
#include <string.h>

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
    for (uint32_t i = 0; i < h->ncmds; i++) {
        const struct load_command* c = (const struct load_command*)at;
        if (c->cmd == LC_UUID) {
            static const char hex[] = "0123456789abcdef";
            const uint8_t* u = ((const struct uuid_command*)c)->uuid;
            for (int k = 0; k < 16; k++) { g->id[2 * k] = hex[u[k] >> 4]; g->id[2 * k + 1] = hex[u[k] & 15]; }
        }
        at += c->cmdsize;
    }
    return g->textSize != 0;
}

const char* PlatformName()
{
#if defined(__arm64__) || defined(__aarch64__)
    return "macos-arm64";
#else
    return "macos-x64";
#endif
}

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
