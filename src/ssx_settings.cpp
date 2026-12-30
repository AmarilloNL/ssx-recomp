// ssx - PC settings and the guest hooks that apply them.
//
// All settings are cvars, so they load from / save to ssx.toml next to the exe
// and show up in the SDK's F4 overlay as well as the SSX settings menu.
// Guest addresses in comments are the disc release's; ssx_guest.h has the title update's too.

#include "ssx_settings.h"
#include "ssx_guest.h"
#include "ssx_snowflakes.h"
#include "ssx_cheats.h"

#include <rex/system/xmemory.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <set>
#include <string>
#include <string_view>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>

#include <SDL3/SDL_video.h>
#endif

#include <rex/audio/downmix.h>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/string/numeric.h>

#include "generated/default/ssx_pch.h"


REXCVAR_DEFINE_INT32(ssx_framerate, 60, "SSX",
                     "Frame rate: 30 (original) to 360, or 0 = match the main display")
    .range(0, 360);
// 3x has its own, lower choices: no GPU holds more there everywhere, and a frame rate that keeps
// jumping feels like stutter (user tests: 3x 60 smooth, 70 stutters; 4x, since removed, stuttered
// above 40).
REXCVAR_DEFINE_INT32(ssx_framerate_3x, 60, "SSX", "Frame rate at 3x resolution scale: 30 to 60")
    .range(30, 60);
REXCVAR_DEFINE_STRING(ssx_render_resolution, "high", "SSX",
                      "3D render size: original (1120x584) or high (1200x640) (restart)")
    .allowed({"original", "high", "720p"})  // 720p: older configs, now means high
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);
REXCVAR_DEFINE_INT32(ssx_volume, 100, "SSX", "Master volume (0-100)").range(0, 100);
REXCVAR_DEFINE_STRING(ssx_renderer, "regpu", "SSX",
                      "Renderer: regpu (ReGPU, the default) or standard (ReXGlue's) (restart)")
    .allowed({"standard", "regpu"})
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);
// Off: frames are shown the moment they're done, which tears on screens without variable refresh
// rate (G-Sync/FreeSync), e.g. handhelds. On: the screen shows the newest whole frame at each
// refresh. The frame rate setting still sets the pace either way.
REXCVAR_DEFINE_BOOL(ssx_vsync, false, "SSX", "VSync: no tearing on screens without G-Sync/FreeSync (restart)")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

// Window mode at start. auto: `fullscreen` as set (F1 > Display, fullscreen by default), and when
// RecompLauncher starts the game (RECOMPLAUNCHER_MODE) without one set, fullscreen in its Big Picture
// mode and a window on the desktop.
REXCVAR_DEFINE_STRING(ssx_window, "auto", "SSX",
                      "Window at start: auto (as set; from RecompLauncher: fullscreen in Big Picture, a window "
                      "on the desktop), fullscreen or windowed")
    .allowed({"auto", "fullscreen", "windowed"});

// Button icons (issue #39). The disc carries the PS3 release's menu art as well as the Xbox one (button
// icons, the controller on loading screens); the menus pick a set by _global.platform, which the front
// end sets in two places, each from a string of its own ("XENON", used for nothing else). "PS3" there gives
// the PS3 set.
REXCVAR_DEFINE_STRING(ssx_button_icons, "xbox", "SSX", "Button icons in the menus: xbox or playstation")
    .allowed({"xbox", "playstation"});

namespace {
rex::memory::Memory* platform_memory = nullptr;
uint32_t platform_strings[2] = {};  // guest addresses of the front end's two "XENON"s (6 bytes each)
}  // namespace

void SsxFindPlatformString(rex::memory::Memory* memory) {
  // In the front end's string pool (word-aligned), after ".gfx" and after "_global.gfxExtensions".
  static constexpr std::string_view kKeys[2] = {{".gfx\0\0\0\0XENON\0", 14},
                                                {"_global.gfxExtensions\0\0\0XENON\0", 30}};
  constexpr uint32_t kImage = 0x82000000, kImageSize = 0x1A00000;
  const char* begin = memory->TranslateVirtual<const char*>(kImage);
  for (int i = 0; i < 2; ++i) {
    const char* at = std::search(begin, begin + kImageSize, kKeys[i].begin(), kKeys[i].end());
    if (at == begin + kImageSize) {
      REXLOG_WARN("Button icons: the front end's platform strings weren't found; the icons stay Xbox");
      return;
    }
    platform_strings[i] = kImage + uint32_t(at - begin) + uint32_t(kKeys[i].size()) - 6;
  }
  platform_memory = memory;
  SsxApplyButtonIcons();
}

