#!/bin/bash
# Starts Transport Fever 3 (macOS, Apple silicon) with trace.dylib in it and writes ~/Desktop/mpfever-trace.txt when the
# game has been closed. It only watches: nothing in the game's folder is changed, no protection of the system is turned
# off, and the next normal start of the game is without it.
#
# Best with the game already started by Steam and its menu there: the script then reads which graphics driver Steam's start
# uses, waits until the game is closed, and starts it again with the same.
#
#   bash trace-game.sh [game folder]
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
GAME="${1:-$HOME/Library/Application Support/Steam/steamapps/common/Transport Fever 3}"
LOG="$HOME/mpfever-trace.log"
OUT="${MPF_TRACE_OUT:-$HOME/Desktop/mpfever-trace.txt}"
[ -x "$GAME/TransportFever3" ] || { echo "TransportFever3 is not in: $GAME"; echo "Give the game's folder: bash trace-game.sh \"/path/to/Transport Fever 3\""; exit 1; }
[ -f "$HERE/trace.dylib" ] || { echo "trace.dylib is not next to this script."; exit 1; }
SEEN="$HERE/steam-start.txt"
RUNS="$(pgrep -x TransportFever3 | head -n 1)"
if [ -n "$RUNS" ]; then
    # only the variables of the graphics driver and the program's own name, one on each line; nothing else of its environment
    ps -Eww -p "$RUNS" -o command= 2>/dev/null | perl -ne 'chomp; for (split / (?=[A-Za-z_][A-Za-z0-9_]*=)/) { print "$_\n" if /^(VK_|MVK_|DYLD_|SDL_)[A-Z0-9_]*=/ }' > "$SEEN"
    # Steam's own library for its overlay is not for our start
    grep -v '^DYLD_' "$SEEN" > "$SEEN.env"
    lsof -p "$RUNS" -Fn 2>/dev/null | sed -n 's/^n//p' | grep -i 'vulkan\|moltenvk\|kosmic\|_icd' | sort -u | sed 's/^/loaded: /' >> "$SEEN"
    lsof -a -p "$RUNS" -d cwd -Fn 2>/dev/null | sed -n 's/^n/folder: /p' >> "$SEEN"
    echo "The game runs, started by Steam: noted which graphics driver it uses."
    echo "Now quit the game in its menu. It starts again by itself, with the library."
    while kill -0 "$RUNS" 2>/dev/null; do sleep 1; done
    sleep 3
fi
xattr -c "$HERE/trace.dylib" 2>/dev/null
codesign --force --sign - "$HERE/trace.dylib" 2>/dev/null || { echo "trace.dylib could not be signed."; exit 1; }
if [ -z "${MPF_TRACE_NO_STEAM:-}" ] && ! pgrep -x steam_osx >/dev/null 2>&1; then
    echo "Starting Steam..."; open -g -a Steam; sleep 20
fi
# Since build 27439096 the game draws through a Vulkan loader, which has to be told which driver to take. The game's folder
# has more than one: with KosmicKrisp the game ends ("Couldn't find extension VK_EXT_calibrated_timestamps").
# First what Steam's start used, then a description of MoltenVK in the game's folder, then one made for MoltenVK itself.
ICD=""
if [ -s "$SEEN.env" ]; then
    while IFS= read -r v; do export "$v"; done < "$SEEN.env"
    ICD="${VK_DRIVER_FILES:-${VK_ICD_FILENAMES:-}}"
fi
if [ -z "$ICD" ]; then
    ICD="$(find "$GAME" -name '*.json' -size -8k -path '*[iI][cC][dD]*' -exec grep -il '"library_path".*moltenvk' {} + 2>/dev/null | head -n 1)"
    if [ -z "$ICD" ]; then
        DRIVER="$(sed -n 's/^loaded: \(.*[mM]olten[vV][kK].*\.dylib\)$/\1/p' "$SEEN" 2>/dev/null | head -n 1)"
        [ -n "$DRIVER" ] || DRIVER="$(find "$GAME" -iname 'libMoltenVK*.dylib' 2>/dev/null | head -n 1)"
        if [ -n "$DRIVER" ]; then
            ICD="$HERE/moltenvk_icd.json"
            printf '{"file_format_version":"1.0.0","ICD":{"library_path":"%s","api_version":"1.2.0","is_portability_driver":true}}\n' "$DRIVER" > "$ICD"
        fi
    fi
    [ -n "$ICD" ] && export VK_DRIVER_FILES="$ICD" VK_ICD_FILENAMES="$ICD"
fi
rm -f "$LOG"
SAID="$HERE/game-output.txt"
BEGAN=$(date +%s)
if [ -z "$ICD" ]; then
    echo "MoltenVK was not found, so the game was not started. The file says what is there."
    : > "$SAID"; STATUS="not started"
else
    echo "The game starts now. Leave this window open; the result is written when you close the game."
    # without its Steam number the game cannot sign in when it is not started by Steam
    ( cd "$GAME" && SteamAppId=3493540 SteamGameId=3493540 VK_LOADER_DEBUG=error,warn,driver \
        DYLD_INSERT_LIBRARIES="$HERE/trace.dylib" ./TransportFever3 >"$SAID" 2>&1 )
    STATUS=$?
fi
TOOK=$(( $(date +%s) - BEGAN ))
{
    echo "mpfever-trace 3"
    echo "macOS $(sw_vers -productVersion) $(uname -m)"
    echo "the game ended with $STATUS after $TOOK s"
    echo "driver description: ${ICD:-none found}"
    [ -f "$SEEN" ] && { echo "== Steam's start used"; cat "$SEEN"; echo "=="; }
    cat "$LOG" 2>/dev/null || echo "NOT LOADED: the game did not take the library"
    if [ "$TOOK" -lt 60 ]; then
        echo "== it ended early: the game's folder"
        ls "$GAME"
        echo "== files about Vulkan"
        find "$GAME" "$HOME/.local/share/vulkan" /usr/local/share/vulkan /opt/homebrew/share/vulkan /etc/vulkan \
            \( -iname '*moltenvk*' -o -iname '*icd*' -o -iname '*vulkan*' \) 2>/dev/null | head -n 40
        find "$GAME" -maxdepth 3 -iname '*icd*.json' -print -exec head -c 1000 {} \; 2>/dev/null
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
command -v pbcopy >/dev/null && pbcopy < "$OUT" && echo "Its text is in the clipboard too: paste it into the chat with Cmd+V."
