#pragma once

#include <array>
#include <cmath>
#include <limits>

namespace fable_receiver {
using Matrix = std::array<std::array<float, 4>, 4>;
using Vector = std::array<double, 3>;

inline double dot(const Vector& a, const Vector& b) {
  return a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
}

// Rows of world_to_texture contain the actual light axes, already scaled into
// UV and depth units. Remove that scale before recovering the camera normal.
inline bool correct_uv(Matrix& receiver, const Matrix& world_to_texture) {
  const auto& w = receiver[3];
  if (!std::isfinite(w[2]) || std::abs(w[2]) < 1e-8 ||
      std::abs(w[0]) > 1e-5 || std::abs(w[1]) > 1e-5) return false;

  Vector scale, right, up, forward;
  for (int i = 0; i < 3; ++i) {
    const auto& light = world_to_texture[i];
    const Vector axis = {light[0], light[1], light[2]};
    scale[i] = std::sqrt(dot(axis, axis));
    if (!(scale[i] > 0) || !std::isfinite(scale[i])) return false;
    const auto& row = receiver[i];
    const double eye = double(row[2]) / w[2];
    right[i] = (row[0] - eye*w[0]) / scale[i];
    up[i] = (row[1] - eye*w[1]) / scale[i];
    forward[i] = (row[3] - eye*w[3]) / scale[i];
  }
  Vector normal = {right[1]*up[2] - right[2]*up[1],
                   right[2]*up[0] - right[0]*up[2],
                   right[0]*up[1] - right[1]*up[0]};
  const double length = std::sqrt(dot(normal, normal));
  if (!(length > 1e-10) || !std::isfinite(length)) return false;
  const double sign = std::copysign(1.0, dot(normal, forward));
  Vector delta;
  for (int i = 0; i < 3; ++i) delta[i] = normal[i] * sign / length - forward[i];
  // This reconstruction assumes the ordinary centered, unit-forward perspective
  // camera. Preserve other projections and malformed inputs.
  if (!(dot(delta, delta) <= 1e-4)) return false;
  const double u = receiver[0][3] + scale[0]*delta[0];
  const double v = receiver[1][3] + scale[1]*delta[1];
  if (!(std::abs(u) <= std::numeric_limits<float>::max() &&
        std::abs(v) <= std::numeric_limits<float>::max())) return false;
  receiver[0][3] = static_cast<float>(u);
  receiver[1][3] = static_cast<float>(v);
  return true;
}
}  // namespace fable_receiver
