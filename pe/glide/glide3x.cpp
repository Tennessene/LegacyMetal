// Glide 3. See docs/glide.md.
#include "card.h"
#include "files.h"
static constexpr bool POWERS=true; // Whether levels and shapes count as powers of two, as in Glide 3
static constexpr bool EARLY=false; // Only glide.dll
#define API(result) extern "C" result __stdcall
#include "shared.inc"
#include "vertices3.h"
#include "exports3.inc"
