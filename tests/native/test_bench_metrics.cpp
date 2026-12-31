// The in-game benchmark's results (src/core/fable2_bench_metrics.h): laps that
// count and laps that don't, what a difference between two runs means, and
// writing a result and finding the previous one. No game or GPU needed.
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>

#include "catch_amalgamated.hpp"
#include "fable2_bench_metrics.h"

namespace {

using namespace fable2::bench;
using Catch::Approx;
namespace fs = std::filesystem;

fable2::perf::ZoneMeans Frame(double ms) {
  fable2::perf::ZoneMeans z;
  z.frame_ms = ms;
  z.fence_wait_ms = ms * 0.5;
  return z;
}

void AddFrames(PartRecorder& part, double ms, int count, uint32_t draws = 1000) {
  for (int i = 0; i < count; ++i) part.AddFrame(Frame(ms), draws);
}

PartResult Part(const std::string& id, double ms) {
  PartRecorder recorder;
  AddFrames(recorder, ms, 200);
  recorder.EndLap(true);
  return recorder.Result(id);
}

RunResult Run(const std::string& started, double ms) {
  RunResult run;
  run.complete = true;
  run.started = started;
  run.scene = "memory_lane";
  run.scene_version = 1;
  run.version = "1.8.0";
  run.commit = "abc1234";
  run.renderer = "D3D12";
  run.settings = {{"resolution_scale", "2"}, {"vsync", "false"}};
  run.parts = {Part("frozen", ms), Part("living", ms * 1.1)};
  return run;
}

// A fresh folder under the system's temporary one, removed again afterwards.
struct TempFolder {
  fs::path path = fs::temp_directory_path() / "fable2_test_bench_metrics";
  TempFolder() { fs::remove_all(path); }
  ~TempFolder() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};

void WriteResult(const fs::path& folder, const std::string& text) {
  fs::create_directories(folder);
  std::ofstream(folder / kResultFile, std::ios::binary) << text;
}

}  // namespace

TEST_CASE("Benchmark laps", "[bench-metrics]") {
  SECTION("add up over the laps that counted") {
    PartRecorder part;
    AddFrames(part, 20.0, 100, 1000);
    part.EndLap(true);
    AddFrames(part, 40.0, 100, 2000);
    part.EndLap(true);
    const PartResult r = part.Result("frozen");
    CHECK(r.id == "frozen");
    CHECK(r.laps == 2);
    CHECK(r.stats.frames == 200);
    CHECK(r.stats.avg_fps == Approx(200.0 / 6.0));  // 200 frames in 6 s
    CHECK(r.draws_per_frame == Approx(1500.0));
    CHECK(r.limited_by == "gpu");
  }

  SECTION("leave nothing behind when the lap was disturbed") {
    PartRecorder part;
    AddFrames(part, 20.0, 100);
    part.EndLap(true);
    AddFrames(part, 500.0, 50, 9000);
    part.EndLap(false);
    const PartResult r = part.Result("frozen");
    CHECK(r.laps == 1);
    CHECK(r.stats.avg_fps == Approx(50.0));
    CHECK(r.stats.stutters == 0);
    CHECK(r.draws_per_frame == Approx(1000.0));
  }

  SECTION("don't call the start of a slower lap a stutter") {
    PartRecorder part;
    AddFrames(part, 20.0, 100);
    part.EndLap(true);
    AddFrames(part, 60.0, 100);
    part.EndLap(true);
    CHECK(part.Result("frozen").stats.stutters == 0);
  }

  SECTION("count a stutter inside a lap") {
    PartRecorder part;
    AddFrames(part, 20.0, 50);
    AddFrames(part, 120.0, 1);
    AddFrames(part, 20.0, 50);
    part.EndLap(true);
    CHECK(part.Result("frozen").stats.stutters == 1);
  }

  SECTION("have nothing to say without a finished lap") {
    PartRecorder part;
    AddFrames(part, 20.0, 100);
    const PartResult r = part.Result("frozen");
    CHECK(r.laps == 0);
    CHECK(r.stats.avg_fps == -1.0);
    CHECK(r.draws_per_frame == -1.0);
    CHECK(r.limited_by.empty());
  }
}

