// MPFever's pages in the game's main and pause menu, for a native ARM64 build (lua_hook.cpp).
#pragma once
#include "platform.h"
// Finds the game's lua_load and has it load MPFever's files with the game's menus. Changes nothing unless the place is certain.
void InstallLuaHook(const GameImage& g, void (*say)(const char*), void (*sayLater)(const char*));
// Makes the seed of Lua's string hashes the constant the Windows module gives it. Changes nothing unless the place is certain.
void FixLuaSeed(const GameImage& g, void (*say)(const char*));
// The Windows module's changes of the engine that decide what a world becomes, in the builds known (engine_fixes.cpp).
void FixEngine(const GameImage& g, void (*say)(const char*), void (*sayLater)(const char*) = nullptr);
// Called by FixEngine for the build known: the numbers the game's seeds give, as the Windows game's library makes them (engine_draws.cpp).
void FixDraws(const GameImage& g, void (*say)(const char*));
// The game's scripts one after the other, as the Windows module has them (script_pool.cpp).
void FixScriptPool(const GameImage& g, void (*say)(const char*), void (*sayLater)(const char*));
// Writes code over code: 0 done, else the system's error (platform_*.cpp)
int PlatformPatch(void* at, const uint32_t* words, size_t count);
