// Keycap prompt textures: the memory scan, the raw BC3 path, label lookup and the
// dual (co-op) composition.
#include <array>
#include <cstring>
#include <vector>

#include "catch_amalgamated.hpp"
#include "core/keycap_texture_scan.h"
#include "gui/gui_tex_codec.h"
#include "gui/keycap_compose.h"
#include "gui/prompt_texture.h"
#include "gui/prompt_labels.h"

TEST_CASE("FindAll (keycap texture scan)", "[keycap]") {
  SECTION("finds the 4 KB aligned copies only, and skips an all-zero target") {
    std::vector<uint8_t> memory(0x10000, 0);
    std::vector<uint8_t> texture(256);
    for (size_t i = 0; i < texture.size(); ++i) texture[i] = uint8_t(i * 7 + 1);
    std::memcpy(memory.data() + 0x2000, texture.data(), texture.size());
    std::memcpy(memory.data() + 0x5000, texture.data(), texture.size());
    std::memcpy(memory.data() + 0x3001, texture.data(), texture.size());  // not 4 KB aligned

    std::vector<fable2::keycap::ScanTarget> targets(2);
    targets[0].bytes = texture;
    targets[1].bytes.assign(256, 0);  // blank: would match every empty page
    fable2::keycap::FindAll(memory.data(), memory.size(), targets);

    REQUIRE(targets[0].found == 2);
    CHECK(targets[0].offsets[0] == 0x2000);
    CHECK(targets[0].offsets[1] == 0x5000);
    CHECK(targets[1].found == 0);
  }

  SECTION("records at most four copies") {
    std::vector<uint8_t> memory(0x10000, 0);
    std::vector<uint8_t> texture(64, 0x5A);
    texture[10] = 1;
    for (int i = 0; i < 6; ++i) std::memcpy(memory.data() + i * 0x1000, texture.data(), texture.size());
    std::vector<fable2::keycap::ScanTarget> targets(1);
    targets[0].bytes = texture;
    fable2::keycap::FindAll(memory.data(), memory.size(), targets);
    CHECK(targets[0].found == 4);
  }
}

TEST_CASE("raw BC3 bodies", "[keycap]") {
  SECTION("round-trip and are stored in Xenos tile order") {
    // 128x128 is the smallest size stored as BC3: 32x32 blocks, one Xenos tile.
    const int w = 128, blocks = (w / 4) * (w / 4);
    std::vector<uint8_t> bc3(size_t(blocks) * 16);
    for (int b = 0; b < blocks; ++b)
      for (int i = 0; i < 16; ++i) bc3[size_t(b) * 16 + i] = uint8_t(b * 3 + i);

    const auto body = fable2::gui::BuildRawBc3Body(bc3);
    CHECK(fable2::gui::IsRawBc3Body(body));
    std::vector<uint8_t> decoded;
    CHECK(fable2::gui::DecodeCompressedToBc3(body.data(), body.size(), w, w, decoded));
    CHECK(decoded == bc3);

    const auto live = fable2::gui::RawBc3LiveSurface(body, w);
    REQUIRE(live.size() == bc3.size());
    bool tiled = true;
    for (int by = 0; by < w / 4 && tiled; ++by)
      for (int bx = 0; bx < w / 4 && tiled; ++bx)
        tiled = std::memcmp(live.data() + fable2::gui::XenosTiledOffset16(bx, by, w / 4),
                            body.data() + 48 + (size_t(by) * (w / 4) + bx) * 16, 16) == 0;
    CHECK(tiled);
  }

  SECTION("encode a solid block that decodes exactly") {
    uint8_t px[64];
    for (int i = 0; i < 16; ++i) {
      px[i * 4] = 200;      // alpha
      px[i * 4 + 1] = 255;  // red
      px[i * 4 + 2] = 0;
      px[i * 4 + 3] = 0;
    }
    uint8_t block[16];
    fable2::gui::EncodeBc3Block(px, block);
    uint8_t alpha[16], colour[64];
    fable2::gui::texcodec::ExpandBc4(block, alpha);
    fable2::gui::texcodec::ExpandBc1(block + 8, colour);
    CHECK(alpha[0] == 200);
    CHECK(alpha[15] == 200);
    CHECK(colour[1] == 255);
    CHECK(colour[2] == 0);
    CHECK(colour[3] == 0);
  }
}

