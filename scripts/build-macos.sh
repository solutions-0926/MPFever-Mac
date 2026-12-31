#!/usr/bin/env bash
# Builds and tests MPFever for macOS: release/MPFever-macOS-arm64.dmg and .zip, or release/MPFever-macOS-x64.dmg and .zip
# (MPFever.app; the disk image is for the player, the archive for MPFever's updater).
# Nothing is put into release/ unless every step passed. See docs/BUILDING.md.
# shellcheck source=scripts/lib.sh
. "$(dirname "$0")/lib.sh"

usage() {
    cat <<USAGE
usage: scripts/build-macos.sh [arm64|x64] [options]        (this Mac's processor by default)
  --windows-zip FILE   the Windows release (MPFever-<version>.zip): its winhttp.dll and its mod go into the package (releases)
  --winhttp FILE       a winhttp.dll built on Windows
                       (neither: made here with clang-cl when LLVM is installed, else the build stops)
  --out DIR            where the package goes (release/)
  --jobs N             parallel jobs (2)
  --window             open the launcher's window for the check
  --incomplete         on Linux too: the .NET part and the application's folder only, unsigned, untested and without the native
                       library, left in release/build-macos-<processor>/MPFever.app. Never a package

Signature: ad hoc, unless the environment gives a Developer ID:
  MACOS_SIGN_IDENTITY        "Developer ID Application: Name (TEAM)", in the keychain: signed with the hardened runtime
  MACOS_NOTARY_PROFILE       a profile of "xcrun notarytool store-credentials": notarised by Apple and stapled; or
  MACOS_NOTARY_KEY, MACOS_NOTARY_KEY_ID, MACOS_NOTARY_ISSUER    an App Store Connect API key (a .p8 file, its id, its issuer)
USAGE
}
ARCH="" WINDOW=0 INCOMPLETE=0
while [ $# -gt 0 ]; do
    case "$1" in
        --windows-zip|--winhttp|--out|--jobs) [ $# -ge 2 ] || fail "$1 needs a value" ;;
    esac
    case "$1" in
        arm64|x64) ARCH="$1" ;;
        --windows-zip) WINDOWS_ZIP="$2"; shift ;;
        --winhttp) WINHTTP="$2"; shift ;;
        --out) OUT="$2"; shift ;;
        --jobs) JOBS="$2"; shift ;;
        --window) WINDOW=1 ;;
        --incomplete) INCOMPLETE=1 ;;
        -h|--help) usage; exit 0 ;;
        *) usage >&2; fail "unknown option $1" ;;
    esac
    shift
done

step "tools"
# (what .NET 10 supports; the native library is compiled for it too)
MIN_MACOS=14.0
# (Homebrew's LLVM, for winhttp.dll: not in the PATH by itself)
for d in /opt/homebrew/opt/llvm/bin /opt/homebrew/opt/lld/bin /usr/local/opt/llvm/bin /usr/local/opt/lld/bin; do if [ -d "$d" ]; then PATH="$PATH:$d"; fi; done
if [ $INCOMPLETE = 0 ]; then
    [ "$(uname -s)" = Darwin ] || fail "a package for macOS is built on macOS (elsewhere: --incomplete, for the .NET part alone)"
    need c++ "Apple's command line tools (xcode-select --install)"
    need codesign "Apple's command line tools (xcode-select --install)"
    need ninja "Ninja (brew install ninja)"
    HOST=$(if [ "$(sysctl -n hw.optional.arm64 2>/dev/null || echo 0)" = 1 ]; then echo arm64; else echo x64; fi)
    ARCH="${ARCH:-$HOST}"
    if [ "$ARCH" = arm64 ] && [ "$HOST" = x64 ]; then fail "an Intel Mac cannot run the arm64 program: its tests need a Mac with Apple silicon"; fi
    if [ "$ARCH" = x64 ] && [ "$HOST" = arm64 ]; then arch -x86_64 /usr/bin/true 2>/dev/null || fail "Rosetta is needed to test the x64 program (softwareupdate --install-rosetta)"; fi
