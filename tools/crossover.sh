#!/bin/bash
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
cx=/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/bin
base=$(mktemp -d /private/tmp/LegacyMetal.XXXXXXXX)
export CX_BOTTLE_PATH="$base/bottles"
name=LegacyMetal-stage0
bottle="$CX_BOTTLE_PATH/$name"
mkdir -p "$CX_BOTTLE_PATH"
echo "Test directory $base"
cd "$base"
"$cx/cxbottle" --bottle "$name" --create --template win10_64
test -d "$bottle/drive_c/windows/syswow64"
cp "$root"/build/i386/probe.exe probe32.exe
cp "$root"/build/x86_64/probe.exe probe64.exe
run() {
    local label=$1
    shift
    "$cx/wine" --bottle "$name" "$@" > "$base/$label.log" 2>&1 || { tail -25 "$base/$label.log"; return 1; }
    head -8 "$base/$label.log"
    tail -4 "$base/$label.log"
    grep -q 'PASS probe' "$base/$label.log"
    if [[ $label == metal* ]]; then
        test "$(grep -c '^presented ' "$base/$label.log")" = 30
        test "$(awk '/^presented / {print $3}' "$base/$label.log" | sort -u | wc -l)" -ge 2
    fi
}
run control --dll ddraw=b "$base/probe32.exe"
cp -R "$root/build/wine" "$bottle/lm"
cat >> "$bottle/cxbottle.conf" <<'CONF'

[Wine]
"DllPath" = "${CX_ROOT}/lib/wine/x86_64-windows:${CX_ROOT}/lib/wine/i386-windows:${CX_ROOT}/lib/wine:${WINEPREFIX}/lm"
CONF
marker() {
    local file="$bottle/drive_c/windows/$2/legacymetal.dll"
    cp "$bottle/lm/$1-windows/legacymetal.dll" "$file"
    printf 'Wine placeholder DLL\0' | dd of="$file" bs=1 seek=64 conv=notrunc 2>/dev/null
}
marker i386 syswow64
marker x86_64 system32
run metal32 "$base/probe32.exe" --metal
run metal64 "$base/probe64.exe" --metal
