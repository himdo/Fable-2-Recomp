// fable_2 - Frame capture: give a captured frame the shape the player sees.
//
// With fit-to-window on (src/core/fable2_fit_window.h) the game renders a
// wider (or narrower) view into its 16:9 output and the presenter stretches
// that to the window. A capture of the output (fable2_frame_capture.h) is
// therefore squeezed: at a 2.39:1 window, 1.34x narrower than what is on
// screen. These helpers work out the size the frame shows at and shrink it to
// that, along one axis only, so the picture is never made larger.
//
// No SDK or game dependencies, so tests/native/test_frame_aspect.cpp can test
// them on their own.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace fable2::framecapture {

struct Size {
  int width = 0;
  int height = 0;
};

// The size a `width` x `height` frame shows at on a screen of `aspect`
// (width / height). The longer side relative to that aspect stays; the other
// one shrinks: a 3840x2160 frame at 2.39 is 3840x1607, at 4:3 2880x2160.
// The frame's own size comes back when `aspect` is 0 (fit-to-window off),
// not a finite number above 0, or within a pixel of the frame's own shape.
inline Size DisplaySize(int width, int height, double aspect) {
  const Size frame{width, height};
  if (width < 1 || height < 1 || !std::isfinite(aspect) || aspect <= 0.0) return frame;
  const double own = static_cast<double>(width) / height;
  Size out = frame;
  if (aspect > own)
    out.height = static_cast<int>(std::lround(width / aspect));
  else
    out.width = static_cast<int>(std::lround(height * aspect));
  out.width = std::clamp(out.width, 1, width);
  out.height = std::clamp(out.height, 1, height);
  if (std::abs(out.width - width) <= 1 && std::abs(out.height - height) <= 1) return frame;
  return out;
}

// Shrinks 24-bit RGB pixels (rows of `width` * 3 bytes) to `to`, which may be
// smaller than the frame along one axis only. Each output pixel is the
// area-weighted average of the input pixels it covers, so thin lines and text
// don't flicker in and out the way they would with nearest-pixel sampling.
// Returns the input unchanged when `to` isn't a one-axis shrink.
inline std::vector<uint8_t> ShrinkRgb(const std::vector<uint8_t>& rgb, int width, int height,
                                      Size to) {
  const bool rows = to.width == width && to.height < height && to.height >= 1;
  const bool cols = to.height == height && to.width < width && to.width >= 1;
  if ((!rows && !cols) ||
      rgb.size() != static_cast<size_t>(width) * static_cast<size_t>(height) * 3)
    return rgb;

  const int n_in = rows ? height : width;    // samples along the shrunk axis
  const int n_out = rows ? to.height : to.width;
  const int lines = rows ? width : height;   // lines across it
  const double step = static_cast<double>(n_in) / n_out;
  // Bytes from one sample to the next along the axis, and from one line to the next.
  const size_t along = rows ? static_cast<size_t>(width) * 3 : 3;
  const size_t across = rows ? 3 : static_cast<size_t>(width) * 3;
  const size_t out_along = rows ? static_cast<size_t>(to.width) * 3 : 3;
  const size_t out_across = rows ? 3 : static_cast<size_t>(to.width) * 3;

  std::vector<uint8_t> out(static_cast<size_t>(to.width) * static_cast<size_t>(to.height) * 3);
  for (int j = 0; j < n_out; ++j) {
    const double a = j * step;
    const double b = std::min(a + step, static_cast<double>(n_in));
    const int first = static_cast<int>(a);
    const int last = std::min(static_cast<int>(std::ceil(b)), n_in);  // exclusive
    for (int line = 0; line < lines; ++line) {
      double sum[3] = {0.0, 0.0, 0.0};
      for (int i = first; i < last; ++i) {
        const double weight = std::min(i + 1.0, b) - std::max(static_cast<double>(i), a);
        const uint8_t* p = rgb.data() + i * along + line * across;
        for (int c = 0; c < 3; ++c) sum[c] += p[c] * weight;
      }
      uint8_t* q = out.data() + j * out_along + line * out_across;
      for (int c = 0; c < 3; ++c)
        q[c] = static_cast<uint8_t>(std::clamp(std::lround(sum[c] / (b - a)), 0L, 255L));
    }
  }
  return out;
}

}  // namespace fable2::framecapture
