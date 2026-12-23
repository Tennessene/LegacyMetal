#!/bin/bash
# Hidden probes that load every DLL from build/component, as Schnitzel does. Needs LM_ENGINE with
# Schnitzel's patch for DLL folders. The prefix gets nothing of LegacyMetal but the placeholders.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
. "$root/tools/prefix.sh"
cp -cR "$root/build/component" "$base/component"
# The hidden Metal side in place of the usual one.
for so in "$base/component/x86_64-unix/"*.so; do cp "$root/build/offscreen/legacymetal.so" "$so"; done
export LEGACYMETAL_BUILTIN=1 SCHNITZEL_WINE_GRAPHICS_DLLPATH="$base/component"
export SCHNITZEL_WINE_GRAPHICS_PROGRAMS="probe.exe;probe7.exe;probe8.exe;probe9.exe;probeold.exe;probeglide.exe;probeglide1.exe;probeglide3.exe"
for arch in i386 x86_64; do
    mkdir "$base/$arch"
    cp "$root/build/$arch/"{probe,probe7,probe8,probe9,probeold}.exe "$base/$arch/"
done
cp "$root/build/i386/"{probeglide,probeglide1,probeglide3}.exe "$base/i386/"
run() {
    local label=$1 log="$base/$1.log" probe=$2
    shift 2
    wine "$base/$probe.exe" --offscreen "$@" > "$log" 2>&1 || { echo "FAIL $label"; tail -25 "$log"; return 1; }
    grep -q '^PASS probe' "$log" || { echo "FAIL $label"; return 1; }
    # The DirectDraw probe asks for unsupported things on purpose.
    local faults=' left=[1-9]|shader (failed|not translated)|command [0-9]+ failed'
    if [[ $probe != */probe ]]; then faults+='|LegacyMetal unsupported'; fi
    ! grep -E "$faults" "$log" || { echo "FAIL $label"; return 1; }
    echo "PASS $label from the component folder"
}
# Without its placeholder Glide must not be found. Otherwise something else provides it.
if wine "$base/i386/probeglide3.exe" --offscreen > "$base/none.log" 2>&1; then echo "FAIL Glide without a placeholder"; exit 1; fi
grep -q '^FAIL' "$base/none.log"
echo "PASS no Glide without a placeholder"
# A game's own file is enough to be found, and the folder comes before it. As a native DLL this one could
# not reach Metal, because its legacymetal.dll is missing.
mkdir "$base/own"
cp "$root/build/i386/"{probeglide1.exe,glide.dll} "$base/own/"
run own own/probeglide1
cp "$base/component/placeholders/"*.dll "$bottle/drive_c/windows/syswow64/"
parts=()
for arch in i386 x86_64; do
    for probe in probe probe7 probe8 probe9 probeold; do run "$probe-$arch" "$arch/$probe" & parts+=($!); done
done
run glide i386/probeglide1 & parts+=($!)
run glide3x i386/probeglide3 & parts+=($!)
for part in 1 2 3; do run "glide2x-part$part" i386/probeglide "--part=$part" & parts+=($!); done
failed=0
for one in "${parts[@]}"; do wait "$one" || failed=1; done
exit $failed
