// What the Unix module needs of the system it runs on: one implementation per system (platform_linux.cpp, platform_macos.cpp).
#pragma once
#include <stddef.h>
#include <stdint.h>

struct GameImage {
    char path[1024];          // the running program
    char id[80];              // ELF build-id or Mach-O LC_UUID, in hexadecimal ("" when it has none)
    const uint8_t* base;
    size_t size;              // from base to the end of what the loader put there
    const uint8_t* text;      // its executable code, readable
    size_t textSize;
};

// The program this process runs. False: its image could not be read.
bool PlatformGameImage(GameImage* g);
// "linux-x64", "linux-arm64", "macos-arm64", "macos-x64"
const char* PlatformName();
// The folder this library was loaded from, with its last separator.
bool PlatformOwnFolder(char* dir, size_t n);
