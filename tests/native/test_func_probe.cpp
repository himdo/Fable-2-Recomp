// Native tests for the function tracer's probing logs: the lines
// src/core/fable2_func_probe.h writes to fable2_func_firstseen.log and
// fable2_func_minutes.log, which tools/probe_timeline.py reads (its
// FIRST_SEEN_LINE and MINUTE_LINE), and the first-seen check in
// src/core/fable2_func_trace.h.

#include "catch_amalgamated.hpp"

#include <ctime>
#include <regex>
#include <string>

#include "fable2_func_probe.h"
#include "fable2_func_trace.h"

using namespace fable2::functrace::probe;

namespace {

std::tm MakeTime(int year, int month, int day, int hour, int min, int sec) {
  std::tm t{};
  t.tm_year = year - 1900;
  t.tm_mon = month - 1;
  t.tm_mday = day;
  t.tm_hour = hour;
  t.tm_min = min;
  t.tm_sec = sec;
  return t;
}

// tools/probe_timeline.py's TIMESTAMP, FIRST_SEEN_LINE and MINUTE_LINE.
const std::string kTimestamp = R"(\[(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d{3})\])";
const std::regex kFirstSeenLine(kTimestamp + R"( (\S+))");
const std::regex kMinuteLine(kTimestamp + R"( (\d+) (\S+))");

}  // namespace

TEST_CASE("FormatLogTime writes the game log's time stamp", "[func_probe]") {
  SECTION("every field zero-padded") {
    CHECK(FormatLogTime(MakeTime(2026, 1, 2, 3, 4, 5), 6) == "[2026-01-02 03:04:05.006]");
  }
  SECTION("the largest values") {
    CHECK(FormatLogTime(MakeTime(2026, 12, 31, 23, 59, 59), 999) == "[2026-12-31 23:59:59.999]");
  }
  SECTION("milliseconds out of range are clamped") {
    CHECK(FormatLogTime(MakeTime(2026, 11, 29, 19, 7, 5), -1) == "[2026-11-29 19:07:05.000]");
    CHECK(FormatLogTime(MakeTime(2026, 11, 29, 19, 7, 5), 1000) == "[2026-11-29 19:07:05.999]");
  }
  SECTION("the current time has the same shape") {
    CHECK(std::regex_match(LocalLogTime(), std::regex(kTimestamp)));
  }
}

TEST_CASE("The log lines are the ones tools/probe_timeline.py reads", "[func_probe]") {
  const std::string time = "[2026-11-29 19:07:05.136]";

  SECTION("a first-seen line") {
    const std::string line = FirstSeenLine(time, "sub_82100000");
    CHECK(line == "[2026-11-29 19:07:05.136] sub_82100000\n");
    CHECK(std::regex_match(line.substr(0, line.size() - 1), kFirstSeenLine));
  }
  SECTION("a minute line") {
    const std::string line = MinuteLine(time, 1800, "Cloth_Step_8219ADD8");
    CHECK(line == "[2026-11-29 19:07:05.136] 1800 Cloth_Step_8219ADD8\n");
    CHECK(std::regex_match(line.substr(0, line.size() - 1), kMinuteLine));
  }
  SECTION("a count too big for 32 bits") {
    CHECK(MinuteLine(time, 5000000000ull, "a") == "[2026-11-29 19:07:05.136] 5000000000 a\n");
  }
}

TEST_CASE("MinuteDeltas gives the calls since the last minute", "[func_probe]") {
  SECTION("new names count in full, grown names by the difference") {
    const Counts prev{{"grown", 10}};
    const Counts now{{"grown", 25}, {"new", 4}};
    const auto d = MinuteDeltas(prev, now);
    REQUIRE(d.size() == 2);
    CHECK(d[0] == std::pair<std::string, uint64_t>{"grown", 15});
    CHECK(d[1] == std::pair<std::string, uint64_t>{"new", 4});
  }
  SECTION("unchanged names are left out") {
    CHECK(MinuteDeltas({{"same", 7}}, {{"same", 7}}).empty());
  }
  SECTION("a total that went down is left out, not wrapped around") {
    CHECK(MinuteDeltas({{"reset", 9}}, {{"reset", 3}}).empty());
  }
  SECTION("names that stopped running are left out") {
    CHECK(MinuteDeltas({{"gone", 5}}, {}).empty());
  }
  SECTION("sorted by name") {
    const auto d = MinuteDeltas({}, {{"c", 1}, {"a", 1}, {"b", 1}});
    REQUIRE(d.size() == 3);
    CHECK(d[0].first == "a");
    CHECK(d[1].first == "b");
    CHECK(d[2].first == "c");
  }
  SECTION("the first minute is everything so far") {
    const auto d = MinuteDeltas({}, {{"x", 1800}});
    REQUIRE(d.size() == 1);
    CHECK(d[0].second == 1800);
  }
}

// The first-seen bookkeeping in fable2_func_trace.h itself. commit_run is
// called on local ThreadStates, so no tracer thread starts and no file is
// written; only the probe flag is switched on.
namespace {

void Commit(fable2::functrace::ThreadState& ts, const char* name, uint64_t run) {
  ts.last = name;
  ts.run = run;
  fable2::functrace::commit_run(ts, /*want_summary=*/true, /*want_log=*/false);
}

std::string TakeFirstSeen() {
  std::lock_guard<std::mutex> l(fable2::functrace::probe_lock());
  std::string text;
  text.swap(fable2::functrace::probe_first_seen_buf());
  return text;
}

int Lines(const std::string& text, const std::string& name) {
  int n = 0;
  for (size_t at = text.find("] " + name + "\n"); at != std::string::npos; at = text.find("] " + name + "\n", at + 1)) ++n;
  return n;
}

}  // namespace

TEST_CASE("The tracer lists each function once, the first time any thread runs it", "[func_probe]") {
  namespace ft = fable2::functrace;
  const uint32_t probe = ft::detail::F_PROBE;

  SECTION("with probing off, nothing is listed") {
    ft::g_flags.fetch_and(~probe);
    ft::ThreadState t;
    Commit(t, "sub_82A00000", 1);
    CHECK(TakeFirstSeen().empty());
  }

  SECTION("with probing on, once per function across threads and runs") {
    ft::g_flags.fetch_or(probe);
    ft::ThreadState a;
    ft::ThreadState b;
    Commit(a, "sub_82B00000", 3);
    Commit(a, "sub_82B00004", 1);
    Commit(a, "sub_82B00000", 2);  // a's second run of it
    Commit(b, "sub_82B00000", 1);  // new to b, not to the session
    Commit(b, "sub_82B00008", 5);
    const std::string text = TakeFirstSeen();
    CHECK(Lines(text, "sub_82B00000") == 1);
    CHECK(Lines(text, "sub_82B00004") == 1);
    CHECK(Lines(text, "sub_82B00008") == 1);
    CHECK(text.find("sub_82B00000") < text.find("sub_82B00004"));  // in the order first seen
    ft::g_flags.fetch_and(~probe);
  }

  SECTION("the counts still add up") {
    ft::g_flags.fetch_or(probe);
    ft::ThreadState t;
    Commit(t, "sub_82C00000", 4);
    Commit(t, "sub_82C00000", 6);
    CHECK(t.counts["sub_82C00000"] == 10);
    (void)TakeFirstSeen();
    ft::g_flags.fetch_and(~probe);
  }
}
