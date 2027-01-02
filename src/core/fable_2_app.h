// fable_2 - ReXGlue Recompiled Project
//
// Customize your app by overriding virtual hooks from rex::app::TitleApp.

#pragma once

#include <rex/app/title_app.h>
#include <rex/filesystem/mount.h>
#include <rex/gpu/graphics_system.h>
#include <rex/kernel/title_paths.h>
#include <rex/path_settings.h>
#include <rex/platform/file.h>
#include <rex/ui/ui_system.h>

#include <SDL3/SDL_hints.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <string>
#include <format>
#include <fstream>
#include <sstream>
#include <future>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

#include "alloc_watch.h"
#include "dir_manifest_heal.h"
#include "recomp_scripts.h"
#include "fable2_config.h"
#include "fable2_cpu_affinity.h"
#include "fable2_data_preload.h"
#include "fable2_data_root.h"
#include "fable2_engine_settings.h"
#include "fable2_fit_window.h"
#include "fable2_keycap_swap.h"
#include "fable2_patches.h"
#include "prompt_textures.h"
#include "pubgame_movies.h"
#include "sharp_menu_fonts.h"
// #include "fable2_deadbeef_overlay.h"
// 30fps-cap instrumentation (writes fps_probe.log next to the exe). Disabled
// now that the cap is lifted via REX_GPU_VSYNC=0 (see tools/fable2-uncapped.cmd).
// Re-enable to re-measure the frame pacing:
// #include "fps_probe.h"
#include "keyboard_gamepad.h"
#include "device_routing.h"  // CoopDeviceAssignment (device_assignment cvar routing)
#include "look_invert.h"  // invert_camera / invert_aim
#include "menu_items.h"
#include "game_locales.h"
#include "mouse_wheel_listener.h"
// The console pad (f2 pad) uses the remote-pad driver in every build.
#include "remote_gamepad_driver.h"
#include "input_driver.h"  // InputDriverModule (the pads above and the real ones)
#include "fable2_crash_log.h"  // host crash report (fable2_crash.log)
#include "bench_dialog.h"  // what a running benchmark is doing (ImGui)
#include "photo_mode_dialog.h"  // photo mode settings panel (ImGui)
#include "difficulty_dialog.h"  // the difficulty cards (New Game, F8)
#ifdef FABLE2_REMOTE_CONTROL
#include "remote_control_server.h"
// 1-second game-state classifier (src/diagnostics/fable2_state_probe.h, single-TU inline).
// Forward-declared here; the inline definitions live in the state probe header
// (included once, in main.cpp), so the app can start/stop it alongside the
// remote control server without pulling the whole probe into this header.
namespace fable2::stateprobe {
void start();
void stop();
std::int64_t t_ms();
void record_a_press(std::int64_t ms);
}
#endif  // FABLE2_REMOTE_CONTROL
#include "xex_verify.h"
#include "game_branding.h"
#ifdef _WIN32
#include "fable2_perf_panel.h"
#endif
#include "fable2_title_bar.h"  // the live title-bar fps meter (OnPostSetup)
#include "fable2_perf_session.h"  // [perf] session_log (OnPostSetup)

class Fable2App : public rex::app::TitleApp {
 public:
  Fable2App() : TitleApp("fable_2", GetRecompiledModule()) {}

  // One line in the log saying exactly what co-op resolved to. The feature has
  // four moving parts (the master switch, the per-player devices, the gameplay
  // gate and player 2's keyboard map) spread over a config file the launcher
  // writes and a cvar file the engine writes, and a bug report is unreadable
  // without knowing which values actually took effect.
  void LogCoopState() const {
    const auto& cfg = fable2::config::Get();
    if (!cfg.enable_coop) {
      REXSYS_INFO("[co-op] off (every device drives player 1)");
      return;
    }
    const fable2::Assignment assignment =
        fable2::ParseAssignment(fable2::Settings().device_assignment.Get());
    REXSYS_INFO(
        "[co-op] on: P1={} P2={}, player 2 {}, player 2's profile {}, "
        "keyboard_gamepad_map_p2 {}",
        fable2::DescribeDevice(assignment.player[0]),
        fable2::DescribeDevice(assignment.player[1]),
        cfg.coop_join_in_game_only ? "connects once a game is running"
                                   : "is connected everywhere (coop_join_in_game_only = false)",
        cfg.coop_player2_profile ? "is reported as signed in (player 1's)"
                                 : "is not reported (coop_player2_profile = false)",
        cfg.keyboard_gamepad_map_p2.empty() ? "is empty" : "is set");
  }

  std::filesystem::path game_data_root() {
    return GetTitleRuntime().GetTitlePaths().game_root.Get();
  }

  // Remote control (AI input channel) - see plans/ai-remote-input-control.md
  // and src/input/remote_control_server.h. The store is shared by the remote pad
  // driver (registered in OnRegisterModules) and the command server (started in
  // OnPostInitLogging); the server publishes resolved snapshots and the
  // guest-side driver consumes the latest on each poll. DEBUG builds only
  // (gated on FABLE2_REMOTE_CONTROL; a hidden input channel must not ship in
  // Release builds).
#ifdef FABLE2_REMOTE_CONTROL
  std::shared_ptr<fable2::remote::InputStateStore> remote_state_ =
      std::make_shared<fable2::remote::InputStateStore>();
  std::atomic<bool> remote_pad_enabled_{true};
  fable2::remote::ControlServer remote_server_{remote_state_.get(),
                                               &remote_pad_enabled_};
#endif  // FABLE2_REMOTE_CONTROL

  // The keycap prompt textures and pub-game movies (OnPreSetup), built on a
  // background thread: ~300 ms of font rendering and SWF parsing that the
  // first consumer (OnConfigureFonts, then the manifest heal) does not need
  // until ~500 ms in. Joined, not detached, so an early exit still waits.
  std::future<void> gui_build_;

  // The menu fonts of PrepareSharpFonts (OnConfigureFonts), laid over the game
  // folder in OnLoadXexImage. Empty = the game's own.
  std::filesystem::path sharp_fonts_;

  // Photo mode settings panel (src/core/photo_mode_dialog.h). Created in
  // OnCreateDialogs, released in OnShutdown (before the SDK drops the drawer).
  std::unique_ptr<fable2::photomode::PhotoModeDialog> photo_dialog_;
  // The difficulty cards (src/core/difficulty_dialog.h), same lifetime.
  std::unique_ptr<fable2::difficulty::DifficultyDialog> difficulty_dialog_;
  std::unique_ptr<fable2::bench::BenchDialog> bench_dialog_;
  rex::ScopeGuard photo_dialog_guard_;
  rex::ScopeGuard difficulty_dialog_guard_;
  rex::ScopeGuard bench_dialog_guard_;
#ifdef _WIN32
  fable2::liveperf::PanelDialog perf_panel_;
  rex::ScopeGuard perf_panel_guard_;
#endif

