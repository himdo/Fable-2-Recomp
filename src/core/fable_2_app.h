// fable_2 - ReXGlue Recompiled Project
//
// Customize your app by overriding virtual hooks from rex::ReXApp.

#pragma once

#include <rex/cvar.h>
#include <rex/filesystem.h>

#include <rex/perf/counter.h>
#include <rex/rex_app.h>
#include <rex/ui/keybinds.h>
#include <rex/system.h>
#include <rex/system/gpu_plugin.h>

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
#include "fable2_address_scan.h"
#include "fable2_config.h"
#include "fable2_cpu_affinity.h"
#include "fable2_data_preload.h"
#include "fable2_data_root.h"
#include "fable2_fit_window.h"
#include "fable2_keycap_swap.h"
#include "fable2_patches.h"
#include "prompt_textures.h"
#include "pubgame_movies.h"
// #include "fable2_deadbeef_overlay.h"
// 30fps-cap instrumentation (writes fps_probe.log next to the exe). Disabled
// now that the cap is lifted via REX_VSYNC=0 (see tools/fable2-uncapped.cmd).
// Re-enable to re-measure the frame pacing:
// #include "fps_probe.h"
#include "keyboard_gamepad.h"
#include "device_routing.h"  // CoopDeviceAssignment (device_assignment cvar routing)
#include "hud_minimap.h"  // hud_minimap
#include "hotfunc/hud/hud_minimap_world.h"  // its enemies
#include "look_invert.h"  // invert_camera / invert_aim
#include "menu_items.h"
#include "game_locales.h"
#include "mouse_wheel_listener.h"
// The console pad (f2 pad) uses the remote-pad driver in every build.
#include "remote_gamepad_driver.h"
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

namespace {
// The `screenshot` command reads the game's rendered frame from the renderer's
// presenter, but rex::ui::Window keeps presenter() protected. Window is a
// non-final polymorphic base with Window as its only/first base, and
// presenter() is a non-virtual inline that merely returns the presenter_
// pointer - so the standard derived-class accessor idiom (reinterpret to a
// first-base-derived type) safely reads the member without touching any
// vtable. This keeps the fix self-contained in the app (no SDK edits).
class WindowPresenterAccessor final : public rex::ui::Window {
 public:
  rex::ui::Presenter* PresenterPtr() const { return presenter(); }
};
rex::ui::Presenter* GetWindowPresenter(rex::ui::Window* w) {
  return w ? reinterpret_cast<const WindowPresenterAccessor*>(w)->PresenterPtr()
           : nullptr;
}
}  // namespace

