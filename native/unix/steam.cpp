// Steam invitations in a native game, and the start of MPFever's connections over Steam (../mpf_steamnet.cpp). The game's own Steam
// library is used, once the game itself has started it: nothing is linked, nothing is initialised a second time.
//
// steam_ctl.txt, one command, rewritten by the launcher each time ("<seq> <command> [argument]"), as for the Windows module:
//   presence <connect>       friends can join from their Steam friends list (rich presence "connect")
//   invite <connect>         Steam's own invitation window; where Steam has no overlay in the game (the launcher starts the game itself,
//                            and then there is none), the friends who are online are written to steam_friends.txt instead, and the
//                            launcher shows them on MPFever's page
//   friend <id> <connect>    the invitation to this one friend, as a Steam message; steam_friends.txt then says whether it went
//   clear                    no presence any more
// A friend who accepts while the game runs: Steam's callback 337 (GameRichPresenceJoinRequested_t) writes steam_join.txt.
#include "steam.h"
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#if defined(__x86_64__) && defined(__linux__)
__asm__(".symver dlsym,dlsym@GLIBC_2.2.5");       // (see platform_linux.cpp)
__asm__(".symver dladdr,dladdr@GLIBC_2.2.5");
__asm__(".symver dlopen,dlopen@GLIBC_2.2.5");
__asm__(".symver pthread_create,pthread_create@GLIBC_2.2.5");
__asm__(".symver pthread_detach,pthread_detach@GLIBC_2.2.5");
#endif

extern "C" bool MpfSteamEnter();
extern "C" void MpfSteamLeave();
extern "C" bool MpfSteamNetStart(void* library, unsigned long long sid, void* friends);
extern "C" void MpfSteamShutdownHook();
extern "C" void MpfSteamNetSetShutdown(void* original);

static char g_dir[380];
static void (*g_say)(const char*);

// for mpf_steamnet.cpp: a line of native.log, a file of the session's folder (its paths have 400 bytes)
extern "C" void MpfLogText(const char* text, int n)
{
    char b[1024];
    if (n < 0) n = 0;
    if (n > (int)sizeof(b) - 1) n = sizeof(b) - 1;
    memcpy(b, text, (size_t)n);
    b[n] = 0;
    g_say(b);
}
extern "C" void MpfSessionPath(char* out, const char* name) { snprintf(out, 400, "%s/%s", g_dir, name); }

static void Nap(int ms) { struct timespec t = { ms / 1000, (long)(ms % 1000) * 1000000 }; nanosleep(&t, nullptr); }
static unsigned Ticks() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (unsigned)((uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000); }

// a file of the session, whole or not at all: the launcher reads it at any time
static void SessionFile(const char* name, const char* text, size_t n)
{
    char path[400], tmp[400];
    MpfSessionPath(path, name);
    if (snprintf(tmp, sizeof(tmp), "%s.new", path) >= (int)sizeof(tmp)) return;
    int f = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (f < 0) return;
    bool ok = write(f, text, n) == (ssize_t)n;
    close(f);
    if (!ok || rename(tmp, path)) unlink(tmp);
}

// ---------------------------------------------------------------- a friend joins

class JoinCallback {
public:
    // the virtual functions of Steam's CCallbackBase, in its order
    virtual void Run(void* param);
    virtual void Run(void* param, bool ioFailure, unsigned long long call);
    virtual int GetCallbackSizeBytes();
    unsigned char flags;
    int id;
};
void JoinCallback::Run(void* param)
{
    // GameRichPresenceJoinRequested_t { CSteamID friend; char connect[256]; }
    static int seq = 0;
    char b[400];
    int n = snprintf(b, sizeof(b), "%u-%d\t%.255s\n", Ticks(), ++seq, (const char*)param + 8);
    SessionFile("steam_join.txt", b, (size_t)n);
    g_say("steam: join requested by a friend");
}
void JoinCallback::Run(void* param, bool, unsigned long long) { Run(param); }
int JoinCallback::GetCallbackSizeBytes() { return 8 + 256; }
static JoinCallback g_join;

// ---------------------------------------------------------------- the library's functions

static void* g_lib;
template <class F> static bool Get(F*& f, const char* name) { f = (F*)dlsym(g_lib, name); return f != nullptr; }
// the interface in the version this library has (the function's name ends in it)
static void* Interface(const char* name, int from, int to)
{
    for (int v = from; v <= to; v++) {
        char n[80];
        snprintf(n, sizeof(n), "%s_v%03d", name, v);
        void* (*f)();
        if (Get(f, n)) return f();
    }
    return nullptr;
}

