// Checks the probes make before they touch guest memory, so a bad guest pointer
// is skipped instead of crashing the game.
#pragma once

#include <cstddef>
#include <cstdint>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/uio.h>
#include <unistd.h>
#endif

namespace fable2::hostmem {

#ifndef _WIN32
// Copies n bytes from src; false, instead of a fault, if the kernel can't read all of them.
inline bool Read(void* dst, const void* src, size_t n) {
  struct iovec local = {dst, n};
  struct iovec remote = {const_cast<void*>(src), n};
  return ::process_vm_readv(::getpid(), &local, 1, &remote, 1, 0) == static_cast<ssize_t>(n);
}
#endif

// True if every page of [h, h + n) can be read. Says nothing about writing.
inline bool Readable(uint64_t h, size_t n) {
  const uint64_t end = h + n;
  uint64_t cur = h;
  while (cur < end) {
#ifdef _WIN32
    MEMORY_BASIC_INFORMATION m = {};
    if (!VirtualQuery((void*)cur, &m, sizeof(m))) return false;
    if (m.State != MEM_COMMIT) return false;
    if (m.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return false;
    const uint64_t page_end = (uint64_t)m.BaseAddress + m.RegionSize;
    if (page_end <= cur) break;
    cur = page_end;
#else
    char byte;
    if (!Read(&byte, reinterpret_cast<const void*>(cur), 1)) return false;
    cur = (cur | 0xFFF) + 1;
#endif
  }
  return true;
}

}  // namespace fable2::hostmem
