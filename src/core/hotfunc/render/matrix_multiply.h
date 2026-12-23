// The arithmetic of the native Matrix_Multiply4x4_8221ACC0
// (Matrix_Multiply4x4_8221ACC0.cpp), with no PPCContext and no guest memory,
// so tests/native/test_matrix_multiply.cpp can check it on any x86-64 host.
//
// Lane order: lvx reverses all 16 bytes of a guest vector, so in the
// recompiled code (and here) host lane k of a register holds guest element
// 3 - k. "Guest [a, b, c, d]" below lists elements 0..3.
//
// Needs SSE2 only (every x86-64 build has it). Defines
// FABLE2_MATRIX_MULTIPLY_SSE to 1 when it is available: not on other hosts,
// and not under -ffast-math, which could reorder the sums.
#pragma once

#if (defined(__SSE2__) || defined(_M_X64)) && !defined(__FAST_MATH__)
#define FABLE2_MATRIX_MULTIPLY_SSE 1

#include <emmintrin.h>

#include <cstdint>

namespace fable2::matrix {

// The native path computes the host address of each 64-byte matrix once
// (REX_RAW_ADDR) and indexes from there, which is only right when the block
// is contiguous in host memory. The only places where it isn't are just below
// 0xE0000000 (where Windows and ARM64 macOS hosts add a 0x1000-byte offset,
// REX_PHYS_HOST_OFFSET) and just below the 4 GB wrap. Bit 29 is masked off to
// test both at once: true for a 16-byte aligned start of 0xDFFFFFD0-0xDFFFFFF0
// or 0xFFFFFFD0-0xFFFFFFF0.
inline bool CrossesMappingSeam(uint32_t aligned) {
  return (aligned & 0xDFFFFFFFu) > 0xDFFFFFC0u;
}

// Guest vmrghw / vmrglw. The SDK emits them as unpackhi/unpacklo with the
// operands swapped (emit_vec_int_binary_swapped in its builders/vector.cpp).
//   MergeHigh(a, b) = guest [a0, b0, a1, b1]
//   MergeLow(a, b)  = guest [a2, b2, a3, b3]
inline __m128 MergeHigh(__m128 a, __m128 b) { return _mm_unpackhi_ps(b, a); }
inline __m128 MergeLow(__m128 a, __m128 b) { return _mm_unpacklo_ps(b, a); }

// Guest element I of v in all four lanes.
template <int I>
inline __m128 Splat(__m128 v) {
  static_assert(I >= 0 && I < 4);
  constexpr int lane = 3 - I;
  return _mm_shuffle_ps(v, v, _MM_SHUFFLE(lane, lane, lane, lane));
}

// Row a (guest [x, y, z, w]) times the 4x4 matrix with rows b0..b3. Each lane
// is (w*b3 + z*b2) + (y*b1 + x*b0), with every product and sum rounded to
// float: the same operations in the same order as DPPS, which is what the
// recompiled vmsum4fp128 runs (simde_mm_dp_ps(a, column, 0xFF); DPPS adds
// host lanes (0 + 1) + (2 + 3), and host lane 0 is guest w). So a finite
// result is bit for bit the recompiled one, under any rounding mode and with
// or without flush-to-zero. Each step is its own intrinsic, so nothing can
// fuse into an FMA.
inline __m128 RowTimesMatrix(__m128 a, __m128 b0, __m128 b1, __m128 b2, __m128 b3) {
  const __m128 pw = _mm_mul_ps(Splat<3>(a), b3);
  const __m128 pz = _mm_mul_ps(Splat<2>(a), b2);
  const __m128 py = _mm_mul_ps(Splat<1>(a), b1);
  const __m128 px = _mm_mul_ps(Splat<0>(a), b0);
  return _mm_add_ps(_mm_add_ps(pw, pz), _mm_add_ps(py, px));
}

// True if any lane of any row is infinite or NaN (exponent all ones). Such a
// row can differ from DPPS (which NaN comes out, and its sign), so the caller
// runs the recompiled code instead. A finite result means every product and
// partial sum was finite too.
inline bool AnyNonFinite(__m128 r0, __m128 r1, __m128 r2, __m128 r3) {
  const __m128i exponent = _mm_set1_epi32(0x7F800000);
  const auto all_ones = [exponent](__m128 r) {
    return _mm_cmpeq_epi32(_mm_and_si128(_mm_castps_si128(r), exponent), exponent);
  };
  const __m128i any = _mm_or_si128(_mm_or_si128(all_ones(r0), all_ones(r1)),
                                   _mm_or_si128(all_ones(r2), all_ones(r3)));
  return _mm_movemask_epi8(any) != 0;
}

// Every vector register Matrix_Multiply4x4_8221ACC0 writes, apart from the
// eight rows it loads (a0..a3 in v13, v6, v4, v3; b0..b3 in v0, v9, v12, v11),
// each under the name of the guest register it ends up in. D = A x B, and
// Dij is row i, column j.
struct Multiply4x4Registers {
  // Transposition of B: four merges, then its columns.
  // v10 = [b0x b2x b0y b2y], v8 = [b0z b2z b0w b2w],
  // v7 = [b1x b3x b1y b3y], v5 = [b1z b3z b1w b3w].
  __m128 v10, v8, v7, v5;
  __m128 v2, v31, v1, v30;  // columns 0, 1, 2, 3 of B
  // The sixteen dot products, each in all four lanes (vmsum4fp128 broadcasts).
  __m128 v14, v15, v16, v17;  // D30, D32, D31, D33
  __m128 v18, v19, v20, v21;  // D20, D22, D21, D23
  __m128 v22, v23, v24, v25;  // D10, D12, D11, D13
  __m128 v26, v27, v28, v29;  // D03, D01, D02, D00
  // Pairs of dot products, then the four rows of D.
  __m128 v63, v62, v59;  // [D00 D02 D00 D02], [D01 D03 D01 D03], row 0
  __m128 v60, v61, v56;  // [D10 D12 ..], [D11 D13 ..], row 1
  __m128 v57, v58, v53;  // [D20 D22 ..], [D21 D23 ..], row 2
  __m128 v54, v55, v52;  // [D30 D32 ..], [D31 D33 ..], row 3
};

// The product, and the registers the recompiled body leaves behind. The
// register assignment is the one NSA88 transcribed from the generated body in
// #301 (not yet compared with it on this branch); the values follow from what
// each guest instruction computes. Returns false, with *out unspecified, when
// a result is infinite or NaN.
inline bool Multiply4x4(__m128 a0, __m128 a1, __m128 a2, __m128 a3, __m128 b0, __m128 b1,
                        __m128 b2, __m128 b3, Multiply4x4Registers* out) {
  const __m128 d0 = RowTimesMatrix(a0, b0, b1, b2, b3);
  const __m128 d1 = RowTimesMatrix(a1, b0, b1, b2, b3);
  const __m128 d2 = RowTimesMatrix(a2, b0, b1, b2, b3);
  const __m128 d3 = RowTimesMatrix(a3, b0, b1, b2, b3);
  if (AnyNonFinite(d0, d1, d2, d3)) return false;

  Multiply4x4Registers& r = *out;
  r.v10 = MergeHigh(b0, b2);   // vmrghw v10, v0, v12
  r.v8 = MergeLow(b0, b2);     // vmrglw v8, v0, v12
  r.v7 = MergeHigh(b1, b3);    // vmrghw v7, v9, v11
  r.v5 = MergeLow(b1, b3);     // vmrglw v5, v9, v11
  r.v2 = MergeHigh(r.v10, r.v7);   // [b0x b1x b2x b3x]
  r.v31 = MergeLow(r.v10, r.v7);   // [b0y b1y b2y b3y]
  r.v1 = MergeHigh(r.v8, r.v5);    // [b0z b1z b2z b3z]
  r.v30 = MergeLow(r.v8, r.v5);    // [b0w b1w b2w b3w]

  r.v14 = Splat<0>(d3);
  r.v15 = Splat<2>(d3);
  r.v16 = Splat<1>(d3);
  r.v17 = Splat<3>(d3);
  r.v18 = Splat<0>(d2);
  r.v19 = Splat<2>(d2);
  r.v20 = Splat<1>(d2);
  r.v21 = Splat<3>(d2);
  r.v22 = Splat<0>(d1);
  r.v23 = Splat<2>(d1);
  r.v24 = Splat<1>(d1);
  r.v25 = Splat<3>(d1);
  r.v26 = Splat<3>(d0);
  r.v27 = Splat<1>(d0);
  r.v28 = Splat<2>(d0);
  r.v29 = Splat<0>(d0);

  r.v63 = MergeHigh(r.v29, r.v28);
  r.v62 = MergeHigh(r.v27, r.v26);
  r.v59 = MergeHigh(r.v63, r.v62);  // == d0
  r.v60 = MergeHigh(r.v22, r.v23);
  r.v61 = MergeHigh(r.v24, r.v25);
  r.v56 = MergeHigh(r.v60, r.v61);  // == d1
  r.v57 = MergeHigh(r.v18, r.v19);
  r.v58 = MergeHigh(r.v20, r.v21);
  r.v53 = MergeHigh(r.v57, r.v58);  // == d2
  r.v54 = MergeHigh(r.v14, r.v15);
  r.v55 = MergeHigh(r.v16, r.v17);
  r.v52 = MergeHigh(r.v54, r.v55);  // == d3
  return true;
}

}  // namespace fable2::matrix

#else
#define FABLE2_MATRIX_MULTIPLY_SSE 0
#endif
