// The native 4x4 matrix product (src/core/hotfunc/render/matrix_multiply.h)
// behind [perf] native_matrix: its results against the DPPS the recompiled
// vmsum4fp128 runs and against plain scalar float maths, the registers it
// leaves behind, when it hands over to the recompiled code, and the address
// check. No game needed. Built with -msse4.1, like the game, for _mm_dp_ps.
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <random>

#include <smmintrin.h>

#include "catch_amalgamated.hpp"
#include "core/hotfunc/render/matrix_multiply.h"

// Plain float maths below must not be fused into FMAs (Apple clang and some
// Linux clangs fuse a * b + c by default).
#pragma clang fp contract(off)

namespace {

using fable2::matrix::Multiply4x4;
using fable2::matrix::Multiply4x4Registers;
using Mat = std::array<std::array<float, 4>, 4>;  // [row][column], guest element order
using Guest4 = std::array<float, 4>;

constexpr uint32_t kFlushToZero = 0x8000u;
constexpr uint32_t kDenormalsAreZero = 0x0040u;
constexpr uint32_t kRoundMask = 0x6000u;

uint32_t Bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, sizeof u);
  return u;
}
float FromBits(uint32_t u) {
  float f;
  std::memcpy(&f, &u, sizeof f);
  return f;
}

// A guest row as the recompiled code holds it after lvx: host lane k = element 3 - k.
__m128 Load(const Guest4& g) { return _mm_setr_ps(g[3], g[2], g[1], g[0]); }
Guest4 Elements(__m128 v) {
  alignas(16) float lanes[4];
  _mm_store_ps(lanes, v);
  return {lanes[3], lanes[2], lanes[1], lanes[0]};
}
bool SameBits(const Guest4& x, const Guest4& y) {
  for (int i = 0; i < 4; ++i) {
    if (Bits(x[i]) != Bits(y[i])) return false;
  }
  return true;
}
Guest4 Splat(float f) { return {f, f, f, f}; }

// Sets MXCSR for one test and puts it back afterwards (exceptions stay masked).
struct ScopedCsr {
  uint32_t saved = _mm_getcsr();
  explicit ScopedCsr(uint32_t extra_bits, uint32_t rounding = 0) {
    _mm_setcsr((saved & ~(kFlushToZero | kDenormalsAreZero | kRoundMask)) | extra_bits | rounding);
  }
  ~ScopedCsr() { _mm_setcsr(saved); }
};

bool Run(const Mat& a, const Mat& b, Multiply4x4Registers* out) {
  return Multiply4x4(Load(a[0]), Load(a[1]), Load(a[2]), Load(a[3]), Load(b[0]), Load(b[1]),
                     Load(b[2]), Load(b[3]), out);
}

// What the recompiled body computes for Dij: vmsum4fp128 of row i of A and
// column j of B, which the SDK emits as simde_mm_dp_ps(a, column, 0xFF).
Mat RecompiledProduct(const Mat& a, const Mat& b) {
  Mat d{};
  for (int i = 0; i < 4; ++i) {
    for (int j = 0; j < 4; ++j) {
      const Guest4 column{b[0][j], b[1][j], b[2][j], b[3][j]};
      d[i][j] = Elements(_mm_dp_ps(Load(a[i]), Load(column), 0xFF))[0];
    }
  }
  return d;
}

// The same sum in scalar floats, in DPPS's order: (w + z) + (y + x).
Mat ScalarProduct(const Mat& a, const Mat& b) {
  Mat d{};
  for (int i = 0; i < 4; ++i) {
    for (int j = 0; j < 4; ++j) {
      const float pw = a[i][3] * b[3][j];
      const float pz = a[i][2] * b[2][j];
      const float py = a[i][1] * b[1][j];
      const float px = a[i][0] * b[0][j];
      const float high = pw + pz;
      const float low = py + px;
      d[i][j] = high + low;
    }
  }
  return d;
}

bool AllFinite(const Mat& m) {
  for (const auto& row : m) {
    for (float f : row) {
      if (!std::isfinite(f)) return false;
    }
  }
  return true;
}
Mat Rows(const Multiply4x4Registers& r) {
  return {Elements(r.v59), Elements(r.v56), Elements(r.v53), Elements(r.v52)};
}
bool SameBits(const Mat& x, const Mat& y) {
  for (int i = 0; i < 4; ++i) {
    if (!SameBits(x[i], y[i])) return false;
  }
  return true;
}

