#!/bin/bash
set -eu
offscreen=0
hidden=0
case ${1:-} in
    --offscreen) offscreen=1; hidden=1 ;;
    --activation) offscreen=1 ;;
    "") ;;
    *) echo "Unknown probe mode $1" >&2; exit 2 ;;
esac
root=$(cd "$(dirname "$0")/.." && pwd)
cx=/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/bin
base=$(mktemp -d /private/tmp/LegacyMetal.XXXXXXXX)
export CX_BOTTLE_PATH="$base/bottles"
name=LegacyMetal-stage0
echo "Test directory $base"
if [[ -n ${LM_ENGINE:-} ]]; then
    # A Schnitzel engine or stock Wine folder, used read only with a new prefix. The variables follow
    # Schnitzel's WineRuntime.environment. It sets WINEDLLPATH to the engine alone, so
    # the second entry is what an integration has to add.
    bottle="$base/prefix"
    host="$LM_ENGINE/lib/wine/x86_64-unix/ntdll.so"
    wine() {
        local overrides=
        if [[ $1 == --dll ]]; then overrides=$2; shift 2; fi
        ( unset "${!WINE@}" "${!CX_@}" "${!DYLD_@}"
          export WINEPREFIX="$bottle" WINEDEBUG=fixme-all WINEDLLOVERRIDES="$overrides"
          export WINEDLLPATH="$LM_ENGINE/lib/wine:$bottle/lm"
          export DYLD_FALLBACK_LIBRARY_PATH="$LM_ENGINE/lib:$LM_ENGINE/lib/external:/usr/lib"
          exec "$LM_ENGINE/bin/wine" "$@" )
    }
    mkdir "$bottle"
    wine --dll 'mscoree=;mshtml=' wineboot --init > "$base/wineboot.log" 2>&1
    echo "Engine $("$LM_ENGINE/bin/wine" --version)"
else
    bottle="$CX_BOTTLE_PATH/$name"
    host="$cx/../lib/wine/x86_64-unix/wine"
    wine() { "$cx/wine" --bottle "$name" "$@"; }
    mkdir -p "$CX_BOTTLE_PATH"
    cd "$base"
    "$cx/cxbottle" --bottle "$name" --create --template win10_64
