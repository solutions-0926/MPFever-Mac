#!/usr/bin/env python3
"""Stands for the game (with MPFever's mod in it) in tests/test_cross_session.py: started by the launcher as Proton or Wine would
start it, it talks with the launcher through the session's folder (in.log, out.log) as mod/mpfever_1 does. Its "world" is a clock,
the sum of the actions applied, and the bytes of the last savegame loaded: two of them are alike only when both applied the same
actions and loaded the same savegame."""
import hashlib
import json
import os
import re
import struct
import sys
import time

APP = "3493540"
env = os.environ
SAVES = os.path.join(env["MOCK_STEAM"], "userdata", "1", APP, "local", "save")


def host_path(p):
    """The folder a Windows path names."""
    if p[1:2] == ":":
        rest = p[2:].replace("\\", "/")
        return (os.path.join(env["WINEPREFIX"] if "WINEPREFIX" in env else env["STEAM_COMPAT_DATA_PATH"] + "/pfx", "drive_c") + rest) if p[0] in "cC" else rest
    return p


DIR = host_path(env["MPFEVER_DIR"])
NAME = env["MPFEVER_NAME"]
ROLE = env["MPFEVER_ROLE"]
with open(os.path.join(DIR, "mock_start.json"), "w") as f:
    json.dump({"argv": sys.argv[1:], "env": {k: v for k, v in env.items() if k.startswith(("MPFEVER_", "WINE", "STEAM_COMPAT"))}}, f)
out = open(os.path.join(DIR, "out.log"), "ab", buffering=0)
trace = open(os.path.join(DIR, "mock.log"), "a", buffering=1)


def say(kind, payload):
    out.write(("%s\t%s\t%s\n" % (kind, NAME, payload)).encode("utf-8"))


def zstd_raw(data):
    """A zstd frame of raw blocks (no compressor needed), as any savegame's outside is one."""
    r = b"\x28\xb5\x2f\xfd" + bytes([0xA0]) + struct.pack("<I", len(data))
    parts = [data[i:i + 100000] for i in range(0, len(data), 100000)]
    for i, p in enumerate(parts):
        r += struct.pack("<I", (len(p) << 3) | (1 if i == len(parts) - 1 else 0))[:3] + p
    return r


def unzstd_raw(b):
    if b[:4] != b"\x28\xb5\x2f\xfd":
        raise ValueError("no zstd frame")
    d = b[4]
    at = 5 + (0 if d & 0x20 else 1) + {0: 1 if d & 0x20 else 0, 1: 2, 2: 4, 3: 8}[d >> 6]
    r = b""
    while True:
        h = b[at] | b[at + 1] << 8 | b[at + 2] << 16
        at += 3
        if (h >> 1) & 3 != 0:
            raise ValueError("not a raw block")
        r += b[at:at + (h >> 3)]
        at += h >> 3
        if h & 1:
            return r


t, speed, pause_at, started, acts, world, n_saves = 1000000, 0, None, False, 0, 0, 0
stream = b"".join(hashlib.sha256(b"noise %d" % i).digest() for i in range(65536))   # 2 MB, the same in every game
seen, tail, last_clock, checks, sent_acts, stamp = 0, b"", 0, [], 0, 0


def savegame():
    # (the header moves, the noise stays but for a few places: what the differences of two saves are for)
    b = bytearray(stream)
    b[5000 * n_saves:5000 * n_saves + 40] = b"the save number %-24d" % n_saves
    return zstd_raw(b"MOCK %-20d %-20d\n" % (t, acts) + bytes(b))


def load(name):
    global t, acts, world, speed, pause_at
    raw = unzstd_raw(open(os.path.join(SAVES, name + ".sav"), "rb").read())
    head = raw[:raw.index(b"\n")].split()
    t, acts = int(head[1]), int(head[2])
    world = int(hashlib.sha256(raw).hexdigest()[:12], 16)
    speed, pause_at = 0, t
    trace.write("loaded %s: time %d acts %d world %d\n" % (name, t, acts, world))


def field(s, k):
    m = re.search(r'\["%s"\]=("(?:[^"\\]|\\.)*"|[-\w.]+)' % k, s)
    return m.group(1).strip('"') if m else None


def hello():
    say("hello", '{["time"]=%d,["mod"]="mock"}' % t)


hello()
while True:
    try:
        with open(os.path.join(DIR, "in.log"), "rb") as f:
            f.seek(seen)
            new = f.read()
    except FileNotFoundError:
        new = b""
    seen += len(new)
    lines = (tail + new).split(b"\n")
    tail = lines.pop()
    for line in lines:
        p = line.decode("utf-8").split("\t", 2)
        if len(p) < 3:
            continue
        kind, who, s = p
        if kind not in ("session", "peerclock", "mpstatus"):
            trace.write("%s %s %s\n" % (kind, who, s[:200]))
        if kind == "session":
            started = field(s, "started") == "true"
            speed = int(field(s, "speed") or 0)
            pause_at = int(float(field(s, "pauseAt"))) if field(s, "pauseAt") else None
        elif kind == "act":
            acts += int(field(s, "value"))
            if field(s, "text") != "Br\u00fccke \u6a4b":
                acts += 1000000
        elif kind == "newroad" and field(s, "role") == ROLE:
            for _ in range(50):
                sent_acts += 1
                value = sent_acts * (3 if ROLE == "host" else 7)
                acts += value
                say("act", '{["uid"]="%s-%d",["fn"]="mock",["at"]=%d,["value"]=%d,["text"]="Br\u00fccke \u6a4b"}' % (ROLE, sent_acts, t, value))
            say("autotest_done", '{["role"]="%s",["ok"]=true}' % ROLE)
        elif kind == "resync_save":
            n_saves += 1
            with open(os.path.join(SAVES, field(s, "name") + ".sav"), "wb") as f:
                f.write(savegame())
            say("save_done", '{["id"]=%s,["ok"]=true}' % field(s, "id"))
        elif kind == "resync_load":
            load(field(s, "name"))
            hello()
        elif kind == "hash":
            checks.append((int(field(s, "n")), int(float(field(s, "at")))))
    if started and (pause_at is None or t < pause_at) and speed > 0:
        t = min(t + 200 * speed, pause_at if pause_at is not None else t + 200 * speed)
    elif started and pause_at is not None and t < pause_at:
        t = min(t + 200, pause_at)
    for c in [c for c in checks if t >= c[1]]:
        checks.remove(c)
        # (what applied since the check was asked is the same on both: the test acts, then waits 5 s)
        say("sync_hash", '{["n"]=%d,["cost"]=0.001,["parts"]={["time"]=%d,["acts"]=%d,["world"]=%d,["half"]=0.5}}' % (c[0], c[1], acts, world))
        trace.write("check %d at %d: acts %d world %d\n" % (c[0], c[1], acts, world))
    if time.time() - last_clock > 0.2:
        last_clock = time.time()
        moving = started and speed > 0 and (pause_at is None or t < pause_at)
        say("clock", '{["t"]=%d,["sp"]=%d,["ah"]=3}' % (t, speed if moving else 0))
    time.sleep(0.05)
