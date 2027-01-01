// fable_2 - The minimap's arithmetic: where a world position lands on a level's map
// picture. Kept free of game and SDK headers so tests/native/test_minimap_math.cpp can
// build it on its own.
//
// Same formula as the game's pause-menu map page: MapPage_WorldToPage_8240FFB8 places a
// marker with the level spread over 240 page units, on a picture that is 350 wide.
// `minimap check` compares the first part with the game's own function.
#pragma once

#include <cmath>
#include <cstdint>
#include <string_view>

namespace fable2::minimap {

inline constexpr float kLevelUnits = 240.0f;    // the level's size on the page, before the icon scale
inline constexpr float kPictureUnits = 350.0f;  // the picture's: scale 3.5 in pausemainmenu.bgf
inline constexpr float kRadians = 0.0174532925f;

// A level's map settings: its MinimapInfo definition, read by
// MapPage_GetLevelSettings_82410740, and the size of its bounds.
struct LevelMap {
  uint32_t picture = 0;      // PictureHash() of the bank entry, 0 = none
  float world_size = 0;      // the larger side of the level's bounds
  float picture_deg = 0;     // MinimapDegreesRotationToNorth, counter-clockwise
  float icon_deg = 0;        // IconTransformRotation, added to picture_deg for markers
  float icon_scale = 1;      // IconTransformScale
  float offset_right = 0;    // IconTransformX, in page units
  float offset_up = 0;       // IconTransformZ, in page units
  bool has_map = false;      // HasProperMinimap: false for a picture that isn't a map
};

// A place on the picture, in picture widths from its centre (0.5 = the edge).
struct Spot {
  float right = 0, up = 0;
};

inline Spot WorldToMap(const LevelMap& m, float x, float y) {
  if (!(m.world_size > 0)) return {};
  const float u = (x / m.world_size - 0.5f) * m.icon_scale;
  const float v = (y / m.world_size - 0.5f) * m.icon_scale;
  const float a = (m.picture_deg + m.icon_deg) * kRadians;
  const float c = std::cos(a), s = std::sin(a);
  return {((u * c - v * s) * kLevelUnits + m.offset_right) / kPictureUnits,
          ((u * s + v * c) * kLevelUnits + m.offset_up) / kPictureUnits};
}

// Which way a world direction points on the picture: radians clockwise from up.
inline float HeadingOnMap(const LevelMap& m, float x, float y) {
  return std::atan2(x, y) - (m.picture_deg + m.icon_deg) * kRadians;
}

// The id the game stores for a texture: FNV-1 (32 bit) of its lower-case bank name.
inline uint32_t PictureHash(std::string_view name) {
  uint32_t h = 0x811C9DC5u;
  for (const char ch : name) {
    const char lower = ch >= 'A' && ch <= 'Z' ? char(ch + 32) : ch;
    h = (h * 0x01000193u) ^ uint8_t(lower);
  }
  return h;
}

}  // namespace fable2::minimap
