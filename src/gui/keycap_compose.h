// Drawing keycaps into prompt textures: full-RGBA (A,R,G,B) surfaces in Xenos
// tile order, the layout of an uncompressed 0x00A2 bank entry.
#ifndef FABLE2_GUI_KEYCAP_COMPOSE_H
#define FABLE2_GUI_KEYCAP_COMPOSE_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "keycap_render.h"
#include "xenos_tiling.h"

namespace fable2::gui {

// Renders a keycap for `label` at `cap` x `cap`, then scales it down by
// `hInset` pixels on the left/right and `vInset` on the top/bottom, and centres it in a
// fresh `cap` x `cap` 0x00A2 tile, offset by `dx`/`dy`. Used for the abyx atlas
// where the full 64x64 keycap would crowd the neighbouring buttons, and for a
// dual prompt's cap, which moves up and left to clear the badge. The keycap
// (rounded rect + text) is scaled as a whole, so the glyph shrinks
// proportionally.
inline std::vector<uint8_t> RenderKeycapInset(const std::string& label, int hInset, int vInset,
                                              int dx = 0, int dy = 0, int cap = 64) {
  const int kCap = cap;
  const int kW = kCap - 2 * hInset;
  const int kH = kCap - 2 * vInset;
  if (kW <= 0 || kH <= 0) return {};
  std::vector<uint8_t> keycap = RenderKeycap(label, kCap);
  // De-tile the 64x64 keycap to linear RGBA (A,R,G,B per pixel).
  std::vector<uint8_t> linear((size_t)kCap * kCap * 4, 0);
  for (int y = 0; y < kCap; ++y)
    for (int x = 0; x < kCap; ++x) {
      const uint8_t* s = keycap.data() + 4 + XenosTiledOffset(x, y, kCap);
      uint8_t* d = linear.data() + ((size_t)y * kCap + x) * 4;
      d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3];
    }
  // Premultiplied bilinear downscale to kW x kH (separate x/y scale).
  std::vector<uint8_t> shrunk((size_t)kW * kH * 4, 0);
  const float scaleX = (float)kCap / (float)kW;
  const float scaleY = (float)kCap / (float)kH;
  for (int y = 0; y < kH; ++y)
    for (int x = 0; x < kW; ++x) {
      const float sx = (x + 0.5f) * scaleX - 0.5f;
      const float sy = (y + 0.5f) * scaleY - 0.5f;
      const int x0 = (int)sx, y0 = (int)sy;
      const float fx = sx - x0, fy = sy - y0;
      float pmr = 0, pmg = 0, pmb = 0, pmA = 0;
      for (int dy = 0; dy < 2; ++dy)
        for (int dx = 0; dx < 2; ++dx) {
          const int px = x0 + dx, py = y0 + dy;
          if (px < 0 || py < 0 || px >= kCap || py >= kCap) continue;
          const uint8_t* s = linear.data() + ((size_t)py * kCap + px) * 4;
          const int A = s[0], R = s[1], G = s[2], B = s[3];
          const float w = (dx ? fx : 1.0f - fx) * (dy ? fy : 1.0f - fy);
          pmA += A * w;
          pmr += R * (A / 255.0f) * w;
          pmg += G * (A / 255.0f) * w;
          pmb += B * (A / 255.0f) * w;
        }
      const int A = (int)(pmA + 0.5f);  // the four weights sum to 1
      uint8_t* o = shrunk.data() + ((size_t)y * kW + x) * 4;
      o[0] = (uint8_t)std::min(255, A);
      if (A > 0) {
        o[1] = (uint8_t)std::min(255.0f, pmr * 255.0f / A + 0.5f);
        o[2] = (uint8_t)std::min(255.0f, pmg * 255.0f / A + 0.5f);
        o[3] = (uint8_t)std::min(255.0f, pmb * 255.0f / A + 0.5f);
      } else {
        o[1] = o[2] = o[3] = 0;
      }
    }
  // Re-emit a 64x64 0x00A2 tile with the shrunk keycap centred.
  const int pixbytes = kCap * kCap * 4;
  std::vector<uint8_t> result(4 + (size_t)pixbytes, 0);
  result[0] = (uint8_t)((pixbytes >> 24) & 0xFF);
  result[1] = (uint8_t)((pixbytes >> 16) & 0xFF);
  result[2] = (uint8_t)((pixbytes >> 8) & 0xFF);
  result[3] = (uint8_t)(pixbytes & 0xFF);
  for (int y = 0; y < kH; ++y)
    for (int x = 0; x < kW; ++x) {
      const uint8_t* s = shrunk.data() + ((size_t)y * kW + x) * 4;
      if (s[0] == 0) continue;
      const int px = hInset + dx + x;
      const int py = vInset + dy + y;
      if (px < 0 || py < 0 || px >= kCap || py >= kCap) continue;
      int off = 4 + XenosTiledOffset(px, py, kCap);
      result[off] = s[0];
      result[off + 1] = s[1];
      result[off + 2] = s[2];
      result[off + 3] = s[3];
    }
  return result;
}

