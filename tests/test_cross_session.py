#!/usr/bin/env python3
"""A whole session of the launcher of Linux and macOS and the Windows launcher (the real one, built for the .NET Framework, run by
Mono on a screen of its own), the game itself replaced by desktop/MPFever.Tests/mockgame.py: MPFever.exe --autotest hosts,
MPFever.exe --autoclient joins over 127.0.0.1; each starts "its game" (Linux: through Proton's command line, the session in the
prefix), the players act, then the host's savegame goes to the other player twice: whole, then as differences. Both directions at
once. Without Mono or Xvfb, two of this system's launchers.

    python3 tests/test_cross_session.py [--keep]
"""
import glob
import json
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cross_common as cc

APP = "3493540"
MOCK = os.path.join(cc.TESTS, "mockgame.py")
bad = 0
started = []


def check(ok, what):
    global bad
    if not ok:
        bad += 1
    print(("ok    " if ok else "FAIL  ") + what, flush=True)


def put(path, data, mode=None):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data if isinstance(data, bytes) else data.encode("utf-8"))
    if mode:
        os.chmod(path, mode)


def side(tmp, name, kind, tools, port, screen):
    """A player's PC: home, Steam with the game (a few bytes) and an account. The command of its launcher and its environment."""
    env = cc.home_env(tmp, name, LANG="de_DE.UTF-8" if name.endswith("host") else "C.UTF-8")
    home = env["HOME"]
    steam = os.path.join(home, ".steam", "steam")
    apps = os.path.join(steam, "steamapps")
    game = os.path.join(apps, "common", "Transport Fever 3")
    exe = bytearray(1024)
    exe[0:2], exe[0x3c], exe[0x80:0x84] = b"MZ", 0x80, b"PE\0\0"
    put(os.path.join(game, "TransportFever3.exe"), bytes(exe))
    put(os.path.join(apps, "libraryfolders.vdf"), '"libraryfolders" { "0" { "path" "%s" } }' % steam)
    put(os.path.join(apps, "appmanifest_%s.acf" % APP), '"AppState" { "appid" "%s" "installdir" "Transport Fever 3" }' % APP)
    os.makedirs(os.path.join(steam, "userdata", "1", APP, "local", "save"))
    env.update(MPFEVER_STEAMPATH=steam, MOCK_STEAM=steam, MPFEVER_UPDATE="0", MPFEVER_SIDE=name)
    settings = "lang=en\nport=%d\nupdate=0\nupnp=0\n" % port
    if kind == "linux":
        tool = os.path.join(apps, "common", "Proton 9.0")
        put(os.path.join(tool, "proton"), '#!/bin/sh\nshift\nexec "%s" "%s" "$@"\n' % (sys.executable, MOCK), 0o755)
        put(os.path.join(tool, "toolmanifest.vdf"), '"manifest" { "version" "2" "commandline" "/proton %verb%" }')
        put(os.path.join(steam, "config", "config.vdf"), '"InstallConfigStore" { "Software" { "Valve" { "Steam" { "CompatToolMapping" { "%s" { "name" "proton_9" } } } } } }' % APP)
        os.makedirs(os.path.join(apps, "compatdata", APP, "pfx", "drive_c", "users", "steamuser"))
        put(os.path.join(env["MPFEVER_DATADIR"], "mpfever_settings.txt"), settings)
        return tools["linux"] + ["launcher"], env, env["MPFEVER_DATADIR"]
    # the Windows launcher writes beside itself, and starts the game with "wine" (MPFEVER_WINE=1)
    own = os.path.join(home, "MPFever")
    shutil.copytree(os.path.dirname(tools["windows"][1]), own)
    put(os.path.join(own, "mpfever_settings.txt"), settings)
    # (as the archive is unpacked: without them the launcher stops at a message box)
    put(os.path.join(own, "winhttp.dll"), b"MZ mpfever_native (a test's)")
    shutil.copytree(os.path.join(cc.ROOT, "mod"), os.path.join(own, "mod"))
    put(os.path.join(home, "bin", "wine"), '#!/bin/sh\nexec "%s" "%s" "$@"\n' % (sys.executable, MOCK), 0o755)
    env.update(PATH=os.path.join(home, "bin") + ":" + env["PATH"], MPFEVER_WINE="1", DISPLAY=screen or "")
    return ["mono", os.path.join(own, "MPFever.exe")], env, own


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def start(cmd, env, log):
    p = subprocess.Popen(cmd, env=env, stdout=open(log, "wb"), stderr=subprocess.STDOUT, start_new_session=True)
    started.append(p)
    return p


