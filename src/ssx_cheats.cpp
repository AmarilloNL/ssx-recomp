// ssx - cheats (issue #21), in F1 > Cheats.
//
// The rider's boost and Tricky state is updated once a frame by one function, whose object holds
// pointers to the values (the same values the HUD shows):
//   +76  the tuning record: +540 the boost maximum
//   +120 Tricky on (byte), +124 Super Tricky on (byte); both worked out at the end of the update
//   +128 the Tricky timer (Tricky is on while it is above 0), +132 the same from 0 to 1 (the HUD's)
//   +136 the Super Tricky timer, +140 the same from 0 to 1
//   +144 the Super Tricky meter (Super Tricky while it is 1 during Tricky)
//   +148 the boost, +152 the boost from 0 to 1 (the HUD's meter)
//   +496, +504, +508: switches (bytes) the update only reads: +504 keeps Tricky and Super Tricky
//   full, +496 keeps Tricky full, and +508 with it clears Super Tricky. Tricky's length depends on
//   more than the tuning record, so the always-Tricky cheats turn these on for the game's own
//   update and put them back after it.
// These values aren't saved: turning a cheat off hands them back to the game.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/hook.h>

#include "generated/default/ssx_pch.h"
#include "ssx_cheats.h"
#include "ssx_guest.h"

REXCVAR_DEFINE_BOOL(ssx_cheat_infinite_boost, false, "SSX", "Cheat: boost never runs out");
REXCVAR_DEFINE_BOOL(ssx_cheat_infinite_credits, false, "SSX", "Cheat: everything is free, your credits stay as they are");
REXCVAR_DEFINE_BOOL(ssx_cheat_infinite_rewinds, false, "SSX", "Cheat: rewinds are never used up");
REXCVAR_DEFINE_BOOL(ssx_cheat_no_rewinds, false, "SSX", "Cheat: rewinds can't be used");
REXCVAR_DEFINE_BOOL(ssx_cheat_slow_motion, false, "SSX", "Cheat: hold LB for slow motion (LB doesn't rewind)");
REXCVAR_DEFINE_BOOL(ssx_cheat_infinite_lift, false, "SSX", "Cheat: a wingsuit's lift never fades during a flight");
REXCVAR_DEFINE_BOOL(ssx_cheat_infinite_headlamp, false, "SSX", "Cheat: the headlamp's battery never runs out");
REXCVAR_DEFINE_BOOL(ssx_cheat_infinite_goggles, false, "SSX", "Cheat: the pulse goggles' battery never runs out");
REXCVAR_DEFINE_BOOL(ssx_cheat_infinite_wingsuit, false, "SSX", "Cheat: the wingsuit never wears out");
REXCVAR_DEFINE_BOOL(ssx_cheat_infinite_armour, false, "SSX", "Cheat: armour never wears out");
REXCVAR_DEFINE_BOOL(ssx_cheat_infinite_ice_axes, false, "SSX", "Cheat: ice axes never wear out");
REXCVAR_DEFINE_BOOL(ssx_cheat_infinite_oxygen, false, "SSX", "Cheat: oxygen (and the oxygen tanks) never run out");
REXCVAR_DEFINE_BOOL(ssx_cheat_infinite_warmth, false, "SSX", "Cheat: the cold never lowers the core temperature");
REXCVAR_DEFINE_BOOL(ssx_cheat_keep_combo, false, "SSX", "Cheat: a wipeout banks the combo instead of losing it");
REXCVAR_DEFINE_BOOL(ssx_cheat_keep_multiplier, false, "SSX", "Cheat: the trick multiplier never goes down");
REXCVAR_DEFINE_BOOL(ssx_cheat_max_gear, false, "SSX", "Cheat: every gear stat at its best");
REXCVAR_DEFINE_BOOL(ssx_cheat_big_head, false, "SSX", "Cheat: a big head");
REXCVAR_DEFINE_BOOL(ssx_cheat_big_hands, false, "SSX", "Cheat: big hands");
REXCVAR_DEFINE_BOOL(ssx_cheat_glowing, false, "SSX", "Cheat: a glowing suit");
REXCVAR_DEFINE_BOOL(ssx_cheat_ride_uphill, false, "SSX", "Cheat: no push back or slowdown riding back up the mountain");
REXCVAR_DEFINE_BOOL(ssx_cheat_no_out_of_bounds, false, "SSX",
                    "Cheat: no death planes and no push back: ride anywhere, also where the game would rewind you");
REXCVAR_DEFINE_BOOL(ssx_cheat_no_whiteout, false, "SSX", "Cheat: no whiteout fog: clear skies on the whiteout drops");
REXCVAR_DEFINE_BOOL(ssx_cheat_no_reverse_camera, false, "SSX",
                    "Cheat: the avalanche drops use the normal camera behind the rider");
REXCVAR_DEFINE_INT32(ssx_cheat_tricky, 0, "SSX",
                     "Cheat: 0 Tricky as normal, 1 always Tricky, 2 always Super Tricky, 3 never Tricky");

namespace {
enum TrickyCheat { kNormal = 0, kAlways = 1, kAlwaysSuper = 2, kNever = 3 };

// Turns a switch byte on for the length of the game's update; the destructors put them back in
// reverse order, so two switches at the same address still end as they were.
struct ScopedSwitch {
  uint32_t address = 0;
  uint8_t* base = nullptr;
  uint8_t old = 0;
  void On(uint8_t* b, uint32_t a) {
    if (!a) return;
    base = b;
    address = a;
    old = REX_LOAD_U8(a);
    REX_STORE_U8(a, 1);
  }
  ~ScopedSwitch() {
    if (address) REX_STORE_U8(address, old);
  }
};

void StoreFloat(uint8_t* base, uint32_t field, uint32_t bits) {
  if (field) REX_STORE_U32(field, bits);
}

float LoadFloat(uint8_t* base, uint32_t field) {
  const uint32_t bits = REX_LOAD_U32(field);
  float f;
  std::memcpy(&f, &bits, 4);
  return f;
}

uint32_t FloatBits(float f) {
  uint32_t bits;
  std::memcpy(&bits, &f, 4);
  return bits;
}

constexpr float kBoostFloor = 0.05f;  // infinite boost: the least boost left, a part of full
}  // namespace

