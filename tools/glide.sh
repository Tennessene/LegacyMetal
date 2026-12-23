#!/bin/bash
# Glide 2 probe in a disposable prefix. --offscreen shows no window. Wine has no Glide, so there is no control run.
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
# The folder holds no other DLL of the project.
mkdir "$base/i386"
cp "$root/build/i386/"{probeglide.exe,glide2x.dll} "$base/i386/"
run() {
    local log="$base/glide-$1.log"
    shift
    wine --dll glide2x=n "$base/i386/probeglide.exe" "$@" > "$log" 2>&1 || { tail -25 "$log"; return 1; }
    grep '^PASS' "$log"
    grep -q '^PASS probe' "$log"
    grep -q '^LegacyMetal Direct3D closed, textures left=0 buffers left=0' "$log"
    ! grep -Eq 'left=[1-9]|shader (failed|not translated|refused)|command [0-9]+ failed|LegacyMetal (unsupported|refused)' "$log" || { grep -E ' left=[1-9]|shader |failed|unsupported|refused' "$log"; return 1; }
}
if [[ $offscreen == 1 ]]; then
    # Three parts at once. Together they are the whole probe.
    parts=()
    for part in 1 2 3; do run "part$part" --offscreen --part=$part & parts+=($!); done
    failed=0
    for one in "${parts[@]}"; do wait "$one" || failed=1; done
    exit $failed
fi
run visible --visible
