#!/bin/bash
# Probes of all three versions of Glide in a disposable prefix. --offscreen shows no window. Wine has no Glide, so there is no control run.
set -eu
offscreen=0
case ${1:-} in
    --offscreen) offscreen=1 ;;
    "") ;;
    *) echo "Unknown probe mode $1" >&2; exit 2 ;;
esac
root=$(cd "$(dirname "$0")/.." && pwd)
. "$root/tools/prefix.sh"
install_host
# The folder holds no Direct3D of the project.
mkdir "$base/i386"
cp "$root/build/i386/"{probeglide.exe,glide2x.dll,probeglide3.exe,glide3x.dll,probeglide1.exe,glide.dll} "$base/i386/"
run() {
    local log="$base/glide-$1.log" probe=$2
    shift 2
    wine --dll "glide,glide2x,glide3x=n" "$base/i386/$probe.exe" "$@" > "$log" 2>&1 || { tail -25 "$log"; return 1; }
    grep '^PASS' "$log"
    grep -q '^PASS probe' "$log"
    grep -q '^LegacyMetal Direct3D closed, textures left=0 buffers left=0' "$log"
    ! grep -Eq 'left=[1-9]|shader (failed|not translated|refused)|command [0-9]+ failed|LegacyMetal (unsupported|refused)' "$log" || { grep -E ' left=[1-9]|shader |failed|unsupported|refused' "$log"; return 1; }
}
if [[ $offscreen == 1 ]]; then
    # All at once. The three parts are the whole probe of Glide 2.
    run three probeglide3 --offscreen & parts=($!)
    run early probeglide1 --offscreen & parts+=($!)
    for part in 1 2 3; do run "part$part" probeglide --offscreen --part=$part & parts+=($!); done
    failed=0
    for one in "${parts[@]}"; do wait "$one" || failed=1; done
    exit $failed
fi
run visible probeglide --visible
run three probeglide3 --visible
run early probeglide1 --visible