REX_EXTERN(SSX_FN_BOOST_UPDATE_IMP);
REX_HOOK_RAW(SSX_FN_BOOST_UPDATE) {
  const uint32_t self = ctx.r3.u32;
  const int tricky = REXCVAR_GET(ssx_cheat_tricky);
  {
    ScopedSwitch full, no_super;
    if (tricky == kAlwaysSuper) {
      full.On(base, REX_LOAD_U32(self + 504));
    } else if (tricky == kAlways) {
      full.On(base, REX_LOAD_U32(self + 496));
      no_super.On(base, REX_LOAD_U32(self + 508));
    }
    SSX_FN_BOOST_UPDATE_IMP(ctx, base);
  }  // the switches are back as the game had them

  if (tricky == kNever) {
    // Tricky ends at once. Boost still fills up to full; only the overflow past full starts Tricky,
    // and a full boost doesn't overflow, so the game doesn't start it again on its own.
    for (uint32_t field : {128u, 132u, 136u, 140u, 144u}) StoreFloat(base, REX_LOAD_U32(self + field), 0);
    for (uint32_t field : {120u, 124u}) {
      if (uint32_t flag = REX_LOAD_U32(self + field)) REX_STORE_U8(flag, 0);
    }
  }
  if (REXCVAR_GET(ssx_cheat_infinite_boost)) {
    // Boost is used and filled as normal (so tricks and flare start Tricky as usual), but never drops
    // below a sliver: boosting never stops, and the end of Tricky doesn't leave a full meter.
    const uint32_t tuning = REX_LOAD_U32(self + 76), raw = REX_LOAD_U32(self + 148), meter = REX_LOAD_U32(self + 152);
    if (tuning && raw && meter) {
      const float floor = kBoostFloor * LoadFloat(base, tuning + 540);
      if (LoadFloat(base, raw) < floor) {
        StoreFloat(base, raw, FloatBits(floor));
        StoreFloat(base, meter, FloatBits(kBoostFloor));  // the HUD's meter, 0 to 1
      }
    }
  }
}

// Everything is free. Every change to the profile's credits goes through one function (a purchase adds a
// negative amount), which also updates the credits the menus show: with the cheat on, a purchase adds
// nothing. The menus and stores read the credits through a getter that reports at least 999,999,999, so
// everything is affordable (boards can cost more than 10,000,000; it stays under the 1,000,000,000 the game
// checks the credits for), except the reads that put the credits on screen (SSX_CREDITS_SHOWN_*):
// those get the real ones, so the credits shown don't change. The store checks a price against the credits
// shown, so with the cheat on that check always finds enough. Adding reads the profile itself, so the saved
// credits stay the real ones (and rewards still add to them).
//
// +1,000,000 credits (a button in F1 > Cheats) is a gift that stays: the next time the game reads the credits
// (on its own thread), the profile gets it through the game's own add, like a reward, and the menus their
// new credits. It isn't counted as earned.
namespace {
constexpr int32_t kCheatCredits = 999999999;
constexpr uint32_t kGiftCredits = 1000000;
std::atomic<int> credit_gifts{0};
}  // namespace

void SsxCheatsGiveCredits() { credit_gifts.fetch_add(1); }

REX_EXTERN(SSX_FN_CHANGE_CREDITS_IMP);
REX_HOOK_RAW(SSX_FN_CHANGE_CREDITS) {
  if (REXCVAR_GET(ssx_cheat_infinite_credits) && int32_t(ctx.r4.u32) < 0) ctx.r4.u64 = 0;
  SSX_FN_CHANGE_CREDITS_IMP(ctx, base);
}

REX_EXTERN(SSX_FN_STORE_CHECK_CREDITS_IMP);
REX_HOOK_RAW(SSX_FN_STORE_CHECK_CREDITS) {
  if (REXCVAR_GET(ssx_cheat_infinite_credits)) {
    ctx.r3.u64 = 0;  // enough
    return;
  }
  SSX_FN_STORE_CHECK_CREDITS_IMP(ctx, base);
}

REX_EXTERN(SSX_FN_GET_CREDITS_IMP);
REX_EXTERN(SSX_FN_ADD_CREDITS);
REX_EXTERN(SSX_FN_MENU_SET_CREDITS);
REX_HOOK_RAW(SSX_FN_GET_CREDITS) {
  const uint32_t caller = uint32_t(ctx.lr);
  const int gifts = credit_gifts.exchange(0);
  const PPCContext saved = ctx;
  ctx.r1.u32 = saved.r1.u32 - 256;  // a frame of our own below the caller's
  for (int i = 0; i < gifts; ++i) {
    ctx.r3.u64 = saved.r3.u32;  // the profile
    ctx.r4.u64 = kGiftCredits;
    ctx.r5.u64 = 0;  // not earned
    SSX_FN_ADD_CREDITS(ctx, base);
  }
  ctx = saved;
  SSX_FN_GET_CREDITS_IMP(ctx, base);
  const uint32_t credits = ctx.r3.u32;
  const bool shown =
      caller == SSX_CREDITS_SHOWN_REFRESH || caller == SSX_CREDITS_SHOWN_CHANGE ||
      caller == SSX_CREDITS_SHOWN_RESULTS || caller == SSX_CREDITS_SHOWN_TOP;
  if (REXCVAR_GET(ssx_cheat_infinite_credits) && !shown && int32_t(credits) < kCheatCredits) ctx.r3.u64 = kCheatCredits;
  if (const uint32_t menus = gifts ? REX_LOAD_U32(SSX_MENU_DATA) : 0) {
    const PPCContext got = ctx;
    ctx.r1.u32 = got.r1.u32 - 256;
    const uint32_t value = ctx.r1.u32 + 128;
    REX_STORE_U32(value, credits);
    ctx.r3.u64 = menus;
    ctx.r4.u64 = SSX_MENU_ID_CREDITS;
    ctx.r5.u64 = value;
    SSX_FN_MENU_SET_CREDITS(ctx, base);
    ctx = got;
  }
}

