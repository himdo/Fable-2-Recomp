#pragma once

// [perf] prefer_performance_cores: on a hybrid CPU (performance and efficiency
// cores), restrict the process to the logical processors of the highest
// efficiency class, which are the performance cores. Windows 10 has no Thread
// Director, so without this the game's busiest threads can be scheduled on an
// efficiency core. Called from Fable2App::OnConfigure, before the runtime starts
// its threads, so every thread inherits the mask.

#include <rex/logging/log_category.h>  // REXSYS_* logging

#include <algorithm>
#include <cstdint>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace fable2 {

#ifdef _WIN32
inline void ApplyPerformanceCoreAffinity() {
  ULONG length = 0;
  GetSystemCpuSetInformation(nullptr, 0, &length, GetCurrentProcess(), 0);
  if (!length) {
    return;
  }
  std::vector<uint8_t> buffer(length);
  if (!GetSystemCpuSetInformation(reinterpret_cast<PSYSTEM_CPU_SET_INFORMATION>(buffer.data()),
                                  length, &length, GetCurrentProcess(), 0)) {
    return;
  }
  // Only processor group 0: the process starts there, and an affinity mask
  // covers one group.
  BYTE max_class = 0, min_class = 0xFF;
  for (ULONG offset = 0; offset < length;) {
    const auto* entry = reinterpret_cast<const SYSTEM_CPU_SET_INFORMATION*>(buffer.data() + offset);
    if (entry->Type == CpuSetInformation && entry->CpuSet.Group == 0) {
      max_class = std::max(max_class, entry->CpuSet.EfficiencyClass);
      min_class = std::min(min_class, entry->CpuSet.EfficiencyClass);
    }
    offset += entry->Size;
  }
  if (max_class == min_class) {
    return;  // All cores are of one kind.
  }
  DWORD_PTR mask = 0;
  for (ULONG offset = 0; offset < length;) {
    const auto* entry = reinterpret_cast<const SYSTEM_CPU_SET_INFORMATION*>(buffer.data() + offset);
    if (entry->Type == CpuSetInformation && entry->CpuSet.Group == 0 &&
        entry->CpuSet.EfficiencyClass == max_class &&
        entry->CpuSet.LogicalProcessorIndex < sizeof(DWORD_PTR) * 8) {
      mask |= DWORD_PTR(1) << entry->CpuSet.LogicalProcessorIndex;
    }
    offset += entry->Size;
  }
  DWORD_PTR process_mask = 0, system_mask = 0;
  if (GetProcessAffinityMask(GetCurrentProcess(), &process_mask, &system_mask)) {
    mask &= process_mask;
  }
  if (mask && SetProcessAffinityMask(GetCurrentProcess(), mask)) {
    REXSYS_INFO("[perf] prefer_performance_cores: running on the performance cores (mask {:X})",
                uint64_t(mask));
  }
}
#else
inline void ApplyPerformanceCoreAffinity() {}
#endif

}  // namespace fable2
