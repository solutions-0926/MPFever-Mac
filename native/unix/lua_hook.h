// MPFever's pages in the game's main and pause menu, for a native ARM64 build (lua_hook.cpp).
#pragma once
#include "platform.h"
// Finds the game's lua_load and has it load MPFever's files with the game's menus. Changes nothing unless the place is certain.
void InstallLuaHook(const GameImage& g, void (*say)(const char*), void (*sayLater)(const char*));
// Writes code over code: 0 done, else the system's error (platform_*.cpp)
int PlatformPatch(void* at, const uint32_t* words, size_t count);