void SsxApplyButtonIcons() {
  if (!platform_memory) return;
  const bool ps = REXCVAR_GET(ssx_button_icons) == "playstation";
  for (uint32_t address : platform_strings) {
    // In the game's read-only data: writable for this one write.
    auto* heap = platform_memory->LookupHeap(address);
    uint32_t old = 0;
    if (!heap ||
        !heap->Protect(address, 6, rex::memory::kMemoryProtectRead | rex::memory::kMemoryProtectWrite, &old)) {
      REXLOG_WARN("Button icons: the platform string can't be written");
      return;
    }
    std::memcpy(platform_memory->TranslateVirtual<char*>(address), ps ? "PS3\0\0" : "XENON", 6);
    heap->Protect(address, 6, old);
  }
  REXLOG_INFO("Button icons: {}", ps ? "PlayStation" : "Xbox");
}

namespace {
// What ssx_vsync turns off. Only it sets them at runtime, and that isn't saved: turning VSync off
// (even while it's active) restores them at the next start.
constexpr const char* kTearingFlags[] = {"d3d12_allow_variable_refresh_rate_and_tearing",
                                         "vulkan_allow_present_mode_immediate"};
// The `fullscreen` value the window mode set for this start: not saved, so auto stays auto.
std::string window_mode_fullscreen;

void ApplyWindowMode() {
  const std::string mode = REXCVAR_GET(ssx_window);
  std::string want;
  if (mode == "fullscreen") {
    want = "true";
  } else if (mode == "windowed") {
    want = "false";
  } else if (rex::cvar::GetFlagSource("fullscreen") == rex::cvar::Source::kDefault) {
    const char* launcher = std::getenv("RECOMPLAUNCHER_MODE");
    std::string_view from = launcher ? launcher : "";
    if (from == "bigpicture") want = "true";
    if (from == "desktop") want = "false";
  }
  if (want.empty() || rex::cvar::GetFlagByName("fullscreen") == want) return;
  if (rex::cvar::SetFlagByName("fullscreen", want)) {
    window_mode_fullscreen = want;
    REXLOG_INFO("Window: fullscreen = {} (ssx_window {})", want, mode);
  }
}
}  // namespace

namespace {

void ApplyVolume(int32_t volume) { rex::audio::SetOutputGain(volume / 100.0f); }

}  // namespace

void* SsxReGpuModule() {
#ifdef _WIN32
  return GetModuleHandleW(L"rexgpu-regpu.dll");
#else
  // RTLD_NOLOAD: only when ReXGlue already loaded it (its soname).
  static void* const module = dlopen("librexgpu-regpu.so", RTLD_NOW | RTLD_NOLOAD);
  return module;
#endif
}

bool SsxUsingReGpu() {
  static const bool regpu = SsxReGpuModule() != nullptr;
  return regpu;
}

int32_t SsxTargetFps() {
  // The scale needs a restart: read it once. (ReGPU holds high frame rates at 3x: no lock there.)
  static const int32_t scale =
      rex::string::from_string<int32_t>(rex::cvar::GetFlagByName("resolution_scale"), 1);
  if (scale >= 3 && !SsxUsingReGpu()) return std::clamp(REXCVAR_GET(ssx_framerate_3x), 30, 60);
  int32_t fps = REXCVAR_GET(ssx_framerate);
  if (fps == 0) {  // match the main display
#ifndef _WIN32
    // The main display's refresh rate from SDL (the game window's library), looked up every 2 s:
    // this runs every frame, and SDL has no display until the window is open.
    static std::atomic<int32_t> display_hz{60};
    static std::atomic<int64_t> next_check{0};
    static bool logged = false;
    const int64_t now = std::chrono::steady_clock::now().time_since_epoch().count();
    if (now >= next_check.load(std::memory_order_relaxed)) {
      next_check = now + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::seconds(2)).count();
      if (const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetPrimaryDisplay());
          mode && mode->refresh_rate > 1.0f) {
        const int32_t hz = int32_t(mode->refresh_rate + 0.5f);
        if (display_hz.exchange(hz) != hz || !logged) {
          logged = true;
          REXLOG_INFO("Display: {:.2f} Hz (frame rate \"match display\")", mode->refresh_rate);
        }
      }
    }
    fps = display_hz.load(std::memory_order_relaxed);
