// The menu fonts redrawn for a higher resolution (src/gui/sharp_menu_fonts.h), on a made-up
// .bft and the bundled Google Sans. No game files or GPU needed.
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#undef STB_TRUETYPE_IMPLEMENTATION

#include "catch_amalgamated.hpp"
#include "sharp_menu_fonts.h"

namespace {

using fable2::sharpfonts::BuildFont;
using fable2::sharpfonts::Bytes;
using fable2::sharpfonts::detail::PutBe32;
using fable2::gamefont::detail::be32;
using fable2::gamefont::detail::bef;

constexpr size_t kTable = 25, kRecord = 22, kHeader = 88;
constexpr uint32_t kGlyphs = 95, kWidth = 512, kHeight = 256, kLine = 27, kCell = 16;

size_t HeaderAt() { return kTable + kGlyphs * kRecord + 4 + 127 * 2; }

// 95 glyphs in cells of 16 x 27, each a solid box of ink 10 wide that stands on row 21.
Bytes MakeFont() {
  Bytes f(HeaderAt() + kHeader + kWidth * kHeight / 2);
  PutBe32(&f[0], 1);
  PutBe32(&f[4], kLine);
  PutBe32(&f[21], kGlyphs);
  fable2::sharpfonts::detail::Image atlas(kWidth, kHeight);
  for (uint32_t i = 0; i < kGlyphs; ++i) {
    const uint32_t x = i % 32 * kCell, y = i / 32 * kLine;
    const float uv[4] = {x / 511.0f, y / 255.0f, (x + kCell - 1) / 511.0f, (y + kLine) / 255.0f};
    for (int k = 0; k < 4; ++k) {
      uint32_t bits;
      std::memcpy(&bits, &uv[k], 4);
      PutBe32(&f[kTable + i * kRecord + k * 4], bits);
    }
    f[kTable + i * kRecord + 21] = uint8_t(i + 1);  // the advance
    if (i == 0) continue;                           // the space
    for (uint32_t py = 5; py < 21; ++py)
      for (uint32_t px = 2; px < 12; ++px) atlas.px[(y + py) * kWidth + x + px] = 255;
  }
  PutBe32(&f[kTable + kGlyphs * kRecord], 127);
  for (int code = 0x20; code < 127; ++code) f[HeaderAt() - 127 * 2 + code * 2 + 1] = uint8_t(code - 0x20);
  uint8_t* h = &f[HeaderAt()];
  PutBe32(h + 4, kWidth * kHeight / 2 + 4);
  PutBe32(h + 16, kWidth);
  PutBe32(h + 20, kHeight);
  PutBe32(h + 84, kWidth * kHeight / 2);
  for (uint32_t by = 0; by < kHeight / 4; ++by)
    for (uint32_t bx = 0; bx < kWidth / 4; ++bx) {
      uint8_t px[16];
      for (int y = 0; y < 4; ++y) std::memcpy(px + y * 4, &atlas.px[(by * 4 + y) * kWidth + bx * 4], 4);
      fable2::sharpfonts::detail::EncodeBc4(
          px, h + kHeader + fable2::gamefont::detail::tiled_offset(bx, by, kWidth / 4));
    }
  return f;
}

Bytes Typeface() {
  return fable2::sharpfonts::ReadFile("assets/fonts/Google Sans/GoogleSans-VariableFont_GRAD,opsz,wght.ttf");
}

// The ink in a glyph's cell of the finished atlas, in 720p pixels.
float Ink(const Bytes& f, char c, int scale) {
  const uint8_t* r = &f[kTable + (c - 0x20) * kRecord];
  const uint8_t* texture = &f[HeaderAt() + kHeader];
  const int w = kWidth * scale, h = kHeight * scale;
  const int x0 = int(std::ceil(bef(r) * w)), y0 = int(std::ceil(bef(r + 4) * h)), x1 = int(bef(r + 8) * w), y1 = int(bef(r + 12) * h);
  float sum = 0;
  for (int y = std::max(y0, 0); y < y1; ++y)
    for (int x = std::max(x0, 0); x < x1; ++x) {
      uint8_t px[16];
      fable2::gamefont::detail::bc4_block(
          texture + fable2::gamefont::detail::tiled_offset(x / 4, y / 4, w / 4), px);
      sum += px[y % 4 * 4 + x % 4] / 255.0f;
    }
  return sum / float(scale * scale);
}

}  // namespace

