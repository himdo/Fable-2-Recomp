#pragma once

#include <cstdint>
#include <cstring>

#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#endif

namespace fable2::pose {

// The title truncates, retains signed zero and uses signed 0x7fff for
// magnitudes above 65504, infinities and NaNs. A default half cast differs.
inline uint16_t PackComponent(uint32_t bits) {
  const uint32_t sign = (bits >> 16) & 0x8000;
  const uint32_t mag = bits & 0x7fffffff;
  if (mag > 0x477fe000) return uint16_t(sign | 0x7fff);
  if (mag >= 0x38800000) return uint16_t(sign | ((mag >> 13) - (112 << 10)));
  if (mag < 0x33800000) return uint16_t(sign);
  const uint32_t hidden = 0x400 | ((mag >> 13) & 0x3ff);
  return uint16_t(sign | (hidden >> (113 - (mag >> 23))));
}

// vpkd3d128 type 5 writes lanes 4..7. This caller zeroes the other lanes.
inline void PackRow(uint16_t* dst, const uint32_t* src) {
#if defined(__SSE2__) || defined(_M_X64)
  __m128i bits;
  std::memcpy(&bits, src, 16);
  const auto mag = _mm_and_si128(bits, _mm_set1_epi32(0x7fffffff));
  const auto normal = _mm_cmpgt_epi32(mag, _mm_set1_epi32(0x387fffff));
  const auto nonzero = _mm_cmpgt_epi32(mag, _mm_set1_epi32(0x337fffff));
  // Only subnormals need a different shift for each component.
  if (!_mm_movemask_epi8(_mm_andnot_si128(normal, nonzero))) {
    const auto large = _mm_cmpgt_epi32(mag, _mm_set1_epi32(0x477fe000));
    const auto exponent = _mm_sub_epi32(_mm_srli_epi32(mag, 13), _mm_set1_epi32(112 << 10));
    const auto finite = _mm_andnot_si128(large, _mm_and_si128(normal, exponent));
    const auto value = _mm_or_si128(finite, _mm_and_si128(large, _mm_set1_epi32(0x7fff)));
    // Sign-extend the sign mask for the signed, saturating pack.
    const auto sign = _mm_and_si128(_mm_srai_epi32(bits, 31), _mm_set1_epi32(-32768));
    const auto packed = _mm_packs_epi32(_mm_setzero_si128(), _mm_or_si128(sign, value));
    std::memcpy(dst, &packed, 16);
    return;
  }
#endif
  for (unsigned i = 0; i != 4; ++i) {
    dst[i] = 0;
    dst[i + 4] = PackComponent(src[i]);
  }
}

}  // namespace fable2::pose