// Infinite rewinds: a rewind is never taken off the count (the drops that limit them, like Survive It,
// keep the count they start with).
REX_EXTERN(SSX_FN_USE_REWIND_IMP);
REX_HOOK_RAW(SSX_FN_USE_REWIND) {
  if (REXCVAR_GET(ssx_cheat_infinite_rewinds)) return;
  SSX_FN_USE_REWIND_IMP(ctx, base);
}

// No rewinds: the game's "can the rider rewind now?" check always answers no, as it does when a drop's
// rewinds are used up. LB still starts the slow-down that comes before a rewind (time dilation); only the
// rewind itself doesn't follow.
REX_EXTERN(SSX_FN_CAN_REWIND_IMP);
REX_HOOK_RAW(SSX_FN_CAN_REWIND) {
  SSX_FN_CAN_REWIND_IMP(ctx, base);
  if (REXCVAR_GET(ssx_cheat_no_rewinds) || REXCVAR_GET(ssx_cheat_slow_motion)) ctx.r3.u64 = 0;
}

// Slow motion: LB doesn't rewind (as with No rewinds), so it starts the game's slow-down without a rewind
// after it, the rewind update's state 6. While LB is held, the time in that state doesn't move on, so the
// slow-down lasts; when LB is let go, it ends at once, the way the game ends it when that time runs out.
namespace {
constexpr uint32_t kRewindSlowDown = 6, kRewindSlowDownOver = 8;

bool RewindButtonHeld(uint8_t* base, uint32_t rewind) {
  const uint32_t which = REX_LOAD_U32(rewind + 124);
  const uint32_t held = (which && REX_LOAD_U8(which)) ? REX_LOAD_U32(rewind + 128) : REX_LOAD_U32(rewind + 120);
  return held && REX_LOAD_U8(held);
}
}  // namespace

REX_EXTERN(SSX_FN_REWIND_UPDATE_IMP);
REX_HOOK_RAW(SSX_FN_REWIND_UPDATE) {
  const uint32_t self = ctx.r3.u32;
  const uint32_t state = REX_LOAD_U32(self + 228), time = REX_LOAD_U32(self + 232);
  SSX_FN_REWIND_UPDATE_IMP(ctx, base);
  if (!REXCVAR_GET(ssx_cheat_slow_motion) || state != kRewindSlowDown) return;
  if (RewindButtonHeld(base, self)) {
    REX_STORE_U32(self + 228, kRewindSlowDown);  // also when its time just ran out
    REX_STORE_U32(self + 232, time);
  } else if (REX_LOAD_U32(self + 228) == kRewindSlowDown) {
    REX_STORE_U32(self + 228, kRewindSlowDownOver);
    REX_STORE_U32(self + 232, 0);  // 0.0f
  }
}

// Infinite gear: the rider's armour, oxygen (and the tank's), the wingsuit's and ice axes' effectiveness and
// the headlamp and pulse goggles batteries are stats from 0 to 1 that the game takes off directly (a hit, a
// frame of breathing, flying, digging in or light); right before each frame's HUD update the ones with their
// cheat on are full again, so the meters never show the wear of the frame before. -1 means not in use
// (between rides): left alone.
// With infinite lift (below) the wingsuit meter (232, read only by the HUD and the rewind snapshot) stays at 0;
// it's also cleared here before the HUD shows it, so the bar stays full.
namespace {
void TopUpGear(uint8_t* base, uint32_t stats) {
  const struct {
    uint32_t id;
    bool on;
  } gear[] = {
      {148 /* FLT_Armour */, REXCVAR_GET(ssx_cheat_infinite_armour)},
      {166 /* FLT_HeadLampBatteryLevel */, REXCVAR_GET(ssx_cheat_infinite_headlamp)},
      {169 /* FLT_IceAxeEffectiveness */, REXCVAR_GET(ssx_cheat_infinite_ice_axes)},
      {190 /* FLT_OxygenLevel */, REXCVAR_GET(ssx_cheat_infinite_oxygen)},
      {191 /* FLT_OxygenTankLevel */, REXCVAR_GET(ssx_cheat_infinite_oxygen)},
      {196 /* FLT_PulseGogglesBatteryLevel */, REXCVAR_GET(ssx_cheat_infinite_goggles)},
      {231 /* FLT_WingsuitEffectiveness */, REXCVAR_GET(ssx_cheat_infinite_wingsuit)},
  };
  for (const auto& [id, on] : gear) {
    if (!on) continue;
    const uint32_t value = REX_LOAD_U32(stats + (id + 1) * 4);
    if (!value) continue;
    const float level = LoadFloat(base, value);
    if (level >= 0.0f && level < 1.0f) REX_STORE_U32(value, 0x3F800000u);  // 1.0f
  }
}

// No reverse camera. On the avalanche drops the camera looks back up the mountain: the camera node's
// CameraType value is set to the reverse type (its CameraTypeReverse value, 2) when the drop starts.
// We note where the node's two values are when the game first looks them up, and each frame of a ride
// put the camera type back to the normal one (0) while it is the reverse one.
constexpr uint32_t kReverseCameraType = 2;  // the camera's CameraTypeReverse value
std::atomic<uint32_t> camera_node{0}, camera_type_at{0}, camera_reverse_at{0};

void NormalCamera(uint8_t* base) {
  if (!REXCVAR_GET(ssx_cheat_no_reverse_camera)) return;
  const uint32_t type = camera_type_at, reverse = camera_reverse_at;
  if (!type || !reverse) return;
  const uint32_t reverse_type = REX_LOAD_U32(reverse);
  if (reverse_type == kReverseCameraType && REX_LOAD_U32(type) == reverse_type) REX_STORE_U32(type, 0);
}
}  // namespace

