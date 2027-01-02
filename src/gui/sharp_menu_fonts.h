// fable_2 - The game's menu fonts redrawn for the resolution in use.
//
// The .bft files (layout in src/core/photo_mode_font.h) are pictures of the letters of
// Maiandra GD, made for 720p. The file states the size of its own atlas and the glyph table
// holds fractions of it, so the game takes a larger atlas as it is. BuildFont draws one
// `scale` times larger from the TrueType file and keeps every width, so no text moves.
//
// Letters the TrueType file lacks (Cyrillic, some Central European ones, the gold coin that
// Fable has in place of '$') are enlarged from the game's own picture.
//
// Maiandra GD is a commercial font: it is read from the player's own system and never shipped,
// and neither are the files made from it.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <vector>

#include "photo_mode_font.h"
#include "stb_truetype.h"  // the implementation is in keycap_render.cpp

namespace fable2::sharpfonts {

using Bytes = std::vector<uint8_t>;

// At 1x the game's own pictures are already the right size.
inline constexpr int kMinScale = 2;
// The atlases sit in guest memory, about 4 MB together at 4x.
inline constexpr int kMaxScale = 4;

// The pixel shaders of outlined text (place names), the second with a coloured
// outline. Both take the outline from the texels one atlas pixel around, a step
// they read from kOutlineStep.
inline constexpr const char* kOutlineShaders[] = {"94C373AB309F37DB", "B6DE6FCA418C4484"};
inline constexpr const char* kOutlineStep = "c46.xy";

// The value of gpu.xenos.pixel_shader_constant_overrides that keeps the outline
// one 720p pixel wide in an atlas `scale` times larger.
inline std::string OutlineOverrides(int scale) {
  std::string text;
  for (const char* shader : kOutlineShaders) {
    if (!text.empty()) text += ';';
    text += std::string(shader) + ':' + kOutlineStep + '*' + std::to_string(std::min(scale, kMaxScale));
  }
  return text;
}

namespace detail {

inline void PutBe32(uint8_t* p, uint32_t v) {
  for (int i = 0; i < 4; ++i) p[i] = uint8_t(v >> (24 - 8 * i));
}

// The font tool gave 0x80-0x9F their Windows-1252 meaning. 0 where it has none.
inline int Unicode(int code) {
  static constexpr uint16_t k1252[32] = {
      0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
      0x2039, 0x0152, 0, 0x017D, 0, 0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013,
      0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178};
  return code >= 0x80 && code < 0xA0 ? k1252[code - 0x80] : code;
}

struct Image {
  int w = 0, h = 0;
  std::vector<uint8_t> px;
  Image(int width, int height) : w(width), h(height), px(size_t(width) * height) {}
  float At(int x, int y) const {
    return x < 0 || y < 0 || x >= w || y >= h ? 0.0f : px[size_t(y) * w + x] / 255.0f;
  }
};

struct Cell {
  int x0, y0, x1, y1;
};

// Coverage from which a texel counts as part of a letter, not of its soft edge.
inline constexpr float kInkThreshold = 0.35f;

// The horizontal extent of the ink in a cell, to a fraction of a pixel.
inline bool InkExtent(const Image& a, const Cell& c, float& left, float& right) {
  int first = -1, last = -1;
  float first_ink = 0, last_ink = 0;
  for (int x = c.x0; x < c.x1; ++x) {
    float ink = 0;
    for (int y = c.y0; y < c.y1; ++y) ink = std::max(ink, a.At(x, y));
    if (ink < kInkThreshold) continue;
    if (first < 0) first = x, first_ink = ink;
    last = x, last_ink = ink;
  }
  if (first < 0) return false;
  left = float(first - c.x0) + 1.0f - first_ink;
  right = float(last - c.x0) + last_ink;
  return true;
}

// The bottom of the ink in a cell: the baseline, for a letter that stands on it.
inline float InkBottom(const Image& a, const Cell& c) {
  for (int y = c.y1 - 1; y >= c.y0; --y) {
    float ink = 0;
    for (int x = c.x0; x < c.x1; ++x) ink = std::max(ink, a.At(x, y));
    if (ink >= kInkThreshold) return float(y - c.y0) + ink;
  }
  return 0.0f;
}

// Enlarges the game's own picture of a glyph (Catmull-Rom, then a steeper edge).
inline void Enlarge(const Image& from, const Cell& c, int scale, Image& to) {
  auto weights = [](float t, float w[4]) {
    w[0] = ((-0.5f * t + 1.0f) * t - 0.5f) * t;
    w[1] = (1.5f * t - 2.5f) * t * t + 1.0f;
    w[2] = ((-1.5f * t + 2.0f) * t + 0.5f) * t;
    w[3] = (0.5f * t - 0.5f) * t * t;
  };
  auto cell = [&](int x, int y) {  // the neighbouring glyphs do not bleed in
    return x < c.x0 || x >= c.x1 || y < c.y0 || y >= c.y1 ? 0.0f : from.At(x, y);
  };
  for (int y = c.y0 * scale; y < c.y1 * scale; ++y) {
    for (int x = c.x0 * scale; x < c.x1 * scale; ++x) {
      const float sx = (x + 0.5f) / scale - 0.5f, sy = (y + 0.5f) / scale - 0.5f;
      const int ix = int(std::floor(sx)), iy = int(std::floor(sy));
      float wx[4], wy[4], v = 0;
      weights(sx - ix, wx);
      weights(sy - iy, wy);
      for (int j = 0; j < 4; ++j)
        for (int i = 0; i < 4; ++i) v += wx[i] * wy[j] * cell(ix - 1 + i, iy - 1 + j);
      v = std::clamp((v - 0.5f) * scale * 0.6f + 0.5f, 0.0f, 1.0f);
      to.px[size_t(y) * to.w + x] = uint8_t(std::lround(v * 255.0f));
    }
  }
}

// One BC4 block, 16-bit byte-swapped as the console reads it.
inline void EncodeBc4(const uint8_t px[16], uint8_t out[8]) {
  int hi = *std::max_element(px, px + 16), lo = *std::min_element(px, px + 16);
  if (hi == lo) hi == 255 ? --lo : ++hi;  // hi > lo selects the eight-level palette
  int palette[8] = {hi, lo};
  for (int i = 1; i <= 6; ++i) palette[i + 1] = ((7 - i) * hi + i * lo) / 7;
  uint64_t bits = 0;
  for (int i = 0; i < 16; ++i) {
    int best = 0;
    for (int j = 1; j < 8; ++j)
      if (std::abs(palette[j] - px[i]) < std::abs(palette[best] - px[i])) best = j;
    bits |= uint64_t(best) << (3 * i);
  }
  uint8_t b[8] = {uint8_t(hi), uint8_t(lo)};
  for (int i = 0; i < 6; ++i) b[2 + i] = uint8_t(bits >> (8 * i));
  for (int i = 0; i < 8; i += 2) out[i] = b[i + 1], out[i + 1] = b[i];
}

// False for a file that is cut short, which stb_truetype would read past its end.
inline bool HasWholeTables(std::span<const uint8_t> ttf, size_t font) {
  using namespace gamefont::detail;
  if (font > ttf.size() || ttf.size() - font < 12) return false;
  const size_t tables = uint16_t(be16(&ttf[font + 4]));
  if (ttf.size() - font - 12 < tables * 16) return false;
  for (size_t i = 0; i < tables; ++i) {
    const uint8_t* entry = &ttf[font + 12 + i * 16];
    if (uint64_t(be32(entry + 8)) + be32(entry + 12) > ttf.size()) return false;
  }
  return true;
}

}  // namespace detail

// The game's font file with an atlas `scale` times larger, or nothing when a file is not what
// this code knows.
inline std::optional<Bytes> BuildFont(std::span<const uint8_t> bft, std::span<const uint8_t> ttf,
                                      int scale) {
  using namespace detail;
  using gamefont::detail::be32;
  constexpr size_t kTable = 25, kRecord = 22, kTextureHeader = 88;
  if (scale < kMinScale || scale > kMaxScale || bft.size() < kTable + 4 || be32(bft.data()) != 1) return {};
  const uint32_t line = be32(&bft[4]);
  const uint32_t glyphs = be32(&bft[21]);
  if (line == 0 || line > 128 || glyphs <= 'H' - 0x20 || glyphs > 4096) return {};
  const size_t map = kTable + glyphs * kRecord;
  if (bft.size() < map + 4) return {};
  const size_t codes = be32(&bft[map]);
  const size_t header = map + 4 + codes * 2;
  if (codes > 0x10000 || bft.size() < header + kTextureHeader) return {};
  const uint8_t* h = &bft[header];
  const uint32_t width = be32(h + 16), height = be32(h + 20);
  const size_t old_size = size_t(width) * height / 2;
  // Tiles are 128 pixels high: a texture of another height would be read past its end.
  if (width != gamefont::kAtlasWidth || height == 0 || height > 512 || height % 128 != 0 ||
      be32(h + 4) != old_size + 4 || be32(h + 84) != old_size ||
      bft.size() != header + kTextureHeader + old_size) {
    return {};
  }

  stbtt_fontinfo font{};
  if (ttf.size() < 16) return {};
  const int offset = stbtt_GetFontOffsetForIndex(ttf.data(), 0);
  if (offset < 0 || !HasWholeTables(ttf, size_t(offset)) || !stbtt_InitFont(&font, ttf.data(), offset)) return {};

  Image from{int(gamefont::kAtlasWidth), int(height)};
  for (int by = 0; by < from.h / 4; ++by) {
    for (int bx = 0; bx < from.w / 4; ++bx) {
      uint8_t px[16];
      gamefont::detail::bc4_block(h + kTextureHeader + gamefont::detail::tiled_offset(bx, by, from.w / 4), px);
      for (int y = 0; y < 4; ++y) std::memcpy(&from.px[size_t(by * 4 + y) * from.w + bx * 4], px + y * 4, 4);
    }
  }

  std::vector<int> code_of(glyphs, 0);
  for (size_t code = codes; code-- > 0;) {  // downwards: the lowest code of a glyph stays
    const uint16_t glyph = uint16_t(gamefont::detail::be16(&bft[map + 4 + code * 2]));
    const int unicode = Unicode(int(code));
    if (glyph < glyphs && unicode) code_of[glyph] = unicode;
  }

  Bytes out(bft.begin(), bft.begin() + header + kTextureHeader);
  std::vector<Cell> cells(glyphs);
  for (uint32_t i = 0; i < glyphs; ++i) {
    uint8_t* r = &out[kTable + i * kRecord];
    float uv[4];
    for (int k = 0; k < 4; ++k) {
      uv[k] = gamefont::detail::bef(r + 4 * k);
      if (!(uv[k] >= 0.0f && uv[k] <= 1.01f)) return {};
    }
    // The font tool wrote pixel / (size - 1); an exact fraction puts the larger cell right.
    const float sx = float(from.w), sy = float(from.h);
    Cell& c = cells[i];
    c = {int(std::lround(uv[0] * (sx - 1))), int(std::lround(uv[1] * (sy - 1))),
         std::min(int(std::lround(uv[2] * (sx - 1))), from.w),
         std::min(int(std::lround(uv[3] * (sy - 1))), from.h)};
    // The game draws a glyph one 720p pixel larger than its cell and takes half an atlas pixel
    // more on every side. Those are smaller here, so the rest of that margin goes in the table.
    const float margin = 0.5f - 0.5f / scale;
    const float exact[4] = {(c.x0 - margin) / sx, (c.y0 - margin) / sy, (c.x1 + margin) / sx,
                            (c.y1 + margin) / sy};
    for (int k = 0; k < 4; ++k) {
      uint32_t bits;
      std::memcpy(&bits, &exact[k], 4);
      PutBe32(r + 4 * k, bits);
    }
  }

  Image to(from.w * scale, from.h * scale);
  // 25, 21 and 18 pixels to the em for lines of 32, 27 and 24.
  constexpr float kEmPerLine = 0.77f;
  const float em = float(std::lround(line * kEmPerLine)) * scale;
  const float s = stbtt_ScaleForMappingEmToPixels(&font, em);
  const float baseline = InkBottom(from, cells['H' - 0x20]) * scale;
  for (uint32_t i = 0; i < glyphs; ++i) {
    const Cell& c = cells[i];
    const int cw = (c.x1 - c.x0) * scale, ch = (c.y1 - c.y0) * scale;
    float left, right;
    if (cw <= 0 || ch <= 0 || !InkExtent(from, c, left, right)) continue;
    const int glyph = code_of[i] && code_of[i] != '$' ? stbtt_FindGlyphIndex(&font, code_of[i]) : 0;
    int gx0, gy0, gx1, gy1;
    if (!glyph || !stbtt_GetGlyphBox(&font, glyph, &gx0, &gy0, &gx1, &gy1) || gx1 <= gx0 ||
        !(float(gy1 - gy0) * s <= float(to.h))) {
      Enlarge(from, c, scale, to);
      continue;
    }
    // The font's own width centred on the old ink; squeezed only when the cell is narrower.
    const float ink = float(gx1 - gx0);
    const float x_scale = std::min(s, float(cw) / ink);
    const float x = std::clamp((left + right) * 0.5f * scale - ink * x_scale * 0.5f, 0.0f,
                               std::max(float(cw) - ink * x_scale, 0.0f)) - gx0 * x_scale;
    int bx0, by0, bx1, by1;
    const float shift_y = baseline - std::floor(baseline);
    stbtt_GetGlyphBitmapBoxSubpixel(&font, glyph, x_scale, s, x, shift_y, &bx0, &by0, &bx1, &by1);
    Image drawn(std::max(bx1 - bx0, 1), std::max(by1 - by0, 1));
    stbtt_MakeGlyphBitmapSubpixel(&font, drawn.px.data(), drawn.w, drawn.h, drawn.w, x_scale, s, x, shift_y, glyph);
    const int top = int(std::floor(baseline)) + by0;
    for (int y = std::max(0, -top); y < drawn.h && top + y < ch; ++y)
      for (int dx = std::max(0, -bx0); dx < drawn.w && bx0 + dx < cw; ++dx)
        to.px[size_t(c.y0 * scale + top + y) * to.w + c.x0 * scale + bx0 + dx] = drawn.px[size_t(y) * drawn.w + dx];
  }

  const size_t size = size_t(to.w) * to.h / 2;
  uint8_t* nh = &out[header];
  PutBe32(nh + 4, uint32_t(size + 4));
  PutBe32(nh + 16, uint32_t(to.w));
  PutBe32(nh + 20, uint32_t(to.h));
  PutBe32(nh + 84, uint32_t(size));
  out.resize(out.size() + size);
  uint8_t* texture = &out[header + kTextureHeader];
  for (int by = 0; by < to.h / 4; ++by) {
    for (int bx = 0; bx < to.w / 4; ++bx) {
      uint8_t px[16];
      for (int y = 0; y < 4; ++y) std::memcpy(px + y * 4, &to.px[size_t(by * 4 + y) * to.w + bx * 4], 4);
      EncodeBc4(px, texture + gamefont::detail::tiled_offset(bx, by, to.w / 4));
    }
  }
  return out;
}

// Far above the size of these files, so that a wrong one is not read into memory.
inline constexpr uintmax_t kMaxFileSize = 16 * 1024 * 1024;

inline Bytes ReadFile(const std::filesystem::path& path) {
  std::error_code ec;
  if (std::filesystem::file_size(path, ec) > kMaxFileSize) return {};  // also when it fails
  std::ifstream in(path, std::ios::binary);
  return Bytes(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// Maiandra GD on this computer: a copy next to the game first, then the system's fonts.
inline std::filesystem::path FindTypeface(const std::filesystem::path& exe_folder) {
  std::vector<std::filesystem::path> folders = {exe_folder / "assets" / "fonts"};
#ifdef _WIN32
  if (const char* windows = std::getenv("WINDIR")) folders.push_back(std::filesystem::path(windows) / "Fonts");
  // Wide: it holds the user name, which the ANSI code page may not be able to spell.
  if (const wchar_t* local = ::_wgetenv(L"LOCALAPPDATA"))
    folders.push_back(std::filesystem::path(local) / "Microsoft" / "Windows" / "Fonts");
#else
  if (const char* home = std::getenv("HOME")) folders.push_back(std::filesystem::path(home) / ".local/share/fonts");
#endif
  std::error_code ec;
  for (const auto& folder : folders)
    for (const char* name : {"MAIAN.TTF", "maian.ttf"})
      if (std::filesystem::is_regular_file(folder / name, ec)) return folder / name;
  return {};
}

// Empties `folder` and writes the fonts of every language on the disc under x<scale> in it, laid
// out as the game folder is. Returns that folder, to be laid over the game, or nothing when there
// is no font to replace.
inline std::filesystem::path Prepare(const std::filesystem::path& game_root,
                                     const std::filesystem::path& typeface,
                                     const std::filesystem::path& folder, int scale) {
  const std::filesystem::path root = folder / ("x" + std::to_string(std::min(scale, kMaxScale)));
  const Bytes ttf = ReadFile(typeface);
  std::error_code ec;
  std::filesystem::remove_all(folder, ec);
  bool any = false;
  for (const auto& language : gamefont::LanguageFolders(game_root)) {
    for (const char* name : gamefont::kSizeFile) {
      const auto source = language / "fonts" / name;
      if (!std::filesystem::is_regular_file(source, ec)) continue;
      const auto built = BuildFont(ReadFile(source), ttf, std::min(scale, kMaxScale));
      if (!built) continue;
      const auto target = root / source.lexically_relative(game_root);
      std::filesystem::create_directories(target.parent_path(), ec);
      std::ofstream file(target, std::ios::binary);
      file.write(reinterpret_cast<const char*>(built->data()), std::streamsize(built->size()));
      file.close();
      if (file) any = true;
      else std::filesystem::remove(target, ec);
    }
  }
  return any ? root : std::filesystem::path{};
}

}  // namespace fable2::sharpfonts
