// Guest memory views (src/core/hotfunc/memory/guest_memory_views.h): which
// ranges the native memcpy/memmove/memset may touch as one host block, and
// when two ranges in different views name the same bytes. No game needed.
#include <cstdint>

#include "catch_amalgamated.hpp"
#include "guest_memory_views.h"

namespace {

using namespace fable2::hotfunc::memory;

}  // namespace

TEST_CASE("WithinOneView", "[guest-memory-views]") {
  SECTION("accepts a range inside the heap") {
    CHECK(WithinOneView(0x40001000u, 0x1000u));
  }

  SECTION("accepts a range from one heap view into the other") {
    CHECK(WithinOneView(0x3FFFFFF0u, 0x20u));
  }

  SECTION("accepts a range inside one XEX view") {
    CHECK(WithinOneView(0x82000000u, 0x100u));
    CHECK(WithinOneView(0x92000000u, 0x100u));
  }

  SECTION("accepts a range inside one physical view, across its 256 MB halves") {
    CHECK(WithinOneView(0xAFFFFFF0u, 0x20u));
    CHECK(WithinOneView(0xCFFFFFF0u, 0x20u));
  }

  SECTION("accepts an empty range anywhere") {
    CHECK(WithinOneView(0x7F000000u, 0u));
    CHECK(WithinOneView(0xFFFFFFFFu, 0u));
  }

  SECTION("refuses a range that reaches the MMIO range") {
    CHECK_FALSE(WithinOneView(0x7EFFFFF0u, 0x20u));
    CHECK_FALSE(WithinOneView(0x7F000000u, 1u));
  }

  SECTION("refuses a range from one XEX view into the other") {
    CHECK_FALSE(WithinOneView(0x8FFFFFF0u, 0x20u));
  }

  SECTION("refuses a range from the XEX into physical memory") {
    CHECK_FALSE(WithinOneView(0x9FFFFFF0u, 0x20u));
  }

  SECTION("refuses a range from one physical view into the next") {
    CHECK_FALSE(WithinOneView(0xBFFFFFF0u, 0x20u));
    CHECK_FALSE(WithinOneView(0xDFFFFFF0u, 0x20u));
  }

  SECTION("refuses the last 4 KB of the 0xE0000000 view") {
    CHECK(WithinOneView(0xFFFFE000u, 0x1000u));
    CHECK_FALSE(WithinOneView(0xFFFFEFFFu, 2u));
    CHECK_FALSE(WithinOneView(0xFFFFF000u, 1u));
  }

  SECTION("refuses a range that wraps past 0xFFFFFFFF") {
    CHECK_FALSE(WithinOneView(0xFFFFFFF0u, 0x20u));
    CHECK_FALSE(WithinOneView(0x10u, 0xFFFFFFFFu));
  }
}

TEST_CASE("Overlap", "[guest-memory-views]") {
  SECTION("finds a destination just below the source") {
    CHECK(Overlap(0x1000u, 0x1004u, 8u));
  }

  SECTION("finds a destination just above the source") {
    CHECK(Overlap(0x1004u, 0x1000u, 8u));
  }

  SECTION("finds a copy onto itself") {
    CHECK(Overlap(0x1000u, 0x1000u, 1u));
  }

  SECTION("doesn't find ranges that only touch") {
    CHECK_FALSE(Overlap(0x1000u, 0x1008u, 8u));
    CHECK_FALSE(Overlap(0x1008u, 0x1000u, 8u));
  }

  SECTION("doesn't find an empty copy") {
    CHECK_FALSE(Overlap(0x1000u, 0x1000u, 0u));
  }
}

TEST_CASE("Intersect", "[guest-memory-views]") {
  SECTION("finds a destination that covers part of the 8-byte memcpy spill") {
    CHECK(Intersect(0x7000FFF8u, 8u, 0x7000FFFCu, 0x10u));
    CHECK(Intersect(0x7000FFF8u, 8u, 0x7000FFF0u, 9u));
  }

  SECTION("doesn't find a destination that ends where the spill starts") {
    CHECK_FALSE(Intersect(0x7000FFF8u, 8u, 0x7000FFF0u, 8u));
  }

  SECTION("doesn't find a destination that starts where the spill ends") {
    CHECK_FALSE(Intersect(0x7000FFF8u, 8u, 0x70010000u, 8u));
  }

  SECTION("doesn't wrap at the top of the address space") {
    CHECK_FALSE(Intersect(0xFFFFFFF8u, 8u, 0u, 8u));
    CHECK(Intersect(0xFFFFFFF8u, 8u, 0xFFFFFFFFu, 1u));
  }

  SECTION("doesn't find an empty range") {
    CHECK_FALSE(Intersect(0x1000u, 8u, 0x1000u, 0u));
  }
}