REX_EXTERN(SSX_FN_CAMERA_SETUP_IMP);
REX_HOOK_RAW(SSX_FN_CAMERA_SETUP) {
  const uint32_t node = ctx.r4.u32;
  camera_type_at = 0;
  camera_reverse_at = 0;
  SSX_FN_CAMERA_SETUP_IMP(ctx, base);
  camera_node = node;
}

REX_EXTERN(SSX_FN_ATTR_WRITABLE_IMP);
REX_HOOK_RAW(SSX_FN_ATTR_WRITABLE) {
  const uint32_t port = ctx.r4.u32;
  SSX_FN_ATTR_WRITABLE_IMP(ctx, base);
  const uint32_t node = camera_node;
  if (!node || !port || !ctx.r3.u32) return;
  if (port == REX_LOAD_U32(node + SSX_CAMERA_TYPE_PORT)) camera_type_at = ctx.r3.u32;
  else if (port == REX_LOAD_U32(node + SSX_CAMERA_REVERSE_PORT)) camera_reverse_at = ctx.r3.u32;
}

REX_EXTERN(SSX_FN_HUD_UPDATE_IMP);
REX_HOOK_RAW(SSX_FN_HUD_UPDATE) {
  uint32_t rewinds = 0;
  if (const uint32_t stats = REX_LOAD_U32(ctx.r3.u32 + 144)) {
    TopUpGear(base, stats);
    if (const uint32_t meter = REX_LOAD_U32(stats + (232 + 1) * 4);  // FLT_WingsuitUsePercentage
        meter && REXCVAR_GET(ssx_cheat_infinite_lift)) {
      const float used = LoadFloat(base, meter);
      if (used > 0.0f && used <= 1.0f) REX_STORE_U32(meter, 0);  // 0.0f
    }
    if (REXCVAR_GET(ssx_cheat_no_rewinds) || REXCVAR_GET(ssx_cheat_slow_motion)) {
      rewinds = REX_LOAD_U32(stats + (246 + 1) * 4);  // INT_RewindCountCurrent
    }
  }
  // No rewinds and slow motion: the HUD's rewind counter shows none left. Only while the HUD updates: the
  // count is put back right after, so the rest of the game (behaviour graphs, the rewind snapshot) reads it
  // unchanged.
  const uint32_t left = rewinds ? REX_LOAD_U32(rewinds) : 0;
  if (rewinds) REX_STORE_U32(rewinds, 0);
  NormalCamera(base);
  SSX_FN_HUD_UPDATE_IMP(ctx, base);
  if (rewinds) REX_STORE_U32(rewinds, left);
}

// ...and the cold: the rider's core temperature can't go above a maximum that drops with the cold taken
// so far, so right after each frame's cold update that cold is back to none and the temperature full.
REX_EXTERN(SSX_FN_COLD_UPDATE_IMP);
REX_HOOK_RAW(SSX_FN_COLD_UPDATE) {
  const uint32_t self = ctx.r3.u32;
  SSX_FN_COLD_UPDATE_IMP(ctx, base);
  if (!REXCVAR_GET(ssx_cheat_infinite_warmth)) return;
  auto level = [&](uint32_t value) {
    const uint32_t bits = REX_LOAD_U32(value);
    float f;
    std::memcpy(&f, &bits, 4);
    return f;
  };
  // Like the stats above, only values in use (0 to 1) are changed.
  const uint32_t cold = REX_LOAD_U32(self + 0x2019C), max = REX_LOAD_U32(self + 0x20194),
                 temperature = REX_LOAD_U32(self + 0x20190);
  if (cold && level(cold) > 0.0f) REX_STORE_U32(cold, 0);  // 0.0f: no cold taken
  for (uint32_t value : {max, temperature}) {
    if (value && level(value) >= 0.0f && level(value) < 1.0f) REX_STORE_U32(value, 0x3F800000u);  // 1.0f
  }
}

// Never lose a combo: when a wipeout would lose the combo (the game's own test, with tricks in it), the
// combo is banked first through the game's own end of combo (the bonus, the HUD's "banked"); the wipeout
// then has nothing left to lose, and its report of that empty combo is left out. The rest of the wipeout
// (Tricky ends, boost) is as normal.
namespace {
thread_local bool combo_banked = false;
}

REX_EXTERN(SSX_FN_SCORE_ADD);
REX_EXTERN(SSX_FN_SCORE_WIPEOUT_IMP);
REX_HOOK_RAW(SSX_FN_SCORE_WIPEOUT) {
  const uint32_t self = ctx.r3.u32;
  auto flag = [&](uint32_t field) {
    const uint32_t p = REX_LOAD_U32(self + field);
    return p && REX_LOAD_U8(p);
  };
  const uint32_t count = REX_LOAD_U32(self + 264);
  if (REXCVAR_GET(ssx_cheat_keep_combo) && flag(300) && flag(308) && count && int32_t(REX_LOAD_U32(count)) > 0) {
    const PPCContext saved = ctx;
    ctx.f1.f64 = 0.0;  // no points of its own
    ctx.r5.u64 = 1;    // the combo's time is up
    SSX_FN_SCORE_ADD(ctx, base);
    ctx = saved;
    combo_banked = true;
  }
  SSX_FN_SCORE_WIPEOUT_IMP(ctx, base);
  combo_banked = false;
}

REX_EXTERN(SSX_FN_COMBO_ENDED_IMP);
REX_HOOK_RAW(SSX_FN_COMBO_ENDED) {
  if (combo_banked && ctx.r5.u32 == 0) return;  // the wipeout's report of the combo just banked
  SSX_FN_COMBO_ENDED_IMP(ctx, base);
}

// Never lose the multiplier: after the game's flow update a level above 0 can only go up (a new ride
// starts from 0 elsewhere, as normal).
REX_EXTERN(SSX_FN_FLOW_UPDATE_IMP);
REX_HOOK_RAW(SSX_FN_FLOW_UPDATE) {
  const uint32_t level = REX_LOAD_U32(ctx.r3.u32 + 596);
  const int32_t before = level ? int32_t(REX_LOAD_U32(level)) : 0;
  SSX_FN_FLOW_UPDATE_IMP(ctx, base);
  if (REXCVAR_GET(ssx_cheat_keep_multiplier) && before > 0 && int32_t(REX_LOAD_U32(level)) < before) {
    REX_STORE_U32(level, uint32_t(before));
  }
}

