"""The native modules with a stand-in for the game (fakegame.cpp), NOT the game: python native/tests/test_module.py <build folder>

Linux and macOS: libmpfever loaded by the system's loader into a program of the game's name. Windows' module: with Wine and
MinGW, winhttp.dll (--winhttp <file>) loaded by the same program through its import table, as the game loads it.
Every platform must compute the hashes of math_golden.txt: the same bits. Exit code 0: all passed (what cannot run is said)."""
import os
import platform
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
GOLDEN = (HERE / "math_golden.txt").read_text().split("\n")
MAC = sys.platform == "darwin"
fails = []


def check(ok, what, more=""):
    print(("ok   " if ok else "FAIL ") + what + ("" if ok or not more else ": " + str(more)[:600]), flush=True)
    if not ok:
        fails.append(what)


def same(out):
    got = out.replace("\r", "").strip().split("\n")
    want = [x for x in GOLDEN if x]
    return [a for a, b in zip(want, got + [""] * len(want)) if a != b]


def unix(build, runner):
    lib = build / ("libmpfever.dylib" if MAC else "libmpfever.so")
    game = build / "game" / "TransportFever3"
    var = "DYLD_INSERT_LIBRARIES" if MAC else "LD_PRELOAD"
    with tempfile.TemporaryDirectory(prefix="mpfever-native-") as t:
        t = Path(t)

        def run(exe=game, use=lib, session=None, args_=(), **more):
            env = {"PATH": os.environ.get("PATH", ""), "HOME": str(t), **more}
            env[var] = str(use)
            if session:
                session.mkdir(exist_ok=True)
                env["MPFEVER_DIR"] = str(session)
            args = [str(exe), *args_]
            if runner:
                args = runner + [x for k in (var, "MPFEVER_DIR", "MPFEVER_MATH") if k in env for x in ("-E", k + "=" + env.pop(k))] + args
            return subprocess.run(args, env=env, capture_output=True, text=True, timeout=60)

        plain = subprocess.run((runner or []) + [str(game)], capture_output=True, text=True, timeout=60)
        check(plain.returncode == 0 and "not loaded" in plain.stderr, "the program alone: no module", plain.stderr)
        r = run()
        check(r.returncode == 0 and "asleep" in r.stderr and r.stdout == plain.stdout, "loaded without a session: asleep, the system's results unchanged", r.stderr)
        s = t / "s1"
        r = run(session=s)
        log = (s / "native.log").read_text() if (s / "native.log").exists() else ""
        check(r.returncode == 0 and " loaded, " in log, "loaded in a session: says so in native.log", r.stderr)
        check(re.search(r"build id [0-9a-f]{32,40}", log), "the build's id", log)
        check("not in mpfever_sigs_unix.txt: hooks off" in log, "an unknown build: hooks off", log)
        check(not (s / "native_state.txt").exists() and not (s / "native_fx.txt").exists(), "no claim of engine hooks (native_state.txt, native_fx.txt)")
        check(not same(r.stdout), "MPFever's mathematics: the bits every platform must have", same(r.stdout)[:3])
        check(r.stdout != plain.stdout, "  and they are not the system's own")
        if MAC and platform.machine() == "arm64":
            late = (s / "native.log").read_text()
            check("threads: scripts 2 2 1, others all" in r.stderr and "game scripts one after the other" in r.stderr + late, "the scripts' pool: one thread; every other pool as before", r.stderr[-900:])
            off = run(session=t / "s2b", MPFEVER_SCRIPTPOOL="0").stderr
            check("threads: scripts 2 2 1" not in off or os.cpu_count() == 2, "  MPFEVER_SCRIPTPOOL=0: as the game asks", off[-400:])
        r = run(session=t / "s2", MPFEVER_MATH="0")
        check(r.stdout == plain.stdout and "MPFEVER_MATH=0" in r.stderr, "MPFEVER_MATH=0: the system's mathematics", r.stderr)
        if platform.machine() in ("arm64", "aarch64") or runner:
            check("Lua string hash seed: NOT fixed: 0 places are like it, 0 end otherwise" in log, "a program without Lua: no seed changed", log)
        other = t / "steam"
        shutil.copy2(game, other)
        r = run(exe=other, session=t / "s3")
        check("asleep" in r.stderr and not (t / "s3" / "native.log").exists() and r.stdout == plain.stdout, "another program with the session's environment: asleep", r.stderr)

        # signatures: only of a build named as validated
        gid = re.search(r"build id ([0-9a-f]+)", log).group(1)
        plat = re.search(r"loaded, ([a-z0-9-]+),", log).group(1)
        d = t / "lib"
        d.mkdir()
        mine = shutil.copy2(lib, d / lib.name)
        sigs = ["sig once D6 4D 50 46 01 4F ?? 43 45 91 5A 33", "sig twice D6 4D 50 46 02 54 57 4F 58 91 5A 34",
                "sig none D6 4D 50 46 03 54 57 4F 58 91 5A 34", "sig short D6 4D", "sig junk D6 4D 50 46 zz 54 57 4F 58 91"]

        def with_sigs(state, ident=gid):
            (d / "mpfever_sigs_unix.txt").write_text(f"# test\nbuild {plat} {ident} {state}\n" + "\n".join(sigs) + "\n")
            return run(use=mine, session=t / ("s-" + state + ident[:4])).stderr
        r = with_sigs("unvalidated")
        check("not validated: hooks off" in r and "signature " not in r, "an unvalidated build: nothing looked up", r)
        r = with_sigs("validated", "0" * 40)
        check("not in mpfever_sigs_unix.txt" in r and "signature " not in r, "another build's signatures: nothing looked up", r)
        r = with_sigs("validated")
        check("signature once: at text+" in r and "signature twice: more than one place" in r and "signature none: not found" in r
              and "signature short: not a signature" in r and "signature junk: not a signature" in r and "1 place(s) found, 4 not" in r and "hooks off" in r,
              "a validated build: a place counts only when it is there exactly once", r)
        (d / "mpfever_sigs_unix.txt").unlink()
        r = run(use=mine, session=t / "s9")
        check(r.returncode == 0 and "no mpfever_sigs_unix.txt" in r.stderr, "no signature file: hooks off, the game goes on", r.stderr)
    if not MAC and shutil.which("objdump") and not runner:
        t = subprocess.run(["objdump", "-T", str(lib)], capture_output=True, text=True).stdout
        v = sorted({tuple(map(int, x.split("."))) for x in re.findall(r"GLIBC_([0-9.]+)", t)})
        check(v and v[-1] <= (2, 31), "needs no newer C library than Steam's runtime (2.31)", v)
        need = re.findall(r"NEEDED\s+(\S+)", subprocess.run(["objdump", "-p", str(lib)], capture_output=True, text=True).stdout)
        check(set(need) <= {"libc.so.6", "libdl.so.2", "libm.so.6", "ld-linux-x86-64.so.2"}, "brings no other library into the game", need)


