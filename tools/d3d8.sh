#!/bin/bash
# Direct3D 8 probe in a disposable prefix. --offscreen shows no window. --control runs it on the
# runner's own d3d8.dll and stops.
set -eu
offscreen=0
control=0
case ${1:-} in
    --offscreen) offscreen=1 ;;
    --control) control=1 ;;
    "") ;;
    *) echo "Unknown probe mode $1" >&2; exit 2 ;;
esac
root=$(cd "$(dirname "$0")/.." && pwd)
. "$root/tools/prefix.sh"
run() {
    local label=$1
    shift
    wine "$@" > "$base/$label.log" 2>&1 || { tail -25 "$base/$label.log"; return 1; }
    grep -E '^(PASS|caps|smallest|differs)' "$base/$label.log"
    grep -q '^PASS probe' "$base/$label.log"
}
if [[ $control == 1 ]]; then
    cp "$root/build/x86_64/probe8.exe" .
    run control --dll d3d8=b "$base/probe8.exe" --offscreen --control
    exit
fi
mode=--visible kind=presented
if [[ $offscreen == 1 ]]; then mode=--offscreen kind=offscreen; fi
install_host
for arch in i386 x86_64; do
    # The folder holds no d3d9.dll of the project.
    mkdir "$base/$arch"
    cp "$root/build/$arch/"{probe8.exe,d3d8.dll} "$base/$arch/"
    log="$base/d3d8-$arch.log"
    run "d3d8-$arch" --dll d3d8=n "$base/$arch/probe8.exe" $mode
    count=$(tr -d '\r' < "$log" | sed -n 's/^PASS probe presents=//p')
    test "$(grep -c "^$kind " "$log")" = "$count"
    grep -q '^LegacyMetal Direct3D closed, textures left=0 buffers left=0' "$log"
    ! grep -Eq 'left=[1-9]|shader (failed|not translated|refused)|command [0-9]+ failed|LegacyMetal unsupported' "$log" || { grep -E ' left=[1-9]|shader |failed|unsupported' "$log"; exit 1; }
done
