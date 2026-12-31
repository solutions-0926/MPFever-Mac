#!/bin/bash
# Builds trace.dylib for Apple silicon, on Linux (clang and lld) or on a Mac.
set -eu
cd "$(dirname "$0")"
OUT="${1:-trace.dylib}"
FLAGS="-O2 -Wall -Werror -ffreestanding -fno-builtin -fno-stack-protector"
if [ "$(uname)" = Darwin ]; then
    clang -arch arm64 -mmacosx-version-min=13.0 $FLAGS -dynamiclib -install_name @rpath/trace.dylib -o "$OUT" trace.c
else
    O="$(mktemp)"
    clang --target=arm64-apple-macos13 $FLAGS -c trace.c -o "$O"
    ld.lld -flavor darwin -arch arm64 -platform_version macos 13.0 13.0 -dylib -install_name @rpath/trace.dylib \
        -undefined dynamic_lookup -o "$OUT" "$O"
    rm -f "$O"
fi
