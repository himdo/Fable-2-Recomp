// The HUD mini-map's setting and layout (src/core/hud_minimap.h). No game needed.
#include "catch_amalgamated.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <vector>

#include "src/core/hud_minimap.h"
#include "src/core/hud_minimap_heroes.h"
#include "src/core/hud_minimap_sellers.h"
#include "src/core/hud_minimap_shops.h"

using namespace fable2::hudminimap;
using Catch::Matchers::WithinAbs;

TEST_CASE("HUD mini-map setting") {
  std::vector<Mode> saved;
  SetSaver([&saved](Mode mode) { saved.push_back(mode); });
  Current().store(Mode::kStandard);
  SECTION("a new choice applies at once and is saved") {
    Choose(Mode::kZoom);
    CHECK(Current().load() == Mode::kZoom);
    CHECK(saved == std::vector<Mode>{Mode::kZoom});
  }
  SECTION("the same choice saves nothing") {
    Choose(Mode::kStandard);
    CHECK(Current().load() == Mode::kStandard);
    CHECK(saved.empty());
  }
  SetSaver(nullptr);
}

TEST_CASE("HUD mini-map names") {
  for (int32_t i = 0; i < kModeCount; ++i) CHECK(Parse(Name(FromChoice(i))) == FromChoice(i));
  CHECK(Parse("ZOOM") == Mode::kZoom);
  CHECK_FALSE(Parse("true").has_value());
  CHECK(FromChoice(-1) == kDefaultMode);
  CHECK(FromChoice(3) == kDefaultMode);
}

TEST_CASE("HUD mini-map layout") {
  SECTION("16:9 and a switched-off fit leave the map where it is") {
    CHECK_THAT(EdgeShift(16.0f / 9.0f), WithinAbs(0.0, 0.001));
    CHECK(EdgeShift(0.0f) == 0.0f);
  }
  SECTION("a wide window moves it out, a narrow one in") {
    CHECK_THAT(EdgeShift(21.0f / 9.0f), WithinAbs(200.0, 0.01));
    CHECK_THAT(EdgeShift(4.0f / 3.0f), WithinAbs(-160.0, 0.01));
  }
  SECTION("the frame stays on a 1280x720 screen") {
    const float half = 195.0f * kScale;
    CHECK(kCentre.x + half < 640.0f);
    CHECK(kCentre.y - half > -360.0f);
  }
}

TEST_CASE("HUD mini-map markers") {
  SECTION("a marker on the map stays put") {
    const Point p = ToEdge({30.0f, -40.0f});
    CHECK(p.x == 30.0f);
    CHECK(p.y == -40.0f);
    CHECK(OnMap(p));
  }
  SECTION("one beyond it goes to the edge, in the same direction") {
    CHECK_FALSE(OnMap({300.0f, -400.0f}));
    const Point p = ToEdge({300.0f, -400.0f});
    CHECK_THAT(p.x, WithinAbs(0.6 * kMapRadius, 0.01));
    CHECK_THAT(p.y, WithinAbs(-0.8 * kMapRadius, 0.01));
  }
  SECTION("the hero's arrow turns with the hero and with the map") {
    CHECK_THAT(ArrowAngle(0, 0, 0, 1), WithinAbs(0.0, 0.001));
    CHECK_THAT(ArrowAngle(0, 0, 1, 0), WithinAbs(-1.5708, 0.001));
    CHECK_THAT(ArrowAngle(30, 60, 0, 1), WithinAbs(1.5708, 0.001));
  }
}

