# Test report of the Linux and macOS port

MPFever 0.9.17, 2026-12-31. Where: a Linux x86-64 container (Ubuntu 24.04, Wine 9.0, .NET 10, Mono, qemu for ARM64) and GitHub's
machines (`windows-2022`, `ubuntu-24.04`, `macos-15` on Apple Silicon, `macos-15-intel`). **None of them has Transport Fever 3.**

* **PASS**: done and seen to work. **FAIL**: done, does not work.
* **BLOCKED**: cannot be done without something that is missing (named). **NOT TESTED**: could be done, was not.

A "stand-in" is a small program of ours in the game's place. It proves that MPFever's side works. It proves nothing about the game.

## The five levels

| | Windows x64 | Linux x64 (Windows game, Proton or Wine) | Linux x64 (native game) | macOS ARM64 | macOS x64 |
|---|---|---|---|---|---|
| 1. Compiles, package made | PASS | PASS | PASS | PASS | PASS |
| 2. Launcher starts | PASS (self-test; its window not looked at) | PASS (window under Xvfb looked at) | same launcher | PASS (self-test; window opened, stayed 12 s, not looked at) | PASS (self-test; window opened, stayed 12 s, not looked at) |
| 3. Native library loads | PASS in upstream's releases; here NOT TESTED on Windows | PASS under Wine, in a stand-in | PASS in a stand-in | PASS in a stand-in | PASS in a stand-in |
| 4. Game starts with MPFever | BLOCKED: no game | BLOCKED: no game | BLOCKED: no game | BLOCKED: no game | BLOCKED: no game |
| 5. Multiplayer works in the game | BLOCKED: no game | BLOCKED: no game | BLOCKED: no game | BLOCKED: no game | BLOCKED: no game |

So no package is marked as ready to play.

## Sessions between systems

The launchers with each other: join, both players' actions, two transfers of the savegame (whole, then as differences), in sync at the
end. A script stands in for the game; the Windows launcher is the real `MPFever.exe`, run by Mono on Linux.

| Host + player | Launchers and protocol | With the game |
|---|---|---|
| Windows + Windows | PASS (upstream's tests) | BLOCKED |
| Linux + Linux | PASS | BLOCKED |
| Linux hosts, Windows joins | PASS | BLOCKED |
| Windows hosts, Linux joins | PASS | BLOCKED |
| macOS + Windows, macOS + Linux, all three | NOT TESTED (the Mac launcher's self-test joins itself) | BLOCKED |
| native game + Windows game | PASS: refused at the door, with the reason | does not apply |

## What was run

| Test | Result |
|---|---|
| Launcher's self-test, .NET 10: Linux | PASS |
| Launcher's self-test: Windows (`MPFever.exe --selftest`, .NET Framework 4.8) | PASS |
| Launcher's self-test, .NET 10: macOS x64 | PASS |
| Launcher's self-test, .NET 10: macOS ARM64 | PASS |
| Platform layer: Steam, Proton, Heroic, bottles, files, secrets (`desktop/MPFever.Tests`), on Linux and both Macs, with made-up folders | PASS |
| Checksums, order, savegame packing: .NET 10 against .NET Framework on Mono (`tests/test_cross_launcher.py`) | PASS |
| Whole session of two launchers (`tests/test_cross_session.py`) | PASS |
| Dedicated server under Wine and Xvfb with a stand-in: settings, start, console, save, crash and restart, SIGTERM, Ctrl+C (`tests/test_linux_server.py`) | PASS |
| `libmpfever.so` x86-64: loading, sleep outside a session, unknown build, signatures, mathematics | PASS |
| `libmpfever.so` ARM64 (qemu) | PASS |
| `libmpfever.dylib` ARM64 and x86-64, on Macs: the same, and Lua's seed on memory laid out as the game's | PASS |
| The menu's hook (`lua_load`) in programs with a real Lua 5.2, ARM64 under qemu, five ways of compiling | PASS |
| The menu's hook in the real Mac game | NOT TESTED |
| `winhttp.dll` under Wine in a stand-in: loaded, passes calls on, mathematics | PASS |
| Same bits of 31 mathematical functions, 60,000 inputs each: PE x64, ELF x64, ELF ARM64, Mach-O | PASS |
| Relay's self-test (178 checks): Linux, Windows; Docker image built | PASS |
| `tests/run_all.py` on Windows | PASS (462 of 462). On Linux: 443 of 461; the 18 others need Windows and fail there without this port too |
| systemd unit | `systemd-analyze verify` PASS; NOT TESTED as a running service |
| macOS packages: signature (ad hoc) intact after unpacking | PASS (ARM64, x64) |
| `.deb` | contents PASS; NOT TESTED installed with apt |

## Not tested

* Anything with the real game: its start under Proton, Wine or CrossOver, `winhttp.dll`'s hooks there, savegames, memory, drifts.
* Simulation determinism between a Windows PC and Proton: it follows from the same executable and module; it was not measured.
* Steam invitations and Steam networking under Proton; Steam Deck; Heroic with a real installation.
* CrossOver and Whisky: only finding a bottle was tested, with made-up folders.
* `libmpfever.dylib` in the real Mac game. Older probes of this repository (branch `mac-wine-support`) report that loading this way and
  changing Lua's seed worked there with build 26129055; that is their result, not one of this port.
* Signing with an Apple Developer ID and notarisation: no certificate.
* A published release, and an update from one.
