#!/usr/bin/env python3
"""Makes and checks MPFever's packages: Python 3.8 or later alone, on any system. docs/BUILDING.md says how they are built.

  package-release.py version                         VERSION of build.bat, the one place a release sets it
  package-release.py take-winhttp FILE --out DIR [--with-mod]
        winhttp.dll from FILE: the DLL itself, or the Windows archive (MPFever-<version>.zip). Checks it (x64, this version)
        and prints which compiler made it: msvc or llvm. --with-mod: mod/ and mpfever_sigs.txt of that archive too
  package-release.py licences --assets project.assets.json --out DIR
        the licences of the .NET runtime and the libraries inside the program
  package-release.py pack FOLDER OUT                 OUT: .zip or .tar.gz, the folder itself at the top
  package-release.py unpack ARCHIVE DIR              with the files' modes
  package-release.py check PACKAGE...                contents, modes, processors, versions
  package-release.py collect --in DIR [DIR...] --out DIR [--allow-missing] [--allow-llvm-winhttp]
        a release's folder: every package checked, MPFever-<version>.zip and MPFever-Windows-x64.zip (the same file twice),
        SHA256SUMS and RELEASE_NOTES.md

The archives are reproducible: names sorted, no owner, one date (SOURCE_DATE_EPOCH, else the last commit's), modes 755 or 644."""
import argparse
import gzip
import hashlib
import io
import json
import os
import pathlib
import plistlib
import re
import shutil
import struct
import subprocess
import sys
import tarfile
import time
import xml.etree.ElementTree as ET
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
WINDOWS, LINUX, MAC_ARM, MAC_X64 = "MPFever-Windows-x64.zip", "MPFever-Linux-x64.tar.gz", "MPFever-macOS-arm64.zip", "MPFever-macOS-x64.zip"
PACKAGES = (WINDOWS, LINUX, MAC_ARM, MAC_X64)
# (the same applications as disk images, for the player; the updater takes the archives. Their contents are checked on a Mac, by build-macos.sh)
IMAGES = {MAC_ARM: "MPFever-macOS-arm64.dmg", MAC_X64: "MPFever-macOS-x64.dmg"}
DOCS = ("README.txt", "INSTALL.txt", "ROADMAP.txt", "CHANGELOG.txt", "PRIVACY.txt", "LICENSE.txt", "NOTICE.txt")
GLIBC_MAX = (2, 31)     # the Steam runtime's (sniper): libmpfever.so is loaded into the game


class Bad(Exception):
    pass


def version():
    m = re.search(r'^set "VERSION=([^"]+)"', (ROOT / "build.bat").read_text(encoding="utf-8"), re.M)
    if not m:
        raise Bad("no VERSION in build.bat")
    return m.group(1)


def epoch():
    e = os.environ.get("SOURCE_DATE_EPOCH", "")
    if not e:
        e = subprocess.run(["git", "log", "-1", "--format=%ct"], cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL).stdout.decode().strip()
    # (a zip has no date before 1980)
    return max(int(e or 0), 315532800)


# ---------------------------------------------------------------- archives

def is_program(name, data):
    """What gets mode 755: programs, libraries and scripts of Linux and macOS."""
    return data[:4] == b"\x7fELF" or macho(data) != {} or (name.endswith(".sh") and data[:2] == b"#!")


def tree(folder):
    folder = pathlib.Path(folder).resolve()
    if not folder.is_dir():
        raise Bad("no folder %s" % folder)
    res = []
    for p in folder.rglob("*"):
        if p.is_symlink():
            raise Bad("a link in the package: %s" % p)
        if p.is_file():
            res.append((folder.name + "/" + p.relative_to(folder).as_posix(), p.read_bytes()))
    return sorted(res)


def folders(names):
    return sorted({"/".join(n.split("/")[:i]) for n in names for i in range(1, n.count("/") + 1)})


