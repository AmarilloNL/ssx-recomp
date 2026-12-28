// ssx - ultrawide screens: the 3D view widened (Hor+) instead of stretched.
//
// On a drawing size wider than 16:9 ReGPU draws the game's 3D view pass wider (the plugin's
// SetWideSurfaceWidth) and sets ssx_view_wide to how many times wider than 16:9 it is. The game's
// view cameras (race, front end) keep their field of view (+4), aspect (+8), near (+12) and far
// (+16) planes in the camera, and build their projection and culling from them each frame. The
// aspect is set through two setters (perspective and orthographic-style, called with the screen's
// width over height): a 16:9 one gets the wider aspect here, so the game itself draws and culls the
// wider view.
//
// The menus' and the race's markers (the globe's range names, ...) are placed with cameras of their own,
// made for "16 by 9" instead of a screen size, on the HUD that stays 16:9: those aren't widened, or the
// markers move towards the middle and the globe picks the wrong range (#46).

#include <cmath>

#include <rex/cvar.h>
#include <rex/hook.h>

#include "generated/default/ssx_pch.h"
#include "ssx_guest.h"

REXCVAR_DEFINE_DOUBLE(ssx_view_wide, 1.0, "SSX",
                      "Set by the renderer, not saved: the drawing size's width over 16:9's for its height");

namespace {
// f1 field of view, f2 aspect, f3 near, f4 far; r4 and r5 still the size update's width and height.
void Widen(PPCContext& ctx) {
  if (ctx.r4.s32 == 16 && ctx.r5.s32 == 9) return;
  const double wide = REXCVAR_GET(ssx_view_wide);
  if (wide > 1.001 && std::fabs(ctx.f2.f64 - 16.0 / 9.0) < 0.01) ctx.f2.f64 *= wide;
}
}  // namespace

REX_EXTERN(SSX_FN_CAMERA_SET_LENS_IMP);
REX_HOOK_RAW(SSX_FN_CAMERA_SET_LENS) {
  Widen(ctx);
  SSX_FN_CAMERA_SET_LENS_IMP(ctx, base);
}

REX_EXTERN(SSX_FN_CAMERA_SET_LENS_ALT_IMP);
REX_HOOK_RAW(SSX_FN_CAMERA_SET_LENS_ALT) {
  Widen(ctx);
  SSX_FN_CAMERA_SET_LENS_ALT_IMP(ctx, base);
}
