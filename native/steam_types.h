// The structures of Steam's networking, for mpf_steamnet.cpp: included by win.h and, on Linux and macOS, by unix/win_unix.h, which
// both name the integer types first.
#pragma once
// Steamworks SDK 1.61 structures (the game's steam_api64.dll is that SDK's, byte for byte): steamnetworkingtypes.h and
// isteamnetworkingsockets.h, pack 8 except the identity and the IP address (pack 1). The offsets were checked against the SDK's
// own headers compiled with the same compiler; the asserts keep them.
#pragma pack(push, 1)
struct SnIPAddr { u8 ip[16]; u16 port; };                                         // SteamNetworkingIPAddr (IPv4 as ::ffff:a.b.c.d)
struct SnIdentity { i32 type; i32 size; union { u64 sid; SnIPAddr ip; u32 raw[32]; }; };   // SteamNetworkingIdentity (16 = SteamID)
#pragma pack(pop)
struct SnConfig { i32 id; i32 type; union { i32 i; i64 l; float f; const char* s; void* p; } v; };   // SteamNetworkingConfigValue_t
struct SnMessage {                                                                 // SteamNetworkingMessage_t
    void* data; i32 size; u32 conn; SnIdentity peer; i64 connUser; i64 usecRecv; i64 num;
    void (*freeData)(SnMessage*); void (*release)(SnMessage*); i32 channel; i32 flags; i64 user; u16 lane; u16 pad;
};
struct SnConnInfo {                                                                // SteamNetConnectionInfo_t
    SnIdentity remote; i64 user; u32 listen; SnIPAddr addr; u16 pad; u32 popRemote, popRelay;
    i32 state, endReason; char endDebug[128]; char desc[128]; i32 flags; u32 rsv[63];
};
// SteamNetConnectionStatusChangedCallback_t (1221). Steam packs its callbacks to 8 on Windows and to 4 elsewhere
// (VALVE_CALLBACK_PACK_SMALL): there the information lies at 4, not at 8 (checked against the SDK's headers, as the others)
#ifndef _WIN32
#pragma pack(push, 4)
#endif
struct SnStatusChanged { u32 conn; SnConnInfo info; i32 oldState; };               // SteamNetConnectionStatusChangedCallback_t (1221)
#ifndef _WIN32
#pragma pack(pop)
#endif
struct SnRealTime {                                                                // SteamNetConnectionRealTimeStatus_t
    i32 state, ping; float qLocal, qRemote, outPps, outBps, inPps, inBps;
    i32 sendRate, pendUnrel, pendRel, sentUnacked; i64 queueUsec; u32 rsv[16];
};
struct SnAuthStatus { i32 avail; char debug[256]; };                               // SteamNetAuthenticationStatus_t
struct SnRelayStatus { i32 avail, pinging, availConfig, availRelay; char debug[256]; };   // SteamRelayNetworkStatus_t
static_assert(sizeof(SnIPAddr) == 18 && sizeof(SnIdentity) == 136 && sizeof(SnConfig) == 16, "Steam identity / config layouts");
static_assert(sizeof(SnMessage) == 216 && __builtin_offsetof(SnMessage, peer) == 16 && __builtin_offsetof(SnMessage, release) == 184, "Steam message layout");
static_assert(sizeof(SnConnInfo) == 696 && __builtin_offsetof(SnConnInfo, listen) == 144 && __builtin_offsetof(SnConnInfo, addr) == 148
    && __builtin_offsetof(SnConnInfo, state) == 176 && __builtin_offsetof(SnConnInfo, endReason) == 180
    && __builtin_offsetof(SnConnInfo, endDebug) == 184 && __builtin_offsetof(SnConnInfo, flags) == 440, "Steam connection info layout");
#ifdef _WIN32
static_assert(sizeof(SnStatusChanged) == 712 && __builtin_offsetof(SnStatusChanged, info) == 8 && __builtin_offsetof(SnStatusChanged, oldState) == 704, "Steam status callback layout");
#else
static_assert(sizeof(SnStatusChanged) == 704 && __builtin_offsetof(SnStatusChanged, info) == 4 && __builtin_offsetof(SnStatusChanged, oldState) == 700, "Steam status callback layout");
#endif
static_assert(sizeof(SnRealTime) == 120 && __builtin_offsetof(SnRealTime, qRemote) == 12 && __builtin_offsetof(SnRealTime, pendRel) == 40
    && __builtin_offsetof(SnRealTime, queueUsec) == 48, "Steam real-time status layout");
static_assert(sizeof(SnAuthStatus) == 260 && sizeof(SnRelayStatus) == 272, "Steam availability layouts");
