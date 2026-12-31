"""The module's hook of lua_load (native/unix/lua_hook.cpp) in a stand-in for the game with a REAL Lua 5.2 (NOT the game):
    python native/tests/test_luahook.py <folder of libmpfever> <Lua 5.2's src folder> [--runner "qemu-aarch64 -L ..."] [--cc "clang"]
ARM64 only. The stand-in is compiled in several ways: the place must be found in each. Exit code 0: all passed."""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
MAC = sys.platform == "darwin"
INLINE = "-O2 -DINLINE"      # as in the real Mac game (build 40464): two small functions built into lua_load
WAYS = ["-O2", "-O3", "-Os", "-O2 -flto", INLINE, "-O1"]
LAPI = """#define lapi_c
#define LUA_CORE
#include "lua.h"
#include "lobject.h"
#include "lstate.h"
#include "ltable.h"
#include "lzio.h"
static inline __attribute__((always_inline)) void z_init(lua_State* L, ZIO* z, lua_Reader reader, void* data)
{ z->L = L; z->reader = reader; z->data = data; z->n = 0; z->p = NULL; }
static inline __attribute__((always_inline)) const TValue* h_getint(Table* t, int key)
{
    if ((unsigned)(key - 1) < (unsigned)t->sizearray) return &t->array[key - 1];
    return luaH_getint(t, key);
}
#define luaZ_init z_init
#define luaH_getint h_getint
#include "lapi.c"
"""
fails = []


def check(ok, what, more=""):
    print(("ok   " if ok else "FAIL ") + what + ("" if ok else ": " + str(more)[:900]), flush=True)
    if not ok:
        fails.append(what)


def main():
    a = sys.argv[1:]
    runner = a.pop(a.index("--runner") + 1).split() if "--runner" in a else []
    cc = a.pop(a.index("--cc") + 1).split() if "--cc" in a else ["clang", "-arch", "arm64"] if MAC else ["cc"]
    cxx = a.pop(a.index("--cxx") + 1).split() if "--cxx" in a else ["clang++", "-arch", "arm64"] if MAC else ["c++"]
    a = [x for x in a if not x.startswith("--")]
    lib = next(p for p in (Path(a[0]).resolve() / n for n in ("libmpfever.dylib", "libmpfever.so")) if p.exists())
    src = Path(a[1])
    files = [str(f) for f in sorted(src.glob("*.c")) if f.name not in ("lua.c", "luac.c")]
    var = "DYLD_INSERT_LIBRARIES" if MAC else "LD_PRELOAD"
    with tempfile.TemporaryDirectory(prefix="mpfever-lua-") as t:
        t = Path(t)

        def run(exe, name, session=True, **more):
            env = {var: str(lib), **more}
            d = t / name
            d.mkdir()
            if session:
                env["MPFEVER_DIR"] = str(d)
            r = subprocess.run(runner + ([x for k, v in env.items() for x in ("-E", f"{k}={v}")] if runner else []) + [str(exe)],
                               env={"PATH": os.environ["PATH"], **({} if runner else env)}, capture_output=True, text=True, timeout=60)
            log = d / "native.log"
            return r, log.read_text() if log.exists() else ""

        for i, way in enumerate(WAYS):
            exe = t / str(i) / "TransportFever3"
            exe.parent.mkdir()
            sources = files
            if way == INLINE:
                (exe.parent / "lapi_inline.c").write_text(LAPI)
                sources = [str(exe.parent / "lapi_inline.c") if Path(f).name == "lapi.c" else f for f in files]
            subprocess.run([*cc, *way.split(), "-w", "-DLUA_COMPAT_ALL", "-DLUA_USE_POSIX", f"-I{src}", "-o", str(exe), str(HERE / "luahost.c"), *sources, "-lm"], check=True)
            plain, _ = run(exe, f"plain{i}", session=False)
            check(plain.returncode == 0 and "MPFEVER" not in plain.stdout, f"{way}: no session, nothing added", plain.stderr)
            r, log = run(exe, f"on{i}")
            if way == "-O1" and "NOT hooked" in log:
                check(r.stdout == plain.stdout, f"{way}: not found, and then nothing is changed", r.stdout)
                continue
            want = plain.stdout.replace("the menu\n", "MPFEVER menu\nthe menu\n").replace("@base/content/gui/main/pause_menu.tl -> 0", "MPFEVER pause\n@base/content/gui/main/pause_menu.tl -> 0")
            want = want.replace("-> 0 early\n", "-> 0 early wrapped\n")
            menu2 = "@base/content/gui/menu/main_menu.tl -> 2 base/content/gui/menu/main_menu.tl:2: second line\n"
            want = want.replace(menu2, "MPFEVER menu\n" + menu2)
            check("lua_load: hooked at program+" in log and r.returncode == 0, f"{way}: found and hooked", log + r.stderr)
            check(r.stdout == want and want.count("MPFEVER menu") == 4, "  the menu's file with MPFever's before it, its line numbers unchanged, the others as they were", r.stdout + "\n--- wanted\n" + want)
            check(all(x in log for x in ("main menu: multiplayer page added (", "pause menu: MPFever card", "shared draws put before", "menu file: @base/content/gui/menu/other.tl")),
                  "  native.log says so", log)
            if i == 0:
                r, log = run(exe, "off", MPFEVER_MENUHOOK="0")
                check(r.stdout == plain.stdout and "MPFEVER_MENUHOOK=0" in log, "MPFEVER_MENUHOOK=0: nothing added", r.stdout + log)
        # an exception that goes through lua_load must go through the module too ("terminate", exit code 134, otherwise)
        exe = t / "throw" / "TransportFever3"
        exe.parent.mkdir()
        objects = []
        for f in [HERE / "luathrow.cpp", *files]:
            objects.append(str(t / (Path(f).stem + ".o")))
            subprocess.run([*(cxx if str(f).endswith(".cpp") else cc), "-O2", "-fexceptions", "-w", "-DLUA_COMPAT_ALL", "-DLUA_USE_POSIX", f"-I{src}", "-c", "-o", objects[-1], str(f)], check=True)
        subprocess.run([*cxx, "-o", str(exe), *objects, "-lm"], check=True)
        r, log = run(exe, "throw-off", session=False)
        check(r.returncode == 0 and r.stdout == "caught 7\n" * 2, "an exception through lua_load, without the module", r.stderr)
        r, log = run(exe, "throw-on")
        check(r.returncode == 0 and r.stdout == "caught 7\n" * 2 and "lua_load: hooked at" in log, "  and with it: the game catches it as before", f"exit {r.returncode} {r.stderr} {log}")
    print("FAILED: " + ", ".join(fails) if fails else "all passed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