def end(p):
    """The launcher and the games it started (its process group)."""
    for sig in (15, 9):
        try:
            os.killpg(p.pid, sig)
        except (ProcessLookupError, PermissionError):
            pass
        try:
            p.wait(5)
        except subprocess.TimeoutExpired:
            pass


def sessions(tmp, name):
    return [os.path.join(d, "mock_start.json") for d, _, files in os.walk(os.path.join(tmp, "home-" + name)) if "mock_start.json" in files]


def launcher_log(data):
    text = ""
    for f in sorted(glob.glob(os.path.join(glob.escape(data), "logs", "launcher-*.log")) + glob.glob(os.path.join(glob.escape(data), "launcher-*.log"))):
        text += open(f, encoding="utf-8", errors="replace").read()
    return text


def main():
    why = cc.reason_not_here()
    if why:
        print("skipped: " + why)
        return 0
    tmp = os.path.realpath(tempfile.mkdtemp(prefix="mpfever-session-"))
    screen = None
    try:
        tools = {}
        tools["linux"], out = cc.build_cross()
        check(tools["linux"] is not None, "the tests are built (.NET 10)" + ("" if tools["linux"] else "\n" + out))
        if not tools["linux"]:
            return 1
        if shutil.which("Xvfb"):
            win, out = cc.build_windows(tmp)
            check(win is not None or out == "no mono", "the Windows launcher is built" + ("" if win else ": " + out))
            tools["windows"] = win[0] if win else None
        if tools.get("windows"):
            r, w = os.pipe()
            x = subprocess.Popen(["Xvfb", "-displayfd", str(w), "-screen", "0", "1280x900x24", "-nolisten", "tcp"], pass_fds=(w,), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
            started.append(x)
            os.close(w)
            screen = ":" + os.read(r, 16).decode().strip()
            plans = [("linux", "windows"), ("windows", "linux")]
        else:
            print("(no Mono or no Xvfb: the Windows launcher is not part of this run)")
            plans = [("linux", "linux")]

        runs = []
        for h, c in plans:
            tag = h + "-" + c
            port = free_port()
            hc, he, hd = side(tmp, tag + "-host", h, tools, port, screen)
            jc, je, jd = side(tmp, tag + "-player", c, tools, free_port(), screen)
            he.update(MPFEVER_NOLOCALCLIENT="1", MPFEVER_SCENARIO="newroad,resync,newroad,resync", MPFEVER_DELTA="1")
            ph = start(hc + ["--autotest", "test multi"], he, os.path.join(tmp, tag + "-host.txt"))
            runs.append(dict(tag=tag, h=h, c=c, port=port, ph=ph, hd=hd, jd=jd, jc=jc, je=je, pj=None, t0=time.time()))
        for r in runs:
            up = False
            while not up and r["ph"].poll() is None and time.time() - r["t0"] < 60:
                try:
                    socket.create_connection(("127.0.0.1", r["port"]), 1).close()
                    up = True
                except OSError:
                    time.sleep(0.3)
            r["pj"] = start(r["jc"] + ["--autoclient", "127.0.0.1:%d" % r["port"], "test multi", "J\u00fcrgen"], r["je"], os.path.join(tmp, r["tag"] + "-player.txt"))
        for r in runs:
            try:
                r["ph"].wait(max(1, 240 - (time.time() - r["t0"])))
            except subprocess.TimeoutExpired:
                pass
            end(r["ph"])
            end(r["pj"])

        for r in runs:
            print("== %s hosts, %s plays (%.0f s)" % (r["h"].capitalize(), r["c"].capitalize(), time.time() - r["t0"]))
            res = os.path.join(r["hd"], "autotest_result.txt")
            text = open(res, encoding="utf-8", errors="replace").read() if os.path.exists(res) else ""
            before = bad
            check("both games ready" in text, "both launchers started their game, the player joined")
            check("host scenario: {" in text and "client scenario: {" in text and "TIMEOUT" not in text, "the actions of both players done")
            hl, jl = launcher_log(r["hd"]), launcher_log(r["jd"])
            check("Resynchronisation #1 done" in hl and "Resynchronisation #2 done" in hl, "two resynchronisations done")
            check("differences of the host's game applied" in jl, "the second savegame came as differences")
            logs = {}
            for who, name in (("host", r["tag"] + "-host"), ("player", r["tag"] + "-player")):
                found = sessions(tmp, name)
                check(len(found) == 1, "one game started by the " + who)
                if not found:
                    continue
                d = os.path.dirname(found[0])
                logs[who] = open(os.path.join(d, "mock.log"), encoding="utf-8").read()
                st = json.load(open(found[0]))
                kind = r["h"] if who == "host" else r["c"]
                e = st["env"]
                good = "--script" in st["argv"] and any(a.endswith("TransportFever3.exe") for a in st["argv"]) and "winhttp=n,b" in e.get("WINEDLLOVERRIDES", "")
                good = good and e["MPFEVER_DIR"].startswith("C:\\mpfever\\sessions\\" if kind == "linux" else "Z:\\")
                check(good, "  with MPFever's script, winhttp.dll and folder (%s)" % e["MPFEVER_DIR"][:34])
            if len(logs) == 2:
                def rows(who, word):
                    return [x for x in logs[who].splitlines() if x.startswith(word)]
                a, b = rows("host", "loaded"), rows("player", "loaded")
                strip = lambda l: [x.split(": ", 1)[1] for x in l]
                check(len(a) == 2 and strip(a) == strip(b) and strip(a)[0] != strip(a)[1], "both games loaded the same two worlds (%s)" % "; ".join(strip(b)))
                ca = dict(x.split(": ", 1) for x in rows("host", "check"))
                cb = dict(x.split(": ", 1) for x in rows("player", "check"))
                both = sorted(set(ca) & set(cb))
                last = [k for k in both if ca[k] == cb[k]]
                check(len(both) >= 3 and both and len(last) == len(both), "%d checks, the same in both games (%s)" % (len(both), ca[both[-1]] if both else "none"))
                acts_h = [x for x in rows("player", "act Host ")]
                acts_j = [x for x in rows("host", "act J")]
                order = lambda l: [int(x.split('-')[1].split('"')[0]) for x in l]
                check(order(acts_h) == list(range(1, 101)) and order(acts_j) == list(range(1, 101)), "100 actions of each player reached the other's game, in order (%d, %d)" % (len(acts_h), len(acts_j)))
            check("sync: " in text and "(desyncs 0, refused 0)" in text, "in sync at the end: " + next((x for x in text.splitlines() if "sync: " in x), "no result")[-90:])
            if bad > before:
                for f in (r["tag"] + "-host.txt", r["tag"] + "-player.txt"):
                    print("---- " + f)
                    print(open(os.path.join(tmp, f), encoding="utf-8", errors="replace").read()[-5000:])
                print("---- autotest_result.txt\n" + text[-2500:])
    finally:
        for p in started:
            if p.poll() is None:
                end(p)
        if "--keep" in sys.argv:
            print("kept: " + tmp)
        else:
            shutil.rmtree(tmp, ignore_errors=True)
    print("CROSS SESSION OK" if bad == 0 else "CROSS SESSION FAILED (%d)" % bad)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