def pack(folder, out):
    files, when, out = tree(folder), epoch(), str(out)
    entries = sorted([(d + "/", None) for d in folders([n for n, _ in files])] + files)
    if out.endswith(".zip"):
        with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
            for name, data in entries:
                i = zipfile.ZipInfo(name, time.gmtime(when)[:6])
                i.create_system = 3
                i.compress_type = zipfile.ZIP_STORED if data is None else zipfile.ZIP_DEFLATED
                mode = 0o40755 if data is None else 0o100755 if is_program(name, data) else 0o100644
                i.external_attr = mode << 16 | (0x10 if data is None else 0)
                z.writestr(i, data or b"", compresslevel=9)
    elif out.endswith(".tar.gz"):
        with open(out, "wb") as raw, gzip.GzipFile("", "wb", 9, raw, mtime=when) as gz, tarfile.open(fileobj=gz, mode="w", format=tarfile.GNU_FORMAT) as t:
            for name, data in entries:
                i = tarfile.TarInfo(name.rstrip("/"))
                i.mtime, i.uname, i.gname = when, "root", "root"
                if data is None:
                    i.type, i.mode = tarfile.DIRTYPE, 0o755
                    t.addfile(i)
                else:
                    i.size, i.mode = len(data), 0o755 if is_program(name, data) else 0o644
                    t.addfile(i, io.BytesIO(data))
    else:
        raise Bad("not a .zip or .tar.gz: " + out)
    print("packed: %s, %d files, %d bytes" % (out, len(files), os.path.getsize(out)))


def read(archive):
    """{name: (mode or None, bytes)}: only plain files, and names that stay in the folder they are unpacked to."""
    archive, res = str(archive), {}

    def add(name, mode, data):
        if name.startswith("/") or "\\" in name or ".." in name.split("/") or ":" in name:
            raise Bad("a name that leaves the folder: " + name)
        if name.lower() in low:
            raise Bad("twice in the archive: " + name)
        low.add(name.lower())
        res[name] = (mode, data)
    low = set()
    try:
        if archive.endswith(".zip"):
            with zipfile.ZipFile(archive) as z:
                for i in z.infolist():
                    mode = i.external_attr >> 16
                    if mode and mode & 0o170000 not in (0, 0o100000, 0o40000):
                        raise Bad("not a plain file: " + i.filename)
                    if not i.filename.endswith("/"):
                        add(i.filename, mode & 0o777 if i.create_system == 3 and mode else None, z.read(i))
        else:
            with tarfile.open(archive, "r:gz") as t:
                for i in t:
                    if i.isdir():
                        continue
                    if not i.isfile():
                        raise Bad("not a plain file: " + i.name)
                    add(i.name, i.mode, t.extractfile(i).read())
    except (zipfile.BadZipFile, tarfile.TarError, EOFError, OSError) as e:
        raise Bad("cannot be read: %s" % e)
    return res


def unpack(archive, folder):
    for name, (mode, data) in read(archive).items():
        p = pathlib.Path(folder) / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)
        if mode:
            p.chmod(mode)


# ---------------------------------------------------------------- programs

def pe_x64(data):
    if data[:2] != b"MZ" or len(data) < 64:
        return False
    at = struct.unpack("<I", data[60:64])[0]
    return data[at:at + 4] == b"PE\0\0" and struct.unpack("<H", data[at + 4:at + 6])[0] == 0x8664


def pe_version(data):
    """The product version Windows shows (Properties > Details)."""
    key = "ProductVersion\0".encode("utf-16-le")
    at = data.find(key)
    if at < 0:
        return None
    return data[at + len(key):at + len(key) + 80].decode("utf-16-le", "replace").lstrip("\0").split("\0")[0].strip()


def compiler(data):
    """Microsoft's linker leaves its "Rich" header in the DOS part, LLVM's does not."""
    return "msvc" if b"Rich" in data[:struct.unpack("<I", data[60:64])[0]] else "llvm"