// Replaces a cap_size x cap_size sub-region of a larger 0x00A2 tile with a
// keycap tile of the same size, re-mapping pixels between the two Xenos tile
// pitches. `ox`/`oy` is the sub-region's top-left in the atlas. Used to swap a
// single prompt button inside a shared atlas without touching the rest.
inline void ReplaceKeycapRegion(std::vector<uint8_t>& atlas, const std::vector<uint8_t>& keycap,
                                int big_w, int big_h, int ox, int oy, int cap_size = 64) {
  for (int y = 0; y < cap_size; ++y) {
    for (int x = 0; x < cap_size; ++x) {
      const int bx = ox + x, by = oy + y;
      if (bx < 0 || by < 0 || bx >= big_w || by >= big_h) continue;
      const uint8_t* src = keycap.data() + 4 + XenosTiledOffset(x, y, cap_size);
      uint8_t* dst = atlas.data() + 4 + XenosTiledOffset(bx, by, big_w);
      dst[0] = src[0];
      dst[1] = src[1];
      dst[2] = src[2];
      dst[3] = src[3];
    }
  }
}

// Renders a keycap for `label` at `width` x `height` pixels (any size; height
// defaults to width for a square) by rendering at 64x64 and bilinearly
// resampling non-uniformly. Returns linear RGBA (width*height*4 bytes,
// A,R,G,B per pixel in row-major order). Use CompositeLinearRegion to
// write this into a tiled atlas.
inline std::vector<uint8_t> RenderKeycapLinear(const std::string& label, int width,
                                               int height = 0) {
  if (height <= 0) height = width;
  if (width <= 0 || height <= 0) return {};
  std::vector<uint8_t> keycap = RenderKeycap(label, 64);
  if (int(keycap.size()) != 4 + 64 * 64 * 4) return {};
  // De-tile to linear.
  std::vector<uint8_t> linear((size_t)64 * 64 * 4, 0);
  for (int y = 0; y < 64; ++y)
    for (int x = 0; x < 64; ++x) {
      const uint8_t* s = keycap.data() + 4 + XenosTiledOffset(x, y, 64);
      uint8_t* d = linear.data() + ((size_t)y * 64 + x) * 4;
      d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3];
    }
  // Premultiplied bilinear resample to width x height.
  std::vector<uint8_t> out((size_t)width * height * 4, 0);
  const float sx_scale = 64.0f / (float)width;
  const float sy_scale = 64.0f / (float)height;
  for (int y = 0; y < height; ++y)
    for (int x = 0; x < width; ++x) {
      const float sx = (x + 0.5f) * sx_scale - 0.5f;
      const float sy = (y + 0.5f) * sy_scale - 0.5f;
      const int x0 = (int)sx, y0 = (int)sy;
      const float fx = sx - x0, fy = sy - y0;
      float pmr = 0, pmg = 0, pmb = 0, pmA = 0;
      for (int dy = 0; dy < 2; ++dy)
        for (int dx = 0; dx < 2; ++dx) {
          const int px = x0 + dx, py = y0 + dy;
          if (px < 0 || py < 0 || px >= 64 || py >= 64) continue;
          const uint8_t* s = linear.data() + ((size_t)py * 64 + px) * 4;
          const int A = s[0], R = s[1], G = s[2], B = s[3];
          const float w = (dx ? fx : 1.0f - fx) * (dy ? fy : 1.0f - fy);
          pmA += A * w;
          pmr += R * (A / 255.0f) * w;
          pmg += G * (A / 255.0f) * w;
          pmb += B * (A / 255.0f) * w;
        }
      const int A = (int)(pmA + 0.5f);
      uint8_t* o = out.data() + ((size_t)y * width + x) * 4;
      o[0] = (uint8_t)std::min(255, A);
      if (A > 0) {
        o[1] = (uint8_t)std::min(255.0f, pmr * 255.0f / A + 0.5f);
        o[2] = (uint8_t)std::min(255.0f, pmg * 255.0f / A + 0.5f);
        o[3] = (uint8_t)std::min(255.0f, pmb * 255.0f / A + 0.5f);
      } else {
        o[1] = o[2] = o[3] = 0;
      }
    }
  // Circular clip: the crop stays a circle (diameter = the smaller dimension) even
  // when the base image is a non-square region. Instead of an anti-aliased fade
  // (which leaves a semi-transparent, color-fringed rainbow edge), the boundary is
  // drawn as a 1px opaque ring in the keycap border color, giving a solid outline.
  const float cx = (width - 1) / 2.0f, cy = (height - 1) / 2.0f;
  const float r = (float)std::min(width, height) / 2.0f - 0.5f;
  const uint8_t kRingA = 255, kRingR = 220, kRingG = 231, kRingB = 242;
  for (int y = 0; y < height; ++y)
    for (int x = 0; x < width; ++x) {
      const float dx = x - cx, dy = y - cy;
      const float dist = (float)std::sqrt(dx * dx + dy * dy);
      uint8_t* o = out.data() + ((size_t)y * width + x) * 4;
      if (dist > r + 0.5f) {
        o[0] = o[1] = o[2] = o[3] = 0;
      } else if (dist > r - 1.0f) {
        // Solid opaque ring (matches the keycap border color). The inner edge is
        // pulled in a bit so the keycap's own resampled border can't bleed through
        // as a color-fringed speck just inside the ring.
        o[0] = kRingA; o[1] = kRingR; o[2] = kRingG; o[3] = kRingB;
      }
    }
  return out;
}

