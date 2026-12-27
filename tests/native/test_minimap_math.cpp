// The minimap's arithmetic (src/core/minimap_math.h).
#include <catch_amalgamated.hpp>

#include "minimap_math.h"

using namespace fable2::minimap;
using Catch::Matchers::WithinAbs;

namespace {
LevelMap Plain() {
  LevelMap m;
  m.world_size = 400;
  return m;
}
}  // namespace

TEST_CASE("the middle of the level is the middle of the picture", "[minimap]") {
  const Spot s = WorldToMap(Plain(), 200, 200);
  CHECK_THAT(s.right, WithinAbs(0, 1e-5));
  CHECK_THAT(s.up, WithinAbs(0, 1e-5));
}

TEST_CASE("east is right and north is up without a rotation", "[minimap]") {
  const Spot s = WorldToMap(Plain(), 300, 400);
  CHECK_THAT(s.right, WithinAbs(60.0 / 350, 1e-5));  // the level is 240 of the picture's 350 units
  CHECK_THAT(s.up, WithinAbs(120.0 / 350, 1e-5));
}

TEST_CASE("both rotations turn a place counter-clockwise", "[minimap]") {
  LevelMap m = Plain();
  m.picture_deg = 60;
  m.icon_deg = 30;
  const Spot s = WorldToMap(m, 400, 200);  // the east edge
  CHECK_THAT(s.right, WithinAbs(0, 1e-5));
  CHECK_THAT(s.up, WithinAbs(120.0 / 350, 1e-5));
}

TEST_CASE("the scale applies before the offset, which is in page units", "[minimap]") {
  LevelMap m = Plain();
  m.icon_scale = 0.5f;
  m.offset_right = 24;
  m.offset_up = -12;
  const Spot s = WorldToMap(m, 400, 400);
  CHECK_THAT(s.right, WithinAbs((60.0 + 24) / 350, 1e-5));
  CHECK_THAT(s.up, WithinAbs((60.0 - 12) / 350, 1e-5));
}

// A real place: just inside Bowerstone Old Town's gate to the market. The picture has an
// exit mark there at right 0.142, up -0.281, and the road runs up from it.
TEST_CASE("a place at a gate lands on the road drawn there", "[minimap]") {
  LevelMap m;
  m.world_size = 288;
  m.icon_deg = -90;
  m.icon_scale = 1.6f;
  m.offset_right = 16;
  m.offset_up = -16;
  const Spot s = WorldToMap(m, 192.6f, 169.1f);
  CHECK_THAT(s.right, WithinAbs(0.142, 0.01));
  CHECK_THAT(s.up, WithinAbs(-0.231, 0.01));
}

TEST_CASE("a level without a size gives the middle", "[minimap]") {
  const Spot s = WorldToMap(LevelMap{}, 50, 60);
  CHECK(s.right == 0);
  CHECK(s.up == 0);
}

TEST_CASE("the arrow points where the hero would move to", "[minimap]") {
  LevelMap m = Plain();
  m.picture_deg = 37;
  m.icon_deg = -110;
  const float dx = 0.6f, dy = -0.8f;
  const Spot a = WorldToMap(m, 200, 200), b = WorldToMap(m, 200 + dx, 200 + dy);
  const float h = HeadingOnMap(m, dx, dy);
  const float len = std::hypot(b.right - a.right, b.up - a.up);
  CHECK_THAT((b.right - a.right) / len, WithinAbs(std::sin(h), 1e-3));
  CHECK_THAT((b.up - a.up) / len, WithinAbs(std::cos(h), 1e-3));
}

TEST_CASE("picture ids match the values seen in the game", "[minimap]") {
  CHECK(PictureHash("Art\\GUI\\Minimaps\\bws_market.tex") == 0xADF7DF7Bu);
  CHECK(PictureHash("art\\gui\\legacy\\mm_barrowfields.tex") == 0x7BCE42F0u);
}