// Max gear stats, big head and hands, glowing: the outfit's points for a gear stat are read through one
// function; with a cheat on it answers the full points (a stat's maximum) for those stats. Nothing of the
// outfit or the save is changed.
namespace {
constexpr uint32_t kFullPoints = 100;
enum GearStat : uint32_t { kLastGearStat = 25, kGlowing = 30, kBigHead = 34, kBigHands = 35, kBigHeadAndHands = 36 };
// The board's speed, boost and tricks (stats 0-2) as the outfit had them when the last ride started with Max
// gear stats on, for F1 to show what the cheat raised. -1: no such ride yet.
std::atomic<int> gear_before[3] = {-1, -1, -1};
}  // namespace

int SsxCheatsGearBefore(int stat) { return gear_before[stat].load(); }

REX_EXTERN(SSX_FN_GEAR_STAT_IMP);
REX_HOOK_RAW(SSX_FN_GEAR_STAT) {
  const uint32_t stat = ctx.r4.u32;
  SSX_FN_GEAR_STAT_IMP(ctx, base);
  if (stat < std::size(gear_before) && REXCVAR_GET(ssx_cheat_max_gear)) gear_before[stat] = int(ctx.r3.u32 & 0xFF);
  const bool head = REXCVAR_GET(ssx_cheat_big_head), hands = REXCVAR_GET(ssx_cheat_big_hands);
  const bool full = (stat <= kLastGearStat && REXCVAR_GET(ssx_cheat_max_gear)) ||
                    (stat == kGlowing && REXCVAR_GET(ssx_cheat_glowing)) || (stat == kBigHead && head) ||
                    (stat == kBigHands && hands) || (stat == kBigHeadAndHands && head && hands);
  if (full && (ctx.r3.u32 & 0xFF) < kFullPoints) ctx.r3.u64 = kFullPoints;
}

// Infinite lift: the flight node reads its three time curves at the share of the flight flown so far (0 at the
// start, the wingsuit meter shows it), and the lift fades with it until the flight is a fall. With the cheat on
// the curves are read at the start of a flight every frame, so the lift stays and the meter stays at 0 (see the
// HUD update above for the bar). The time flown itself runs as normal: holding it at 0, as 1.8.0 did, also
// stopped the steering.
namespace {
thread_local const uint32_t* flight_curves = nullptr;  // the flight node's curves, while it runs with the cheat on
}

REX_EXTERN(SSX_FN_WING_FLIGHT_IMP);
REX_HOOK_RAW(SSX_FN_WING_FLIGHT) {
  const uint32_t ports = REX_LOAD_U32(ctx.r4.u32 + 48);
  if (!ports || !REXCVAR_GET(ssx_cheat_infinite_lift)) {
    SSX_FN_WING_FLIGHT_IMP(ctx, base);
    return;
  }
  const uint32_t curves[3] = {REX_LOAD_U32(ports + 192), REX_LOAD_U32(ports + 196), REX_LOAD_U32(ports + 200)};
  flight_curves = curves;
  SSX_FN_WING_FLIGHT_IMP(ctx, base);
  flight_curves = nullptr;
}

REX_EXTERN(SSX_FN_CURVE_EVAL_IMP);
REX_HOOK_RAW(SSX_FN_CURVE_EVAL) {
  if (flight_curves && ctx.r5.u32) {
    const uint32_t curve = ctx.r4.u32;
    if (curve && (curve == flight_curves[0] || curve == flight_curves[1] || curve == flight_curves[2])) {
      for (uint32_t i = 0; i < 4; ++i) REX_STORE_U32(ctx.r5.u32 + i * 4, 0);  // the point: the flight's start
    }
  }
  SSX_FN_CURVE_EVAL_IMP(ctx, base);
}

// Ride uphill: a rider who leaves the drop's course (riding back up past where it starts, or off its sides) is
// pushed back by the game's out-of-bounds correction, which looks the rider's place up in a map of the drop.
// With the cheat on, that map is skipped, as when the game's own switch for it is on (stat 23,
// BLN_ForceSpatialDataOutOfBoundsCorrectionOff; [rider+0x20380] points at it), turned on only for the
// correction's own call. Corrections the game forces for its own reasons still happen.
// No out-of-bounds (issue #50) skips the map too.
REX_EXTERN(SSX_FN_OOB_CORRECTION_IMP);
REX_HOOK_RAW(SSX_FN_OOB_CORRECTION) {
  ScopedSwitch off;
  if (REXCVAR_GET(ssx_cheat_ride_uphill) || REXCVAR_GET(ssx_cheat_no_out_of_bounds))
    off.On(base, REX_LOAD_U32(ctx.r3.u32 + 0x20380));
  SSX_FN_OOB_CORRECTION_IMP(ctx, base);
}

// No out-of-bounds (issue #50): a rider past one of the drop's death planes isn't killed (and so not rewound or sent
// to "Try again"): the death plane's trigger, which the rider takes over from the scene once a frame, is cleared
// right after, before anything reads it. A rider who falls into a pit keeps falling until they rewind or restart.
REX_EXTERN(SSX_FN_RIDER_SCENE_VALUES_IMP);
REX_HOOK_RAW(SSX_FN_RIDER_SCENE_VALUES) {
  const uint32_t rider = ctx.r3.u32;
  SSX_FN_RIDER_SCENE_VALUES_IMP(ctx, base);
  if (!REXCVAR_GET(ssx_cheat_no_out_of_bounds)) return;
  if (const uint32_t trigger = REX_LOAD_U32(rider + 0x201F4)) REX_STORE_U8(trigger, 0);
}

