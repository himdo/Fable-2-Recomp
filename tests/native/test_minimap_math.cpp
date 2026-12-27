// The minimap's arithmetic (src/core/minimap_math.h) and its quest trail (minimap_trail.h).
#include <catch_amalgamated.hpp>

#include "minimap_math.h"
#include "minimap_trail.h"

using namespace fable2::minimap;
using Catch::Matchers::WithinAbs;

namespace {
LevelMap Plain() {
  LevelMap m;
  m.world_size = 400;
  return m;
}

// A finished route along y = 0, from x = `from` to a target at x = 30, a point every 3 units.
GameTrail Route(float from) {
  GameTrail t;
  t.on = true;
  t.target = {30, 0};
  for (float x = from; x <= 30; x += 3) t.route.push_back({x, 0});
  return t;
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

TEST_CASE("the trail starts at the hero and ends at the target", "[minimap]") {
  TrailKeeper keeper;
  const auto line = keeper.Update(Route(0), {-2, 0});
  CHECK(line.front().x == -2);
  CHECK(line.back().x == 30);
}

TEST_CASE("the trail stays while the game builds a new route", "[minimap]") {
  TrailKeeper keeper;
  keeper.Update(Route(0), {0, 0});
  GameTrail building = Route(0);
  SECTION("nothing yet") { building.route.clear(); }
  SECTION("not at the target yet") { building.route.resize(4); }
  SECTION("not at the hero yet") { building.route.erase(building.route.begin(), building.route.begin() + 9); }
  const auto line = keeper.Update(building, {10, 5});  // off the trail, a third of the way
  REQUIRE(line.size() >= 3);
  CHECK(line[0].x == 10);
  CHECK(line[0].y == 5);
  CHECK_THAT(line[1].x, WithinAbs(10, 1e-4));  // straight back to the nearest place on it
  CHECK_THAT(line[1].y, WithinAbs(0, 1e-4));
  CHECK(line[2].x == 12);  // and on from there, not back to its start
  CHECK(line.back().x == 30);
}

TEST_CASE("a finished new route takes the old one's place", "[minimap]") {
  TrailKeeper keeper;
  keeper.Update(Route(0), {0, 0});
  GameTrail next;
  next.on = true;
  next.target = {30, 0};
  next.route = {{0, 9}, {15, 9}, {30, 0}};
  const auto line = keeper.Update(next, {0, 9});
  REQUIRE(line.size() >= 3);
  CHECK(line[line.size() - 2].y == 9);
}

TEST_CASE("the old trail goes when the target changes or the trail ends", "[minimap]") {
  TrailKeeper keeper;
  keeper.Update(Route(0), {0, 0});
  GameTrail other;
  SECTION("another target") {
    other.on = true;
    other.target = {0, 80};
  }
  SECTION("no trail") {}
  CHECK(keeper.Update(other, {0, 0}).empty());
  GameTrail back = Route(0);  // and it isn't remembered
  back.route.clear();
  CHECK(keeper.Update(back, {0, 0}).empty());
}

TEST_CASE("a first route shows while it is being built", "[minimap]") {
  TrailKeeper keeper;
  GameTrail building = Route(0);
  building.route.resize(4);
  CHECK(keeper.Update(building, {0, 0}).size() == 4);
}
