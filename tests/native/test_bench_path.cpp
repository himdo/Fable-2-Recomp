// The benchmark's camera route (src/core/fable2_bench_path.h): through every
// marked point, at one speed, by the clock and not by the frames. No game needed.
#include <algorithm>
#include <cmath>
#include <vector>

#include "catch_amalgamated.hpp"
#include "fable2_bench_path.h"

namespace {

using namespace fable2::bench;
using Catch::Approx;

double Metres(const CameraPoint& a, const CameraPoint& b) {
  return std::hypot(b.x - a.x, b.y - a.y, b.z - a.z);
}
// The turn from one angle to another, the short way round.
double Turn(double from, double to) { return std::remainder(to - from, 360.0); }

// A bent route with uneven legs, climbing and turning.
const std::vector<CameraPoint> kRoute = {
    {0, 0, 2, 0, 0}, {0, 20, 3, 20, -5}, {-3, 23, 3, 90, -10}, {-30, 25, 8, 100, -20}, {-32, 10, 5, 170, 0},
};

}  // namespace

TEST_CASE("Benchmark camera route", "[bench-path]") {
  SECTION("starts at the first point and ends at the last, and waits there") {
    const CameraPath path(kRoute, 30.0);
    for (double t : {-5.0, 0.0}) CHECK(Metres(path.At(t), kRoute.front()) == Approx(0.0).margin(1e-6));
    for (double t : {30.0, 99.0}) CHECK(Metres(path.At(t), kRoute.back()) == Approx(0.0).margin(1e-6));
    CHECK(path.At(30.0).yaw_deg == Approx(170.0));
  }

  SECTION("goes through every point, looking the marked way") {
    const CameraPath path(kRoute, 30.0);
    for (const CameraPoint& point : kRoute) {
      double nearest = 1e9, turn = 0.0;
      for (int i = 0; i <= 30000; ++i) {
        const CameraPoint at = path.At(i * 0.001);
        if (const double d = Metres(at, point); d < nearest) {
          nearest = d;
          turn = std::fabs(Turn(at.yaw_deg, point.yaw_deg));
        }
      }
      CHECK(nearest < 0.02);
      CHECK(turn < 1.0);
    }
  }

  SECTION("keeps one speed, however far apart the points are") {
    // No turning, so every metre takes the same time.
    const CameraPath path({{0, 0, 0}, {0, 2, 0}, {0, 40, 0}, {0, 45, 0}, {0, 60, 0}}, 30.0);
    for (double t = 0.0; t < 29.5; t += 0.5)
      CHECK(Metres(path.At(t), path.At(t + 0.5)) == Approx(1.0).epsilon(0.001));
  }

  SECTION("never jumps, not even at a point") {
    const CameraPath path(kRoute, 30.0);
    double longest = 0.0, widest = 0.0;
    for (int i = 0; i < 1800; ++i) {  // 60 FPS
      const CameraPoint a = path.At(i / 60.0), b = path.At((i + 1) / 60.0);
      longest = std::max(longest, Metres(a, b));
      widest = std::max(widest, std::fabs(Turn(a.yaw_deg, b.yaw_deg)));
    }
    CHECK(longest < 0.06);
    CHECK(widest < 0.6);
  }

  SECTION("stays near the straight line between points, without loops") {
    const CameraPath path({{0, 0, 0}, {0, 50, 0}, {1, 50, 0}, {1, 0, 0}}, 30.0);
    for (double t = 0.0; t <= 30.0; t += 0.05) {
      const CameraPoint at = path.At(t);
      CHECK(at.x > -2.0);
      CHECK(at.x < 3.0);
      CHECK(at.y < 52.0);
    }
  }

  SECTION("turns the short way round") {
    const CameraPath path({{0, 0, 0, 170, 0}, {0, 10, 0, -170, 0}}, 10.0);
    CHECK(std::fabs(path.At(5.0).yaw_deg) == Approx(180.0).margin(0.01));
    for (double t = 0.0; t <= 10.0; t += 0.1) CHECK(std::fabs(path.At(t).yaw_deg) > 169.9);
  }

  SECTION("takes time to turn on the spot") {
    const CameraPath path({{0, 0, 0, 0, 0}, {0, 0, 0, 90, 0}}, 10.0);
    CHECK(path.At(5.0).yaw_deg == Approx(45.0));
    CHECK(Metres(path.At(5.0), path.At(0.0)) == Approx(0.0).margin(1e-9));
  }

  SECTION("takes a point marked twice as one") {
    const CameraPath once({{0, 0, 0}, {0, 10, 0}, {10, 10, 0}}, 10.0);
    const CameraPath twice({{0, 0, 0}, {0, 10, 0}, {0, 10, 0}, {10, 10, 0}}, 10.0);
    for (double t = 0.0; t <= 10.0; t += 0.5)
      CHECK(Metres(once.At(t), twice.At(t)) == Approx(0.0).margin(1e-9));
  }

  SECTION("knows which leg it is on") {
    const CameraPath path({{0, 0, 0}, {0, 10, 0}, {0, 20, 0}, {0, 30, 0}}, 30.0);
    CHECK(path.LegAt(-1.0) == 0);
    CHECK(path.LegAt(5.0) == 0);
    CHECK(path.LegAt(15.0) == 1);
    CHECK(path.LegAt(25.0) == 2);
    CHECK(path.LegAt(99.0) == 2);
    CHECK(CameraPath({{1, 2, 3}}, 30.0).LegAt(5.0) == 0);
  }

  SECTION("stands still with a single point, or without a duration") {
    CHECK(CameraPath({{1, 2, 3, 40, 5}}, 30.0).At(12.0).y == 2.0);
    CHECK(CameraPath({{1, 2, 3, 40, 5}}, 30.0).At(12.0).yaw_deg == Approx(40.0));
    CHECK(CameraPath(kRoute, 0.0).At(3.0).z == 2.0);
    CHECK(CameraPath({}, 30.0).At(3.0).x == 0.0);
  }
}
