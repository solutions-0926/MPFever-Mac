"""The mod in a native Linux or macOS game: its files go into the session's folder (/...), not beside it under a name with a
backslash. On Windows (and in the Windows game under Proton or Wine) the paths are opened exactly as before."""
import os
import sys
import tempfile

from lupa import LuaRuntime

C = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "mod", "mpfever_1", "content")
fails = []


def check(ok, what):
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        fails.append(what)


def head(name):
    """The start of a script, up to the first function that follows its paths."""
    s = open(os.path.join(C, name), encoding="utf-8").read()
    return s


common = head("mpfever_common.lua")
fn = common[common.index("function C.unixIO"):common.index("C.IO = C.unixIO(C.IO, C.DIR)")]
bs = "string.char(92)"


def opened(d, code):
    """The name given to the system's io.open."""
    lua = LuaRuntime(unpack_returned_tuples=True)
    lua.globals().DIR = d
    return lua.execute("local got; local sys = { open = function(n, m) got = n .. '|' .. m end, other = 7 }; " + code
                       + "; IO.open(DIR .. string.char(92) .. 'mod.log', 'ab'); return got, IO.other, IO == sys")


wrap = "local C = {}; " + fn + "; local IO = C.unixIO(sys, DIR)"
check(opened("/home/x/s/Host", wrap)[:2] == ("/home/x/s/Host/mod.log|ab", 7), "a native game: the session's folder, with /")
for d in ("C:\\mpfever\\sessions\\Host", "Z:\\home\\x\\Host"):
    got = opened(d, wrap)
    check(got[0] == d + "\\mod.log|ab" and got[2], d + ": the game's own io, the name unchanged")
for name in ("mpfever_auto.lua", "mpfever_menu.lua"):
    s = head(name)
    a = s.index('if IO and DIR and DIR:sub(1, 1) == "/"')
    part = "local IO = sys; " + s[a:s.index("\nend\n", a) + 5]
    check(opened("/home/x/Host", part)[0] == "/home/x/Host/mod.log|ab" and opened("C:\\s\\Host", part)[2], name + ": the same")
if os.name == "posix":
    with tempfile.TemporaryDirectory() as t:
        lua = LuaRuntime(unpack_returned_tuples=True)
        lua.globals().DIR = t
        lua.execute("local C = {}; " + fn + "; local IO = C.unixIO(io, DIR); local f = IO.open(DIR .. string.char(92) .. 'a.log', 'wb'); f:write('x'); f:close()")
        check(os.listdir(t) == ["a.log"], "written in the folder")
print("FAILED: " + ", ".join(fails) if fails else "all passed")
sys.exit(1 if fails else 0)