fi
ARCH="${ARCH:-arm64}"
check_common_tools
NOTARY=()
SIGN="${MACOS_SIGN_IDENTITY:-}"
if [ -n "${MACOS_NOTARY_PROFILE:-}" ]; then NOTARY=(--keychain-profile "$MACOS_NOTARY_PROFILE")
elif [ -n "${MACOS_NOTARY_KEY:-}" ]; then NOTARY=(--key "$MACOS_NOTARY_KEY" --key-id "${MACOS_NOTARY_KEY_ID:?needed with MACOS_NOTARY_KEY}" --issuer "${MACOS_NOTARY_ISSUER:?needed with MACOS_NOTARY_KEY}"); fi
[ ${#NOTARY[@]} -eq 0 ] || [ -n "$SIGN" ] || fail "notarisation needs MACOS_SIGN_IDENTITY too"
if [ -z "$SIGN" ]; then SIGNED="ad hoc (no Apple developer certificate, not notarised)"
elif [ ${#NOTARY[@]} -eq 0 ]; then SIGNED="Developer ID, without Apple's check"
else SIGNED="Developer ID, notarised by Apple"; fi
if [ $INCOMPLETE = 1 ]; then SIGNED="none"; fi

PACKAGE="MPFever-macOS-$ARCH.zip" IMAGE="MPFever-macOS-$ARCH.dmg"
BUILD="$ROOT/release/build-macos-$ARCH"
new_dir "$BUILD"
mkdir -p "$BUILD/out" "$OUT"
OUT=$(cd "$OUT" && pwd)
rm -f "${OUT:?}/$PACKAGE" "${OUT:?}/$IMAGE"
say "MPFever $VERSION for macOS $ARCH, commit $COMMIT; signature: $SIGNED"

get_winhttp

LIB=""
if [ $INCOMPLETE = 0 ]; then
    step "native library"
    cmake -S "$ROOT/native" -B "$BUILD/native" -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_FLAGS=-ffile-prefix-map=$ROOT/=/_/" \
        "-DCMAKE_OSX_DEPLOYMENT_TARGET=$MIN_MACOS" "-DCMAKE_OSX_ARCHITECTURES=$(if [ "$ARCH" = x64 ]; then echo x86_64; else echo arm64; fi)"
    cmake --build "$BUILD/native" -j "$JOBS"
    native_tests "$BUILD/native"
    LIB="$BUILD/native/libmpfever.dylib"
    core_tests
fi
publish "osx-$ARCH"

if [ $INCOMPLETE = 1 ]; then echo "  NOTHING was tested: an incomplete build, not a package." > "$BUILD/tested.txt"
else
    {
        echo "  Tested by the build, on macOS $(sw_vers -productVersion)$(if [ "$ARCH" != "$HOST" ]; then echo " (Apple silicon, through Rosetta)"; fi): compiled without a warning; this package"
        echo "  unpacked, then MPFever --version, --check and --selftest; the native library loaded into a stand-in program"
        echo "  (not the game)."
        if [ $WINDOW = 1 ]; then echo "  The launcher's window was opened."; else echo "  The launcher's window was not opened."; fi
        echo "  NOT tested: the start of Transport Fever 3 (CrossOver, Wine or native), a real multiplayer session, savegames"
        echo "  and mods in the real game."
    } > "$BUILD/tested.txt"
fi

APP="$BUILD/MPFever.app"
C="$APP/Contents"
mkdir -p "$C/MacOS" "$C/Resources"
cp "$PUB"/* "$C/MacOS/"
stage "$C/Resources" "$LIB" README-MACOS.txt "macOS $ARCH"
fill "$ROOT/scripts/macos/Info.plist" "$C/Info.plist"
printf 'APPL????' > "$C/PkgInfo"
python3 "$ROOT/tools/mkicon.py" "$ROOT/launcher/app.ico" "$C/Resources/MPFever.icns"
chmod 755 "$C/MacOS/"*

if [ $INCOMPLETE = 1 ]; then
    python3 -c 'import plistlib,sys; p=plistlib.load(open(sys.argv[1],"rb")); assert p["CFBundleVersion"]==sys.argv[2]' "$C/Info.plist" "$VERSION"
    step "done"
    say "$APP: INCOMPLETE (no native library, not signed, nothing tested). Not a package."
    exit 0
fi

# notarise FILE STAPLED: FILE sent to Apple, its answer attached to STAPLED
notarise() {
    # (notarytool ends with 0 for a refused program too: its answer is read)
    xcrun notarytool submit "$1" "${NOTARY[@]}" --wait --timeout 60m --output-format json > "$BUILD/notary.json"
    cat "$BUILD/notary.json"
    python3 -c 'import json,sys; sys.exit(json.load(open(sys.argv[1])).get("status") != "Accepted")' "$BUILD/notary.json" || fail "Apple did not accept $1: xcrun notarytool log <id> says why"
    xcrun stapler staple "$2"
    xcrun stapler validate "$2"
}

step "signature: $SIGNED"
plutil -lint "$C/Info.plist" "$ROOT/scripts/macos/entitlements.plist"
xattr -cr "$APP"
# (the libraries first, then the application, which signs its program. The hardened runtime only with a Developer ID: with an
# ad hoc signature it would refuse the program its own libraries)
if [ -n "$SIGN" ]; then
    codesign --force --timestamp --options runtime --sign "$SIGN" "$C/MacOS/"*.dylib "$C/Resources/native/libmpfever.dylib"
    codesign --force --timestamp --options runtime --entitlements "$ROOT/scripts/macos/entitlements.plist" --sign "$SIGN" "$APP"
else
    codesign --force --sign - "$C/MacOS/"*.dylib "$C/Resources/native/libmpfever.dylib"
    codesign --force --sign - "$APP"
fi
codesign --verify --strict --deep --verbose=2 "$APP"
if [ ${#NOTARY[@]} -gt 0 ]; then
    step "notarisation"
    ditto -c -k --keepParent "$APP" "$BUILD/notarise.zip"
    notarise "$BUILD/notarise.zip" "$APP"
    spctl --assess --type execute --verbose=2 "$APP"
fi
python3 "$RELEASE_PY" pack "$APP" "$BUILD/out/$PACKAGE"

smoke "$BUILD/out/$PACKAGE" MPFever.app/Contents/MacOS/MPFever MPFever.app/Contents/Resources/native/libmpfever.dylib "$BUILD/native/game/TransportFever3"
codesign --verify --strict --deep "$SMOKE/unpacked/MPFever.app"
say "signature: intact after unpacking"
if [ $WINDOW = 1 ]; then window "$SMOKE/unpacked/MPFever.app/Contents/MacOS/MPFever"; fi

step "disk image"
# (the window a player knows: the application, and the Applications folder to drag it to)
new_dir "$BUILD/image"
ditto "$APP" "$BUILD/image/MPFever.app"
ln -s /Applications "$BUILD/image/Applications"
cp "$C/Resources/README-MACOS.txt" "$BUILD/image/README.txt"
DMG="$BUILD/out/$IMAGE"
# (hdiutil says "Resource busy" now and then, when the system still looks at the new volume)
for try in 1 2 3; do
    if hdiutil create -quiet -ov -volname "MPFever $VERSION" -srcfolder "$BUILD/image" -fs HFS+ -format UDZO "$DMG"; then break; fi
    [ $try -lt 3 ] || fail "hdiutil could not make the disk image"
    sleep 5
done
if [ -n "$SIGN" ]; then codesign --force --timestamp --sign "$SIGN" "$DMG"; fi
if [ ${#NOTARY[@]} -gt 0 ]; then notarise "$DMG" "$DMG"; fi

step "check of the disk image"
hdiutil verify -quiet "$DMG"
new_dir "$BUILD/volume"; new_dir "$BUILD/installed"
detach() { hdiutil detach -quiet "$BUILD/volume" || { sleep 3; hdiutil detach -quiet -force "$BUILD/volume"; }; }
hdiutil attach -quiet -readonly -nobrowse -noautoopen -mountpoint "$BUILD/volume" "$DMG"
trap detach EXIT
[ "$(readlink "$BUILD/volume/Applications")" = /Applications ] || fail "no Applications folder in the disk image"
# (what the player does: the application copied out of the image)
ditto "$BUILD/volume/MPFever.app" "$BUILD/installed/MPFever.app"
detach; trap - EXIT
codesign --verify --strict --deep "$BUILD/installed/MPFever.app"
diff -r "$APP" "$BUILD/installed/MPFever.app" || fail "the application in the disk image is not the one that was tested"
mkdir -p "$BUILD/installed/home" "$BUILD/installed/data"
got=$(HOME="$BUILD/installed/home" MPFEVER_DATADIR="$BUILD/installed/data" limit 60 "$BUILD/installed/MPFever.app/Contents/MacOS/MPFever" --version) || fail "MPFever from the disk image does not start"
[ "$got" = "$VERSION" ] || fail "the program in the disk image says version $got"
say "disk image: opened, MPFever.app copied out of it: signature intact, starts (--version: $got), the same files as in the archive"

step "done"
mv "$BUILD/out/$PACKAGE" "$DMG" "$OUT/"
say "$OUT/$IMAGE"
say "$OUT/$PACKAGE"
say "winhttp.dll: $WINHTTP_FROM (compiler: $WINHTTP_BY)"
say "NOT tested with the game."
