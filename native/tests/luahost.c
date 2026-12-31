/* Stands in for the game in test_luahook.py: a program with a real Lua 5.2, as the game has one, that loads the files the module
   looks for. NOT the game. */
#include <stdio.h>
#include <string.h>
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

/* in blocks of 7 bytes, as a file read piece by piece */
struct Text { const char* s; size_t n; };
static const char* Piece(lua_State* L, void* ud, size_t* size)
{
    struct Text* t = ud; const char* s = t->s; size_t n = t->n < 7 ? t->n : 7;
    (void)L; t->s += n; t->n -= n; *size = n;
    return n ? s : NULL;
}
static void Load(lua_State* L, const char* name, const char* text, int pieces)
{
    struct Text t = { text, strlen(text) };
    int r = pieces ? lua_load(L, Piece, &t, name, NULL) : luaL_loadbufferx(L, text, t.n, name, "t");
    if (!r) r = lua_pcall(L, 0, 1, 0);
    printf("%s -> %d %s\n", name ? name : "(none)", r, lua_isnil(L, -1) ? "nil" : luaL_tolstring(L, -1, NULL));
    fflush(stdout);
    lua_settop(L, 0);
}
int main(int argc, char** argv)
{
    lua_State* L = luaL_newstate();
    luaL_openlibs(L);
    if (luaL_dostring(L, "for _, n in ipairs { 'menu', 'pause' } do package.preload['mpfever_1::/mpfever_' .. n .. '.lua'] = function() print('MPFEVER ' .. n) return {} end end\n"
                         "package.preload['mpfever_1::/mpfever_early.lua'] = function() package.loaded.mpfever_early_wrap = function(t) return t .. ' wrapped' end return {} end")) return 2;
    for (int p = 0; p < 2; p++) {
        Load(L, "@base/content/gui/menu/main_menu.tl", "print('the menu')\nreturn 'menu'", p);
        luaL_dostring(L, "package.loaded['mpfever_1::/mpfever_pause.lua'] = nil package.loaded['mpfever_1::/mpfever_menu.lua'] = nil");
        Load(L, "@base/content/gui/main/pause_menu.tl", "return 'pause'", p);
        Load(L, "@x/game_mechanics/achievements/achievements.script.tl", "-- a comment\nreturn 'early'", p);
        Load(L, "@base/content/gui/menu/main_menu.tl", "local a = 1\nerror('second line')", p);
        Load(L, "@base/content/gui/menu/other.tl", "return 'other'", p);
        Load(L, NULL, "return 'no name'", p);
        Load(L, "@base/content/gui/menu/main_menu.tl", "", p);
        luaL_dostring(L, "package.loaded['mpfever_1::/mpfever_pause.lua'] = nil package.loaded['mpfever_1::/mpfever_menu.lua'] = nil");
    }
    if (argc > 1 && luaL_loadfilex(L, argv[1], NULL)) return 3;
    lua_close(L);
    return 0;
}
