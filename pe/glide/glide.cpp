// The Glide before 2.3, whose DLL is named glide.dll. It is Glide 2 with an older way to the frame buffer. See docs/glide.md.
#include "card.h"
#include "files.h"
static constexpr bool POWERS=false; // Whether levels and shapes count as powers of two, as in Glide 3
static constexpr bool EARLY=true;
#define API(result) extern "C" result __stdcall
#include "shared.inc"
#include "exports2.inc"
#include "exports1.inc"
