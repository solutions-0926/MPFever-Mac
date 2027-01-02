// The rest of the stand-in for the game's Steam library (steamnet_mock.cpp has the networking): the friends, the presence, the
// callbacks. It writes what it is asked to do to MPF_STANDIN_LOG. NOT Steam: it proves what MPFever asks for, not what Steam does.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define EXP extern "C" __attribute__((visibility("default")))
static const uint64_t ME = 76561197960265728ull + 12345;

void StandInLog(const char* t)
{
    const char* p = getenv("MPF_STANDIN_LOG");
    FILE* f = p ? fopen(p, "a") : nullptr;
    if (f) { fprintf(f, "%s\n", t); fclose(f); }
}
void StandInAccount(unsigned long long sid);
static void Say(const char* what, const char* a, const char* b) { char t[900]; snprintf(t, sizeof(t), "%s|%s|%s", what, a, b); StandInLog(t); }

static bool g_up = false;
static int g_friends, g_user, g_utils;
EXP bool SteamAPI_Init() { StandInAccount(ME); g_up = true; return true; }
EXP int SteamAPI_GetHSteamUser() { return g_up ? 1 : 0; }
#ifndef FRIENDS
#define FRIENDS SteamAPI_SteamFriends_v018
#endif
EXP void* FRIENDS() { return g_up ? &g_friends : nullptr; }
EXP void* SteamAPI_SteamUser_v023() { return g_up ? &g_user : nullptr; }
EXP void* SteamAPI_SteamUtils_v010() { return g_up ? &g_utils : nullptr; }
EXP uint64_t SteamAPI_ISteamUser_GetSteamID(void* u) { return u == &g_user ? ME : 0; }
EXP bool SteamAPI_ISteamUtils_IsOverlayEnabled(void* u) { return u == &g_utils && getenv("MPF_STANDIN_OVERLAY"); }
EXP bool SteamAPI_ISteamFriends_SetRichPresence(void*, const char* k, const char* v) { Say("presence", k, v); return true; }
EXP void SteamAPI_ISteamFriends_ClearRichPresence(void*) { Say("clear", "", ""); }
EXP void SteamAPI_ISteamFriends_ActivateGameOverlayInviteDialogConnectString(void*, const char* c) { Say("window", c, ""); }
static const struct { uint64_t id; int state; const char* name; } F[] = {
    { 76561197960265729ull, 1, "Anna\tB" }, { 76561197960265730ull, 0, "Offline" }, { 76561197960265731ull, 3, "J\xc3\xbcrgen \xe6\x97\xa5" }, { 76561197960265732ull, 1, "Refused" } };
EXP int SteamAPI_ISteamFriends_GetFriendCount(void*, int flags) { return flags == 4 ? 4 : 0; }
EXP uint64_t SteamAPI_ISteamFriends_GetFriendByIndex(void*, int i, int) { return F[i].id; }
EXP const char* SteamAPI_ISteamFriends_GetFriendPersonaName(void*, uint64_t id) { for (auto& f : F) if (f.id == id) return f.name; return ""; }
EXP int SteamAPI_ISteamFriends_GetFriendPersonaState(void*, uint64_t id) { for (auto& f : F) if (f.id == id) return f.state; return 0; }
EXP bool SteamAPI_ISteamFriends_InviteUserToGame(void*, uint64_t id, const char* c) { char t[24]; snprintf(t, sizeof(t), "%llu", (unsigned long long)id); Say("friend", t, c); return id != F[3].id; }

class Callback { public: virtual void Run(void* p) = 0; virtual void Run(void* p, bool io, uint64_t call) = 0; virtual int GetCallbackSizeBytes() = 0; uint8_t flags; int id; };
static Callback* g_join = nullptr;
// (steamnet_mock.cpp has SteamAPI_RegisterCallback for its own test only)
EXP void SteamAPI_RegisterCallback(void* cb, int id) { if (id == 337) __atomic_store_n(&g_join, (Callback*)cb, __ATOMIC_SEQ_CST); }
// a friend accepts, when the file MPF_STANDIN_JOIN is there: dispatched on the game's thread, as Steam does
EXP void SteamAPI_RunCallbacks()
{
    const char* p = getenv("MPF_STANDIN_JOIN");
    Callback* c = __atomic_load_n(&g_join, __ATOMIC_SEQ_CST);
    FILE* f = p && c ? fopen(p, "r") : nullptr;
    if (!f) return;
    struct { uint64_t id; char connect[256]; } e;
    memset(&e, 0, sizeof(e));
    e.id = F[0].id;
    if (!fgets(e.connect, sizeof(e.connect), f)) e.connect[0] = 0;
    fclose(f);
    remove(p);
    if (c->GetCallbackSizeBytes() == (int)sizeof(e)) c->Run(&e);
}
