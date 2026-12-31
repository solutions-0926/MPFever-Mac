# MPFever on Linux and macOS

What runs where, how it was ported, and what has **not** been tested. The measured results are in
[TEST_REPORT.md](TEST_REPORT.md), the build in [BUILDING.md](BUILDING.md), the native modules in
[NATIVE_INTEGRATION.md](NATIVE_INTEGRATION.md), the server in [LINUX-SERVER.md](LINUX-SERVER.md).

> Played with the real game so far: the native Mac game as host and a Windows game, over Steam. Joining, loading and starting worked,
> then the two worlds drifted apart and were resynchronised ([NATIVE_INTEGRATION.md](NATIVE_INTEGRATION.md)). Nothing else that needs
> the game is tested; it is marked **not tested** below.

## Which game to use

Transport Fever 3 exists as a Windows build and as native builds for Linux and for Macs with Apple Silicon. MPFever's
multiplayer needs every player's game to compute **exactly** the same world. Two different builds do not: other compiler, other
C++ library, other random distributions (upstream found it with the native Linux game, see [DOCKER-SERVER.md](DOCKER-SERVER.md)).
Therefore:

| Your computer | To play with everybody | How |
|---|---|---|
| Linux, Steam | the **Windows** game under **Proton** | Steam > the game > Properties > Compatibility > a Proton version. Start it once from Steam, up to its menu, then start MPFever |
| Linux, GOG or Epic | the Windows game in **Heroic** (its Wine or Proton is used), or your own Wine | settings `winebin=`, `wineprefix=` in `mpfever_settings.txt` |
| Steam Deck | as Linux with Proton, in desktop mode | the game itself is not rated for the Deck: not tested |
| Mac | the Windows game in a bottle of **CrossOver** or Whisky, with the Windows Steam in the same bottle | MPFever finds the bottle, starts its Steam and the game. Not tested; the game's graphics there are unknown |
| Linux or Mac, native game | only players with the **same** native build | experimental: MPFever's engine hooks are off there, expect drifts |

The host refuses a player whose build computes another world, before the savegame is sent, and says why.

### Steam's way of starting (also for Steam as a flatpak)

