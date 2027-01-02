# shellcheck shell=bash disable=SC2034
# What build-linux.sh and build-macos.sh have in common (sourced, never run). bash 3.2: macOS has no newer one.
set -euo pipefail
ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
RELEASE_PY="$ROOT/scripts/package-release.py"
export AVALONIA_TELEMETRY_OPTOUT=1 DOTNET_CLI_TELEMETRY_OPTOUT=1 DOTNET_NOLOGO=1 DOTNET_SKIP_FIRST_TIME_EXPERIENCE=1
ME=$(basename "$0")
STEP="start"
JOBS=2
# the repository whose releases the program's updater asks: on GitHub the one that builds; empty: dkdknight/MPFever
UPDATE_REPO="${MPFEVER_UPDATE_REPO:-${GITHUB_REPOSITORY:-}}"
OUT="$ROOT/release"
WINE_TESTED=0
WINHTTP="" WINDOWS_ZIP="" WINHTTP_BY=""

step() { STEP="$*"; echo; echo "=== $*"; }
say() { echo "    $*"; }
fail() { trap - ERR; echo; echo "$ME: FAILED: $*" >&2; exit 1; }
trap 'fail "step \"$STEP\" (line $LINENO)"' ERR
set -E

# need <command> <how to get it>
need() { command -v "$1" >/dev/null 2>&1 || MISSING="${MISSING:-}
  $1: $2"; }
missing_tools() { [ -z "${MISSING:-}" ] || fail "tools missing:$MISSING"; }

# limit <seconds> <command...>: macOS has no timeout(1)
limit() {
    python3 -c '
import os, signal, subprocess, sys
p = subprocess.Popen(sys.argv[2:], start_new_session=True)
try: c = p.wait(float(sys.argv[1]))
except subprocess.TimeoutExpired:
    os.killpg(p.pid, signal.SIGTERM)
    try: p.wait(5)
    except subprocess.TimeoutExpired: os.killpg(p.pid, signal.SIGKILL); p.wait()
    print("stopped after " + sys.argv[1] + " s: " + sys.argv[2], file=sys.stderr); c = 124
sys.exit(c if c >= 0 else 128 - c)' "$@"
}

check_common_tools() {
    need python3 "Python 3.8 or later"
    need dotnet ".NET SDK 10 (https://dotnet.microsoft.com/download)"
    need git "git"
    need cmake "CMake 3.20 or later"
    missing_tools
    python3 -c 'import sys; sys.exit(sys.version_info < (3, 8))' || fail "Python 3.8 or later is needed"
    dotnet --list-sdks | grep -q '^10\.' || fail "the .NET SDK 10 is needed; found: $(dotnet --list-sdks | tr '\n' ' ')"
    VERSION=$(python3 "$RELEASE_PY" version) || fail "no version"
    if [ -z "${SOURCE_DATE_EPOCH:-}" ]; then SOURCE_DATE_EPOCH=$(git -C "$ROOT" log -1 --format=%ct 2>/dev/null || date +%s); fi
    export SOURCE_DATE_EPOCH
    COMMIT=$(git -C "$ROOT" rev-parse HEAD 2>/dev/null || echo unknown)
    if [ -n "$(git -C "$ROOT" status --porcelain 2>/dev/null)" ]; then COMMIT="$COMMIT, with changes not committed"; fi
}

has_clang_cl() {
    local v
    for v in "" -20 -19 -18 -17 -16; do if command -v "clang-cl$v" >/dev/null 2>&1; then return 0; fi; done
    return 1
}

# new_dir <folder>: empty, and made again
new_dir() { rm -rf "${1:?}"; mkdir -p "$1"; }

# The Windows module of the package: given (the release's, made by MSVC), or made here by LLVM.
get_winhttp() {
    step "winhttp.dll (the module of the Windows game)"
    WIN="$BUILD/windows"
    new_dir "$WIN"
    if [ -n "$WINDOWS_ZIP" ]; then
        WINHTTP_BY=$(python3 "$RELEASE_PY" take-winhttp "$WINDOWS_ZIP" --out "$WIN" --with-mod) || fail "no usable winhttp.dll in $WINDOWS_ZIP"
        WINHTTP_FROM="$(basename "$WINDOWS_ZIP")"
    elif [ -n "$WINHTTP" ]; then
        WINHTTP_BY=$(python3 "$RELEASE_PY" take-winhttp "$WINHTTP" --out "$WIN") || fail "$WINHTTP cannot be used"
        WINHTTP_FROM="$(basename "$WINHTTP"), given with --winhttp"
    elif has_clang_cl; then
        need ninja "Ninja"
        missing_tools
        cmake -S "$ROOT/native" -B "$BUILD/winhttp" -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_TOOLCHAIN_FILE=$ROOT/native/cmake/windows-clang-cl.cmake"
        cmake --build "$BUILD/winhttp" -j "$JOBS"
        WINHTTP_BY=$(python3 "$RELEASE_PY" take-winhttp "$BUILD/winhttp/winhttp.dll" --out "$WIN") || fail "the winhttp.dll made here is wrong"
        WINHTTP_FROM="made here with clang-cl"
    else
        fail "no winhttp.dll. The Windows game needs it. Give the Windows release (--windows-zip MPFever-$VERSION.zip), or the DLL
  (--winhttp native/out/winhttp.dll of a Windows build), or install LLVM to make it here (clang-cl, lld-link, llvm-ml, llvm-lib)"
    fi
    say "used: $WINHTTP_FROM (compiler: $WINHTTP_BY)"
    if [ "$WINHTTP_BY" != msvc ]; then say "NOTE: not the players' winhttp.dll (that one is made by MSVC): for tests, not for a release"; fi
}

# publish <runtime identifier>: the launcher with .NET inside, in $PUB
publish() {
    step "launcher ($1)"
    PUB="$BUILD/publish"
    new_dir "$PUB"
    # (everything outside the sources; no path of this computer inside the program)
    dotnet publish "$ROOT/desktop/MPFever.App/MPFever.App.csproj" -c Release -r "$1" --artifacts-path "$BUILD/dotnet" -o "$PUB" \
        "-m:$JOBS" -v:minimal -p:DebugType=embedded "-p:PathMap=$ROOT/=/_/" -p:ContinuousIntegrationBuild=true "-p:UpdateRepo=$UPDATE_REPO"
    [ -s "$PUB/MPFever" ] || fail "dotnet publish made no program"
}

core_tests() {
    if [ -d "$ROOT/desktop/MPFever.Tests" ]; then
        step "tests of the shared core"
        dotnet run --project "$ROOT/desktop/MPFever.Tests" -c Release --artifacts-path "$BUILD/dotnet-tests" "-p:MaxCpuCount=$JOBS" -- platform
    fi
}

native_tests() {
    step "tests of the native library"
    (cd "$1" && ctest --output-on-failure --no-tests=error)
    if [ "$(uname -s)" = Linux ] && command -v wine >/dev/null 2>&1 && command -v x86_64-w64-mingw32-g++ >/dev/null 2>&1; then
        step "test of winhttp.dll under Wine (a stand-in program, NOT the game)"
        python3 "$ROOT/native/tests/test_module.py" --winhttp "$WIN/winhttp.dll"
        WINE_TESTED=1
    fi
}

# fill <template> <file>
fill() {
    sed -e "s|@VERSION@|$VERSION|g" -e "s|@ARCH@|${ARCH:-}|g" -e "s|@MIN_MACOS@|${MIN_MACOS:-}|g" -e "s|@SIGNED@|${SIGNED:-}|g" \
        -e "/@TESTED@/r $BUILD/tested.txt" -e "/@TESTED@/d" "$1" > "$2"
}

# stage <folder> <native library> <readme> <system>: what every package has, as build.bat's release\dist\MPFever
stage() {
    local d="$1" f
    step "package: files"
    mkdir -p "$d/native" "$d/mod"
    cp "$WIN/winhttp.dll" "$d/"
    if [ -d "$WIN/mod" ]; then     # (the very files of the Windows players: a Windows checkout ends its lines otherwise)
        cp "$WIN/mpfever_sigs.txt" "$d/"
        cp -R "$WIN/mod/mpfever_1" "$d/mod/"
    else
        cp "$ROOT/native/mpfever_sigs.txt" "$d/"
        cp -R "$ROOT/mod/mpfever_1" "$d/mod/"
    fi
    if [ -n "$2" ]; then cp "$2" "$ROOT/native/unix/mpfever_sigs_unix.txt" "$d/native/"; fi
    for f in README INSTALL ROADMAP CHANGELOG PRIVACY; do cp "$ROOT/docs/$f.txt" "$d/"; done
    if [ "$3" = README-MACOS.txt ]; then      # (what INSTALL.txt says of the Windows program under Proton is nothing for a Mac)
        awk '/^- Linux and Mac:/ { skip = 1; next } skip && /^  / { next } { skip = 0; print }' "$ROOT/docs/INSTALL.txt" > "$d/INSTALL.txt"
    else cp "$ROOT/docs/CROSS_PLATFORM.md" "$d/"; fi
    if [ "$3" = README-LINUX.txt ]; then mkdir -p "$d/server"; cp "$ROOT/docs/LINUX-SERVER.md" "$ROOT"/server/linux/* "$d/server/"; fi
    cp "$ROOT/LICENSE" "$d/LICENSE.txt"
    cp "$ROOT/NOTICE.txt" "$d/"
    python3 "$RELEASE_PY" licences --assets "$BUILD/dotnet/obj/MPFever.App/project.assets.json" --out "$d/licences"
    fill "$ROOT/scripts/readme/$3" "$d/$3"
    {
        echo "MPFever package"
        echo "version: $VERSION"
        echo "commit: $COMMIT"
        echo "system: $4"
        echo "signature: ${SIGNED:-none}"
        echo "winhttp.dll: $WINHTTP_FROM, compiler $WINHTTP_BY"
        echo "winhttp.dll sha256: $(python3 -c 'import hashlib,sys; print(hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest())' "$d/winhttp.dll")"
        echo "dotnet sdk: $(dotnet --version)"
        echo "updates from: ${UPDATE_REPO:-dkdknight/MPFever}"
        echo "tested with the game: no"
    } > "$d/BUILD-INFO.txt"
}

# smoke <archive> <program in it> <native library in it> <stand-in for the game>: the finished package, in a fresh folder, with a
# home of its own (this computer's game and settings play no part)
smoke() {
    step "check of the finished package"
    local t="$BUILD/smoke test" p code lib got
    python3 "$RELEASE_PY" check "$1"
    new_dir "$t"; mkdir -p "$t/home" "$t/data" "$t/session" "$t/unpacked"
    case "$1" in      # (the system's own tools: what a player's computer does)
        *.zip) if command -v ditto >/dev/null 2>&1; then ditto -x -k "$1" "$t/unpacked"; else python3 "$RELEASE_PY" unpack "$1" "$t/unpacked"; fi ;;
        *) tar -xzf "$1" -C "$t/unpacked" ;;
    esac
    p="$t/unpacked/$2" lib="$t/unpacked/$3"
    [ -x "$p" ] || fail "$2 is not executable in the package"
    got=$(HOME="$t/home" MPFEVER_DATADIR="$t/data" limit 60 "$p" --version) || fail "MPFever --version does not start"
    [ "$got" = "$VERSION" ] || fail "the program says version $got, build.bat $VERSION"
    say "--version: $got"

    code=0
    HOME="$t/home" MPFEVER_DATADIR="$t/data" limit 60 "$p" --check > "$t/check.log" 2>&1 || code=$?
    sed 's/^/    | /' "$t/check.log"
    # (3: no game here, as expected on a build computer; 4: a game that cannot be started)
    case $code in 0|3|4) ;; *) fail "MPFever --check: exit code $code" ;; esac
    grep -q '^winhttp.dll: *present' "$t/check.log" || fail "the program does not find winhttp.dll in its package"
    grep -q '^Native library: .*libmpfever' "$t/check.log" || fail "the program does not find its native library"
    grep -q '^Mod: .*mpfever_1' "$t/check.log" || fail "the program does not find its mod"
    say "--check: exit code $code (3: no game on this computer, expected)"

    code=0
    HOME="$t/home" MPFEVER_DATADIR="$t/data" limit 900 "$p" --selftest > "$t/selftest.log" 2>&1 || code=$?
    if [ $code -ne 0 ] || ! grep -q 'SELFTEST OK' "$t/selftest.log"; then
        { grep -v ' ok  ' "$t/selftest.log" || true; } | tail -n 40 >&2
        fail "MPFever --selftest: exit code $code (whole log: $t/selftest.log)"
    fi
    say "--selftest: OK, $(grep -c ' ok  ' "$t/selftest.log") checks"

    # (by a relative path: the loader of Linux cuts LD_PRELOAD at each space)
    (
        cd "$(dirname "$lib")"
        case "$3" in
            *.dylib) MPFEVER_DIR="$t/session" DYLD_INSERT_LIBRARIES=./libmpfever.dylib "$4" ;;
            *) MPFEVER_DIR="$t/session" LD_PRELOAD=./libmpfever.so "$4" ;;
        esac
    ) > /dev/null 2> "$t/native.txt" || fail "the native library stops the stand-in program"
    grep -q "mpfever_native unix $VERSION loaded" "$t/native.txt" || { cat "$t/native.txt" >&2; fail "the native library did not load into the stand-in program"; }
    say "native library: loads into a stand-in program (NOT the game)"
    SMOKE="$t"
}

# window <command...>: the launcher's window comes up and stays 12 s
window() {
    local code=0
    printf 'autoupdate=0\r\n' > "$SMOKE/data/mpfever_settings.txt"
    HOME="$SMOKE/home" MPFEVER_DATADIR="$SMOKE/data" limit 12 "$@" > "$SMOKE/window.log" 2>&1 || code=$?
    if [ $code -ne 124 ]; then tail -n 30 "$SMOKE/window.log" >&2; fail "the launcher closed by itself (exit code $code)"; fi
    say "window: the launcher starts and stays open (12 s, then stopped)"
}