// Ride uphill, the slope: the game keeps the lowest height the rider has ridden at, and once the rider is a few
// dozen metres above it they count as riding uphill: slowed down hard and with boost fading out (even with Infinite
// boost), so a rider can only ever climb so far behind where they've been. With the cheat on, that height follows
// the rider up as well as down while they ride on the ground (the game's own conditions, checked after its update),
// so they're never above it. In the air nothing changes.
REX_EXTERN(SSX_FN_LOWEST_GROUND_IMP);
REX_HOOK_RAW(SSX_FN_LOWEST_GROUND) {
  const uint32_t rider = ctx.r3.u32;
  SSX_FN_LOWEST_GROUND_IMP(ctx, base);
  if (!REXCVAR_GET(ssx_cheat_ride_uphill)) return;
  auto set = [&](uint32_t off) {
    const uint32_t p = REX_LOAD_U32(rider + off);
    return p && REX_LOAD_U8(p);
  };
  if (set(0x200B4) || !set(0x20128) || !set(0x20308) || !set(0x200B8) || !set(0x202D8)) return;
  const uint32_t height = REX_LOAD_U32(rider + 0x20094), lowest = REX_LOAD_U32(rider + 0x201EC);
  if (height && lowest) REX_STORE_U32(lowest, REX_LOAD_U32(height + 36));
}

// Riders (issue #43, F1 > Riders): every rider of the loaded save with their XP and level, and a rider raised to an
// amount of XP. The riders are the game's own list of what the profile owns (the DLC's riders too), with the names
// the game shows. A rider's level comes from the game's tables, worked out as the game does it (sub_82459380 in the
// title update): level n is done when the XP is above the XP table's n-th entry; the title update's levels 11 to
// 15 have to be bought first (the highest level bought), and from the highest one bought on the XP counts from
// where the purchase put it.
// A raise adds the XP through the game's add of a drop's XP. Levels that have to be bought are opened as the
// purchase opens them, without the price, and the XP counts from the start again, so the XP table alone gives the
// level. The highest level reached is noted as the game's level function notes it. Only up: the game never takes
// XP or a level away, and what goes with a level (its gear slots, the levels bought, the highest level reached)
// is never taken back either, so lowering would leave a save the game never makes.
// The game's logic thread does all this (SsxCheatsTick); the menu shows what it last found.
namespace {
std::mutex riders_mutex;
SsxRiders riders_found;                                   // guarded by riders_mutex
std::vector<std::pair<uint32_t, int64_t>> riders_wanted;  // guarded by riders_mutex: the raises to make
std::atomic<bool> riders_asked{false};
}  // namespace

SsxRiders SsxCheatsRiders() {
  riders_asked = true;
  std::lock_guard lock(riders_mutex);
  return riders_found;
}

void SsxCheatsSetRiderXp(uint32_t id, int64_t xp) {
  std::lock_guard lock(riders_mutex);
  riders_wanted.emplace_back(id, xp);
}

int SsxLevelForXp(const std::vector<int64_t>& level_xp, int64_t xp) {
  int level = 1;
  while (level < int(level_xp.size()) && xp > level_xp[level - 1]) ++level;
  return level;
}

int64_t SsxXpForLevel(const std::vector<int64_t>& level_xp, int level) {
  level = std::min(level, int(level_xp.size()));
  return level <= 1 ? 0 : level_xp[level - 2] + 1;
}

REX_EXTERN(SSX_FN_RIDER_STAT_GET);
REX_EXTERN(SSX_FN_RIDER_STAT_SET);
REX_EXTERN(SSX_FN_RIDER_STAT_ADD);
REX_EXTERN(SSX_FN_RIDER_LEVEL);
REX_EXTERN(SSX_FN_ITEM_INIT);
REX_EXTERN(SSX_FN_ITEM_FREE);
REX_EXTERN(SSX_FN_DB_FIND);
REX_EXTERN(SSX_FN_DB_INIT);
REX_EXTERN(SSX_FN_DB_AT);
REX_EXTERN(SSX_FN_DB_FREE);
REX_EXTERN(SSX_FN_LEVEL_COUNT);