class Fable2App : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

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
        fable2::ParseAssignment(REXCVAR_GET(device_assignment));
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

  static std::unique_ptr<rex::ui::WindowedApp> Create(
      rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<Fable2App>(new Fable2App(ctx, "fable_2",
        PPCImageConfig));
  }

  // Remote control (AI input channel) - see plans/ai-remote-input-control.md
  // and src/input/remote_control_server.h. The store is shared by the remote pad
  // driver (registered in OnPreSetup) and the command server (started in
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

  // Photo mode settings panel (src/core/photo_mode_dialog.h). Created in
  // OnCreateDialogs, released in OnShutdown (before the SDK drops the drawer).
  std::unique_ptr<fable2::photomode::PhotoModeDialog> photo_dialog_;
  // The difficulty cards (src/core/difficulty_dialog.h), same lifetime.
  std::unique_ptr<fable2::difficulty::DifficultyDialog> difficulty_dialog_;
  std::unique_ptr<fable2::bench::BenchDialog> bench_dialog_;

  // Emulate the Xbox 360 Xenos GPU. Both plugin files staged next to the exe
  // are the same dual-backend build (tools/build_runtime_sdk.cmd):
  //   rexgpu-xenos[d].dll        -> D3D12 on Windows, Vulkan on Linux (default)
  //   rexgpu-xenos-vulkan[d].dll -> the same plugin with Vulkan forced
  // The renderer comes from the gpu_plugin cvar (fable_2.toml, persisted; the
  // launcher's Renderer dropdown writes it) or from --gpu_plugin at launch:
  //   xenos            D3D12 on Windows (default), Vulkan on Linux
  //   xenos-vulkan     Vulkan (Windows)
  void OnPreSetup(rex::RuntimeConfig& config) override {
    // Co-op: switch off the SDK's primary-slot remap, which swaps whichever pad
    // just pressed a button into guest user 0 (xam_input.cpp). That is the right
    // behaviour for single-player -- it is what keeps the main menu from going
    // black when a second pad is plugged in -- but in co-op it fights the
    // per-player routing below, because player 2 pressing a button would steal
    // player 1's user index. Player 2 is instead kept off the front end
    // entirely by coop_join_in_game_only (src/input/coop_gate.h).
    //
    // Read by the runtime DLL through getenv, so it has to be set in the
    // process environment before the input system starts.
    if (fable2::config::Get().enable_coop) {
#ifdef _WIN32
      _putenv("FABLE2_PRIMARY_SLOT_REMAP=0");
#else
      setenv("FABLE2_PRIMARY_SLOT_REMAP", "0", 1);
#endif
    }
    // Before the runtime starts its threads, so they all inherit the mask.
    if (fable2::config::Get().prefer_performance_cores) {
      fable2::ApplyPerformanceCoreAffinity();
    }
    if (fable2::config::Get().preload_game_data) {
      fable2::StartDataPreload(game_data_root());
    }
    std::string plugin = config.gpu_plugin.empty() ? "xenos" : config.gpu_plugin;
    config.gpu_plugin = plugin;
    // The title bar names the renderer the window actually runs with
    // (docs/feature/title_bar_renderer_fps/): the same mapping as the
    // launcher's Renderer dropdown. "xenos-vulkan" is the dual-backend
    // plugin's Vulkan backend; "xenos" is D3D12 on Windows and the
    // Vulkan-only plugin on Linux.
#ifdef _WIN32
    fable2::branding::RendererName() = plugin == "xenos-vulkan" ? "Vulkan" : "D3D12";
#else
    fable2::branding::RendererName() = "Vulkan";  // the Linux SDK has no D3D12
#endif
    if (plugin == "xenos-vulkan") {
      // Load the dual-backend plugin and force the Vulkan backend. It is
      // compiled with both D3D12 and Vulkan; the default "any" would pick
      // D3D12, so pass "vulkan" explicitly to get the VulkanGraphicsSystem.
      config.graphics = rex::system::LoadGpuPlugin("xenos-vulkan", "vulkan");
    }
    // Otherwise leave config.graphics null so ReXApp loads
    // LoadGpuPlugin("xenos") -> the default plugin (D3D12 on Windows,
    // Vulkan on Linux, whose build has no D3D12 at all).

    // Build on top of the default input system (SDL gamepad + NOP) and add a
    // synthetic "keyboard gamepad" driver so host keys/mouse buttons can drive
    // the guest. The mapping is the `keyboard_gamepad_map` cvar (default from
    // fable2_config.toml [input], see fable2_config.h). See
    // src/input/keyboard_gamepad.h.
    config.input_factory = [this](bool tool_mode) ->
        std::unique_ptr<rex::system::IInputSystem> {
      auto system = rex::input::CreateDefaultInputSystem(tool_mode);
      system->AddDriver(
          std::make_unique<fable2::KeyboardGamepadDriver>(system->window(), 0));
      // Console pad (`f2 pad`, src/core/fable2_console.h): the remote-pad
      // driver fed from the console's own store. Always on; idle = no input.
      system->AddDriver(std::make_unique<fable2::remote::GamepadDriver>(
          system->window(), 0, &fable2::console::PadStore(),
          &fable2::console::PadEnabled(), rex::input::DeviceId{1ull << 62}));
#ifdef FABLE2_REMOTE_CONTROL
      // Remote (AI) pad: driven over localhost TCP by an external harness
      // (src/input/remote_control_server.h). OR-merges with the pads above; not
      // gated on window focus. Debug builds only.
      system->AddDriver(std::make_unique<fable2::remote::GamepadDriver>(
          system->window(), 0, remote_state_.get(), &remote_pad_enabled_));
#endif  // FABLE2_REMOTE_CONTROL
      // Co-op: route guest users 0/1 (P1/P2) to whichever device the
      // launcher's device_assignment picked for each, instead of the SDK's
      // default SlotAssignment (every synthetic device -> user 0, physical
      // ordinal N -> user N). See src/input/device_routing.h. Left alone for
      // single-player, where SlotAssignment's keyboard+first-pad merge onto
      // user 0 is exactly what's wanted.
      if (fable2::config::Get().enable_coop) {
        system->SetDeviceAssignment(std::make_unique<fable2::CoopDeviceAssignment>());
      }
      LogCoopState();
      return system;  // C++14 unique_ptr<Derived> -> unique_ptr<Base>
    };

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

  void OnPostSetup() override {
    fable2::branding::Apply(window());
    // Swap the title when the guest language is detected during a menu rebuild.
    // The guest reports its locale on the guest thread; the window call itself
    // is marshalled to the UI thread, the same pattern as the quit handler.
    fable2::branding::SetTitleRefreshCallback([this](const std::string& locale) {
      app_context().CallInUIThread([this, locale] {
        if (window()) fable2::branding::ApplyTitle(window(), locale);
        // The photo mode dialog caches every localized string at construction
        // (see PhotoModeDialog), so re-resolve it too.
        if (photo_dialog_) photo_dialog_->RefreshLocales();
      });
    });
    // The title bar's live fps meter (docs/feature/title_bar_renderer_fps/):
    // a background thread samples the real system's present rate and the
    // guest's frame rate once a second (fable2_title_bar.h) and asks for the
    // title to be rebuilt; the rebuild marshals onto the UI thread, the same
    // pattern as the locale swap above. Stop() joins it in OnShutdown.
    fable2::titlebar::Start(
        [this] {
          app_context().CallInUIThread([this] {
            if (window()) fable2::branding::ApplyTitle(window(), fable2::menu::LastGuestLocale());
          });
        },
        [this] { return GetWindowPresenter(window()); });
    // The performance session log ([perf] session_log,
    // docs/feature/performance_settings/): it reads the SDK's frame recorder,
    // a GPU-plugin cvar, so the recorder is switched on here, after the plugin
    // is loaded. A frame_recorder the player set themselves is kept. Stop() in
    // OnShutdown finishes the session's files.
    if (fable2::config::Get().session_log) {
      if (rex::cvar::GetFlagSource("frame_recorder") == rex::cvar::Source::kDefault &&
          rex::cvar::GetFlagByName("frame_recorder") == "0") {
        if (rex::cvar::SetFlagByName("frame_recorder", "1")) {
          REXSYS_INFO("[fable2-config] seeded frame_recorder=1 for the session log "
                      "(session_log=true)");
        }
      }
      fable2::perfsession::Options options;
      options.exe_dir = rex::filesystem::GetExecutableFolder();
      options.data_root = fable2::dataroot::Resolve(options.exe_dir);
      options.keep = fable2::config::Get().session_keep;
      options.presenter_provider = [this] { return GetWindowPresenter(window()); };
      fable2::perfsession::Start(std::move(options));
    }
    fable2::menu::SetQuitHandler([this] {
      app_context().CallInUIThread([this] {
        if (window()) window()->RequestClose();
      });
    });
    // Hardcore saving (docs/feature/difficulty_settings/ technical.md 23): a held window
    // close is finished from the UI thread once the save and quit are done.
    fable2::difficulty::SetCloseWindow([this] {
      app_context().CallInUIThread([this] {
        if (window()) window()->RequestClose();
      });
    });
    // Render at the window's aspect ratio (src/core/fable2_fit_window.h).
    fable2::fitwindow::Install(runtime()->memory(), window());
    // Direct mouse aim's up/down sensitivity follows that aspect
    // (src/input/mouse_aim.h).
    fable2::mouseaim::AspectSource().store(&fable2::fitwindow::CurrentAspect);
    // Screenshots (photo mode, `shot`, the remote server) get the shape the
    // player sees, not the squeezed 16:9 output (src/diagnostics/fable2_frame_capture.h).
    fable2::framecapture::DisplayAspectSource().store(&fable2::fitwindow::CurrentAspect);
    // The wheel target hop of direct mouse aim (src/input/mouse_wheel_listener.h).
    fable2::mouseaim::InstallWheelListener(window());
    // Hero/dog black-texture fix (see plans/hero-dog-texture-readback.md).
    // Approach + guest base 0x12704000 credit just-harry's Unofficial Xenia
    // femtofork for Fable II. readback_resolve_force_addresses is defined in the
    // GPU plugin (loaded in OnPreSetup, i.e. after OnPostInitLogging), so it is
    // seeded here, now that the plugin is loaded and its cvar is registered.
    // Force a CPU readback of the render-to-texture resolve that regenerates the
    // hero/dog face+skin texture; the address is Fable-II-specific, so it lives in
    // the app and the SDK only knows "read back resolves to these addresses".
    {
      const fable2::config::Values& cfg = fable2::config::Get();
      const std::string_view force_addr =
          cfg.hero_dog_texture_readback ? "0x12704000" : "";
      if (rex::cvar::GetFlagSource("readback_resolve_force_addresses") ==
          rex::cvar::Source::kDefault) {
        if (rex::cvar::SetFlagByName("readback_resolve_force_addresses", force_addr)) {
          REXSYS_INFO("[fable2-config] seeded readback_resolve_force_addresses "
                      "from fable2_config.toml (hero_dog_texture_readback={})",
                      cfg.hero_dog_texture_readback);
        } else {
          REXSYS_WARN("[fable2-config] cvar readback_resolve_force_addresses "
                      "rejected '{}'; hero/dog readback fix may be inactive",
                      std::string{force_addr});
        }
      }
    }
    // Dog fur Z-fighting fix (docs/fix/runtime_fixes/technical.md): the shell-fur pixel shader
    // relies on exact 24-bit depth ties; a small host depth bias restores them.
    // depth_bias_shader is a GPU-plugin cvar, so it is seeded here too.
    if (fable2::config::Get().dog_fur_depth_bias &&
        rex::cvar::GetFlagSource("depth_bias_shader") == rex::cvar::Source::kDefault) {
      if (rex::cvar::SetFlagByName("depth_bias_shader", "014F8A02DB7B19CA") &&
          rex::cvar::SetFlagByName("depth_bias_shader_units", "16")) {
        REXSYS_INFO("[fable2-config] seeded dog fur depth bias (dog_fur_depth_bias=true)");
      } else {
        REXSYS_WARN("[fable2-config] dog fur depth bias cvars missing "
                    "(SDK without depth_bias_shader?)");
      }
    }
    // [patches] shadow_fine_grain / shadow_filter_radius (docs/feature/shadow_quality/):
    // constants of the sun shadow pass, applied by the GPU plugin while it builds that
    // shader's constant buffer (pixel_shader_constant_overrides, a GPU-plugin cvar).
    {
      const auto& cfg = fable2::config::Get();
      std::string ops;
      if (cfg.shadow_fine_grain) {
        ops += "c47.z*rsx,c47.w*rsy";
      }
      if (cfg.shadow_filter_radius != 1.0f) {
        ops += (ops.empty() ? "" : ",") + std::format("c77.x*{}", cfg.shadow_filter_radius);
      }
      if (!ops.empty() && rex::cvar::GetFlagSource("pixel_shader_constant_overrides") ==
                              rex::cvar::Source::kDefault) {
        const std::string spec = "0F99810F072BF0FC:" + ops;
        if (rex::cvar::SetFlagByName("pixel_shader_constant_overrides", spec)) {
          REXSYS_INFO("[fable2-config] seeded shadow settings ({})", spec);
        } else {
          REXSYS_WARN("[fable2-config] pixel_shader_constant_overrides cvar missing "
                      "(SDK without it?); shadow_fine_grain / shadow_filter_radius inactive");
        }
      }
    }
    if (!fable2::config::Get().refresh_gpu_memory_each_frame &&
        rex::cvar::GetFlagSource("clear_memory_page_state") == rex::cvar::Source::kDefault &&
        !rex::cvar::SetFlagByName("clear_memory_page_state", "false")) {
      REXSYS_WARN("[fable2-config] clear_memory_page_state cvar missing");
    }
    // [patches] terrain_tess_cpu and skinning_cpu set GPU-plugin cvars, so here.
    {
      const auto& cfg = fable2::config::Get();
      const std::pair<const char*, bool> cpu_memexport[] = {
          {"terrain_tess_cpu", cfg.terrain_tess_cpu}, {"skinning_cpu", cfg.skinning_cpu}};
      for (const auto& [cvar, on] : cpu_memexport) {
        if (rex::cvar::GetFlagSource(cvar) == rex::cvar::Source::kDefault &&
            !rex::cvar::SetFlagByName(cvar, on ? "true" : "false")) {
          REXSYS_WARN("[fable2-config] {} cvar missing (SDK without it?)", cvar);
        }
      }
    }
    // [patches] faster_render_targets sets GPU-plugin cvars, so here.
    {
      const char* value = fable2::config::Get().faster_render_targets ? "true" : "false";
      for (const char* cvar : {"execute_unclipped_draw_vs_on_cpu", "skip_depth_clear_transfers"}) {
        if (rex::cvar::GetFlagSource(cvar) == rex::cvar::Source::kDefault &&
            !rex::cvar::SetFlagByName(cvar, value)) {
          REXSYS_WARN("[fable2-config] {} cvar missing (SDK without it?)", cvar);
        }
      }
    }
    if (rex::cvar::GetFlagSource("gpu_sync_at_frame_start") == rex::cvar::Source::kDefault &&
        !rex::cvar::SetFlagByName("gpu_sync_at_frame_start",
                                  fable2::config::Get().gpu_frame_sync ? "true" : "false")) {
      REXSYS_WARN("[fable2-config] gpu_sync_at_frame_start cvar missing (SDK without it?)");
    }
    // [audio] output_channels (docs/fix/prologue_dialogue_silent/). The SDL audio
    // driver reads it when the guest registers its render client, after this.
    if (rex::cvar::GetFlagSource("audio_output_channels") == rex::cvar::Source::kDefault &&
        !rex::cvar::SetFlagByName("audio_output_channels",
                                  fable2::config::Get().output_channels)) {
      REXSYS_WARN("[fable2-config] audio_output_channels cvar missing (SDK without it?)");
    }
    // [perf] faster_loading (docs/feature/faster_loading_option/): the SDK's load
    // monitor reads the cvar about once a second, so setting it here is in time
    // for the first load.
    if (rex::cvar::GetFlagSource("faster_loading") == rex::cvar::Source::kDefault &&
        !rex::cvar::SetFlagByName("faster_loading",
                                  fable2::config::Get().faster_loading ? "true" : "false")) {
      REXSYS_WARN("[fable2-config] faster_loading cvar missing (SDK without it?)");
    }
    // The fast memexport readback hands the guest the previous draw's output, so
    // moving geometry uses stale data and flickers. With both shaders on the CPU
    // nothing is left to read back in testing, so the exact path costs nothing.
    if (fable2::config::Get().terrain_tess_cpu && fable2::config::Get().skinning_cpu &&
        rex::cvar::GetFlagSource("readback_memexport_fast") == rex::cvar::Source::kDefault &&
        !rex::cvar::SetFlagByName("readback_memexport_fast", "false")) {
      REXSYS_WARN("[fable2-config] readback_memexport_fast cvar missing");
    }

    // Feed the F3 debug overlay with guest FPS (below). The GPU plugin
    // records per-guest-swap frame timing into the shared perf registry
    // (rex::perf, state lives in rexruntime.dll and is shared with the
    // plugin); read the last snapshot and expose it as FrameStats so the
    // overlay's "Guest: X FPS (Y ms)" line works on every runtime build.

    // Background monitor for the table-zeroing / init-ordering bug. Runs on a
    // SEPARATE OS thread with hardcoded stable addresses (no recompiled probe
    // dependency), so it does not perturb the recompiled hot path that the
    // race depends on. It samples the allocator table continuously from t=0
    // and distinguishes:
    //   (A) table valid then zeroed  -> "HEAD WENT NULL" after "FIRST VALID"
    //   (B) never valid (consumer first) -> only "null" ever, no "FIRST VALID"
    if (fable2::allocwatch::Enabled()) std::thread([]() {
      using namespace fable2::allocwatch;
      const uintptr_t base = kGuestBase;  // 0x100000000, stable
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
      while (true) {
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
                REXSYS_ERROR("[alloc-watch]   table+{:2d}=0x{:08X}", o, *GuestPtr(base, tbl + o));
              for (uint32_t a = 0x83496BC0; a < 0x83496BF0; a += 4)
                REXSYS_ERROR("[alloc-watch]   0x{:08X}=0x{:08X}", a, *GuestPtr(base, a));
            }
          }
          s_prev_head = head; s_have_prev = true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
      }
    }).detach();

    // The pinned SDK calls the provider inside the F3 window on the ImGui
    // thread. Draw a sibling window so the original counters still fit.
    SetGuestFrameStats([]() {
#ifdef _WIN32
      fable2::liveperf::DrawPanel();
#endif
      rex::ui::FrameStats stats;
      auto ft_us =
          rex::perf::GetSnapshotCounter(rex::perf::CounterId::kFrameTimeUs);
      if (ft_us > 0) {
        stats.frame_time_ms = double(ft_us) / 1000.0;
        stats.fps = 1000000.0 / double(ft_us);
        stats.frame_count = 1;  // non-zero = "has data" (gates overlay text)
      }
      return stats;
    });
  }

  // The logs go in the one data folder too (fable2_data_root.h), so the newest
  // one RecompLauncher attaches to a crash report is the run that just ended,
  // and an update never replaces the folder they are written to. Unset
  // RECOMPLAUNCHER_DATA this is the SDK's own default: <exe>/logs.
  void OnConfigureLogging(rex::LogConfig& config) override {
    config.log_dir = fable2::dataroot::Resolve(rex::filesystem::GetExecutableFolder()) / "logs";
  }

  // Load the recomp's own user config (fable2_config.toml) in the one data
  // folder, creating it with defaults on first launch. Runs after the SDK's
  // logging init so load/create/parse problems land in logs/ (see
  // src/core/fable2_config.h). Plain settings are read via fable2::config::Get();
  // settings that back a cvar are seeded into it below so the console/overlay
  // keep working.
  void OnPostInitLogging() override {
    // This describes the linked build, not a guarantee about DLLs replaced later.
    REXSYS_INFO("[native-build] configuration={} linked_sdk={}",
                FABLE2_NATIVE_CONFIGURATION, FABLE2_NATIVE_SDK);
    // Before anything mounts the game folder; see SyncRecompScripts.
    SyncRecompScripts();
    // The one data folder (see fable2_data_root.h): RecompLauncher's {data}
    // when it started the game, the exe's own folder otherwise.
    const std::filesystem::path data_dir =
        fable2::dataroot::Resolve(rex::filesystem::GetExecutableFolder());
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
    if (rex::cvar::GetFlagByName("benchmark") == "true") {
      // Taken back at once, so the F4 menu can't save it.
      rex::cvar::SetFlagByName("benchmark", "false");
      fable2::bench::open_at_main_menu = true;
    }
    // Screenshots read the game's frame from the window's presenter. Query it
    // when a screenshot is taken: the presenter does not exist yet here.
    fable2::photomode::presenter_provider() =
        [this]() -> rex::ui::Presenter* { return GetWindowPresenter(window()); };

    // Seed cvars from the config. Only when the cvar is still at its
    // compiled default (source kDefault), so higher-priority sources --
    // fable_2.toml (kConfig), REX_* env vars (kEnvironment), and the command
    // line (kCommandLine) -- keep winning over the recomp config. The F3
    // console can still change the value live afterwards (the driver
    // hot-reloads on text change, see src/input/keyboard_gamepad.h).
    const auto seed_cvar = [](std::string_view cvar, std::string_view value) {
      if (rex::cvar::GetFlagSource(cvar) != rex::cvar::Source::kDefault) return;
      if (!rex::cvar::SetFlagByName(cvar, value)) {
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
    // XLanguage profile default; config, environment and CLI still win.
    // Check() shares the verified-hash marker with OnLoadXexImage, so the
    // 21 MB hash pass runs at most once per changed default.xex.
    const auto profile =
        fable2::xexverify::Check(game_data_root() / "default.xex", XexHashMarker());
    if (fable2::xexverify::IsAcceptedHash(profile.actual_hash)) {
      const auto* version = fable2::versions::Find(profile.actual_hash);
      seed_cvar("user_language", std::to_string(version->language));
      REXSYS_INFO("[build-profile] detected {}", version->name);
    }
    seed_cvar("keyboard_gamepad_map", cfg.keyboard_gamepad_map);
    seed_cvar("keyboard_gamepad_map_p2", cfg.keyboard_gamepad_map_p2);
    seed_cvar("device_assignment", cfg.device_assignment);
    // Co-op itself is not a cvar: enable_coop is read in OnPreSetup, before the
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
    // values that differ from the default to fable_2.toml, so turning the
    // option off there would not stick, and a value it saved once would hide
    // later launcher changes. So the config value applies over fable_2.toml
    // (the command line and REX_* environment variables still win), and a
    // change in the menu is written back to fable2_config.toml.
    {
      const auto source = rex::cvar::GetFlagSource("disable_msaa");
      if (source != rex::cvar::Source::kCommandLine && source != rex::cvar::Source::kEnvironment) {
        rex::cvar::SetFlagByName("disable_msaa", cfg.disable_msaa ? "true" : "false");
      }
      rex::cvar::RegisterChangeCallback("disable_msaa", [](std::string_view, std::string_view value) {
        fable2::config::SaveDisableMsaa(value == "true" || value == "1");
      });
    }
    seed_cvar("mouse_aim_mode", cfg.mouse_aim_mode);
    seed_cvar("mouse_aim_input", cfg.mouse_aim_input);
    seed_cvar("mouse_aim_sens", std::to_string(cfg.mouse_aim_sens));
    seed_cvar("mouse_aim_y_ratio", std::to_string(cfg.mouse_aim_y_ratio));
    seed_cvar("mouse_aim_invert_y", cfg.mouse_aim_invert_y ? "true" : "false");
    seed_cvar("mouse_aim_scale", std::to_string(cfg.mouse_aim_scale));
    // invert_camera / invert_aim also live in fable2_config.toml and change in the game
    // (Options > Controls), so they work like disable_msaa above.
    {
      namespace li = fable2::lookinvert;
      const auto link = [this](const char* cvar, const std::string& value,
                               std::atomic<li::Axes>& live, bool (*save)(const std::string&)) {
        const auto source = rex::cvar::GetFlagSource(cvar);
        if (source != rex::cvar::Source::kCommandLine && source != rex::cvar::Source::kEnvironment) {
          rex::cvar::SetFlagByName(cvar, value);
        }
        live.store(li::Parse(rex::cvar::GetFlagByName(cvar)).value_or(li::Axes::kGame));
        // The console changes cvars on a game thread, so the file is always written from the UI
        // thread.
        rex::cvar::RegisterChangeCallback(cvar, [this, &live, save](std::string_view, std::string_view text) {
          const auto axes = li::Parse(text);
          if (!axes) return;
          live.store(*axes);
          app_context().CallInUIThread([save, axes] { save(li::Name(*axes)); });
        });
      };
      link("invert_camera", cfg.invert_camera, li::Camera(), &fable2::config::SaveInvertCamera);
      link("invert_aim", cfg.invert_aim, li::Aim(), &fable2::config::SaveInvertAim);
      // Accept on Options > Controls runs on a game thread; the file is written from here.
      li::SetSaver([this](li::Settings chosen) {
        app_context().CallInUIThread([chosen] {
          rex::cvar::SetFlagByName("invert_camera", li::Name(chosen.camera));
          rex::cvar::SetFlagByName("invert_aim", li::Name(chosen.aim));
        });
      });
    }
    // hud_minimap changes in the game too (Options > Game), so it works the same way.
    {
      namespace hm = fable2::hudminimap;
      const auto source = rex::cvar::GetFlagSource("hud_minimap");
      if (source != rex::cvar::Source::kCommandLine && source != rex::cvar::Source::kEnvironment) {
        rex::cvar::SetFlagByName("hud_minimap", cfg.hud_minimap);
      }
      hm::Current().store(
          hm::Parse(rex::cvar::GetFlagByName("hud_minimap")).value_or(hm::kDefaultMode));
      hm::AspectSource() = &fable2::fitwindow::CurrentAspect;
      rex::cvar::RegisterChangeCallback("hud_minimap", [this](std::string_view, std::string_view text) {
        const auto mode = hm::Parse(text);
        if (!mode) return;
        hm::Current().store(*mode);
        app_context().CallInUIThread([mode] { fable2::config::SaveHudMiniMap(hm::Name(*mode)); });
      });
      const auto zoom_source = rex::cvar::GetFlagSource("hud_minimap_zoom_percent");
      if (zoom_source != rex::cvar::Source::kCommandLine && zoom_source != rex::cvar::Source::kEnvironment) {
        rex::cvar::SetFlagByName("hud_minimap_zoom_percent", std::to_string(cfg.hud_minimap_zoom_percent));
      }
      hm::ZoomPercent().store(hm::ParseZoomPercent(rex::cvar::GetFlagByName("hud_minimap_zoom_percent"))
                                  .value_or(hm::kDefaultZoomPercent));
      rex::cvar::RegisterChangeCallback("hud_minimap_zoom_percent", [this](std::string_view, std::string_view text) {
        const auto percent = hm::ParseZoomPercent(text);
        if (!percent) return;
        hm::ZoomPercent().store(*percent);
        app_context().CallInUIThread([percent] { fable2::config::SaveHudMiniMapZoom(*percent); });
      });
      // Accept on Options > Game runs on a game thread; the setting is stored from here.
      hm::SetSaver([this](hm::Mode mode) {
        app_context().CallInUIThread([mode] { rex::cvar::SetFlagByName("hud_minimap", hm::Name(mode)); });
      });
    }
    // NOTE: the hero/dog readback fix (readback_resolve_force_addresses) is a
    // GPU-PLUGIN cvar, so it is seeded in OnPostSetup() (after the plugin is
    // loaded) rather than here - see plans/hero-dog-texture-readback.md.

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

    // The `screenshot` command reads the game's rendered frame from the
    // renderer's presenter (CaptureGuestOutput). Query it at command time, not
    // at startup: this hook runs before SetupPresentation, so the window and
    // its presenter may not exist yet when the server starts.
    remote_server_.SetPresenterProvider(
        [this]() -> rex::ui::Presenter* { return GetWindowPresenter(window()); });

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
  // game folder once, when it mounts it (after this hook, before
  // OnLoadXexImage), and the guest cannot open a file that appears after
  // that: copied any later, the scripts only work from the next start.
  void SyncRecompScripts() {
    const std::filesystem::path loaded = game_data_root() / "data" / "scripts" / "recomp";
    const fable2::recompscripts::SyncResult scripts =
        fable2::recompscripts::Sync(rex::filesystem::GetExecutableFolder(), game_data_root());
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

  // The SDK's shortcuts (its overlays) stay shut while a benchmark runs.
  void OnKeyDown(rex::ui::KeyEvent& e) override {
    if (!fable2::bench::Running()) rex::ui::ProcessKeyEvent(e);
  }

  void OnShutdown() override {
    // Stop the title-bar fps sampler first: its refresh only posts to the UI
    // thread (fire-and-forget), so the join cannot deadlock against it.
    fable2::titlebar::Stop();
    // Finish the performance session's files (summary, "complete": true), when
    // the game ends some other way than closing the window (a no-op after that).
    fable2::perfsession::Stop();
    // The panel unregisters itself from the ImGui drawer, which the SDK
    // destroys right after this hook.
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
  bool OnWindowCloseRequested() override {
    const bool close = fable2::difficulty::OnWindowCloseRequested();
    // Closing the window ends the process at once (ReXApp::OnClosing hard-exits
    // without OnShutdown), so the performance session's files are finished
    // here, once the close is going ahead.
    if (close) fable2::perfsession::Stop();
    return close;
  }

  // Apply the game patches (see src/core/fable2_patches.h) once the SDK has
  // decrypted default.xex into the guest arena, before the module launches.
  // Each patch is switched on by a [patches] key in fable2_config.toml
  // (loaded earlier, in OnPostInitLogging).
  void OnPostLoadXexImage() override {
    fable2::patches::ApplyAll(runtime()->memory(), PPCImageConfig);
    // [patches] shadow_*_bias (docs/feature/shadow_quality/).
    fable2::patches::ApplySunShadowBias(runtime()->memory());
    // Lets the address-scan hook (src/core/fable2_address_scan.cpp) read the
    // guest page tables.
    fable2::addressscan::SetMemory(runtime()->memory());
    // Lets the direct-mouse-look hook (src/core/fable2_hooks.cpp) translate the
    // camera object's guest address to a host pointer.
    fable2::mouselook::set_memory(runtime()->memory());
    fable2::keycap::Instance().Init(runtime()->memory());
  }

  // Startup integrity check: this build was recompiled against a specific
  // default.xex, so verify its SHA-256 before the runtime loads it (see
  // src/core/xex_verify.h). A previously verified file is skipped via the
  // cache/default.xex.sha256 marker; a mismatch aborts with a dialog that
  // shows how to check the hash yourself.
  // The startup error paths (missing/wrong content, broken config) end here,
  // after a message box. Shut the runtime down first: the OnLoadXexImage
  // errors run after the runtime is fully set up (window, GPU plugin and the
  // GPU command worker all alive), and a bare std::exit would run the static
  // destructors while that worker is still running -- a shutdown race that
  // used to SIGSEGV during exit (status 139 after the dialog). Runtime::
  // Shutdown joins the worker. The earlier hooks (OnConfigurePaths, the
  // config load) run before the runtime exists; the null check makes the
  // helper a plain exit there, exactly as before.
  [[noreturn]] void FatalExitAfterDialog() {
    if (auto* rt = rex::Runtime::instance()) rt->Shutdown();
    std::exit(1);
  }

  void OnLoadXexImage(std::string& xex_image) override {
    // The pub-game movie files must exist before the manifest heal lists them.
    if (gui_build_.valid()) gui_build_.wait();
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
      fable2::hudminimap::OnWorldUpdate(c, b);  // the enemies on the HUD mini-map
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

    // Resolve the host path the same way the SDK does (game:\ / d:\ ->
    // game_data_root). The SDK's path may use either slash direction
    // (e.g. "game:\\default.xex" or "game:/default.xex"), so strip the
    // device prefix and any following separator generically.
    std::string_view tail = xex_image;
    if (tail.starts_with("game:")) tail.remove_prefix(5);
    else if (tail.starts_with("d:")) tail.remove_prefix(2);
    if (!tail.empty() && (tail.front() == '\\' || tail.front() == '/'))
      tail.remove_prefix(1);
    std::string host_tail{tail};
    std::replace(host_tail.begin(), host_tail.end(), '\\', '/');
    const std::filesystem::path xex = game_data_root() / host_tail;
    const std::filesystem::path marker = XexHashMarker();

    // --skipHash (cvar, see main.cpp): compute and log the default.xex hash,
    // but do not let a mismatch (or an unreadable file) block the launch.
    const bool skip_hash = rex::cvar::GetFlagByName("skipHash") == "true";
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
        rex::ShowSimpleMessageBox(rex::SimpleMessageBoxType::Error, msg);
        FatalExitAfterDialog();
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
        rex::ShowSimpleMessageBox(rex::SimpleMessageBoxType::Error,
            fable2::menu::ResolveGameTextNarrow(
                "Game_ErrorDialog_HashReadFailed", fable2::menu::LastGuestLocale()));
        FatalExitAfterDialog();
        break;
    }
    const auto root = game_data_root();
    // The content-compatibility gate depends on the XEX hash identifying a
    // known version, so it is also bypassed by --skipHash.
    if (!skip_hash && !fable2::xexverify::HasCompatibleContent(root, r.actual_hash)) {
      REXSYS_ERROR("[build-profile] incomplete or mixed GOTY content: {}", root.string());
      rex::ShowSimpleMessageBox(rex::SimpleMessageBoxType::Error,
          fable2::menu::ResolveGameTextNarrow(
              "Game_ErrorDialog_IncompleteContent", fable2::menu::LastGuestLocale()));
      FatalExitAfterDialog();
    }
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
  void OnConfigurePaths(rex::PathConfig& paths) override {
    // Parse locales.txt once, here, in the earliest host-context hook
    // (SetupEnvironment runs before OnPreSetup and before the runtime starts,
    // and before every dialog that can fire at startup). Every
    // ResolveGameText*() call after this is a pure in-memory lookup, safe on
    // guest threads.
    fable2::menu::InitializeGameLocales();
    const std::filesystem::path exe_dir =
        rex::filesystem::GetExecutableFolder();

    if (paths.game_data_root.empty()) {
      if (std::filesystem::is_regular_file(exe_dir / "default.xex")) {
        paths.game_data_root = exe_dir;
      } else if (std::filesystem::is_regular_file(
                     fable2::dataroot::Resolve(exe_dir) / "game" / "default.xex")) {
        // RecompLauncher's layout (issue #244): its setup step copies the game's
        // files into {data}/game, and the launcher passes that folder as
        // --game_data_root. This is the same place, for the player who skipped
        // Easy Setup and so starts fable_2.exe with no arguments. The exe's own
        // folder still wins when it has content (the self-contained layout).
        paths.game_data_root = fable2::dataroot::Resolve(exe_dir) / "game";
      } else {
        // The SDK's fallback for an empty game_data_root is the cryptic
        // "--game_data_root was not provided" dialog; in this
        // self-contained layout the real problem is the missing content,
        // so say that and stop before the SDK's dialog can show.
        // (Logging is not initialized yet at this hook, dialog only.)
        const std::string msg = fable2::menu::ResolveGameTextF(
            "Game_ErrorDialog_MissingXex", fable2::menu::LastGuestLocale(), {exe_dir.string()});
        rex::ShowSimpleMessageBox(rex::SimpleMessageBoxType::Error, msg);
        FatalExitAfterDialog();
      }
    }

    // The game content itself must actually be present too (covers both the
    // exe-dir default and a --game_data_root override): without data/ the
    // guest fails deep inside content loading with cryptic errors, so fail
    // fast with the real problem.
    if (!paths.game_data_root.empty() &&
        !std::filesystem::is_directory(paths.game_data_root / "data")) {
      const std::string msg = fable2::menu::ResolveGameTextF(
          "Game_ErrorDialog_MissingDataFolder", fable2::menu::LastGuestLocale(),
          {paths.game_data_root.string()});
      rex::ShowSimpleMessageBox(rex::SimpleMessageBoxType::Error, msg);
      FatalExitAfterDialog();
    }

    // Keep saves and caches in the one data folder: RecompLauncher's {data}
    // when it started the game (RECOMPLAUNCHER_DATA, see fable2_data_root.h),
    // the exe's own folder otherwise (self-contained). The SDK's default user
    // dir is a per-user platform location, which caused save corruption.
    // NOTE: set unconditionally because the SDK defaults are non-empty, so
    // empty-checks would never trigger (this also overrides the cvar/CLI
    // defaults).
    const std::filesystem::path data_dir = fable2::dataroot::Resolve(exe_dir);
    std::error_code ec;
    paths.user_data_root = data_dir / "saves";
    std::filesystem::create_directories(paths.user_data_root, ec);
    fable2::difficulty::SetSaveRoot(paths.user_data_root);  // the slot labels
    paths.cache_root = data_dir / "cache";
    std::filesystem::create_directories(paths.cache_root, ec);

    // The SDK's cvar config (fable_2.toml, written by the F4 settings menu and
    // by the launcher) is the player's own file too, so it follows the same
    // rule. Same name as the SDK's own default when RECOMPLAUNCHER_DATA is
    // unset, so nothing changes for a player who runs the game by hand.
    paths.config_path = data_dir / paths.config_path.filename();

    // Mount the $SystemUpdate folder (inside the content root) as update:\
    // so VdSetGraphicsInterruptCallback-era update partition lookups resolve
    // instead of failing with "device not found".
    if (paths.update_data_root.empty() && !paths.game_data_root.empty()) {
      auto update_dir = paths.game_data_root / "$SystemUpdate";
      if (std::filesystem::is_directory(update_dir)) {
        paths.update_data_root = update_dir;
      }
    }
  }
  std::filesystem::path XexHashMarker() {
    std::filesystem::path cache = cache_root();
    if (cache.empty()) cache = game_data_root() / "cache";
    return cache / "default.xex.sha256";
  }

  // The game's own menu typeface (large / normal / small) for the photo mode
  // menu, read from the user's game data (data/language/<lang>/fonts/*.bft).
  void OnConfigureFonts(ImFontAtlas* atlas) override {
    // The button icons below come from gui_textures.bnk, which the background
    // keycap build may be rewriting. Wait for it before reading.
    if (gui_build_.valid()) gui_build_.wait();
    namespace gf = fable2::gamefont;
    std::vector<std::filesystem::path> roots;
    if (!game_data_root().empty()) roots.push_back(game_data_root());
    roots.push_back(fable2::photomode::menu::PhotosFolder().parent_path());
    for (int i = 0; i < gf::kSizeCount; ++i) {
      bool ok = false;
      for (const auto& root : roots) {
        for (const char* lang : {"en-uk", "en-us", "en"}) {
          const auto path = root / "data" / "language" / lang / "fonts" / gf::kSizeFile[i];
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
  void OnCreateDialogs(rex::ui::ImGuiDrawer* drawer) override {
    // fable2::deadbeef_overlay::register_overlay(drawer);
    photo_dialog_ = std::make_unique<fable2::photomode::PhotoModeDialog>(drawer);
    difficulty_dialog_ = std::make_unique<fable2::difficulty::DifficultyDialog>(drawer);
    bench_dialog_ = std::make_unique<fable2::bench::BenchDialog>(drawer, game_data_root());
#ifdef _WIN32
    fable2::crashlog::Install();  // again, after the SDK set up its own handlers
#endif
  }
  // std::unique_ptr<rex::ui::ImGuiDialog> CreateAchievementsOverlay() override;
  // std::unique_ptr<rex::ui::AchievementNotificationDialog>
  // CreateAchievementNotificationDialog() override;
  // void OnShutdown() override {}
  // void OnConfigurePaths(rex::PathConfig& paths) override {}
};
