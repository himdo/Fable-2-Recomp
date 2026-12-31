// A whole benchmark run (src/core/fable2_bench_run.h) against a game that isn't
// there: a clock that only Sleep() moves, and a note of everything it was asked.

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "catch_amalgamated.hpp"

#include "fable2_bench_run.h"
#include "fable2_bench_scenes.h"

using namespace fable2::bench;
using Catch::Approx;

namespace {

struct FakeGame : Host {
  // How this game behaves.
  std::map<std::string, std::vector<std::string>> answers = {
      {"block", {"blocked"}}, {"arrived", {"yes"}}, {"count", {"0"}}};
  std::string broken_step;
  double load_seconds = 10.0;
  double stop_at = 1e9;
  std::vector<std::pair<double, double>> away;  // when something is in the way
  std::vector<std::pair<double, double>> busy;  // when the player isn't in the game
  bool stop_in_lap = false;                     // the player stops during lap 1
  std::string window = "2560x1440";
  std::vector<std::pair<double, std::string>> resized;  // from when, to what
  int strangers = 0;                            // who join the crowd

  // What was asked of it.
  double now = 100.0;
  std::vector<std::string> steps;
  std::vector<Banner> banners;
  std::vector<double> flights;                     // when each lap began
  std::vector<std::pair<double, double>> windows;  // the frames that were counted
  std::vector<bool> flown_frozen;                  // per lap, with the warm-up
  bool limits_lifted = false, ever_lifted = false, camera = false, frozen = true;
  int people = 0;
  double loaded_at = 1e9;

  bool Asked(const std::string& step) const {
    return std::find(steps.begin(), steps.end(), step) != steps.end();
  }

  double Now() override { return now; }
  void Sleep(double seconds) override { now += seconds; }
  bool StopRequested() override {
    return now >= stop_at || (stop_in_lap && flights.size() == 2 && now > flights[1] + 5.0);
  }
  std::optional<std::string> Script(const std::string& step, double) override {
    steps.push_back(step);
    now += 0.1;
    if (step == broken_step) return std::nullopt;
    if (step == "load") loaded_at = now + load_seconds;
    // Placed while the world stands still, people would never turn up.
    if (step.rfind("people ", 0) == 0 && !frozen) people = std::atoi(step.c_str() + step.rfind(' '));
    if (step.rfind("count 1 ", 0) == 0) return std::to_string(people + strangers);
    auto& list = answers[step];
    if (list.empty()) return std::string();
    const std::string answer = list.front();
    if (list.size() > 1) list.erase(list.begin());
    return answer;
  }
  bool Playing() override {
    for (const auto& [from, to] : busy)
      if (now >= from && now < to) return false;
    return true;
  }
  bool Loaded() override { return now >= loaded_at; }
  void LiftLimits() override { limits_lifted = ever_lifted = true; }
  void RestoreLimits() override { limits_lifted = false; }
  void HoldCamera(bool hold) override { camera = hold; }
  bool CameraHeld() override { return camera; }
  void Freeze(bool on) override { frozen = on; }
  void Fly(const CameraPath&, double start) override {
    flights.push_back(start);
    flown_frozen.push_back(frozen);
  }
  bool Disturbed() override {
    for (const auto& [from, to] : away)
      if (now >= from && now < to) return true;
    return false;
  }
  std::string WindowSize() override {
    std::string size = window;
    for (const auto& [from, to] : resized)
      if (now >= from) size = to;
    return size;
  }
  std::vector<Frame> Frames(double from, double to) override {
    windows.push_back({from, to});
    Frame frame;
    frame.zones.frame_ms = 20.0 + people;  // everyone costs a millisecond
    frame.draws = 3000;
    return std::vector<Frame>(size_t((to - from) * 50.0), frame);
  }
  void Show(const Progress& progress) override { banners.push_back(progress.banner); }
};

Outcome Run(FakeGame& game) {
  const Scene lane{"lane", 1, "", {{0, 0, 2, 0, 0}, {0, 50, 2, 0, 0}}};
  RunResult result;
  result.started = "20261226-120000";
  return RunScene(game, lane, result);
}

Outcome RunCrowd(FakeGame& game) {
  Scene crowd{"crowd", 1, "", {{0, 0, 2, 0, 0}}, 20.0, 1};
  crowd.crowd = {0, 5, 10};
  return RunScene(game, crowd, RunResult{});
}

// However a run ends, the player gets their game back.
void CheckPutBack(const FakeGame& game) {
  CHECK_FALSE(game.limits_lifted);
  CHECK_FALSE(game.camera);
}

}  // namespace

