// Finds where prompt textures sit in guest memory: one pass over memory for
// any number of textures, trying only 4 KB aligned addresses because Xenos
// texture base addresses are 4 KB aligned.
#ifndef FABLE2_CORE_KEYCAP_TEXTURE_SCAN_H
#define FABLE2_CORE_KEYCAP_TEXTURE_SCAN_H

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace fable2::keycap {

struct ScanTarget {
  std::vector<uint8_t> bytes;  // the exact bytes to find
  int found = 0;
  uint64_t offsets[4] = {0, 0, 0, 0};  // byte offsets from the start of memory
};

inline constexpr uint64_t kTextureAlignment = 0x1000;

// Offset of the first 8-byte window that isn't one repeated byte, so the quick
// check rejects blank pages.
inline size_t DistinctiveWindow(const std::vector<uint8_t>& bytes) {
  for (size_t k = 0; k + 8 <= bytes.size(); ++k)
    if (std::memcmp(bytes.data() + k, bytes.data() + k + 1, 7) != 0) return k;
  return 0;
}

// Readable 4 KB ranges inside [0, size) of the physical view. The view is
// pre-committed for the GPU, but the guest can still allocate and protect
// 4 KB pages inside it (e.g. a physical scratch page), and reading one faults.
// On Windows we ask VirtualQuery; elsewhere we scan the whole range.
inline std::vector<std::pair<uint64_t, uint64_t>> ReadableRanges(const uint8_t* memory,
                                                                uint64_t size) {
  std::vector<std::pair<uint64_t, uint64_t>> ranges;
#ifdef _WIN32
  auto* at = memory;
  auto* const end = memory + size;
  MEMORY_BASIC_INFORMATION mbi{};
  while (at < end && VirtualQuery(at, &mbi, sizeof(mbi))) {
    if (mbi.State == MEM_COMMIT &&
        (mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY)))
      ranges.emplace_back(static_cast<uint64_t>(at - memory),
                          static_cast<uint64_t>(at - memory) + mbi.RegionSize);
    at += mbi.RegionSize;
  }
#else
  ranges.emplace_back(0, size);
#endif
  return ranges;
}

// Records up to four places each target occurs. All-zero targets are skipped:
// they would match any blank page. Unreadable pages are skipped so a page the
// guest has remapped (e.g. a physical scratch page in the middle of the
// view) can't crash the scan.
inline void FindAll(const uint8_t* memory, uint64_t size, std::vector<ScanTarget>& targets) {
  struct Search {
    ScanTarget* target;
    size_t key;
  };
  std::vector<Search> searches;
  for (auto& t : targets) {
    t.found = 0;
    const bool blank = std::all_of(t.bytes.begin(), t.bytes.end(), [](uint8_t v) { return v == 0; });
    if (t.bytes.size() >= 8 && !blank) searches.push_back({&t, DistinctiveWindow(t.bytes)});
  }
  for (const auto& [range_start, range_end] : ReadableRanges(memory, size)) {
    for (uint64_t off = range_start; off < range_end; off += kTextureAlignment) {
      for (auto& [t, key] : searches) {
        const auto& b = t->bytes;
        if (t->found == 4 || off + b.size() > size) continue;
        if (std::memcmp(memory + off + key, b.data() + key, 8) != 0) continue;
        if (std::memcmp(memory + off, b.data(), b.size()) == 0) t->offsets[t->found++] = off;
      }
    }
  }
}

}  // namespace fable2::keycap

#endif  // FABLE2_CORE_KEYCAP_TEXTURE_SCAN_H