def macho(data):
    """{processor: signed} of a Mach-O file, one or several processors; {} when it is something else."""
    def one(at):
        magic, cpu, _, _, n = struct.unpack("<5I", data[at:at + 20])
        if magic != 0xFEEDFACF:
            return
        p, signed = at + 32, False
        for _ in range(n):
            cmd, size = struct.unpack("<2I", data[p:p + 8])
            signed, p = signed or cmd == 0x1D, p + size
        res[{0x0100000C: "arm64", 0x01000007: "x64"}.get(cpu, hex(cpu))] = signed
    res = {}
    if data[:4] == b"\xca\xfe\xba\xbe":
        for i in range(min(struct.unpack(">I", data[4:8])[0], 8)):
            one(struct.unpack(">I", data[16 + 20 * i:20 + 20 * i])[0])
    elif data[:4] == b"\xcf\xfa\xed\xfe":
        one(0)
    return res


def check_winhttp(data, v):
    if not pe_x64(data):
        raise Bad("winhttp.dll: not a 64-bit Windows library")
    got = pe_version(data)
    if got != v:
        raise Bad("winhttp.dll is of version %s, not %s" % (got, v))
    return compiler(data)


def take_winhttp(file, out, with_mod):
    file, out = pathlib.Path(file), pathlib.Path(out)
    if not file.is_file():
        raise Bad("no file %s" % file)
    if file.suffix.lower() == ".zip":
        names = {n.split("/", 1)[-1]: d for n, (_, d) in read(file).items()}
        if "winhttp.dll" not in names:
            raise Bad("no winhttp.dll in %s" % file)
        dll = names["winhttp.dll"]
    else:
        names, dll = {}, file.read_bytes()
    by = check_winhttp(dll, version())
    out.mkdir(parents=True, exist_ok=True)
    (out / "winhttp.dll").write_bytes(dll)
    if with_mod:
        got = {n: d for n, d in names.items() if n.startswith("mod/") or n == "mpfever_sigs.txt"}
        if not got:
            raise Bad("--with-mod: %s is not MPFever's Windows archive" % file)
        for n, d in got.items():
            (out / n).parent.mkdir(parents=True, exist_ok=True)
            (out / n).write_bytes(d)
    print(by)


# ---------------------------------------------------------------- licences

def licences(assets, out):
    a, out = json.loads(pathlib.Path(assets).read_text(encoding="utf-8")), pathlib.Path(out)
    roots = [pathlib.Path(p) for p in a["packageFolders"]]
    wanted = {k for t, libs in a["targets"].items() if "/" in t for k, d in libs.items()
              if d.get("type") == "package" and any(not f.endswith("_._") for part in ("runtime", "native") for f in d.get(part, {}))}
    for fw in a["project"]["frameworks"].values():
        for d in fw.get("downloadDependencies", []):
            if d["name"].startswith("Microsoft.NETCore.App.Runtime."):
                wanted.add(d["name"] + "/" + d["version"].strip("[]").split(",")[0].strip())
    if not any(w.startswith("Microsoft.NETCore.App.Runtime.") for w in wanted):
        raise Bad("%s: no .NET runtime in it (published without -r?)" % assets)
    out.mkdir(parents=True, exist_ok=True)
    text = ["The program contains these parts of others. Their full licences, where the package has the text, are in this folder.", ""]
    for w in sorted(wanted, key=str.lower):
        name, ver = w.split("/")
        d = next((r / name.lower() / ver.lower() for r in roots if (r / name.lower() / ver.lower()).is_dir()), None)
        if d is None:
            raise Bad("package not found: " + w)
        meta = {e.tag.split("}")[-1]: (e.text or "").strip() for e in ET.parse(next(d.glob("*.nuspec"))).getroot().iter()}
        text.append("%s %s\n    licence %s; %s" % (name, ver, meta.get("license", "see its file"), meta.get("copyright") or meta.get("authors", "")))
        for f in sorted(d.iterdir()):
            if f.is_file() and re.match(r"(licen[sc]e|third-?party-?notices?)", f.name, re.I):
                (out / (name + "-" + re.sub(r"\.txt$", "", f.name, flags=re.I) + ".txt")).write_bytes(f.read_bytes())
    text += ["", "The Inter typeface (inside Avalonia.Fonts.Inter): Copyright The Inter Project Authors (github.com/rsms/inter), SIL Open Font",
             "License 1.1 (https://openfontlicense.org).", "", "The MIT licence (every part above that names it):", "", MIT]
    (out / "THIRD-PARTY.txt").write_bytes("\n".join(text).encode("utf-8"))
    print("licences: %d parts" % len(wanted))


