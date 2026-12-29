// The maths of the performance session log (src/core/fable2_perf_metrics.h):
// average FPS, 1% and 0.1% lows, stutters, pacing, the "limited by" hint,
// which frames count as gameplay, and which old sessions are deleted. No game
// or GPU needed.
#include <string>
#include <vector>

#include "catch_amalgamated.hpp"
#include "fable2_perf_metrics.h"
#include "fable2_live_perf.h"

namespace {

using namespace fable2::perf;
using Catch::Approx;

FrameStats Stats(const std::vector<double>& frames, double target_ms = 0.0) {
  StutterDetector detector;
  uint64_t stutters = 0;
  double stutter_ms = 0.0;
  for (double ms : frames) {
    if (detector.Add(ms)) {
      ++stutters;
      stutter_ms += ms;
    }
  }
  return ComputeStats(frames, stutters, stutter_ms, target_ms);
}

std::vector<double> Repeat(double ms, size_t count) {
  return std::vector<double>(count, ms);
}

}  // namespace

TEST_CASE("Frame stats", "[perf-metrics]") {
  SECTION("has nothing to say about no frames") {
    const FrameStats s = Stats({});
    CHECK(s.frames == 0);
    CHECK(s.avg_fps == -1.0);
    CHECK(s.low1_fps == -1.0);
  }

  SECTION("gives the average as frames over time, not the mean of per-frame FPS") {
    // One 10 ms frame and one 30 ms frame: 2 frames in 40 ms is 50 FPS. The
    // mean of 100 and 33.3 FPS would be 66.7.
    CHECK(Stats({10.0, 30.0}).avg_fps == Approx(50.0));
  }

  SECTION("gives the 1% low as the mean of the slowest 1% of the frames") {
    std::vector<double> frames = Repeat(20.0, 198);
    frames.push_back(40.0);
    frames.push_back(60.0);  // the slowest 2 of 200: mean 50 ms
    CHECK(Stats(frames).low1_fps == Approx(20.0));
  }

  SECTION("uses at least one frame for a low") {
    std::vector<double> frames = Repeat(10.0, 9);
    frames.push_back(50.0);
    CHECK(Stats(frames).low1_fps == Approx(20.0));
  }

  SECTION("gives no 0.1% low before there are enough frames") {
    CHECK(Stats(Repeat(16.0, kMinFramesFor01Low - 1)).low01_fps == -1.0);
    CHECK(Stats(Repeat(16.0, kMinFramesFor01Low)).low01_fps == Approx(62.5));
  }

  SECTION("gives the 0.1% low from the slowest 0.1%") {
    std::vector<double> frames = Repeat(20.0, 2997);
    frames.push_back(100.0);
    frames.push_back(100.0);
    frames.push_back(100.0);  // the slowest 3 of 3000
    CHECK(Stats(frames).low01_fps == Approx(10.0));
  }

  SECTION("orders the percentiles and finds the longest frame") {
    std::vector<double> frames = Repeat(20.0, 99);
    frames.push_back(80.0);
    const FrameStats s = Stats(frames);
    CHECK(s.p50_ms == Approx(20.0));
    CHECK(s.p99_ms == Approx(20.0));
    CHECK(s.max_ms == Approx(80.0));
  }

  SECTION("measures pacing against the target only when there is one") {
    std::vector<double> frames = Repeat(33.3, 3);
    frames.push_back(40.0);
    CHECK(Stats(frames).pacing_share == -1.0);
    CHECK(Stats(frames, 1000.0 / 30.0).pacing_share == Approx(0.75));
  }

  SECTION("measures pacing at the rhythm the game ran at, a multiple of the limit") {
    // A 60 FPS limit the PC can't reach: with vsync, 33.3 ms frames are on time.
    std::vector<double> frames = Repeat(33.4, 9);
    frames.push_back(50.0);
    CHECK(Stats(frames, 1000.0 / 60.0).pacing_share == Approx(0.9));
  }

  SECTION("measures pacing against the limit itself when the game keeps up") {
    CHECK(PacingTarget(1000.0 / 60.0, 16.9) == Approx(1000.0 / 60.0));
    CHECK(PacingTarget(1000.0 / 60.0, 5.0) == Approx(1000.0 / 60.0));
    CHECK(PacingTarget(1000.0 / 60.0, 49.0) == Approx(50.0));
    CHECK(PacingTarget(0.0, 33.0) == 0.0);
  }

  SECTION("has no spread when every frame is the same") {
    CHECK(Stats(Repeat(16.0, 50)).stddev_ms == Approx(0.0).margin(1e-9));
  }

  SECTION("gives stutters per minute and their share of the time") {
    std::vector<double> frames = Repeat(33.0, 59);
    frames.push_back(120.0);  // 59 * 33 + 120 = 2067 ms
    const FrameStats s = Stats(frames);
    REQUIRE(s.stutters == 1);
    CHECK(s.stutters_per_min == Approx(60.0 / 2.067));
    CHECK(s.stutter_time_share == Approx(120.0 / 2067.0));
  }
}