#else
    DEVMODEW mode = {};
    mode.dmSize = sizeof(mode);
    fps = EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency > 1
              ? int32_t(mode.dmDisplayFrequency)
              : 60;
#endif
  }
  return std::clamp(fps, 30, 360);
}


// rex::cvar::SaveConfig would also persist one-off command-line flags (e.g. a
// test's --audio_mute) and writes strings unescaped; save only what came from
// the config file or was set at runtime, as valid TOML.
void SsxSaveConfig(const std::filesystem::path& path) {
  std::string out = "# SSX settings - written by the game. Edit in-game with F1.\n";
  // Lines for settings that don't exist right now (the other renderer's) are kept as they are.
  {
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) {
      size_t eq = line.find('=');
      if (line.empty() || line[0] == '#' || eq == std::string::npos || eq == 0) continue;
      std::string key = line.substr(0, line.find_last_not_of(" \t", eq - 1) + 1);
      if (!rex::cvar::GetFlagInfo(key)) out += line + "\n";
    }
  }
  for (const auto& entry : rex::cvar::GetRegistry()) {
    if (entry.type == rex::cvar::FlagType::Command ||
        (entry.source != rex::cvar::Source::kConfig && entry.source != rex::cvar::Source::kRuntime)) {
      continue;
    }
    std::string value = entry.getter();
    // The player's own fullscreen choice, also in a start without a launcher: saved though it's the
    // default, or the next start from a launcher's desktop mode is windowed again (issues #40 and #44).
    const bool fullscreen_choice = entry.name == "fullscreen" && value != window_mode_fullscreen;
    if (value == entry.default_value && !fullscreen_choice) continue;
    if (entry.source == rex::cvar::Source::kRuntime && std::find(std::begin(kTearingFlags), std::end(kTearingFlags),
                                            entry.name) != std::end(kTearingFlags)) {
      continue;
    }
    if (entry.name == "regpu_hdr_state") continue;  // what ReGPU shows now, not a setting
    if (entry.name == "ssx_view_wide") continue;  // the renderer's, for this start (src/ssx_widescreen.cpp)
    if (entry.source == rex::cvar::Source::kRuntime && entry.name == "fullscreen" &&
        !window_mode_fullscreen.empty() && value == window_mode_fullscreen) {
      continue;  // set by ssx_window for this start (changed in F1 since: saved)
    }
    if (entry.type == rex::cvar::FlagType::String) {
      std::string quoted = "\"";
      for (char c : value) {
        if (c == '"' || c == '\\') quoted += '\\';
        quoted += c;
      }
      value = quoted + "\"";
    }
    out += entry.name + " = " + value + "\n";
  }
  std::ofstream(path, std::ios::binary | std::ios::trunc) << out;
}