MIT = """Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation
files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy,
modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software
is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES
OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR
IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
"""


# ---------------------------------------------------------------- the check of a package

def lf(data):
    return data.replace(b"\r\n", b"\n")


def check(path, kind=None):
    """Raises Bad with every fault found; returns what is known of the package."""
    path = pathlib.Path(path)
    kind, v, bad = kind or path.name, version(), []
    if re.fullmatch(r"MPFever-\d[\w.]*\.zip", kind):
        kind = WINDOWS
    if kind not in PACKAGES:
        raise Bad("%s: not the name of a package (%s, MPFever-%s.zip)" % (kind, ", ".join(PACKAGES), v))
    try:
        files = read(path)
    except Bad as e:
        raise Bad("%s: %s" % (path.name, e))

    def need(ok, what):
        if not ok:
            bad.append(what)
        return ok
    top = "MPFever.app" if "macOS" in kind else "MPFever"
    need({n.split("/")[0] for n in files} == {top}, "everything must be in %s/: %s" % (top, sorted({n.split("/")[0] for n in files})[:5]))
    base = top + ("/Contents/Resources/" if "macOS" in kind else "/")
    at = lambda n: files.get(base + n, (None, None))[1]

    must = ["winhttp.dll", "mpfever_sigs.txt"] + list(DOCS)
    if kind == WINDOWS:
        must += ["MPFever.exe", "MPFever.exe.config"]
    else:
        must += ["BUILD-INFO.txt", "licences/THIRD-PARTY.txt", "native/mpfever_sigs_unix.txt"]
        must += ["MPFever", "native/libmpfever.so", "libSkiaSharp.so", "libHarfBuzzSharp.so", "README-LINUX.txt", "add-to-menu.sh", "mpfever.desktop", "mpfever.png"] if kind == LINUX \
            else ["native/libmpfever.dylib", "README-MACOS.txt", "MPFever.icns"]
    for n in must:
        need(at(n), "missing or empty: " + n)
    for n in files:
        need(not re.search(r"(\.pdb|\.log|\.dSYM.*|\.DS_Store|/mpfever_settings\.txt|\.properties|/secret\.key)$", n) and "/logs/" not in n, "must not be shipped: " + n)

    # the mod: this repository's files, no more, no less (a Windows checkout has CRLF)
    src = ROOT / "mod"
    tracked = {"mod/" + p.relative_to(src).as_posix(): p.read_bytes() for p in src.rglob("*") if p.is_file()}
    have = {n[len(base):]: d for n, (_, d) in files.items() if n.startswith(base + "mod/")}
    need(set(have) == set(tracked), "mod/: not the repository's files: %s" % sorted(set(have) ^ set(tracked))[:5])
    differ = [n for n in have if n in tracked and lf(have[n]) != lf(tracked[n])]
    need(not differ, "mod/: another content than the repository's: %s" % differ[:5])
    m = re.search(rb'C\.MODVERSION = "([^"]+)"', have.get("mod/mpfever_1/content/mpfever_common.lua", b""))
    need(m and m.group(1).decode() == v, "the mod's version is not " + v)

    info = {"package": path.name, "version": v}
    dll = at("winhttp.dll")
    if dll:
        info["dll"] = hashlib.sha256(dll).hexdigest()
        try:
            info["compiler"] = check_winhttp(dll, v)
        except Bad as e:
            bad.append(str(e))
    if at("MPFever.exe"):
        need(at("MPFever.exe")[:2] == b"MZ" and pe_version(at("MPFever.exe")) == v, "MPFever.exe is of version %s, not %s" % (pe_version(at("MPFever.exe")), v))
    if at("BUILD-INFO.txt"):
        b = dict(l.split(": ", 1) for l in at("BUILD-INFO.txt").decode("utf-8").splitlines() if ": " in l)
        info["signed"] = b.get("signature", "")
        need(b.get("version") == v, "BUILD-INFO.txt says version %s, not %s" % (b.get("version"), v))
        need(b.get("winhttp.dll sha256") == info.get("dll"), "BUILD-INFO.txt speaks of another winhttp.dll")
        need(re.search("NOT TESTED WITH THE GAME", (at("README-LINUX.txt") or at("README-MACOS.txt") or b"").decode("utf-8")), "the readme does not say what was not tested")

    if kind == LINUX:
        for n, (mode, d) in files.items():
            if d[:4] == b"\x7fELF":
                need(d[4] == 2 and struct.unpack("<H", d[18:20])[0] == 62, n + ": not x86-64")
        so = at("native/libmpfever.so") or b""
        glibc = [tuple(int(x) for x in g.split(b".")) for g in re.findall(rb"\0GLIBC_(\d+(?:\.\d+)+)(?=\0)", so)]
        need(so[:4] == b"\x7fELF" and glibc and max(glibc) <= GLIBC_MAX,
             "libmpfever.so needs glibc %s: more than the Steam runtime's %d.%d" % ((".".join(map(str, max(glibc))) if glibc else "?",) + GLIBC_MAX))
    if "macOS" in kind:
        arch = "arm64" if kind == MAC_ARM else "x64"
        c = top + "/Contents/"
        need(at("MPFever.icns") and at("MPFever.icns")[:4] == b"icns", "MPFever.icns is not an icon")
        for n in ("MacOS/MPFever", "MacOS/libSkiaSharp.dylib", "MacOS/libHarfBuzzSharp.dylib", "MacOS/libAvaloniaNative.dylib", "Resources/native/libmpfever.dylib"):
            got = macho(files.get(c + n, (0, b""))[1])
            if need(arch in got, "%s: missing, or not for %s" % (n, arch)):
                need(got[arch], n + ": not signed")
        need(c + "_CodeSignature/CodeResources" in files, "the application is not signed as a whole")
        loose = [n for n, (_, d) in files.items() if n.startswith(c + "MacOS/") and not macho(d)]
        need(not loose, "only programs and libraries go into Contents/MacOS: %s" % loose[:3])
        try:
            p = plistlib.loads(files.get(c + "Info.plist", (0, b""))[1])
            need(p["CFBundleShortVersionString"] == v and p["CFBundleVersion"] == v, "Info.plist: not version " + v)
            need(p["CFBundleExecutable"] == "MPFever" and p["CFBundleIconFile"] and "@" not in str(p), "Info.plist: a field is wrong")
        except Exception as e:
            bad.append("Info.plist: %r" % e)
    if kind != WINDOWS:
        for n, (mode, d) in files.items():
            want = 0o755 if is_program(n, d) else 0o644
            need(mode == want, "%s: mode %s, not %o" % (n, "none" if mode is None else "%o" % mode, want))
    if bad:
        raise Bad("%s:\n  %s" % (path.name, "\n  ".join(bad)))
    info["files"], info["size"] = len(files), path.stat().st_size
    return info


