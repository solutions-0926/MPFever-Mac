"""The dedicated server of Linux without Docker (MPFever --server --config server.json, desktop/MPFever.Core/Platform/ServerCli.cs),
run for real under Wine against a TEST DOUBLE of the game (tests/fake_game/fake_game.cpp: it answers the launcher through the
session folder, it simulates nothing). What it cannot show: that the real Transport Fever 3 runs, loads and saves a world there.

  settings   what is wrong in server.json is told at once, all of it, exit code 2; the generated settings file is the user's only
             (0600), the user's own mpfever_server.properties is never written
  machine    exit codes 3 (no game), 4 (no Wine), 5 (no Xvfb)
  running    start in a new Wine prefix, console on the standard input, a second server on the same port, a crash (the game starts
             again by itself), SIGTERM (the world is saved, exit code 0, no process left)
  stopping   Ctrl+C in a terminal (every process of the group gets it) still saves; a save the game refuses gives exit code 1

About a minute. Needs Linux, dotnet (or MPFEVER_BIN=<the MPFever program to test>), wine, Xvfb, setsid and
x86_64-w64-mingw32-g++; says what is missing and ends with 0 without them.
Run: python tests/test_linux_server.py
"""
import glob, json, os, re, shutil, signal, socket, stat, subprocess, sys, tempfile, threading, time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
if not sys.platform.startswith("linux"):
    print("not Linux: nothing to check here")
    sys.exit(0)
BIN = os.environ.get("MPFEVER_BIN")
missing = [t for t in ["wine", "Xvfb", "setsid", "x86_64-w64-mingw32-g++"] + ([] if BIN else ["dotnet"]) if not shutil.which(t)]
if missing:
    print("NOT RUN, missing here: " + ", ".join(missing))
    sys.exit(0)
fails = []


def check(cond, name, more=""):
    print(("ok   " if cond else "FAIL ") + name + ("" if cond or not more else "\n" + str(more)[-3500:]), flush=True)
    if not cond:
        fails.append(name)
    return cond


if not BIN:
    b = subprocess.run(["dotnet", "build", "-m:2", "-c", "Release", os.path.join(ROOT, "desktop", "MPFever.App")], capture_output=True, text=True)
    if b.returncode:
        print(b.stdout[-3000:])
        print("FAIL the build")
        sys.exit(1)
    BIN = os.path.join(ROOT, "desktop", "MPFever.App", "bin", "Release", "net10.0", "MPFever")

tmp = tempfile.mkdtemp(prefix="mpfsrv")
steam = os.path.join(tmp, "steam")
game = os.path.join(steam, "steamapps", "common", "Transport Fever 3")
local = os.path.join(steam, "userdata", "12345", "3493540", "local")
saves = os.path.join(local, "save")
home = os.path.join(tmp, "home")
for d in (game, saves, home):
    os.makedirs(d)
subprocess.run(["x86_64-w64-mingw32-g++", "-O2", "-static", "-o", os.path.join(game, "TransportFever3.exe"),
                os.path.join(HERE, "fake_game", "fake_game.cpp"), "-luser32"], check=True)
open(os.path.join(steam, "steamapps", "appmanifest_3493540.acf"), "w").write('"AppState" { "appid" "3493540" "installdir" "Transport Fever 3" }')
open(os.path.join(game, "fake_game.txt"), "w").write("saves=Z:" + saves.replace("/", "\\") + "\n")
gamelog = os.path.join(game, "fake_game.log")
save = os.path.join(saves, "my world.sav")


def new_world():
    open(save, "w").write("before\n")


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


port = free_port()


def env(data, **more):
    # (as little as a service has: nothing of this shell goes to Wine)
    # (TMPDIR: Ubuntu's Wine 9.0 aborts with it, MPFever takes it out)
    e = {"HOME": home, "PATH": os.environ["PATH"], "MPFEVER_DATADIR": data, "WINEDEBUG": "-all", "TMPDIR": tmp}
    e.update(more)
    return e


def data_dir(name):
    d = os.path.join(tmp, name)
    os.makedirs(d, exist_ok=True)
    # (no question to a web service about this computer's address, none to GitHub)
    open(os.path.join(d, "mpfever_settings.txt"), "w").write("lookupip=0\nautoupdate=0\nupnp=0\n")
    return d


def config(d, text=None, **kv):
    f = os.path.join(d, "server.json")
    c = {"world": "my world", "port": port, "public": False, "gameDir": game, "steamDir": steam, "winePrefix": os.path.join(tmp, "wine", "prefix"),
         "wineBin": shutil.which("wine"), "backups": 2}
    c.update(kv)
    open(f, "w", encoding="utf-8").write(text if text is not None else json.dumps({k: v for k, v in c.items() if v is not None}))
    return f