void SsxApplyStartupSettings() {
  ApplyWindowMode();  // before ReXApp opens the window

  // The default RTV render-target path copies EDRAM between host render targets
  // by whole tile rows; when the cutscene UI renders into a small target at row
  // 681, the main 1280x720 target only gets rows 0-687 back and the helicopter
  // cutscenes show a black strip at the bottom. The ROV path keeps EDRAM as one
  // buffer like the console (and measured faster in races). An explicit choice
  // in ssx.toml wins.
  if (rex::cvar::GetFlagSource("render_target_path_d3d12") == rex::cvar::Source::kDefault) {
    rex::cvar::SetFlagByName("render_target_path_d3d12", "rov");
  }
#ifndef _WIN32
  // Vulkan (Linux) the same way: its render-target path sends the game's picture to the screen
  // from the wrong surface after some draws (blank screen in races; SDK issue #508), FSI doesn't.
  if (rex::cvar::GetFlagSource("render_target_path_vulkan") == rex::cvar::Source::kDefault) {
    rex::cvar::SetFlagByName("render_target_path_vulkan", "fsi");
  }
  // Vulkan holds back every frame that still draws something with a shader being compiled in the
  // background, so the first minutes on a fresh install froze for seconds at a time. Showing those
  // frames (a moment of pop-in at worst) keeps the game moving.
  if (rex::cvar::GetFlagSource("vulkan_async_skip_incomplete_frames") == rex::cvar::Source::kDefault) {
    rex::cvar::SetFlagByName("vulkan_async_skip_incomplete_frames", "false");
  }
#endif
  if (REXCVAR_GET(ssx_render_resolution) == "720p") {  // replaced by high, see sub_82FB6120
    rex::cvar::SetFlagByName("ssx_render_resolution", "high");
  }
  // FSR 1 upscales the game's output to the window much more sharply than bilinear,
  // at almost no cost.
#ifdef _WIN32
  if (rex::cvar::GetFlagSource("present_effect") == rex::cvar::Source::kDefault) {
    rex::cvar::SetFlagByName("present_effect", "fsr");
  }
#else
  // Note: the Vulkan renderer's FSR/CAS output comes out almost black (max 1 of 255), so
  // Linux always scales bilinear; fix that pass in the SDK if sharper scaling is wanted there.
  rex::cvar::SetFlagByName("present_effect", "bilinear");
#endif
  // With ROV the GPU thread otherwise runs screen-space vertex shaders on the CPU;
  // SSX is bound by that thread, and letting the host GPU do it measured +12% in races.
  if (rex::cvar::GetFlagSource("execute_unclipped_draw_vs_on_cpu_for_psi_render_backend") ==
      rex::cvar::Source::kDefault) {
    rex::cvar::SetFlagByName("execute_unclipped_draw_vs_on_cpu_for_psi_render_backend", "false");
  }

  // Antarctica's cold: the game decides sun or shade by reading a 32x16 render target on the
  // CPU (resolve to 0x0AB42000 on Mount Craddock). Without readback it always reads shade and
  // the rider freezes in the sun. Only tiny resolves are read back, one frame late, so nothing
  // stalls; large ones are never read by the CPU and reading them back corrupted memory.
  if (rex::cvar::GetFlagSource("readback_resolve") == rex::cvar::Source::kDefault) {
    rex::cvar::SetFlagByName("readback_resolve", "fast");
  }
  if (rex::cvar::GetFlagSource("readback_resolve_max_size") == rex::cvar::Source::kDefault) {
    rex::cvar::SetFlagByName("readback_resolve_max_size", "4096");
  }
  // Flare light textures (night Deadly Descents, e.g. Denali > Emergency Exit): at load the game
  // renders each flare into a 512x256 target, resolves it with mips and compresses it to DXT1 on
  // the CPU. Without the resolved data in memory the flares projected noise and stale blocks onto
  // the snow. These one-off resolves are read back right away; per-frame ones stay delayed.
  if (rex::cvar::GetFlagSource("readback_resolve_one_off_sync") == rex::cvar::Source::kDefault) {
    rex::cvar::SetFlagByName("readback_resolve_one_off_sync", "true");
  }

  // Shadow maps (depth-only passes at EDRAM pitch 1040: 1024x1024 cascades, and 512x512 with
  // 4x MSAA) are drawn and resolved at 1x with resolution scaling. At 4x they cost ~4.7 of
  // 23 ms per frame scaled, ~0.7 ms at 1x (Grand Golliat start line).
  if (rex::cvar::GetFlagSource("rov_unscaled_depth_pitch") == rex::cvar::Source::kDefault) {
    rex::cvar::SetFlagByName("rov_unscaled_depth_pitch", "1040");
  }

  // 3x at most: 4x was removed (too slow for a steady frame rate on any GPU), higher is untested.
  // (resolution_scale lives in the GPU plugin, which must be loaded by now.)
  if (rex::string::from_string<int32_t>(rex::cvar::GetFlagByName("resolution_scale"), 1) > 3) {
    REXLOG_WARN("resolution_scale above 3 is not supported in SSX; using 3");
    rex::cvar::SetFlagByName("resolution_scale", "3");
  }
#ifndef _WIN32
  // Note: 1x only on Linux. The scaled-resolve fixes (patches 0003-0014) are Direct3D 12 only;
  // at 2x on Vulkan the frame rate sank and the GPU hung (NVIDIA Xid 39, GTX 1080) after a few
  // minutes of riding. Port those fixes before offering 2x here.
  if (rex::string::from_string<int32_t>(rex::cvar::GetFlagByName("resolution_scale"), 1) != 1) {
    REXLOG_WARN("resolution_scale above 1 is not supported on Linux yet; using 1");
    rex::cvar::SetFlagByName("resolution_scale", "1");
  }
#endif

  // VSync (the presenters read these when the window's swap chain is made, after this).
  // D3D12 then presents without the tearing flag, Vulkan in mailbox (or FIFO) mode.
  if (REXCVAR_GET(ssx_vsync)) {
    for (const char* flag : kTearingFlags) {
      // Each build has only its own presenter's flag.
      if (rex::cvar::SetFlagByName(flag, "false")) REXLOG_INFO("VSync: {} = false", flag);
    }
  }

  ApplyVolume(REXCVAR_GET(ssx_volume));
  rex::cvar::RegisterChangeCallback("ssx_volume", [](std::string_view, std::string_view value) {
    ApplyVolume(rex::string::from_string<int32_t>(value, 100));
  });
}

