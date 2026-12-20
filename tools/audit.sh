#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
for arch in i386 x86_64; do
    for file in build/"$arch"/ddraw.dll build/"$arch"/probe.exe build/wine/"$arch"-windows/legacymetal.dll; do
        echo "$file"
        "${arch/i386/i686}-w64-mingw32-objdump" -p "$file" | grep -E 'DLL Name|LegacyMetalCall|DirectDrawCreate|DirectDrawEnumerate'
    done
done
otool -L build/wine/x86_64-unix/legacymetal.so