static struct {
    bool (*setPresence)(void*, const char*, const char*);
    void (*clearPresence)(void*);
    void (*inviteWindow)(void*, const char*);
    bool (*invite)(void*, uint64_t, const char*);
    int (*count)(void*, int);
    uint64_t (*at)(void*, int, int);
    const char* (*name)(void*, uint64_t);
    int (*state)(void*, uint64_t);
    bool (*overlay)(void*);
} F;

// ---------------------------------------------------------------- the friends who are online

struct Asked { uint64_t id; bool sent; };
static Asked g_asked[64];
static int g_askedN = 0;
enum { ALL_FRIENDS = 4 /* k_EFriendFlagImmediate */, SHOWN = 100 };

// steam_friends.txt: "<number of friends online>", then "<id>\t<1 invited, 0 refused by Steam, - not asked>\t<name>"
// (under the lock of the Steam calls)
static void WriteFriends(void* friends)
{
    static char out[SHOWN * 180 + 64];
    int all = F.count(friends, ALL_FRIENDS), online = 0;
    size_t n = 0;
    static char lines[SHOWN * 180];
    for (int i = 0; i < all; i++) {
        uint64_t id = F.at(friends, i, ALL_FRIENDS);
        if (!id || F.state(friends, id) == 0) continue;
        if (++online > SHOWN) continue;
        char mark = '-', name[130];
        for (int k = 0; k < g_askedN; k++) if (g_asked[k].id == id) mark = g_asked[k].sent ? '1' : '0';
        const char* s = F.name(friends, id);
        size_t k = 0;
        for (; s && s[k] && k < sizeof(name) - 1; k++) name[k] = (unsigned char)s[k] < 32 ? ' ' : s[k];
        while (k && s[k] && ((unsigned char)s[k] & 0xC0) == 0x80) k--;       // (cut between two characters, not inside one)
        name[k] = 0;
        n += (size_t)snprintf(lines + n, sizeof(lines) - n, "%llu\t%c\t%s\n", (unsigned long long)id, mark, name);
    }
    int h = snprintf(out, sizeof(out), "%d\n", online);
    memcpy(out + h, lines, n);
    SessionFile("steam_friends.txt", out, (size_t)h + n);
    char m[100];
    snprintf(m, sizeof(m), "steam: no overlay in this game: %d friend(s) online listed", online);
    g_say(m);
}

static void Friend(void* friends, char* arg)
{
    char* connect = arg;
    uint64_t id = 0;
    for (; *connect >= '0' && *connect <= '9' && connect - arg < 19; connect++) id = id * 10 + (uint64_t)(*connect - '0');
    if (!id || *connect != ' ' || !connect[1]) return;
    bool sent = F.invite(friends, id, connect + 1);
    int k = 0;
    while (k < g_askedN && g_asked[k].id != id) k++;
    if (k == 64) k = 0;
    if (k == g_askedN) g_askedN++;
    g_asked[k].id = id; g_asked[k].sent = sent;
    g_say(sent ? "steam: invitation sent to a friend" : "steam: Steam did NOT take the invitation to a friend");
    WriteFriends(friends);
}

// ---------------------------------------------------------------- the thread

// The game's Steam library, once the game has started Steam. Null: it never did (5 minutes)
static void* GamesSteam(void** friends)
{
    for (int i = 0; i < 600; i++) {
        Nap(500);
        // (any of its functions tells which library it is; ours has none of the "ISteam" ones)
        if (!g_lib) {
            void* f = dlsym(RTLD_DEFAULT, "SteamAPI_ISteamFriends_SetRichPresence");
            Dl_info d;
            if (f && dladdr(f, &d) && d.dli_fname) g_lib = dlopen(d.dli_fname, RTLD_LAZY | RTLD_NOLOAD);
            if (!g_lib) continue;
        }
        int (*user)();
        if (!Get(user, "SteamAPI_GetHSteamUser") || !user()) continue;
        *friends = Interface("SteamAPI_SteamFriends", 17, 24);
        if (*friends) return g_lib;
    }
    return nullptr;
}