// Runs after `li r11,2` at 0x8233CB10: the device asked for present interval 2
// (every other vblank of the 60 Hz emulated display = 30 fps). Above 30 fps
// the swap doesn't wait for vblank at all (interval 0) and the main-loop task
// below paces frames. At 60, vblank waits on top of the 1/60 s task period
// sent frames out in 30 + 3 ms pairs whenever the GPU lagged a little.
void SsxPresentInterval(PPCRegister& r11) {
  int32_t fps = SsxTargetFps();
  r11.u64 = fps <= 30 ? 2 : 0;
}

// The main loop is a periodic task (vtable 0x82007738) run by the scheduler
// loop in sub_83047120: each pass, sub_83047248 ticks the task once its period
// (ns, u64 at +72) has elapsed, passing the measured frame time (+132) to the
// game, so the simulation keeps real-time speed at any rate. The game keeps
// the period at 1/60 s; rewrite it before every pass.
// Main-loop period from the adaptive pacing below (SsxPaceFrameEnd), 0 until set.
static std::atomic<int64_t> pace_period_ns{0};

REX_EXTERN(SSX_FN_TASK_TICK_IMP);
REX_HOOK_RAW(SSX_FN_TASK_TICK) {
  uint32_t task = ctx.r3.u32;
  int32_t fps = SsxTargetFps();
  if (fps > 30 && REX_LOAD_U32(task) == SSX_VTABLE_MAIN_LOOP_TASK) {
    int64_t period = pace_period_ns.load(std::memory_order_relaxed);
    REX_STORE_U64(task + 72, uint64_t(std::max<int64_t>(period, 1000000000 / fps)));

  }
  // F1 menu work that runs game code, on the main loop's thread (other tasks tick on other threads).
  if (REX_LOAD_U32(task) == SSX_VTABLE_MAIN_LOOP_TASK) SsxSnowflakesTick(ctx, base);
  // ...and work on the profile, on the thread of the game's logic task, as the game's own menus do it.
  if (REX_LOAD_U32(task) == SSX_VTABLE_LOGIC_TASK) SsxCheatsTick(ctx, base);
  SSX_FN_TASK_TICK_IMP(ctx, base);
}

