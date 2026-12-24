CFLAGS = -O2 -Wall -Wextra -Werror
# Rosetta runs x87 math in software. Use SSE2 in 32-bit DLLs, and realign the stack on
# entry because 32-bit callers only guarantee four bytes.
SSE = -msse2 -mfpmath=sse -mstackrealign
# The oldest macOS that Schnitzel runs on. Without this only the builder's own version and newer ones work.
MACOS = 14.0
METAL = clang++ $(CFLAGS) -mmacosx-version-min=$(MACOS) -std=c++17 -fobjc-arc -framework Foundation -framework Metal -framework QuartzCore -framework CoreGraphics -framework AppKit
HEADERS = core/pattern.h bridge/protocol.h bridge/frame.h
HOST = metal/host.mm Makefile metal/frame.inc metal/gpu.inc metal/draw.inc shaders/dxso.h bridge/gpu.h bridge/macdrv.h $(HEADERS)
.PHONY: all test windows hosts
all: test windows build/wine/x86_64-unix/legacymetal.so
.PHONY: progress dashboard check-progress verify-hosts verify-native verify-export
progress:
	python3 tools/progress.py
dashboard:
	python3 tools/progress.py serve
check-progress:
	python3 tools/progress.py check
	python3 tests/progress_test.py
hosts:
	+python3 tools/progress.py record hosts $(MAKE) verify-hosts
verify-hosts: build/wine/x86_64-unix/legacymetal.so build/wine/aarch64-unix/legacymetal.so
test:
	+python3 tools/progress.py record native $(MAKE) verify-native
verify-native: build/pixels build/native build/shaders
	build/pixels
	build/native
	build/shaders
build/pixels: tests/pixels.c $(HEADERS)
	mkdir -p $(@D)
	$(CC) $(CFLAGS) $< -o $@
build/shaders: tests/shaders.cpp shaders/dxso.h pe/ddraw/blocks.h pe/glide/shader.h pe/glide/textures.h pe/glide/values.h
	mkdir -p $(@D)
	clang++ $(CFLAGS) -g -std=c++17 -fsanitize=address,undefined -fno-sanitize-recover=all $< -o $@
build/native: $(HOST)
	mkdir -p $(@D)
	$(METAL) -DLM_NATIVE $< -o $@
build/wine/x86_64-unix/legacymetal.so: $(HOST)
	mkdir -p $(@D)
	$(METAL) -arch x86_64 -dynamiclib -install_name @rpath/legacymetal.so $< -o $@

windows: build/i386/glide.dll build/i386/glide2x.dll build/i386/glide3x.dll build/i386/probeglide1.exe build/i386/probeglide.exe build/i386/probeglide3.exe build/i386/ddraw.dll build/x86_64/ddraw.dll build/i386/d3d9.dll build/x86_64/d3d9.dll build/i386/probe.exe build/x86_64/probe.exe build/i386/probe9.exe build/x86_64/probe9.exe build/i386/d3d8.dll build/x86_64/d3d8.dll build/i386/probe8.exe build/x86_64/probe8.exe build/i386/probe7.exe build/x86_64/probe7.exe build/i386/probeold.exe build/x86_64/probeold.exe build/wine/i386-windows/legacymetal.dll build/wine/x86_64-windows/legacymetal.dll
build/i386/probe.exe: MINGW = i686-w64-mingw32-gcc
build/wine/i386-windows/legacymetal.dll: MINGW = i686-w64-mingw32-gcc $(SSE)
build/x86_64/probe.exe build/wine/x86_64-windows/legacymetal.dll: MINGW = x86_64-w64-mingw32-gcc
build/%/probe.exe: tests/windows/ddraw_flip/main.c tests/windows/ddraw_flip/adapters.c tests/windows/ddraw_flip/activation.c tests/windows/ddraw_flip/stretch.c tests/windows/ddraw_flip/primary.c tests/windows/ddraw_flip/palette.c tests/windows/ddraw_flip/packed.c tests/windows/ddraw_flip/gdi.c tests/windows/ddraw_flip/chain.c tests/windows/ddraw_flip/modes.c tests/windows/ddraw_flip/clipper.c tests/windows/ddraw_flip/enumerate.c tests/windows/ddraw_flip/duplicate.c tests/windows/ddraw_flip/device2.c tests/windows/ddraw_flip/caps.c tests/windows/ddraw_flip/stack.c tests/windows/ddraw_flip/version7.c tests/windows/ddraw_flip/loose.c tests/windows/ddraw_flip/memory.c tests/windows/ddraw_flip/startup.c tests/windows/ddraw_flip/virtual.c tests/windows/ddraw_flip/gamma.c $(HEADERS)
	mkdir -p $(@D)
	$(MINGW) $(CFLAGS) $(filter %.c,$^) -o $@ -luser32 -ldxguid -luuid -lgdi32
