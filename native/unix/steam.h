// Steam inside a native game (steam.cpp): invitations, and MPFever's connections over Steam (../mpf_steamnet.cpp).
#pragma once
// Starts the thread that waits for the game's own Steam. say: a line of the session's log, from any thread.
void StartSteam(const char* session, void (*say)(const char*));
// The game's SteamAPI_Shutdown led through ours: the original, or null when that is not possible (platform_*.cpp). library: the
// game's Steam library, as dlopen gives it.
void* PlatformHookSteamShutdown(void* library, void* ours);
