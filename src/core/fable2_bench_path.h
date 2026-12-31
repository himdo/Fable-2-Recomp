// fable2_bench_path.h - the camera's route through a benchmark scene
// (docs/feature/benchmark/technical.md).
//
// A route is a list of marked points: where the camera is and where it looks.
// CameraPath joins them into one smooth curve and says where the camera is at
// any moment of a lap. That depends on the time alone, never on the frames
// drawn so far, so a slow PC flies the same route in the same time as a fast
// one, just in fewer frames.
//
// Standard library only, so tests/native/test_bench_path.cpp builds it alone.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace fable2::bench {

// Every route is flown with the same lens: the one the game's camera had when
// photo mode opened while the first route was marked.
inline constexpr float kRouteFovDeg = 75.0f;

// One marked point, in the game's metres (Z up) and degrees. The angles are
// photo mode's: yaw 0 looks along +Y and grows to the left, pitch grows upwards.
struct CameraPoint {
  double x = 0.0, y = 0.0, z = 0.0;
  double yaw_deg = 0.0, pitch_deg = 0.0;
};

class CameraPath {
 public:
  // A lap over `points` takes `seconds`. The camera keeps one speed all the
  // way, however far apart the points are, and a turn counts as distance too,
  // so turning on the spot takes time instead of happening at once.
  CameraPath(const std::vector<CameraPoint>& points, double seconds)
      : seconds_(std::max(0.0, seconds)) {
    for (const CameraPoint& p : points) {
      Vec v{p.x, p.y, p.z, p.yaw_deg * kMetresPerDegree, p.pitch_deg * kMetresPerDegree};
      if (!knots_.empty()) {
        // The short way round: from 170 to -170 degrees is a turn of 20.
        constexpr double kCircle = 360.0 * kMetresPerDegree;
        v[3] -= kCircle * std::round((v[3] - knots_.back()[3]) / kCircle);
        if (Distance(knots_.back(), v) < 1e-6) continue;  // marked twice
      }
      knots_.push_back(v);
    }
    Measure();
  }

  double seconds() const { return seconds_; }

  // Where the camera is `t` seconds into the lap; it waits at either end.
  CameraPoint At(double t) const {
    if (knots_.empty()) return {};
    if (samples_.size() < 2 || seconds_ <= 0.0) return ToPoint(knots_.front());
    const double want = Travelled(t);
    const size_t next = NextSample(want);
    const Sample& a = samples_[next - 1];
    const Sample& b = samples_[next];
    const double f = std::clamp((want - a.first) / (b.first - a.first), 0.0, 1.0);
    return ToPoint(Mix(a.second, b.second, 1.0 - f, f));
  }

  // The leg it is on then: 0 between the first two points. A point marked
  // twice in a row counts as one.
  size_t LegAt(double t) const {
    if (samples_.size() < 2 || seconds_ <= 0.0) return 0;
    return (NextSample(Travelled(t)) - 1) / kSamplesPerLeg;
  }

 private:
  // Position and look direction together. An angle weighs in as metres: ten
  // degrees of turning take as long as one metre of flying.
  using Vec = std::array<double, 5>;
  using Sample = std::pair<double, Vec>;  // distance from the start, place
  static constexpr double kMetresPerDegree = 0.1;
  static constexpr int kSamplesPerLeg = 64;

  double Travelled(double t) const {
    return samples_.back().first * std::clamp(t / seconds_, 0.0, 1.0);
  }
  size_t NextSample(double distance) const {
    const auto next = std::upper_bound(samples_.begin() + 1, samples_.end() - 1, distance,
                                       [](double d, const Sample& s) { return d < s.first; });
    return static_cast<size_t>(next - samples_.begin());
  }

  static Vec Mix(const Vec& a, const Vec& b, double wa, double wb) {
    Vec out;
    for (size_t i = 0; i < out.size(); ++i) out[i] = wa * a[i] + wb * b[i];
    return out;
  }
  static double Distance(const Vec& a, const Vec& b) {
    double sum = 0.0;
    for (size_t i = 0; i < a.size(); ++i) sum += (b[i] - a[i]) * (b[i] - a[i]);
    return std::sqrt(sum);
  }
  static CameraPoint ToPoint(const Vec& v) {
    return {v[0], v[1], v[2], std::remainder(v[3] / kMetresPerDegree, 360.0),
            v[4] / kMetresPerDegree};
  }

  // The curve between knots b and c, at u from 0 to 1: a centripetal
  // Catmull-Rom spline. It goes through every knot, and unlike the plain kind
  // it makes no loops where a short leg follows a long one.
  static Vec Curve(const Vec& a, const Vec& b, const Vec& c, const Vec& d, double u) {
    const double t1 = std::sqrt(Distance(a, b));
    const double t2 = t1 + std::sqrt(Distance(b, c));
    const double t3 = t2 + std::sqrt(Distance(c, d));
    const double t = t1 + (t2 - t1) * u;
    auto between = [t](const Vec& p, const Vec& q, double from, double to) {
      return Mix(p, q, (to - t) / (to - from), (t - from) / (to - from));
    };
    const Vec ab = between(a, b, 0.0, t1), bc = between(b, c, t1, t2), cd = between(c, d, t2, t3);
    return between(between(ab, bc, 0.0, t2), between(bc, cd, t1, t3), t1, t2);
  }

  // Walks the curve once, so At() can go by distance.
  void Measure() {
    if (knots_.size() < 2) return;
    const size_t last = knots_.size() - 1;
    // The curve needs a knot beyond either end: the neighbour, mirrored.
    const Vec before = Mix(knots_[0], knots_[1], 2.0, -1.0);
    const Vec beyond = Mix(knots_[last], knots_[last - 1], 2.0, -1.0);
    samples_.push_back({0.0, knots_[0]});
    for (size_t leg = 0; leg < last; ++leg) {
      const Vec& a = leg == 0 ? before : knots_[leg - 1];
      const Vec& d = leg + 1 == last ? beyond : knots_[leg + 2];
      for (int i = 1; i <= kSamplesPerLeg; ++i) {
        const Vec v = i == kSamplesPerLeg ? knots_[leg + 1]
                                          : Curve(a, knots_[leg], knots_[leg + 1], d,
                                                  static_cast<double>(i) / kSamplesPerLeg);
        samples_.push_back({samples_.back().first + Distance(samples_.back().second, v), v});
      }
    }
  }

  double seconds_;
  std::vector<Vec> knots_;
  std::vector<Sample> samples_;
};

}  // namespace fable2::bench