fi
cd "$base"
test -d "$bottle/drive_c/windows/syswow64"
cp "$root"/build/i386/probe.exe probe32.exe
cp "$root"/build/x86_64/probe.exe probe64.exe
run() {
    local label=$1
    shift
    if [[ -n ${LM_RESULTS:-} ]]; then echo "$label fail" >>"$LM_RESULTS"; fi
    wine "$@" > "$base/$label.log" 2>&1 || { tail -25 "$base/$label.log"; return 1; }
    head -8 "$base/$label.log"
    tail -4 "$base/$label.log"
    grep -q 'PASS probe' "$base/$label.log"
    if [[ $offscreen == 1 && $label == ddraw-* ]]; then
        local targets=132
        if [[ $hidden == 1 ]]; then
            grep -q 'PASS hidden mode leaves window unchanged' "$base/$label.log"
            targets=127
        fi
        test "$(grep -c '^offscreen ' "$base/$label.log")" = "$targets"
        test "$(awk '/^offscreen / {print $3}' "$base/$label.log" | sort -u | wc -l)" -ge 2
        ! grep -Eq '^(presented|updated) ' "$base/$label.log" || return 1
    elif [[ $label == metal* || $label == ddraw-* ]]; then
        local frames=30
        if [[ $label == ddraw-* ]]; then frames=93; fi
        test "$(grep -c '^presented ' "$base/$label.log")" = "$frames"
        test "$(awk '/^presented / {print $3}' "$base/$label.log" | sort -u | wc -l)" -ge 2
    fi
    if [[ $label == ddraw-* || $label == async || $label == control ]]; then
        if [[ $label == control ]]; then
            grep -q 'PASS control duplicate creation and release orders' "$base/$label.log"
        else
            grep -q 'PASS duplicate shared pixels, GDI, overlap and both release orders' "$base/$label.log"
            grep -q 'PASS surface enumeration filters, cancellation and callback releases' "$base/$label.log"
            grep -q 'PASS adapter enumeration ordinals 9-12 and callback device creation' "$base/$label.log"
            grep -q 'PASS explicit and hidden HWND clip change polling' "$base/$label.log"
        fi
        grep -q 'PASS standalone clipper ordinal 7 and hidden HWND list' "$base/$label.log"
        if [[ $hidden == 0 ]]; then grep -q 'PASS visible and moved HWND clip filters' "$base/$label.log"; fi
        grep -q 'PASS DirectDraw 2 identity, video memory query and cross-version blit' "$base/$label.log"
        grep -q 'PASS DirectDraw caps, legacy sizes' "$base/$label.log"
        grep -q 'PASS current mode, frequency, filters and callback cancellation' "$base/$label.log"
        grep -q 'PASS primary edges' "$base/$label.log"
        grep -q 'PASS primary offset stretch' "$base/$label.log"
        grep -q 'PASS primary write-only lock' "$base/$label.log"
        grep -q 'PASS primary read-modify-write lock' "$base/$label.log"
        grep -q 'PASS primary source key stretch' "$base/$label.log"
        grep -q 'PASS primary source override crop' "$base/$label.log"
        grep -q 'PASS primary fill' "$base/$label.log"
        grep -q 'PASS palette attachment and updates' "$base/$label.log"
        grep -q 'PASS palette unchanged indices' "$base/$label.log"
        grep -q 'PASS palette index key and fill' "$base/$label.log"
        grep -q 'PASS BGR24 padded stretch and self-overlap' "$base/$label.log"
        grep -q 'PASS chain 2 buffers' "$base/$label.log"
        grep -q 'PASS chain 3 buffers' "$base/$label.log"
        test "$(grep -c 'DC colors and last padded pixel' "$base/$label.log")" = 3
        grep -q 'PASS shared palette, indexed DC refresh' "$base/$label.log"
        grep -q 'PASS primary DC screen coordinates' "$base/$label.log"
        grep -q 'PASS GDI offscreen DC, lock, fill and 18 primary pixels' "$base/$label.log"
        grep -q 'PASS BGR24 fill, keyed crop and 85 primary pixels' "$base/$label.log"
        test "$(grep -c 'to XRGB32 conversion 85 pixels' "$base/$label.log")" = 3
        grep -q 'PASS RGB555 fill, key and stretch' "$base/$label.log"
        grep -q 'PASS RGB565 fill, key and stretch' "$base/$label.log"
        grep -q 'PASS palette index stretch' "$base/$label.log"
    fi
    if [[ $label == ddraw-i386 || $label == async ]]; then
        grep -q 'PASS calls with every four-byte stack alignment' "$base/$label.log"
    fi
    if [[ $label == ddraw-* || $label == async ]]; then
        grep -q 'PASS DirectDraw 4 and 7 devices' "$base/$label.log"
        grep -q 'PASS several locks on one surface' "$base/$label.log"
        grep -q 'PASS classic display modes are listed' "$base/$label.log"
        grep -q 'PASS several desktop locks' "$base/$label.log"
        # The shape follows a clipped child only: four parts, moved to a corner, then whole.
        test "$(sed -n '/^child without/,/^PASS child windows/p' "$base/$label.log" | grep -E '^(child|shape)' | tr -d '\r' | paste -sd '|' -)" = "child without clipping|child clipped|shape 4: 0,0,652x30 0,30,40x20 130,30,522x20 0,50,652x426|child moved|shape 2: 90,0,562x20 0,20,652x456|child gone|shape 0:"
        grep -q 'PASS creation through COM' "$base/$label.log"
        grep -q 'PASS video memory reports' "$base/$label.log"
        grep -q 'PASS alpha surfaces and possible surfaces' "$base/$label.log"
        grep -q 'PASS surfaces over program memory' "$base/$label.log"
        grep -q 'PASS private data and uniqueness values' "$base/$label.log"
        grep -q 'PASS raster operations without a pattern' "$base/$label.log"
        grep -q 'PASS copies between twelve pairs of RGB formats' "$base/$label.log"
        grep -q 'PASS cooperation without a window' "$base/$label.log"
        grep -q 'PASS mirrored blits, raster operations' "$base/$label.log"
        grep -q 'PASS desktop drawing and locks without a clipper' "$base/$label.log"
        test "$(grep -c 'PASS palette RGB 65 pixels' "$base/$label.log")" = 2
        grep -q 'PASS indexed duplicate independent palettes, alternating DC writes and XRGB32 conversion' "$base/$label.log"
        grep -q 'PASS palette snapshot after full stretch' "$base/$label.log"
        grep -q 'PASS primary destination key' "$base/$label.log"
        grep -q 'PASS primary combined key overrides' "$base/$label.log"
        test "$(grep -c 'source key before conversion' "$base/$label.log")" = 3
        grep -q 'PASS indexed to XRGB32 keyed BltFast' "$base/$label.log"
        grep -q 'PASS repeated full draws and invalidation' "$base/$label.log"
        grep -q 'PASS bounded source edits' "$base/$label.log"
        grep -q 'PASS primary disjoint source edits' "$base/$label.log"
        grep -q 'PASS primary source fill' "$base/$label.log"
        grep -q 'PASS primary edit after readback' "$base/$label.log"
        grep -q 'PASS primary edit without base' "$base/$label.log"
        grep -q 'PASS primary sublock' "$base/$label.log"
        grep -q 'PASS primary resize' "$base/$label.log"
        grep -q 'PASS primary shrink' "$base/$label.log"
    fi
    if [[ $label == control || $label == ddraw-* ]]; then
        grep -q 'PASS overlapping self-stretch 63 pixels' "$base/$label.log"
        grep -q 'PASS negative origin 63 pixels' "$base/$label.log"
        grep -q 'PASS sprite keys, overrides and removal' "$base/$label.log"
        grep -q 'PASS composited sprite 19200 pixels' "$base/$label.log"
        grep -q 'PASS horizontal and vertical overlap' "$base/$label.log"
        grep -q 'PASS rectangular lock, color fill and BltFast' "$base/$label.log"
    fi
    if [[ $label == ddraw-* ]]; then
        test "$(grep -c 'upload=0$' "$base/$label.log")" = 34
        test "$(grep -c 'upload=76800$' "$base/$label.log")" = 3
        local full=offscreen edits=8 count=9 restored="" delayed=""
        if [[ $hidden == 0 ]]; then
            if [[ $offscreen == 0 ]]; then full=presented; fi
            edits=11
            count=14
            delayed=" first=ff2478ac first=ff215783"
            grep -q 'PASS minimized startup, deferred fullscreen and immediate RGB fill' "$base/$label.log"
            grep -q 'PASS minimized indexed chain and retained front' "$base/$label.log"
            grep -q 'PASS maximized window' "$base/$label.log"
            grep -q 'PASS delayed fullscreen and device release restoration' "$base/$label.log"
            restored=" first=ff352c23 first=ff352c23 first=ff352c23"
            grep -q 'PASS pointer confined to the logical mode' "$base/$label.log"
            grep -q 'PASS exclusive fullscreen flips and window restoration' "$base/$label.log"
            awk -v frame="$full" '/^fullscreen client / {size=$3} $1==frame && size {if ($3!=size) exit 1; n++} END {if(n!=29) exit 1}' "$base/$label.log"
            grep -q 'PASS cross-process loss, locked back buffer and foreground restoration' "$base/$label.log"
            grep -q 'PASS focus loss, blocked writes and restored indexed chain' "$base/$label.log"
        fi
        # Full, unchanged, read lock, one pixel, duplicate pixel, two distant pixels,
        # unchanged, fill, pixel after readback, pixel without a base, GDI.
        local edited
        edited=$(awk -v full="$full" '$1==full && $5=="first=ff6b1d00" {sub("upload=","",$6); print $6}' "$base/$label.log" | paste -sd ' ' -)
        echo "source edit uploads $edited"
        test "$edited" = "512 0 0 4 4 312 0 80 4 512 512"
        test "$(grep -c "^$full .*upload=1024$" "$base/$label.log")" = "$edits"
        test "$(grep -c "^$full .*upload=65024$" "$base/$label.log")" = 4
        # Three version 7 flips: yellow, green and blue at 16 bits. Then four slower ones.
        test "$(awk -v full="$full" '$1==full && $6=="upload=153600" {print $5}' "$base/$label.log" | paste -sd ' ' -)" = "first=ffffff00 first=ff00ff00 first=ff0000ff first=ff00ff00 first=ff0000ff first=ff00ff00 first=ff0000ff"
        grep -q 'PASS DirectDraw 7 fullscreen flips' "$base/$label.log"
        # Black palette, flip, four fades, one moved sprite, flip back to the GDI surface.
        local fade
        fade=$(awk -v full="$full" '$1==full && ($6=="upload=308224" || seen) && n<9 {seen=1; n++; sub("first=ff","",$5); sub("upload=","",$6); print $5 ":" $6}' "$base/$label.log" | paste -sd ' ' -)
        test "$fade" = "000000:308224 000000:308224 2900fe:1024 5100fe:1024 7900fe:1024 a101fe:1024 a101fe:1024 a101fe:20896 a100ff:308224"
        # Every logical mode here was a 4:3 picture. Allow for rounding to whole pixels.
        awk '/^picture / {split($2,p,"x"); split($6,c,"x"); d=p[1]*3-p[2]*4; if (d<0) d=-d; if (d>4 || (p[1]!=c[1] && p[2]!=c[2])) exit 1; n++} END {if (!n) exit 1}' "$base/$label.log"
        grep -q 'PASS game startup, palette fade' "$base/$label.log"
        grep -q 'LegacyMetal unsupported SetCooperativeLevel flags 00000088' "$base/$label.log"
        # A picture before the mode change, the same one restored and the next mode's first.
        test "$(awk -v full="$full" '$1==full && $5=="first=ffff00ff" && $6=="upload=240000" {seen=1} $1==full && seen && n<3 {n++; print $5 ":" $6}' "$base/$label.log" | paste -sd ' ' -)" = "first=ffff00ff:upload=240000 first=ffff00ff:upload=0 first=ff345678:upload=786432"
        grep -q 'PASS mode changes with an existing primary' "$base/$label.log"
        # Two written parts and one read part give a single picture after the last Unlock.
        test "$(awk -v full="$full" '/^PASS mode changes/ {on=1} /^PASS several primary/ {on=0} /^last lock/ {print "last"} on && $1==full {print $5 ":" $6}' "$base/$label.log" | paste -sd ' ' -)" = "first=ff315273:upload=442368 last first=ff7391b5:upload=87984"
        grep -q 'PASS several primary locks shown together' "$base/$label.log"
        grep -q 'PASS cooperation changes with an existing primary' "$base/$label.log"
        grep -q 'PASS virtual indexed primary' "$base/$label.log"
        grep -q 'PASS DirectDraw 2 shared logical mode, refresh and flags' "$base/$label.log"
        grep -q 'PASS virtual RGB modes' "$base/$label.log"
        local colors
        colors=$(awk -v full="$full" '$1==full {print $5}' "$base/$label.log" | tail -n "$count" | paste -sd ' ' -)
        test "$colors" = "first=ff08111a first=ff153d78 first=ff974d1c first=ffc94184 first=ff352c23$restored first=ff08111a first=ff00ff00 first=ff563412 first=ff563412$delayed"
        local update=updated
        if [[ $offscreen == 1 ]]; then
            update=offscreen
        else
            test "$(grep -c '^updated ' "$base/$label.log")" = 39
        fi
        grep -q "^$update .*upload=72$" "$base/$label.log"
        test "$(grep -c "^$update .*upload=132$" "$base/$label.log")" = 2
        grep -q "^$update .*upload=255$" "$base/$label.log"
        test "$(grep -c "^$update .*upload=170$" "$base/$label.log")" = 2
        test "$(grep -c '^.*upload=1089$' "$base/$label.log")" = 5
        grep -q "^$full .*first=ff291346 upload=1024$" "$base/$label.log"
        grep -q "^$full .*first=fff8630c upload=1089$" "$base/$label.log"
        grep -q "^$full .*first=ff291646 upload=1089$" "$base/$label.log"
        if [[ $offscreen == 0 ]]; then
            test "$(grep -c '^presented .*first=ff173b58' "$base/$label.log")" = 1
        fi
        grep -q "^$update .*upload=4$" "$base/$label.log"
        grep -q 'PASS clipped self-copy 63 pixels' "$base/$label.log"
        grep -q 'PASS nine clip rectangles 63 pixels' "$base/$label.log"
        grep -q 'PASS game-local export' "$base/$label.log"
        test "$(grep -c 'PASS COM' "$base/$label.log")" = 3
        if [[ $offscreen == 0 ]]; then
            test "$(grep -c '^presented .*first=ffff0000' "$base/$label.log")" = 15
            test "$(grep -c '^presented .*first=ff123456' "$base/$label.log")" = 15
        fi
        grep -q 'drained=1' "$base/$label.log"
    elif [[ $label == async ]]; then
        grep -q 'verify=0' "$base/$label.log"
        grep -q 'drained=1' "$base/$label.log"
        grep -q 'Blt submissions=140' "$base/$label.log"
    fi
    if [[ -n ${LM_RESULTS:-} ]]; then echo "$label pass" >>"$LM_RESULTS"; fi
}
# Set LM_SKIP_CONTROL when the runner cannot finish its own DirectDraw.
if [[ $offscreen == 0 && -z ${LM_SKIP_CONTROL:-} ]]; then run control --dll ddraw=b "$base/probe32.exe"; fi
# Ship only the verified host slice for this runner.
test "$(lipo -archs "$host")" = x86_64
mkdir "$bottle/lm"
cp -R "$root/build/wine/"{i386-windows,x86_64-windows} "$bottle/lm/"
if [[ $offscreen == 1 ]]; then
    mkdir "$bottle/lm/x86_64-unix"
    cp "$root/build/offscreen/legacymetal.so" "$bottle/lm/x86_64-unix/"