TEST_CASE("A benchmark run", "[bench-run]") {
  FakeGame game;

  SECTION("prepares the area, measures two laps after a warm-up, and quits") {
    const Outcome out = Run(game);
    REQUIRE(out.end == End::kFinished);
    CHECK(game.steps == std::vector<std::string>{"block", "load", "arrived", "clear", "empty",
                                                 "count", "count", "quit"});
    CHECK(game.flights.size() == 3);
    REQUIRE(game.windows.size() == 2);
    CHECK(game.windows[0].first == game.flights[1]);  // not the warm-up
    CHECK(game.windows[0].second == Approx(game.flights[1] + 30.0));
    CheckPutBack(game);

    CHECK(out.result.complete);
    CHECK(out.result.started == "20261226-120000");
    CHECK(out.result.scene == "lane");
    REQUIRE(out.result.parts.size() == 1);
    CHECK(out.result.parts[0].id == "frozen");
    CHECK(out.result.parts[0].laps == 2);
    CHECK(out.result.parts[0].stats.avg_fps == Approx(50.0));
    CHECK(out.result.parts[0].draws_per_frame == Approx(3000.0));
    CHECK(out.result.load_seconds == Approx(10.0).margin(0.2));
  }

  SECTION("changes nothing when no game is loaded") {
    game.broken_step = "block";
    const Outcome out = Run(game);
    CHECK(out.end == End::kFailed);
    CHECK(game.steps == std::vector<std::string>{"block"});  // no quit either
    CHECK_FALSE(game.ever_lifted);
    CheckPutBack(game);
  }

  SECTION("quits when a step doesn't work") {
    game.broken_step = "clear";
    const Outcome out = Run(game);
    CHECK(out.end == End::kFailed);
    CHECK(out.error.find("clear") != std::string::npos);
    CHECK(game.steps.back() == "quit");
    CHECK_FALSE(out.result.complete);
  }

  SECTION("empties the area again when someone is left") {
    game.answers["count"] = {"3", "1", "0"};
    CHECK(Run(game).end == End::kFinished);
    CHECK(std::count(game.steps.begin(), game.steps.end(), "empty") == 3);
  }

  SECTION("doesn't measure an area that won't empty") {
    game.answers["count"] = {"2"};
    const Outcome out = Run(game);
    CHECK(out.end == End::kFailed);
    CHECK(game.flights.empty());
    CHECK(game.steps.back() == "quit");
  }

  SECTION("doesn't count when someone turned up during the laps") {
    game.answers["count"] = {"0", "1"};
    const Outcome out = Run(game);
    CHECK(out.end == End::kFailed);
    CHECK_FALSE(out.result.complete);
    CheckPutBack(game);
  }

  SECTION("gives up on a load that never ends") {
    game.load_seconds = 1e6;
    CHECK(Run(game).end == End::kFailed);
    CHECK(game.now < 1000.0);
    CHECK(game.steps.back() == "quit");
  }
}

TEST_CASE("A benchmark run with a crowd", "[bench-run]") {
  FakeGame game;

  SECTION("measures every step frozen and then living, with more people each time") {
    const Outcome out = RunCrowd(game);
    REQUIRE(out.end == End::kFinished);
    CHECK(game.steps ==
          std::vector<std::string>{"block", "load", "arrived", "clear", "empty", "count",  //
                                   "count", "count",                                       //
                                   "people 1 5", "hold 1 5", "count 1 5", "count 1 5",     //
                                   "people 6 10", "hold 6 10", "count 1 10", "count 1 10", "quit"});
    CHECK(game.flown_frozen == std::vector<bool>{true, true, false, true, false, true, false});
    REQUIRE(out.result.parts.size() == 6);
    const std::vector<std::string> ids = {"frozen-0", "living-0",  "frozen-5",
                                          "living-5", "frozen-10", "living-10"};
    for (size_t i = 0; i < ids.size(); ++i) {
      CHECK(out.result.parts[i].id == ids[i]);
      CHECK(out.result.parts[i].laps == 1);
    }
    CHECK(out.result.parts[5].stats.avg_fps == Approx(1000.0 / 30.0));
    CheckPutBack(game);
  }

  SECTION("fails when somebody else turns up") {
    game.strangers = 1;
    const Outcome out = RunCrowd(game);
    CHECK(out.end == End::kFailed);
    CHECK(out.error.find("frozen-5") != std::string::npos);
    CHECK_FALSE(out.result.complete);
    CheckPutBack(game);
  }

  SECTION("fails when a guard isn't there or left their place") {
    game.broken_step = "count 1 10";
    CHECK(RunCrowd(game).end == End::kFailed);
    CHECK(game.steps.back() == "quit");
  }

  SECTION("waits for a player who is away before it places anyone") {
    FakeGame undisturbed;
    RunCrowd(undisturbed);
    const double living_0_ends = undisturbed.flights[2] + 20.0;
    game.away = {{living_0_ends + 0.1, living_0_ends + 30.0}};
    REQUIRE(RunCrowd(game).end == End::kFinished);
    CHECK(game.flights.size() == undisturbed.flights.size());  // no lap was lost
    CHECK(std::count(game.banners.begin(), game.banners.end(), Banner::kInterrupted) == 1);
  }

  SECTION("measures an interrupted step again, with the same people") {
    FakeGame undisturbed;
    RunCrowd(undisturbed);
    const double lap = undisturbed.flights[4];  // living-5
    game.away = {{lap + 5.0, lap + 6.0}};
    const Outcome out = RunCrowd(game);
    REQUIRE(out.end == End::kFinished);
    CHECK(game.flights.size() == undisturbed.flights.size() + 1);
    CHECK_FALSE(game.flown_frozen[5]);
    CHECK(game.steps == undisturbed.steps);
    CHECK(out.result.parts[3].stats.avg_fps == Approx(40.0));
  }
}

