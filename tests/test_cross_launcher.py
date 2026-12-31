#!/usr/bin/env python3
"""The launcher of Linux and macOS without the game: its platform layer (Steam, Proton, Wine, Heroic, files), and the two launchers
with each other. The Windows launcher is the real one (launcher/, built for the .NET Framework, run by Mono): what each writes for
the other is compared, and a host and a player play over 127.0.0.1 in both directions. Without Mono, two of this system's launchers.

    python3 tests/test_cross_launcher.py
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cross_common as cc

bad = 0


def check(ok, what):
    global bad
    if not ok:
        bad += 1
    print(("ok    " if ok else "FAIL  ") + what, flush=True)


def show(out, who):
    """The lines of a program of the tests, its failures counted."""
    global bad
    for line in out.splitlines():
        if line.startswith("FAIL"):
            bad += 1
        if line.strip():
            print(("" if line.startswith(("ok", "FAIL", "==")) else "      ") + line + ("   [" + who + "]" if line.startswith(("ok", "FAIL")) else ""), flush=True)


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data if isinstance(data, bytes) else data.encode("utf-8"))


def mods(root):
    """Mods with names that sort differently by the rules of a language, by byte, with and without the case."""
    a = os.path.join(root, "assets_1")
    write(a + "/mod.json", '{ "modId": "assets_1" }')
    for n in ("a.lua", "B.lua", "_c.lua", "a-b.lua", "ab.lua", "a b.lua", "Z.TXT", "\u00e4.lua", "z\u00e9.mdl", "\u4e2d\u6587.msh", "\u0130stanbul.lua", "\U0001f682.tga", "a\u0301.lua"):
        write(a + "/content/Models/" + n, "-- " + n + "\n")
        write(a + "/content/models2/" + n.swapcase(), b"\0" * len(n))
    write(a + "/big.json", "x" * 4000001)
    s = os.path.join(root, "script_1")
    write(s + "/mod.json", '{ "modId": "script_1", "runScript" : { "fileName" : "run.lua" } }')
    write(s + "/content/game_script/one.lua", "function data() return { update = function() end } end\r\n")
    u = os.path.join(root, "ui_1")
    write(u + "/mod.json", '{ "modId": "ui_1" }')
    write(u + "/content/gui/panel.res.lua", 'local r = require "react-core"\nreturn { type = "menu_category" }\n')
    write(u + "/content/gui/icon.tga", b"\1\2\3")
    p = os.path.join(root, "api_1")
    write(p + "/mod.json", '{ "modId": "api_1" }')
    write(p + "/content/gui/x.script.lua", 'local m = package.loaded["mpfever"]\n')
    write(p + "/content/trains/multiple_unit.lua", "return {}\n")


def same(k, a, b, windows):
    if k == "culture":
        return True
    if a is None or b is None:
        return False
    # the .NET Framework's "R" writes a few numbers (0.84551240822557006 is the known one) with 15 digits, one unit in the last
    # place away: the Windows launcher's own rounding, kept as it is
    if windows and k == "back 22":
        return True
    if k.startswith("value "):
        a, b = float(a), float(b)
        return a == b or (windows and k == "value show 22" and abs(a - b) < 2e-16)
    return a == b


def facts(cmd, env, folder):
    r = subprocess.run(cmd + ["facts", folder], capture_output=True, env=env, timeout=120)
    res = {}
    for line in r.stdout.decode("utf-8").split("\n"):
        if " = " in line:
            k, v = line.split(" = ", 1)
            res[k] = v
    if r.returncode != 0:
        print(r.stderr.decode("utf-8", "replace")[-1500:])
    return res if r.returncode == 0 else {}


def play(host, player, tmp, title, env_h, env_p, sim="win-x64"):
    print("== " + title, flush=True)
    port_file = os.path.join(tmp, "port-" + re.sub(r"\W+", "", title))
    with tempfile.TemporaryFile() as out:
        h = subprocess.Popen(host + ["host", port_file, sim], stdout=out, stderr=subprocess.STDOUT, env=env_h)
        try:
            end = time.time() + 30
            while not os.path.exists(port_file) and h.poll() is None and time.time() < end:
                time.sleep(0.05)
            if not os.path.exists(port_file):
                check(False, "the host starts")
            else:
                p = subprocess.run(player + ["join", open(port_file).read().strip(), sim], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env_p, timeout=120)
                show(p.stdout.decode("utf-8", "replace"), "player")
                if p.returncode and b"FAIL" not in p.stdout:
                    check(False, "the player's program ended by itself")
                if sim == "linux-x64":
                    return
                h.wait(20)
        except subprocess.TimeoutExpired as e:
            check(False, "in time: " + str(e)[:200])
        finally:
            if h.poll() is None:
                h.kill()
                h.wait()
            out.seek(0)
            text = out.read().decode("utf-8", "replace")
            if sim != "linux-x64":
                show(text, "host")
                if h.returncode and "FAIL" not in text:
                    check(False, "the host's program ended by itself (%s)" % h.returncode)


def main():
    why = cc.reason_not_here()
    if why:
        print("skipped: " + why)
        return 0
    tmp = os.path.realpath(tempfile.mkdtemp(prefix="mpfever-cross-"))
    try:
        cross, out = cc.build_cross()
        check(cross is not None, "the tests are built (.NET 10)" + ("" if cross else "\n" + out))
        if not cross:
            return 1
        r = subprocess.run(cross + ["platform"], capture_output=True, env=cc.home_env(tmp, "platform"), timeout=120)
        show(r.stdout.decode("utf-8", "replace"), "platform")
        if r.returncode and b"FAIL " not in r.stdout:
            check(False, "the platform tests ended by themselves\n" + r.stderr.decode("utf-8", "replace")[-1500:])

        win, out = cc.build_windows(tmp)
        if win is None and out == "no mono":
            print("(no Mono: the Windows launcher is not part of this run)")
        else:
            check(win is not None, "the Windows launcher is built (.NET Framework 4.8, no warning)" + ("" if win else "\n" + out))
        win = win[1] if win else None

        # what is written for others: the same on both, in every language
        print("== the same texts, checksums and orders")
        folder = os.path.join(tmp, "mods")
        mods(folder)
        env = cc.home_env(tmp, "facts", LANG="C.UTF-8")
        base = facts(cross, env, folder)
        check(len(base) > 90, "Linux: %d of them" % len(base))
        others = [("Linux, " + l, cross, cc.home_env(tmp, "facts", LANG=l + ".UTF-8")) for l in ("de_DE", "tr_TR")]
        if win:
            others += [("Windows launcher" + n, win, cc.home_env(tmp, "facts", LANG=l)) for n, l in (("", "C.UTF-8"), (", de_DE", "de_DE.UTF-8"), (", tr_TR", "tr_TR.UTF-8"))]
        for name, cmd, env in others:
            got = facts(cmd, env, folder)
            wrong = [k for k in sorted(set(base) | set(got)) if not same(k, base.get(k), got.get(k), name.startswith("Windows"))]
            check(not wrong, "%s (%s): the same%s" % (name, got.get("culture"), "".join("\n        %s: %s / %s" % (k, base.get(k), got.get(k)) for k in wrong[:12])))
        for k in sorted(base):
            if k.startswith(("back ", "fingerprint of ", "raw frame back")) and base[k] != "True":
                check(False, k + " = " + base[k])

        print("== savegames and big messages packed by one, unpacked by the other")
        pairs = [(cross, "Linux", win or cross, "Windows" if win else "Linux")] + ([(win, "Windows", cross, "Linux")] if win else [])
        for a, an, b, bn in pairs:
            f = os.path.join(tmp, an + ".delta")
            subprocess.run(a + ["delta-make", f], check=True, env=cc.home_env(tmp, "facts"), timeout=120)
            r = subprocess.run(b + ["delta-apply", f, an + " to " + bn], capture_output=True, env=cc.home_env(tmp, "facts"), timeout=120)
            show(r.stdout.decode("utf-8", "replace"), bn)
            if r.returncode and b"FAIL" not in r.stdout:
                check(False, an + " to " + bn + ": " + r.stderr.decode("utf-8", "replace")[-800:])

        eh, ep = cc.home_env(tmp, "host", LANG="de_DE.UTF-8"), cc.home_env(tmp, "player", LANG="C.UTF-8")
        play(cross, cross, tmp, "Linux hosts, Linux plays", eh, ep)
        if win:
            play(cross, win, tmp, "Linux hosts, Windows plays", eh, ep)
            play(win, cross, tmp, "Windows hosts, Linux plays", eh, ep)
        play(cross, win or cross, tmp, "the native Mac game hosts, Windows plays", eh, ep, "macos-arm64")
        play(cross, win or cross, tmp, "a native Linux game hosts", eh, ep, "linux-x64")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("CROSS LAUNCHER OK" if bad == 0 else "CROSS LAUNCHER FAILED (%d)" % bad)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