TEST_CASE("HUD mini-map zoom") {
  // The strips as drawn, for a hero in the middle of the region.
  const auto strips_at = [](Point p) {
    int count = 0;
    for (int i = 0; i < kWindows; ++i) {
      const Strip s = WindowStrip(i);
      if (std::fabs(p.x) <= s.half.x && std::fabs(p.y - s.centre.y) < s.half.y) ++count;
    }
    return count;
  };
  const auto covered = [&strips_at](Point p) { return strips_at(p) > 0; };
  SECTION("no two strips lie on each other, and there is no gap between them") {
    for (float y = -168.3f; y < 169.0f; y += 0.7f) CHECK(strips_at({0, y}) == 1);
  }
  SECTION("the strips fill the frame's opening and end under its ring") {
    for (int d = 0; d < 360; ++d) {
      const float a = static_cast<float>(d) * 0.0174533f;
      CHECK(covered({(kRingInner - 0.5f) * std::cos(a), (kRingInner - 0.5f) * std::sin(a)}));
      CHECK_FALSE(covered({(kRingOuter + 0.5f) * std::cos(a), (kRingOuter + 0.5f) * std::sin(a)}));
    }
  }
  SECTION("every strip shows the hero's place in the middle, enlarged") {
    for (const int percent : {1, 50, 130, 200}) {
      const float zoom = ZoomFactor(percent);
      for (const Point hero : {Point{0, 0}, Point{60, -90}, Point{-170, 20}, Point{0, 175}}) {
        REQUIRE(ZoomWindow(0, hero, zoom));
        for (int i = 0; i < kWindows; ++i) {
          const auto w = ZoomWindow(i, hero, zoom);
          if (!w) continue;  // past the picture's edge
          // The place on the picture (from its centre) that is drawn at the frame's centre.
          const float u = w->pivot.x + w->scale.x * (0.5f - w->centre.x / w->size.x);
          const float v = w->pivot.y + w->scale.y * (0.5f - w->centre.y / w->size.y);
          CHECK_THAT((u - 0.5f) * 2 * kMapRadius, WithinAbs(hero.x, 0.01));
          CHECK_THAT((v - 0.5f) * 2 * kMapRadius, WithinAbs(hero.y, 0.01));
          CHECK_THAT(w->size.x / (w->scale.x * 2 * kMapRadius), WithinAbs(zoom, 0.001));
          CHECK_THAT(w->size.y / (w->scale.y * 2 * kMapRadius), WithinAbs(zoom, 0.001));
          // Only the picture itself.
          CHECK(w->pivot.x > -0.0001f);
          CHECK(w->pivot.y > -0.0001f);
          CHECK(w->pivot.x + w->scale.x < 1.0001f);
          CHECK(w->pivot.y + w->scale.y < 1.0001f);
        }
      }
    }
  }
  SECTION("nothing is drawn far outside the picture") { CHECK_FALSE(ZoomWindow(0, {400, 0}, 2.3f)); }
  SECTION("places move with the map") {
    const Point p = Zoomed({70, -20}, {50, -20}, 2.3f);
    CHECK_THAT(p.x, WithinAbs(46.0, 0.001));
    CHECK_THAT(p.y, WithinAbs(0.0, 0.001));
  }
  SECTION("a turn is counter-clockwise") {
    const Point p = Turn({1, 0}, 1.5707963f);
    CHECK_THAT(p.x, WithinAbs(0.0, 0.001));
    CHECK_THAT(p.y, WithinAbs(1.0, 0.001));
  }
}

TEST_CASE("HUD mini-map fading") {
  constexpr float kFrame = 1.0f / 60.0f;
  const auto run = [](float now, float gestures, bool dark, float seconds) {
    for (float t = 0; t < seconds; t += kFrame) now = FadeStep(now, gestures, dark, kFrame);
    return now;
  };
  SECTION("the screen is dark from the start of a fade until it is all the way back") {
    CHECK_FALSE(Dark({}));
    CHECK(Dark({0, 255, 0.0f}));
    CHECK(Dark({0, 255, 1.0f}));
    CHECK(Dark({255, 0, 0.5f}));
    CHECK_FALSE(Dark({255, 0, 1.0f}));
  }
  SECTION("in play the map stays up, whatever the gestures do") {
    CHECK(run(1.0f, 0.0f, false, 1.0f) == 1.0f);
    CHECK(run(1.0f, 1.0f, false, 1.0f) == 1.0f);
  }
  SECTION("on a dark screen it goes with the gestures") {
    CHECK(run(1.0f, 1.0f, true, 1.0f) == 1.0f);  // the game leaves them up during a journey
    CHECK(run(1.0f, 0.0f, true, 0.1f) > 0.3f);
    CHECK(run(1.0f, 0.0f, true, 0.25f) == 0.0f);
    CHECK(FadeStep(1.0f, 0.95f, true, kFrame) == 0.95f);
  }
  SECTION("it comes back with the picture, and not after the gestures") {
    CHECK(run(0.0f, 0.0f, false, 0.1f) < 0.6f);
    CHECK(run(0.0f, 0.0f, false, 0.3f) == 1.0f);
    CHECK(FadeStep(0.0f, 0.8f, false, kFrame) == 0.8f);
  }
}

