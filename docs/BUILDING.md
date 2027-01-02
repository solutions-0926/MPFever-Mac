# Building the packages

One version for everything: `VERSION` in `build.bat`. Every script reads it there and checks it in what it made.

| Package | For | Made by | On |
|---|---|---|---|
| `MPFever-Windows-x64.zip`, `MPFever-<version>.zip` (the same file) | Windows | `scripts/build-windows.ps1` (runs `build.bat`) | Windows |
| `MPFever-Linux-x64.tar.gz`, `mpfever_<version>_amd64.deb` | Linux x86-64 | `scripts/build-linux.sh` | Linux x86-64 |
| `MPFever-macOS-arm64.dmg`, `.zip` (the same application; the `.zip` is for the updater) | Apple silicon | `scripts/build-macos.sh arm64` | Mac, Apple silicon |
| `MPFever-macOS-x64.dmg`, `.zip` | Intel Macs | `scripts/build-macos.sh x64` | Intel Mac, or Apple silicon with Rosetta |

`MPFever-<version>.zip` must be in **every** release: the updater of the installed Windows MPFevers takes that exact name. The
updaters up to 0.9.0 take the first `MPFever*.zip` of GitHub's list, sorted by name: digits come before letters, so they still take
it. `package-release.py collect` checks both.

## winhttp.dll comes from the Windows build

The Linux and macOS packages play with Windows players by running the **Windows** game under Proton, Wine or CrossOver, with the same
`winhttp.dll`. So a release's packages take it, and the mod, from the Windows archive:

```sh
scripts/build-linux.sh --windows-zip MPFever-0.9.20.zip        # or --winhttp native/out/winhttp.dll
scripts/build-macos.sh arm64 --windows-zip MPFever-0.9.20.zip
```

Without either option the script makes the DLL with LLVM (`clang-cl`), for tests; without LLVM it stops. The script's output and the
package's `BUILD-INFO.txt` say which one was used, and `collect` refuses one not made by MSVC.

## Tools

| | Needs |
|---|---|
| all | Python 3.8+, git, .NET SDK 10 (not for Windows), CMake 3.20+, Ninja |
| Windows | Visual Studio 2022 (*Desktop development with C++*, *.NET desktop development*), `pip install lupa` |
| Linux | `apt install g++ ninja-build cmake python3 git`; optional: `clang lld llvm` (winhttp.dll), `wine g++-mingw-w64-x86-64` (its test), `xvfb` (the window's test), `dpkg-deb` (.deb), `desktop-file-utils` |
| macOS | macOS 14+, `xcode-select --install`, `brew install cmake ninja`; optional: `brew install llvm lld` |

Each script checks its tools first, stops at the first failed step with a message and an exit code, and puts nothing into `release/`
(`--out`) before the end. Its working folder is `release/build-<system>/`.

## What a script tests

1. The native library: `ctest` (`native/tests/test_module.py`), and on Linux with Wine and MinGW the `winhttp.dll` too.
2. The archive's contents, modes, processors and versions (`package-release.py check`).
3. The archive unpacked again into a folder with a space in its name, with an empty home: `MPFever --version`, `--check` (exit
   code 3, "no game", is what a build computer gives), `--selftest`; the native library loaded into a stand-in program.
4. macOS: the disk image opened, the application copied out of it, its signature and files compared, `--version`.
5. The launcher's window opens and stays (Linux with Xvfb or a display; macOS with `--window`).

**None of this starts Transport Fever 3.** Each package's readme says what was tested and what was not; keep it so until a person has
played a session and that is written in `TEST_REPORT.md`.

## macOS: signature

By default the application is signed ad hoc: macOS then asks the player to allow it (System Settings > Privacy & Security > Open
Anyway). With an Apple Developer ID:

```sh
export MACOS_SIGN_IDENTITY="Developer ID Application: Name (TEAMID)"
export MACOS_NOTARY_PROFILE=mpfever       # xcrun notarytool store-credentials mpfever
# or MACOS_NOTARY_KEY=key.p8 MACOS_NOTARY_KEY_ID=... MACOS_NOTARY_ISSUER=...
scripts/build-macos.sh arm64 --windows-zip ...
```

The hardened runtime is used with a Developer ID only, with the two entitlements .NET needs to compile in memory
(`scripts/macos/entitlements.plist`). System Integrity Protection is never touched.

`scripts/build-macos.sh arm64 --incomplete` makes the .NET part and the application's folder on Linux too, unsigned and untested: a
check of the script, not a package.

## Reproducible archives

Names are sorted, owners left out, and every file has one date: `SOURCE_DATE_EPOCH`, else the last commit's. Two builds of one commit
with the same tools give the same Linux archive, byte for byte. macOS packages signed with a Developer ID hold the signature's time.

## A release

```sh
python3 scripts/package-release.py check <packages>
python3 scripts/package-release.py collect --in <folders> --out <new folder>
```

`collect` wants the four packages, checks them, checks that all hold the same `winhttp.dll`, and writes `SHA256SUMS` and
`RELEASE_NOTES.md`. `--allow-missing` and `--allow-llvm-winhttp` are for tests; the notes then say "not for publication".

On GitHub:

- **CI** (every push and pull request) builds the Windows archives as before, then calls **Packages** (`packages.yml`): Linux
  (`ubuntu-24.04`), macOS arm64 (`macos-15`) and x64 (`macos-15-intel`), each tested on its own system. Logs of a failed job are its
  artifact `log-...`; the packages are in `packages-all`.
- **Packages** can also be started by hand; it then makes the Windows archives itself.
- **Release build** (by hand) builds, signs and packs everything. Tick **draft** and its last job, the only one that writes to the
  releases, puts all archives, `SHA256SUMS` and the notes into one draft. A person tests and publishes it. Secrets for the macOS
  signature, all optional: `MACOS_CERTIFICATE_P12` (base64), `MACOS_CERTIFICATE_PASSWORD`, `MACOS_SIGN_IDENTITY`,
  `MACOS_NOTARY_KEY_P8`, `MACOS_NOTARY_KEY_ID`, `MACOS_NOTARY_ISSUER`.

A package asks for its updates the repository that built it (`GITHUB_REPOSITORY`; at home `MPFEVER_UPDATE_REPO=owner/name`, else
`dkdknight/MPFever`).

## Updates for the players

`launcher/UpdateSource.cs` says in one place where the launchers look for updates (this repository, test versions too) and which build of
this port it is: MPFever 0.9.20, revision 1 is `0.9.20.1`. The Windows launcher asks here as well, since the original's package cannot
play with a native Mac game. To move the updates to the original MPFever later, its comment says what to change.

To publish one: raise `Revision` (1 again with a new MPFever version) and write the version into the first line of
`.github/publish.txt`, the notes below it. The CI publishes it as a pre-release once every job is green; without that file nothing is.
