// fable_2 - The game's own GUI font for host-drawn overlays (photo mode).
//
// Fable 2 ships its menu typeface in three sizes, data/language/<lang>/fonts/
// gui_large.bft (32 px line on the game's 720p canvas), gui_normal.bft (27 px)
// and gui_small.bft (24 px). Each .bft:
//   +0   u32 version (1), u32 line height (32), u32 400, 9 bytes of font
//        metrics, u32 glyph count (307) at 21
//   +25  glyph records, 22 bytes each, big-endian:
//          f32 u0, v0, u1, v1   (pixel / (size - 1) on the atlas)
//          s16 bearing, width, advance   (pixels)
//        Glyph i is character 0x20 + i for printable ASCII; the extended
//        Latin glyphs follow (degree sign = 120, right quote = 101, em dash = 105).
//   then u32 count, one u16 glyph index per character code, and an 88-byte
//        texture header: width at 16, height at 20, data size at 84
//   end: BC4 (one channel) atlas, Xbox 360 tiled, 16-bit byte-swapped, 512 x H
//        (H = 512 for large, 256 for normal / small), or a whole number of times
//        that in the files of src/gui/sharp_menu_fonts.h.
// The files are read from the user's own game data at startup; nothing from
// them is shipped. Text is drawn with the font whose size matches and scaled
// with the window height exactly like the game's own text (1:1 at 720p). The atlas rows the glyphs use go into ImGui's font atlas as a
// custom rectangle (white, alpha = coverage), so text drawn with it batches
// with the rest of the overlay.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <imgui.h>

namespace fable2::gamefont {

// Width of the game's own atlases.
inline constexpr uint32_t kAtlasWidth = 512;

struct Glyph {
  float u0 = 0, v0 = 0, u1 = 0, v1 = 0;  // pixels of the 720p atlas
  int16_t bearing = 0, width = 0, advance = 0;
  bool valid = false;
};

struct Font {
  bool loaded = false;
  int scale = 1;  // atlas pixels per 720p pixel
  int line_height = 32;
  std::vector<Glyph> glyphs;
  int atlas_rows = 0;                  // 720p atlas rows copied (0..atlas_rows)
  std::vector<uint8_t> coverage;       // 512 x atlas_rows, times scale on both sides
  ImFontAtlas* atlas = nullptr;
  ImFontAtlasRectId rect_id = ImFontAtlasRectId_Invalid;
  std::string error;
};

// The three sizes the game uses, by line height on its 720p canvas.
enum Size { kLarge = 0, kNormal = 1, kSmall = 2, kSizeCount = 3 };
inline constexpr float kSizePx[kSizeCount] = {32.0f, 27.0f, 24.0f};
inline constexpr const char* kSizeFile[kSizeCount] = {"gui_large.bft", "gui_normal.bft", "gui_small.bft"};

inline Font& font(int i = kLarge) {
  static Font f[kSizeCount];
  return f[std::clamp(i, 0, kSizeCount - 1)];
}

namespace detail {

inline uint32_t be32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}
inline int16_t be16(const uint8_t* p) { return int16_t((uint16_t(p[0]) << 8) | p[1]); }
inline float bef(const uint8_t* p) {
  const uint32_t b = be32(p);
  float f;
  std::memcpy(&f, &b, 4);
  return f;
}

// XGAddress2DTiledOffset for a block-compressed surface (8-byte blocks).
inline uint32_t tiled_offset(uint32_t x, uint32_t y, uint32_t width_blocks) {
  constexpr uint32_t log_bpp = 3;
  const uint32_t aligned = (width_blocks + 31) & ~31u;
  const uint32_t macro = ((x >> 5) + (y >> 5) * (aligned >> 5)) << (log_bpp + 7);
  const uint32_t micro = ((x & 7) + ((y & 0xE) << 2)) << log_bpp;
  const uint32_t offset = macro + ((micro & ~0xFu) << 1) + (micro & 0xF) + ((y & 1) << 4);
  return ((offset & ~0x1FFu) << 3) + ((y & 16) << 7) + ((offset & 0x1C0) << 2) +
         (((((y & 8) >> 2) + (x >> 3)) & 3) << 6) + (offset & 0x3F);
}

inline void bc4_block(const uint8_t* src, uint8_t out[16]) {
  uint8_t b[8];
  for (int i = 0; i < 8; i += 2) {  // 16-bit byte swap (Xbox 360)
    b[i] = src[i + 1];
    b[i + 1] = src[i];
  }
  const int a0 = b[0], a1 = b[1];
  int pal[8] = {a0, a1};
  if (a0 > a1) {
    for (int i = 1; i <= 6; ++i) pal[i + 1] = ((7 - i) * a0 + i * a1) / 7;
  } else {
    for (int i = 1; i <= 4; ++i) pal[i + 1] = ((5 - i) * a0 + i * a1) / 5;
    pal[6] = 0;
    pal[7] = 255;
  }
  uint64_t bits = 0;
  for (int i = 0; i < 6; ++i) bits |= uint64_t(b[2 + i]) << (8 * i);
  for (int i = 0; i < 16; ++i) out[i] = uint8_t(pal[(bits >> (3 * i)) & 7]);
}

}  // namespace detail