  // Settings and window listeners, connected while their guard lives.
  std::vector<rex::ScopeGuard> legacy_settings_;
  rex::ScopeGuard disable_msaa_guard_;
  rex::ScopeGuard invert_camera_guard_;
  rex::ScopeGuard invert_aim_guard_;
  rex::ScopeGuard keys_guard_;
  rex::ScopeGuard wheel_guard_;
  std::jthread alloc_watch_;

  // The game's input driver (src/input/input_driver.h): it merges the "keyboard
  // gamepad", so host keys/mouse buttons can drive the guest, the pads below
  // and the real pads. The mapping is the `keyboard_gamepad_map` setting (default from
  // fable2_config.toml [input], see fable2_config.h). See
  // src/input/keyboard_gamepad.h.
  // Co-op: it routes guest users 0/1 (P1/P2) to whichever device the
  // launcher's device_assignment picked for each. See src/input/device_routing.h.
  // Declared after the remote state it reads.
  fable2::InputDriverModule input_module_{{
      // Console pad (`f2 pad`, src/core/fable2_console.h): the remote-pad
      // driver fed from the console's own store. Always on; idle = no input.
      {&fable2::console::PadStore(), &fable2::console::PadEnabled(), rex::hid::PadDeviceID{1ull << 62}},
#ifdef FABLE2_REMOTE_CONTROL
      // Remote (AI) pad: driven over localhost TCP by an external harness
      // (src/input/remote_control_server.h). OR-merges with the pads above; not
      // gated on window focus. Debug builds only.
      {remote_state_.get(), &remote_pad_enabled_},
#endif  // FABLE2_REMOTE_CONTROL
  }};

  // The input driver opens the SDK's sdl3 driver itself, for the real pads.
  void OnModules(std::vector<std::string>& modules) override { modules.push_back("rexhid-sdl3"); }
  void OnRegisterModules(std::vector<rex::IModule*>& modules) override {
    modules.push_back(&input_module_);
  }

  // The SDK's systems run and the window is open; the title is not loaded yet.
  // An error stops the start, see FatalExitAfterDialog.
  rex::Result<void> OnInit() override {
    REX_TRY_VOID(OnPathsReady());
    OnPostInitLogging();
    OnPreSetup();
    OnConfigureFonts(&GetUI().GetFonts());
    OnCreateDialogs();
    OnPostSetup();
    return OnLoadXexImage();
  }

  // Emulate the Xbox 360 Xenos GPU. The SDK's drivers are staged next to the exe:
  //   rexgpu-xenos-d3d12  -> D3D12 (Windows only, the default there)
  //   rexgpu-xenos-vulkan -> Vulkan
  // The renderer comes from the gpu_plugin setting (fable_2.toml; the
  // launcher's Renderer dropdown writes it) or from --gpu_plugin at launch:
  //   xenos            D3D12 on Windows (default), Vulkan on Linux
  //   xenos-vulkan     Vulkan (Windows)
  // BindLegacySettings (fable2_engine_settings.h) passes it on to gpu.driver.
  void OnPreSetup() {
    if (fable2::config::Get().preload_game_data) {
      fable2::StartDataPreload(game_data_root());
    }
    // The title bar names the renderer the window actually runs with
    // (docs/feature/title_bar_renderer_fps/).
    fable2::branding::RendererName() = GetGraphics().GetDriverName() == "d3d12" ? "D3D12" : "Vulkan";

    LogCoopState();

    // Keyboard keycap prompts (src/gui/prompt_textures.h) and the pub games'
    // movies with keycap prompts, the mouse cursor and the 16:9 fit
    // (src/gui/pubgame_movies.h). Needs the config and game_data_root, must
    // rewrite the GUI banks before the game reads them, and the pub-game files
    // must exist before the manifest heal (OnLoadXexImage) lists them. None of
    // that is needed for ~300 ms, so build it off the startup critical path
    // and join at the first consumer (OnConfigureFonts / OnLoadXexImage).
    gui_build_ = std::async(std::launch::async, [this] {
      fable2::keycap::Instance().SetTextures(fable2::gui::BuildPromptTextures(
          game_data_root(), fable2::config::Get().keyboard_gamepad_map,
          fable2::config::Get().mouse_look));
      fable2::pubgame::BuildMovies(game_data_root(), fable2::config::Get().keyboard_gamepad_map,
                                   fable2::config::Get().pubgame_key_map,
                                   fable2::config::Get().mouse_look,
                                   fable2::config::Get().pubgame_mouse_cursor);
    });
  }

  void OnPostSetup() {
    fable2::branding::Apply(GetUI());
    // Swap the title when the guest language is detected during a menu rebuild.
    // The guest reports its locale on the guest thread; the window call itself
    // is marshalled to the UI thread, the same pattern as the quit handler.
    fable2::branding::SetTitleRefreshCallback([this](const std::string& locale) {
      GetUI().PostTask([this, locale] {
        fable2::branding::ApplyTitle(locale);
        // The photo mode dialog caches every localized string at construction
        // (see PhotoModeDialog), so re-resolve it too.
        if (photo_dialog_) photo_dialog_->RefreshLocales();
      });
    });
    // The title bar's live fps meter (docs/feature/title_bar_renderer_fps/):
    // a background thread samples the guest's frame rate once a second
    // (fable2_title_bar.h) and asks for the title to be rebuilt; the rebuild
    // marshals onto the UI thread, the same pattern as the locale swap above. Stop() joins it in OnShutdown.
    fable2::titlebar::Start([this] {
      GetUI().PostTask([] { fable2::branding::ApplyTitle(fable2::menu::LastGuestLocale()); });
    });
    // The performance session log ([perf] session_log,
    // docs/feature/performance_settings/): it reads the SDK's frame recorder,
    // which ConfigureEngine (fable2_engine_settings.h) switched on. Stop() in
    // OnShutdown finishes the session's files.
    if (fable2::config::Get().session_log) {
      fable2::perfsession::Options options;
      options.exe_dir = rex::platform::GetExecutableFolder();
      options.data_root = fable2::dataroot::Resolve(options.exe_dir);
      options.keep = fable2::config::Get().session_keep;
      fable2::perfsession::Start(std::move(options));
    }
    // The same path as the close button, so a Hardcore hero saves first.
    fable2::menu::SetQuitHandler([this] {
      GetUI().PostTask([this] {
        if (OnCloseRequested()) RequestShutdown();
      });
    });
    // Hardcore saving (docs/feature/difficulty_settings/ technical.md 23): a held window
    // close is finished from the UI thread once the save and quit are done.
    fable2::difficulty::SetCloseWindow([this] {
      GetUI().PostTask([this] {
        if (OnCloseRequested()) RequestShutdown();
      });
    });
    // Direct mouse aim's up/down sensitivity follows the window's aspect
    // (src/input/mouse_aim.h).
    fable2::mouseaim::AspectSource().store(&fable2::fitwindow::CurrentAspect);
    // Screenshots (photo mode, `shot`, the remote server) get the shape the
    // player sees, not the squeezed 16:9 output (src/diagnostics/fable2_frame_capture.h).
    fable2::framecapture::DisplayAspectSource().store(&fable2::fitwindow::CurrentAspect);
    // The wheel target hop of direct mouse aim (src/input/mouse_wheel_listener.h).
    wheel_guard_ = fable2::mouseaim::InstallWheelListener(GetUI());
    // Locked mouse motion follows the system's pointer speed and acceleration, like the cursor.
    SDL_SetHint(SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE, "1");
    // Host keys and mouse buttons for the keyboard gamepad (src/input/host_keys.h).
    keys_guard_ = fable2::hostkeys::InstallListener(GetUI());
  }

