// fable2_func_probe.h - the lines of the function tracer's two probing logs.
//
// With FABLE2_FUNC_TRACE_PROBE=1 (tools/fable2-functrace.cmd probe), the
// tracer in fable2_func_trace.h also writes:
//
//   fable2_func_firstseen.log  "[2026-11-29 19:07:05.136] <name>"
//                              once per function, the first time it ran
//   fable2_func_minutes.log    "[2026-11-29 19:08:00.002] <calls> <name>"
//                              every minute, per function called in it
//
// tools/probe_timeline.py reads both and lines them up with the notes typed
// in the console (`f2 echo ...`), which the game log stamps the same way:
// local time, "[%Y-%m-%d %H:%M:%S.%e]" (rex/logging/types.h). Change the
// formats here and in the tool together.
//
// No SDK or game dependencies, so tests/native/test_func_probe.cpp can test
// it on its own.

#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace fable2::functrace::probe {

// "[YYYY-MM-DD HH:MM:SS.mmm]" for a broken-down local time and milliseconds.
inline std::string FormatLogTime(const std::tm& t, int ms) {
  char text[32];
  std::snprintf(text, sizeof(text), "[%04d-%02d-%02d %02d:%02d:%02d.%03d]", t.tm_year + 1900, t.tm_mon + 1,
                t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec, std::clamp(ms, 0, 999));
  return text;
}

// The current local time in the game log's format.
inline std::string LocalLogTime() {
  const auto now = std::chrono::system_clock::now();
  const std::time_t secs = std::chrono::system_clock::to_time_t(now);
  const int ms = static_cast<int>(
      std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000);
  std::tm t{};
#ifdef _WIN32
  localtime_s(&t, &secs);
#else
  localtime_r(&secs, &t);
#endif
  return FormatLogTime(t, ms);
}

// One line of fable2_func_firstseen.log, newline included.
inline std::string FirstSeenLine(const std::string& time, const std::string& name) {
  return time + " " + name + "\n";
}

// One line of fable2_func_minutes.log, newline included.
inline std::string MinuteLine(const std::string& time, uint64_t calls, const std::string& name) {
  return time + " " + std::to_string(calls) + " " + name + "\n";
}

using Counts = std::unordered_map<std::string, uint64_t>;

// The calls each function made since `prev` was taken: every name whose total
// in `now` grew, with the difference, sorted by name. Unchanged names are left
// out, and so is a total that went down (it can't, short of a reset; better
// nothing than a wrapped-around number).
inline std::vector<std::pair<std::string, uint64_t>> MinuteDeltas(const Counts& prev, const Counts& now) {
  std::vector<std::pair<std::string, uint64_t>> out;
  for (const auto& [name, total] : now) {
    const auto it = prev.find(name);
    const uint64_t before = it == prev.end() ? 0 : it->second;
    if (total > before) out.emplace_back(name, total - before);
  }
  std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
  return out;
}

}  // namespace fable2::functrace::probe
