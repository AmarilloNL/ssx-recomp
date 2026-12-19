// ssx - native replacements for guest functions the recompiler can't handle, and small gameplay options.

#include <algorithm>
#include <cstring>
#include <numeric>
#include <set>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "generated/default/ssx_pch.h"
#include "ssx_guest.h"
#include "ssx_runtime_export.h"

REXCVAR_DEFINE_BOOL(ssx_freeride_hud, false, "SSX", "Show the boost and tricky meters in freeride");
REXCVAR_DEFINE_BOOL(ssx_sort_gear, true, "SSX", "View More lists gear by type, then highest level first");
REXCVAR_DEFINE_BOOL(ssx_motion_blur, true, "SSX", "The blur at the screen edges while boosting");

// Reads VSCR via mfvscr (unimplemented in codegen) and returns its NJ bit.
// Xenon boots with NJ set and the title never clears it.
static uint32_t VscrNonJavaMode() { return 1; }
REX_HOOK(SSX_FN_VSCR_NJ, VscrNonJavaMode)

// Freeride shows no scoring panel, so no boost or tricky meter (issue #10). The game's setter is
// watched for the main panels. A ride whose HUD setup leaves them all off is a ride without a goal,
// freeride (the game also sets its "HUD off" flag then, and keeps setting the panels off during the
// ride); with the option on, the scoring panel stays on for that ride, through the same setter so the
// HUD screens hear about it. The next ride's setup decides again.
namespace {
const uint32_t kMainPanels[] = {SSX_HUD_SCORE_ACTIVE, SSX_HUD_TIME_ACTIVE, SSX_HUD_SPEED_ACTIVE,
                                SSX_HUD_DESCENT_ACTIVE};
bool main_panel_on[4];  // as the game last set them
bool freeride = false;  // the current ride gets the scoring panel
}  // namespace

// A script reading a global that was never defined: the game's check raises an error, which outside
// a protected call ends the game. With Classic controls, the Deadly Descent intro's input query reads
// three button names that lack their table prefix (issue #41), so the event crashed to the desktop.
// Those three read as nil, as in standard Lua (the query then checks the next button); any other
// name keeps the game's error.
REX_EXTERN(SSX_FN_LUA_UNDEFINED_GLOBAL_IMP);
REX_EXTERN(SSX_FN_LUA_TOLSTRING);
REX_HOOK_RAW(SSX_FN_LUA_UNDEFINED_GLOBAL) {
  static const std::set<std::string> kTypos = {"BLN_Pad_GetGoingClassicDown", "BLN_Pad_GetGoingClassicLeft",
                                                "BLN_Pad_GetGoingClassicRight"};
  static bool logged = false;
  const PPCContext saved = ctx;
  ctx.r4.u64 = 2;  // r3 stays the state; the name is the __index call's second argument
  ctx.r5.u64 = 0;
  SSX_FN_LUA_TOLSTRING(ctx, base);
  std::string name;
  for (uint32_t p = ctx.r3.u32; p && name.size() < 64; ++p) {
    const char c = static_cast<char>(REX_LOAD_U8(p));
    if (!c) break;
    name += c;
  }
  ctx = saved;
  if (!kTypos.count(name)) return SSX_FN_LUA_UNDEFINED_GLOBAL_IMP(ctx, base);
  if (!logged) REXLOG_INFO("Classic controls: undefined button name '{}' read as nil", name);
  logged = true;
  ctx.r3.u64 = 0;  // no results: the read gives nil
}

REX_EXTERN(SSX_FN_HUD_SET_BOOL_IMP);
REX_HOOK_RAW(SSX_FN_HUD_SET_BOOL) {
  for (int i = 0; i < 4; ++i) {
    if (ctx.r4.u32 == kMainPanels[i]) main_panel_on[i] = REX_LOAD_U8(ctx.r5.u32) != 0;
  }
  // (r5 points at the caller's own bool, a value it just set up for this call.)
  if (freeride && ctx.r4.u32 == SSX_HUD_SCORE_ACTIVE) REX_STORE_U8(ctx.r5.u32, 1);
  SSX_FN_HUD_SET_BOOL_IMP(ctx, base);
}

REX_EXTERN(SSX_FN_HUD_MODE_SETUP_IMP);
REX_HOOK_RAW(SSX_FN_HUD_MODE_SETUP) {
  freeride = false;
  SSX_FN_HUD_MODE_SETUP_IMP(ctx, base);
  uint32_t provider = REX_LOAD_U32(SSX_HUD_PROVIDER_PTR);
  if (!REXCVAR_GET(ssx_freeride_hud) || !provider) return;
  for (bool on : main_panel_on) {
    if (on) return;
  }
  freeride = true;
  // The value goes in a small frame of our own below the caller's stack pointer.
  const uint32_t sp = ctx.r1.u32;
  ctx.r1.u32 = sp - 32;
  REX_STORE_U8(ctx.r1.u32 + 16, 1);
  ctx.r3.u64 = provider;
  ctx.r4.u64 = SSX_HUD_SCORE_ACTIVE;
  ctx.r5.u64 = ctx.r1.u32 + 16;
  SSX_FN_HUD_SET_BOOL(ctx, base);
  ctx.r1.u32 = sp;
  REXLOG_INFO("Freeride: boost and tricky meters on");
}

