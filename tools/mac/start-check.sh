#!/bin/bash
# Why does the Mac game end when MPFever starts it? Starts the game up to four times for a few seconds, each time a little
# differently, and writes what the system and the game said to ~/Desktop/mpfever-start.txt (and to the clipboard).
# Changes nothing in the game, in MPFever or in the system.
#   bash start-check.sh [game folder] [MPFever.app]
set -u
GAME="${1:-$HOME/Library/Application Support/Steam/steamapps/common/Transport Fever 3}"
APP="${2:-/Applications/MPFever.app}"
OUT="${MPF_CHECK_OUT:-$HOME/Desktop/mpfever-start.txt}"
WAIT="${MPF_CHECK_WAIT:-12}"
LIB="$APP/Contents/Resources/native/libmpfever.dylib"
[ -x "$GAME/TransportFever3" ] || { echo "The game is not in: $GAME"; exit 1; }
[ -f "$LIB" ] || { echo "MPFever is not in: $APP"; exit 1; }
if pgrep -x TransportFever3 >/dev/null 2>&1; then echo "Transport Fever 3 is running. Quit it first, then start this again."; exit 1; fi
T="$(mktemp -d)"; START="$(date +%s)"
cat "$LIB" > "$T/libmpfever.dylib"          # (a copy without the mark of a downloaded file)
export SteamAppId=3493540 SteamGameId=3493540
if [ -f "$GAME/MoltenVK_icd.json" ]; then export VK_DRIVER_FILES="$GAME/MoltenVK_icd.json" VK_ICD_FILENAMES="$GAME/MoltenVK_icd.json"; fi

# try NAME LIBRARY HOOK ARGUMENTS...
try() {
    local name="$1" lib="$2" hook="$3" pid code n=0; shift 3
    mkdir -p "$T/$name"
    echo "Test $name ..."
    if [ -n "$lib" ]; then
        (cd "$GAME" && DYLD_INSERT_LIBRARIES="$lib" MPFEVER_DIR="$T/$name" MPFEVER_MENUHOOK="$hook" exec ./TransportFever3 "$@") > "$T/$name.txt" 2>&1 &
    else
        (cd "$GAME" && exec ./TransportFever3 "$@") > "$T/$name.txt" 2>&1 &
    fi
    pid=$!
    while [ $n -lt "$WAIT" ] && kill -0 $pid 2>/dev/null; do sleep 1; n=$((n + 1)); done
    if kill -0 $pid 2>/dev/null; then
        code="still running after $WAIT s: GOOD"
        kill $pid; n=0; while [ $n -lt 5 ] && kill -0 $pid 2>/dev/null; do sleep 1; n=$((n + 1)); done
        kill -9 $pid 2>/dev/null; wait $pid 2>/dev/null
    else wait $pid; code="ended with $?"; fi
    { echo; echo "== $name: $code"; cat "$T/$name/native.log" 2>/dev/null; echo "-- the game's last words"; tail -n 14 "$T/$name.txt" | cut -c1-600; } >> "$T/out"
}
{
    echo "mpfever-start 1"; echo "macOS $(sw_vers -productVersion 2>/dev/null) $(uname -m)"
    echo "MPFever: $(codesign --verify --strict --deep "$APP" 2>&1 && echo signature right)"
    echo "library: $(shasum -a 256 "$LIB" | cut -c1-16); marks: $(xattr "$LIB" 2>/dev/null | tr '\n' ' ')"
} > "$T/out"
S="mpfever_1::/mpfever_auto.lua"
try 1-game-alone "" 1
try 2-library-of-the-app "$LIB" 1 --script "$S"
try 3-library-copied "$T/libmpfever.dylib" 1 --script "$S"
try 4-library-copied-no-menu "$T/libmpfever.dylib" 0 --script "$S"
# macOS's own reports of these starts: why, and where. Nothing else of them.
sleep 6
find "$HOME/Library/Logs/DiagnosticReports" -name 'TransportFever3*.ips' -newer "$T/libmpfever.dylib" 2>/dev/null | sort | while IFS= read -r f; do
    perl -MJSON::PP -e '
        local $/; open my $h, "<", $ARGV[0] or exit; my $s = <$h>; $s =~ s/^[^\n]*\n//; my $r = eval { decode_json($s) } or exit;
        my $j = JSON::PP->new->canonical; print "\n== report of macOS\n";
        for (qw(exception termination asi)) { print "$_ ", $j->encode($r->{$_}), "\n" if ref $r->{$_} }
        my @i = @{ $r->{usedImages} || [] };
        my $show = sub { for (@_[0 .. ($#_ < 24 ? $#_ : 24)]) { my $m = $i[$_->{imageIndex}]{name} // "?"; printf "  %s+%x %s\n", $m, $_->{imageOffset}, $_->{symbol} // "" } };
        my ($t) = grep { $_->{triggered} } @{ $r->{threads} || [] };
        if ($t) { print "stopped at\n"; $show->(@{ $t->{frames} }) }
        if (ref $r->{lastExceptionBacktrace}) { print "exception from\n"; $show->(@{ $r->{lastExceptionBacktrace} }) }' "$f" >> "$T/out"
done
sed -e "s|$HOME|~|g" -e "s|$(id -un)|USER|g" "$T/out" | cut -c1-1500 > "$OUT"
rm -rf "$T"
command -v pbcopy >/dev/null 2>&1 && pbcopy < "$OUT" && echo "Copied: paste it with Cmd+V."
echo "Written: $OUT"
