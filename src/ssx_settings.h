#pragma once

#include <cstdint>
#include <filesystem>

#include <rex/cvar.h>

REXCVAR_DECLARE(int32_t, ssx_framerate);
REXCVAR_DECLARE(std::string, ssx_render_resolution);
REXCVAR_DECLARE(int32_t, ssx_volume);

// Frame rate the game should run at: ssx_framerate (0 = the main display's refresh rate), or
// at 3x resolution scale ssx_framerate_3x.
int32_t SsxTargetFps();
// The ReGPU renderer plugin is in use (rather than ReXGlue's own).
bool SsxUsingReGpu();
// The ReGPU plugin's loaded module (HMODULE / dlopen handle), or nullptr.
void* SsxReGpuModule();

// Adaptive frame pacing above 60 fps when the GPU can't keep up; call once per
// presented frame (VdSwap).
void SsxPaceFrameEnd();

// Pushes SSX settings into the runtime; call from OnPreSetup after the GPU
// plugin is loaded (its cvars must exist).
void SsxApplyStartupSettings();

// Writes config-file and runtime-set cvars to `path` (not command-line ones).
void SsxSaveConfig(const std::filesystem::path& path);

namespace rex::memory {
class Memory;
}
// Button icons (issue #39): finds the front end's two platform strings in the loaded guest image (call
// once, after the image is loaded), then sets them from ssx_button_icons; call again when that changes.
void SsxFindPlatformString(rex::memory::Memory* memory);
void SsxApplyButtonIcons();
