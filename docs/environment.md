# Test host

- macOS 27.2.1 build 26B131, arm64, Apple M5 with 8 GPU cores. The arm64 process created a Metal device and queue. Rosetta ran x86_64 processes.
- xcode-select points at /Library/Developer/CommandLineTools. xcrun 72, SDK 27.3, Apple clang 21.0.0 (clang-2100.5.3.3). Xcode 27.3 build 27C47 is also installed. The offline metal compiler resolves only with DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer here. This probe needs no offline shader compilation.
- Homebrew i686-w64-mingw32-gcc and x86_64-w64-mingw32-gcc 16.2.0. Public ddraw.h from MinGW-w64. No standalone wine, wine64, winegcc or winebuild on PATH. No stock Wine development tree identified.
- CrossOver 26.3.0.39832, cxoffice-26.3.0rc2, win10_64 bottle. file reported x86_64 Mach-O wine, ntdll.so and winemac.so. PE32 reported WoW64 enabled, PE64 disabled. Both loaded the x86_64-only host library and logged the Apple M5.
- Schnitzel engine 26.3.0-7 present as an x86_64 executable. No built launcher located. No Pfanne or assembly used. No Windows hardware baseline.
- The sandboxed native GPU check returned 2. Running with GPU access passed. A macOS file access notification was reported during initial setup. Its specific target was not identified. The final runner creates the bottle and runs probes under /private/tmp.
