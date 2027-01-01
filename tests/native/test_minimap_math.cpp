// The minimap's arithmetic (src/core/minimap_math.h) and its quest trail (minimap_trail.h).
#include <catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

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
// Walks the hero along `way`, a quarter of a unit per update, and gives the last line.
std::vector<Place> Walk(TrailKeeper& keeper, const GameTrail& game, const std::vector<Place>& way,
                        const std::function<void(const std::vector<Place>&)>& each = {}) {
  std::vector<Place> line;
  for (size_t i = 1; i < way.size(); ++i) {
    const int n = std::max(1, int(std::ceil(Distance(way[i - 1], way[i]) * 4)));
    for (int k = 1; k <= n; ++k) {
      const float t = float(k) / float(n);
      line = keeper.Update(game, {std::lerp(way[i - 1].x, way[i].x, t), std::lerp(way[i - 1].y, way[i].y, t)});
      if (each) each(line);
    }
  }
  return line;
}

float Length(const std::vector<Place>& line) {
  float sum = 0;
  for (size_t i = 1; i < line.size(); ++i) sum += Distance(line[i - 1], line[i]);
  return sum;
}

// Whether the line comes inside the box between two corners.
bool Enters(const std::vector<Place>& line, Place low, Place high) {
  for (size_t i = 1; i < line.size(); ++i)
    for (int k = 0; k <= 100; ++k) {
      const float x = std::lerp(line[i - 1].x, line[i].x, float(k) / 100);
      const float y = std::lerp(line[i - 1].y, line[i].y, float(k) / 100);
      if (x > low.x && x < high.x && y > low.y && y < high.y) return true;
    }
  return false;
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
  const auto line = Walk(keeper, building, {{0, 0}, {10, 0}, {10, 5}});  // off the trail, a third of the way
  CHECK(line.front() == Place{10, 5});
  CHECK(line.back() == Place{30, 0});
  CHECK_THAT(Length(line), WithinAbs(5 + 20, 3));  // back and on from there, not from its start
}

TEST_CASE("the trail follows the hero around a corner", "[minimap]") {
  TrailKeeper keeper;
  keeper.Update(Route(0), {0, 0});
  GameTrail game = Route(0);
  std::vector<Place> way;
  SECTION("the game has no route") {
    game.route.clear();
    way = {{0, 0}, {0, 20}, {20, 20}};
  }
  SECTION("the game still gives the old one, close by") { way = {{0, 0}, {0, 7}, {6, 7}}; }
  const auto line = Walk(keeper, game, way);
  CHECK(line.front() == way.back());
  CHECK(line.back() == Place{30, 0});
  CHECK_FALSE(Enters(line, {3, 3}, {40, way.back().y - 3}));  // the building in between
}

TEST_CASE("a new route that starts behind the hero is joined around the corner", "[minimap]") {
  TrailKeeper keeper;
  GameTrail game = Route(0);
  game.route.clear();
  Walk(keeper, game, {{0, 0}, {0, 7}, {6, 7}});
  const auto line = keeper.Update(Route(0), {6, 7});
  CHECK(line.front() == Place{6, 7});
  CHECK(line.back() == Place{30, 0});
  CHECK_FALSE(Enters(line, {3, 3}, {40, 4}));
}

TEST_CASE("walking in circles doesn't make the trail longer", "[minimap]") {
  TrailKeeper keeper;
  keeper.Update(Route(0), {0, 0});
  GameTrail game = Route(0);
  game.route.clear();
  std::vector<Place> circles;
  for (int i = 0; i <= 5 * 36; ++i) {
    const float a = float(i) * 10 * kRadians;
    circles.push_back({-8 + 8 * std::cos(a), 8 * std::sin(a)});
  }
  float longest = 0;
  Walk(keeper, game, circles, [&](const auto& line) { longest = std::max(longest, Length(line)); });
  CHECK(longest < 30 + 2 * 3.1416f * 8 + 6);  // once around at most
  const auto line = keeper.Update(game, {0, 0});
  CHECK(Length(line) < 30 + 6);
}

TEST_CASE("back on the route, the trail goes on from there", "[minimap]") {
  TrailKeeper keeper;
  keeper.Update(Route(0), {0, 0});
  GameTrail game = Route(0);
  game.route.clear();
  const auto line = Walk(keeper, game, {{0, 0}, {0, 20}, {20, 20}, {20, 0}});
  CHECK_THAT(Length(line), WithinAbs(10, 3));
}

TEST_CASE("the trail gets shorter along the route", "[minimap]") {
  TrailKeeper keeper;
  keeper.Update(Route(0), {0, 0});
  GameTrail game = Route(0);
  game.route.clear();
  const float side = GENERATE(0.0f, 2.0f);  // on it, and a little beside it
  Walk(keeper, game, {{0, side}, {29, side}}, [&](const auto& line) {
    CHECK(Length(line) < 30 - line.front().x + 6.1f);  // back to a point just passed, at most
  });
}

TEST_CASE("the old trail goes when the hero is moved elsewhere", "[minimap]") {
  TrailKeeper keeper;
  keeper.Update(Route(0), {0, 0});
  GameTrail game = Route(0);
  game.route.clear();
  CHECK(keeper.Update(game, {100, 100}).empty());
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
