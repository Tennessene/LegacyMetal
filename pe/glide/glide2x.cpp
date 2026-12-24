// Glide 2. See docs/glide.md.
#include "card.h"
#include "files.h"
static constexpr bool POWERS=false; // Whether levels and shapes count as powers of two, as in Glide 3
static constexpr bool EARLY=false; // Only glide.dll
#define API(result) extern "C" result __stdcall
#include "shared.inc"
#include "exports2.inc"
