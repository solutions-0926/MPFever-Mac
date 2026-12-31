#!/bin/bash
# Starts Transport Fever 3 (macOS, Apple silicon) with trace.dylib in it and writes ~/Desktop/mpfever-trace.txt when the
# game has been closed. It only watches: nothing in the game's folder is changed, no protection of the system is turned
# off, and the next normal start of the game is without it.
#
#   bash trace-game.sh [game folder]
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
GAME="${1:-$HOME/Library/Application Support/Steam/steamapps/common/Transport Fever 3}"
LOG="$HOME/mpfever-trace.log"
OUT="${MPF_TRACE_OUT:-$HOME/Desktop/mpfever-trace.txt}"
[ -x "$GAME/TransportFever3" ] || { echo "TransportFever3 is not in: $GAME"; echo "Give the game's folder: bash trace-game.sh \"/path/to/Transport Fever 3\""; exit 1; }
[ -f "$HERE/trace.dylib" ] || { echo "trace.dylib is not next to this script."; exit 1; }
pgrep -x TransportFever3 >/dev/null 2>&1 && { echo "The game is running. Save, close it, then start this again."; exit 1; }
xattr -c "$HERE/trace.dylib" 2>/dev/null
codesign --force --sign - "$HERE/trace.dylib" 2>/dev/null || { echo "trace.dylib could not be signed."; exit 1; }
if [ -z "${MPF_TRACE_NO_STEAM:-}" ] && ! pgrep -x steam_osx >/dev/null 2>&1; then
    echo "Starting Steam..."; open -g -a Steam; sleep 20
fi
rm -f "$LOG"
echo "The game starts now. Leave this window open; the result is written when you close the game."
# without its Steam number the game cannot sign in when it is not started by Steam
( cd "$GAME" && SteamAppId=3493540 SteamGameId=3493540 DYLD_INSERT_LIBRARIES="$HERE/trace.dylib" ./TransportFever3 >/dev/null 2>&1 )
STATUS=$?
{
    echo "mpfever-trace 1"
    echo "macOS $(sw_vers -productVersion) $(uname -m)"
    echo "the game ended with $STATUS"
    cat "$LOG" 2>/dev/null || echo "NOT LOADED: the game did not take the library"
} > "$OUT"
echo
if grep -q "^hook apply set 0" "$OUT"; then echo "The library was in the game, $(grep -c '^ms ' "$OUT") events noted."; else echo "The library did not work in the game; the file says why."; fi
echo "Written: $OUT"