static void* SteamThread(void*)
{
    void* friends = nullptr;
    if (!GamesSteam(&friends)) { g_say(g_lib ? "steam: friends interface not available, invitations off" : "steam: the game has no Steam library, invitations off"); return nullptr; }
    Get(F.setPresence, "SteamAPI_ISteamFriends_SetRichPresence");
    Get(F.clearPresence, "SteamAPI_ISteamFriends_ClearRichPresence");
    Get(F.inviteWindow, "SteamAPI_ISteamFriends_ActivateGameOverlayInviteDialogConnectString");
    Get(F.overlay, "SteamAPI_ISteamUtils_IsOverlayEnabled");
    bool list = Get(F.invite, "SteamAPI_ISteamFriends_InviteUserToGame") && Get(F.count, "SteamAPI_ISteamFriends_GetFriendCount") && Get(F.at, "SteamAPI_ISteamFriends_GetFriendByIndex")
        && Get(F.name, "SteamAPI_ISteamFriends_GetFriendPersonaName") && Get(F.state, "SteamAPI_ISteamFriends_GetFriendPersonaState");
    void (*reg)(void*, int) = nullptr;
    uint64_t (*getId)(void*);
    uint64_t sid = 0;
    void* utils = nullptr;
    if (MpfSteamEnter()) {
        if (Get(reg, "SteamAPI_RegisterCallback")) reg(&g_join, 337);
        void* user = Interface("SteamAPI_SteamUser", 21, 30);
        if (user && Get(getId, "SteamAPI_ISteamUser_GetSteamID")) sid = getId(user);
        utils = Interface("SteamAPI_SteamUtils", 9, 16);
        MpfSteamLeave();
    }
    g_say(reg ? "steam: invitations ready" : "steam: invitations ready (no join callback)");
    // the player's Steam account: the mod knows a player by it, whatever name the player types
    if (sid) { char b[32]; int n = snprintf(b, sizeof(b), "%llu\n", (unsigned long long)sid); SessionFile("steam_id.txt", b, (size_t)n); }
    g_say(sid ? "steam: account known" : "steam: account unknown");
    // MPFever's connections over Steam, then the game's SteamAPI_Shutdown made to wait for them
    if (MpfSteamNetStart(g_lib, sid, friends)) MpfSteamNetSetShutdown(PlatformHookSteamShutdown(g_lib, (void*)&MpfSteamShutdownHook));

    char last[64] = "", buf[1024], path[400];
    MpfSessionPath(path, "steam_ctl.txt");
    for (;;) {
        Nap(250);
        int f = open(path, O_RDONLY | O_CLOEXEC);
        if (f < 0) continue;
        ssize_t got = read(f, buf, sizeof(buf) - 1);
        close(f);
        if (got <= 0 || buf[got - 1] != '\n') continue;            // (still being written)
        buf[got] = 0;
        buf[strcspn(buf, "\r\n")] = 0;
        char* cmd = strchr(buf, ' ');
        if (!cmd || cmd - buf >= (int)sizeof(last)) continue;
        *cmd++ = 0;
        if (!strcmp(buf, last)) continue;
        strcpy(last, buf);
        char* arg = strchr(cmd, ' ');
        if (arg) *arg++ = 0; else arg = cmd + strlen(cmd);
        char m[1100];
        snprintf(m, sizeof(m), "steam: %s %s", cmd, arg);
        g_say(m);
        if (!MpfSteamEnter()) return nullptr;                       // (the game closes Steam)
        if (!strcmp(cmd, "presence") && F.setPresence) { F.setPresence(friends, "connect", arg); F.setPresence(friends, "status", "MPFever"); }
        else if (!strcmp(cmd, "invite")) {
            if (utils && F.overlay && F.overlay(utils) && F.inviteWindow) F.inviteWindow(friends, arg);
            else if (list) WriteFriends(friends);
            else g_say("steam: neither an overlay nor the friends' functions: no invitation");
        }
        else if (!strcmp(cmd, "friend") && list) Friend(friends, arg);
        else if (!strcmp(cmd, "clear") && F.clearPresence) F.clearPresence(friends);
        MpfSteamLeave();
    }
}

void StartSteam(const char* session, void (*say)(const char*))
{
    g_say = say;
    if (snprintf(g_dir, sizeof(g_dir), "%s", session) >= (int)sizeof(g_dir) - 32) { say("steam: the session's folder has too long a name: off"); return; }
    char path[400];
    MpfSessionPath(path, "steam_friends.txt");
    unlink(path);                                                  // (an earlier game's)
    pthread_t t;
    if (pthread_create(&t, nullptr, SteamThread, nullptr)) say("steam: no thread: off");
    else pthread_detach(t);
}
