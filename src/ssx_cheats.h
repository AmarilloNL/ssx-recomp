#pragma once

#include <cstdint>

#include <rex/ppc/context.h>

// F1 > Cheats (ssx_cheats.cpp).
void SsxCheatsGiveCredits();
int SsxCheatsGearBefore(int stat);

// Level up (issue #43): the current rider's level (from 1) and the last level, as last found on the game's thread.
enum SsxRiderState { kRiderNone, kRiderCanLevel, kRiderMax };
SsxRiderState SsxCheatsRider(int* level, int* max);
void SsxCheatsLevelUp();
// Runs the level up on the thread of the game's logic task (ssx_settings.cpp).
void SsxCheatsTick(PPCContext& ctx, uint8_t* base);
