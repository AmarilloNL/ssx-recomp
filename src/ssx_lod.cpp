// ssx - level of detail: objects keep their detailed models farther out (F1 > Graphics).
//
// Each frame the game hands its culling the frame's views: view 0 is the camera, 1-3 the shadow
// cascades. For every object it works out how large the object looks in a view, from its radius,
// distance and the view's field of view: that size picks the object's model, and objects too small
// aren't drawn. The field of view has its own place in the culling's copy of a view, apart from
// the planes, and is only used for that size. So a narrower one there for view 0 makes objects
// count as larger, and changes nothing about the picture's own view or the shadows' views.
//
// Disc release only: the title update's function isn't known yet.
#include "generated/default/ssx_pch.h"
#include "ssx_guest.h"

#ifndef SSX_TITLE_UPDATE

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

#include <rex/cvar.h>
#include <rex/hook.h>

REXCVAR_DEFINE_INT32(ssx_lod_scale, 100, "SSX",
                     "Level of detail in percent, 100-200: higher keeps detailed models farther out");

namespace {
constexpr uint32_t kViewSize = 480;
constexpr uint32_t kViewFovs[] = {512, 528};  // horizontal, vertical: radians, each four times over
}  // namespace

// r3 the culling, r4 the view's number.
REX_EXTERN(SSX_FN_CULL_SET_VIEW_IMP);
REX_HOOK_RAW(SSX_FN_CULL_SET_VIEW) {
  const uint32_t culling = ctx.r3.u32;
  const uint32_t view = ctx.r4.u32;
  SSX_FN_CULL_SET_VIEW_IMP(ctx, base);
  const int percent = std::clamp(int(REXCVAR_GET(ssx_lod_scale)), 100, 200);
  if (view != 0 || percent == 100) return;
  for (uint32_t fovs : kViewFovs) {
    for (uint32_t i = 0; i < 4; ++i) {
      const uint32_t address = culling + view * kViewSize + fovs + i * 4;
      const float fov = std::bit_cast<float>(uint32_t(REX_LOAD_U32(address)));
      if (!(fov > 0.0f && fov < 3.14f)) continue;
      const float narrower = 2.0f * std::atan(std::tan(fov * 0.5f) * 100.0f / float(percent));
      REX_STORE_U32(address, std::bit_cast<uint32_t>(narrower));
    }
  }
}

#endif  // !SSX_TITLE_UPDATE
