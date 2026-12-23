// The Glide before 2.3, whose DLL is named glide.dll. It is Glide 2 with an older way to the frame buffer. See docs/glide.md.
#include "card.h"
static constexpr bool EARLY=true;
#define API(result) extern "C" result __stdcall
#include "shared.inc"
#include "exports2.inc"
#include "exports1.inc"