TEST_CASE("HUD mini-map shops") {
  SECTION("a picture's handle is the one the game uses") {  // read in game
    CHECK(MapPicture("bws_market") == 0xADF7DF7Bu);
    CHECK(MapPicture("ravenscar") == 0xB69D7803u);
  }
  SECTION("there is a piece for every coin") {
    for (const ShopCoin& coin : kShopCoins) {
      CHECK(std::count_if(std::begin(kShopCoins), std::end(kShopCoins),
                          [&coin](const ShopCoin& c) { return c.picture == coin.picture; }) <=
            static_cast<std::ptrdiff_t>(kMostShops));
    }
  }
  SECTION("a coin is on the round map and shows its own part of the picture") {
    for (const ShopCoin& coin : kShopCoins) {
      for (int i = 0; i < kCoinParts; ++i) {
        const Window w = CoinPart(i, coin);
        CHECK(OnMap(w.centre));
        CHECK_THAT((w.pivot.x + w.scale.x / 2) * kPictureSize, WithinAbs(coin.x, 0.01));
        CHECK_THAT((1 - w.pivot.y - w.scale.y / 2) * kPictureSize, WithinAbs(coin.y, 0.01));
        CHECK_THAT(w.size.x / w.scale.x, WithinAbs(2 * kMapRadius, 0.01));
        CHECK(std::hypot(w.size.x, w.size.y) / 2 <= kCoinRadius);
      }
    }
  }
}

TEST_CASE("HUD mini-map enemy search") {
  SECTION("the cells around the hero") {
    const Cells c = CellsNear(100.0f, 60.0f, 0, 384, 4);  // 16 units wide: 40 to 160
    CHECK(c.first == 2);
    CHECK(c.end == 11);
  }
  SECTION("cells count from the grid's own start") {
    const Cells c = CellsNear(0.0f, 10.0f, -64, 64, 4);
    CHECK(c.first == 3);
    CHECK(c.end == 5);
  }
  SECTION("never outside the grid") {
    const Cells low = CellsNear(5.0f, 60.0f, 0, 128, 5), high = CellsNear(125.0f, 60.0f, 0, 128, 5);
    CHECK(low.first == 0);
    CHECK(high.end == 4);
    const Cells none = CellsNear(500.0f, 60.0f, 0, 128, 5), empty = CellsNear(0.0f, 60.0f, 0, 0, 5);
    CHECK(none.first == none.end);
    CHECK(empty.first == empty.end);
    CHECK(CellsNear(std::nanf(""), 60.0f, 0, 128, 5).end == 0);
  }
}

TEST_CASE("HUD mini-map icon sizes") {
  const auto width = [](float scale, float pixels) { return scale * kElementSize * pixels / 32.0f; };
  const float coin = 18.0f / 512.0f * 350.0f;
  SECTION("as large as the shops' coins") {
    CHECK_THAT(width(kOrbScale, 14), WithinAbs(coin, 0.01));
    CHECK_THAT(width(kDoorScale, 15), WithinAbs(coin, 0.01));
    CHECK_THAT(width(kCoinScale, 18), WithinAbs(coin, 0.01));
    CHECK_THAT(std::sqrt(width(kFamilyScale, 13) * width(kFamilyScale, 21)), WithinAbs(coin, 0.1));
  }
  SECTION("a Hero's green is as large as a friend's orb") {
    CHECK_THAT(width(kHeroScale, 13), WithinAbs(width(kOrbScale, 14), 0.01));
  }
}

TEST_CASE("HUD mini-map zoom percentage") {
  CHECK_THAT(ZoomFactor(1), WithinAbs(1.01, 0.0001));
  CHECK_THAT(ZoomFactor(130), WithinAbs(2.3, 0.0001));
  CHECK_THAT(ZoomFactor(200), WithinAbs(3.0, 0.0001));
  CHECK_THAT(ZoomFactor(0), WithinAbs(1.01, 0.0001));  // kept in the range
  CHECK_THAT(ZoomFactor(900), WithinAbs(3.0, 0.0001));
  CHECK(ZoomPercent().load() == kDefaultZoomPercent);
  CHECK(ParseZoomPercent("1") == 1);
  CHECK(ParseZoomPercent("200") == 200);
  for (const char* text : {"0", "201", "-5", "", "zoom", "1.5", "80%"}) CHECK_FALSE(ParseZoomPercent(text));
}