// Adaptive pacing when the host GPU can't reach the target rate (e.g. 4x resolution scale):
// about 15 times a second the game blocks until the GPU is done with something the previous
// frame used (game code 0x8273859C -> sub_8232C258, a D3D block on fence), and with a full
// GPU queue that costs a whole extra frame, then the next frame goes out at once (35 + 3 ms
// pairs at 4x). Pacing the main loop a little below what the GPU manages keeps the queue
// short: those blocks then return at once and frames come out evenly.
// The signal is the time the render thread spends waiting for the GPU in the game's
// per-frame throttle (sub_8233D770) and in those blocks: near 0 when paced, ~a frame when
// GPU-bound. Bound: pace at 1.04x the measured frame time (or nudge the pace up). Otherwise,
// after a second, ease back towards the target: quickly (~5%/s) down to 4% above the lowest
// pace that was GPU-bound in the last 10 s (a heavy moment shouldn't keep it slow), then
// slowly (~0.25%/s) to follow lighter scenes. When the GPU is only a little short (within
// 15% of the target, e.g. 3x at 60 fps), remember that pace for 2 s instead: the heavy
// moment is usually over by then, and a retry costs a few pair frames, not 10 s at ~53 fps.
static std::atomic<int64_t> gpu_wait_ns{0};

static void AddGpuWait(std::chrono::steady_clock::time_point start) {
  gpu_wait_ns.fetch_add(
      std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start)
          .count(),
      std::memory_order_relaxed);
}

REX_EXTERN(SSX_FN_FRAME_THROTTLE_IMP);
REX_HOOK_RAW(SSX_FN_FRAME_THROTTLE) {
  auto start = std::chrono::steady_clock::now();
  SSX_FN_FRAME_THROTTLE_IMP(ctx, base);
  AddGpuWait(start);
}

REX_EXTERN(SSX_FN_FENCE_BLOCK_IMP);
REX_HOOK_RAW(SSX_FN_FENCE_BLOCK) {
  auto start = std::chrono::steady_clock::now();
  SSX_FN_FENCE_BLOCK_IMP(ctx, base);
  AddGpuWait(start);
}

void SsxPaceFrameEnd() {
  using clock = std::chrono::steady_clock;
  static clock::time_point last = clock::now(), hold_until = clock::now(), floor_time, settle_until;
  static double frame_avg = 0.0, period = 0.0, floor_period = 0.0;
  static uint32_t bound_frames = 0;
  auto now = clock::now();
  double frame = double(std::chrono::duration_cast<std::chrono::nanoseconds>(now - last).count());
  last = now;
  double wait = double(gpu_wait_ns.exchange(0, std::memory_order_relaxed));
  double target = 1e9 / SsxTargetFps();
  // vblank pacing, or a stall: a loading hitch, or the GPU's warm-up in the first seconds
  // (~190 ms frames). Pacing to a stall paced the intro and title menu at ~5 fps.
  if (SsxTargetFps() <= 30 || frame > 100e6) {
    period = target;
    frame_avg = 0.0;
    settle_until = now + std::chrono::seconds(1);
  } else if (now < settle_until) {
    // Right after a stall the average still holds its slow frames (13 ms against 6.5 ms ones
    // at the end of the warm-up, which paced the intro at ~73 of 144 fps for ~20 s): let it
    // settle for a second before judging the GPU.
    frame_avg = frame_avg > 0.0 ? frame_avg * 0.9 + frame * 0.1 : frame;
    period = target;
  } else {
    auto floor_memory = floor_period > target * 1.15 ? std::chrono::seconds(10) : std::chrono::seconds(2);
    // A frame over 2.2x the pace (or the average frame time, when the GPU is slower than the
    // pace) is a one-off spike (streaming, a shader compile), not the GPU's pace: left out, or
    // a 0.2 s spike at 60 fps paced the game at ~43 fps for 15 s. Pair frames stay under 2x.
    // 8 in a row aren't a spike but a heavier scene.
    static uint32_t hitch_run = 0;
    bool paced = period > target * 1.001;
    bool long_frame = frame_avg > 0.0 && frame > std::max(period, frame_avg) * 2.2;
    hitch_run = long_frame ? hitch_run + 1 : 0;
    bool hitch = long_frame && hitch_run <= 8;
    if (!hitch) {
      frame_avg = frame_avg > 0.0 ? frame_avg * 0.9 + std::min(frame, frame_avg * 2) * 0.1 : frame;
    }
    // GPU-bound: the render thread waited over a quarter of the frame, 3 frames in a row,
    // and frames come slower than the pace. A wait alone isn't enough: with GPU headroom
    // (2x) the fence blocks still wait out the GPU's latency each frame.
    bool bound = !hitch && wait > frame * 0.25 && frame_avg > std::max(period, target) * 1.02;
    bound_frames = bound ? bound_frames + 1 : hitch ? bound_frames : 0;
    // Or a pair starts: one wait longer than a whole pace period means the GPU is over a frame
    // behind. The pair (35 + 2 ms) averages out to the pace, so the test above misses it.
    // Unpaced, 3 within a second (30 + 3 ms pairs at a 60 fps cap).
    static clock::time_point late_start;
    static uint32_t late_count = 0;
    bool late = !hitch && wait > period * 1.25;
    if (late) {
      if (now - late_start > std::chrono::seconds(1)) {
        late_start = now;
        late_count = 0;
      }
      ++late_count;
    }
    bool pair = late && (paced || late_count >= 3);
    if (bound_frames >= 3 || pair) {
      bound_frames = 0;
      late_count = 0;
      // Unpaced, the average frame time is what the GPU manages; once paced, nudge up
      // (more if the frames already take longer than the pace).
      double bound_at = paced ? period : frame_avg;
      if (bound_at < floor_period || now - floor_time > floor_memory) {
        floor_period = bound_at;
        floor_time = now;
      }
      period = paced ? std::max(period * 1.01, frame_avg * 1.02) : frame_avg * 1.04;
      hold_until = now + std::chrono::seconds(1);
    } else if (now > hold_until) {
      bool floor_fresh = now - floor_time < floor_memory;
      // The rates are per 1/60 s, applied for this frame's length: per frame, a slow pace
      // also eased back slowly (0.5%/s at 5 fps instead of ~6%/s).
      double rate = period > floor_period * 1.04 || !floor_fresh ? 0.999 : 0.99995;
      period *= std::pow(rate, frame / (1e9 / 60));
    }
    period = std::max(period, target);
    // Only pace below 150 fps: faster, the hitch is too short to feel and pacing costs
    // ~12% fps (measured at 1x and 2x). 2x at ~105 fps unpaced swung between 3 and 20 ms
    // frames, which shows.
    if (period < 6.67e6) period = target;
  }
  pace_period_ns.store(int64_t(period), std::memory_order_relaxed);
}

