// fable2_engine_settings.h - what Fable II sets in the SDK, and the setting names of older versions.
//
// Everything here is written at the title layer from Fable2App::OnConfigure, so fable_2.toml, the
// REX_* environment variables and the command line win over it. A setting whose module loads later
// (gpu.xenos, gpu.vulkan, apu.sdl) takes its value when it registers.

#pragma once

#include <algorithm>
#include <cstdlib>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <rex/logging/log_category.h>
#include <rex/settings_registry.h>
#include <rex/utility.h>

#include "fable2_config.h"
#include "fable2_settings.h"

namespace fable2 {

// False, with a warning, when the SDK refuses the value.
inline bool SetTitleDefault(std::string_view name, std::string_view value) {
  if (const auto set = REX_SETTINGS().SetText(rex::SettingLayer::kTitle, name, value); !set) {
    REXSYS_WARN("[fable2-config] {} rejected '{}': {}", name, value, set.error().message);
    return false;
  }
  return true;
}

// The SDK's settings. The options of the GPU driver are off in the SDK because
// they are only right for this game.
inline void ConfigureEngine(const config::Values& cfg) {
  // One input driver (src/input/input_driver.h), which assigns the pads to the
  // players. The SDK must not feed every pad to guest user 0: in co-op that
  // fights the per-player routing. Focus is checked by the driver, per device,
  // so that the console and remote pads work without it.
  SetTitleDefault("hid.drivers", "fable2");
  SetTitleDefault("hid.shared_pads", "false");
  SetTitleDefault("hid.background_input", "true");
  // Hero/dog black-texture fix (see plans/hero-dog-texture-readback.md).
  // Approach + guest base 0x12704000 credit just-harry's Unofficial Xenia
  // femtofork for Fable II.
  // Force a CPU readback of the render-to-texture resolve that regenerates the
  // hero/dog face+skin texture; the address is Fable-II-specific, so it lives in
  // the app and the SDK only knows "read back resolves to these addresses".
  {
    const std::string_view force_addr =
        cfg.hero_dog_texture_readback ? "0x12704000" : "";
    if (SetTitleDefault("gpu.xenos.readback_resolve_force_addresses", force_addr)) {
      REXSYS_INFO("[fable2-config] seeded readback_resolve_force_addresses "
                  "from fable2_config.toml (hero_dog_texture_readback={})",
                  cfg.hero_dog_texture_readback);
    }
  }
  SetTitleDefault("gpu.xenos.readback_resolve_half_pixel_offset", "true");
  // Dog fur Z-fighting fix (docs/fix/runtime_fixes/technical.md): the shell-fur pixel shader
  // relies on exact 24-bit depth ties; a small host depth bias restores them.
  if (cfg.dog_fur_depth_bias) {
    if (SetTitleDefault("gpu.xenos.depth_bias_shader", "014F8A02DB7B19CA") &&
        SetTitleDefault("gpu.xenos.depth_bias_shader_units", "16")) {
      REXSYS_INFO("[fable2-config] seeded dog fur depth bias (dog_fur_depth_bias=true)");
    }
  }
  // [patches] shadow_fine_grain / shadow_filter_radius (docs/feature/shadow_quality/):
  // constants of the sun shadow pass, applied by the GPU driver while it builds that
  // shader's constant buffer (pixel_shader_constant_overrides).
  {
    std::string ops;
    if (cfg.shadow_fine_grain) {
      ops += "c47.z*rsx,c47.w*rsy";
    }
    if (cfg.shadow_filter_radius != 1.0f) {
      ops += (ops.empty() ? "" : ",") + std::format("c77.x*{}", cfg.shadow_filter_radius);
    }
    if (!ops.empty()) {
      const std::string spec = "0F99810F072BF0FC:" + ops;
      if (SetTitleDefault("gpu.xenos.pixel_shader_constant_overrides", spec)) {
        REXSYS_INFO("[fable2-config] seeded shadow settings ({})", spec);
      }
    }
  }
  SetTitleDefault("gpu.xenos.clear_memory_page_state",
                  cfg.refresh_gpu_memory_each_frame ? "true" : "false");
  // [patches] terrain_tess_cpu and skinning_cpu.
  SetTitleDefault("gpu.xenos.terrain_tess_cpu", cfg.terrain_tess_cpu ? "true" : "false");
  SetTitleDefault("gpu.xenos.skinning_cpu", cfg.skinning_cpu ? "true" : "false");
  SetTitleDefault("gpu.xenos.memexport_skip_cpu_computed", "true");
  // [patches] faster_render_targets.
  {
    const char* value = cfg.faster_render_targets ? "true" : "false";
    for (const char* name : {"gpu.xenos.execute_unclipped_draw_vs_on_cpu",
                             "gpu.xenos.skip_overwritten_depth_transfers"}) {
      SetTitleDefault(name, value);
    }
  }
  SetTitleDefault("gpu.xenos.gpu_sync_at_frame_start", cfg.gpu_frame_sync ? "true" : "false");
  // The vblank counter that the game waits on ticks every 1 ms, as long as the SDK's longest sleep.
  SetTitleDefault("gpu.xenos.wait_reg_mem_poll_us", "200");
  // [perf] session_log reads the SDK's frame recorder (src/core/fable2_perf_session.h). A
  // frame_recorder the player set themselves is kept.
  if (cfg.session_log && SetTitleDefault("gpu.xenos.frame_recorder", "1")) {
    REXSYS_INFO("[fable2-config] seeded frame_recorder=1 for the session log "
                "(session_log=true)");
  }
  // [perf] faster_loading (docs/feature/faster_loading_option/).
  SetTitleDefault("runtime.faster_loading", cfg.faster_loading ? "true" : "false");
  // FABLE2_XAM_TRACE=1 logs the calls about users and pads (docs/fix/two_controller_black_menu/).
  if (const char* trace = std::getenv("FABLE2_XAM_TRACE"); trace && std::string_view(trace) == "1") {
    SetTitleDefault("log.categories.xam", "trace");
  }
  // [audio] output_channels (docs/fix/prologue_dialogue_silent/).
  SetTitleDefault("apu.force_stereo", cfg.output_channels == "stereo" ? "true" : "false");
  SetTitleDefault("apu.sdl.force_surround", cfg.output_channels == "surround" ? "true" : "false");
  // The fast memexport readback hands the guest the previous draw's output, so
  // moving geometry uses stale data and flickers. With both shaders on the CPU
  // nothing is left to read back in testing, so the exact path costs nothing.
  SetTitleDefault("gpu.xenos.readback_memexport_fast",
                  cfg.terrain_tess_cpu && cfg.skinning_cpu ? "false" : "true");
  SetTitleDefault("gpu.xenos.readback_memexport_fast_wait", "true");
  SetTitleDefault("gpu.vulkan.readback_memexport_per_occurrence", "true");

  // A skipped draw leaves objects out and textures stale, so wait for its pipeline.
  SetTitleDefault("gpu.xenos.async_pipeline_wait", "true");
  // The rest only makes the game faster. The direct resolves and the two edram_
  // options work at 1x resolution scale only.
  SetTitleDefault("gpu.xenos.exact_write_invalidation", "true");
  SetTitleDefault("gpu.xenos.shared_memory_skip_unchanged_uploads", "true");
  SetTitleDefault("gpu.xenos.skip_layout_mismatch_transfers", "true");
  SetTitleDefault("gpu.xenos.resolve_direct_to_texture", "2");
  SetTitleDefault("gpu.xenos.resolve_direct_mip_chains", "true");
  SetTitleDefault("gpu.xenos.resolve_direct_hdr_depth", "true");
  SetTitleDefault("gpu.xenos.edram_forward_4x_clears", "true");
  SetTitleDefault("gpu.xenos.edram_merge_tiles", "true");
  SetTitleDefault("gpu.vulkan.async_submit", "true");
}

// Old names in fable_2.toml, the launcher and shortcuts.
inline void AddOldNames() {
  auto& settings = REX_SETTINGS();
  for (const rex::SettingBase* setting : Settings().GetOwnedSettings()) {
    const std::string& name = setting->GetName();
    const std::string old = name.substr(name.find('.') + 1);
    // A value of these in fable_2.toml would hide the one in fable2_config.toml.
    const bool config_only = old == "disable_msaa" || old == "invert_camera" || old == "invert_aim" ||
                             old == "hud_minimap" || old == "hud_minimap_zoom_percent";
    settings.AddAlias(old, config_only ? "" : name);
    // The launcher of 1.7.0 clears the input settings of this file by their old names.
    settings.SaveUnderAlias(old);
  }
  constexpr std::pair<const char*, const char*> kMoved[] = {
      {"game_data_root", "title.game_root"},
      {"user_language", "kernel.user_language"},
      {"vsync", "gpu.vsync"},
      {"frame_limit", "gpu.xenos.guest_frame_limit"},
      {"frame_limit_vblank_sync", "gpu.xenos.frame_limit_vblank_sync"},
      {"frame_limit_vblank_offset_ms", "gpu.xenos.frame_limit_vblank_offset_ms"},
      {"frame_limit_at_vdswap", "gpu.xenos.frame_limit_at_vdswap"},
      {"hdr_output", "gpu.xenos.hdr_output"},
      {"frame_recorder", "gpu.xenos.frame_recorder"},
      {"log_guest_fps", "gpu.xenos.log_guest_fps"},
      {"host_frame_limit", "gpu.frame_limit"},
      {"anisotropic_override", "gpu.anisotropic_override"},
      {"swap_post_effect", "gpu.xenos.swap_post_effect"},
      {"d3d12_adapter", "gpu.d3d12.adapter"},
      {"vulkan_device", "gpu.vulkan.device"},
      {"render_target_path_d3d12", "gpu.d3d12.render_target_path"},
      {"render_target_path_vulkan", "gpu.vulkan.render_target_path"},
      {"gpu_sync_at_frame_start", "gpu.xenos.gpu_sync_at_frame_start"},
      {"clear_memory_page_state", "gpu.xenos.clear_memory_page_state"},
      {"faster_loading", "runtime.faster_loading"},
      {"idle_boost", "runtime.idle_boost"},
      {"stall_boost", "runtime.stall_boost"},
  };
  for (const auto& [old_name, new_name] : kMoved) settings.AddAlias(old_name, new_name);
  // The launcher removes this one from fable_2.toml by its old name, so that its own option counts.
  settings.SaveUnderAlias("faster_loading");
}

// Passes on the old settings that map to none or to several of the SDK. Keep the guards while the
// settings can change.
[[nodiscard]] inline std::vector<rex::ScopeGuard> BindLegacySettings() {
  // At the layer of the old setting, so that a save writes the value and nothing below hides it.
  const auto pass_on = [](const rex::SettingBase& from, std::string_view name,
                          std::string_view value) {
    const auto layer = std::max(from.GetLayer(), rex::SettingLayer::kTitle);
    if (const auto set = REX_SETTINGS().SetText(layer, name, value); !set) {
      REXSYS_WARN("[fable2-config] {} rejected '{}': {}", name, value, set.error().message);
    }
  };
  std::vector<rex::ScopeGuard> guards;
  guards.push_back(Settings().resolution_scale.OnChange([pass_on](const i32& scale) {
    if (scale == 0) return;
    pass_on(Settings().resolution_scale, "gpu.resolution_scale_x", std::to_string(scale));
    pass_on(Settings().resolution_scale, "gpu.resolution_scale_y", std::to_string(scale));
  }));
  guards.push_back(Settings().guest_vblank_pacing.OnChange([pass_on](const std::string& paced) {
    if (paced.empty()) return;
    pass_on(Settings().guest_vblank_pacing, "gpu.vblank_rate", paced == "true" ? "0" : "1000");
  }));
  guards.push_back(Settings().gpu_plugin.OnChange([pass_on](const std::string& plugin) {
    if (plugin.empty()) return;
    pass_on(Settings().gpu_plugin, "gpu.driver", plugin == "xenos-vulkan" ? "vulkan" : "any");
  }));
  return guards;
}

}  // namespace fable2