// Random matrices of one kind, from a fixed seed.
enum class Kind { kOrdinary, kWideExponents, kDenormals, kAnyBits };
float RandomFloat(std::mt19937& rng, Kind kind) {
  switch (kind) {
    case Kind::kOrdinary:
      return std::uniform_real_distribution<float>(-100.0f, 100.0f)(rng);
    case Kind::kWideExponents: {
      // Exponents 2^-60 .. 2^60, any sign and mantissa: big cancellations
      // and terms far apart in size, but no overflow.
      const uint32_t sign = (rng() & 1u) << 31;
      const uint32_t exponent = 127u - 60u + rng() % 121u;
      return FromBits(sign | (exponent << 23) | (rng() & 0x7FFFFFu));
    }
    case Kind::kDenormals: {
      // Mostly denormals and zeros of both signs, some ordinary values.
      const uint32_t pick = rng() % 4u;
      const uint32_t sign = (rng() & 1u) << 31;
      if (pick == 0) return FromBits(sign);
      if (pick == 3) return std::uniform_real_distribution<float>(-2.0f, 2.0f)(rng);
      return FromBits(sign | (rng() & 0x7FFFFFu));
    }
    case Kind::kAnyBits:
      return FromBits(static_cast<uint32_t>(rng()));  // NaN, infinity, everything
  }
  return 0.0f;
}
Mat RandomMatrix(std::mt19937& rng, Kind kind) {
  Mat m{};
  for (auto& row : m) {
    for (float& f : row) f = RandomFloat(rng, kind);
  }
  return m;
}

struct Tally {
  int native = 0;       // finite: the native result was used
  int handed_over = 0;  // non-finite: the recompiled code would run
  int mismatches = 0;   // native result not bit-identical to DPPS, or a wrong hand-over
};

// Many random products of one kind under the current MXCSR, each compared with DPPS.
Tally CompareWithRecompiled(uint32_t seed, Kind kind, int count) {
  std::mt19937 rng(seed);
  Tally tally;
  for (int n = 0; n < count; ++n) {
    const Mat a = RandomMatrix(rng, kind);
    const Mat b = RandomMatrix(rng, kind);
    const Mat expected = RecompiledProduct(a, b);
    Multiply4x4Registers r;
    if (Run(a, b, &r)) {
      ++tally.native;
      if (!AllFinite(expected) || !SameBits(Rows(r), expected)) ++tally.mismatches;
    } else {
      ++tally.handed_over;
      if (AllFinite(expected)) ++tally.mismatches;
    }
  }
  return tally;
}

Tally CompareWithScalar(uint32_t seed, Kind kind, int count) {
  std::mt19937 rng(seed);
  Tally tally;
  for (int n = 0; n < count; ++n) {
    const Mat a = RandomMatrix(rng, kind);
    const Mat b = RandomMatrix(rng, kind);
    Multiply4x4Registers r;
    if (!Run(a, b, &r)) {
      ++tally.handed_over;
      continue;
    }
    ++tally.native;
    if (!SameBits(Rows(r), ScalarProduct(a, b))) ++tally.mismatches;
  }
  return tally;
}

Mat Identity() { return {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}}; }
Mat Sample() { return {{{1, 2, 3, 4}, {5, 6, 7, 8}, {-1, 0.5f, 0.25f, 2}, {9, -3, 0, 1}}}; }
Mat OtherSample() { return {{{2, 0, 1, 0}, {0, 3, 0, 1}, {1, 0, -2, 0}, {0.5f, 1, 0, 4}}}; }

}  // namespace