else
    cp -R "$root/build/wine/x86_64-unix" "$bottle/lm/"
fi
if [[ -z ${LM_ENGINE:-} ]]; then cat >> "$bottle/cxbottle.conf" <<'CONF'

[Wine]
"DllPath" = "${CX_ROOT}/lib/wine/x86_64-windows:${CX_ROOT}/lib/wine/i386-windows:${CX_ROOT}/lib/wine:${WINEPREFIX}/lm"
CONF
fi
marker() {
    local file="$bottle/drive_c/windows/$2/legacymetal.dll"
    cp "$bottle/lm/$1-windows/legacymetal.dll" "$file"
    printf 'Wine placeholder DLL\0' | dd of="$file" bs=1 seek=64 conv=notrunc 2>/dev/null
}
marker i386 syswow64
marker x86_64 system32
if [[ $offscreen == 0 ]]; then
    run metal32 "$base/probe32.exe" --metal
    run metal64 "$base/probe64.exe" --metal
fi
mode=--ddraw
if [[ $hidden == 1 ]]; then mode=--offscreen; fi
for arch in i386 x86_64; do
    mkdir "$base/$arch"
    cp "$root/build/$arch/"{probe.exe,ddraw.dll} "$base/$arch/"
    label=ddraw-$arch
    run "$label" --dll ddraw=n "$base/$arch/probe.exe" "$mode"

done
if [[ $offscreen == 1 && $hidden == 0 ]]; then exit 0; fi
if [[ $offscreen == 0 ]]; then
    run async --dll ddraw=n "$base/i386/probe.exe" --async
else
    run async --dll ddraw=n "$base/i386/probe.exe" --offscreen-async
fi