// GlyphIndex gives no index above the degree sign's.
inline constexpr uint32_t kGlyphsUsed = 121;

// Parse the .bft and decode the atlas rows the glyphs use.
inline bool Load(const std::filesystem::path& path, int which = kLarge) {
  Font& f = font(which);
  f = Font{};
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    f.error = "not found: " + path.string();
    return false;
  }
  std::vector<uint8_t> d((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  constexpr size_t kRec = 22, kFirst = 25, kTextureHeader = 88;
  constexpr uint32_t kMaxGlyphs = 4096, kMaxAtlasSize = 4096;
  const auto bad_layout = [&f] {
    f.error = "unexpected file layout";
    return false;
  };
  if (d.size() < kFirst || detail::be32(d.data()) != 1) return bad_layout();
  f.line_height = int(detail::be32(d.data() + 4));
  const uint32_t slots = detail::be32(d.data() + 21);
  const size_t map = kFirst + size_t(slots) * kRec;
  if (f.line_height <= 0 || slots > kMaxGlyphs || d.size() < map + 4) return bad_layout();
  const size_t header = map + 4 + size_t(detail::be32(d.data() + map)) * 2;
  if (d.size() < header + kTextureHeader) return bad_layout();
  const uint32_t tex_w = detail::be32(d.data() + header + 16);
  const uint32_t tex_h = detail::be32(d.data() + header + 20);
  const size_t kTex = size_t(tex_w) * tex_h / 2;
  if (tex_w < kAtlasWidth || tex_w > kMaxAtlasSize || tex_w % kAtlasWidth != 0 || tex_h == 0 ||
      tex_h > kMaxAtlasSize || tex_h % (tex_w / 16) != 0 || d.size() != header + kTextureHeader + kTex) {
    return bad_layout();
  }
  f.scale = int(tex_w / kAtlasWidth);
  const int rows = int(tex_h) / f.scale;
  // The font tool wrote texel coordinates as pixel / (size - 1); scaling by
  // size instead drifts up to a pixel across the atlas and clips glyphs. The
  // redrawn fonts hold pixel / size, give or take a margin that rounds away.
  const float uscale = float(f.scale > 1 ? kAtlasWidth : kAtlasWidth - 1);
  const float vscale = float(f.scale > 1 ? rows : rows - 1);
  int max_row = 0;
  for (uint32_t i = 0; i < std::min(slots, kGlyphsUsed); ++i) {
    const uint8_t* r = d.data() + kFirst + i * kRec;
    Glyph g;
    g.u0 = std::round(detail::bef(r) * uscale);
    g.v0 = std::round(detail::bef(r + 4) * vscale);
    g.u1 = std::round(detail::bef(r + 8) * uscale);
    g.v1 = std::round(detail::bef(r + 12) * vscale);
    g.bearing = detail::be16(r + 16);
    g.width = detail::be16(r + 18);
    g.advance = detail::be16(r + 20);
    // Unused slots are filler bytes: reject anything off the atlas.
    g.valid = g.u0 >= 0 && g.u1 <= 512.5f && g.v0 >= 0 && g.v1 <= vscale + 0.5f && g.u1 >= g.u0 &&
              g.v1 > g.v0 && g.advance > 0 && g.advance < 128;
    if (!g.valid) break;
    max_row = std::max(max_row, int(g.v1 + 1.0f));
    f.glyphs.push_back(g);
  }
  if (f.glyphs.size() < 95) {
    f.error = "too few glyphs (" + std::to_string(f.glyphs.size()) + ")";
    return false;
  }
  f.atlas_rows = std::min(max_row, rows);
  const int copied = f.atlas_rows * f.scale;
  f.coverage.assign(size_t(tex_w) * copied, 0);
  const uint8_t* tex = d.data() + d.size() - kTex;
  for (uint32_t by = 0; by * 4 < uint32_t(copied); ++by) {
    for (uint32_t bx = 0; bx < tex_w / 4; ++bx) {
      const uint32_t off = detail::tiled_offset(bx, by, tex_w / 4);
      if (off + 8 > kTex) continue;
      uint8_t px[16];
      detail::bc4_block(tex + off, px);
      for (int y = 0; y < 4; ++y) {
        const int row = int(by * 4) + y;
        if (row >= copied) break;
        std::memcpy(&f.coverage[size_t(row) * tex_w + bx * 4], px + y * 4, 4);
      }
    }
  }
  f.loaded = true;
  return true;
}

// The folders that can hold the menu fonts: English first, then the others by
// name. A disc holds only its own languages (GOTY Italy: it-it).
inline std::vector<std::filesystem::path> LanguageFolders(const std::filesystem::path& root) {
  const std::filesystem::path base = root / "data" / "language";
  std::vector<std::filesystem::path> folders = {base / "en-uk", base / "en-us", base / "en"};
  const auto english = std::ptrdiff_t(folders.size());
  std::error_code ec;
  for (std::filesystem::directory_iterator it(base, ec), end; !ec && it != end; it.increment(ec)) {
    if (std::ranges::find(folders, it->path()) == folders.end()) folders.push_back(it->path());
  }
  std::sort(folders.begin() + english, folders.end());
  return folders;
}

// Put the decoded glyph rows into ImGui's atlas. Call from the app's
// OnInit (before the SDK uploads the font texture).
// Put every loaded size into ImGui's atlas. Call from the app's
// OnInit (before the SDK uploads the font texture). All rectangles
// are reserved first and filled after, so a texture that grows while packing
// cannot lose pixels already written.
inline int AddAllToAtlas(ImFontAtlas* atlas) {
  if (!atlas) return 0;
  for (int i = 0; i < kSizeCount; ++i) {
    Font& f = font(i);
    if (!f.loaded) continue;
    f.rect_id = atlas->AddCustomRect(int(kAtlasWidth) * f.scale, f.atlas_rows * f.scale, nullptr);
    if (f.rect_id == ImFontAtlasRectId_Invalid) {
      f.error = "no room in the ImGui atlas";
      f.loaded = false;
    }
  }
  ImTextureData* tex = atlas->TexData;
  int added = 0;
  for (int i = 0; i < kSizeCount; ++i) {
    Font& f = font(i);
    if (!f.loaded) continue;
    ImFontAtlasRect r;
    if (!tex || !tex->Pixels || !atlas->GetCustomRect(f.rect_id, &r)) {
      f.error = "ImGui atlas has no pixels";
      f.loaded = false;
      continue;
    }
    const int width = int(kAtlasWidth) * f.scale;
    for (int y = 0; y < f.atlas_rows * f.scale; ++y) {
      for (int x = 0; x < width; ++x) {
        const uint8_t a = f.coverage[size_t(y) * width + x];
        uint8_t* p = static_cast<uint8_t*>(tex->GetPixelsAt(r.x + x, r.y + y));
        if (tex->BytesPerPixel == 4) {
          p[0] = p[1] = p[2] = 255;
          p[3] = a;
        } else {
          p[0] = a;
        }
      }
    }
    f.atlas = atlas;
    f.coverage.clear();
    f.coverage.shrink_to_fit();
    ++added;
  }
  return added;
}

inline bool Ready(int which = kLarge) { return font(which).loaded && font(which).atlas != nullptr; }

inline bool AnyReady() { return Ready(kLarge) || Ready(kNormal) || Ready(kSmall); }

// The loaded font closest to `size` (720p line height), large as the fallback.
inline const Font& Pick(float size) {
  int best = -1;
  float err = 1e9f;
  for (int i = 0; i < kSizeCount; ++i) {
    if (!Ready(i)) continue;
    const float e = std::fabs(kSizePx[i] - size);
    if (e < err) {
      err = e;
      best = i;
    }
  }
  return font(best < 0 ? kLarge : best);
}

// Next code point from UTF-8 (advances p).
inline uint32_t NextCodepoint(const char*& p) {
  const uint8_t c = uint8_t(*p++);
  if (c < 0x80) return c;
  int n = (c >= 0xF0) ? 3 : (c >= 0xE0) ? 2 : 1;
  uint32_t cp = c & (0x3F >> n);
  while (n-- > 0 && (uint8_t(*p) & 0xC0) == 0x80) cp = (cp << 6) | (uint8_t(*p++) & 0x3F);
  return cp;
}

inline int GlyphIndex(uint32_t cp) {
  if (cp >= 0x20 && cp <= 0x7E) return int(cp - 0x20);
  switch (cp) {
    case 0x00B0: return 120;  // degree
    case 0x2019: return 101;  // right single quote
    case 0x2014: return 105;  // em dash
    case 0x00D7: return int('x' - 0x20);  // multiplication sign: not in the font
    default: return int('?' - 0x20);
  }
}

// Width of `text` drawn `px` pixels tall with the font for design size `size`
// (the game's 720p line height: 32 / 27 / 24).
inline float Measure(const char* text, float px, float size) {
  const Font& f = Pick(size);
  if (!f.loaded) return 0.0f;
  const float s = px / float(f.line_height);
  float w = 0.0f;
  for (const char* p = text; *p;) {
    const int gi = GlyphIndex(NextCodepoint(p));
    if (gi >= 0 && gi < int(f.glyphs.size())) w += f.glyphs[gi].advance * s;
  }
  return w;
}

// Draw `text` with its top-left at `pos`, `px` pixels tall, with the font for
// design size `size`.
inline void Draw(ImDrawList* dl, ImVec2 pos, float px, float size, ImU32 col, const char* text) {
  const Font& f = Pick(size);
  if (!f.loaded || !f.atlas) return;
  ImFontAtlasRect r;
  if (!f.atlas->GetCustomRect(f.rect_id, &r)) return;
  const float s = px / float(f.line_height);
  const float du = (r.uv1.x - r.uv0.x) / 512.0f;
  const float dv = (r.uv1.y - r.uv0.y) / float(f.atlas_rows);
  const ImTextureRef tex = dl->_CmdHeader.TexRef;
  float x = pos.x;
  for (const char* p = text; *p;) {
    const int gi = GlyphIndex(NextCodepoint(p));
    if (gi < 0 || gi >= int(f.glyphs.size())) continue;
    const Glyph& g = f.glyphs[gi];
    if (g.u1 > g.u0 + 0.5f) {
      const float gx = x + g.bearing * s;
      const float gw = (g.u1 - g.u0) * s;
      const float gh = (g.v1 - g.v0) * s;
      dl->AddImage(tex, ImVec2(gx, pos.y), ImVec2(gx + gw, pos.y + gh),
                   ImVec2(r.uv0.x + g.u0 * du, r.uv0.y + g.v0 * dv),
                   ImVec2(r.uv0.x + g.u1 * du, r.uv0.y + g.v1 * dv), col);
    }
    x += g.advance * s;
  }
}

}  // namespace fable2::gamefont