TEST_CASE("Benchmark verdicts", "[bench-metrics]") {
  auto average = [](double current, double previous) {
    return CompareFps(current, previous, kAvgNoise, kAvgSmall).verdict;
  };

  SECTION("call a difference below 3% noise, either way") {
    CHECK(average(102.9, 100.0) == Verdict::kNoise);
    CHECK(average(97.1, 100.0) == Verdict::kNoise);
    CHECK(average(100.0, 100.0) == Verdict::kNoise);
  }

  SECTION("ask for a second run between 3% and 8%") {
    CHECK(average(103.1, 100.0) == Verdict::kSmallBetter);
    CHECK(average(107.9, 100.0) == Verdict::kSmallBetter);  // a launch that is fast by itself
    CHECK(average(92.1, 100.0) == Verdict::kSmallWorse);
  }

  SECTION("say better or worse above 8%") {
    CHECK(average(108.1, 100.0) == Verdict::kBetter);
    CHECK(average(91.9, 100.0) == Verdict::kWorse);
  }

  SECTION("give the change as a share of the previous value") {
    CHECK(CompareFps(55.0, 50.0, kAvgNoise, kAvgSmall).change == Approx(0.10));
  }

  SECTION("give the 1% low more room") {
    auto low = [](double current) {
      return CompareFps(current, 100.0, kLow1Noise, kLow1Small).verdict;
    };
    CHECK(low(108.9) == Verdict::kNoise);
    CHECK(low(109.1) == Verdict::kSmallBetter);
    CHECK(low(87.1) == Verdict::kSmallWorse);
    CHECK(low(113.1) == Verdict::kBetter);
  }

  SECTION("stay silent when either number is missing") {
    CHECK(average(-1.0, 100.0) == Verdict::kNone);
    CHECK(average(100.0, -1.0) == Verdict::kNone);
    CHECK(average(100.0, 0.0) == Verdict::kNone);
  }
}

TEST_CASE("Comparing benchmark runs", "[bench-metrics]") {
  SECTION("shows only the current numbers on a first run") {
    const Comparison c = CompareRuns(Run("20261226-120000", 20.0), std::nullopt);
    REQUIRE(c.parts.size() == 2);
    CHECK_FALSE(c.parts[0].previous.has_value());
    CHECK(c.parts[0].avg.verdict == Verdict::kNone);
    CHECK(c.changes.empty());
  }

  SECTION("matches the parts by name, not by position") {
    RunResult previous = Run("20261225-120000", 20.0);
    std::swap(previous.parts[0], previous.parts[1]);
    const Comparison c = CompareRuns(Run("20261226-120000", 20.0), previous);
    REQUIRE(c.parts.size() == 2);
    CHECK(c.parts[0].id == "frozen");
    CHECK(c.parts[0].avg.change == Approx(0.0));
    CHECK(c.parts[1].avg.change == Approx(0.0));
  }

  SECTION("lists the settings and build that changed") {
    const RunResult previous = Run("20261225-120000", 20.0);
    RunResult current = Run("20261226-120000", 16.0);
    current.settings[0].second = "1";
    current.commit = "def5678";
    const Comparison c = CompareRuns(current, previous);
    CHECK(c.parts[0].avg.verdict == Verdict::kBetter);
    REQUIRE(c.changes.size() == 2);
    CHECK(c.changes[0].name == "commit");
    CHECK(c.changes[1].name == "resolution_scale");
    CHECK(c.changes[1].previous == "2");
    CHECK(c.changes[1].current == "1");
  }

  SECTION("doesn't call a setting changed that the older run never recorded") {
    const RunResult previous = Run("20261225-120000", 20.0);
    RunResult current = Run("20261226-120000", 20.0);
    current.settings.emplace_back("new_setting", "true");
    CHECK(CompareRuns(current, previous).changes.empty());
  }
}

TEST_CASE("Benchmark result files", "[bench-metrics]") {
  SECTION("read back what was written") {
    RunResult run = Run("20261226-120000", 20.0);
    run.settings.emplace_back("odd", "a \"quoted\" \\ value\nwith\ttabs\x01");
    run.load_seconds = 3.25;
    const std::optional<RunResult> back = ParseRun(RunJson(run));
    REQUIRE(back);
    CHECK(back->complete);
    CHECK(back->started == run.started);
    CHECK(back->scene == run.scene);
    CHECK(back->scene_version == 1);
    CHECK(back->commit == "abc1234");
    CHECK(back->renderer == "D3D12");
    CHECK(back->settings == run.settings);
    CHECK(back->load_seconds == Approx(3.25));
    REQUIRE(back->parts.size() == 2);
    CHECK(back->parts[1].id == "living");
    CHECK(back->parts[1].laps == 1);
    CHECK(back->parts[1].limited_by == "gpu");
    CHECK(back->parts[1].stats.frames == 200);
    CHECK(back->parts[1].stats.avg_fps == Approx(run.parts[1].stats.avg_fps).margin(0.001));
    CHECK(back->parts[1].stats.low01_fps == -1.0);  // too few frames: null, not 0
  }

  SECTION("read back a run without parts") {
    RunResult run = Run("20261226-120000", 20.0);
    run.parts.clear();
    REQUIRE(ParseRun(RunJson(run)));
    CHECK(ParseRun(RunJson(run))->parts.empty());
  }

  SECTION("never read a damaged file as a result") {
    const std::string whole = RunJson(Run("20261226-120000", 20.0));
    // Cut off anywhere before its closing brace, it isn't a result.
    for (size_t length = 0; length < whole.rfind('}'); ++length) {
      INFO("cut at " << length);
      REQUIRE_FALSE(ParseRun(whole.substr(0, length)));
    }
    CHECK_FALSE(ParseRun("not json"));
    CHECK_FALSE(ParseRun("[]"));
    CHECK_FALSE(ParseRun(whole + "x"));
    CHECK_FALSE(ParseRun(std::string(100000, '[')));
  }

  SECTION("never read another format") {
    std::string other = RunJson(Run("20261226-120000", 20.0));
    other.replace(other.find("\"format\": 1"), 11, "\"format\": 2");
    CHECK_FALSE(ParseRun(other));
  }
}

