# Shared by the test scripts, which source it after setting root and offscreen.
# Creates a disposable prefix on CrossOver, or on the engine in LM_ENGINE, and enters it.
cx=/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/bin
base=$(mktemp -d /private/tmp/LegacyMetal.XXXXXXXX)
export CX_BOTTLE_PATH="$base/bottles"
name=LegacyMetal-stage0
echo "Test directory $base"
# A prefix takes up to 1.4 GB. After a run that passed only the logs stay. After a failure
# everything does. LM_KEEP=1 always keeps it.
cleanup() {
    local code=$?
    if [[ $code != 0 || -n ${LM_KEEP:-} ]]; then echo "Kept $base"; return; fi
    if [[ -n ${LM_ENGINE:-} ]]; then
        WINEPREFIX="$base/prefix" "$LM_ENGINE/bin/wineserver" -k 2>/dev/null || true
    else
        WINEPREFIX="$bottle" "$cx/wineserver" -k 2>/dev/null || true
    fi
    sleep 1
    # Named in full, so that nothing outside this run's own folder can match.
    if [[ $base == /private/tmp/LegacyMetal.???????? ]]; then rm -rf "${base:?}/prefix" "${base:?}/bottles"; fi
}
trap cleanup EXIT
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
# A crash belongs in the log, not in a dialog that waits for someone.
wine reg add 'HKCU\Software\Wine\WineDbg' /v ShowCrashDialog /t REG_DWORD /d 0 /f > "$base/reg.log" 2>&1
# Add LegacyMetal's Unix library to the prefix. Runs before this use Wine's own DLLs.
install_host() {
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
}
