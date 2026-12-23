#pragma once

#include <bit>
#include <cstdint>
#include <cstring>

namespace fable2::gpu {

// Address progression must stay linear within one guest mapping. In
// particular the physical view at 0xe0000000 has a different host offset.
inline bool Linear(uint32_t address, uint32_t length) {
  return length && (address & 0x1fffffff) <= 0x20000000u - length &&
         length <= 0x20000000u;
}

// Bound the entire stream before emitting a word. Each run has a header,
// up to 12 bytes of padding and, for fetch constants, a trailing packet.
// The original writer handles all refills and unusual alignments.
inline bool Fits(uint64_t mask, uint32_t bytes, uint32_t state,
                 uint32_t src, uint32_t dst, uint32_t end) {
  if (!mask || dst % 4 || end <= dst || !Linear(src, 64 * bytes)) return false;
  const unsigned runs = std::popcount(mask & ~(mask >> 1));
  const unsigned bound = std::popcount(mask) * bytes + 16 * runs + 24;
  if (end - dst <= bound || !Linear(dst, bound)) return false;
  return uint64_t(dst) + bound <= uint64_t(state) + 48 ||
         uint64_t(dst) >= uint64_t(state) + 56;
}

struct Run {
  uint32_t skip, count;
};

inline Run Next(uint64_t& mask) {
  const unsigned skip = std::countl_zero(mask);
  const uint64_t shifted = mask << skip;  // callers exclude the empty mask
  const unsigned count = std::countl_one(shifted);
  mask = count == 64 ? 0 : shifted << count;
  return {skip, count};
}

// A guest load followed by its inverse store preserves the byte order.
// Stage a complete block before writing, including when the source and
// destination overlap. Later blocks must observe the preceding writes.
template <unsigned Bytes>
inline void Transfer(uint8_t* out, const uint8_t* in, uint32_t count, uint8_t* last) {
  for (uint32_t i = 0; i < count; ++i) {
    std::memcpy(last, in + i * Bytes, Bytes);
    std::memcpy(out + i * Bytes, last, Bytes);
  }
}

}  // namespace fable2::gpu
