#!/bin/bash
# Packs what the last session's games kept when their worlds differed (this Mac's and the other players' files of those checks),
# MPFever's log and the engine report of find-engine.pl into ~/Desktop/mpfever-drift.zip. It sends nothing and changes nothing else.
# Network addresses, Steam ids and the home folder's name are taken out of the logs; the players' names in the game stay in.
OUT="${MPF_OUT:-$HOME/Desktop/mpfever-drift.zip}"; TMP="${TMPDIR:-/tmp}"; ROOT="${MPF_SESSIONS:-${TMP%/}/mpfever}"
LOGS="${MPF_LOGS:-$HOME/Library/Application Support/MPFever/logs}"
W=$(mktemp -d "${TMP%/}/mpfdrift.XXXXXX") || exit 1
trap 'rm -rf "$W"' EXIT
clean() { LC_ALL=C sed -E -e 's/[0-9]{1,3}(\.[0-9]{1,3}){3}/<ip>/g' -e 's/\[[0-9a-fA-F:]*:[0-9a-fA-F:]*\]/<ip>/g' -e 's/7656[0-9]{13}/<steam>/g' -e "s#/Users/[^/ ]*#~#g"; }
n=0
while IFS= read -r d; do                                         # the last two sessions with files of a difference
    s=$(basename "$d"); mkdir -p "$W/$s"
    (cd "$d" && find . -type f \( -name 'sdump_*' -o -name 'drift_*' -o -name 'ids_*' -o -name 'vdump_*' -o -name 'left.txt' \) -size -40000k -print) | while IFS= read -r f; do
        mkdir -p "$W/$s/$(dirname "$f")"; cp "$d/$f" "$W/$s/$f"; done
    for l in mod.log native.log; do [ -f "$d/$l" ] && tail -c 3000000 "$d/$l" | clean > "$W/$s/$l"; done
    n=$((n + 1)); [ $n = 2 ] && break
done < <(ls -td "$ROOT"/*/ 2>/dev/null | while IFS= read -r d; do ls "$d" | grep -q '^sdump_drift_\|^players_drift' && echo "${d%/}"; done)
ls -t "$LOGS"/*.log 2>/dev/null | head -2 | while IFS= read -r l; do clean < "$l" > "$W/launcher-$(basename "$l")"; done
[ -n "$MPF_NOENGINE" ] || { curl -fsL https://raw.githubusercontent.com/solutions-0926/MPFever-Mac/claude/dreamy-turing-obr5k7/tools/mac/find-engine.pl -o "$W/f.pl" &&
    perl "$W/f.pl" forest "$HOME/Library/Application Support/Steam/steamapps/common/Transport Fever 3/TransportFever3" "$W/mpfever-forest.txt"; rm -f "$W/f.pl"; }
rm -f "$OUT"; (cd "$W" && zip -qr "$OUT" .) || { echo "the zip could not be written: $OUT"; exit 1; }
[ $n = 0 ] && echo "NOTE: no session with files of a difference found in $ROOT"
echo "done: $OUT ($(($(wc -c < "$OUT") / 1024)) KB, sessions: $n)"
