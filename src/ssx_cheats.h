#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <rex/ppc/context.h>

// F1 > Cheats (ssx_cheats.cpp).
void SsxCheatsGiveCredits();
int SsxCheatsGearBefore(int stat);

// F1 > Riders (issue #43): every rider the loaded save has, as last found on the game's thread.
struct SsxRider {
  uint32_t id = 0;
  std::string name;
  bool readable = false;  // false: the save has no stats for this rider (then it can't be changed)
  int64_t xp = 0;
  int level = 1;          // from 1, as the game shows it
};
struct SsxRiders {
  bool loaded = false;           // a save is loaded
  std::vector<SsxRider> riders;  // by name
  std::vector<int64_t> level_xp;  // the XP that completes each level; its size is the highest level
};
SsxRiders SsxCheatsRiders();
// Raises a rider to an amount of XP, and the level it gives (never lower than now; up to the last level).
void SsxCheatsSetRiderXp(uint32_t id, int64_t xp);
// The level (from 1) an amount of XP gives, and the least XP of a level, from the game's XP table.
int SsxLevelForXp(const std::vector<int64_t>& level_xp, int64_t xp);
int64_t SsxXpForLevel(const std::vector<int64_t>& level_xp, int level);
// Works on the profile on the thread of the game's logic task (ssx_settings.cpp).
void SsxCheatsTick(PPCContext& ctx, uint8_t* base);