TEST_CASE("PhysicalOffset", "[guest-memory-views]") {
  SECTION("gives the same offset for the 0xA0000000 and 0xC0000000 views") {
    CHECK(PhysicalOffset(0xA0123450u) == 0x00123450u);
    CHECK(PhysicalOffset(0xC0123450u) == 0x00123450u);
  }

  SECTION("puts the 0xE0000000 view 4 KB further in") {
    CHECK(PhysicalOffset(0xE0000000u) == 0x1000u);
    CHECK(PhysicalOffset(0xE0122450u) == 0x00123450u);
  }
}

TEST_CASE("AliasedAcrossViews", "[guest-memory-views]") {
  SECTION("finds the same XEX bytes through the 0x8 and 0x9 views") {
    CHECK(AliasedAcrossViews(0x82000000u, 0x92000000u, 4u));
    CHECK(AliasedAcrossViews(0x92000004u, 0x82000000u, 8u));
  }

  SECTION("finds the same physical bytes through the A and C views") {
    CHECK(AliasedAcrossViews(0xA0010000u, 0xC0010010u, 0x40u));
  }

  SECTION("finds the same physical bytes through the A and E views, 4 KB apart") {
    CHECK(AliasedAcrossViews(0xA0011000u, 0xE0010000u, 4u));
    CHECK_FALSE(AliasedAcrossViews(0xA0010000u, 0xE0010000u, 0x1000u));
    CHECK(AliasedAcrossViews(0xA0010000u, 0xE0010000u, 0x1001u));
  }

  SECTION("doesn't find different bytes in two aliasing views") {
    CHECK_FALSE(AliasedAcrossViews(0x82000000u, 0x92000010u, 0x10u));
    CHECK_FALSE(AliasedAcrossViews(0xA0010000u, 0xC0020000u, 0x100u));
  }

  SECTION("leaves two ranges in the same view to Overlap") {
    CHECK_FALSE(AliasedAcrossViews(0x82000000u, 0x82000004u, 8u));
    CHECK_FALSE(AliasedAcrossViews(0xA0000000u, 0xB0000000u, 0x100u));
  }

  SECTION("never finds the heap aliased") {
    CHECK_FALSE(AliasedAcrossViews(0x00010000u, 0xA0010000u, 0x100u));
    CHECK_FALSE(AliasedAcrossViews(0x40010000u, 0x80010000u, 0x100u));
  }

  SECTION("never finds the XEX aliased with physical memory") {
    CHECK_FALSE(AliasedAcrossViews(0x80010000u, 0xA0010000u, 0x100u));
    CHECK_FALSE(AliasedAcrossViews(0xE0010000u, 0x90010000u, 0x100u));
  }
}

TEST_CASE("FlatAndUnaliased", "[guest-memory-views]") {
  SECTION("allows a copy inside the heap, overlapping or not") {
    CHECK(FlatAndUnaliased(0x40001000u, 0x40002000u, 0x100u));
    CHECK(FlatAndUnaliased(0x40001000u, 0x40001004u, 0x100u));
  }

  SECTION("allows a copy between the heap and physical memory") {
    CHECK(FlatAndUnaliased(0xA0010000u, 0x40001000u, 0x100u));
  }

  SECTION("allows a copy between different bytes of two aliasing views") {
    CHECK(FlatAndUnaliased(0xA0010000u, 0xC0020000u, 0x100u));
  }

  SECTION("refuses a copy between the same bytes of two aliasing views") {
    CHECK_FALSE(FlatAndUnaliased(0xA0010000u, 0xC0010010u, 0x40u));
    CHECK_FALSE(FlatAndUnaliased(0x92000000u, 0x82000000u, 4u));
  }

  SECTION("refuses a copy that reaches the MMIO range") {
    CHECK_FALSE(FlatAndUnaliased(0x7EFFFF00u, 0x40000000u, 0x200u));
    CHECK_FALSE(FlatAndUnaliased(0x40000000u, 0x7F000000u, 4u));
  }

  SECTION("refuses a copy whose source crosses into another view") {
    CHECK_FALSE(FlatAndUnaliased(0x40001000u, 0x8FFFFFF0u, 0x20u));
  }

  SECTION("takes the heap fast path right up to the MMIO range") {
    CHECK(FlatAndUnaliased(0x7EFFFF00u, 0x10u, 0x100u));
    CHECK_FALSE(FlatAndUnaliased(0x7EFFFF00u, 0x10u, 0x101u));
  }

  SECTION("allows an empty copy anywhere") {
    CHECK(FlatAndUnaliased(0x7F000000u, 0xFFFFFFFFu, 0u));
  }
}