TEST_CASE("Stutter detector", "[perf-metrics]") {
  SECTION("judges nothing before it has a few frames to compare with") {
    StutterDetector d;
    CHECK_FALSE(d.Add(500.0));
  }

  SECTION("flags a frame over twice the recent average and at least 50 ms") {
    StutterDetector d;
    for (int i = 0; i < 10; ++i) d.Add(33.0);
    CHECK(d.Add(70.0));
  }

  SECTION("does not flag ordinary jitter at 30 FPS") {
    StutterDetector d;
    for (int i = 0; i < 10; ++i) d.Add(30.0);
    CHECK_FALSE(d.Add(40.0));
  }

  SECTION("does not flag a short frame, however much longer than the average") {
    StutterDetector d;
    for (int i = 0; i < 10; ++i) d.Add(8.0);
    CHECK_FALSE(d.Add(45.0));
  }

  SECTION("stops flagging once the slow frames are the new normal") {
    StutterDetector d;
    for (int i = 0; i < 10; ++i) d.Add(30.0);
    int flagged = 0;
    for (int i = 0; i < 40; ++i) flagged += d.Add(100.0) ? 1 : 0;
    CHECK(flagged > 0);
    CHECK(flagged < 10);
  }
}

TEST_CASE("Limited by", "[perf-metrics]") {
  SECTION("says nothing without frames") {
    CHECK(LimitedBy({}) == "");
  }

  SECTION("names the frame cap when most of the frame waits for it") {
    ZoneMeans z;
    z.frame_ms = 33.3;
    z.limiter_ms = 15.0;
    CHECK(LimitedBy(z) == "cap");
  }

  SECTION("counts the game's own vblank wait as the cap") {
    ZoneMeans z;
    z.frame_ms = 33.3;
    z.reg_wait_ms = 12.0;
    CHECK(LimitedBy(z) == "cap");
  }

  SECTION("names the GPU when the frame waits for it to finish") {
    ZoneMeans z;
    z.frame_ms = 40.0;
    z.fence_wait_ms = 20.0;
    z.limiter_ms = 1.0;
    CHECK(LimitedBy(z) == "gpu");
  }

  SECTION("names the game when the GPU thread waits for its commands") {
    ZoneMeans z;
    z.frame_ms = 40.0;
    z.idle_ms = 25.0;
    CHECK(LimitedBy(z) == "game");
  }

  SECTION("names shaders when pipelines are still being made") {
    ZoneMeans z;
    z.frame_ms = 50.0;
    z.pipeline_wait_ms = 10.0;
    CHECK(LimitedBy(z) == "shaders");
  }

  SECTION("picks the one furthest over its share") {
    ZoneMeans z;
    z.frame_ms = 40.0;
    z.limiter_ms = 10.0;     // 25%: just the cap's share
    z.fence_wait_ms = 16.0;  // 40%: twice the GPU's share
    CHECK(LimitedBy(z) == "gpu");
  }

  SECTION("says mixed when nothing stands out") {
    ZoneMeans z;
    z.frame_ms = 40.0;
    z.limiter_ms = 2.0;
    z.fence_wait_ms = 2.0;
    z.idle_ms = 2.0;
    CHECK(LimitedBy(z) == "mixed");
  }
}