// Scheduler clock (ns) for the tasks above; the original is a millisecond tick
// ((ms + 1) * 1e6), which can't pace periods under ~4 ms. Only the scheduler
// (sub_830469F8..sub_83047120) calls it, and only differences are used.
static uint64_t SchedulerClockNs() {
  return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                      std::chrono::steady_clock::now().time_since_epoch())
                      .count());
}
REX_HOOK(SSX_FN_SCHEDULER_CLOCK, SchedulerClockNs)

// sub_82FB6120(r4 = quality mode 1-8, r5/r6 = fallback size, r7/r8 = out width/height).
// Gameplay uses mode 4, 1120x584. The renderer places its targets at fixed EDRAM
// tiles (color 0, depth 720, half-res buffers 1440-2048) and one pass puts a
// full-width depth buffer at tile 1440, leaving 608 of the 2048 tiles (80x16
// pixels each) for it. 1280x720 needs 16 x 45 = 720 there: rows 608-719 wrap onto
// the top of the lighting buffer, giving hard-edged light/shadow rectangles on
// the snow. 1200x640 needs 15 x 40 = 600 and fits every pass in the layout.
REX_EXTERN(SSX_FN_RENDER_SIZE_IMP);
REX_HOOK_RAW(SSX_FN_RENDER_SIZE) {
  static std::set<uint32_t> seen;
  uint32_t mode = ctx.r4.u32;
  if (seen.insert(mode).second) {
    REXLOG_INFO("Render size query: mode {} (fallback {}x{})", mode, ctx.r5.u32, ctx.r6.u32);
  }
  static const std::string setting = REXCVAR_GET(ssx_render_resolution);
  if (setting == "high" && mode >= 2 && mode <= 7) {
    REX_STORE_U32(ctx.r7.u32, 1200);
    REX_STORE_U32(ctx.r8.u32, 640);
    return;
  }
  SSX_FN_RENDER_SIZE_IMP(ctx, base);
}
