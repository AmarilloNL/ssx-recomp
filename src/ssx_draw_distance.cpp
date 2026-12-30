// ssx - draw distance: the detailed mountain reaches farther out (F1 > Graphics).
//
// The game streams the detailed terrain in, and draws it, up to 600 m from the camera. Beyond that a
// simple stand-in shows: it is drawn from 480 m on, pushed back behind the detailed terrain, and the
// push fades out along a line that ends at the same 600 m: 5 - distance / 120, kept within 0..1.
// Here the three distances move together, so the stand-in still fills whatever isn't streamed. The
// line keeps its 5, which other code shares, and gets another slope: at N metres it is -5 / N.
// The stand-in's start and the number of terrain pieces streamed at once stay the game's own.
//
// Disc release only: the title update's addresses aren't known yet.
#include "generated/default/ssx_pch.h"
#include "ssx_guest.h"

#ifndef SSX_TITLE_UPDATE

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <mutex>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

REXCVAR_DEFINE_INT32(ssx_draw_distance, 100, "SSX",
                     "Draw distance of the detailed terrain in percent, 100-200");

namespace {
constexpr float kDistance = 600.0f;
constexpr float kFadeStart = 5.0f;

struct Constant {
  uint32_t address;
  float original;
};
// Each is only read by the terrain's own code.
constexpr Constant kConstants[] = {
    {SSX_TERRAIN_DRAW_DISTANCE, kDistance},
    {SSX_TERRAIN_STREAM_DISTANCE, kDistance},
    {SSX_TERRAIN_FADE_SLOPE, -kFadeStart / kDistance},
};

std::atomic<int> applied{100};
std::mutex apply_mutex;
bool checked = false;
bool usable = false;

float Read(rex::memory::Memory* memory, uint32_t address) {
  return std::bit_cast<float>(__builtin_bswap32(*memory->TranslateVirtual<const uint32_t*>(address)));
}

// In the game's read-only data: writable for this one write.
bool Write(rex::memory::Memory* memory, uint32_t address, float value) {
  auto* heap = memory->LookupHeap(address);
  uint32_t old = 0;
  if (!heap || !heap->Protect(address, 4, rex::memory::kMemoryProtectRead | rex::memory::kMemoryProtectWrite, &old)) {
    return false;
  }
  *memory->TranslateVirtual<uint32_t*>(address) = __builtin_bswap32(std::bit_cast<uint32_t>(value));
  heap->Protect(address, 4, old);
  return true;
}

void Apply(int percent) {
  std::lock_guard lock(apply_mutex);
  if (percent == applied) return;
  auto* memory = rex::system::kernel_memory();
  if (!checked) {
    checked = true;
    usable = std::all_of(std::begin(kConstants), std::end(kConstants), [memory](const Constant& c) {
      return std::fabs(Read(memory, c.address) - c.original) <= std::fabs(c.original) * 1e-5f;
    });
    if (!usable) REXLOG_WARN("Draw distance: the game's values aren't the expected ones, left alone");
  }
  applied = percent;
  if (!usable) return;
  const float scale = float(percent) / 100.0f;
  const float values[] = {kDistance * scale, kDistance * scale, -kFadeStart / (kDistance * scale)};
  bool written = true;
  for (size_t i = 0; i < std::size(kConstants); ++i) {
    written &= Write(memory, kConstants[i].address, percent == 100 ? kConstants[i].original : values[i]);
  }
  if (written) {
    REXLOG_INFO("Draw distance: {} m", int(std::lround(kDistance * scale)));
  } else {
    REXLOG_WARN("Draw distance: the game's values can't be written");
  }
}
}  // namespace

// Picks the terrain pieces to draw for a view, each frame: a change of the setting is applied first.
REX_EXTERN(SSX_FN_TERRAIN_COLLECT_IMP);
REX_HOOK_RAW(SSX_FN_TERRAIN_COLLECT) {
  const int percent = std::clamp(int(REXCVAR_GET(ssx_draw_distance)), 100, 200);
  if (percent != applied) Apply(percent);
  SSX_FN_TERRAIN_COLLECT_IMP(ctx, base);
}

#endif  // !SSX_TITLE_UPDATE
