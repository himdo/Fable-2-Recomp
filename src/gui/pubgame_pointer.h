// The pointer the pub games' movies draw at the mouse (src/gui/pubgame_swf.h,
// AddPointer), in place of the Windows cursor, which looks out of place on the
// tables. Original art made here: an arrow with a gold gradient, a dark brown
// outline and a soft shadow, to sit with the games' gold and wood.
//
// Pure (no I/O), tested in tests/native/test_swf_patch.cpp.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace fable2::pubgame {

// The arrow's outline, in 0..1 of the picture's side; the tip is the first point.
inline constexpr std::array<std::array<double, 2>, 7> kPointerShape = {{
    {0.06, 0.06},  // tip (kPointerTip)
    {0.06, 0.78},
    {0.24, 0.62},
    {0.37, 0.92},
    {0.50, 0.86},
    {0.37, 0.57},
    {0.60, 0.57},
}};
inline constexpr double kPointerTip = 0.06;  // the tip's x and y, in 0..1 of the side

namespace detail {

inline bool InsideShape(double x, double y, double dx, double dy) {
  bool in = false;
  const size_t n = kPointerShape.size();
  for (size_t i = 0, j = n - 1; i < n; j = i++) {
    const double xi = kPointerShape[i][0] + dx, yi = kPointerShape[i][1] + dy;
    const double xj = kPointerShape[j][0] + dx, yj = kPointerShape[j][1] + dy;
    if ((yi > y) != (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) in = !in;
  }
  return in;
}

inline double EdgeDistance(double x, double y) {
  double best = 1e9;
  const size_t n = kPointerShape.size();
  for (size_t i = 0, j = n - 1; i < n; j = i++) {
    const double ax = kPointerShape[j][0], ay = kPointerShape[j][1];
    const double bx = kPointerShape[i][0], by = kPointerShape[i][1];
    const double vx = bx - ax, vy = by - ay;
    const double len2 = vx * vx + vy * vy;
    double t = len2 > 0 ? ((x - ax) * vx + (y - ay) * vy) / len2 : 0;
    t = std::clamp(t, 0.0, 1.0);
    const double px = ax + t * vx - x, py = ay + t * vy - y;
    best = std::min(best, std::sqrt(px * px + py * py));
  }
  return best;
}

}  // namespace detail

// size x size straight R,G,B,A, row-major. 4x4 samples per pixel.
inline std::vector<uint8_t> RenderPointerRgba(int size) {
  std::vector<uint8_t> out(static_cast<size_t>(size) * size * 4, 0);
  if (size <= 0) return out;
  constexpr int kSamples = 4;
  const double outline = 0.045;  // of the side
  const double shadow_offset = 0.03;
  for (int py = 0; py < size; ++py) {
    for (int px = 0; px < size; ++px) {
      double r = 0, g = 0, b = 0, a = 0;  // premultiplied sums
      for (int sy = 0; sy < kSamples; ++sy) {
        for (int sx = 0; sx < kSamples; ++sx) {
          const double x = (px + (sx + 0.5) / kSamples) / size;
          const double y = (py + (sy + 0.5) / kSamples) / size;
          if (detail::InsideShape(x, y, 0, 0)) {
            double cr, cg, cb;
            if (detail::EdgeDistance(x, y) < outline) {
              cr = 0.23, cg = 0.13, cb = 0.05;  // dark brown
            } else {
              // Gold, light at the tip to deep at the tail.
              const double t = std::clamp((x + y) / 1.2, 0.0, 1.0);
              cr = 1.00 - 0.22 * t, cg = 0.88 - 0.36 * t, cb = 0.50 - 0.38 * t;
            }
            r += cr, g += cg, b += cb, a += 1;
          } else if (detail::InsideShape(x, y, shadow_offset, shadow_offset)) {
            a += 0.35;  // black shadow
          }
        }
      }
      const double n = kSamples * kSamples;
      a /= n;
      uint8_t* p = &out[(static_cast<size_t>(py) * size + px) * 4];
      if (a <= 0) continue;
      auto byte = [](double v) { return static_cast<uint8_t>(std::lround(std::clamp(v, 0.0, 1.0) * 255)); };
      p[0] = byte(r / n / a);
      p[1] = byte(g / n / a);
      p[2] = byte(b / n / a);
      p[3] = byte(a);
    }
  }
  return out;
}

}  // namespace fable2::pubgame