TEST_CASE("Gameplay filter", "[perf-metrics]") {
  SECTION("leaves out the menus, the front end and photo mode") {
    GameplayFilter f;
    CHECK_FALSE(f.Counts(GameState::kOther, 0.0));
    CHECK_FALSE(f.Counts(GameState::kMenu, 100.0));
    CHECK_FALSE(f.Counts(GameState::kPhotoMode, 100.0));
  }

  SECTION("leaves out the first seconds after a load") {
    GameplayFilter f;
    f.Counts(GameState::kOther, 0.0);
    CHECK_FALSE(f.Counts(GameState::kGameplay, 20.0));
    CHECK_FALSE(f.Counts(GameState::kGameplay, 29.0));
    CHECK(f.Counts(GameState::kGameplay, 30.0));
  }

  SECTION("treats the start of a session as a load") {
    GameplayFilter f;
    CHECK_FALSE(f.Counts(GameState::kGameplay, 5.0));
    CHECK(f.Counts(GameState::kGameplay, 15.0));
  }

  SECTION("doesn't wait again after a menu") {
    GameplayFilter f;
    f.Counts(GameState::kGameplay, 0.0);
    CHECK(f.Counts(GameState::kGameplay, 20.0));
    CHECK_FALSE(f.Counts(GameState::kMenu, 21.0));
    CHECK(f.Counts(GameState::kGameplay, 22.0));
  }

  SECTION("waits again after the next load") {
    GameplayFilter f;
    f.Counts(GameState::kGameplay, 0.0);
    CHECK(f.Counts(GameState::kGameplay, 20.0));
    f.Counts(GameState::kOther, 21.0);
    CHECK_FALSE(f.Counts(GameState::kGameplay, 25.0));
    CHECK(f.Counts(GameState::kGameplay, 35.0));
  }
}

TEST_CASE("Gameplay totals", "[perf-metrics]") {
  // Plays `seconds` of 20 ms frames in one state, and returns when they end.
  auto play = [](GameplayTotals& totals, GameState state, double from, double seconds) {
    ZoneMeans z;
    z.frame_ms = 20.0;
    z.fence_wait_ms = 10.0;
    const int frames = static_cast<int>(seconds * 50.0 + 0.5);
    for (int i = 1; i <= frames; ++i) totals.Add(state, from + i * 0.02, z, false);
    return from + frames * 0.02;
  };
  auto hitch = [](GameplayTotals& totals, GameState state, double from, double ms) {
    ZoneMeans z;
    z.frame_ms = ms;
    totals.Add(state, from + ms / 1000.0, z, true);
    return from + ms / 1000.0;
  };

  SECTION("leave out the hitches of a load that has already begun") {
    GameplayTotals totals;
    double t = play(totals, GameState::kGameplay, 0.0, 30.0);
    t = hitch(totals, GameState::kGameplay, t, 240.0);
    t = play(totals, GameState::kGameplay, t, 1.8);  // still marked gameplay
    play(totals, GameState::kOther, t, 5.0);
    totals.Finish();
    CHECK(totals.stutters() == 0);
    // 10 s to settle and the last 2.5 s left out: 0.46 s of those before the hitch.
    CHECK(static_cast<double>(totals.frame_ms().size()) == Approx(20.0 * 50 - 0.46 * 50).margin(2));
  }

  SECTION("keep a stutter from before that") {
    GameplayTotals totals;
    double t = play(totals, GameState::kGameplay, 0.0, 30.0);
    t = hitch(totals, GameState::kGameplay, t, 240.0);
    t = play(totals, GameState::kGameplay, t, 3.0);
    play(totals, GameState::kOther, t, 5.0);
    totals.Finish();
    CHECK(totals.stutters() == 1);
    CHECK(totals.stutter_ms() == Approx(240.0));
  }

  SECTION("measure back from the start of a load's first frame, which can take seconds") {
    GameplayTotals totals;
    double t = play(totals, GameState::kGameplay, 0.0, 30.0);
    t = hitch(totals, GameState::kGameplay, t, 240.0);
    t = play(totals, GameState::kGameplay, t, 1.0);
    hitch(totals, GameState::kOther, t, 5300.0);
    totals.Finish();
    CHECK(totals.stutters() == 0);
  }

  SECTION("keep the last seconds before a menu, and those of a session that ends in play") {
    GameplayTotals totals;
    double t = play(totals, GameState::kGameplay, 0.0, 30.0);
    t = hitch(totals, GameState::kGameplay, t, 240.0);
    t = play(totals, GameState::kMenu, t, 1.0);
    hitch(totals, GameState::kGameplay, t, 240.0);
    totals.Finish();
    CHECK(totals.stutters() == 2);
  }

  SECTION("give the mean times of the frames that counted") {
    GameplayTotals totals;
    CHECK(totals.Means().frame_ms == 0.0);
    play(totals, GameState::kGameplay, 0.0, 30.0);
    totals.Finish();
    CHECK(totals.Means().frame_ms == Approx(20.0));
    CHECK(totals.Means().fence_wait_ms == Approx(10.0));
  }
}

