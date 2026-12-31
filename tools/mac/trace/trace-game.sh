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
# Since build 27439096 the game draws through a Vulkan loader, which has to be told where its driver (MoltenVK) is described.
# Started directly the game did not find it: look for the description, or for the driver itself, in the game's folder.
ICD="${VK_DRIVER_FILES:-${VK_ICD_FILENAMES:-}}"
if [ -z "$ICD" ]; then
    ICD="$(find "$GAME" -name '*.json' -size -8k -path '*[iI][cC][dD]*' -exec grep -l '"library_path"' {} + 2>/dev/null | head -n 1)"
fi
if [ -z "$ICD" ]; then
    DRIVER="$(find "$GAME" -iname 'libMoltenVK*.dylib' 2>/dev/null | head -n 1)"
    if [ -n "$DRIVER" ]; then
        ICD="$HERE/moltenvk_icd.json"
        printf '{"file_format_version":"1.0.0","ICD":{"library_path":"%s","api_version":"1.2.0","is_portability_driver":true}}\n' "$DRIVER" > "$ICD"
    fi
fi
[ -n "$ICD" ] && export VK_DRIVER_FILES="$ICD" VK_ICD_FILENAMES="$ICD"
rm -f "$LOG"
SAID="$HERE/game-output.txt"
echo "The game starts now. Leave this window open; the result is written when you close the game."
BEGAN=$(date +%s)
# without its Steam number the game cannot sign in when it is not started by Steam
( cd "$GAME" && SteamAppId=3493540 SteamGameId=3493540 VK_LOADER_DEBUG=error,warn,driver \
    DYLD_INSERT_LIBRARIES="$HERE/trace.dylib" ./TransportFever3 >"$SAID" 2>&1 )
STATUS=$?
TOOK=$(( $(date +%s) - BEGAN ))
{
    echo "mpfever-trace 2"
    echo "macOS $(sw_vers -productVersion) $(uname -m)"
    echo "the game ended with $STATUS after $TOOK s"
    echo "driver description: ${ICD:-none found}"
    cat "$LOG" 2>/dev/null || echo "NOT LOADED: the game did not take the library"
    if [ "$TOOK" -lt 60 ]; then
        echo "== it ended early: the game's folder"
        ls "$GAME"
        echo "== files about Vulkan"
        find "$GAME" "$HOME/.local/share/vulkan" /usr/local/share/vulkan /opt/homebrew/share/vulkan /etc/vulkan \
            \( -iname '*moltenvk*' -o -iname '*icd*' -o -iname '*vulkan*' \) 2>/dev/null | head -n 40
        [ -n "$ICD" ] && { echo "== the description"; head -c 2000 "$ICD"; echo; }
        echo "== how Steam starts it"
        perl -ne 'while (/([\x20-\x7e]{6,})/g) { my $t = $1; print "$t\n" if $t =~ /TransportFever3|Transport Fever 3.*\.app/i }' \
            "$HOME/Library/Application Support/Steam/appcache/appinfo.vdf" 2>/dev/null | sort -u | head -n 20
        echo "== what the game said"
        grep -i 'vulkan\|vk_\|driver\|icd\|error\|exception\|dyld' "$SAID" | grep -vi 'gamepad' | head -n 60
    fi
} 2>&1 | sed "s|$HOME|~|g" > "$OUT"
echo
if grep -q "^hook apply set 0" "$OUT"; then echo "The library was in the game, $(grep -c '^ms ' "$OUT") events noted."; else echo "The library did not work in the game; the file says why."; fi
[ "$TOOK" -lt 60 ] && echo "The game ended after only $TOOK s; the file says more about it."
echo "Written: $OUT"