TEST_CASE("Photo mode reads the menu fonts at any scale", "[sharp-fonts]") {
  namespace gf = fable2::gamefont;
  const Bytes source = MakeFont();
  const auto path = std::filesystem::temp_directory_path() / "fable2-sharp-font.bft";
  auto load = [&](const Bytes& bytes) {
    std::ofstream(path, std::ios::binary)
        .write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    const bool ok = gf::Load(path, gf::kNormal);
    std::filesystem::remove(path);
    return ok;
  };
  REQUIRE(load(source));
  const gf::Font original = gf::font(gf::kNormal);
  CHECK(original.scale == 1);
  CHECK(original.coverage.size() == size_t(kWidth) * original.atlas_rows);

  for (int scale : {2, 3, 4}) {
    const auto built = BuildFont(source, Typeface(), scale);
    REQUIRE(built);
    REQUIRE(load(*built));
    const gf::Font& f = gf::font(gf::kNormal);
    CHECK(f.scale == scale);
    CHECK(f.atlas_rows == original.atlas_rows);
    REQUIRE(f.coverage.size() == original.coverage.size() * scale * scale);
    REQUIRE(f.glyphs.size() == original.glyphs.size());
    for (size_t i = 0; i < f.glyphs.size(); ++i) {
      CHECK(f.glyphs[i].u0 == original.glyphs[i].u0);
      CHECK(f.glyphs[i].v0 == original.glyphs[i].v0);
      CHECK(f.glyphs[i].u1 == original.glyphs[i].u1);
      CHECK(f.glyphs[i].v1 == original.glyphs[i].v1);
      CHECK(f.glyphs[i].advance == original.glyphs[i].advance);
    }
    // The middle of the coin, which is enlarged from the original, is solid ink.
    const gf::Glyph& coin = f.glyphs['$' - 0x20];
    CHECK(f.coverage[size_t(coin.v0 + 13) * scale * kWidth * scale + size_t(coin.u0 + 7) * scale] == 255);
  }

  CHECK_FALSE(load(Bytes(source.begin(), source.end() - 1)));
  CHECK_FALSE(load(Bytes(source.begin(), source.begin() + 10)));
  Bytes many = source;
  PutBe32(&many[21], 0xFFFFFFFF);
  CHECK_FALSE(load(many));
}

TEST_CASE("BuildFont", "[sharp-fonts]") {
  const Bytes source = MakeFont();
  const Bytes ttf = Typeface();
  REQUIRE(ttf.size() > 1000);

  SECTION("states the larger atlas and keeps the widths") {
    for (int scale : {2, 3, 4}) {
      const auto out = BuildFont(source, ttf, scale);
      REQUIRE(out);
      const uint8_t* h = &(*out)[HeaderAt()];
      const uint32_t size = kWidth * kHeight / 2 * scale * scale;
      CHECK(be32(h + 16) == kWidth * scale);
      CHECK(be32(h + 20) == kHeight * scale);
      CHECK(be32(h + 4) == size + 4);
      CHECK(be32(h + 84) == size);
      CHECK(out->size() == HeaderAt() + kHeader + size);
      for (uint32_t i = 0; i < kGlyphs; ++i)
        CHECK(std::memcmp(&(*out)[kTable + i * kRecord + 16], &source[kTable + i * kRecord + 16], 6) == 0);
    }
  }

  SECTION("draws letters from the TrueType file and keeps the coin and the space") {
    const auto out = BuildFont(source, ttf, 3);
    REQUIRE(out);
    const float box = Ink(source, 'A', 1);
    CHECK(Ink(*out, '$', 3) == Catch::Approx(box).margin(box * 0.05));
    CHECK(Ink(*out, 'l', 3) > box * 0.05f);
    CHECK(Ink(*out, 'l', 3) < box * 0.6f);
    CHECK(Ink(*out, ' ', 3) == Catch::Approx(0.0).margin(0.01));
  }

  SECTION("keeps the game's picture of a letter that the TrueType file makes far too large") {
    Bytes huge = ttf;
    const std::string tag = "head";
    const auto entry = std::search(huge.begin(), huge.end(), tag.begin(), tag.end());
    REQUIRE(entry != huge.end());
    uint8_t* head = &huge[be32(&*entry + 8)];
    head[18] = head[19] = 0;  // no units to the em: an endless scale
    const auto out = BuildFont(source, huge, 3);
    REQUIRE(out);
    const float box = Ink(source, 'A', 1);
    CHECK(Ink(*out, 'l', 3) == Catch::Approx(box).margin(box * 0.05));
  }

  SECTION("widens the cells so that a glyph is not drawn wider than before") {
    // The game takes half an atlas pixel more on every side: with the table's own margin that
    // makes half a 720p pixel at any scale.
    for (int scale : {2, 3, 4}) {
      const auto out = BuildFont(source, ttf, scale);
      REQUIRE(out);
      const uint8_t* r = &(*out)[kTable + ('A' - 0x20) * kRecord];
      const uint32_t x = ('A' - 0x20) % 32 * kCell;
      CHECK(bef(r) * kWidth - 0.5f / scale == Catch::Approx(x - 0.5).margin(0.001));
      CHECK(bef(r + 8) * kWidth + 0.5f / scale == Catch::Approx(x + kCell - 1 + 0.5).margin(0.001));
    }
  }

  SECTION("refuses what it does not know") {
    CHECK_FALSE(BuildFont(source, ttf, 1));
    CHECK_FALSE(BuildFont(source, ttf, 5));
    CHECK_FALSE(BuildFont(source, Bytes{}, 3));
    CHECK_FALSE(BuildFont(source, Bytes(ttf.begin(), ttf.begin() + 20), 3));
    CHECK_FALSE(BuildFont(source, Bytes(ttf.begin(), ttf.begin() + ttf.size() / 2), 3));
    CHECK_FALSE(BuildFont(Bytes(source.begin(), source.end() - 1), ttf, 3));
    CHECK_FALSE(BuildFont(Bytes(source.begin(), source.begin() + 20), ttf, 3));
    Bytes wide = source;
    PutBe32(&wide[HeaderAt() + 16], 1024);
    CHECK_FALSE(BuildFont(wide, ttf, 3));
    Bytes low = source;  // less than one tile high
    low.resize(HeaderAt() + kHeader + kWidth * 32 / 2);
    PutBe32(&low[HeaderAt() + 4], kWidth * 32 / 2 + 4);
    PutBe32(&low[HeaderAt() + 20], 32);
    PutBe32(&low[HeaderAt() + 84], kWidth * 32 / 2);
    CHECK_FALSE(BuildFont(low, ttf, 3));
    Bytes many = source;
    PutBe32(&many[21], 0xFFFFFFFF);
    CHECK_FALSE(BuildFont(many, ttf, 3));
  }
}