// Porter-Duff "over": blends a linear ARGB region (region_w x region_h) onto a
// tiled atlas, preserving the underlying pixels where the source alpha is zero.
inline void CompositeLinearRegion(std::vector<uint8_t>& atlas, const uint8_t* linear,
                                  int region_w, int region_h, int atlas_w, int atlas_h,
                                  int ox, int oy) {
  for (int y = 0; y < region_h; ++y)
    for (int x = 0; x < region_w; ++x) {
      const int bx = ox + x, by = oy + y;
      if (bx < 0 || by < 0 || bx >= atlas_w || by >= atlas_h) continue;
      const uint8_t* src = linear + ((size_t)y * region_w + x) * 4;
      uint8_t* dst = atlas.data() + 4 + XenosTiledOffset(bx, by, atlas_w);
      const int sa = src[0];
      if (sa == 0) continue;
      if (sa == 255) { dst[0] = 255; dst[1] = src[1]; dst[2] = src[2]; dst[3] = src[3]; continue; }
      // Pre-multiplied blend, stored back as straight alpha.
      const int inv = 255 - sa;
      const int da = dst[0];
      const int orp = src[1] * sa + dst[1] * da * inv / 255;
      const int ogp = src[2] * sa + dst[2] * da * inv / 255;
      const int obp = src[3] * sa + dst[3] * da * inv / 255;
      const int oa = sa + da * inv / 255;
      dst[0] = (uint8_t)oa;
      if (oa > 0) {
        // orp/ogp/obp are colour x alpha and oa is that same alpha, so the
        // straight-alpha result is the plain quotient: scaling it by 255 first
        // overflowed the cast and turned every partly transparent pixel into a
        // random colour (the fringe this used to leave around a soft edge).
        dst[1] = (uint8_t)(orp / oa);
        dst[2] = (uint8_t)(ogp / oa);
        dst[3] = (uint8_t)(obp / oa);
      }
    }
}

// ---------------------------------------------------------------------------
// Dual prompts (co-op with one player on the keyboard and the other on a pad).
//
// One texture serves the whole shared screen, so neither version on its own
// can be read by both players. The dual version is the keycap with the game's
// own button art shrunk into a corner badge: the keyboard player still reads
// the key at full size, and the pad player recognises the badge, which for the
// face buttons is colour-coded (green A, red B, yellow Y, blue X) and stays
// legible far below the size its letter would need.
// ---------------------------------------------------------------------------

// A rectangle in texture pixels.
struct Rect {
  int x = 0, y = 0, w = 0, h = 0;
};

// The bounding box of the pixels whose alpha is above `threshold`, in absolute
// texture coordinates, or `region` itself when the region is fully below it.
// The controller icons leave a wide transparent margin (and a soft glow)
// around the button, which would otherwise eat most of the badge.
inline Rect OpaqueBoundsTiled(const std::vector<uint8_t>& tiled, int atlas_w, int atlas_h,
                              const Rect& region, int threshold) {
  int x0 = region.x + region.w, y0 = region.y + region.h, x1 = -1, y1 = -1;
  for (int y = region.y; y < region.y + region.h; ++y)
    for (int x = region.x; x < region.x + region.w; ++x) {
      if (x < 0 || y < 0 || x >= atlas_w || y >= atlas_h) continue;
      if (tiled[4 + XenosTiledOffset(x, y, atlas_w)] <= threshold) continue;
      x0 = std::min(x0, x); y0 = std::min(y0, y);
      x1 = std::max(x1, x); y1 = std::max(y1, y);
    }
  if (x1 < x0 || y1 < y0) return region;
  return Rect{x0, y0, x1 - x0 + 1, y1 - y0 + 1};
}