TEST_CASE("Tracked settings", "[perf-metrics]") {
  SECTION("aren't news while they stay as they were") {
    TrackedSetting s{"frame_limit", "60", ""};
    CHECK_FALSE(s.Note("60"));
    CHECK(s.changed_to.empty());
  }

  SECTION("keep the start value, and are news once per change") {
    TrackedSetting s{"frame_limit", "60", ""};
    CHECK(s.Note("0"));
    CHECK_FALSE(s.Note("0"));
    CHECK(s.start == "60");
    CHECK(s.changed_to == "0");
  }

  SECTION("still count as changed once they are put back") {
    TrackedSetting s{"frame_limit", "60", ""};
    s.Note("0");
    CHECK_FALSE(s.Note("60"));
    CHECK(s.changed_to == "0");
  }
}

TEST_CASE("Session retention", "[perf-metrics]") {
  auto session = [](const char* name, uint64_t bytes = 10, bool pinned = false) {
    return StoredSession{name, bytes, pinned};
  };

  SECTION("deletes nothing within the limits") {
    CHECK(SessionsToDelete({session("20261201-100000"), session("20261202-100000")}, 5, 0).empty());
  }

  SECTION("deletes the oldest sessions past the count, whatever the order given") {
    const auto doomed = SessionsToDelete(
        {session("20261203-100000"), session("20261201-100000"), session("20261202-100000")}, 1, 0);
    CHECK(doomed == std::vector<std::string>{"20261201-100000", "20261202-100000"});
  }

  SECTION("deletes the oldest sessions past the size") {
    const auto doomed = SessionsToDelete(
        {session("20261201-100000", 300), session("20261202-100000", 300),
         session("20261203-100000", 300)},
        50, 700);
    CHECK(doomed == std::vector<std::string>{"20261201-100000"});
  }

  SECTION("never deletes a pinned session, and doesn't count it") {
    const auto doomed = SessionsToDelete(
        {session("20261201-100000", 900, true), session("20261202-100000"),
         session("20261203-100000")},
        1, 100);
    CHECK(doomed == std::vector<std::string>{"20261202-100000"});
  }
}

TEST_CASE("Session files", "[perf-metrics]") {
  SECTION("names the folder after the local time, so names sort by time") {
    std::tm t{};
    t.tm_year = 2026 - 1900;
    t.tm_mon = 11;
    t.tm_mday = 20;
    t.tm_hour = 9;
    t.tm_min = 5;
    t.tm_sec = 7;
    CHECK(SessionFolderName(t) == "20261220-090507");
  }

  SECTION("escapes JSON strings") {
    CHECK(JsonString("a\"b\\c\nd\te") == "\"a\\\"b\\\\c\\nd\\te\"");
    CHECK(JsonString(std::string("x\x01y", 3)) == "\"x\\u0001y\"");
  }

  SECTION("keeps UTF-8 as it is") {
    CHECK(JsonString("Bowerstone \xC3\xA9") == "\"Bowerstone \xC3\xA9\"");
  }

  SECTION("writes a missing number as null") {
    CHECK(JsonNumber(-1.0) == "null");
    CHECK(JsonNumber(30.0) == "30.000");
  }

  SECTION("writes every stat") {
    const std::string json = StatsJson(Stats(Repeat(33.0, 100), 1000.0 / 30.0));
    CHECK(json.front() == '{');
    CHECK(json.back() == '}');
    CHECK(json.find("\"avg_fps\":30.303") != std::string::npos);
    CHECK(json.find("\"low01_fps\":null") != std::string::npos);
    CHECK(json.find("\"pacing_share\":1.000") != std::string::npos);
  }
}

#include "fable2_perf_state.h"

