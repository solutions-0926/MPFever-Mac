#!/usr/bin/env bash
# Builds and tests MPFever for Linux: release/MPFever-Linux-x64.tar.gz, and mpfever_<version>_amd64.deb where dpkg-deb is there.
# Nothing is put into release/ unless every step passed. See docs/BUILDING.md.
# shellcheck source=scripts/lib.sh
. "$(dirname "$0")/lib.sh"

usage() {
    cat <<USAGE
usage: scripts/build-linux.sh [options]
  --windows-zip FILE   the Windows release (MPFever-<version>.zip): its winhttp.dll and its mod go into the package (releases)
  --winhttp FILE       a winhttp.dll built on Windows
                       (neither: made here with clang-cl when LLVM is installed, else the build stops)
  --out DIR            where the packages go (release/)
  --jobs N             parallel jobs (2)
  --no-deb             no Debian package
  --no-window          do not open the launcher's window for the check (needs DISPLAY or Xvfb)
USAGE
}
DEB=1 WINDOW=1
while [ $# -gt 0 ]; do
    case "$1" in
        --windows-zip|--winhttp|--out|--jobs) [ $# -ge 2 ] || fail "$1 needs a value" ;;
    esac
    case "$1" in
        --windows-zip) WINDOWS_ZIP="$2"; shift ;;
        --winhttp) WINHTTP="$2"; shift ;;
        --out) OUT="$2"; shift ;;
        --jobs) JOBS="$2"; shift ;;
        --no-deb) DEB=0 ;;
        --no-window) WINDOW=0 ;;
        -h|--help) usage; exit 0 ;;
        *) usage >&2; fail "unknown option $1" ;;
    esac
    shift
done

step "tools"
[ "$(uname -s)" = Linux ] || fail "this script runs on Linux"
[ "$(uname -m)" = x86_64 ] || fail "only x86-64: Transport Fever 3 has no other Linux or Windows version"
need c++ "a C++ compiler (apt install g++)"
need ninja "Ninja (apt install ninja-build)"
check_common_tools
PACKAGE=MPFever-Linux-x64.tar.gz
DEB_FILE="mpfever_${VERSION}_amd64.deb"
BUILD="$ROOT/release/build-linux-x64"
new_dir "$BUILD"
mkdir -p "$BUILD/out" "$OUT"
OUT=$(cd "$OUT" && pwd)
rm -f "${OUT:?}/$PACKAGE" "${OUT:?}/$DEB_FILE"
say "MPFever $VERSION, commit $COMMIT"

get_winhttp

step "native library"
cmake -S "$ROOT/native" -B "$BUILD/native" -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_FLAGS=-ffile-prefix-map=$ROOT/=/_/"
cmake --build "$BUILD/native" -j "$JOBS"
native_tests "$BUILD/native"

core_tests
publish linux-x64

X=(env)
if [ $WINDOW = 1 ]; then
    if command -v xvfb-run >/dev/null 2>&1; then X=(xvfb-run -a)
    elif [ -z "${DISPLAY:-}" ]; then WINDOW=0; say "NOTE: no DISPLAY and no xvfb-run: the window is not tested"; fi
