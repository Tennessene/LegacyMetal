#!/bin/bash
# check-release.sh FOLDER MACOS: a folder to publish holds every file, runs on old systems and names nobody's home folder.
set -eu
cd "$1"
fail() { echo "FAIL $*"; exit 1; }
for name in ddraw d3d8 d3d9 glide glide2x glide3x; do
    test -f "x86_64-unix/$name.so" || fail "x86_64-unix/$name.so is missing"
    folders=i386-windows
    case $name in glide*) test -f "placeholders/$name.dll" || fail "no placeholder for $name" ;; *) folders+=" x86_64-windows" ;; esac
    for folder in $folders; do
        test "$(dd if="$folder/$name.dll" bs=1 skip=64 count=16 2>/dev/null)" = "Wine builtin DLL" || fail "$folder/$name.dll is not marked as builtin"
    done
done
for so in x86_64-unix/*.so; do
    otool -l "$so" | grep -A3 LC_BUILD_VERSION | grep -q "minos $2\$" || fail "$so does not run on macOS $2"
done
if grep -rlaE '/Users/|/home/' .; then fail "personal paths inside"; fi
echo "PASS release folder"
