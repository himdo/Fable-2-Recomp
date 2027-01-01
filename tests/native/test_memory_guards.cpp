// The check the probes make before they read guest memory
// (src/diagnostics/host_memory.h). On Linux it always said yes, and the F5 probe
// crashed on the null string of a mercenary quest (#349).
#include <cstdint>
#include <cstring>

#include "catch_amalgamated.hpp"
#include "host_memory.h"

#ifndef _WIN32
#include <sys/mman.h>
#endif

namespace {

constexpr size_t kPage = 0x1000;

// Three pages, only the middle one usable, like a mapped guest page between two unmapped ones.
struct Pages {
  uint8_t* p;
#ifdef _WIN32
  Pages() : p(static_cast<uint8_t*>(VirtualAlloc(nullptr, 3 * kPage, MEM_RESERVE, PAGE_NOACCESS))) {
    REQUIRE(VirtualAlloc(p + kPage, kPage, MEM_COMMIT, PAGE_READWRITE) != nullptr);
  }
  ~Pages() { VirtualFree(p, 0, MEM_RELEASE); }
#else
  Pages() : p(static_cast<uint8_t*>(
                mmap(nullptr, 3 * kPage, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0))) {
    REQUIRE(mprotect(p + kPage, kPage, PROT_READ | PROT_WRITE) == 0);
  }
  ~Pages() { munmap(p, 3 * kPage); }
#endif
  uint64_t at(size_t off) const { return reinterpret_cast<uintptr_t>(p) + off; }
};

}  // namespace

TEST_CASE("Readable", "[memory-guards]") {
  using fable2::hostmem::Readable;
  Pages pages;
  CHECK(Readable(pages.at(kPage), kPage));
  CHECK(Readable(pages.at(2 * kPage - 4), 4));
  CHECK_FALSE(Readable(pages.at(0x10), 96));
  CHECK_FALSE(Readable(pages.at(kPage - 4), 8));
  CHECK_FALSE(Readable(pages.at(2 * kPage - 4), 8));
}

#ifndef _WIN32
TEST_CASE("Read", "[memory-guards]") {
  using fable2::hostmem::Read;
  Pages pages;
  std::memcpy(pages.p + kPage, "data", 4);
  char got[8] = {};
  CHECK(Read(got, pages.p + kPage, 4));
  CHECK(std::memcmp(got, "data", 4) == 0);
  CHECK_FALSE(Read(got, pages.p + 2 * kPage - 4, 8));
}
#endif
