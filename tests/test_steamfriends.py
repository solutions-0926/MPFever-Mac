"""The friends to invite, on MPFever's pages, where Steam has no overlay in the game (a native game, native/unix/steam.cpp).

The launcher gives "id|mark|name;..." (SteamFriendList.View, tested by desktop/MPFever.Tests). Here: the in-game window's rows
(U.friendRows) run with a fake kit, and the main menu's page asks for the same requests. Run: python tests/test_steamfriends.py
"""
import os
import sys

import lupa.lua52 as lupa

HERE = os.path.dirname(os.path.abspath(__file__))
C = os.path.join(HERE, "..", "mod", "mpfever_1", "content")
ui = open(os.path.join(C, "mpfever_ui.script.lua"), encoding="utf-8").read()
menu = open(os.path.join(C, "mpfever_menu.lua"), encoding="utf-8").read()
cs = open(os.path.join(HERE, "..", "launcher", "MainForm.cs"), encoding="utf-8").read()
fails = []


def check(cond, name, got=None):
    print(("ok   " if cond else "FAIL ") + name + ("" if cond or got is None else "   got: " + str(got)[:300]))
    if not cond:
        fails.append(name)


i = ui.index("U.friendRows = function")
source = ui[i:ui.index("\nend\n", i) + 5]
lua = lupa.LuaRuntime(unpack_returned_tuples=True)
run = lua.execute("""
local asked = {}
local U = { menuRequest = function(c, a) asked[#asked + 1] = c .. " " .. tostring(a or "") end }
local function T(fr, en) return en end
""" + source + """
return function(friends)
    asked = {}
    local rows, out = {}, {}
    local function say(t, cls) return (cls or "") .. ":" .. t end
    local function btn(t, f) return { label = t, click = f } end
    U.friendRows(rows, friends and { friends = friends } or nil, say, btn, function(t) return t end)
    for _, r in ipairs(rows) do
        if type(r) == "string" then out[#out + 1] = r
        elseif r.label then out[#out + 1] = "[" .. r.label .. "]"; r.click()
        else out[#out + 1] = "[" .. r[1].label .. "]" .. r[2]; r[1].click() end
    end
    return table.concat(out, "\\n"), table.concat(asked, "\\n")
end
""")
check(run(None) == ("", "") and run("") == ("", ""), "no list (Windows, or closed): no row")
out, asked = run("none")
check(out == "warning:None of your Steam friends is online.\n[Close]" and asked == "inviteclose ", "nobody online: said so", (out, asked))
out, asked = run("76561197960265729||Anna B;76561197960265731|1|Jürgen 日;76561197960265732|0|R")
check("[Invite]:  Anna B\n[Invite]:  Jürgen 日 (Invited)\n[Invite]warning:  R (Refused by Steam)\n[Close]" in out, "a row a friend, with what became of the invitation", out)
check(asked == "invitefriend 76561197960265729\ninvitefriend 76561197960265731\ninvitefriend 76561197960265732\ninviteclose ", "each button asks for its own friend", asked)
check('st.friends:gmatch("(%d+)|([01]?)|([^;]*)")' in menu and 'request("invitefriend", friend)' in menu and 'request("inviteclose")' in menu, "the main menu's page: the same list and requests")
check(ui.count("U.friendRows(rows, st,") == 2, "both in-game windows show the list")
for c in ("invitefriend", "inviteclose"):
    check(f'cmd == "{c}"' in cs, f"the launcher knows {c}")
for name, text in (("mpfever_menu.lua", menu), ("mpfever_ui.script.lua", ui)):
    f = lua.eval("function(s) local ok, e = (loadstring or load)(s) return ok and '' or e end")
    check(f(text) == "", name + " compiles", f(text))
print("%d FAILED" % len(fails) if fails else "all passed")
sys.exit(1 if fails else 0)
