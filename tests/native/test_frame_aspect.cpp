// Screenshot shape (src/diagnostics/fable2_frame_aspect.h): the size a captured
// frame shows at, and the one-axis shrink to it. No game or GPU needed.
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

#include "catch_amalgamated.hpp"
#include "fable2_frame_aspect.h"

namespace {

using namespace fable2::framecapture;

// A width x height RGB frame where every pixel of row y (or column x) has the
// given grey value.
std::vector<uint8_t> Rows(int width, const std::vector<uint8_t>& greys) {
  std::vector<uint8_t> rgb;
  for (uint8_t g : greys)
    for (int x = 0; x < width; ++x) rgb.insert(rgb.end(), {g, g, g});
  return rgb;
}
std::vector<uint8_t> Columns(int height, const std::vector<uint8_t>& greys) {
  std::vector<uint8_t> rgb;
  for (int y = 0; y < height; ++y)
    for (uint8_t g : greys) rgb.insert(rgb.end(), {g, g, g});
  return rgb;
}

}  // namespace

TEST_CASE("DisplaySize", "[frame-aspect]") {
  SECTION("shrinks the height of a 16:9 frame shown on a wider screen") {
    const Size s = DisplaySize(3840, 2160, 3440.0 / 1440.0);  // 2.39:1, measured in the game
    CHECK(s.width == 3840);
    CHECK(s.height == 1607);
    const Size super = DisplaySize(3840, 2160, 32.0 / 9.0);
    CHECK(super.width == 3840);
    CHECK(super.height == 1080);
  }

  SECTION("shrinks the width of a 16:9 frame shown on a narrower screen") {
    const Size s = DisplaySize(3840, 2160, 4.0 / 3.0);
    CHECK(s.width == 2880);
    CHECK(s.height == 2160);
  }

  SECTION("keeps a frame shown at its own shape") {
    const Size s = DisplaySize(3840, 2160, 16.0 / 9.0);
    CHECK(s.width == 3840);
    CHECK(s.height == 2160);
  }

  SECTION("keeps a frame within a pixel of the screen's shape") {
    const Size s = DisplaySize(3840, 2160, 3840.0 / 2159.4);
    CHECK(s.width == 3840);
    CHECK(s.height == 2160);
  }

  SECTION("keeps the frame when fit-to-window is off or the aspect is unusable") {
    for (double aspect : {0.0, -1.5, std::numeric_limits<double>::quiet_NaN(),
                          std::numeric_limits<double>::infinity()}) {
      const Size s = DisplaySize(3840, 2160, aspect);
      CHECK(s.width == 3840);
      CHECK(s.height == 2160);
    }
  }

  SECTION("never makes a side larger, nor smaller than one pixel") {
    const Size wide = DisplaySize(100, 10, 1e9);
    CHECK(wide.width == 100);
    CHECK(wide.height == 1);
    const Size tall = DisplaySize(100, 10, 1e-9);
    CHECK(tall.width == 1);
    CHECK(tall.height == 10);
  }

  SECTION("keeps an empty frame") {
    const Size s = DisplaySize(0, 0, 2.0);
    CHECK(s.width == 0);
    CHECK(s.height == 0);
  }
}

TEST_CASE("ShrinkRgb", "[frame-aspect]") {
  SECTION("averages whole rows when halving the height") {
    const auto out = ShrinkRgb(Rows(2, {0, 100, 200, 250}), 2, 4, {2, 2});
    CHECK(out == Rows(2, {50, 225}));
  }

  SECTION("weights rows by how much of each an output row covers") {
    // 3 rows into 2: each output row covers 1.5 input rows.
    const auto out = ShrinkRgb(Rows(1, {0, 90, 180}), 1, 3, {1, 2});
    CHECK(out == Rows(1, {30, 150}));  // (0 + 90 / 2) / 1.5, (90 / 2 + 180) / 1.5
  }

  SECTION("shrinks columns the same way") {
    const auto out = ShrinkRgb(Columns(2, {0, 90, 180}), 3, 2, {2, 2});
    CHECK(out == Columns(2, {30, 150}));
  }

  SECTION("keeps a flat colour flat at the 2.39:1 ratio") {
    const std::vector<uint8_t> grey(static_cast<size_t>(64) * 36 * 3, 77);
    const Size to = DisplaySize(64, 36, 3440.0 / 1440.0);
    const auto out = ShrinkRgb(grey, 64, 36, to);
    REQUIRE(out.size() == static_cast<size_t>(to.width) * to.height * 3);
    CHECK(out == std::vector<uint8_t>(out.size(), 77));
  }

  SECTION("keeps each colour channel apart") {
    const std::vector<uint8_t> two_rows = {10, 20, 30, 50, 60, 70};  // 1x2
    CHECK(ShrinkRgb(two_rows, 1, 2, {1, 1}) == std::vector<uint8_t>{30, 40, 50});
  }

  SECTION("returns the input when the target isn't a one-axis shrink") {
    const auto rgb = Rows(2, {1, 2, 3, 4});
    CHECK(ShrinkRgb(rgb, 2, 4, {2, 4}) == rgb);  // same size
    CHECK(ShrinkRgb(rgb, 2, 4, {1, 2}) == rgb);  // both axes
    CHECK(ShrinkRgb(rgb, 2, 4, {2, 8}) == rgb);  // larger
    CHECK(ShrinkRgb(rgb, 2, 4, {2, 0}) == rgb);  // empty
    CHECK(ShrinkRgb(rgb, 2, 5, {2, 2}) == rgb);  // wrong buffer size
  }
}
