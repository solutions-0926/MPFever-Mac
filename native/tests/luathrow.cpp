// For test_luahook.py: an exception of the engine that goes through lua_load, as the reader of a file can throw one. NOT the game.
#include <stdio.h>
extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}
static const char* Reader(lua_State*, void*, size_t*) { throw 7; }
int main()
{
    lua_State* L = luaL_newstate();
    luaL_openlibs(L);
    const char* names[] = { "@x/gui/menu/main_menu.tl", "@x/other.lua" };      // through the module's own reader, and past it
    for (const char* n : names) {
        try { lua_load(L, Reader, nullptr, n, nullptr); } catch (int i) { printf("caught %d\n", i); }
    }
    return 0;
}
