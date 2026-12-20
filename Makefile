CFLAGS = -O2 -Wall -Wextra -Werror
METAL = clang++ $(CFLAGS) -std=c++17 -fobjc-arc -framework Foundation -framework Metal -framework QuartzCore
HEADERS = core/pattern.h bridge/protocol.h bridge/frame.h
HOST = metal/host.mm metal/frame.inc bridge/macdrv.h $(HEADERS)
.PHONY: all test windows hosts
all: test windows build/wine/x86_64-unix/legacymetal.so
hosts: build/wine/x86_64-unix/legacymetal.so build/wine/aarch64-unix/legacymetal.so
test: build/pixels build/native
	build/pixels
	build/native
build/pixels: tests/pixels.c $(HEADERS)
	mkdir -p $(@D)
	$(CC) $(CFLAGS) $< -o $@
build/native: $(HOST)
	mkdir -p $(@D)
	$(METAL) -DLM_NATIVE $< -o $@
build/wine/x86_64-unix/legacymetal.so: $(HOST)
	mkdir -p $(@D)
	$(METAL) -arch x86_64 -dynamiclib $< -o $@

windows: build/i386/ddraw.dll build/x86_64/ddraw.dll build/i386/probe.exe build/x86_64/probe.exe build/wine/i386-windows/legacymetal.dll build/wine/x86_64-windows/legacymetal.dll
build/i386/probe.exe build/wine/i386-windows/legacymetal.dll: MINGW = i686-w64-mingw32-gcc
build/x86_64/probe.exe build/wine/x86_64-windows/legacymetal.dll: MINGW = x86_64-w64-mingw32-gcc
build/%/probe.exe: tests/windows/ddraw_flip/main.c $(HEADERS)
	mkdir -p $(@D)
	$(MINGW) $(CFLAGS) $< -o $@ -luser32 -ldxguid -luuid
build/wine/%-windows/legacymetal.dll: bridge/pe.c $(HEADERS)
	mkdir -p $(@D)
	$(MINGW) $(CFLAGS) -shared -Wl,--kill-at $< -o $@
	printf 'Wine builtin DLL\0' | dd of=$@ bs=1 seek=64 conv=notrunc 2>/dev/null

.PHONY: crossover test-ddraw
crossover: all
	tools/crossover.sh

build/wine/aarch64-unix/legacymetal.so: $(HOST)
	mkdir -p $(@D)
	$(METAL) -arch arm64 -dynamiclib $< -o $@

build/i386/ddraw.dll: CXXPE = i686-w64-mingw32-g++ -Wl,--enable-stdcall-fixup
build/x86_64/ddraw.dll: CXXPE = x86_64-w64-mingw32-g++
build/%/ddraw.dll: pe/ddraw/ddraw.cpp pe/ddraw/ddraw.def bridge/frame.h
	mkdir -p $(@D)
	$(CXXPE) $(CFLAGS) -std=c++17 -fno-exceptions -fno-rtti -shared -static -Wl,--kill-at $< pe/ddraw/ddraw.def -o $@ -ldxguid -luuid

test-ddraw: build/i386/ddraw.dll
	@test -f build/i386/ddraw.dll || { echo 'FAIL missing build/i386/ddraw.dll (DirectDrawCreate)'; exit 1; }
	@i686-w64-mingw32-objdump -p build/i386/ddraw.dll | grep -E '\][[:space:]]+([[:xdigit:]]+[[:space:]]+)?DirectDrawCreate$$'