void SsxCheatsTick(PPCContext& ctx, uint8_t* base) {
  static std::chrono::steady_clock::time_point last;
  std::vector<std::pair<uint32_t, int64_t>> wanted;
  {
    std::lock_guard lock(riders_mutex);
    wanted.swap(riders_wanted);
  }
  // A fresh look twice a second while the menu shows the riders, and at once after a raise.
  const auto now = std::chrono::steady_clock::now();
  if (wanted.empty() && (!riders_asked || now - last < std::chrono::milliseconds(500))) return;
  riders_asked = false;
  last = now;

  SsxRiders found;
  const uint32_t services = REX_LOAD_U32(SSX_SERVICES_PTR);
  const uint32_t profile = services ? REX_LOAD_U32(services + 3944) : 0, levels = services ? REX_LOAD_U32(services + 3980) : 0;
  const PPCContext saved = ctx;
  const uint32_t sp = saved.r1.u32 - 1024;  // a frame of our own below the caller's
  const uint32_t keys = sp + 80, out = sp + 96, db = sp + 112, item = sp + 256;
  auto call = [&](auto fn, uint32_t r3, uint32_t r4 = 0, uint32_t r5 = 0, uint32_t r6 = 0) {
    ctx.r1.u64 = sp;
    ctx.r3.u64 = r3;
    ctx.r4.u64 = r4;
    ctx.r5.u64 = r5;
    ctx.r6.u64 = r6;
    fn(ctx, base);
    return ctx.r3.u32;
  };

  // The riders the profile owns: the loadout's list of owned items of kind 5. It is empty until a save is loaded.
  uint32_t owned = 0, first = 0, end = 0;
  if (profile && levels) {
    const uint32_t components = services + 72;
    ctx.r1.u64 = sp;
    ctx.r3.u64 = components;
    ctx.r4.u64 = 0x6CB2D833;  // the loadout
    REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(components) + 4));
    if (const uint32_t loadout = ctx.r3.u32) owned = REX_LOAD_U32(loadout + 156);
    if (owned) {
      first = REX_LOAD_U32(owned + 12 + 5 * 16);
      end = REX_LOAD_U32(owned + 16 + 5 * 16);
    }
  }
  if (first && end > first && end - first <= 64 * 8) {
    // The level tables.
    REX_STORE_U32(keys, REX_LOAD_U32(SSX_KEY_LEVELS_A));
    REX_STORE_U32(keys + 4, REX_LOAD_U32(SSX_KEY_LEVELS_B));
    call(SSX_FN_DB_INIT, db, call(SSX_FN_DB_FIND, keys + 4, keys), 0);
    auto entry = [&](uint32_t key, int index) {  // 0 past the table's end, as the game reads it
      REX_STORE_U32(keys + 8, REX_LOAD_U32(key));
      const uint32_t at = call(SSX_FN_DB_AT, db, keys + 8, uint32_t(index));
      return at ? int32_t(REX_LOAD_U32(at)) : 0;
    };
    const int count = std::clamp(int(call(SSX_FN_LEVEL_COUNT, db)), 0, 100);
    std::vector<int32_t> price(count);
    for (int i = 0; i < count; ++i) {
      found.level_xp.push_back(entry(SSX_KEY_LEVEL_XP, i));
      price[i] = entry(SSX_KEY_LEVEL_PRICE, i);
    }
    call(SSX_FN_DB_FREE, db);

    auto stat = [&](uint32_t rider, uint32_t column, int32_t* value) {
      REX_STORE_U32(out, 0);
      const bool read = call(SSX_FN_RIDER_STAT_GET, profile, rider, column, out) & 0xFF;
      *value = int32_t(REX_LOAD_U32(out));
      return read;
    };
    auto set = [&](uint32_t rider, uint32_t column, int32_t value) {
      call(SSX_FN_RIDER_STAT_SET, profile, rider, column, uint32_t(value));
    };
    // A rider's level from 0, as the game works it out; -1 when the save has no stats for the rider.
    auto level_of = [&](uint32_t rider) {
      int32_t xp = 0, bought = 0, offset = 0;
      if (!stat(rider, 0, &xp)) return -1;
      const bool bought_read = stat(rider, 3, &bought);
      for (int i = 0; i < count; ++i) {
        int64_t done = found.level_xp[i];
        const bool to_buy = i + 1 < count && price[i + 1] != 0;
        const bool open = i + 1 < count && (!to_buy || (bought_read && i + 1 <= bought));
        if (bought > 0 && i >= bought - 1 && (price[i] != 0 || to_buy) && stat(rider, 1, &offset)) done += offset;
        if (xp > done && open) continue;
        return i;
      }
      return 0;
    };
    auto raise = [&](uint32_t rider, int64_t target) {
      int32_t xp = 0, offset = 0, reached = 0, bought = 0;
      const int now = level_of(rider);
      if (now < 0 || count == 0 || !stat(rider, 0, &xp) || xp < 0) {
        REXLOG_WARN("Riders: {:08X} has no stats in this save; not changed", rider);
        return;
      }
      stat(rider, 1, &offset);
      stat(rider, 2, &reached);
      stat(rider, 3, &bought);
      // Never down, never past the last level; at least the level the rider has now.
      target = std::clamp<int64_t>(target, xp, std::max<int64_t>(xp, found.level_xp[count - 1]));
      if (SsxLevelForXp(found.level_xp, target) - 1 < now) {
        target = std::max(target, SsxXpForLevel(found.level_xp, now + 1));
      }
      const int level = SsxLevelForXp(found.level_xp, target) - 1;
      if (target > xp) call(SSX_FN_RIDER_STAT_ADD, profile, rider, 0, uint32_t(target - xp));
      bool paid = false;
      for (int i = 1; i <= level; ++i) paid |= price[i] != 0;
      if (paid && bought < level) {
        set(rider, 3, level);
        bought = level;
      }
      if (bought > 0 && offset != 0) set(rider, 1, 0);
      if (level > reached) set(rider, 2, level);
      call(SSX_FN_RIDER_LEVEL, levels, rider, out);
      const int shown = int32_t(REX_LOAD_U32(out)) + 1;
      stat(rider, 1, &offset);
      stat(rider, 2, &reached);
      stat(rider, 3, &bought);
      REXLOG_INFO("Riders: {:08X} raised from level {} ({} XP) to level {} ({} XP; offset {}, reached {}, bought {})",
                  rider, now + 1, xp, shown, target, offset, reached, bought);
    };
    for (const auto& [rider, xp] : wanted) raise(rider, xp);

    // The name the game shows: the owned list (vtable +12) gets the rider's item.
    auto name_of = [&](uint32_t rider) {
      std::string name;
      call(SSX_FN_ITEM_INIT, item);
      ctx.r1.u64 = sp;
      ctx.r3.u64 = owned;
      ctx.r4.u64 = 5;
      ctx.r5.u64 = rider;
      ctx.r6.u64 = item;
      REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(owned) + 12));
      if ((ctx.r3.u32 & 0xFF) && REX_LOAD_U32(item + 36) == rider) {
        const uint32_t from = REX_LOAD_U32(item + 48), to = REX_LOAD_U32(item + 52);
        if (from && to > from && to - from < 64) name.assign(reinterpret_cast<const char*>(base + from), to - from);
      }
      call(SSX_FN_ITEM_FREE, item);
      return name.empty() ? fmt::format("Rider {:08X}", rider) : name;
    };
    for (uint32_t at = first; at < end; at += 8) {
      SsxRider rider;
      rider.id = REX_LOAD_U32(at);
      rider.name = name_of(rider.id);
      int32_t xp = 0;
      const int level = level_of(rider.id);
      rider.readable = level >= 0 && stat(rider.id, 0, &xp) && xp >= 0;
      rider.xp = xp;
      rider.level = std::max(level, 0) + 1;
      found.riders.push_back(std::move(rider));
    }
    std::sort(found.riders.begin(), found.riders.end(),
              [](const SsxRider& a, const SsxRider& b) { return a.name < b.name; });
    found.loaded = count > 0;
  }
  ctx = saved;
  std::lock_guard lock(riders_mutex);
  riders_found = std::move(found);
}

