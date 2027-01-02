// libmpfever.so / libmpfever.dylib: MPFever inside a NATIVE Linux or macOS build of Transport Fever 3.
//
// The launcher has the system's own loader load it (LD_PRELOAD, DYLD_INSERT_LIBRARIES); no file of the game is touched. It:
//  * wakes up only in the game, and only in a session of MPFever (MPFEVER_DIR): in any other process it passes every call on;
//  * says in the session's native.log that it runs and which build of the game this is (ELF build-id, Mach-O UUID);
//  * puts MPFever's page into the main menu and its card into the pause menu of an ARM64 build (lua_hook.cpp);
//  * gives the game MPFever's own mathematics (math_exports.cpp), by symbol names: no address of the game is needed;
//  * sends and takes Steam invitations and carries MPFever's connections over Steam (steam.cpp), with the game's own Steam;
//  * looks up the engine's places by the signatures of mpfever_sigs_unix.txt, for a build that file names as validated ONLY.
//
// What it does NOT do: the engine hooks of winhttp.dll (mpfever_native.cpp). Those are tied to the Windows build's code, layout
// and calling convention, and their places are not known in a native build. Two are found by what they do, in ARM64
// builds: lua_load, and the seed of Lua's string hashes in lua_newstate (lua_hook.cpp). Nothing else in the game is patched. The mod then says "native module: off" to the host (native.log without native_state.txt), as it does on
// Windows with an unknown build. The way to play with everybody, all hooks in place, is the Windows game under Proton or Wine.
#include "lua_hook.h"
#include "steam.h"
#include <ctype.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>

#ifndef MPF_VERSION
#define MPF_VERSION "0.0.0"
#endif
#define MPF_EXPORT extern "C" __attribute__((visibility("default")))

extern int g_mathNames;       // math_exports.cpp
bool MathOn();

static char g_status[4096] = "not started";
static int g_len = 0;
static int g_log = -1;

static void Write(const char* s);
static void Line(const char* s)
{
    int n = snprintf(g_status + g_len, sizeof(g_status) - (size_t)g_len, "%s\n", s);
    if (n > 0) g_len += n < (int)sizeof(g_status) - g_len ? n : (int)sizeof(g_status) - 1 - g_len;
    Write(s);
}

// the log alone: from any thread, at any time
static void Write(const char* s)
{
    if (g_log < 0) return;
    char b[1400];
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    struct tm d;
    gmtime_r(&t.tv_sec, &d);
    int n = snprintf(b, sizeof(b), "%02d:%02d:%02d.%03ld %s\r\n", d.tm_hour, d.tm_min, d.tm_sec, t.tv_nsec / 1000000, s);
    if (n > (int)sizeof(b) - 1) n = (int)sizeof(b) - 1;
    if (write(g_log, b, (size_t)n) < 0) g_log = -1;
}

// "TransportFever3", "Transport Fever 3", "TransportFever3.x86_64"...
static bool IsGameName(const char* path)
{
    const char* s = strrchr(path, '/');
    s = s ? s + 1 : path;
    const char* want = "transportfever3";
    for (; *want; s++) {
        if (*s == ' ' || *s == '_' || *s == '-') continue;
        if (tolower((unsigned char)*s) != *want) return false;
        want++;
    }
    return true;
}

static const char* SessionDir() { const char* d = getenv("MPFEVER_DIR"); return d && *d ? d : nullptr; }

// Whether this process is the game, started by MPFever. Asked by the first mathematical call too, which comes before Start when
// another library's own start computes something.
bool SessionOn()
{
    static int on = -1;
    if (on < 0) { GameImage g; on = SessionDir() && PlatformGameImage(&g) && IsGameName(g.path) ? 1 : 0; }
    return on == 1;
}

// ---------------------------------------------------------------- signatures
// The file: lines "build <platform> <id> validated" or "... unvalidated", each followed by "sig <name> <bytes, ?? for any>".
// A build that is absent or unvalidated: nothing is looked up. A place counts only when its signature matches exactly once.