# ---------------------------------------------------------------- a release

def updater_takes(names, server=False):
    """The archive the updaters up to 0.9.0 take: the first MPFever*.zip of GitHub's list, which is sorted by name."""
    zips = [n for n in sorted(names) if n.lower().startswith("mpfever") and n.lower().endswith(".zip")]
    return next((n for n in zips if n.lower().endswith("-server.zip") == server), None)


def sha(path):
    return hashlib.sha256(pathlib.Path(path).read_bytes()).hexdigest()


def collect(sources, out, allow_missing, allow_llvm):
    v, out = version(), pathlib.Path(out)
    players, server = "MPFever-%s.zip" % v, "MPFever-%s-server.zip" % v
    others = {server, "mpfever_%s_amd64.deb" % v, "Relay-MPFever-%s-linux-x64.tar.gz" % v, "Relay-MPFever-%s-win-x64.zip" % v}
    found = {}
    for s in sources:
        if not pathlib.Path(s).is_dir():
            raise Bad("no folder %s" % s)
        for p in sorted(pathlib.Path(s).rglob("*")):
            if not p.is_file() or not re.search(r"\.(zip|deb|dmg|tar\.gz)$", p.name) or p.resolve().parent == out.resolve():
                continue
            if p.name.startswith("MPFever-ServerList-"):
                continue        # (the public server list's service, for its own PC: never published with the players' archives)
            if p.name not in others and p.name != players and p.name not in PACKAGES + tuple(IMAGES.values()):
                raise Bad("%s has no place in a release of version %s" % (p, v))
            if p.name in found and sha(p) != sha(found[p.name]):
                raise Bad("two different %s: %s and %s" % (p.name, found[p.name], p))
            found.setdefault(p.name, p)
    # one Windows archive under two names: MPFever-<version>.zip is the one the updater of installed MPFevers takes
    for a, b in ((players, WINDOWS), (WINDOWS, players)):
        if a in found:
            found.setdefault(b, found[a])
    missing = [n for n in PACKAGES + tuple(IMAGES.values()) + (players,) if n not in found]
    if missing and not allow_missing:
        raise Bad("missing: " + ", ".join(missing))
    if not found:
        raise Bad("no package in " + ", ".join(map(str, sources)))
    if players in found and sha(found[players]) != sha(found[WINDOWS]):
        raise Bad("%s and %s are not the same archive" % (players, WINDOWS))
    infos, bad = {}, []
    for n in PACKAGES:
        if n in found:
            try:
                infos[n] = check(found[n], n)
                print("ok    %s: %d files, winhttp.dll by %s" % (n, infos[n]["files"], infos[n]["compiler"]))
            except Bad as e:
                bad.append(str(e))
    for n in IMAGES.values():
        if n in found:
            with open(found[n], "rb") as f:
                f.seek(max(0, found[n].stat().st_size - 512))
                if f.read(4) != b"koly":
                    bad.append("%s: not a disk image, or cut short" % n)
    if bad:
        raise Bad("\n".join(bad))
    if len({i["dll"] for i in infos.values()}) > 1:
        raise Bad("the packages do not hold the same winhttp.dll: " + ", ".join("%s %s" % (n, i["dll"][:12]) for n, i in infos.items()))
    if any(i["compiler"] != "msvc" for i in infos.values()) and not allow_llvm:
        raise Bad("winhttp.dll was not made by MSVC: a release needs the Windows build's (--allow-llvm-winhttp for a test)")
    if players in found and (updater_takes(found) != players or server in found and updater_takes(found, True) != server):
        raise Bad("the updater of old MPFevers would take %s" % updater_takes(found))

    out.mkdir(parents=True, exist_ok=True)
    for p in out.iterdir():
        raise Bad("%s is not empty (%s): give a new folder" % (out, p.name))
    for n, p in found.items():
        shutil.copyfile(p, out / n)
    sums = "".join("%s  %s\n" % (sha(out / n), n) for n in sorted(found))
    (out / "SHA256SUMS").write_bytes(sums.encode())
    (out / "RELEASE_NOTES.md").write_bytes(notes(v, found, infos, missing).encode("utf-8"))
    print("collected: %s, %d files%s" % (out, len(found) + 2, " (missing: %s)" % ", ".join(missing) if missing else ""))