def short(name, text=None, e=None, args=(), **kv):
    """A server that must refuse to start: its exit code and what it said."""
    d = data_dir(name)
    f = config(d, text, **kv)
    try:
        p = subprocess.run([BIN, "--server", "--config", f, "--nogui", *args], env=e or env(d), stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=30)
        return p.returncode, p.stdout + p.stderr
    except subprocess.TimeoutExpired as t:
        return "still running", str(t.stdout)


class Server:
    def __init__(self, d, f, stdin=subprocess.DEVNULL, args=()):
        self.lines, self.d = [], d
        self.p = subprocess.Popen([BIN, "--server", "--config", f, "--nogui", *args], env=env(d), stdin=stdin, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, start_new_session=True)
        self.t = threading.Thread(target=lambda: [self.lines.append(l.decode("utf-8", "replace").rstrip()) for l in self.p.stdout], daemon=True)
        self.t.start()

    def text(self):
        return "\n".join(self.lines)

    def wait(self, what, seconds=60, after=0):
        end = time.time() + seconds
        while time.time() < end:
            for i, l in enumerate(self.lines):
                if i >= after and re.search(what, l):
                    return i + 1
            if self.p.poll() is not None and not self.t.is_alive():
                break
            time.sleep(0.1)
        return 0

    def end(self, seconds=60):
        try:
            r = self.p.wait(seconds)
        except subprocess.TimeoutExpired:
            return "still running"
        self.t.join(5)
        return r


def left():
    """The processes of these servers: their environment names this test's folder."""
    res = []
    for d in glob.glob("/proc/[0-9]*"):
        try:
            if ("HOME=" + home).encode() in open(d + "/environ", "rb").read().split(b"\0") and open(d + "/stat").read().rsplit(")", 1)[1].split()[0] != "Z":
                res.append(d[6:] + " " + open(d + "/comm").read().strip())
        except OSError:
            pass
    return res


def gone(seconds=15):
    end = time.time() + seconds
    while left() and time.time() < end:
        time.sleep(0.2)
    return left()


