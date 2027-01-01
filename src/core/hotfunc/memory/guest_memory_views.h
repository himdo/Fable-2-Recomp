// Which guest address ranges the native memory routines (NativeMemory.cpp) may
// copy or fill as one flat block of host memory, and when two ranges in
// different guest views name the same bytes. Plain integer maths with no
// generated code, so tests/native/test_guest_memory_views.cpp tests it on its
// own.
//
// The guest's 4 GB address space is a set of views onto one host mapping
// (rexglue-sdk src/kernel/memory.cpp, kViewRanges):
//
//   0x00000000-0x3FFFFFFF  virtual heap (4 KB pages)    own backing
//   0x40000000-0x7EFFFFFF  virtual heap (64 KB pages)   own backing
//   0x7F000000-0x7FFFFFFF  GPU writeback / MMIO         never touched natively
//   0x80000000-0x8FFFFFFF  the XEX (64 KB pages)        \ two views of the
//   0x90000000-0x9FFFFFFF  the XEX (4 KB pages)         / same 256 MB
//   0xA0000000-0xBFFFFFFF  physical memory (64 KB)      \
//   0xC0000000-0xDFFFFFFF  physical memory (16 MB)       | three views of the
//   0xE0000000-0xFFFFFFFF  physical memory (4 KB)       /  same 512 MB
//
// The 0xE0000000 view starts 4 KB into physical memory (its target there is
// 0x100001000: on Apple arm64 REX_PHYS_HOST_OFFSET adds the 0x1000, on Windows
// and x86-64 the view is mapped at that file offset), so 0xE0000000 + x is
// physical x + 0x1000 and its last 4 KB runs past the end of physical memory.
//
// Within one view a guest address maps to one host address plus a constant, so
// a range inside one view is one contiguous host block. Across views it is not
// safe to assume that: the next view may be another name for bytes already in
// the range, and the 0xE0000000 view has a different host offset.
//
// Adapted from NSA88's #301 (Flat, Overlap, Physical and Aliased in its
// NativeMemory.cpp).
#pragma once

#include <cstdint>

namespace fable2::hotfunc::memory {

// True when [a, a + n) lies inside one view, is not MMIO and does not wrap past
// 0xFFFFFFFF, so the host bytes for it are contiguous at REX_RAW_ADDR(a). The
// two heap views have their own backing and sit next to each other, so a range
// may run from one into the other. n == 0 is always true.
constexpr bool WithinOneView(uint32_t a, uint32_t n) {
  if (n == 0) return true;
  const uint32_t last = a + (n - 1);
  if (last < a) return false;                              // wraps
  if (a < 0x80000000u) return last < 0x7F000000u;          // heap, stops before MMIO
  if (a < 0xA0000000u) return (a >> 28) == (last >> 28);   // one XEX view
  if (last >= 0xFFFFF000u) return false;                   // past physical memory
  return (a >> 29) == (last >> 29);                        // one physical view
}

// True when the n-byte ranges at d and at s share an address. Neither range may
// wrap past 0xFFFFFFFF (WithinOneView checks that).
constexpr bool Overlap(uint32_t d, uint32_t s, uint32_t n) {
  return (d < s ? s - d : d - s) < n;
}

// True when the ranges [a, a + a_len) and [b, b + b_len) share an address,
// computed without wrapping.
constexpr bool Intersect(uint32_t a, uint32_t a_len, uint32_t b, uint32_t b_len) {
  return a_len != 0 && b_len != 0 && uint64_t(a) + a_len > b && uint64_t(b) + b_len > a;
}

// The offset into physical memory of an address in one of the three physical
// views (a >= 0xA0000000).
constexpr uint32_t PhysicalOffset(uint32_t a) {
  return (a & 0x1FFFFFFFu) + (a >= 0xE0000000u ? 0x1000u : 0u);
}

// True when the n-byte ranges at d and at s are in two different views of the
// same memory and name at least one of the same bytes. Each range must lie
// inside one view (WithinOneView). Two ranges in the same view are left to
// Overlap(); a heap range never aliases anything.
constexpr bool AliasedAcrossViews(uint32_t d, uint32_t s, uint32_t n) {
  if (d < 0x80000000u || s < 0x80000000u) return false;  // the heap
  if (d >= 0xA0000000u && s >= 0xA0000000u) {            // physical
    return (d >> 29) != (s >> 29) && Overlap(PhysicalOffset(d), PhysicalOffset(s), n);
  }
  if (d < 0xA0000000u && s < 0xA0000000u) {              // the XEX
    return (d >> 28) != (s >> 28) && Overlap(d & 0x0FFFFFFFu, s & 0x0FFFFFFFu, n);
  }
  return false;  // one in the XEX, one in physical memory: different backing
}

// True when a copy of n bytes from s to d may be done with one host memcpy or
// memmove: each range is one contiguous host block and no other view names a
// byte of the other range. They may still overlap in the same view; check
// Overlap() for that. The first test is the common case: both ranges in the
// heap, below the MMIO range.
constexpr bool FlatAndUnaliased(uint32_t d, uint32_t s, uint32_t n) {
  const uint32_t high = d > s ? d : s;
  if (uint64_t(high) + n <= 0x7F000000ull) return true;
  return WithinOneView(d, n) && WithinOneView(s, n) && !AliasedAcrossViews(d, s, n);
}

}  // namespace fable2::hotfunc::memory