TEST_CASE("Multiply4x4 product", "[matrix]") {
  SECTION("multiplies by the identity without changing a bit") {
    Multiply4x4Registers r;
    const bool native = Run(Sample(), Identity(), &r);
    CHECK(native);
    CHECK(SameBits(Rows(r), Sample()));
  }

  SECTION("puts row i times column j in row i, column j") {
    Multiply4x4Registers r;
    const bool native = Run(Sample(), OtherSample(), &r);
    CHECK(native);
    // Row 1 of Sample() = [5 6 7 8]; column 2 of OtherSample() = [1 0 -2 0].
    CHECK(Elements(r.v56)[2] == 5.0f * 1 + 6.0f * 0 + 7.0f * -2 + 8.0f * 0);
    CHECK(SameBits(Rows(r), ScalarProduct(Sample(), OtherSample())));
  }

  SECTION("adds the pairs (w + z) + (y + x) like DPPS, not left to right") {
    // Row [1 1 1 1]; column 0 of B = [1, 1e8, -1e8, 1]. Left to right gives
    // ((1 + 1e8) - 1e8) + 1 = 1; DPPS gives (1 - 1e8) + (1e8 + 1) = 0.
    const Mat a{{{1, 1, 1, 1}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}};
    const Mat b{{{1, 0, 0, 0}, {1e8f, 0, 0, 0}, {-1e8f, 0, 0, 0}, {1, 0, 0, 0}}};
    Multiply4x4Registers r;
    const bool native = Run(a, b, &r);
    CHECK(native);
    CHECK(Elements(r.v59)[0] == 0.0f);
    CHECK(RecompiledProduct(a, b)[0][0] == 0.0f);
  }

  SECTION("keeps the sign of a zero result as DPPS does") {
    const Mat a{{{-0.0f, -0.0f, -0.0f, -0.0f}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}};
    const Mat b = Identity();
    Multiply4x4Registers r;
    const bool native = Run(a, b, &r);
    CHECK(native);
    CHECK(SameBits(Rows(r), RecompiledProduct(a, b)));
  }
}

TEST_CASE("Multiply4x4 against the recompiled DPPS on random matrices", "[matrix]") {
  SECTION("matches every ordinary product bit for bit") {
    const ScopedCsr csr(0);
    const Tally tally = CompareWithRecompiled(1, Kind::kOrdinary, 20000);
    CHECK(tally.native == 20000);
    CHECK(tally.mismatches == 0);
  }

  SECTION("matches products with big cancellations and terms far apart in size") {
    const ScopedCsr csr(0);
    const Tally tally = CompareWithRecompiled(2, Kind::kWideExponents, 20000);
    CHECK(tally.native == 20000);
    CHECK(tally.mismatches == 0);
  }

  SECTION("matches denormal inputs with flush-to-zero and denormals-are-zero on, as the game runs it") {
    const ScopedCsr csr(kFlushToZero | kDenormalsAreZero);
    const Tally tally = CompareWithRecompiled(3, Kind::kDenormals, 20000);
    CHECK(tally.native == 20000);
    CHECK(tally.mismatches == 0);
  }

  SECTION("matches denormal inputs with flushing off too") {
    const ScopedCsr csr(0);
    const Tally tally = CompareWithRecompiled(4, Kind::kDenormals, 20000);
    CHECK(tally.native == 20000);
    CHECK(tally.mismatches == 0);
  }

  SECTION("matches under each of the other rounding modes") {
    const ScopedCsr down(kFlushToZero | kDenormalsAreZero, 0x2000u);
    const Tally round_down = CompareWithRecompiled(5, Kind::kWideExponents, 5000);
    const ScopedCsr up(kFlushToZero | kDenormalsAreZero, 0x4000u);
    const Tally round_up = CompareWithRecompiled(6, Kind::kWideExponents, 5000);
    const ScopedCsr toward_zero(kFlushToZero | kDenormalsAreZero, 0x6000u);
    const Tally round_toward_zero = CompareWithRecompiled(7, Kind::kWideExponents, 5000);
    CHECK(round_down.mismatches == 0);
    CHECK(round_up.mismatches == 0);
    CHECK(round_toward_zero.mismatches == 0);
  }

  SECTION("hands every infinite or NaN result over, and uses every finite one") {
    const ScopedCsr csr(kFlushToZero | kDenormalsAreZero);
    const Tally tally = CompareWithRecompiled(8, Kind::kAnyBits, 20000);
    CHECK(tally.mismatches == 0);
    CHECK(tally.handed_over > 0);  // guard: the input really had NaN and infinity in it
  }
}

TEST_CASE("Multiply4x4 against scalar floats", "[matrix]") {
  SECTION("matches the scalar sum in the same order") {
    const ScopedCsr csr(0);
    const Tally tally = CompareWithScalar(9, Kind::kWideExponents, 20000);
    CHECK(tally.native == 20000);
    CHECK(tally.mismatches == 0);
  }
}