t0 = time.time()
try:
    # ---- settings
    new_world()
    c, o = short("bad", maxPlayer=4, port="many", companyMode="both", startSpeed=3, start="now", motd=["a"], steamDir="/nowhere")
    check(c == 2 and all(w in o for w in ("maxPlayer: unknown setting", 'port: "many"', 'companyMode: "both"', 'startSpeed: "3"', "start: ", "motd: ", "steamDir: no folder")),
          "settings: every mistake told at once, exit code 2", (c, o))
    c, o = short("json", text='{ "world": "my world", ')
    check(c == 2 and "not valid JSON" in o, "settings: invalid JSON, 2", (c, o))
    c, o = short("list", text='[1]')
    check(c == 2 and "an object" in o, "settings: not an object, 2", (c, o))
    c, o = short("noworld", world=None)
    check(c == 2 and "world: " in o, "settings: no world named, 2", (c, o))
    c, o = short("nofile", passwordFile="nowhere.txt")
    check(c == 2 and "passwordFile: " in o, "settings: the password file is missing, 2", (c, o))
    open(os.path.join(tmp, "empty.txt"), "w").write("\n")
    c, o = short("emptypw", passwordFile=os.path.join(tmp, "empty.txt"))
    check(c == 2 and "is empty" in o, "settings: an empty password file is no open server, 2", (c, o))
    c, o = short("args", args=("--start", "later"))
    check(c == 2, "settings: --start later, 2", (c, o))
    p = subprocess.run([BIN, "--server", "--config", os.path.join(tmp, "none.json")], env=env(data_dir("none")), capture_output=True, text=True, timeout=30)
    check(p.returncode == 2 and "none.json" in p.stderr, "settings: no such file, 2", p.stderr)

    # ---- machine
    c, o = short("nogame", gameDir=os.path.join(tmp, "nothing"))
    check(c == 3 and "no Transport Fever 3 in" in o, "machine: a wrong gameDir, 3 (no other copy taken)", (c, o))
    os.makedirs(os.path.join(tmp, "emptysteam"))
    c, o = short("nogame2", gameDir=None, steamDir=os.path.join(tmp, "emptysteam"))
    check(c == 3 and "relay" in o, "machine: no game found, 3", (c, o))
    c, o = short("nowine", wineBin=os.path.join(tmp, "wine"))
    check(c == 4 and "Wine" in o, "machine: no Wine, 4", (c, o))
    few = os.path.join(tmp, "bin")
    os.makedirs(few)
    d = data_dir("nox")
    c, o = short("nox", e=env(d, PATH=few))
    check(c == 5 and "Xvfb" in o, "machine: no X server, 5", (c, o))
    check(any("Xvfb" in open(f).read() for f in glob.glob(os.path.join(d, "logs", "*.log"))), "machine: the reason is in the log file too")

    # ---- running: a world that is not there, then a real start
    c, o = short("nosave", world="another world")
    check(c == 2 and "another world" in o and "my world" in o, "a world whose savegame is not there: 2, the savegames listed", (c, o))
    d = data_dir("data")
    own = os.path.join(d, "mpfever_server.properties")
    open(own, "w").write("world=mine\nport=4\n")
    open(os.path.join(tmp, "pw.txt"), "w").write("s3cret é\n")
    f = config(d, passwordFile=os.path.join(tmp, "pw.txt"), serverName="Tést")
    s = Server(d, f, stdin=subprocess.PIPE)
    check(s.wait(r"Nobody is connected: it waits", 90), "running: the world is loaded, in a new Wine prefix (%.0f s)" % (time.time() - t0), s.text())
    log = open(gamelog).read()
    check("window=1" in log and "server=1 headless=1" in log and "--script mpfever_1::/mpfever_auto.lua" in log and "loaded my world" in log,
          "running: the game got its X server, the launcher's arguments and variables", log)
    made = glob.glob(os.path.join(d, "server-*.generated.properties"))
    check(len(made) == 1 and stat.S_IMODE(os.stat(made[0]).st_mode) == 0o600 and "password=s3cret é" in open(made[0], encoding="utf-8").read(),
          "running: the generated settings, for this user only (0600)", made)
    check(open(own).read() == "world=mine\nport=4\n", "running: the user's own mpfever_server.properties is as it was")
    check("s3cret" not in s.text(), "running: the password is not in the log")
    check("Tést" in s.text(), "running: names with accents are written right", s.text())
    logs = glob.glob(os.path.join(d, "logs", "launcher-*.log"))
    check(any("loading the world" in open(x, encoding="utf-8").read() for x in logs), "running: the log file")
    try:
        socket.create_connection(("127.0.0.1", port), 3).close()
        up = True
    except OSError:
        up = False
    check(up, "running: the port is open")

    def console(line, want, seconds=15):
        n = len(s.lines)
        s.p.stdin.write((line + "\n").encode())
        s.p.stdin.flush()
        return s.wait(want, seconds, n)
    check(console("status", r"Players: 0/8"), "console: status", s.text())
    check(console("save", r"World « my world » saved") and "fake savegame, save 1" in open(save).read(), "console: save", s.text())
    check(len(os.listdir(os.path.join(d, "server", "backups", "my world"))) == 1, "console: the save has its backup copy")

    c, o = short("second")
    check(c == 1 and "Cannot host" in o, "a second server on the same port: 1", (c, o))
    check(s.p.poll() is None and console("status", r"Players: 0/8"), "a second server on the same port: the first one goes on", s.text())

    n = len(s.lines)
    open(os.path.join(game, "crash"), "w").close()
    check(s.wait(r"The server's game closed", 10, n) and s.wait(r"Nobody is connected: it waits", 60, n), "a crash of the game: started again, the world loaded", s.text())
    check(open(gamelog).read().count("loaded my world") == 2, "a crash of the game: loaded once more")
    s.p.stdin.close()
    time.sleep(1)
    check(s.p.poll() is None, "console: its end does not stop the server", s.text())
    new_world()
    s.p.send_signal(signal.SIGTERM)
    c = s.end()
    check(c == 0, "SIGTERM: exit code 0", (c, s.text()))
    check("fake savegame" in open(save).read() and "World « my world » saved" in s.text().split("SIGTERM")[-1], "SIGTERM: the world is saved", s.text())
    l = gone()
    check(not l, "SIGTERM: no process left (game, Wine, Xvfb)", l)

    # ---- stopping
    d = data_dir("again")
    new_world()
    s = Server(d, config(d))
    check(s.wait(r"Nobody is connected: it waits"), "a second start, in the same prefix", s.text())
    os.killpg(s.p.pid, signal.SIGINT)   # (what a terminal does)
    c = s.end()
    check(c == 0 and "fake savegame" in open(save).read(), "Ctrl+C in a terminal: the world is saved, 0", (c, s.text()))
    l = gone()
    check(not l, "Ctrl+C: no process left", l)
    s = Server(d, config(d), stdin=subprocess.PIPE)
    check(s.wait(r"Nobody is connected: it waits"), "a third start", s.text())
    open(os.path.join(game, "refuse"), "w").close()
    s.p.stdin.write(b"stop\n")
    s.p.stdin.flush()
    c = s.end()
    check(c == 1 and "refused by the game" in s.text(), "a save the game refuses at the stop: 1", (c, s.text()))
    l = gone()
    check(not l, "stop: no process left, no new MPFever", l)
finally:
    for x in left():
        try:
            os.kill(int(x.split()[0]), signal.SIGKILL)
        except OSError:
            pass
    time.sleep(0.3)
    shutil.rmtree(tmp, ignore_errors=True)
print("%.0f s" % (time.time() - t0))
print("FAILED: " + ", ".join(fails) if fails else "all passed")
sys.exit(1 if fails else 0)