TEST_CASE("ResolveLabels and IconLabel", "[keycap]") {
  const auto labels = fable2::gui::ResolveLabels("Shift:A,E:A,MMB:B,B:B,LMB:X", "");

  SECTION("prefer a regular key to Shift or a mouse button") {
    CHECK(labels.at("a") == "E");
    CHECK(labels.at("b") == "B");
  }

  SECTION("use a mouse button when it's the only binding") { CHECK(labels.at("x") == "LMB"); }

  SECTION("map a controller icon to its button's key") {
    const auto icon = fable2::gui::IconLabel("Art\\GUI\\Controller\\icon_button_a.tex", labels, false);
    REQUIRE(icon);
    CHECK(*icon == "E");
  }

  SECTION("map every other controller icon to its keys") {
    const auto all = fable2::gui::ResolveLabels(
        "Q:LB,R:RB,Z:LT,C:RT,P:Start,Tab:Back,W:StickUp,A:StickLeft,S:StickDown,D:StickRight,"
        "1:Up,2:Left,3:Down,4:Right",
        "");
    const auto icon = [&](const std::string& leaf, bool mouse_look = false) {
      return fable2::gui::IconLabel("art\\gui\\controller\\" + leaf + ".tex", all, mouse_look).value_or("none");
    };
    CHECK(icon("leftbutton") == "Q");
    CHECK(icon("rightbutton") == "R");
    CHECK(icon("lefttrigger") == "Z");
    CHECK(icon("icon_button_lt") == "Z");
    CHECK(icon("righttrigger") == "C");
    CHECK(icon("start") == "P");
    CHECK(icon("back") == all.at("select"));
    CHECK(icon("leftup") == "W");
    CHECK(icon("animleftup") == "W");  // the animated prompts
    CHECK(icon("leftleft") == "A");
    CHECK(icon("leftdown") == "S");
    CHECK(icon("leftright") == "D");
    CHECK(icon("left") == "W A\nS D");
    CHECK(icon("dpad") == "1 2\n3 4");
    CHECK(icon("a_new_icon") == "none");
  }

  SECTION("call the right stick the mouse, but only while the mouse looks around") {
    const std::string right = "art\\gui\\controller\\rightup.tex";
    CHECK(fable2::gui::IconLabel(right, labels, true) == std::optional<std::string>("Mouse"));
    CHECK_FALSE(fable2::gui::IconLabel(right, labels, false));
  }

  SECTION("give a stick no label while one of its directions has no key") {
    const auto three = fable2::gui::ResolveLabels("W:StickUp,A:StickLeft,S:StickDown", "");
    CHECK_FALSE(fable2::gui::IconLabel("art\\gui\\controller\\left.tex", three, false));
  }

  SECTION("give other textures no label") {
    CHECK_FALSE(fable2::gui::IconLabel("Art\\GUI\\Frames\\vignette256.tex", labels, false));
  }
}

// A `w` x `h` 0x00A2 payload (4-byte size prefix, then A,R,G,B per pixel in
// Xenos tile order) filled by `pixel(x, y) -> {a, r, g, b}`.
template <typename F>
static std::vector<uint8_t> MakeTile(int w, int h, F pixel) {
  std::vector<uint8_t> t(4 + size_t(w) * h * 4, 0);
  const int bytes = w * h * 4;
  t[0] = uint8_t(bytes >> 24); t[1] = uint8_t(bytes >> 16);
  t[2] = uint8_t(bytes >> 8);  t[3] = uint8_t(bytes);
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      const auto px = pixel(x, y);
      uint8_t* p = t.data() + 4 + fable2::gui::XenosTiledOffset(x, y, w);
      p[0] = px[0]; p[1] = px[1]; p[2] = px[2]; p[3] = px[3];
    }
  return t;
}

static std::array<uint8_t, 4> PixelAt(const std::vector<uint8_t>& tile, int w, int x, int y) {
  const uint8_t* p = tile.data() + 4 + fable2::gui::XenosTiledOffset(x, y, w);
  return {p[0], p[1], p[2], p[3]};
}