def windows(dll):
    cxx, tool = shutil.which("x86_64-w64-mingw32-g++"), shutil.which("x86_64-w64-mingw32-dlltool")
    wine = os.environ.get("MPFEVER_WINEBIN") or shutil.which("wine")
    if not (cxx and tool and wine):
        print("NOT RUN: winhttp.dll in a program: needs MinGW-w64 and Wine")
        return
    with tempfile.TemporaryDirectory(prefix="mpfever-wine-") as t:
        t = Path(t)
        subprocess.run([tool, "-d", str(HERE / "mathcrt.def"), "-l", str(t / "libmathcrt.a"), "-m", "i386:x86-64"], check=True)
        exe = t / "TransportFever3.exe"
        subprocess.run([cxx, "-O1", "-fno-builtin", "-o", str(exe), str(HERE / "fakegame.cpp"), str(t / "libmathcrt.a"), "-lwinhttp", "-static"], check=True)
        shutil.copy2(dll, t / "winhttp.dll")
        shutil.copy2(HERE.parent / "mpfever_sigs.txt", t / "mpfever_sigs.txt")
        (t / "session").mkdir()
        z = "Z:" + str(t).replace("/", "\\")
        # (a clean environment: Wine 9.0 aborts with some)
        env = {"PATH": os.environ["PATH"], "HOME": str(t), "WINEPREFIX": str(t / "prefix"), "WINEDEBUG": "-all"}
        subprocess.run([wine, "cmd", "/c", "exit"], env=env, capture_output=True, timeout=180)
        try:
            r = subprocess.run([wine, str(exe)], cwd=t, env={**env, "WINEDLLOVERRIDES": "winhttp=b"}, capture_output=True, text=True, timeout=90)
            check(r.returncode == 0 and same(r.stdout), "Wine: the program with Wine's own winhttp and mathematics", r.stderr)
            r = subprocess.run([wine, str(exe), "--wait"], cwd=t, capture_output=True, text=True, timeout=90,
                               env={**env, "WINEDLLOVERRIDES": "winhttp=n,b", "MPFEVER_DIR": z + "\\session", "MPFEVER_SIGS": z + "\\mpfever_sigs.txt"})
            f = t / "session" / "native.log"
            log = f.read_text(errors="replace") if f.exists() else ""
            check(r.returncode == 0 and " loaded, base" in log, "Wine: MPFever's winhttp.dll loaded by the import table (WINEDLLOVERRIDES=winhttp=n,b)", r.stderr + log)
            check("WinHttpOpen: ok" in r.stderr, "  the calls go on to the system's winhttp.dll", r.stderr)
            check("mathematics: MPFever's own" in log and not same(r.stdout), "  the same mathematics, the bits every platform must have", same(r.stdout)[:3])
            check("hooks off" in log, "  a program that is not the game: hooks off", log)
        finally:
            subprocess.run([wine.replace("wine", "wineserver") if "/" not in wine else str(Path(wine).with_name("wineserver")), "-k"], env=env, capture_output=True, timeout=30)


def main():
    a = sys.argv[1:]
    dll = a.pop(a.index("--winhttp") + 1) if "--winhttp" in a else None
    runner = a.pop(a.index("--runner") + 1).split() if "--runner" in a else None      # (another processor: qemu)
    a = [x for x in a if not x.startswith("--")]
    if a:
        unix(Path(a[0]).resolve(), runner)
    if dll:
        windows(Path(dll).resolve())
    print("FAILED: " + ", ".join(fails) if fails else "all passed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
