#!/bin/bash
# Direct3D 9 probes in a disposable prefix. --offscreen shows no window. --control runs the
# common checks on the runner's own d3d9.dll and stops.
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
    grep -E '^(PASS|adapter|modes|caps|interval|refreshes|draws)' "$base/$label.log"
    grep -q '^PASS probe' "$base/$label.log"
}
mode=--visible
if [[ $offscreen == 1 ]]; then mode=--offscreen; fi
if [[ $control == 1 ]]; then
    cp "$root/build/x86_64/probe9.exe" .
    run control --dll d3d9=b "$base/probe9.exe" --offscreen --control
    exit
fi
install_host
for arch in i386 x86_64; do
    mkdir "$base/$arch"
    cp "$root/build/$arch/"{probe9.exe,d3d9.dll} "$base/$arch/"
    log="$base/d3d9-$arch.log"
    run "d3d9-$arch" --dll d3d9=n "$base/$arch/probe9.exe" $mode
    # The host checked every picture that the probe presented, and nothing is left behind.
    kind=presented
    if [[ $offscreen == 1 ]]; then kind=offscreen; fi
    count=$(tr -d '\r' < "$log" | sed -n 's/^PASS probe presents=//p')
    test "$(grep -c "^$kind " "$log")" = "$count"
    test "$(grep -c '^LegacyMetal Direct3D closed, textures left=0 buffers left=0' "$log")" = 5
    test "$(grep -c '^LegacyMetal refused shader' "$log")" = 12 # Eleven broken ones of the test, and one with too many constants
    ! grep -Eq 'left=[1-9]|shader (failed|not translated|refused)|command [0-9]+ failed|LegacyMetal unsupported' "$log" || { grep -E ' left=[1-9]|shader |failed|unsupported' "$log"; exit 1; }
done
if [[ $offscreen == 0 ]]; then
    run pace --dll d3d9=n "$base/i386/probe9.exe" --pace
    # Without vsync some pictures are skipped, but the last one always appears. Without
    # that limit the 240 pictures take seconds.
    tr -d '\r' < "$base/pace.log" | awk '
        /^interval one/ {one=$(NF-1)} /^interval immediate/ {quick=$(NF-1)} /^PASS probe/ {split($3,p,"="); all=p[2]}
        /^LegacyMetal pictures/ {print; split($3,s,"="); split($4,k,"="); shown=s[2]; skipped=k[2]; waiting=$5}
        END {exit !(one>2500 && quick<1000 && shown+skipped==all && waiting=="waiting=0")}'
fi
