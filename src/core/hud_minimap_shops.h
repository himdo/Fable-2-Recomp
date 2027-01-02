// The shops' coins on the region maps (docs/feature/hud_minimap/technical.md).
//
// The coins are painted into the game's region pictures, so the orbs and demon doors on the HUD
// mini-map would lie over them. The map draws these small parts of the picture a second time, above
// those and below everything else. Found by comparing the game's own coin icons (minimap22 to 24:
// Weapons, Appearance and Miscellaneous) with the pictures in art/gui/minimaps.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "hud_minimap.h"

namespace fable2::hudminimap {

// A region picture's texture handle: the game's hash of its path, in lower case.
constexpr uint32_t MapPicture(std::string_view name) {
  uint32_t hash = 0x811C9DC5u;
  const auto add = [&hash](std::string_view text) {
    for (const char c : text) hash = (hash * 0x01000193u) ^ static_cast<uint8_t>(c);
  };
  add("art\\gui\\minimaps\\");
  add(name);
  add(".tex");
  return hash;
}

struct ShopCoin {
  uint32_t picture;
  int16_t x, y;  // the coin's middle, in pixels from the picture's top left corner
};
constexpr size_t kMostShops = 16;       // on one picture

inline constexpr ShopCoin kShopCoins[] = {
    {MapPicture("bloodstone"), 339, 283},
    {MapPicture("bloodstone"), 245, 267},
    {MapPicture("bloodstone"), 226, 204},
    {MapPicture("bloodstone"), 355, 259},
    {MapPicture("bloodstone"), 260, 284},
    {MapPicture("bloodstone"), 259, 245},
    {MapPicture("bloodstone"), 261, 160},
    {MapPicture("bloodstone"), 251, 183},
    {MapPicture("bloodstone"), 253, 214},
    {MapPicture("bloodstone"), 309, 227},
    {MapPicture("bowerlake"), 302, 390},
    {MapPicture("bowerlake"), 295, 417},
    {MapPicture("bowerlake"), 322, 413},
    {MapPicture("bowerlake_ch3"), 122, 302},
    {MapPicture("bowerlake_ch3"), 95, 295},
    {MapPicture("bowerlake_ch3"), 99, 322},
    {MapPicture("bws_market"), 280, 277},
    {MapPicture("bws_market"), 225, 229},
    {MapPicture("bws_market"), 201, 296},
    {MapPicture("bws_market"), 235, 256},
    {MapPicture("bws_market"), 234, 297},
    {MapPicture("bws_market"), 265, 258},
    {MapPicture("bws_market"), 217, 242},
    {MapPicture("bws_market"), 295, 258},
    {MapPicture("bws_market"), 185, 255},
    {MapPicture("bws_market"), 195, 366},
    {MapPicture("bws_market"), 351, 240},
    {MapPicture("bws_market"), 164, 260},
    {MapPicture("bws_market"), 142, 256},
    {MapPicture("bws_market"), 202, 210},
    {MapPicture("bws_market"), 186, 230},
    {MapPicture("bws_market"), 154, 226},
    {MapPicture("bws_slums_ch2"), 333, 263},
    {MapPicture("bws_slums_ch2"), 250, 260},
    {MapPicture("bws_slums_ch2"), 257, 273},
    {MapPicture("bws_slums_ch2"), 326, 251},
    {MapPicture("bws_slums_ch2"), 300, 195},
    {MapPicture("bws_slums_ch2"), 287, 214},
    {MapPicture("bws_slums_ch3"), 265, 265},
    {MapPicture("bws_slums_ch3"), 204, 195},
    {MapPicture("ravenscar"), 249, 376},
    {MapPicture("ravenscar"), 321, 306},
    {MapPicture("ravenscar"), 301, 282},
    {MapPicture("ravenscar"), 278, 296},
    {MapPicture("ravenscar_ch2"), 249, 376},
    {MapPicture("ravenscar_ch2"), 321, 306},
    {MapPicture("ravenscar_ch2"), 301, 282},
    {MapPicture("ravenscar_ch2"), 278, 296},
    {MapPicture("westcliff"), 214, 155},
    {MapPicture("westcliff"), 194, 220},
    {MapPicture("westcliff"), 227, 191},
    {MapPicture("westcliff"), 220, 173},
    {MapPicture("westcliff_ch2"), 212, 192},
    {MapPicture("westcliff_ch2"), 198, 174},
    {MapPicture("westcliff_ch2"), 218, 201},
    {MapPicture("westcliff_ch2"), 198, 145},
    {MapPicture("westcliff_ch2"), 253, 191},
    {MapPicture("westcliff_ch2"), 220, 164},
    {MapPicture("westcliff_ch2"), 233, 220},
};

// A coin is round and 18 pixels across. Three rectangles cover it, without the map around it.
constexpr int kCoinParts = 3;
constexpr Point kCoinPart[kCoinParts] = {{8.6f, 3.4f}, {6.5f, 6.5f}, {3.4f, 8.6f}};  // half sizes, in pixels
constexpr float kCoinRadius = 9.3f / kPictureSize * 2.0f * kMapRadius;  // on the map

// Part `i` of a coin, where it is on the picture (from its centre, before any turn or zoom).
constexpr Window CoinPart(int i, const ShopCoin& coin) {
  const float u = static_cast<float>(coin.x) / kPictureSize, v = 1.0f - static_cast<float>(coin.y) / kPictureSize;
  const Point half{kCoinPart[i].x / kPictureSize, kCoinPart[i].y / kPictureSize};
  constexpr float kPicture = 2.0f * kMapRadius;
  return {{(u - 0.5f) * kPicture, (v - 0.5f) * kPicture},
          {2 * half.x * kPicture, 2 * half.y * kPicture},
          {2 * half.x, 2 * half.y},
          {u - half.x, v - half.y}};
}

}  // namespace fable2::hudminimap
