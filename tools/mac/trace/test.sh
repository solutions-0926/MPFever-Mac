#!/bin/bash
# Runs trace.dylib and trace-game.sh against the stand-in for the game (test-host). Needs a Mac with Apple silicon and clang.
set -eu
cd "$(dirname "$0")"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
export HOME="$T/home" MPF_TRACE_OUT="$T/out.txt" MPF_TRACE_NO_STEAM=1
mkdir -p "$HOME" "$T/game/some place" "$T/kit"
touch "$T/game/some place/libMoltenVK.dylib"
host() { clang -arch arm64 -O1 -Wl,-segalign,0x4000 -DPAD="$1" -o "$T/host" test-host.c test-host.S; }
host 0
at="$(nm "$T/host" | awk '$3 == "_places" { print $1 }')"
host "$((0x100baee88 - 0x$at))"
nm "$T/host" | grep -E ' _(add|swap|apply)$'
nm "$T/host" | grep -q '^0000000100baee88 .* _add$'
for uuid in 70a1052008dc3f2ab339c17d98fe7661 00000000000000000000000000000000; do
    python3 - "$T/host" "$T/game/TransportFever3" "$uuid" <<'P'
import struct, sys
b = bytearray(open(sys.argv[1], "rb").read()); at = 32
for _ in range(struct.unpack_from("<I", b, 16)[0]):
    kind, size = struct.unpack_from("<II", b, at)
    if kind == 0x1b: b[at + 8:at + 24] = bytes.fromhex(sys.argv[3])
    at += size
open(sys.argv[2], "wb").write(b)
P
    chmod +x "$T/game/TransportFever3"; codesign --force --sign - "$T/game/TransportFever3" 2>/dev/null
    for kit in committed built; do
        cp trace-game.sh trace.dylib "$T/kit/"; [ $kit = committed ] || bash build.sh "$T/kit/trace.dylib"
        bash "$T/kit/trace-game.sh" "$T/game"
        grep -q "^the game ended with 0 after" "$T/out.txt" || { cat "$T/out.txt"; exit 1; }
        if [ "${uuid:0:1}" = 0 ]; then grep -q "another build of the game: nothing touched" "$T/out.txt"; continue; fi
        for h in add swap apply; do grep -q "^hook $h set 0$" "$T/out.txt" || { cat "$T/out.txt"; exit 1; }; done
        [ "$(grep -c '^ms .* add kind 53 .* extra 1$' "$T/out.txt")" = 240 ]
        [ "$(grep -c '^ms .* swap .* extra 2$' "$T/out.txt")" = 240 ]
        [ "$(grep -c '^ms .* apply kind 53 .* object e000 extra 3$' "$T/out.txt")" = 240 ]
        echo "PASS: $kit library, 4 threads, nothing damaged"
    done
done
echo "PASS: another build is left alone"
# the graphics driver's description: written for a driver that lies alone, and the game's own one is preferred
grep -q "^driver description: .*/kit/moltenvk_icd.json$" "$T/out.txt"
grep -q "some place/libMoltenVK.dylib" "$T/kit/moltenvk_icd.json"
mkdir -p "$T/game/icd.d"; echo '{"ICD":{"library_path":"./libvulkan_kosmickrisp.dylib"}}' > "$T/game/icd.d/a_icd.json"
echo '{"ICD":{"library_path":"./libMoltenVK.dylib"}}' > "$T/game/icd.d/b_icd.json"
bash "$T/kit/trace-game.sh" "$T/game"
grep -q "^driver description: .*/icd.d/b_icd.json$" "$T/out.txt"
grep -q "^host sees .*/icd.d/b_icd.json$" "$T/kit/game-output.txt"
echo "PASS: the graphics driver's description"
# what the game was started with is read from the running game, and used again
VK_DRIVER_FILES="$T/game/some place/x y.json" SECRET=abc "$T/game/TransportFever3" > /dev/null &
sleep 0.5
bash "$T/kit/trace-game.sh" "$T/game"; wait
grep -q "^driver description: .*/some place/x y.json$" "$T/out.txt" || { cat "$T/out.txt"; exit 1; }
grep -q "^host sees .*/some place/x y.json$" "$T/kit/game-output.txt"
! grep -q "SECRET" "$T/out.txt"
echo "PASS: the driver of the running game"