TEST_CASE("HUD mini-map: everyone keeps their icon") {
  const EntityId a{1, 2}, b{1, 3}, c{2, 2}, d{0, 9}, nobody{};
  std::vector<EntityId> slots(3);
  AssignSlots(slots, {a, b});
  CHECK(slots == std::vector<EntityId>{a, b, nobody});
  AssignSlots(slots, {b, a});  // who is nearest changed
  CHECK(slots == std::vector<EntityId>{a, b, nobody});
  AssignSlots(slots, {c, b});  // a left, c takes the free one
  CHECK(slots == std::vector<EntityId>{c, b, nobody});
  AssignSlots(slots, {d, a, c, b});  // no room for the fourth
  CHECK(slots == std::vector<EntityId>{c, b, d});
  AssignSlots(slots, {});
  CHECK(slots == std::vector<EntityId>(3));
}

TEST_CASE("HUD mini-map sellers") {
  SECTION("the lists are in order, without doubles, and share nothing") {
    CHECK(std::adjacent_find(std::begin(kWeaponShops), std::end(kWeaponShops), std::greater_equal<>()) ==
          std::end(kWeaponShops));
    CHECK(std::adjacent_find(std::begin(kAppearanceShops), std::end(kAppearanceShops), std::greater_equal<>()) ==
          std::end(kAppearanceShops));
    for (const uint32_t shop : kWeaponShops) CHECK(SellerCoin(kTravellingTraderJob, shop) == kWeaponCoin);
    for (const uint32_t shop : kAppearanceShops) CHECK(SellerCoin(kTravellingTraderJob, shop) == kAppearanceCoin);
  }
  SECTION("carriage drivers and town criers are blue, whatever they carry") {
    for (const uint32_t shop : {0u, 0xFCB03186u, 0x27A7DC0Eu}) {
      CHECK(SellerCoin(kCoachDriverJob, shop) == kOtherCoin);
      CHECK(SellerCoin(kTownCrierJob, shop) == kOtherCoin);
    }
  }
  SECTION("travelling traders by their goods") {
    CHECK(SellerCoin(kTravellingTraderJob, 0x27A7DC0E) == kWeaponCoin);      // blunderbusses
    CHECK(SellerCoin(kTravellingTraderJob, 0xD64873D4) == kWeaponCoin);      // augments
    CHECK(SellerCoin(kTravellingTraderJob, 0x88005ACB) == kAppearanceCoin);  // dyes
    CHECK(SellerCoin(kTravellingTraderJob, 0x48ECBCF6) == kAppearanceCoin);  // tattoos
    CHECK(SellerCoin(kTravellingTraderJob, 0xA5FE9599) == kOtherCoin);       // pies
    CHECK(SellerCoin(kTravellingTraderJob, 0) == kOtherCoin);
  }
  SECTION("nobody else") {  // none, shopkeeper, guard, ship captain
    for (const uint32_t job : {0u, 3u, 5u, 29u}) CHECK_FALSE(SellerCoin(job, 0x27A7DC0E).has_value());
  }
}

TEST_CASE("HUD mini-map Heroes") {
  SECTION("the list is in order, without doubles, as the search needs") {
    CHECK(std::adjacent_find(std::begin(kHeroTemplates), std::end(kHeroTemplates), std::greater_equal<>()) ==
          std::end(kHeroTemplates));
  }
  SECTION("Hammer, Garth, Reaver and Theresa, also the quests' own") {
    for (const uint32_t id : {0x0A3F3369u, 0x1202C107u, 0xA82FE402u, 0x5DCE91D9u, 0x3B99D262u, 0xFEC0036Bu,
                              0x9600C530u, 0xCA820603u, 0x6167BB94u, 0xB9D00DBAu, 0x41645911u}) {
      CHECK(IsHeroTemplate(id));
    }
  }
  SECTION("nobody else") {  // Lucien, the Judge made from Theresa's row, no row
    for (const uint32_t id : {0x6F0D9384u, 0xC89461E4u, 0u, 0xFFFFFFFFu}) CHECK_FALSE(IsHeroTemplate(id));
  }
}