TEST_CASE("A benchmark run in the living world", "[bench-run]") {
  FakeGame game;
  Scene town{"town", 1, "", {{0, 0, 2, 0, 0}, {0, 50, 2, 0, 0}}};
  town.living = true;

  SECTION("sends nobody away and never stands still") {
    const Outcome out = RunScene(game, town, RunResult{});
    REQUIRE(out.end == End::kFinished);
    CHECK(game.steps == std::vector<std::string>{"block", "load", "arrived", "clear", "count", "quit"});
    CHECK(game.flown_frozen == std::vector<bool>{false, false, false});
    CHECK(std::count(game.banners.begin(), game.banners.end(), Banner::kClearing) == 0);
    REQUIRE(out.result.parts.size() == 1);
    CHECK(out.result.parts[0].id == "living");
    CheckPutBack(game);
  }

  SECTION("fails when a fighter is gone after the laps") {
    game.broken_step = "count";
    CHECK(RunScene(game, town, RunResult{}).end == End::kFailed);
    CHECK(game.steps.back() == "quit");
  }
}

TEST_CASE("A benchmark run right after a save has loaded", "[bench-run]") {
  FakeGame game;
  const Scene lane{"lane", 1, "", {{0, 0, 2, 0, 0}, {0, 50, 2, 0, 0}}};

  SECTION("runs no script until the game has been going for 20 s without a break") {
    game.busy = {{110.0, 115.0}};
    game.broken_step = "block";  // the first one: stop there
    CHECK(RunScene(game, lane, RunResult{}, true).end == End::kFailed);
    CHECK(game.now >= 135.0);
    CHECK(game.now < 140.0);
    CHECK(game.banners.front() == Banner::kSettling);
  }

  SECTION("gives up when the game never gets going, and leaves it alone") {
    game.busy = {{0.0, 1e9}};
    CHECK(RunScene(game, lane, RunResult{}, true).end == End::kFailed);
    CHECK(game.now < 300.0);
    CHECK(game.steps.empty());
    CheckPutBack(game);
  }

  SECTION("can be stopped before anything changed") {
    game.stop_at = 105.0;
    CHECK(RunScene(game, lane, RunResult{}, true).end == End::kStopped);
    CHECK(game.steps.empty());  // no quit: the player goes on playing
  }
}

TEST_CASE("Stopping a benchmark run", "[bench-run]") {
  FakeGame game;

  SECTION("during a lap gives everything back and has no result") {
    game.stop_in_lap = true;
    const Outcome out = Run(game);
    CHECK(out.end == End::kStopped);
    CHECK_FALSE(out.result.complete);
    CHECK(game.windows.empty());
    CHECK(game.steps.back() == "quit");
    CheckPutBack(game);
  }

  SECTION("while the area loads quits only once it's there") {
    game.stop_at = 103.0;
    CHECK(Run(game).end == End::kStopped);
    CHECK(game.steps == std::vector<std::string>{"block", "load", "quit"});
    CHECK(game.now > game.loaded_at);
  }

  SECTION("before it began does nothing") {
    game.stop_at = 0.0;
    CHECK(Run(game).end == End::kStopped);
    CHECK(game.steps.empty());
  }
}

