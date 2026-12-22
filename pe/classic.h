#pragma once
#include <windows.h>

// Display sizes that old programs look for. Modes are logical, so these always work.
static constexpr WORD classicSizes[][2]={{320,200},{320,240},{400,300},{512,384},{640,400},{640,480},
                                         {800,600},{1024,768},{1152,864},{1280,960},{1280,1024}};