build/i386/probe9.exe: MINGW = i686-w64-mingw32-gcc
build/x86_64/probe9.exe: MINGW = x86_64-w64-mingw32-gcc
build/%/probe8.exe: tests/windows/d3d8/probe.c tests/windows/d3d8/more.h
	mkdir -p $(@D)
	$(if $(filter i386,$*),i686,x86_64)-w64-mingw32-gcc $(CFLAGS) $< -o $@ -ldxguid -luuid -lgdi32
build/%/probe7.exe: tests/windows/d3d7/probe.c tests/windows/d3d7/more.h
	mkdir -p $(@D)
	$(if $(filter i386,$*),i686,x86_64)-w64-mingw32-gcc $(CFLAGS) $< -o $@ -ldxguid -luuid -lgdi32
build/%/probeold.exe: tests/windows/d3dold/probe.c tests/windows/d3dold/more.h
	mkdir -p $(@D)
	$(if $(filter i386,$*),i686,x86_64)-w64-mingw32-gcc $(CFLAGS) $< -o $@ -ldxguid -luuid -lgdi32
build/i386/probeglide.exe: tests/windows/glide/probe.c
build/i386/probeglide3.exe: tests/windows/glide/probe3.c
build/i386/probeglide1.exe: tests/windows/glide/probe1.c
build/i386/probeglide1.exe build/i386/probeglide.exe build/i386/probeglide3.exe:
	mkdir -p $(@D)
	i686-w64-mingw32-gcc $(CFLAGS) $< -o $@ -lgdi32