// Shrinks a region of a tiled 0x00A2 surface into a dw x dh linear ARGB
// buffer, straight alpha out, the colours weighted by alpha on the way.
inline std::vector<uint8_t> ShrinkTiledRegionLinear(const std::vector<uint8_t>& tiled,
                                                    int atlas_w, int atlas_h, const Rect& src,
                                                    int dw, int dh) {
  if (dw <= 0 || dh <= 0 || src.w <= 0 || src.h <= 0) return {};
  std::vector<uint8_t> out((size_t)dw * dh * 4, 0);
  const float sx_scale = (float)src.w / (float)dw;
  const float sy_scale = (float)src.h / (float)dh;
  // Average every source pixel that falls in the destination pixel's footprint
  // (a box filter): shrinking by 2x or more, bilinear would skip most of them
  // and the badge would alias into noise.
  for (int y = 0; y < dh; ++y)
    for (int x = 0; x < dw; ++x) {
      const int sx0 = src.x + (int)(x * sx_scale);
      const int sy0 = src.y + (int)(y * sy_scale);
      const int sx1 = std::max(sx0 + 1, src.x + (int)((x + 1) * sx_scale));
      const int sy1 = std::max(sy0 + 1, src.y + (int)((y + 1) * sy_scale));
      float pmr = 0, pmg = 0, pmb = 0, pma = 0;
      int n = 0;
      for (int sy = sy0; sy < sy1; ++sy)
        for (int sx = sx0; sx < sx1; ++sx) {
          if (sx < 0 || sy < 0 || sx >= atlas_w || sy >= atlas_h) continue;
          const uint8_t* s = tiled.data() + 4 + XenosTiledOffset(sx, sy, atlas_w);
          const float a = s[0] / 255.0f;
          pma += s[0];
          pmr += s[1] * a;
          pmg += s[2] * a;
          pmb += s[3] * a;
          ++n;
        }
      if (n == 0) continue;
      const int A = (int)(pma / n + 0.5f);
      uint8_t* o = out.data() + ((size_t)y * dw + x) * 4;
      o[0] = (uint8_t)std::min(255, A);
      if (A > 0) {
        o[1] = (uint8_t)std::min(255.0f, pmr / n * 255.0f / A + 0.5f);
        o[2] = (uint8_t)std::min(255.0f, pmg / n * 255.0f / A + 0.5f);
        o[3] = (uint8_t)std::min(255.0f, pmb / n * 255.0f / A + 0.5f);
      }
    }
  return out;
}

// Where the badge goes inside a prompt region: a square in the bottom-right
// corner, `kBadgeNum` / `kBadgeDen` of the region's smaller side, so a 64x64
// icon gets 28x28 and a 32x32 one 14x14. It stays inside the region -- on an
// atlas, anything past the edge would land in the neighbouring cell.
inline constexpr int kBadgeNum = 7;
inline constexpr int kBadgeDen = 16;

// How far a cap whose label would reach the badge shrinks and moves to clear
// it (see DrawDualKeycap): an 11 px inset leaves a 42x42 cap, and a 7 px shift
// puts it at the top left of the 64x64 tile. Both scale with the tile.
inline constexpr int kDualCapInset = 11;
inline constexpr int kDualCapShift = 7;

inline Rect DualBadgeRect(const Rect& region) {
  const int side = std::max(1, std::min(region.w, region.h) * kBadgeNum / kBadgeDen);
  return Rect{region.x + region.w - side, region.y + region.h - side, side, side};
}

// Centres a box of `src`'s shape inside `box`, as large as it fits: a crop
// that is not square keeps its proportions instead of being stretched square.
inline Rect FitSquare(const Rect& box, const Rect& src) {
  if (src.w <= 0 || src.h <= 0) return box;
  const int w = src.w >= src.h ? box.w : std::max(1, box.w * src.w / src.h);
  const int h = src.h >= src.w ? box.h : std::max(1, box.h * src.h / src.w);
  return Rect{box.x + (box.w - w) / 2, box.y + (box.h - h) / 2, w, h};
}

}  // namespace fable2::gui

#endif  // FABLE2_GUI_KEYCAP_COMPOSE_H