def notes(v, found, infos, missing):
    log = (ROOT / "docs" / "CHANGELOG.txt").read_text(encoding="utf-8")
    m = re.search(r"^%s - [^\n]*\n(.*?)(?=^\d+\.\d+\.\d+\S* - |\Z)" % re.escape(v), log, re.M | re.S)
    what = {WINDOWS: "Windows 10 and 11", LINUX: "Linux, x86-64 (**experimental**)",
            IMAGES[MAC_ARM]: "macOS, Apple silicon (**experimental**)", IMAGES[MAC_X64]: "macOS, Intel (**experimental**)",
            MAC_ARM: "the same application, for MPFever's updater (Apple silicon)", MAC_X64: "the same application, for MPFever's updater (Intel)",
            "MPFever-%s.zip" % v: "the same file as MPFever-Windows-x64.zip, under the name MPFever's updater looks for",
            "MPFever-%s-server.zip" % v: "the dedicated server, Windows", "mpfever_%s_amd64.deb" % v: "Linux, the same program as a Debian/Ubuntu package (**experimental**)"}
    l = ["# MPFever " + v, "", "| File | For |", "|---|---|"]
    l += ["| `%s` | %s |" % (n, what.get(n, "the relay (no game in it)")) for n in list(what) + sorted(set(found) - set(what)) if n in found]
    if missing:
        l += ["", "**Not complete, not for publication**: missing " + ", ".join("`%s`" % n for n in missing) + "."]
    if any(n in infos for n in (LINUX, MAC_ARM, MAC_X64)):
        l += ["", "## Linux and macOS: experimental, not tested with the game", "",
              "**Nobody has played a session with these packages yet.** They are published to be tried and reported on, not as ready to play.", "",
              "Tested by the build, for each package:", "",
              "- the program and the native library compile without a warning;",
              "- the finished package, unpacked again: `MPFever --version`, `--check` and the launcher's own tests (`--selftest`) run on that system;",
              "- the native library loads into a stand-in program (not the game).", "",
              "**Not** tested:", "",
              "- the start of Transport Fever 3 through Proton or Wine, or of its native Linux and macOS versions;",
              "- a real multiplayer session, with or without players on Windows;",
              "- savegames, resynchronisation and mods in the real game on these systems.", "",
              "To play with players on Windows, the **Windows** version of the game is needed (Proton or Wine); the native Mac version cannot do it yet."]
    for n in (MAC_ARM, MAC_X64):
        if n in infos and "notarised" not in infos[n]["signed"]:
            l += ["", "The macOS applications are signed ad hoc, without Apple's notarisation: at the first start, allow them in System Settings > Privacy & Security (\"Open Anyway\")."]
            break
    if any(i["compiler"] != "msvc" for i in infos.values()):
        l += ["", "**Test build, not for publication**: its `winhttp.dll` was made by LLVM, not by the Windows build."]
    l += ["", "Checksums: `SHA256SUMS` (`sha256sum -c --ignore-missing SHA256SUMS`).", "", "## Changes", ""]
    l += ["```text", (m.group(1).strip("\n") if m else "see CHANGELOG.txt"), "```", ""]
    return "\n".join(l)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    s = a.add_subparsers(dest="do", required=True)
    s.add_parser("version")
    p = s.add_parser("take-winhttp"); p.add_argument("file"); p.add_argument("--out", required=True); p.add_argument("--with-mod", action="store_true")
    p = s.add_parser("licences"); p.add_argument("--assets", required=True); p.add_argument("--out", required=True)
    p = s.add_parser("pack"); p.add_argument("folder"); p.add_argument("out")
    p = s.add_parser("unpack"); p.add_argument("archive"); p.add_argument("folder")
    p = s.add_parser("check"); p.add_argument("package", nargs="+")
    p = s.add_parser("collect"); p.add_argument("--in", dest="sources", nargs="+", required=True); p.add_argument("--out", required=True)
    p.add_argument("--allow-missing", action="store_true"); p.add_argument("--allow-llvm-winhttp", action="store_true")
    o = a.parse_args()
    try:
        if o.do == "version":
            print(version())
        elif o.do == "take-winhttp":
            take_winhttp(o.file, o.out, o.with_mod)
        elif o.do == "licences":
            licences(o.assets, o.out)
        elif o.do == "pack":
            pack(o.folder, o.out)
        elif o.do == "unpack":
            unpack(o.archive, o.folder)
        elif o.do == "check":
            for f in o.package:
                i = check(f)
                print("ok    %s: MPFever %s, %d files, winhttp.dll by %s" % (f, i["version"], i["files"], i["compiler"]))
        else:
            collect(o.sources, o.out, o.allow_missing, o.allow_llvm_winhttp)
    except (Bad, FileNotFoundError) as e:
        print("package-release: " + str(e), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