build/%/probe9.exe: tests/windows/d3d9/probe.c $(wildcard tests/windows/d3d9/*.h)
	mkdir -p $(@D)
	$(MINGW) $(CFLAGS) $< -o $@ -luser32 -ldxguid -luuid -lgdi32
build/wine/%-windows/legacymetal.dll: bridge/pe.c bridge/unix.h $(HEADERS)
	mkdir -p $(@D)
	$(MINGW) $(CFLAGS) -shared -Wl,--kill-at $< -o $@
	printf 'Wine builtin DLL\0' | dd of=$@ bs=1 seek=64 conv=notrunc 2>/dev/null

.PHONY: crossover test-ddraw crossover-offscreen crossover-activation
build/offscreen/legacymetal.so: $(HOST)
	mkdir -p $(@D)
	$(METAL) -DLM_OFFSCREEN_TEST -arch x86_64 -dynamiclib metal/host.mm -o $@
crossover-offscreen: windows build/offscreen/legacymetal.so
	python3 tools/progress.py record crossover-offscreen tools/crossover.sh --offscreen

crossover-activation: windows build/offscreen/legacymetal.so
	python3 tools/progress.py record crossover-activation tools/crossover.sh --activation

crossover: all
	python3 tools/progress.py record crossover tools/crossover.sh

# A folder Wine can search for builtin DLLs. Nothing goes into the game or the prefix.
.PHONY: component
component: windows build/wine/x86_64-unix/legacymetal.so
	rm -rf build/component
	mkdir -p build/component/i386-windows build/component/x86_64-windows build/component/x86_64-unix
	for arch in i386 x86_64; do for name in ddraw d3d9 d3d8; do \
	    cp build/$$arch/$$name.dll build/component/$$arch-windows/$$name.dll && \
	    printf 'Wine builtin DLL\0' | dd of=build/component/$$arch-windows/$$name.dll bs=1 seek=64 conv=notrunc 2>/dev/null || exit 1; \
	done; done
	cp build/wine/x86_64-unix/legacymetal.so build/component/x86_64-unix/ddraw.so
	cp build/wine/x86_64-unix/legacymetal.so build/component/x86_64-unix/d3d9.so
	cp build/wine/x86_64-unix/legacymetal.so build/component/x86_64-unix/d3d8.so
# Wine only looks into the folder for names that it finds in the prefix or beside the game. New prefixes
# have files for DirectX, but none for Glide. The placeholders are for that and belong into syswow64.
	mkdir -p build/component/placeholders
	for name in glide glide2x glide3x; do \
	    cp build/i386/$$name.dll build/component/i386-windows/$$name.dll && \
	    printf 'Wine builtin DLL\0' | dd of=build/component/i386-windows/$$name.dll bs=1 seek=64 conv=notrunc 2>/dev/null && \
	    cp build/i386/$$name.dll build/component/placeholders/$$name.dll && \
	    printf 'Wine placeholder DLL\0' | dd of=build/component/placeholders/$$name.dll bs=1 seek=64 conv=notrunc 2>/dev/null && \
	    cp build/wine/x86_64-unix/legacymetal.so build/component/x86_64-unix/$$name.so || exit 1; \
	done

# The same folder as a file to download. Schnitzel imports the unpacked folder.
VERSION = 0.1.0
.PHONY: release
release: component
	rm -rf build/release
	mkdir -p build/release/LegacyMetal-$(VERSION)
	cp -Rp build/component/ build/release/LegacyMetal-$(VERSION)/
	cp NOTICES.md build/release/LegacyMetal-$(VERSION)/
	sed 's/@VERSION@/$(VERSION)/g; s/@COMMIT@/$(shell git describe --always --dirty)/g; s/@MACOS@/$(MACOS)/g' tools/release.txt > build/release/LegacyMetal-$(VERSION)/README.txt
	tools/check-release.sh build/release/LegacyMetal-$(VERSION) $(MACOS)
	cd build/release && zip -rq LegacyMetal-$(VERSION).zip LegacyMetal-$(VERSION) && shasum -a 256 LegacyMetal-$(VERSION).zip

# Every hidden probe from that folder, as Schnitzel loads it. Pass ENGINE=/path/to/engine.
.PHONY: schnitzel-component-offscreen
schnitzel-component-offscreen: component build/offscreen/legacymetal.so
	LM_ENGINE="$(or $(ENGINE),$(error Set ENGINE))" python3 tools/progress.py record $@ tools/component.sh

# Hidden and visible probes on a Schnitzel engine. Pass ENGINE=/path/to/engine.
.PHONY: schnitzel-offscreen schnitzel
schnitzel-offscreen: windows build/offscreen/legacymetal.so
	LM_ENGINE="$(ENGINE)" python3 tools/progress.py record schnitzel-offscreen tools/crossover.sh --offscreen
schnitzel: all
	LM_ENGINE="$(ENGINE)" python3 tools/progress.py record schnitzel tools/crossover.sh

# The same probes on stock Wine. Pass ENGINE=/path/to/wine, the folder with bin and lib.
# Its own DirectDraw does not finish the control run here, so that step is skipped.
.PHONY: stock-offscreen stock stock-activation
stock-offscreen: windows build/offscreen/legacymetal.so
	LM_ENGINE="$(ENGINE)" python3 tools/progress.py record stock-offscreen tools/crossover.sh --offscreen
stock-activation: windows build/offscreen/legacymetal.so
	LM_ENGINE="$(ENGINE)" python3 tools/progress.py record stock-activation tools/crossover.sh --activation
stock: all
	LM_SKIP_CONTROL=1 LM_ENGINE="$(ENGINE)" python3 tools/progress.py record stock tools/crossover.sh

# Direct3D 9 on CrossOver, and with ENGINE on a Schnitzel engine or stock Wine.
D3D9 = crossover-d3d9 schnitzel-d3d9 stock-d3d9
.PHONY: $(D3D9) $(D3D9:=-offscreen)
$(D3D9): all
	LM_ENGINE="$(if $(filter crossover%,$@),,$(or $(ENGINE),$(error Set ENGINE)))" python3 tools/progress.py record $@ tools/d3d9.sh
$(D3D9:=-offscreen): windows build/offscreen/legacymetal.so
	LM_ENGINE="$(if $(filter crossover%,$@),,$(or $(ENGINE),$(error Set ENGINE)))" python3 tools/progress.py record $@ tools/d3d9.sh --offscreen

# Direct3D 8 in the same ways.
D3D8 = crossover-d3d8 schnitzel-d3d8 stock-d3d8
.PHONY: $(D3D8) $(D3D8:=-offscreen)
$(D3D8): all
	LM_ENGINE="$(if $(filter crossover%,$@),,$(or $(ENGINE),$(error Set ENGINE)))" python3 tools/progress.py record $@ tools/d3d8.sh
$(D3D8:=-offscreen): windows build/offscreen/legacymetal.so
	LM_ENGINE="$(if $(filter crossover%,$@),,$(or $(ENGINE),$(error Set ENGINE)))" python3 tools/progress.py record $@ tools/d3d8.sh --offscreen
# And Direct3D 7, which is part of ddraw.dll.
D3D7 = crossover-d3d7 schnitzel-d3d7 stock-d3d7
.PHONY: $(D3D7) $(D3D7:=-offscreen)
$(D3D7): all
	LM_ENGINE="$(if $(filter crossover%,$@),,$(or $(ENGINE),$(error Set ENGINE)))" python3 tools/progress.py record $@ tools/d3d7.sh
$(D3D7:=-offscreen): windows build/offscreen/legacymetal.so
	LM_ENGINE="$(if $(filter crossover%,$@),,$(or $(ENGINE),$(error Set ENGINE)))" python3 tools/progress.py record $@ tools/d3d7.sh --offscreen
# And Direct3D 1 to 3.
D3DOLD = crossover-d3dold schnitzel-d3dold stock-d3dold
.PHONY: $(D3DOLD) $(D3DOLD:=-offscreen)
$(D3DOLD): all
	LM_ENGINE="$(if $(filter crossover%,$@),,$(or $(ENGINE),$(error Set ENGINE)))" python3 tools/progress.py record $@ tools/d3dold.sh
$(D3DOLD:=-offscreen): windows build/offscreen/legacymetal.so
	LM_ENGINE="$(if $(filter crossover%,$@),,$(or $(ENGINE),$(error Set ENGINE)))" python3 tools/progress.py record $@ tools/d3dold.sh --offscreen

# And Glide.
GLIDE = crossover-glide schnitzel-glide stock-glide
.PHONY: $(GLIDE) $(GLIDE:=-offscreen)
$(GLIDE): all
	LM_ENGINE="$(if $(filter crossover%,$@),,$(or $(ENGINE),$(error Set ENGINE)))" python3 tools/progress.py record $@ tools/glide.sh
$(GLIDE:=-offscreen): windows build/offscreen/legacymetal.so
	LM_ENGINE="$(if $(filter crossover%,$@),,$(or $(ENGINE),$(error Set ENGINE)))" python3 tools/progress.py record $@ tools/glide.sh --offscreen

build/wine/aarch64-unix/legacymetal.so: $(HOST)
	mkdir -p $(@D)
	$(METAL) -arch arm64 -dynamiclib $< -o $@

build/i386/ddraw.dll: CXXPE = i686-w64-mingw32-g++ $(SSE) -Wl,--enable-stdcall-fixup
build/x86_64/ddraw.dll: CXXPE = x86_64-w64-mingw32-g++
build/i386/d3d9.dll: CXXPE = i686-w64-mingw32-g++ $(SSE) -Wl,--enable-stdcall-fixup
build/x86_64/d3d9.dll: CXXPE = x86_64-w64-mingw32-g++
build/%/d3d9.dll: $(wildcard pe/d3d9/*) shaders/dxso.h pe/ddraw/fullscreen.h pe/classic.h bridge/gpu.h bridge/frame.h bridge/unix.h
	mkdir -p $(@D)
	$(CXXPE) $(CFLAGS) -std=c++17 -fno-exceptions -fno-rtti -shared -static -Wl,--kill-at pe/d3d9/d3d9.cpp pe/d3d9/d3d9.def -o $@ -ldxguid -luuid -lgdi32
build/i386/d3d8.dll: CXXPE = i686-w64-mingw32-g++ $(SSE) -Wl,--enable-stdcall-fixup
build/x86_64/d3d8.dll: CXXPE = x86_64-w64-mingw32-g++
# Direct3D 8 brings the core along instead of loading the project's d3d9.dll.
build/%/d3d8.dll: $(wildcard pe/d3d8/*) $(wildcard pe/d3d9/*) shaders/dxso.h pe/ddraw/fullscreen.h pe/classic.h bridge/gpu.h bridge/frame.h bridge/unix.h
	mkdir -p $(@D)
	$(CXXPE) $(CFLAGS) -std=c++17 -fno-exceptions -fno-rtti -shared -static -Wl,--kill-at pe/d3d8/d3d8.cpp pe/d3d9/d3d9.cpp pe/d3d8/d3d8.def -o $@ -ldxguid -luuid -lgdi32
# All three versions of Glide as well. Their names keep the size of their arguments, so there is no --kill-at. Glide only exists for x86.
build/i386/glide.dll build/i386/glide2x.dll build/i386/glide3x.dll: build/i386/%.dll: $(wildcard pe/glide/*) $(wildcard pe/d3d9/*) shaders/dxso.h pe/ddraw/fullscreen.h pe/classic.h bridge/gpu.h bridge/frame.h bridge/unix.h
	mkdir -p $(@D)
	i686-w64-mingw32-g++ $(SSE) $(CFLAGS) -std=c++17 -fno-exceptions -fno-rtti -shared -static pe/glide/$*.cpp pe/d3d9/d3d9.cpp pe/glide/$*.def -o $@ -ldxguid -luuid -lgdi32
# Early Direct3D brings the core along, as Direct3D 8 does.
build/%/ddraw.dll: $(wildcard pe/ddraw/*) $(wildcard pe/d3d9/*) shaders/dxso.h pe/classic.h bridge/gpu.h bridge/frame.h bridge/unix.h
	mkdir -p $(@D)
	$(CXXPE) $(CFLAGS) -std=c++17 -fno-exceptions -fno-rtti -shared -static -Wl,--kill-at pe/ddraw/ddraw.cpp pe/d3d9/d3d9.cpp pe/ddraw/ddraw.def -o $@ -ldxguid -luuid -lgdi32

test-ddraw:
	+python3 tools/progress.py record export $(MAKE) verify-export
verify-export: build/i386/ddraw.dll
	@test -f build/i386/ddraw.dll || { echo 'FAIL missing build/i386/ddraw.dll (DirectDrawCreate)'; exit 1; }
	@i686-w64-mingw32-objdump -p build/i386/ddraw.dll | grep -E '\][[:space:]]+([[:xdigit:]]+[[:space:]]+)?DirectDrawCreate$$'
	@i686-w64-mingw32-objdump -p build/i386/ddraw.dll | grep -E '\][[:space:]]+([[:xdigit:]]+[[:space:]]+)?DirectDrawCreateClipper$$'
	@for name in DllGetClassObject DllCanUnloadNow DirectDrawCreateEx DirectDrawEnumerateA DirectDrawEnumerateExA DirectDrawEnumerateExW DirectDrawEnumerateW; do \
	    i686-w64-mingw32-objdump -p $< | grep -E "[[:space:]]$$name$$" || exit 1; \
	done