TEST_CASE("Multiply4x4 hand-over", "[matrix]") {
  SECTION("hands a NaN input over") {
    Mat a = Sample();
    a[2][1] = std::numeric_limits<float>::quiet_NaN();
    Multiply4x4Registers r;
    CHECK_FALSE(Run(a, Identity(), &r));
  }

  SECTION("hands an infinite input over") {
    Mat b = OtherSample();
    b[3][3] = -std::numeric_limits<float>::infinity();
    Multiply4x4Registers r;
    CHECK_FALSE(Run(Sample(), b, &r));
  }

  SECTION("hands over finite inputs whose product overflows") {
    Mat a = Identity();
    a[0][0] = 1e30f;
    Mat b = Identity();
    b[0][0] = 1e30f;
    Multiply4x4Registers r;
    CHECK_FALSE(Run(a, b, &r));
  }

  SECTION("hands over infinity times zero, which is NaN") {
    Mat a = Identity();
    a[1][0] = std::numeric_limits<float>::infinity();  // times b[0][1] = 0
    Multiply4x4Registers r;
    CHECK_FALSE(Run(a, Identity(), &r));
  }

  SECTION("keeps the largest finite result") {
    Mat a = Identity();
    a[0][0] = std::numeric_limits<float>::max();
    Multiply4x4Registers r;
    const bool native = Run(a, Identity(), &r);
    CHECK(native);
    CHECK(Elements(r.v59)[0] == std::numeric_limits<float>::max());
  }
}

TEST_CASE("Multiply4x4 registers", "[matrix]") {
  const Mat a = Sample();
  const Mat b = OtherSample();
  const Mat d = ScalarProduct(a, b);
  Multiply4x4Registers r;
  const bool native = Run(a, b, &r);
  REQUIRE(native);

  SECTION("leaves the merged rows of B in v10, v8, v7 and v5") {
    CHECK(SameBits(Elements(r.v10), Guest4{b[0][0], b[2][0], b[0][1], b[2][1]}));
    CHECK(SameBits(Elements(r.v8), Guest4{b[0][2], b[2][2], b[0][3], b[2][3]}));
    CHECK(SameBits(Elements(r.v7), Guest4{b[1][0], b[3][0], b[1][1], b[3][1]}));
    CHECK(SameBits(Elements(r.v5), Guest4{b[1][2], b[3][2], b[1][3], b[3][3]}));
  }

  SECTION("leaves the columns of B in v2, v31, v1 and v30") {
    CHECK(SameBits(Elements(r.v2), Guest4{b[0][0], b[1][0], b[2][0], b[3][0]}));
    CHECK(SameBits(Elements(r.v31), Guest4{b[0][1], b[1][1], b[2][1], b[3][1]}));
    CHECK(SameBits(Elements(r.v1), Guest4{b[0][2], b[1][2], b[2][2], b[3][2]}));
    CHECK(SameBits(Elements(r.v30), Guest4{b[0][3], b[1][3], b[2][3], b[3][3]}));
  }

  SECTION("leaves each dot product broadcast in v14 to v29") {
    CHECK(SameBits(Elements(r.v14), Splat(d[3][0])));
    CHECK(SameBits(Elements(r.v15), Splat(d[3][2])));
    CHECK(SameBits(Elements(r.v16), Splat(d[3][1])));
    CHECK(SameBits(Elements(r.v17), Splat(d[3][3])));
    CHECK(SameBits(Elements(r.v18), Splat(d[2][0])));
    CHECK(SameBits(Elements(r.v19), Splat(d[2][2])));
    CHECK(SameBits(Elements(r.v20), Splat(d[2][1])));
    CHECK(SameBits(Elements(r.v21), Splat(d[2][3])));
    CHECK(SameBits(Elements(r.v22), Splat(d[1][0])));
    CHECK(SameBits(Elements(r.v23), Splat(d[1][2])));
    CHECK(SameBits(Elements(r.v24), Splat(d[1][1])));
    CHECK(SameBits(Elements(r.v25), Splat(d[1][3])));
    CHECK(SameBits(Elements(r.v26), Splat(d[0][3])));
    CHECK(SameBits(Elements(r.v27), Splat(d[0][1])));
    CHECK(SameBits(Elements(r.v28), Splat(d[0][2])));
    CHECK(SameBits(Elements(r.v29), Splat(d[0][0])));
  }

  SECTION("leaves the pairs of dot products in v54, v55, v57, v58, v60 to v63") {
    CHECK(SameBits(Elements(r.v63), Guest4{d[0][0], d[0][2], d[0][0], d[0][2]}));
    CHECK(SameBits(Elements(r.v62), Guest4{d[0][1], d[0][3], d[0][1], d[0][3]}));
    CHECK(SameBits(Elements(r.v60), Guest4{d[1][0], d[1][2], d[1][0], d[1][2]}));
    CHECK(SameBits(Elements(r.v61), Guest4{d[1][1], d[1][3], d[1][1], d[1][3]}));
    CHECK(SameBits(Elements(r.v57), Guest4{d[2][0], d[2][2], d[2][0], d[2][2]}));
    CHECK(SameBits(Elements(r.v58), Guest4{d[2][1], d[2][3], d[2][1], d[2][3]}));
    CHECK(SameBits(Elements(r.v54), Guest4{d[3][0], d[3][2], d[3][0], d[3][2]}));
    CHECK(SameBits(Elements(r.v55), Guest4{d[3][1], d[3][3], d[3][1], d[3][3]}));
  }

  SECTION("leaves the rows of D in v59, v56, v53 and v52, the registers stvx stores") {
    CHECK(SameBits(Elements(r.v59), d[0]));
    CHECK(SameBits(Elements(r.v56), d[1]));
    CHECK(SameBits(Elements(r.v53), d[2]));
    CHECK(SameBits(Elements(r.v52), d[3]));
  }
}