TEST_CASE("CompositeLinearRegion", "[keycap]") {
  using namespace fable2::gui;
  // A 32x32 opaque black destination.
  auto dst = MakeTile(32, 32, [](int, int) { return std::array<uint8_t, 4>{255, 0, 0, 0}; });

  SECTION("blends a half-transparent source instead of wrapping it around") {
    // Regression: the straight-alpha result was multiplied by 255 before the
    // divide, so every partly transparent pixel overflowed the byte and came
    // out a random colour (a rainbow fringe around any soft edge).
    std::vector<uint8_t> src(4, 0);
    src[0] = 128; src[1] = 200; src[2] = 200; src[3] = 200;  // 50% white-ish
    CompositeLinearRegion(dst, src.data(), 1, 1, 32, 32, 4, 4);
    const auto px = PixelAt(dst, 32, 4, 4);
    CHECK(px[0] == 255);               // over an opaque pixel, still opaque
    CHECK(px[1] >= 95); CHECK(px[1] <= 105);  // ~200 * 0.5 over black
    CHECK(px[2] == px[1]);
    CHECK(px[3] == px[1]);
  }

  SECTION("leaves the destination alone where the source is transparent") {
    std::vector<uint8_t> src(4, 0);
    CompositeLinearRegion(dst, src.data(), 1, 1, 32, 32, 7, 9);
    CHECK(PixelAt(dst, 32, 7, 9) == std::array<uint8_t, 4>{255, 0, 0, 0});
  }
}

TEST_CASE("the dual prompt's badge", "[keycap]") {
  using namespace fable2::gui;
  // A 64x64 icon drawing an opaque red square in [16,48), the way a controller
  // icon leaves a wide transparent margin around the button it draws.
  const auto art = MakeTile(64, 64, [](int x, int y) {
    const bool on = x >= 16 && x < 48 && y >= 16 && y < 48;
    return std::array<uint8_t, 4>{uint8_t(on ? 255 : 0), uint8_t(on ? 255 : 0), 0, 0};
  });

  SECTION("crops the art to what it draws, ignoring the transparent margin") {
    const Rect bounds = OpaqueBoundsTiled(art, 64, 64, Rect{0, 0, 64, 64}, 24);
    CHECK(bounds.x == 16);
    CHECK(bounds.y == 16);
    CHECK(bounds.w == 32);
    CHECK(bounds.h == 32);
  }

  SECTION("keeps the whole region when nothing in it is drawn") {
    const auto blank = MakeTile(64, 64, [](int, int) { return std::array<uint8_t, 4>{0, 0, 0, 0}; });
    const Rect bounds = OpaqueBoundsTiled(blank, 64, 64, Rect{0, 0, 64, 64}, 24);
    CHECK(bounds.w == 64);
    CHECK(bounds.h == 64);
  }

  SECTION("sits in the region's bottom-right corner and stays inside it") {
    // Anything past the edge would land in the neighbouring atlas cell.
    const Rect badge = DualBadgeRect(Rect{64, 0, 64, 64});
    CHECK(badge.w == 28);
    CHECK(badge.h == 28);
    CHECK(badge.x + badge.w == 128);
    CHECK(badge.y + badge.h == 64);
    const Rect small = DualBadgeRect(Rect{0, 0, 32, 32});
    CHECK(small.w == 14);
    CHECK(small.x + small.w == 32);
  }

  SECTION("shrinks the art into the badge, colour intact") {
    const Rect badge = DualBadgeRect(Rect{0, 0, 64, 64});
    const auto shrunk =
        ShrinkTiledRegionLinear(art, 64, 64, Rect{16, 16, 32, 32}, badge.w, badge.h);
    REQUIRE(shrunk.size() == size_t(badge.w) * badge.h * 4);
    const uint8_t* middle = shrunk.data() + (size_t(badge.h / 2) * badge.w + badge.w / 2) * 4;
    CHECK(middle[0] == 255);
    CHECK(middle[1] == 255);
    CHECK(middle[2] == 0);
    CHECK(middle[3] == 0);
  }

  SECTION("fits a non-square crop without stretching it") {
    const Rect box{36, 36, 28, 28};
    const Rect wide = FitSquare(box, Rect{0, 0, 40, 20});
    CHECK(wide.w == 28);
    CHECK(wide.h == 14);
    const Rect tall = FitSquare(box, Rect{0, 0, 20, 40});
    CHECK(tall.w == 14);
    CHECK(tall.h == 28);
  }
}

TEST_CASE("PromptModeForPlayers", "[keycap]") {
  using namespace fable2::gui;
  CHECK(PromptModeForPlayers(true, true) == kPromptKeycap);
  CHECK(PromptModeForPlayers(false, false) == kPromptController);
  CHECK(PromptModeForPlayers(true, false) == kPromptDual);
  CHECK(PromptModeForPlayers(false, true) == kPromptDual);
}