TEST_CASE("The window's size", "[bench-run]") {
  using Settings = std::vector<std::pair<std::string, std::string>>;
  FakeGame game;
  const std::vector<double> laps = [] {
    FakeGame undisturbed;
    Run(undisturbed);
    return undisturbed.flights;
  }();

  SECTION("goes into the result") {
    CHECK(Run(game).result.settings == Settings{{"window", "2560x1440"}});
  }

  SECTION("is the one it was measured at, when it changed before that") {
    game.resized = {{105.0, "1718x1360"}};
    const Outcome out = Run(game);
    CHECK(out.end == End::kFinished);
    CHECK(out.result.settings == Settings{{"window", "1718x1360"}});
  }

  SECTION("may not change while measuring") {
    const size_t lap = GENERATE(0, 1, 2);  // 0 is the warm-up
    game.resized = {{laps[lap] + 10.0, "1718x1360"}};
    const Outcome out = Run(game);
    CHECK(out.end == End::kResized);
    CHECK(out.error == "the window went from 2560x1440 to 1718x1360");
    CHECK_FALSE(out.result.complete);
    CHECK(game.now < laps[lap] + 30.0);  // it stops at once
    CHECK(game.steps.back() == "quit");
    CheckPutBack(game);
  }

  SECTION("may not change in a lap's last moment either") {
    game.resized = {{laps[2] + 29.99, "1718x1360"}};
    CHECK(Run(game).end == End::kResized);
  }

  SECTION("may not change while the player is away") {
    game.away = {{laps[1] + 10.0, laps[1] + 50.0}};
    game.resized = {{laps[1] + 20.0, "1280x720"}};
    CHECK(Run(game).end == End::kResized);
  }

  SECTION("doesn't matter once the laps are over") {
    game.resized = {{laps[2] + 31.0, "1718x1360"}};
    CHECK(Run(game).end == End::kFinished);
  }

  SECTION("stops nothing when it isn't known") {
    SECTION("at all") {
      game.window.clear();
      const Outcome out = Run(game);
      CHECK(out.end == End::kFinished);
      CHECK(out.result.settings.empty());
    }
    SECTION("for a moment") {
      game.resized = {{laps[1] + 10.0, ""}, {laps[1] + 11.0, "2560x1440"}};
      CHECK(Run(game).end == End::kFinished);
    }
  }
}

TEST_CASE("A lap that is interrupted", "[bench-run]") {
  FakeGame game;
  // The first measured lap begins at about 159 s of this game's clock.
  const double lap_one = [] {
    FakeGame undisturbed;
    Run(undisturbed);
    return undisturbed.flights[1];
  }();

  SECTION("is flown again from its start, once the player is back") {
    game.away = {{lap_one + 10.0, lap_one + 50.0}};
    const Outcome out = Run(game);
    REQUIRE(out.end == End::kFinished);
    CHECK(game.flights.size() == 4);
    CHECK(game.windows.size() == 2);
    CHECK(game.windows[0].first > lap_one + 50.0);
    CHECK(out.result.parts[0].laps == 2);
    CHECK(std::count(game.banners.begin(), game.banners.end(), Banner::kInterrupted) == 1);
  }

  SECTION("ends the run when the player stays away") {
    game.away = {{lap_one + 10.0, 1e9}};
    CHECK(Run(game).end == End::kFailed);
    CheckPutBack(game);
  }

  SECTION("ends the run when it keeps happening") {
    for (double t = lap_one + 1.0; t < lap_one + 2000.0; t += 10.0) game.away.push_back({t, t + 1.0});
    const Outcome out = Run(game);
    CHECK(out.end == End::kFailed);
    CHECK(out.error == "interrupted too often");
  }
}

TEST_CASE("The benchmark's scenes", "[bench-run]") {
  for (const Scene& scene : Scenes()) {
    INFO(scene.id);
    // A tour flies. A crowd is watched from one spot, and grows from nobody.
    CHECK(scene.route.size() >= (scene.crowd.empty() ? 2u : 1u));
    CHECK((scene.crowd.empty() || scene.crowd.front() == 0));
    CHECK(std::is_sorted(scene.crowd.begin(), scene.crowd.end()));
    CHECK(scene.laps >= 1);
    // An even pace: a jump in the route would show as a jump on screen.
    const CameraPath path(scene.route, scene.lap_seconds);
    CameraPoint last = path.At(0.0);
    double fastest = 0.0;
    for (double t = 0.1; t <= scene.lap_seconds; t += 0.1) {
      const CameraPoint p = path.At(t);
      const double dx = p.x - last.x, dy = p.y - last.y, dz = p.z - last.z;
      fastest = std::max(fastest, std::sqrt(dx * dx + dy * dy + dz * dz) / 0.1);
      last = p;
    }
    CHECK(fastest < 10.0);  // metres per second
  }
}