// Motion blur (issue #38): the radial blur at the screen edges while boosting. On the settings message
// ('SETE') the post effects manager turns each effect on or off from the blended settings (this+360,
// +8), sets their values and uses them in the same call. The radial blur (this+460) is on while its
// weight (settings+28) is above 0. Off: the weight reads 0 during the call, as when not boosting, and
// gets its value back after it. (Turning the blur off after the call is too late: it was already used.)
REX_EXTERN(SSX_FN_POST_EFFECTS_APPLY_IMP);
REX_HOOK_RAW(SSX_FN_POST_EFFECTS_APPLY) {
  uint32_t weight = 0;
  if (ctx.r5.u32 == 0x53455445 && !REXCVAR_GET(ssx_motion_blur)) {
    if (uint32_t settings = REX_LOAD_U32(ctx.r3.u32 + 360)) weight = settings + 8 + 28;
  }
  if (!weight) return SSX_FN_POST_EFFECTS_APPLY_IMP(ctx, base);
  const uint32_t value = REX_LOAD_U32(weight);
  REX_STORE_U32(weight, 0);  // 0.0f
  SSX_FN_POST_EFFECTS_APPLY_IMP(ctx, base);
  REX_STORE_U32(weight, value);
}

// No network (issue #19). The game's online code polls the console's network address every frame;
// with an address but no Xbox Live it waits about 10 s for Live (the "Loading" screen after the
// save loads) before it says "You must be signed in to Xbox LIVE and the EA Servers". The port has
// neither, so it reports no network, like a console without a cable: the game gives up at once.
// The address itself is filled in as before.
extern "C" REX_FUNC(__imp__NetDll_XNetGetTitleXnAddr) {
  static const GuestFunc original = ResolveRuntimeExport("__imp__NetDll_XNetGetTitleXnAddr");
  original(ctx, base);
  ctx.r3.u64 = 0x00000001;  // XNET_GET_XNADDR_NONE
}

// Gear by type (issue #25). "View More" lists all of a category's owned items in the game's order: highest
// rank, then rarity. For gear that mixes the types (wingsuits, oxygen tanks, armour, ...). With the option
// on, that list is sorted again after the game's sort: by type, in the game's own order of the types, then
// the highest level first; items alike keep the game's order. The items move whole, as the game's sort
// moves them. The owned row stays as the game makes it (the best of each type, for the drop).
namespace {
constexpr uint32_t kEquipItemSize = 172;
constexpr int32_t kGearCategory = 2;
constexpr uint32_t kGearTypeOrder[] = {1, 3, 2, 4, 5, 7, 6};  // as the game lists the types
thread_local int32_t equip_category = -1;  // the category whose full list is being updated

uint32_t GearTypeRank(uint32_t type) {
  for (uint32_t i = 0; i < std::size(kGearTypeOrder); ++i) {
    if (kGearTypeOrder[i] == type) return i;
  }
  return std::size(kGearTypeOrder) + type;  // a type not listed: after those
}

struct ScopedCategory {
  int32_t old;
  explicit ScopedCategory(int32_t category) : old(equip_category) { equip_category = category; }
  ~ScopedCategory() { equip_category = old; }
};
}  // namespace

REX_EXTERN(SSX_FN_EQUIP_LISTS_BUILD_IMP);
REX_HOOK_RAW(SSX_FN_EQUIP_LISTS_BUILD) {
  ScopedCategory category(-1);  // its own sorts (also when the update builds) keep the game's order
  SSX_FN_EQUIP_LISTS_BUILD_IMP(ctx, base);
}

REX_EXTERN(SSX_FN_EQUIP_LISTS_UPDATE_IMP);
REX_HOOK_RAW(SSX_FN_EQUIP_LISTS_UPDATE) {
  ScopedCategory category(int32_t(ctx.r4.u32));
  SSX_FN_EQUIP_LISTS_UPDATE_IMP(ctx, base);
}

REX_EXTERN(SSX_FN_EQUIP_LIST_SORT_IMP);
REX_HOOK_RAW(SSX_FN_EQUIP_LIST_SORT) {
  const uint32_t begin = ctx.r3.u32, end = ctx.r4.u32;
  SSX_FN_EQUIP_LIST_SORT_IMP(ctx, base);
  if (equip_category != kGearCategory || !REXCVAR_GET(ssx_sort_gear) || end <= begin ||
      (end - begin) % kEquipItemSize) {
    return;
  }
  const uint32_t count = (end - begin) / kEquipItemSize;
  struct Key {
    uint32_t type_rank;
    int32_t level;
  };
  std::vector<Key> keys(count);
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t item = begin + i * kEquipItemSize;
    keys[i] = {GearTypeRank(REX_LOAD_U32(item + 120)), int32_t(REX_LOAD_U32(item + 100))};
  }
  std::vector<uint32_t> order(count);
  std::iota(order.begin(), order.end(), 0u);
  std::stable_sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) {
    return keys[a].type_rank != keys[b].type_rank ? keys[a].type_rank < keys[b].type_rank
                                                  : keys[a].level > keys[b].level;
  });
  const std::vector<uint8_t> items(base + begin, base + end);
  for (uint32_t i = 0; i < count; ++i) {
    std::memcpy(base + begin + i * kEquipItemSize, items.data() + order[i] * kEquipItemSize, kEquipItemSize);
  }
}
