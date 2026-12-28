// Camera-local ownership of the current/target DOF vectors and their alpha.
// The game can keep a camera alive for many frames while the world is paused.
#pragma once

#include <algorithm>
#include <bit>
#include <cstdint>

#include "photo_mode_state.h"

namespace fable2::photomode::detail {

struct CameraDof {
  uint32_t previous[14]{};
  uint32_t written[14]{};
  uint32_t owned = 0;

  // Accessors take camera-relative offsets and raw guest words. Only return
  // a field if it still contains our last write. Another camera update may
  // already have installed a new gameplay value, including signed zero.
  template <typename Read, typename Write>
  void apply(const Settings* s, Read read, Write write) {
    const auto mode = s ? s->dof_mode : DofMode::kGame;
    constexpr uint32_t all = (1u << 14) - 1;
    constexpr uint32_t strengths = 3u | (3u << 6);
    uint32_t next = 0;
    float dof[6]{};
    float alpha = 1.0f;
    switch (mode) {
      case DofMode::kGame:
        if (!owned) return;
        break;
      case DofMode::kOff:
        // Zero only the two strengths in each vector. Release any focus
        // distances and alpha left behind by a preceding manual override.
        next = strengths;
        break;
      case DofMode::kFocus: {
        const float near_focus = std::max(0.05f, s->dof_focus - s->dof_range * 0.5f);
        const float far_focus = s->dof_focus + s->dof_range * 0.5f;
        dof[0] = dof[1] = std::clamp(s->dof_strength, 0.0f, 1.0f);
        dof[2] = std::max(0.01f, near_focus - s->dof_falloff);
        dof[3] = near_focus;
        dof[4] = far_focus;
        dof[5] = far_focus + s->dof_falloff;
        next = all;
        break;
      }
      case DofMode::kRaw:
        for (int i = 0; i < 6; ++i) dof[i] = s->dof_raw[i];
        alpha = s->dof_alpha;
        next = all;
        break;
    }
    for (uint32_t i = 0; i < 14; ++i) {
      const auto bit = 1u << i;
      if (!((owned | next) & bit)) continue;
      const auto offset = 32u + 4u * i;
      const uint32_t current = read(offset);
      const bool unchanged = (owned & bit) && current == written[i];
      if (next & bit) {
        if (!unchanged) previous[i] = current;
        written[i] = std::bit_cast<uint32_t>(i < 12 ? dof[i % 6] : alpha);
        if (current != written[i]) write(offset, written[i]);
      } else if (unchanged && current != previous[i]) {
        write(offset, previous[i]);
      }
    }
    owned = next;
  }
};

}  // namespace fable2::photomode::detail