TEST_CASE("What a crowd costs", "[bench-metrics]") {
  auto part = [](const std::string& id, double fps) {
    PartResult p;
    p.id = id;
    p.stats.avg_fps = fps;
    return p;
  };
  RunResult run;
  run.parts = {part(PartId(false, 0), 50.0), part(PartId(true, 0), 40.0),
               part(PartId(false, 20), 40.0), part(PartId(true, 20), 32.0)};

  SECTION("is told against the same part with nobody there") {
    const auto frozen = CostOfCrowd(run, run.parts[2]);
    REQUIRE(frozen);
    CHECK(frozen->fps == Approx(-0.2));
    CHECK(frozen->ms == Approx(5.0));
    const auto living = CostOfCrowd(run, run.parts[3]);
    REQUIRE(living);
    CHECK(living->ms == Approx(6.25));
  }

  SECTION("is nothing for an empty scene or a tour") {
    CHECK_FALSE(CostOfCrowd(run, run.parts[0]));
    run.parts = {part("frozen", 50.0)};
    CHECK_FALSE(CostOfCrowd(run, run.parts[0]));
  }

  SECTION("is unknown without a part to compare with") {
    CHECK_FALSE(CostOfCrowd(run, part("other-5", 30.0)));
  }
}

TEST_CASE("Finding the previous benchmark", "[bench-metrics]") {
  TempFolder temp;
  const RunResult current = Run("20261226-120000", 20.0);

  SECTION("finds nothing without earlier runs") {
    CHECK_FALSE(LoadPrevious(temp.path, current));
    REQUIRE(SaveRun(temp.path, current));
    CHECK_FALSE(LoadPrevious(temp.path, current));  // not itself
  }

  SECTION("takes the newest earlier run") {
    REQUIRE(SaveRun(temp.path, Run("20261224-120000", 30.0)));
    REQUIRE(SaveRun(temp.path, Run("20261225-120000", 25.0)));
    REQUIRE(SaveRun(temp.path, Run("20261227-120000", 10.0)));  // later
    const std::optional<RunResult> previous = LoadPrevious(temp.path, current);
    REQUIRE(previous);
    CHECK(previous->started == "20261225-120000");
  }

  SECTION("passes over cancelled runs, other scenes and other scene versions") {
    REQUIRE(SaveRun(temp.path, Run("20261220-120000", 30.0)));
    RunResult cancelled = Run("20261221-120000", 25.0);
    cancelled.complete = false;
    RunResult scene = Run("20261222-120000", 25.0);
    scene.scene = "market";
    RunResult version = Run("20261223-120000", 25.0);
    version.scene_version = 2;
    REQUIRE(SaveRun(temp.path, cancelled));
    REQUIRE(SaveRun(temp.path, scene));
    REQUIRE(SaveRun(temp.path, version));
    const std::optional<RunResult> previous = LoadPrevious(temp.path, current);
    REQUIRE(previous);
    CHECK(previous->started == "20261220-120000");
  }

  SECTION("passes over damaged files and empty folders") {
    REQUIRE(SaveRun(temp.path, Run("20261220-120000", 30.0)));
    WriteResult(temp.path / "20261224-120000", "{\"format\": 1, \"comp");
    fs::create_directories(temp.path / "20261225-120000");
    const std::optional<RunResult> previous = LoadPrevious(temp.path, current);
    REQUIRE(previous);
    CHECK(previous->started == "20261220-120000");
  }

  SECTION("leaves no temporary file behind") {
    REQUIRE(SaveRun(temp.path, current));
    CHECK(fs::exists(temp.path / current.started / kResultFile));
    CHECK_FALSE(fs::exists(temp.path / current.started / "result.json.tmp"));
  }
}
