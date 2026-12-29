// Sample named Windows threads on the session writer. Include kernel time
// and reject recycled thread IDs by comparing the creation time as well.
#pragma once

#include "fable2_live_perf.h"

#include <windows.h>
#include <tlhelp32.h>

namespace fable2::liveperf {

inline uint64_t Ticks(FILETIME time) {
  return (uint64_t(time.dwHighDateTime) << 32) | time.dwLowDateTime;
}

inline Threads SampleThreads(const Threads& previous) {
  Threads next{};
  using Description = HRESULT(WINAPI*)(HANDLE, PWSTR*);
  static const auto describe = reinterpret_cast<Description>(
      GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetThreadDescription"));
  if (!describe) return next;
  const DWORD pid = GetCurrentProcessId();
  auto read = [&](DWORD id) {
    HANDLE thread = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, id);
    if (!thread) return;
    FILETIME created{}, exited{}, kernel{}, user{};
    PWSTR name = nullptr;
    if (GetProcessIdOfThread(thread) == pid &&
        GetThreadTimes(thread, &created, &exited, &kernel, &user) &&
        !Ticks(exited) && SUCCEEDED(describe(thread, &name)) && name) {
      // The three names are ASCII. Stop before any non-ASCII text.
      char prefix[32]{};
      for (size_t i = 0; i + 1 < sizeof(prefix) && name[i] && name[i] < 128; ++i)
        prefix[i] = static_cast<char>(name[i]);
      const size_t slot = ThreadSlot(prefix);
      if (slot < next.size())
        next[slot] = {id, Ticks(created), (Ticks(kernel) + Ticks(user)) / 1e7};
    }
    LocalFree(name);
    CloseHandle(thread);
  };
  // Only enumerate on first use or if a thread hasn't started or has exited.
  for (const auto& t : previous)
    if (t.id) read(static_cast<DWORD>(t.id));
  if (std::all_of(next.begin(), next.end(), [](const auto& t) { return t.id != 0; })) return next;
  HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
  if (list == INVALID_HANDLE_VALUE) return next;
  THREADENTRY32 entry{};
  entry.dwSize = sizeof(entry);
  if (Thread32First(list, &entry)) {
    do {
      if (entry.th32OwnerProcessID == pid) read(entry.th32ThreadID);
    } while (Thread32Next(list, &entry));
  }
  CloseHandle(list);
  return next;
}

}  // namespace fable2::liveperf