MPFever starts Proton as Steam does. If Steam should start it instead, use this launch option (the game's Properties):

```
/path/to/MPFever --steam %command%
```

## Which sessions can work

"Same simulation" is the condition; "tested with the game" is empty on purpose.

| Session | Same simulation? | Protocol tested without the game | Tested with the game |
|---|---|---|---|
| Windows + Windows | yes, as before | yes (upstream's own tests) | not by this port |
| Linux (Proton) + Windows | yes: the same `TransportFever3.exe`, the same `winhttp.dll` | see TEST_REPORT.md | **no** |
| Linux (Proton) + Linux (Proton) | yes | see TEST_REPORT.md | **no** |
| macOS (CrossOver) + Windows or Linux | should be; Rosetta computes SSE2 as x86-64 does, unverified for this game | the launcher's part only | **no** |
| Linux native + Linux native | same build: possible, hooks off | launcher's part only | **no** |
| macOS native + macOS native | same build: possible, hooks off | launcher's part only | **no** |
| macOS native + Windows | **unknown**: let together as a test, with a warning (`MPFEVER_MIXSIM=0` refuses); hooks off on the Mac | the launchers with each other, the Mac's build only named | **no** |
| Linux native + the Windows build, or Linux native + macOS native | **no**: refused at the door | the refusal is tested | does not apply |

## Porting matrix

What the Windows program used, and what it became. "Shared" is the same source file in both programs.

| Part | Windows | Linux, macOS | State |
|---|---|---|---|
| Launcher logic, protocol, relay client, resynchronisation, server (`launcher/*.cs`) | .NET Framework 4.8 | **shared**, compiled for .NET 10 with `MPF_CROSS` | done |
| Windows (`System.Windows.Forms`, `System.Drawing`) | WinForms | a small model of them (`desktop/MPFever.Core/Compat`) drawn by Avalonia (`desktop/MPFever.App`) | done |
| Steam's folder (registry) | `HKCU\Software\Valve\Steam` | `~/.steam`, `~/.local/share/Steam`, flatpak, Debian; `~/Library/Application Support/Steam` | done |
| Steam libraries, which Proton | `libraryfolders.vdf` | the same file, `config.vdf` (CompatToolMapping), `compatdata/3493540/pfx` | done |
| GOG, Epic | registry, Epic manifests | Heroic's lists and its Wine settings | done |
| Game's executable | `TransportFever3.exe` | PE, ELF or Mach-O told apart by content | done |
| Start of the game | `CreateProcess` | Proton in Steam's runtime, Wine, CrossOver, Whisky, or the native program | done, game not tested |
| Session folder | `%TEMP%` | `C:\mpfever\sessions` in the game's prefix, so both sides see it | done |
| Savegames, mods, mod.io | `%USERPROFILE%`, Steam's `userdata` | the same places mapped into the prefix or Steam's folder | done |
| Processes, memory, processor (WMI, `kernel32`) | Win32 | `/proc`, `ps`, `sysctl` | done |
| Saved secrets (DPAPI) | per Windows account | AES key in a file only the user can read (0600). Weaker than a keyring; said here | done |
| Explorer, Notepad, URLs | shell | `xdg-open`, `open` | done |
| Update | `MPFever-<version>.zip` | the package of this system from the repository that built it; an installation the user cannot write to only gets a notice | done |
| `winhttp.dll` in the Windows game | loaded by the import table | the same file, `WINEDLLOVERRIDES=winhttp=n,b` | loading tested with Wine and a stand-in program |
| Engine hooks (`mpfever_native.cpp`, `mpf_steamnet.cpp`) | addresses and signatures of the Windows build, MSVC x64 calling convention | unchanged in the Windows game; **none** in a native game | blocked: no validated address |
| Mathematics (`mpf_math.cpp`) | import table | **shared**; `LD_PRELOAD` and dyld interposing, by names | done, same bits on x64 and ARM64 |
| `mpf_math_asm.asm` | `sqrtsd` | the compiler's square root (`sqrtsd`, `fsqrt`): exactly rounded by IEEE 754 | done |
| Main menu's Multiplayer page | made by `winhttp.dll` | Windows game: the same. Native game: the launcher's Host / Join card | done, game not tested |
| Steam invitations and Steam networking | inside the Windows game (`mpf_steamnet.cpp`) | under Proton the same code runs with Proton's Steam bridge; native: IP, or a relay | not tested |
| Dedicated server | `MPFever.exe --server` | the same server without a window, JSON settings, systemd ([LINUX-SERVER.md](LINUX-SERVER.md)) | done, game not tested |
| Mod (`mod/mpfever_1`) | Lua | **shared**; file names corrected for a native game | done |

## Compatibility of the network protocol

Unchanged: it is 0.9.17's. A player of a native build adds a field `sim` to "join" and "welcome" (`launcher/Sim.cs`); the Windows
build, under Proton and Wine too, sends nothing new and works with the released 0.9.17. The versions are still compared as before.

## Dependencies

| What | Where | Licence |
|---|---|---|
| .NET 10 runtime (inside the packages) | launcher | MIT |
| Avalonia 11, Skia, HarfBuzz, Inter (font) | launcher's windows | MIT, BSD-3, MIT, OFL |
| Proton, or Wine 9 or later, or CrossOver | to run the Windows game; not included | their own |
| X11 or XWayland, fontconfig | launcher's windows on Linux | system |
| Xvfb | dedicated server without a display; not included | MIT |
| Build only | .NET 10 SDK, CMake 3.20, a C++17 compiler; Visual Studio or LLVM for `winhttp.dll` | |

## macOS: signatures and protections

* MPFever never asks to turn off System Integrity Protection, Gatekeeper or the library validation, and does not need it for the
  Windows game in CrossOver.
* A native game signed with the Hardened Runtime and without the entitlement `com.apple.security.cs.allow-dyld-environment-variables`
  ignores `DYLD_INSERT_LIBRARIES`: `libmpfever.dylib` is then simply not loaded, and the launcher runs without it. MPFever does not
  re-sign the game. Build 26129055 was signed ad hoc, without the Hardened Runtime: loading works there (see NATIVE_INTEGRATION.md).
* A package without an Apple Developer ID is signed ad hoc: the first start needs a right click > Open, or System Settings >
  Privacy & Security > Open Anyway.
* The native game exists for Apple Silicon only. `MPFever-macOS-x64.zip` is for Intel Macs that run the Windows game.

## Remaining limits

1. A Mac and a Windows game in one session drift apart; under Linux, Proton, Wine or CrossOver no session was played with the real game.
2. No engine hook in native games (the menu page and Lua's hash seed aside), and none is guessed. What is
   needed: a native build, its signatures found and checked in the running game, then hooks for its calling convention (System V,
   ARM64).
3. No official plug-in interface for native code is known; the documented Lua mod interface is what the mod uses already.
4. The game needs a display server even as a dedicated server (Xvfb is enough) and a Vulkan driver.
5. Steam invitations and networking through Steam under Proton: not tested; IP and relay do not depend on it.
6. macOS: the launcher was used on one Mac with Apple Silicon (macOS 26.3.1); on others it ran on build machines only.