TEST_CASE("Prepare", "[sharp-fonts]") {
  namespace fs = std::filesystem;
  const fs::path temp = fs::temp_directory_path() / "fable2-sharp-fonts";
  const fs::path typeface = "assets/fonts/Google Sans/GoogleSans-VariableFont_GRAD,opsz,wght.ttf";
  const Bytes source = MakeFont();
  fs::remove_all(temp);
  for (const char* language : {"de-de", "it-it"}) {
    const fs::path fonts = temp / "game" / "data" / "language" / language / "fonts";
    fs::create_directories(fonts);
    std::ofstream(fonts / "gui_large.bft", std::ios::binary)
        .write(reinterpret_cast<const char*>(source.data()), std::streamsize(source.size()));
    std::ofstream(fonts / "gui_small.bft") << "not a font";
  }
  const fs::path cache = temp / "cache";
  fs::create_directories(cache / "x2");  // an earlier start at another scale

  CHECK(fable2::sharpfonts::Prepare(temp / "game", temp / "missing.ttf", cache, 3).empty());
  const fs::path root = fable2::sharpfonts::Prepare(temp / "game", typeface, cache, 8);
  CHECK(root == cache / "x4");
  CHECK_FALSE(fs::exists(cache / "x2"));
  for (const char* language : {"de-de", "it-it"}) {
    const fs::path fonts = root / "data" / "language" / language / "fonts";
    CHECK(fs::file_size(fonts / "gui_large.bft") == HeaderAt() + kHeader + kWidth * kHeight / 2 * 16);
    CHECK_FALSE(fs::exists(fonts / "gui_small.bft"));
  }
  fs::remove_all(temp);
}

#ifdef _WIN32
TEST_CASE("FindTypeface", "[sharp-fonts]") {
  namespace fs = std::filesystem;
  // A user name that no single ANSI code page can spell.
  const fs::path temp = fs::temp_directory_path() / L"fable2-typeface-\u5C71\u0416\u00E8";
  const fs::path fonts = temp / "Microsoft" / "Windows" / "Fonts";
  fs::create_directories(fonts);
  std::ofstream(fonts / "MAIAN.TTF") << "a font";
  const std::wstring windir = ::_wgetenv(L"WINDIR"), local = ::_wgetenv(L"LOCALAPPDATA");
  ::_wputenv_s(L"WINDIR", temp.c_str());  // the real one can hold the font too
  ::_wputenv_s(L"LOCALAPPDATA", temp.c_str());
  const fs::path found = fable2::sharpfonts::FindTypeface(temp);
  ::_wputenv_s(L"WINDIR", windir.c_str());
  ::_wputenv_s(L"LOCALAPPDATA", local.c_str());
  CHECK(found == fonts / "MAIAN.TTF");
  fs::remove_all(temp);
}
#endif

TEST_CASE("OutlineOverrides", "[sharp-fonts]") {
  CHECK(fable2::sharpfonts::OutlineOverrides(3) == "94C373AB309F37DB:c46.xy*3;B6DE6FCA418C4484:c46.xy*3");
  // Above the largest atlas the step is that atlas's.
  CHECK(fable2::sharpfonts::OutlineOverrides(8) == fable2::sharpfonts::OutlineOverrides(4));
}
