CFLAGS = -O2 -Wall -Wextra -Werror
METAL = clang++ $(CFLAGS) -std=c++17 -fobjc-arc -framework Foundation -framework Metal -framework QuartzCore
HEADERS = core/pattern.h bridge/protocol.h
.PHONY: all test windows
all: test windows build/wine/x86_64-unix/legacymetal.so
test: build/pixels build/native
	build/pixels
	build/native
build/pixels: tests/pixels.c $(HEADERS)
	mkdir -p $(@D)
	$(CC) $(CFLAGS) $< -o $@
build/native: metal/host.mm $(HEADERS)
	mkdir -p $(@D)
	$(METAL) -DLM_NATIVE $< -o $@
build/wine/x86_64-unix/legacymetal.so: metal/host.mm $(HEADERS)
	mkdir -p $(@D)
	$(METAL) -arch x86_64 -dynamiclib $< -o $@

windows: build/i386/probe.exe build/x86_64/probe.exe build/wine/i386-windows/legacymetal.dll build/wine/x86_64-windows/legacymetal.dll
build/i386/probe.exe build/wine/i386-windows/legacymetal.dll: MINGW = i686-w64-mingw32-gcc
build/x86_64/probe.exe build/wine/x86_64-windows/legacymetal.dll: MINGW = x86_64-w64-mingw32-gcc
build/%/probe.exe: tests/windows/ddraw_flip/main.c $(HEADERS)
	mkdir -p $(@D)
	$(MINGW) $(CFLAGS) $< -o $@ -luser32
build/wine/%-windows/legacymetal.dll: bridge/pe.c $(HEADERS)
	mkdir -p $(@D)
	$(MINGW) $(CFLAGS) -shared -Wl,--kill-at $< -o $@
	printf 'Wine builtin DLL\0' | dd of=$@ bs=1 seek=64 conv=notrunc 2>/dev/null

.PHONY: crossover test-ddraw
crossover: all
	tools/crossover.sh

# Stage 1 gate. Check our local artifact without permitting Wine fallback.
test-ddraw:
	@test -f build/i386/ddraw.dll || { echo 'FAIL missing build/i386/ddraw.dll (DirectDrawCreate)'; exit 1; }
	@i686-w64-mingw32-objdump -p build/i386/ddraw.dll | grep -E '\][[:space:]]+([[:xdigit:]]+[[:space:]]+)?DirectDrawCreate$$'
