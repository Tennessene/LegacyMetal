#!/bin/bash
# Direct3D 1 to 3 probe in a disposable prefix. --offscreen shows no window. --control runs it on the
# runner's own ddraw.dll and stops.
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
    grep -E '^(PASS|device|references|spheres|status|transformed|differs)' "$base/$label.log"
    grep -q '^PASS probe' "$base/$label.log"
}
if [[ $control == 1 ]]; then
    cp "$root/build/x86_64/probeold.exe" .
    run control --dll ddraw=b "$base/probeold.exe" --offscreen --control
    exit
fi
mode=--visible
if [[ $offscreen == 1 ]]; then mode=--offscreen; fi
install_host
for arch in i386 x86_64; do
    # The folder holds no d3d9.dll of the project.
    mkdir "$base/$arch"
    cp "$root/build/$arch/"{probeold.exe,ddraw.dll} "$base/$arch/"
    log="$base/d3dold-$arch.log"
    run "d3dold-$arch" --dll ddraw=n "$base/$arch/probeold.exe" $mode
    grep -q '^LegacyMetal Direct3D closed, textures left=0 buffers left=0' "$log"
    ! grep -Eq 'left=[1-9]|shader (failed|not translated|refused)|command [0-9]+ failed|LegacyMetal unsupported' "$log" || { grep -E ' left=[1-9]|shader |failed|unsupported' "$log"; exit 1; }
done