  void StartAllocWatch(rex::kernel::TitleRuntime& title) {
    // Background monitor for the table-zeroing / init-ordering bug. Runs on a
    // SEPARATE OS thread with hardcoded stable addresses (no recompiled probe
    // dependency), so it does not perturb the recompiled hot path that the
    // race depends on. It samples the allocator table continuously from t=0
    // and distinguishes:
    //   (A) table valid then zeroed  -> "HEAD WENT NULL" after "FIRST VALID"
    //   (B) never valid (consumer first) -> only "null" ever, no "FIRST VALID"
    if (fable2::allocwatch::Enabled()) alloc_watch_ = std::jthread([base = reinterpret_cast<uintptr_t>(title.GetMembase().GetBase())](std::stop_token stop) {
      using namespace fable2::allocwatch;
      auto t0 = std::chrono::steady_clock::now();
      auto ms = [&] { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count(); };
      // The guest arena is commit-on-fault; a page may be uncommitted when we
      // sample early. Use VirtualQuery to only read committed pages, so an
      // early sample is skipped instead of faulting the monitor thread.
      // (Linux/Android: the analogue is a /proc/self/maps scan; PROT_NONE
      // arena pages show up in maps but are not safe to read, so require
      // r+w permissions, refreshed periodically.)
      auto committed = [](const volatile void* p) {
#ifdef _WIN32
        MEMORY_BASIC_INFORMATION mbi{};
        if (::VirtualQuery(const_cast<void*>(const_cast<const void*>(p)), &mbi, sizeof(mbi)) == 0) return false;
        return mbi.State == MEM_COMMIT &&
               (mbi.Protect & (PAGE_READWRITE | PAGE_READONLY | PAGE_WRITECOPY)) != 0;
#else
        static std::vector<std::pair<uintptr_t, uintptr_t>> rw_ranges;
        static std::chrono::steady_clock::time_point last_refresh{};
        auto now = std::chrono::steady_clock::now();
        if (now - last_refresh > std::chrono::milliseconds(500)) {
          last_refresh = now;
          rw_ranges.clear();
          std::ifstream maps("/proc/self/maps");
          std::string line;
          while (std::getline(maps, line)) {
            uintptr_t lo = 0, hi = 0;
            char dash = 0;
            std::istringstream iss(line);
            if (!(iss >> std::hex >> lo >> dash >> hi)) continue;
            std::string perms;
            iss >> perms;
            if (perms.find('r') != std::string::npos &&
                perms.find('w') != std::string::npos) {
              rw_ranges.emplace_back(lo, hi);
            }
          }
        }
        const auto a = reinterpret_cast<uintptr_t>(p);
        for (const auto& r : rw_ranges) {
          if (a >= r.first && a < r.second) return true;
        }
        return false;
#endif
      };
      auto safe_sample = [&](uint32_t& tbl, uint32_t& flag, uint32_t& head) -> bool {
        tbl = flag = head = 0;
        if (!committed(GuestPtr(base, kTablePtrGuest))) return false;
        tbl = *GuestPtr(base, kTablePtrGuest);
        flag = *GuestByte(base, kFlagGuestAddr);
        if (tbl != 0) {
          if (!committed(GuestPtr(base, tbl + 12))) return false;
          head = *GuestPtr(base, tbl + 12);
        }
        return true;
      };
      bool first_valid = false;
      bool ever_valid = false;
      int null_samples = 0;
      while (!stop.stop_requested()) {
        uint32_t tbl, flag, head;
        if (!safe_sample(tbl, flag, head)) {
          std::this_thread::sleep_for(std::chrono::milliseconds(5));
          continue;  // page not committed yet
        }
        if (tbl != 0 && head != 0 && !first_valid) {
          first_valid = true; ever_valid = true;
          REXSYS_ERROR("[alloc-watch] FIRST VALID head: t={}ms tbl@83496BD4=0x{:08X} head=0x{:08X} flag=0x{:02X}",
                       ms(), tbl, head, flag);
        }
        if (tbl != 0 && head != 0) ever_valid = true;
        // Log the transition valid->null (the zeroing) with full context.
        static uint32_t s_prev_head = 0;
        static bool s_have_prev = false;
        if (tbl != 0) {
          if (s_have_prev && s_prev_head != 0 && head == 0) {
            uint32_t ev = null_samples++;
            if (ev < 6) {
              REXSYS_ERROR("[alloc-watch] HEAD WENT NULL: t={}ms tbl=0x{:08X} prevHead=0x{:08X} flag=0x{:02X} ever_valid={} ; dump:",
                           ms(), tbl, s_prev_head, flag, ever_valid);
              for (int o = 0; o < 20; o += 4)
                REXSYS_ERROR("[alloc-watch]   table+{:2d}=0x{:08X}", o, uint32_t(*GuestPtr(base, tbl + o)));
              for (uint32_t a = 0x83496BC0; a < 0x83496BF0; a += 4)
                REXSYS_ERROR("[alloc-watch]   0x{:08X}=0x{:08X}", a, uint32_t(*GuestPtr(base, a)));
            }
          }
          s_prev_head = head; s_have_prev = true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
      }
    });
  }

  // The logs go in the one data folder too (fable2_data_root.h), so the newest
  // one RecompLauncher attaches to a crash report is the run that just ended,
  // and an update never replaces the folder they are written to. Unset
  // RECOMPLAUNCHER_DATA this is the SDK's own default: <exe>/logs.
  void OnConfigureLogging() {
    fable2::SetTitleDefault("app.log_root", rex::string::PathToUTF8(
        fable2::dataroot::Resolve(rex::platform::GetExecutableFolder()) / "logs"));
  }

  // Load the recomp's own user config (fable2_config.toml) in the one data
  // folder, creating it with defaults on first launch. The SDK opens its log
  // file later and starts it with the lines written here, so load/create/parse
  // problems land in logs/ too (see
  // src/core/fable2_config.h). Plain settings are read via fable2::config::Get();
  // settings that back a cvar are seeded into it below so the console/overlay
  // keep working.
  rex::Result<void> OnConfigure(rex::SettingsRegistry& settings) override {
    // This describes the linked build, not a guarantee about DLLs replaced later.
    REXSYS_INFO("[native-build] configuration={} linked_sdk={}",
                FABLE2_NATIVE_CONFIGURATION, FABLE2_NATIVE_SDK);
    OnConfigurePaths();
    OnConfigureLogging();
    fable2::console::AddOverlayCommand();
    REX_TRY_VOID(settings.Register(fable2::Settings()));
    fable2::AddOldNames();
    legacy_settings_ = fable2::BindLegacySettings();
    // The one data folder (see fable2_data_root.h): RecompLauncher's {data}
    // when it started the game, the exe's own folder otherwise.
    const std::filesystem::path data_dir =
        fable2::dataroot::Resolve(rex::platform::GetExecutableFolder());
    fable2::config::Load(data_dir / "fable2_config.toml");
    REXSYS_INFO("[photo-mode] {} (enabled={}, toggle key {})", fable2::photomode::kBuildTag,
                fable2::config::Get().photo_mode_enabled,
                fable2::config::Get().photo_mode_toggle_key);
    {
      // Controller shortcut (Guide by default), changeable from the menu.
      namespace pm = fable2::photomode;
      const std::string& combo = fable2::config::Get().photo_mode_gamepad_toggle;
      uint16_t mask = pm::kPadGuide;
      if (!pm::ParsePadCombo(combo, mask)) {
        REXSYS_WARN("[photo-mode] gamepad_toggle \"{}\" not understood; using Guide", combo);
        mask = pm::kPadGuide;
      }
      pm::pad_toggle_mask().store(mask);
      pm::pad_toggle_saver() = [](const std::string& c) { fable2::config::SavePhotoModeGamepadToggle(c); };
      REXSYS_INFO("[photo-mode] controller shortcut: {}", pm::PadComboName(mask));
    }
    // Seed cvars from the config, at the title layer, so higher-priority sources --
    // fable_2.toml (kFile), REX_* env vars (kEnvironment), and the command
    // line (kCommandLine) -- keep winning over the recomp config. The F3
    // console can still change the value live afterwards (the driver
    // hot-reloads on text change, see src/input/keyboard_gamepad.h).
    const auto seed_cvar = [&settings](std::string_view cvar, std::string_view value) {
      if (!settings.SetText(rex::SettingLayer::kTitle, "fable2." + std::string(cvar), value)) {
        REXSYS_WARN(
            "[fable2-config] cvar {} rejected config value '{}'; keeping "
            "built-in default",
            cvar, value);
        return;
      }
      REXSYS_INFO("[fable2-config] seeded cvar {} from fable2_config.toml",
                  cvar);
    };
    const fable2::config::Values& cfg = fable2::config::Get();
    seed_cvar("keyboard_gamepad_map", cfg.keyboard_gamepad_map);
    seed_cvar("keyboard_gamepad_map_p2", cfg.keyboard_gamepad_map_p2);
    seed_cvar("device_assignment", cfg.device_assignment);
    // Co-op itself is not a cvar: enable_coop is read from the config, before the
    // console exists, and coop_join_in_game_only only means anything alongside
    // it. A knob that looks live but is not would be worse than none, so they
    // stay plain config keys and LogCoopState() reports what they resolved to.
    seed_cvar("mouse_look", cfg.mouse_look ? "true" : "false");
    seed_cvar("mouse_look_scale", std::to_string(cfg.mouse_look_scale));
    seed_cvar("mouse_look_smoothing", cfg.mouse_look_smoothing ? "true" : "false");
    seed_cvar("mouse_look_window_ms", std::to_string(cfg.mouse_look_window_ms));
    seed_cvar("mouse_look_diag", cfg.mouse_look_diag ? "true" : "false");
    seed_cvar("pubgame_mouse_cursor", cfg.pubgame_mouse_cursor ? "true" : "false");
    seed_cvar("pubgame_key_map", cfg.pubgame_key_map);
    seed_cvar("mouse_look_mode", cfg.mouse_look_mode);
    seed_cvar("mouse_look_sens_x", std::to_string(cfg.mouse_look_sens_x));
    seed_cvar("mouse_look_sens_y", std::to_string(cfg.mouse_look_sens_y));
    seed_cvar("mouse_look_invert_y", cfg.mouse_look_invert_y ? "true" : "false");
    seed_cvar("mouse_look_direct_smoothing", std::to_string(cfg.mouse_look_direct_smoothing));
    // disable_msaa lives in fable2_config.toml ([patches], also written by the
    // launcher), unlike the settings above: the F4 settings menu saves only
    // to fable_2.toml, and a value it saved once would hide later launcher
    // changes. So the setting is never saved there and its old name is ignored
    // (AddOldNames; --fable2.disable_msaa and REX_FABLE2_DISABLE_MSAA still win),
    // and a change in the menu is written back to fable2_config.toml
    // (OnPostInitLogging).
    fable2::SetTitleDefault("fable2.disable_msaa", cfg.disable_msaa ? "true" : "false");
    seed_cvar("mouse_aim_mode", cfg.mouse_aim_mode);
    seed_cvar("mouse_aim_input", cfg.mouse_aim_input);
    seed_cvar("mouse_aim_sens", std::to_string(cfg.mouse_aim_sens));
    seed_cvar("mouse_aim_y_ratio", std::to_string(cfg.mouse_aim_y_ratio));
    seed_cvar("mouse_aim_invert_y", cfg.mouse_aim_invert_y ? "true" : "false");
    seed_cvar("mouse_aim_scale", std::to_string(cfg.mouse_aim_scale));
    // invert_camera / invert_aim also live in fable2_config.toml and change in the game
    // (Options > Controls), so they work like disable_msaa above.
    fable2::SetTitleDefault("fable2.invert_camera", cfg.invert_camera);
    fable2::SetTitleDefault("fable2.invert_aim", cfg.invert_aim);
    // What the game needs in the SDK, the GPU driver's settings included.
    fable2::ConfigureEngine(cfg);
    // Before the SDK's systems start their threads, so they all inherit the mask.
    if (fable2::config::Get().prefer_performance_cores) {
      fable2::ApplyPerformanceCoreAffinity();
    }
    return {};
  }

  void OnPostInitLogging() {
    // Before anything mounts the game folder; see SyncRecompScripts.
    SyncRecompScripts();
    // XLanguage profile default; config, environment and CLI still win.
    // Check() shares the verified-hash marker with OnLoadXexImage, so the
    // 21 MB hash pass runs at most once per changed default.xex.
    const auto profile =
        fable2::xexverify::Check(game_data_root() / "default.xex", XexHashMarker());
    if (fable2::xexverify::IsAcceptedHash(profile.actual_hash)) {
      const auto* version = fable2::versions::Find(profile.actual_hash);
      fable2::SetTitleDefault("kernel.user_language", std::to_string(version->language));
      REXSYS_INFO("[build-profile] detected {}", version->name);
    }
    // Registered after the command line and the environment have been read, so
    // that only a change in the menu or the console is written.
    disable_msaa_guard_ = fable2::Settings().disable_msaa.OnChange(
        [](const bool& disable) { fable2::config::SaveDisableMsaa(disable); });
    {
      namespace li = fable2::lookinvert;
      const auto link = [this](rex::Setting<std::string>& setting, std::atomic<li::Axes>& live,
                               bool (*save)(const std::string&)) {
        live.store(li::Parse(setting.Get()).value_or(li::Axes::kGame));
        // The console changes settings on a game thread, so the file is always written from the UI
        // thread.
        return setting.OnChange([this, &live, save](const std::string& text) {
          const auto axes = li::Parse(text);
          if (!axes) return;
          live.store(*axes);
          if (GetUI().IsUIThread()) {
            save(li::Name(*axes));  // a task posted while the window closes is dropped
          } else {
            GetUI().PostTask([save, axes] { save(li::Name(*axes)); });
          }
        });
      };
      invert_camera_guard_ = link(fable2::Settings().invert_camera, li::Camera(),
                                  &fable2::config::SaveInvertCamera);
      invert_aim_guard_ = link(fable2::Settings().invert_aim, li::Aim(),
                               &fable2::config::SaveInvertAim);
      // Accept on Options > Controls runs on a game thread; the file is written from here.
      li::SetSaver([this](li::Settings chosen) {
        GetUI().PostTask([chosen] {
          fable2::SetSetting("invert_camera", li::Name(chosen.camera));
          fable2::SetSetting("invert_aim", li::Name(chosen.aim));
        });
      });
    }
    fable2::bench::open_at_main_menu = fable2::Settings().benchmark.Get();

#ifdef FABLE2_REMOTE_CONTROL
    // Start the remote control server (AI input channel; debug-only, no
    // config knobs - always on with ControlServer::Config defaults: 127.0.0.1:
    // 8791, no auth). Debug builds only (FABLE2_REMOTE_CONTROL); Release
    // builds never open the port.
    if (!remote_server_.Start({})) {
      REXSYS_WARN(
          "[fable2-config] remote control server could not start; remote "
          "input disabled (see logs/)");
    }

    // The `console` command runs f2 console lines through the console's own
    // queue (so Lua still runs on the world thread) and returns their replies.
    remote_server_.SetConsoleRunner(
        [](const std::string& text, int64_t timeout_ms, const std::function<bool()>& keep_waiting) {
          auto r = fable2::console::run_remote(text, std::chrono::milliseconds(timeout_ms), keep_waiting);
          return fable2::remote::ConsoleReply{r.finished, r.dropped, r.truncated, std::move(r.lines)};
        });

    // Observe remote A-presses (the state machine's input transition). The
    // press is brief, so latch its timestamp here (on the server thread) and
    // compare against it in the 1-second classifier sample.
    remote_state_->SetOnPublish([](const fable2::remote::InputSnapshot& s) {
      if ((s.buttons & 0x1000u) != 0)  // X_INPUT_GAMEPAD_A
        fable2::stateprobe::record_a_press(fable2::stateprobe::t_ms());
    });
    // Start the 1-second game-state classifier (feeds the remote `state`
    // command + the [state] in-game log). The state is always tracked in
    // debug builds.
    fable2::stateprobe::start();
#endif  // FABLE2_REMOTE_CONTROL
  }

  // With the game files in another folder (--game_data_root), copies the
  // recomp Lua scripts there: they ship next to the executable, but the guest
  // loads them from the game folder (see src/core/recomp_scripts.h).
  //
  // Call it from OnPostInitLogging and nowhere later. The runtime lists the
  // game folder once, when it mounts it (after this hook, in
  // LaunchTitle), and the guest cannot open a file that appears after
  // that: copied any later, the scripts only work from the next start.
  void SyncRecompScripts() {
    const std::filesystem::path loaded = game_data_root() / "data" / "scripts" / "recomp";
    const fable2::recompscripts::SyncResult scripts =
        fable2::recompscripts::Sync(rex::platform::GetExecutableFolder(), game_data_root());
    if (scripts.source_missing) {
      REXSYS_WARN("[recomp-scripts] no data/scripts/recomp folder next to the executable; F5, "
                  "the console and the direct mouse camera need the scripts in {}",
                  loaded.string());
    }
    if (scripts.copied > 0) {
      REXSYS_INFO("[recomp-scripts] copied {} script(s) to {}", scripts.copied, loaded.string());
    }
    for (const std::string& name : scripts.failed) {
      REXSYS_ERROR("[recomp-scripts] could not copy {} to {}; features that run it will not work",
                   name, loaded.string());
    }
  }

  void OnShutdown() override {
    // Stop the title-bar fps sampler first: its refresh only posts to the UI
    // thread (fire-and-forget), so the join cannot deadlock against it.
    fable2::titlebar::Stop();
    // Finish the performance session's files (summary, "complete": true).
    fable2::perfsession::Stop();
    // Captures still running use the SDK's graphics system.
    fable2::photomode::JoinScreenshots();
    fable2::bench::Join();
    fable2::console::JoinShot();
    // The listeners and the panels leave the SDK's UI system, which it
    // destroys right after this hook.
    keys_guard_.Reset();
    wheel_guard_.Reset();
    photo_dialog_guard_.Reset();
    difficulty_dialog_guard_.Reset();
    bench_dialog_guard_.Reset();
#ifdef _WIN32
    perf_panel_guard_.Reset();
#endif
    photo_dialog_.reset();
    difficulty_dialog_.reset();
    bench_dialog_.reset();
#ifdef FABLE2_REMOTE_CONTROL
    // Stop the state classifier thread, then the remote control server
    // threads, before anything else tears down.
    fable2::stateprobe::stop();
    remote_server_.Stop();
#endif  // FABLE2_REMOTE_CONTROL
  }

  // Hardcore saving: on a hero with saving locked, the close waits for a Save and Quit
  // (src/core/hotfunc/difficulty/Difficulty.cpp, technical.md 23).
  bool OnCloseRequested() override { return fable2::difficulty::OnWindowCloseRequested(); }

  // Apply the game patches (see src/core/fable2_patches.h) once the SDK has
  // decrypted default.xex into the guest arena, before the module launches.
  // Each patch is switched on by a [patches] key in fable2_config.toml
  // (loaded earlier, in OnConfigure).
  rex::Result<void> OnTitleLaunch(rex::kernel::TitleRuntime& title) override {
    fable2::patches::ApplyAll(title, kPPCImageConfig);
    // [patches] shadow_*_bias (docs/feature/shadow_quality/).
    fable2::patches::ApplySunShadowBias(title.GetGuestMemory());
    // Lets the direct-mouse-look hook (src/core/fable2_hooks.cpp) translate the
    // camera object's guest address to a host pointer.
    fable2::mouselook::set_memory(title.GetMembase().GetBase());
    fable2::keycap::Instance().Init(title);
    // Render at the window's aspect ratio (src/core/fable2_fit_window.h).
    fable2::fitwindow::Install();
    StartAllocWatch(title);
    return {};
  }

  // Guest memory goes away after this.
  void OnTitleUnload(rex::kernel::TitleRuntime&) override {
    alloc_watch_ = {};  // stops and joins the thread, which reads guest memory
    fable2::mouselook::set_memory(nullptr);
    fable2::keycap::Instance().Stop();
    fable2::fitwindow::Uninstall();
  }

  // The hooks keep state that only a new process resets, so the SDK's prompt to
  // restart the title is not offered: the program ends with it.
  void OnTitleExit(rex::kernel::TitleExitReason reason) override {
    const bool normal = reason == rex::kernel::TitleExitReason::kNormalExit ||
                        reason == rex::kernel::TitleExitReason::kHardExit;
    rex::app::RequestShutdown(normal ? 0 : 1);
  }

  // Startup integrity check: this build was recompiled against a specific
  // default.xex, so verify its SHA-256 before the runtime loads it (see
  // src/core/xex_verify.h). A previously verified file is skipped via the
  // cache/default.xex.sha256 marker; a mismatch aborts with a dialog that
  // shows how to check the hash yourself.
  // The startup error paths (missing/wrong content) end here. The SDK shows the
  // message box, shuts the runtime down and exits once OnInit returns the error,
  // but it does not call OnShutdown then. Do that first: exiting would
  // otherwise run the static destructors while the threads started in OnInit
  // (the title-bar sampler) are still running.
  [[nodiscard]] rex::Result<void> FatalExitAfterDialog(std::string msg) {
    OnShutdown();
    return rex::Err(rex::ErrorCategory::kConfig, std::move(msg));
  }

  rex::Result<void> OnLoadXexImage() {
    // The pub-game movie files must exist before the manifest heal lists them.
    if (gui_build_.valid()) gui_build_.wait();
    // The keycap prompts replace the texture bank the game reads.
    std::vector<rex::filesystem::MountSource> overlays;
    if (auto bank = fable2::keycap::MakeBankOverlay(game_data_root())) {
      overlays.emplace_back().provider = std::move(bank);
    }
    // The menu fonts drawn for the internal resolution replace the game's.
    if (!sharp_fonts_.empty()) overlays.emplace_back().path = sharp_fonts_;
    if (!overlays.empty()) {
      if (auto set = GetTitleRuntime().SetVFSOverlays(std::move(overlays)); !set) {
        return FatalExitAfterDialog(set.error().message);
      }
    }
    // Self-heal the guest VFS index before the title runs: the game indexes
    // all of data/ from data/dir.manifest, and a missing entry means the
    // guest sees null (crashes at startup). Content migrated with an
    // mtime-respecting copy can leave a stale/truncated manifest in place;
    // this appends any file that is on disk but unlisted. Idempotent.
    // This also lists the recomp Lua scripts that SyncRecompScripts copied
    // into a separate game folder earlier in start-up.
    fable2::manifestheal::EnsureComplete(game_data_root());
    fable2::console::set_root(game_data_root());
    // Photo mode's pose cards run console lines (`pose`).
    fable2::photomode::game_command() = [](const std::string& line) { fable2::console::enqueue_text(line); };
    fable2::photomode::game_command_ready() = [] { return fable2::console::S().pump_ready.load(); };
    fable2::photomode::world_thread_hook() = [](PPCContext& c, uint8_t* b) {
      fable2::console::service_world_thread(c, b);
      // The difficulty chosen on the New Game cards or with F8 (no RunScript).
      fable2::difficulty::OnWorldUpdate(c, b);
    };
    fable2::photomode::game_command_busy() = [] {
      auto& c = fable2::console::S();
      bool queued;
      {
        std::lock_guard<std::mutex> lock(c.qmu);
        queued = !c.queue.empty();
      }
      return queued || c.lua_wait || !c.lua_pending.empty();
    };

    const std::filesystem::path xex = game_data_root() / "default.xex";
    const std::filesystem::path marker = XexHashMarker();

    // --skipHash (setting, see fable2_settings.h): compute and log the default.xex hash,
    // but do not let a mismatch (or an unreadable file) block the launch.
    const bool skip_hash = fable2::Settings().skipHash.Get();
    if (skip_hash) {
      REXSYS_INFO("[xex-verify] --skipHash is set: the default.xex hash will be "
                  "logged but NOT enforced (a mismatch will not block the launch)");
    }

    REXSYS_INFO("[xex-verify] {}", xex.string());
    REXSYS_INFO("[xex-verify] accepted SHA-256: {}", fable2::xexverify::kExpectedHashes);
    const auto r = fable2::xexverify::Check(xex, marker);
    switch (r.result) {
      case fable2::xexverify::Result::VerifiedCached:
        REXSYS_INFO("[xex-verify] actual SHA-256: {} (verified on a previous start; "
                    "size/mtime unchanged, hash pass skipped)",
                    r.actual_hash);
        break;
      case fable2::xexverify::Result::VerifiedFresh:
        REXSYS_INFO("[xex-verify] actual SHA-256: {} (MATCH; recorded in {} so "
                    "future starts skip the check)",
                    r.actual_hash, marker.string());
        break;
      case fable2::xexverify::Result::Mismatch: {
        if (skip_hash) {
          REXSYS_INFO("[xex-verify] actual SHA-256: {} (MISMATCH vs expected {}; "
                      "not enforced because --skipHash is set)",
                      r.actual_hash, fable2::xexverify::kExpectedHashes);
          break;
        }
        REXSYS_ERROR("[xex-verify] actual SHA-256: {}", r.actual_hash);
        REXSYS_ERROR("[xex-verify] expected SHA-256: {} (MISMATCH)",
                     fable2::xexverify::kExpectedHashes);
        const std::string msg = fable2::menu::ResolveGameTextF(
            "Game_ErrorDialog_HashMismatch", fable2::menu::LastGuestLocale(),
            {xex.string(), r.actual_hash, fable2::xexverify::kExpectedHashes,
             xex.string(), xex.string()});
        REXSYS_ERROR("[xex-verify] {}", msg);
        return FatalExitAfterDialog(msg);
      }
      case fable2::xexverify::Result::ReadFailed:
      default:
        if (skip_hash) {
          REXSYS_WARN("[xex-verify] could not hash {} (not enforced because "
                      "--skipHash is set)",
                      xex.string());
          break;
        }
        REXSYS_ERROR("[xex-verify] could not hash {}; refusing to load unverified content", xex.string());
        return FatalExitAfterDialog(
            fable2::menu::ResolveGameTextNarrow(
                "Game_ErrorDialog_HashReadFailed", fable2::menu::LastGuestLocale()));
    }
    const auto root = game_data_root();
    // The content-compatibility gate depends on the XEX hash identifying a
    // known version, so it is also bypassed by --skipHash.
    if (!skip_hash && !fable2::xexverify::HasCompatibleContent(root, r.actual_hash)) {
      REXSYS_ERROR("[build-profile] incomplete or mixed GOTY content: {}", root.string());
      return FatalExitAfterDialog(
          fable2::menu::ResolveGameTextNarrow(
              "Game_ErrorDialog_IncompleteContent", fable2::menu::LastGuestLocale()));
    }
    return {};
  }

  // Self-contained layout: everything lives next to the executable.
  //   <exe>/               <- content root (default.xex, data/, nxeart/,
  //                           $SystemUpdate/; staged next to the exe by the
  //                           build, see CMakeLists.txt)
  //   <exe>/saves/         <- user data: save files, settings, profiles
  //   <exe>/cache/         <- runtime caches (shader cache, etc.)
  //   <exe>/fable_2.toml   <- cvar config (SDK default)
  //   <exe>/logs/          <- game logs (SDK default)
  // The content root is the exe's own directory ONLY (no ancestor walk), so
  // the whole build folder is portable as-is: copy it anywhere and it runs.
  // Override the content location with --game_data_root=<path>.
  void OnConfigurePaths() {
    // Parse locales.txt once, here, in the earliest host-context hook
    // (OnConfigure runs before OnPreSetup and before the runtime starts,
    // and before every dialog that can fire at startup). Every
    // ResolveGameText*() call after this is a pure in-memory lookup, safe on
    // guest threads.
    fable2::menu::InitializeGameLocales();
    const std::filesystem::path exe_dir =
        rex::platform::GetExecutableFolder();

    std::filesystem::path game_root = exe_dir;
    if (!std::filesystem::is_regular_file(exe_dir / "default.xex") &&
        std::filesystem::is_regular_file(
            fable2::dataroot::Resolve(exe_dir) / "game" / "default.xex")) {
      // RecompLauncher's layout (issue #244): its setup step copies the game's
      // files into {data}/game, and the launcher passes that folder as
      // --game_data_root. This is the same place, for the player who skipped
      // Easy Setup and so starts fable_2.exe with no arguments. The exe's own
      // folder still wins when it has content (the self-contained layout).
      game_root = fable2::dataroot::Resolve(exe_dir) / "game";
    }
    fable2::SetTitleDefault("title.game_root", rex::string::PathToUTF8(game_root));

    // Keep saves and caches in the one data folder: RecompLauncher's {data}
    // when it started the game (RECOMPLAUNCHER_DATA, see fable2_data_root.h),
    // the exe's own folder otherwise (self-contained). The SDK's default user
    // dir is another folder, <exe>/user, where existing saves would not be found.
    const std::filesystem::path data_dir = fable2::dataroot::Resolve(exe_dir);
    std::error_code ec;
    const std::filesystem::path user_data_root = data_dir / "saves";
    std::filesystem::create_directories(user_data_root, ec);
    fable2::SetTitleDefault("app.user_root", rex::string::PathToUTF8(user_data_root));
    const std::filesystem::path cache_root = data_dir / "cache";
    std::filesystem::create_directories(cache_root, ec);
    fable2::SetTitleDefault("app.cache_root", rex::string::PathToUTF8(cache_root));

    // The SDK's cvar config (fable_2.toml, written by the F4 settings menu and
    // by the launcher) is the player's own file too, so it follows the same
    // rule. Same name as the SDK's own default when RECOMPLAUNCHER_DATA is
    // unset, so nothing changes for a player who runs the game by hand.
    fable2::SetTitleDefault("app.config_file", rex::string::PathToUTF8(data_dir / "fable_2.toml"));
  }

  // The rest of the path set-up, first thing in OnInit: only then has the SDK
  // read fable_2.toml and the command line, which can move the folders set above.
  rex::Result<void> OnPathsReady() {
    fable2::difficulty::SetSaveRoot(REX_PATHS().user_root.Get());  // the slot labels

    if (!std::filesystem::is_regular_file(game_data_root() / "default.xex")) {
      // The SDK's own error for a missing game is cryptic; in this
      // self-contained layout the real problem is the missing content,
      // so say that and stop before the SDK's dialog can show.
      const std::string msg = fable2::menu::ResolveGameTextF(
          "Game_ErrorDialog_MissingXex", fable2::menu::LastGuestLocale(),
          {game_data_root().string()});
      return FatalExitAfterDialog(msg);
    }

    // The game content itself must actually be present too (covers both the
    // exe-dir default and a --game_data_root override): without data/ the
    // guest fails deep inside content loading with cryptic errors, so fail
    // fast with the real problem.
    if (!std::filesystem::is_directory(game_data_root() / "data")) {
      const std::string msg = fable2::menu::ResolveGameTextF(
          "Game_ErrorDialog_MissingDataFolder", fable2::menu::LastGuestLocale(),
          {game_data_root().string()});
      return FatalExitAfterDialog(msg);
    }

    // Mount the $SystemUpdate folder (inside the content root) as update:\
    // so VdSetGraphicsInterruptCallback-era update partition lookups resolve
    // instead of failing with "device not found".
    auto update_dir = game_data_root() / "$SystemUpdate";
    if (std::filesystem::is_directory(update_dir)) {
      fable2::SetTitleDefault("title.update_root", rex::string::PathToUTF8(update_dir));
    }
    return {};
  }
  std::filesystem::path XexHashMarker() {
    std::filesystem::path cache = REX_PATHS().cache_root.Get();
    if (cache.empty()) cache = game_data_root() / "cache";
    return cache / "default.xex.sha256";
  }

  // Draws the game's menu fonts again at the internal resolution
  // (src/gui/sharp_menu_fonts.h). Returns the folder that holds them, empty when
  // the game's own are used (1x, or no Maiandra GD on this computer).
  std::filesystem::path PrepareSharpFonts() {
    // The smaller axis: on one drawn smaller than the letters they would look jagged.
    const int scale = std::min(std::atoi(fable2::SettingText("gpu.resolution_scale_x").c_str()),
                               std::atoi(fable2::SettingText("gpu.resolution_scale_y").c_str()));
    if (scale < fable2::sharpfonts::kMinScale) return {};
    const auto typeface = fable2::sharpfonts::FindTypeface(rex::platform::GetExecutableFolder());
    if (typeface.empty()) {
      REXSYS_INFO("[sharp-fonts] MAIAN.TTF (Maiandra GD) not found; the game's 720p fonts stay");
      return {};
    }
    const auto folder = fable2::sharpfonts::Prepare(
        game_data_root(), typeface, XexHashMarker().parent_path() / "menu_fonts", scale);
    if (folder.empty()) {
      REXSYS_WARN("[sharp-fonts] no font could be drawn from {}; the game's 720p fonts stay",
                  rex::string::PathToUTF8(typeface));
      return {};
    }
    REXSYS_INFO("[sharp-fonts] {} from {}", rex::string::PathToUTF8(folder),
                rex::string::PathToUTF8(typeface));
    // Beside the shadow settings that ConfigureEngine may have put there.
    constexpr const char* kOverrides = "gpu.xenos.pixel_shader_constant_overrides";
    fable2::SetTitleDefault(kOverrides, fable2::SettingText(kOverrides) + ";" +
                                            fable2::sharpfonts::OutlineOverrides(scale));
    return folder;
  }

  // The game's own menu typeface (large / normal / small) for the photo mode
  // menu, read from the user's game data (data/language/<lang>/fonts/*.bft).
  void OnConfigureFonts(ImFontAtlas* atlas) {
    // The button icons below come from gui_textures.bnk, which the background
    // keycap build may be rewriting. Wait for it before reading.
    if (gui_build_.valid()) gui_build_.wait();
    namespace gf = fable2::gamefont;
    std::vector<std::filesystem::path> roots;
    if (!game_data_root().empty()) roots.push_back(game_data_root());
    roots.push_back(fable2::photomode::menu::PhotosFolder().parent_path());
    sharp_fonts_ = PrepareSharpFonts();
    std::vector<std::filesystem::path> font_roots = roots;
    if (!sharp_fonts_.empty()) font_roots.insert(font_roots.begin(), sharp_fonts_);
    for (int i = 0; i < gf::kSizeCount; ++i) {
      bool ok = false;
      for (const auto& root : font_roots) {
        for (const auto& folder : gf::LanguageFolders(root)) {
          const auto path = folder / "fonts" / gf::kSizeFile[i];
          if (std::filesystem::exists(path) && gf::Load(path, i)) {
            ok = true;
            break;
          }
        }
        if (ok) break;
      }
      if (!ok) REXSYS_WARN("[photo-mode] menu font {} not loaded ({})", gf::kSizeFile[i],
                           gf::font(i).error.empty() ? "not found" : gf::font(i).error);
    }
    const int added = gf::AddAllToAtlas(atlas);
    REXSYS_INFO("[photo-mode] menu fonts: {} of {} loaded (large {} / normal {} / small {} glyphs)", added,
                int(gf::kSizeCount), gf::font(gf::kLarge).glyphs.size(), gf::font(gf::kNormal).glyphs.size(),
                gf::font(gf::kSmall).glyphs.size());
    // The game's controller button icons (data/art/gui/gui_textures.bnk).
    namespace gi = fable2::gameicons;
    int icons = 0;
    std::string icon_log;
    for (const auto& root : roots) {
      icon_log.clear();
      // The pose cards' expression icons come from the same bank.
      std::vector<std::string> pose_icons;
      for (const auto& pose : fable2::photomode::kPoses) pose_icons.push_back(pose.icon);
      pose_icons.push_back(fable2::difficulty::kCardBackTexture);  // the difficulty cards
      icons = gi::Load(root, icon_log, pose_icons);
      if (icons > 0) {
        // The difficulty cards' pictures, from the loading screens and quest pictures.
        gi::LoadPictures(root, fable2::difficulty::CardPictures(), icon_log);
        break;
      }
    }
    const int icons_added = gi::AddAllToAtlas(atlas);
    REXSYS_INFO("[photo-mode] button icons: {} of {} from gui_textures.bnk ({} in atlas){}", icons,
                int(gi::kIconCount), icons_added, icon_log);
  }
  void OnCreateDialogs() {
    // fable2::deadbeef_overlay::register_overlay(GetUI());
    photo_dialog_ = std::make_unique<fable2::photomode::PhotoModeDialog>();
    difficulty_dialog_ = std::make_unique<fable2::difficulty::DifficultyDialog>();
    bench_dialog_ = std::make_unique<fable2::bench::BenchDialog>(game_data_root());
    photo_dialog_guard_ = GetUI().AddDialog(*photo_dialog_);
    difficulty_dialog_guard_ = GetUI().AddDialog(*difficulty_dialog_);
    bench_dialog_guard_ = GetUI().AddDialog(*bench_dialog_);
#ifdef _WIN32
    perf_panel_guard_ = GetUI().AddDialog(perf_panel_);
    fable2::crashlog::Install();  // again, after the SDK set up its own handlers
#endif
  }
};