// No whiteout (issue #50): the whiteout is the drop's sky scattering and fog, not a script effect. The function blends
// the weather from the old values to the new ones and hands the result to the renderer; r3 holds start, now and end
// of each value (the time so far at +428, of +432). A whiteout thickens the Mie (haze) strength (+236..244, 0.08
// against 0.008 or less), the Rayleigh strength, the scattering multipliers, both terrain fog sets (+320, +368) and
// the fog distance (+416..424, 450 against 1558). The cheat keeps the weather the drop had before the whiteout: it
// remembers the last blend target without one and puts that in its place. Only whiteout-thick haze counts: hazy
// drops that aren't whiteouts (0.02 at most) stay as they are.
namespace {
struct WeatherValue {
  uint32_t start, stride;  // start, now and end follow each other, stride bytes wide (4: a float, 16: a vector)
};
constexpr WeatherValue kWeatherValues[] = {{128, 16}, {176, 16}, {224, 4}, {236, 4}, {248, 4},
                                           {260, 4},  {272, 16}, {320, 16}, {368, 16}, {416, 4}};
constexpr size_t kWeatherWords = 5 * 4 + 5;  // the end words of all values
uint32_t clear_weather_of = 0;               // the blend clear_weather came from
uint32_t clear_weather[kWeatherWords];
}  // namespace

REX_EXTERN(SSX_FN_SCATTER_BLEND_IMP);
REX_HOOK_RAW(SSX_FN_SCATTER_BLEND) {
  const uint32_t self = ctx.r3.u32;
  if (REXCVAR_GET(ssx_cheat_no_whiteout)) {
    constexpr float kWhiteoutHaze = 0.02f;
    bool whiteout = false;
    for (uint32_t off = 236; off <= 244; off += 4) whiteout |= LoadFloat(base, self + off) > kWhiteoutHaze;
    bool changed = false;
    if (!whiteout) {
      size_t w = 0;
      for (const WeatherValue& v : kWeatherValues)
        for (uint32_t i = 0; i < v.stride; i += 4) clear_weather[w++] = REX_LOAD_U32(self + v.start + 2 * v.stride + i);
      clear_weather_of = self;
    } else if (clear_weather_of == self) {
      size_t w = 0;
      for (const WeatherValue& v : kWeatherValues) {
        for (uint32_t i = 0; i < v.stride; i += 4, ++w)
          for (uint32_t slot = 0; slot < 3; ++slot) REX_STORE_U32(self + v.start + slot * v.stride + i, clear_weather[w]);
      }
      changed = true;
    } else {
      // No clear weather seen on this blend yet: cap the sky values at a clear drop's.
      struct Cap {
        uint32_t start, stride;
        float clear;
      };
      static constexpr Cap kCaps[] = {{236, 4, 0.003f}, {248, 4, 100.0f}, {276, 16, 40.0f}};
      for (const Cap& cap : kCaps) {
        for (uint32_t i = 0, off = cap.start; i < 3; ++i, off += cap.stride) {
          if (LoadFloat(base, self + off) > cap.clear) {
            StoreFloat(base, self + off, FloatBits(cap.clear));
            changed = true;
          }
        }
      }
    }
    // A finished blend hands nothing on; rewind it to just before its end so the new values reach the renderer.
    const float length = LoadFloat(base, self + 432);
    if (changed && LoadFloat(base, self + 428) >= length)
      StoreFloat(base, self + 428, FloatBits(std::nextafter(length, -1.0f)));
  }
  SSX_FN_SCATTER_BLEND_IMP(ctx, base);
}

// No whiteout, part two: the whiteout also switches the drop to its whiteout lighting presets (whiteout_lighting,
// whiteout_pre_lighting), whose own fog ("fog_data": start, end, strength, most) covers everything from 60 m on in
// full, so the near snow goes flat white. The presets are read when a drop loads; while the cheat is on, that fog
// reads as the Aoraki drops' normal lighting fog instead (240..300 m, at most 0.2). A value changed this way goes
// back the next time it is read with the cheat off (only if it still holds the cheat's numbers). Both take effect
// on the next drop that loads.
namespace {
constexpr uint32_t kFogDataKey = 0x15675A0E;  // FNV-1 of "fog_data"
constexpr float kWhiteoutFog[4] = {-10.0f, 60.0f, 1.0f, 1.0f};
constexpr float kNormalFog[4] = {240.0f, 300.0f, 1.0f, 0.2f};
std::mutex fog_mutex;
std::vector<uint32_t> fog_changed;  // values the cheat changed

bool FogIs(uint8_t* base, uint32_t value, const float (&fog)[4]) {
  for (uint32_t i = 0; i < 4; ++i)
    if (LoadFloat(base, value + i * 4) != fog[i]) return false;
  return true;
}
void FogSet(uint8_t* base, uint32_t value, const float (&fog)[4]) {
  for (uint32_t i = 0; i < 4; ++i) StoreFloat(base, value + i * 4, FloatBits(fog[i]));
}
}  // namespace

REX_EXTERN(SSX_FN_ATTR_LOOKUP_IMP);
REX_HOOK_RAW(SSX_FN_ATTR_LOOKUP) {
  const uint32_t result = ctx.r3.u32;
  const uint32_t key = REX_LOAD_U32(ctx.r5.u32);
  SSX_FN_ATTR_LOOKUP_IMP(ctx, base);
  if (key != kFogDataKey) return;
  const uint32_t value = REX_LOAD_U32(result + 12);
  if (!value) return;
  std::lock_guard lock(fog_mutex);
  const auto changed = std::find(fog_changed.begin(), fog_changed.end(), value);
  if (REXCVAR_GET(ssx_cheat_no_whiteout)) {
    if (FogIs(base, value, kWhiteoutFog)) {
      FogSet(base, value, kNormalFog);
      if (changed == fog_changed.end()) fog_changed.push_back(value);
    }
  } else if (changed != fog_changed.end()) {
    if (FogIs(base, value, kNormalFog)) FogSet(base, value, kWhiteoutFog);
    fog_changed.erase(changed);
  }
}