TEST_CASE("MergeHigh and MergeLow", "[matrix]") {
  const __m128 a = Load({1, 2, 3, 4});
  const __m128 b = Load({5, 6, 7, 8});

  SECTION("MergeHigh interleaves elements 0 and 1, like vmrghw") {
    CHECK(Elements(fable2::matrix::MergeHigh(a, b)) == Guest4{1, 5, 2, 6});
  }

  SECTION("MergeLow interleaves elements 2 and 3, like vmrglw") {
    CHECK(Elements(fable2::matrix::MergeLow(a, b)) == Guest4{3, 7, 4, 8});
  }
}

TEST_CASE("CrossesMappingSeam", "[matrix]") {
  using fable2::matrix::CrossesMappingSeam;

  SECTION("accepts a block that ends right at 0xE0000000") {
    CHECK_FALSE(CrossesMappingSeam(0xDFFFFFC0u));
  }

  SECTION("refuses a block that runs into 0xE0000000") {
    CHECK(CrossesMappingSeam(0xDFFFFFD0u));
    CHECK(CrossesMappingSeam(0xDFFFFFF0u));
  }

  SECTION("accepts a block that starts at 0xE0000000") {
    CHECK_FALSE(CrossesMappingSeam(0xE0000000u));
  }

  SECTION("refuses a block that wraps past 4 GB") {
    CHECK(CrossesMappingSeam(0xFFFFFFD0u));
    CHECK(CrossesMappingSeam(0xFFFFFFF0u));
  }

  SECTION("accepts a block that ends right at 4 GB") {
    CHECK_FALSE(CrossesMappingSeam(0xFFFFFFC0u));
  }

  SECTION("accepts a block near the other places bit 29 can flip") {
    CHECK_FALSE(CrossesMappingSeam(0x1FFFFFF0u));
    CHECK_FALSE(CrossesMappingSeam(0x3FFFFFF0u));
    CHECK_FALSE(CrossesMappingSeam(0xBFFFFFF0u));
  }

  SECTION("agrees with a plain range check on every 16-byte aligned start") {
    uint64_t disagreements = 0;
    for (uint64_t start = 0; start < 0x100000000ull; start += 16) {
      const uint64_t last = start + 63;
      const bool crosses = last >= 0x100000000ull || (start < 0xE0000000ull && last >= 0xE0000000ull);
      if (CrossesMappingSeam(static_cast<uint32_t>(start)) != crosses) ++disagreements;
    }
    CHECK(disagreements == 0);
  }
}
