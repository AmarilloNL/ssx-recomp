// ssx - ReXGlue Recompiled Project
//
// App lifecycle: locate the game (folder or .iso), apply PC settings, install
// dropped DLC, and host the settings menu.

#pragma once

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/filesystem/devices/disc_image_device.h>
#include <rex/filesystem/vfs.h>
#include <rex/input/input_system.h>
#include <rex/logging.h>
#include <rex/rex_app.h>
#include <rex/runtime.h>
#include <rex/system/gpu_plugin.h>
#include <rex/system/xmemory.h>
#include <rex/ui/imgui_drawer.h>
#include <rex/ui/immediate_drawer.h>
#include <rex/ui/keybinds.h>
#include <rex/ui/presenter.h>
#include <rex/ui/window.h>

#include "ssx_dlc.h"
#include "ssx_game_path.h"
#include "ssx_restart.h"
#include "ssx_settings.h"
#include "ssx_settings_dialog.h"
#include "ssx_shaders.h"
#include "ssx_music.h"
#include "ssx_tuning.h"

class SsxApp : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(
      rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<SsxApp>(new SsxApp(ctx, "ssx",
        PPCImageConfig));
  }

 protected:
  // Portable (issue #12): a portable.txt next to the exe keeps saves, DLC, music, tuning and the
  // shader cache in a userdata folder there instead of Documents\ssx. --user_data_root still wins.
  void OnConfigurePaths(rex::PathConfig& paths) override {
    const auto exe_dir = rex::filesystem::GetExecutableFolder();
    // Up to 1.9.5 ReGPU wrote regpu.log next to the exe; now it's in logs. The old one would only be
    // mistaken for the current one in a bug report. (ReGPU starts later and rewrites its log anyway.)
    std::error_code ec;
    std::filesystem::remove(exe_dir / "regpu.log", ec);
    if (!std::filesystem::exists(exe_dir / "portable.txt") ||
        !rex::cvar::GetFlagByName("user_data_root").empty()) {
      return;
    }
    const auto documents = paths.user_data_root;  // the default: Documents\ssx (~/.local/share/ssx)
    if (rex::cvar::GetFlagByName("cache_root").empty()) paths.cache_root = exe_dir / "userdata" / "cache";
    paths.user_data_root = exe_dir / "userdata";
    import_log_ = SsxImportUserData(documents, paths.user_data_root);
  }

  void OnPostInitLogging() override {
    if (!import_log_.empty()) REXLOG_INFO("{}", import_log_);
  }

  // ssx-recomp.exe makes every install portable, also ones that kept their saves in Documents\ssx
  // until now: the first portable start copies what's there into userdata, so saves, DLC and music
  // come along. Copied, never moved: Documents\ssx stays as it was. What userdata already has is
  // left alone (the setup may have put new DLC there), and each folder is copied under a temporary
  // name first, so a copy that fails halfway is tried again at the next start, not kept half done.
  // Returns what it did, for the log (logging starts after the paths are set up).
  static std::string SsxImportUserData(const std::filesystem::path& from, const std::filesystem::path& to) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path marker = to / "imported-from-documents.txt";
    if (fs::exists(marker, ec)) return {};
    fs::create_directories(to, ec);
    std::string log;
    bool complete = true;
    if (fs::is_directory(from, ec) && !fs::equivalent(from, to, ec)) {
      try {
        for (const auto& entry : fs::directory_iterator(from)) {
          const fs::path name = entry.path().filename();
          if (name == "iso-mount" || fs::exists(to / name, ec)) continue;  // iso-mount: an empty stand-in
          const fs::path partial = to / (name.string() + ".importing");
          fs::remove_all(partial, ec);
          std::error_code copy_ec;
          fs::copy(entry.path(), partial, fs::copy_options::recursive, copy_ec);
          if (!copy_ec) fs::rename(partial, to / name, copy_ec);
          if (copy_ec) {
            complete = false;
            log += "; " + name.string() + " failed (" + copy_ec.message() + ")";
            fs::remove_all(partial, ec);
          } else {
            log += "; " + name.string();
          }
        }
      } catch (const std::exception& e) {
        complete = false;
        log += std::string("; reading it failed (") + e.what() + ")";
      }
    }
    if (complete) {
      std::ofstream(marker) << "SSX copied its saves, DLC and music from " << from.string()
                            << " into this folder once, when it became portable. That folder was left as it was.\n";
    }
    if (log.empty()) return {};
    return "User data imported from " + from.string() + " into " + to.string() + ": " + log.substr(2) +
           (complete ? "" : " (tried again at the next start)");
  }

  // Find the game; an .iso is mounted later (OnLoadXexImage), so the runtime
  // gets an empty placeholder folder for its host mount.
  std::optional<rex::PathConfig> OnFinalizePaths(
      const rex::PathConfig& defaults, std::function<void(rex::PathConfig)>) override {
    config_path_ = defaults.config_path;
    SsxWaitForPreviousInstance();
    auto game = SsxLocateGame(rex::filesystem::GetExecutableFolder(), config_path_);
    if (!game) SsxExit(kSsxExitNoGame, "No copy of SSX to start: none found, and none picked");
    rex::PathConfig paths = defaults;
#ifdef SSX_TITLE_UPDATE
    // Built for the title update: the runtime applies its default.xexp from update: to the
    // disc's default.xex as it loads (the data must match the recompiled code), and the game
    // reads patch0.big from update:.
    auto update = SsxLocateUpdate(rex::filesystem::GetExecutableFolder());
    if (!update) SsxExit(kSsxExitNoUpdate, "Built for the title update, but its files are missing");
    paths.update_data_root = *update;
#endif
    if (std::filesystem::is_directory(*game)) {
      paths.game_data_root = *game;
      game_folder_ = *game;
    } else {
      iso_path_ = *game;
      paths.game_data_root = paths.user_data_root / "iso-mount";
      std::filesystem::create_directories(paths.game_data_root);
      // ReXApp checks for the entrypoint on the host mount before loading it
      // through the VFS (which by then points at the disc); an empty stand-in
      // satisfies the check and is never read.
      std::ofstream(paths.game_data_root / "default.xex", std::ios::app);
    }
    return paths;
  }

  void OnLoadXexImage(std::string&) override {
    if (!game_folder_.empty()) REXLOG_INFO("Game: the extracted disc in {}", game_folder_.string());
    if (iso_path_.empty()) return;
    auto* vfs = runtime()->file_system();
    auto disc = std::make_unique<rex::filesystem::DiscImageDevice>("\\Device\\Cdrom0", iso_path_);
    if (!disc->Initialize()) {
      REXLOG_ERROR("Failed to open disc image {}", iso_path_.string());
      return;
    }
    vfs->RegisterDevice(std::move(disc));
    for (const char* link : {"game:", "d:"}) {
      vfs->UnregisterSymbolicLink(link);
      vfs->RegisterSymbolicLink(link, "\\Device\\Cdrom0");
    }
    REXLOG_INFO("Mounted disc image {}", iso_path_.string());
  }

  // SSX_DUMP_IMAGE=<path> writes the loaded guest image there, for offline
  // analysis of function pointer tables the codegen missed.
  void OnPostLoadXexImage() override {
    auto* mem = runtime()->memory();
    SsxFindPlatformString(mem);
    const char* path = std::getenv("SSX_DUMP_IMAGE");
    if (!path) return;
    std::ofstream(path, std::ios::binary)
        .write(mem->TranslateVirtual<const char*>(0x82000000), 0x1A00000);
  }

  void OnPreSetup(rex::RuntimeConfig& config) override {
    // ssx_renderer picks the GPU plugin (--gpu_plugin still wins); ReGPU falls back to the
    // standard renderer when its DLL is missing or doesn't load.
    if (config.gpu_plugin.empty()) {
      config.gpu_plugin = rex::cvar::GetFlagByName("ssx_renderer") == "regpu" ? "regpu" : "xenos";
      // A start of ReGPU that crashed or was killed within 30 s (StartMarker): the standard renderer.
      std::error_code ec;
      if (config.gpu_plugin == "regpu" && std::filesystem::exists(StartMarker(), ec)) {
        REXLOG_WARN("ReGPU didn't start last time; using the standard renderer");
        config.gpu_plugin = "xenos";
        std::filesystem::remove(StartMarker(), ec);
      }
    }
    // Load the plugin now (ReXApp would right after this hook) so its cvars,
    // e.g. resolution_scale, exist for SsxApplyStartupSettings.
    if (!config.graphics) config.graphics = rex::system::LoadGpuPlugin(config.gpu_plugin);
    if (!config.graphics && config.gpu_plugin == "regpu") {
      REXLOG_WARN("ReGPU renderer not available; using the standard renderer");
      config.gpu_plugin = "xenos";
      config.graphics = rex::system::LoadGpuPlugin(config.gpu_plugin);
    } else if (config.graphics && config.gpu_plugin == "regpu") {
      std::ofstream(StartMarker()) << "ReGPU is starting (removed after 30 s or when the game closes)\n";
      std::thread([] {
        std::this_thread::sleep_for(std::chrono::seconds(30));
        std::error_code ignored;
        std::filesystem::remove(StartMarker(), ignored);
      }).detach();
    }
    // Keyboard play on by default; an explicit choice in ssx.toml wins.
    if (rex::cvar::GetFlagSource("mnk_mode") == rex::cvar::Source::kDefault) {
      rex::cvar::SetFlagByName("mnk_mode", "true");
    }
    SsxApplyStartupSettings();
  }

  void OnPostSetup() override {
    // SSX binds two texture fetch constants per frame with type 0 ("invalid")
    // but otherwise sane contents; real hardware samples them, so do the same.
    // GPU cvars only exist once the plugin has loaded, hence here.
    rex::cvar::SetFlagByName("gpu_allow_invalid_fetch_constants", "true");
    // SSX is single-player and only player 1 has a signed-in profile, but the SDK numbers pads by
    // connection order: a pad that isn't first (behind a Steam or DS4Windows virtual pad, a wheel,
    // a second controller) pressed Start as player 2 and got "You must have a gamer profile
    // signed in" (issue #22). Every controller (and the keyboard) is player 1. Set before the
    // game's code runs, so nothing polls input yet.
    static_cast<rex::input::InputSystem*>(runtime()->input_system())
        ->SetDeviceAssignment(std::make_unique<rex::input::SharedAssignment>());
    InstallDroppedDlc(runtime(), user_data_root());
    SsxSetTuningDir(user_data_root() / "tuning");
    SsxSetMusicDir(user_data_root() / "music");

    window()->SetTitle("SSX");
    rex::ui::ImGuiDrawer* drawer = imgui_drawer();
    if (!drawer) drawer = CreateReGpuOverlay();
    if (!drawer) return;
    settings_ = std::make_unique<SsxSettingsDialog>(
        drawer, static_cast<rex::input::InputSystem*>(runtime()->input_system()),
        config_path_, [this] {
          // Ends the title and exits the process, like the window close button.
          if (SsxSpawnRestart()) CloseWindow();
        },
        [this] { CloseWindow(); });  // Quit game
    SsxShadersSetQuit([this] { app_context().CallInUIThreadDeferred([this] { CloseWindow(); }); });
    rex::ui::RegisterBind("bind_ssx_settings", "F1", "SSX settings menu",
                          [this] { settings_->Toggle(); });
    // Testing aid: SSX_OPEN_SETTINGS=<tab name> opens the menu at startup on that tab.
    if (const char* tab = std::getenv("SSX_OPEN_SETTINGS")) settings_->Open(tab);
  }

  void OnConfigureFonts(ImFontAtlas* atlas) override { SsxSettingsDialog::ConfigureFonts(atlas); }

  void OnShutdown() override {
    settings_.reset();
    overlay_.reset();
  }

  // A normal close (the window's close button, Alt+F4): the ReGPU start was fine. (ReXGlue exits the
  // process right after closing, without OnShutdown.)
  bool OnWindowCloseRequested() override {
    std::error_code ignored;
    std::filesystem::remove(StartMarker(), ignored);
    return true;
  }

 private:
  // F1's Quit game and restart close the window themselves, which doesn't pass OnWindowCloseRequested:
  // the ReGPU start was fine too (the menu is up), so the marker goes first. Otherwise quitting within
  // 30 s of the start sent the next start to the standard renderer.
  void CloseWindow() {
    std::error_code ignored;
    std::filesystem::remove(StartMarker(), ignored);
    window()->RequestClose();
  }

  // ReGPU is the default renderer, so a PC it can't start on must not crash on every start. This
  // marker next to the exe exists while a ReGPU start is unproven: from loading the plugin until the
  // game has run for 30 s or closes normally. Still there at the next start (a crash or a kill), the
  // standard renderer is used that time; F1 can switch back.
  static std::filesystem::path StartMarker() {
    return rex::filesystem::GetExecutableFolder() / "regpu-starting.flag";
  }

  // ReXGlue draws its overlays (the F1 menu) through the GPU plugin's presenter; the ReGPU plugin
  // has none, but draws them itself over each frame (regpu-plugin/src/overlay.h). The frame is
  // built on the UI thread once per presented frame.
  struct OverlayContext : rex::ui::UIDrawContext {
    OverlayContext(uint32_t width, uint32_t height) : UIDrawContext(width, height) {}
  };

  rex::ui::ImGuiDrawer* CreateReGpuOverlay() {
    using OverlayFn = rex::ui::ImmediateDrawer* (*)(void (*)(void*), void*);
    void* plugin = SsxReGpuModule();
#ifdef _WIN32
    auto get = plugin ? reinterpret_cast<OverlayFn>(GetProcAddress(HMODULE(plugin), "ssx_regpu_overlay")) : nullptr;
#else
    auto get = plugin ? reinterpret_cast<OverlayFn>(dlsym(plugin, "ssx_regpu_overlay")) : nullptr;
#endif
    if (!get) return nullptr;
    overlay_ = std::make_unique<rex::ui::ImGuiDrawer>(
        window(), 64, [this](ImFontAtlas* atlas) { OnConfigureFonts(atlas); },
        [this](ImGuiStyle& imgui_style, rex::ui::Style& ui_style) { OnConfigureStyle(imgui_style, ui_style); });
    overlay_->SetPresenterAndImmediateDrawer(nullptr, get(&OnReGpuFrame, this));
    return overlay_.get();
  }

  // On ReGPU's presenting thread: build the next overlay frame on the UI thread (one at a time).
  static void OnReGpuFrame(void* context) {
    auto* app = static_cast<SsxApp*>(context);
    if (app->overlay_pending_.exchange(true)) return;
    app->app_context().CallInUIThreadDeferred([app] {
      app->overlay_pending_ = false;
      if (!app->overlay_) return;
      OverlayContext context(app->window()->GetActualPhysicalWidth(), app->window()->GetActualPhysicalHeight());
      app->overlay_->Draw(context);
    });
  }

  std::unique_ptr<rex::ui::ImGuiDrawer> overlay_;
  std::atomic<bool> overlay_pending_{false};
  std::filesystem::path config_path_;
  std::filesystem::path iso_path_;
  std::filesystem::path game_folder_;  // the extracted disc the game reads, when it isn't an .iso
  std::string import_log_;  // SsxImportUserData's result, logged once logging is up
  std::unique_ptr<SsxSettingsDialog> settings_;
};