fi
# (what the package's readme says; the package only leaves this script when all of it passed)
{
    echo "  Tested by the build, on $(sed -n 's/^PRETTY_NAME="*\([^"]*\)"*$/\1/p' /etc/os-release): compiled without a warning; this package unpacked, then"
    echo "  MPFever --version, --check and --selftest; the native library loaded into a stand-in program (not the game)."
    if [ $WINE_TESTED = 1 ]; then echo "  winhttp.dll was loaded by a stand-in program under Wine."; fi
    if [ $WINDOW = 1 ]; then echo "  The launcher's window was opened."; else echo "  The launcher's window was not opened."; fi
    echo "  NOT tested: the start of Transport Fever 3 (Proton, Wine or native), a real multiplayer session, savegames and"
    echo "  mods in the real game."
} > "$BUILD/tested.txt"

D="$BUILD/MPFever"
mkdir "$D"
cp "$PUB"/* "$D/"
stage "$D" "$BUILD/native/libmpfever.so" README-LINUX.txt "Linux x86-64"
cp "$ROOT/scripts/linux/mpfever.desktop" "$ROOT/scripts/linux/add-to-menu.sh" "$D/"
python3 "$ROOT/tools/mkicon.py" "$ROOT/launcher/app.ico" "$D/mpfever.png"
python3 "$RELEASE_PY" pack "$D" "$BUILD/out/$PACKAGE"

smoke "$BUILD/out/$PACKAGE" MPFever/MPFever MPFever/native/libmpfever.so "$BUILD/native/game/TransportFever3"
if [ $WINDOW = 1 ]; then window "${X[@]}" "$SMOKE/unpacked/MPFever/MPFever"; fi

if [ $DEB = 1 ] && ! command -v dpkg-deb >/dev/null 2>&1; then DEB=0; say "NOTE: no dpkg-deb: no Debian package"; fi
if [ $DEB = 1 ]; then
    step "Debian package"
    # (in /opt/mpfever, which players cannot write: settings and logs then go to ~/.local/share/MPFever)
    R="$BUILD/deb"
    mkdir -p "$R/DEBIAN" "$R/opt" "$R/usr/bin" "$R/usr/share/applications" "$R/usr/share/icons/hicolor/256x256/apps" "$R/usr/share/doc/mpfever"
    mkdir "$R/opt/mpfever"
    tar -xzf "$BUILD/out/$PACKAGE" -C "$R/opt/mpfever" --strip-components=1 --exclude=MPFever/add-to-menu.sh --exclude=MPFever/mpfever.desktop
    ln -s /opt/mpfever/MPFever "$R/usr/bin/mpfever"
    sed -e 's|@EXEC@|/opt/mpfever/MPFever|' -e 's|@ICON@|mpfever|' "$ROOT/scripts/linux/mpfever.desktop" > "$R/usr/share/applications/mpfever.desktop"
    cp "$D/mpfever.png" "$R/usr/share/icons/hicolor/256x256/apps/mpfever.png"
    cp "$ROOT/NOTICE.txt" "$R/usr/share/doc/mpfever/copyright"
    cat > "$R/DEBIAN/control" <<CONTROL
Package: mpfever
Version: $VERSION
Architecture: amd64
Section: contrib/games
Priority: optional
Maintainer: dkdknight and the MPFever contributors <noreply@github.com>
Homepage: https://github.com/dkdknight/MPFever
Installed-Size: $(du -sk "$R/opt" | cut -f1)
Depends: libc6 (>= 2.27), libstdc++6, libssl3t64 | libssl3 | libssl1.1, libicu78 | libicu77 | libicu76 | libicu74 | libicu72 | libicu70 | libicu67 | libicu66, libfontconfig1, libx11-6, libice6, libsm6
Recommends: xdg-utils
Suggests: steam, wine, xvfb
Description: multiplayer for Transport Fever 3 (experimental)
 The MPFever launcher for Linux. Not tested with the game yet: see
 /opt/mpfever/README-LINUX.txt.
CONTROL
    find "$R" -type d -exec chmod 755 {} +
    find "$R/DEBIAN" "$R/usr/share" -type f -exec chmod 644 {} +
    DPKG_DEB_THREADS_MAX="$JOBS" dpkg-deb --root-owner-group -Zxz --build "$R" "$BUILD/out/$DEB_FILE"
    mkdir "$BUILD/deb-test"
    dpkg-deb -x "$BUILD/out/$DEB_FILE" "$BUILD/deb-test"
    [ "$(HOME="$SMOKE/home" "$BUILD/deb-test/opt/mpfever/MPFever" --version)" = "$VERSION" ] || fail "the program of the Debian package does not start"
    if command -v desktop-file-validate >/dev/null 2>&1; then desktop-file-validate "$BUILD/deb-test/usr/share/applications/mpfever.desktop"; fi
    say "--version: $VERSION"
fi

step "done"
mv "$BUILD/out/"* "$OUT/"
say "$OUT/$PACKAGE"
if [ $DEB = 1 ]; then say "$OUT/$DEB_FILE"; fi
say "winhttp.dll: $WINHTTP_FROM (compiler: $WINHTTP_BY)"
say "NOT tested with the game."