TEST_CASE("Game state for the session log", "[perf-metrics]") {
  using fable2::perf::GameState;
  namespace ps = fable2::perfstate;
  ps::Reset();

  SECTION("is the front end or a load before the world has updated") {
    CHECK(ps::Current(5000) == GameState::kOther);
  }

  SECTION("is gameplay while the world is on top") {
    ps::NoteWorldSample(true, false, 1000);
    CHECK(ps::Current(1200) == GameState::kGameplay);
  }

  SECTION("is a menu while the world updates under something") {
    ps::NoteWorldSample(false, false, 1000);
    CHECK(ps::Current(1200) == GameState::kMenu);
  }

  SECTION("is photo mode while photo mode is on, whatever is on top") {
    ps::NoteWorldSample(true, true, 1000);
    CHECK(ps::Current(1200) == GameState::kPhotoMode);
  }

  SECTION("goes back to the front end or a load once the world stops updating") {
    ps::NoteWorldSample(true, false, 1000);
    CHECK(ps::Current(1000 + ps::kStaleMs - 1) == GameState::kGameplay);
    CHECK(ps::Current(1000 + ps::kStaleMs) == GameState::kOther);
  }

  ps::Reset();
}

TEST_CASE("F3 uses the session low averages and a bounded gameplay window", "[perf]") {
  using namespace fable2::liveperf;
  std::vector<double> frames;
  CHECK(Recent(frames).low1_fps < 0);
  frames.assign(2999, 20.0);
  CHECK(Recent(frames).low01_fps < 0);
  frames.insert(frames.end(), 1, 80.0);
  auto result = Recent(frames);
  CHECK(result.low01_fps == Catch::Approx(25.0));
  CHECK(result.low1_fps == Catch::Approx(1000.0 / 22.0));
  frames.insert(frames.end(), kWindow, 10.0);
  result = Recent(frames);
  CHECK(result.frames == kWindow);
  CHECK(result.low01_fps == Catch::Approx(100.0));
  CHECK(result.max_ms == 10.0);
}

TEST_CASE("F3 excludes a transition hitch before a load", "[perf]") {
  using namespace fable2::perf;
  GameplayTotals totals;
  totals.Add(GameState::kGameplay, 1, {.frame_ms = 25}, false);
  totals.Add(GameState::kGameplay, 12, {.frame_ms = 25}, false);
  totals.Add(GameState::kGameplay, 16, {.frame_ms = 400}, true);
  totals.Add(GameState::kOther, 20, {.frame_ms = 3900}, true);
  totals.Add(GameState::kMenu, 21, {.frame_ms = 75}, true);
  totals.Add(GameState::kPhotoMode, 22, {.frame_ms = 120}, true);
  totals.Add(GameState::kGameplay, 23, {.frame_ms = 100}, true);
  totals.Finish();
  const auto result = fable2::liveperf::Recent(totals.frame_ms());
  CHECK(totals.transition_stutters() == 2);
  CHECK(result.frames == 1);
  CHECK(result.low1_fps == Catch::Approx(40.0));
  CHECK(totals.stutters() == 0);
}

TEST_CASE("F3 CPU time rejects missing samples and recycled thread IDs", "[perf]") {
  using namespace fable2::liveperf;
  CHECK(CpuPerFrame(1.0, 3.0, 25) == Catch::Approx(80.0));
  CHECK(CpuPerFrame(-1.0, 0.0, 25) < 0);
  CHECK(CpuPerFrame(3.0, 2.0, 25) < 0);
  CHECK(CpuPerFrame(1.0, 3.0, 0) < 0);
  CHECK(ThreadPerFrame({7, 123, 1.0}, {7, 123, 1.5}, 25) == Catch::Approx(20.0));
  CHECK(ThreadPerFrame({7, 123, 1.0}, {8, 123, 1.5}, 25) < 0);
  CHECK(ThreadPerFrame({7, 123, 1.0}, {7, 456, 1.5}, 25) < 0);
  CHECK(ThreadPerFrame({}, {}, 25) < 0);
  CHECK(ThreadSlot("GameThread (F800002C)") == 0);
  CHECK(ThreadSlot("3D Engine") == 1);
  CHECK(ThreadSlot("GPU Commands (F") == 2);
  CHECK(ThreadSlot("GameThreadWorker") == kThreads.size());
}

TEST_CASE("F3 requests coalesce and stop when the panel closes", "[perf]") {
  using namespace fable2::liveperf;
  Channel channel;
  Snapshot cached;
  CHECK_FALSE(channel.Requested());
  channel.Request(cached);
  channel.Request(cached);
  CHECK(channel.Requested());
  CHECK_FALSE(channel.Requested());
  Snapshot sample;
  sample.frames = 24;
  sample.interval.shaders = 7;
  channel.Publish(sample);
  channel.Request(cached);
  CHECK(cached.frames == 24);
  CHECK(cached.interval.shaders == 7);
  channel.Publish({});
  channel.Request(cached);
  CHECK(cached.frames == 0);
}