static int Hex(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

static int Matches(const GameImage& g, const char* pat, size_t* at)
{
    int16_t p[256];
    int n = 0, solid = 0;
    while (*pat) {
        while (*pat == ' ' || *pat == '\t') pat++;
        if (!*pat || *pat == '\r' || *pat == '\n') break;
        if (n == 256) return -1;
        if (pat[0] == '?') { p[n++] = -1; while (*pat == '?') pat++; continue; }
        int a = Hex(pat[0]), b = a < 0 ? -1 : Hex(pat[1]);
        if (b < 0) return -1;
        p[n++] = (int16_t)(a << 4 | b); solid++;
        pat += 2;
    }
    if (solid < 8) return -1;                 // (too short to name one place)
    int found = 0;
    for (size_t i = 0; i + (size_t)n <= g.textSize; i++) {
        int k = 0;
        while (k < n && (p[k] < 0 || g.text[i + (size_t)k] == p[k])) k++;
        if (k == n) { if (!found++) *at = i; if (found > 1) break; }
    }
    return found;
}

// the next word of a line, cut out of it ("" at its end)
static char* Word(char** s)
{
    char* p = *s + strspn(*s, " \t\r\n");
    char* e = p + strcspn(p, " \t\r\n");
    if (*e) *e++ = 0;
    *s = e;
    return p;
}

static void Signatures(const GameImage& g)
{
    char path[1100], line[1200];
    if (!PlatformOwnFolder(path, sizeof(path) - 32)) { Line("signatures: this library's folder is not known: hooks off"); return; }
    strcat(path, "mpfever_sigs_unix.txt");
    FILE* f = fopen(path, "r");
    if (!f) { Line("signatures: no mpfever_sigs_unix.txt: hooks off"); return; }
    bool mine = false, valid = false, named = false;
    int ok = 0, bad = 0;
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#') continue;
        char* rest = line;
        const char* what = Word(&rest);
        if (!strcmp(what, "build")) {
            const char *a = Word(&rest), *b = Word(&rest), *c = Word(&rest);
            mine = !strcmp(a, PlatformName()) && g.id[0] && !strcasecmp(b, g.id);
            if (mine) { named = true; valid = !strcmp(c, "validated"); }
        } else if (!strcmp(what, "sig") && mine && valid) {
            const char* a = Word(&rest);
            size_t at = 0;
            int n = Matches(g, rest, &at);
            char m[200];
            if (n == 1) { ok++; snprintf(m, sizeof(m), "signature %.60s: at text+%#zx", a, at); }
            else { bad++; snprintf(m, sizeof(m), "signature %.60s: %s", a, n < 0 ? "not a signature" : n ? "more than one place" : "not found"); }
            Line(m);
        }
    }
    fclose(f);
    char m[200];
    if (!named) snprintf(m, sizeof(m), "game build %s: not in mpfever_sigs_unix.txt: hooks off", g.id[0] ? g.id : "(no id)");
    else if (!valid) snprintf(m, sizeof(m), "game build %s: its signatures are not validated: hooks off", g.id);
    else snprintf(m, sizeof(m), "game build %s: %d place(s) found, %d not; this module has no hook for a native game yet: hooks off", g.id, ok, bad);
    Line(m);
}

__attribute__((constructor)) static void Start()
{
    if (!SessionOn()) { snprintf(g_status, sizeof(g_status), "asleep: not a game of an MPFever session\n"); return; }
    g_status[0] = 0;
    GameImage g;
    PlatformGameImage(&g);
    char path[1200];
    if (snprintf(path, sizeof(path), "%s/native.log", SessionDir()) < (int)sizeof(path))
        g_log = open(path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    char m[1300];
    snprintf(m, sizeof(m), "mpfever_native unix " MPF_VERSION " loaded, %s, base %p, code %zu bytes, build id %s", PlatformName(), (const void*)g.base, g.textSize, g.id[0] ? g.id : "none");
    Line(m);
    snprintf(m, sizeof(m), MathOn() ? "mathematics: MPFever's own, %d function names" : "mathematics: the system's (MPFEVER_MATH=0), %d function names passed on", g_mathNames);
    Line(m);
    FixLuaSeed(g, Line);
    FixEngine(g, Line, Write);
    FixScriptPool(g, Line, Write);
    InstallLuaHook(g, Line, Write);
    Signatures(g);
    StartSteam(SessionDir(), Write);
}

// For the launcher's check and the tests: what this library said when it was loaded.
MPF_EXPORT const char* mpfever_status() { return g_status; }
MPF_EXPORT const char* mpfever_version() { return MPF_VERSION; }
