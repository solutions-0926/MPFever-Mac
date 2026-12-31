#!/usr/bin/env python3
"""Shared by tests/test_cross_launcher.py and tests/test_cross_session.py: builds desktop/MPFever.Tests for this system (.NET 10)
and, where Mono is there, the Windows launcher itself (launcher/, .NET Framework 4.8) with the shared part of those tests."""
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TESTS = os.path.join(ROOT, "desktop", "MPFever.Tests")


def reason_not_here():
    """Why these tests cannot run here, or None."""
    if not (sys.platform.startswith("linux") or sys.platform == "darwin"):
        return "the launcher of Linux and macOS is not run on this system"
    if not shutil.which("dotnet"):
        return "no dotnet"
    sdks = subprocess.run(["dotnet", "--list-sdks"], capture_output=True, text=True).stdout
    if not any(line.startswith("10.") for line in sdks.splitlines()):
        return "no .NET 10 SDK"
    return None


def build(project, *args):
    env = dict(os.environ, DOTNET_CLI_TELEMETRY_OPTOUT="1", DOTNET_NOLOGO="1", AVALONIA_TELEMETRY_OPTOUT="1", MSBUILDDISABLENODEREUSE="1")
    r = subprocess.run(["dotnet", "build", project, "-m:2", "-v", "q", "-nodeReuse:false", "-p:UseSharedCompilation=false", *args], capture_output=True, text=True, env=env)
    return r.returncode == 0, r.stdout[-3000:] + r.stderr[-1000:]


def build_cross():
    """The program of the tests for this system: its command, or None and the compiler's words."""
    ok, out = build(os.path.join(TESTS, "MPFever.Tests.csproj"), "-c", "Debug")
    return (["dotnet", os.path.join(TESTS, "bin", "Debug", "net10.0", "MPFever.Tests.dll")] if ok else None), out


def build_windows(tmp):
    """The Windows launcher (its sources copied to tmp, one attribute more so that the tests see its classes) and the shared tests
    beside it, as Mono's commands: (MPFever.exe, MPFever.Tests.exe), or None and the reason."""
    if not shutil.which("mono"):
        return None, "no mono"
    work = os.path.join(tmp, "windows")
    shutil.copytree(os.path.join(ROOT, "launcher"), os.path.join(work, "launcher"), ignore=shutil.ignore_patterns("bin", "obj"))
    for f in ("build.bat",):
        if os.path.exists(os.path.join(ROOT, f)):
            shutil.copy(os.path.join(ROOT, f), work)
    with open(os.path.join(work, "launcher", "VisibleForTests.cs"), "w") as f:
        f.write('[assembly: System.Runtime.CompilerServices.InternalsVisibleTo("MPFever.Tests")]\n')
    with open(os.path.join(work, "launcher", "Directory.Build.targets"), "w") as f:
        f.write('<Project><ItemGroup><PackageReference Include="Microsoft.NETFramework.ReferenceAssemblies" Version="1.0.3" PrivateAssets="all" /></ItemGroup></Project>\n')
    exe = os.path.join(work, "exe")
    ok, out = build(os.path.join(work, "launcher", "MPFever.csproj"), "-c", "Release", "-o", exe)
    if not ok:
        return None, out
    shutil.copytree(os.path.join(TESTS, "Windows"), os.path.join(work, "tests"), ignore=shutil.ignore_patterns("bin", "obj"))
    ok, out = build(os.path.join(work, "tests", "MPFever.Tests.csproj"), "-c", "Release", "-o", os.path.join(work, "both"),
                    "-p:SharedDir=" + os.path.join(TESTS, "Shared"), "-p:LauncherExe=" + os.path.join(exe, "MPFever.exe"))
    if not ok:
        return None, out
    return (["mono", os.path.join(exe, "MPFever.exe")], ["mono", os.path.join(work, "both", "MPFever.Tests.exe")]), ""


def home_env(tmp, name, **more):
    """An environment with a home of its own: nothing of the account that runs the tests is read or written."""
    home = os.path.join(tmp, "home-" + name)
    os.makedirs(os.path.join(home, "data"), exist_ok=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("MPFEVER_", "XDG_", "STEAM_", "WINE")) and k not in ("LC_ALL", "LC_NUMERIC")}
    env.update(HOME=home, MPFEVER_DATADIR=os.path.join(home, "data"), DOTNET_CLI_TELEMETRY_OPTOUT="1", DOTNET_NOLOGO="1", TMPDIR=home)
    env.update(more)
    return env
