"""Steam in a native game (unix/steam.cpp, mpf_steamnet.cpp) with a stand-in for the game and for Steam, NOT the real ones:
python native/tests/test_steam.py <build folder> [--runner "qemu-aarch64 -L ..."]

libmpfever is loaded into a program of the game's name that uses a library with Steam's function names (steamstandin.cpp), and is
driven as the launcher does it, through the files of the session's folder. Exit code 0: all passed."""
import os
import shlex
import subprocess
import sys
import tempfile
import time
from pathlib import Path

MAC = sys.platform == "darwin"
CONNECT = "+mpfever_connect steam:76561197960278073,1.2.3.4:28090"
fails = []


def check(ok, what, more=""):
    print(("ok   " if ok else "FAIL ") + what + ("" if ok or not more else ": " + str(more)[:900]), flush=True)
    if not ok:
        fails.append(what)


def wait(f, s=15):
    end = time.time() + s
    while time.time() < end:
        r = f()
        if r:
            return r
        time.sleep(0.05)
    return f()


def read(p):
    try:
        return p.read_text(encoding="utf-8")
    except OSError:
        return ""


class Game:
    def __init__(self, build, runner, t, **more):
        self.dir = t / "session"
        self.dir.mkdir(parents=True)
        (self.dir / "steam_friends.txt").write_text("99\n")          # (an earlier game's)
        self.quit, self.said, self.join, self.seq = t / "quit", t / "said.txt", t / "join.txt", 0
        env = {"PATH": os.environ.get("PATH", ""), "HOME": str(t), "MPF_STANDIN_LOG": str(self.said), "MPF_STANDIN_JOIN": str(self.join), "MPFEVER_DIR": str(self.dir), **more}
        lib = str(build / ("libmpfever.dylib" if MAC else "libmpfever.so"))
        args = [str(build / "steamgame" / "TransportFever3"), str(self.quit)]
        if runner:
            args = runner + ["-E", "LD_PRELOAD=" + lib] + args
        else:
            env["DYLD_INSERT_LIBRARIES" if MAC else "LD_PRELOAD"] = lib
        self.p = subprocess.Popen(args, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)

    def log(self):
        return read(self.dir / "native.log")

    def ctl(self, line):
        self.seq += 1
        (self.dir / "steam_ctl.txt").write_text(f"{self.seq}-1 {line}\n")

    def cmd(self, line):
        self.seq += 1
        with open(self.dir / "steamnet_cmd.txt", "a") as f:
            f.write(f"{self.seq}\t{line}\r\n")

    def asked(self, line, s=5):
        return wait(lambda: line in read(self.said).split("\n"), s)

    def close(self):
        self.quit.write_text("")
        try:
            out = self.p.communicate(timeout=20)[0]
        except subprocess.TimeoutExpired:
            self.p.kill()
            out = "did not end"
        return self.p.returncode, out


def main():
    build = Path(sys.argv[1]).resolve()
    runner = shlex.split(sys.argv[sys.argv.index("--runner") + 1]) if "--runner" in sys.argv else None
    with tempfile.TemporaryDirectory(prefix="mpfever-steam-") as t:
        t = Path(t)
        g = Game(build, runner, t / "a")
        check(wait(lambda: "steam networking: ready" in g.log()), "the game's Steam found once it is up, MPFever's connections ready", g.log())
        check("steam: invitations ready" in g.log() and "no join callback" not in g.log(), "invitations ready", g.log())
        check(read(g.dir / "steam_id.txt") == "76561197960278073\n", "the account (steam_id.txt)", read(g.dir / "steam_id.txt"))
        check(not (g.dir / "steam_friends.txt").exists(), "an earlier game's list of friends is gone")
        g.ctl("presence " + CONNECT)
        check(g.asked("presence|connect|" + CONNECT) and g.asked("presence|status|MPFever"), "presence: friends can join from their list", read(g.said))
        g.ctl("invite " + CONNECT)
        friends = wait(lambda: read(g.dir / "steam_friends.txt"))
        check(friends == "3\n76561197960265729\t-\tAnna B\n76561197960265731\t-\tJürgen 日\n76561197960265732\t-\tRefused\n", "invite without an overlay: the friends online", friends)
        check("window|" not in read(g.said), "  and no window that nobody would see")
        g.ctl("friend 76561197960265731 " + CONNECT)
        check(g.asked("friend|76561197960265731|" + CONNECT), "one friend invited", read(g.said))
        check(wait(lambda: "76561197960265731\t1\t" in read(g.dir / "steam_friends.txt")), "  and marked as invited", read(g.dir / "steam_friends.txt"))
        g.ctl("friend 76561197960265732 " + CONNECT)
        check(wait(lambda: "76561197960265732\t0\t" in read(g.dir / "steam_friends.txt")), "Steam refuses: said so", read(g.dir / "steam_friends.txt"))
        whole = t / "join.new"                        # (the stand-in reads the file as soon as it is there: never half of it)
        whole.write_text(CONNECT)
        whole.replace(g.join)
        got = wait(lambda: read(g.dir / "steam_join.txt"))
        check(got.endswith("\t" + CONNECT + "\n"), "a friend joins: steam_join.txt", got)
        g.ctl("clear")
        check(g.asked("clear||"), "clear")
        g.cmd("selftest 4")
        check(wait(lambda: "self-test passed" in g.log(), 60), "4 MB through a connection to itself and back", g.log()[-900:])
        g.cmd("host 1 0123456789abcdef0123456789abcdef")
        check(wait(lambda: "hosting: listening" in g.log()), "hosting", g.log()[-900:])
        code, out = g.close()
        check(code == 0 and "closed" in out, "the game ends as ever", (code, out))
        log = g.log()
        check("the game closes Steam" in log and "mock: SteamAPI_Shutdown called" in read(g.said), "its SteamAPI_Shutdown waits for MPFever's connections, then goes on", log[-600:])

        g = Game(build, runner, t / "b", MPF_STANDIN_OVERLAY="1")
        check(wait(lambda: "steam: invitations ready" in g.log()), "a second game, with an overlay", g.log())
        g.ctl("invite " + CONNECT)
        check(g.asked("window|" + CONNECT + "|") and not (g.dir / "steam_friends.txt").exists(), "invite with an overlay: Steam's own window", read(g.said))
        g.close()
    print("STEAM: " + ("%d FAILED" % len(fails) if fails else "all passed"))
    return 1 if fails else 0


sys.exit(main())
