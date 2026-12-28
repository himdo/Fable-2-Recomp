// fable2_bench_run.h - how one benchmark run goes, from loading the scene to
// the result (docs/feature/benchmark/technical.md).
//
// RunScene() is one straight story: block saving, load the area, clear it,
// hand the camera over, fly the laps, put everything back and quit to the
// title. It talks to the game only through Host, so
// tests/native/test_bench_run.cpp can play a whole run against a fake game
// with a fake clock. The real Host is in fable2_bench.h.
//
// Standard library only.
#pragma once

#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "fable2_bench_metrics.h"
#include "fable2_bench_path.h"

namespace fable2::bench {

struct Scene {
  std::string id;           // `f2 bench run <id>`, and the key in bench_stage.lua
  int version = 1;          // raise it when the route, area or staging changes
  const char* name_key;     // its name in locales.txt
  std::vector<CameraPoint> route;
  double lap_seconds = 30.0;
  int laps = 2;             // measured, after one lap to warm up
};

// What the player reads at the top of the screen.
enum class Banner { kLoading, kClearing, kWarmUp, kLap, kInterrupted, kLeaving };

struct Frame {
  perf::ZoneMeans zones;
  uint32_t draws = 0;
};

// The game, as a run sees it. Times are in seconds.
class Host {
 public:
  virtual ~Host() = default;
  virtual double Now() = 0;
  virtual void Sleep(double seconds) = 0;
  // The player pressed Escape or Start.
  virtual bool StopRequested() = 0;
  // One step of bench_stage.lua. Its answer, or nothing when the script
  // failed or didn't answer in time.
  virtual std::optional<std::string> Script(const std::string& step, double timeout) = 0;
  // The area asked for with the "load" step is there and the world runs.
  virtual bool Loaded() = 0;
  // Takes the player's frame limits off, and puts them back.
  virtual void LiftLimits() = 0;
  virtual void RestoreLimits() = 0;
  // Freezes the world and takes the camera, or gives both back.
  virtual void HoldCamera(bool hold) = 0;
  virtual bool CameraHeld() = 0;
  // The camera follows the path, which starts at `start`; it waits at the
  // first point until then.
  virtual void Fly(const CameraPath& path, double start) = 0;
  // Something other than the benchmark is on screen, or the window isn't.
  virtual bool Disturbed() = 0;
  // The window's real size, such as "2560x1440", or nothing when it isn't
  // known. It decides how much of the scene the camera sees.
  virtual std::string WindowSize() = 0;
  virtual std::vector<Frame> Frames(double from, double to) = 0;
  virtual void Show(Banner banner, int lap, int laps) = 0;
};

enum class End { kFinished, kStopped, kFailed, kResized };

struct Outcome {
  End end = End::kFailed;
  std::string error;  // for the log, when it failed
  RunResult result;
};

namespace detail {

class SceneRun {
 public:
  SceneRun(Host& host, const Scene& scene) : host_(host), scene_(scene) {}

  Outcome Go(RunResult result) {
    Outcome out;
    out.result = std::move(result);
    out.result.scene = scene_.id;
    out.result.scene_version = scene_.version;
    try {
      Stage();
      Measure(out.result);
      out.end = End::kFinished;
      out.result.complete = true;
    } catch (const Ended& ended) {
      out.end = ended.end;
      out.error = ended.error;
    }
    PutBack();
    return out;
  }

 private:
  struct Ended {
    End end;
    std::string error;
  };
  static constexpr double kPoll = 0.05;
  static constexpr double kHoldBeforeLap = 1.5;  // the camera waits at the start of the route
  static constexpr int kInterruptions = 5;       // laps flown again before giving up
  static constexpr double kAwaySeconds = 120.0;  // how long the player may be away
  static constexpr double kLoadSeconds = 120.0;

  [[noreturn]] static void Fail(std::string error) { throw Ended{End::kFailed, std::move(error)}; }

  // Every wait comes past here.
  void CheckStop() {
    if (host_.StopRequested()) throw Ended{End::kStopped, {}};
    if (window_.empty()) return;  // not measuring yet
    const std::string size = host_.WindowSize();
    if (!size.empty() && size != window_)
      throw Ended{End::kResized, "the window went from " + window_ + " to " + size};
  }
  void Wait(double seconds) {
    const double until = host_.Now() + seconds;
    for (CheckStop(); host_.Now() < until; CheckStop()) host_.Sleep(kPoll);
  }
  template <class F>
  bool WaitFor(F&& done, double timeout) {
    const double until = host_.Now() + timeout;
    for (CheckStop(); !done(); CheckStop()) {
      if (host_.Now() >= until) return false;
      host_.Sleep(kPoll);
    }
    return true;
  }
  std::string Do(const std::string& step, double timeout = 30.0) {
    CheckStop();
    const auto answer = host_.Script(step, timeout);
    if (!answer) Fail("the step \"" + step + "\" didn't work");
    return *answer;
  }

  void Stage() {
    host_.Show(Banner::kLoading, 0, 0);
    CheckStop();
    if (host_.Script("block", 10.0) != "blocked") Fail("no game is running: load a save first");
    // From here on the run has to end at the title: that is what makes saving
    // work again, and what throws the changed area away.
    quit_ = true;
    Do("load");
    loading_ = true;
    if (!WaitFor([&] { return host_.Loaded(); }, kLoadSeconds)) Fail("the area didn't load");
    loading_ = false;
    Wait(8.0);
    if (Do("arrived") != "yes") Fail("the hero isn't in the area");

    host_.Show(Banner::kClearing, 0, 0);
    Do("clear");
    int left = -1;
    for (int i = 0; i < 4 && left != 0; ++i) {
      Wait(5.0);
      Do("empty");
      Wait(2.0);
      left = Count();
    }
    if (left != 0) Fail(std::to_string(left) + " characters or animals stayed");
    // The name of the area leaves the screen only while the world runs.
    Wait(5.0);
  }

  int Count() { return std::atoi(Do("count").c_str()); }

  void TakeCamera() {
    host_.HoldCamera(true);
    if (!WaitFor([&] { return host_.CameraHeld(); }, kAwaySeconds)) Fail("the camera isn't free");
  }

  void Measure(RunResult& result) {
    // From here on the window has to keep its size. The result has the real
    // one: the settings only say how large the window was at the start.
    window_ = host_.WindowSize();
    if (!window_.empty()) result.settings.push_back({"window", window_});
    host_.Show(Banner::kWarmUp, 0, scene_.laps);
    host_.LiftLimits();
    TakeCamera();
    const CameraPath path(scene_.route, scene_.lap_seconds);
    PartRecorder recorder;
    int interruptions = 0;
    for (int lap = 0; lap <= scene_.laps;) {  // lap 0 warms up
      host_.Show(lap == 0 ? Banner::kWarmUp : Banner::kLap, lap, scene_.laps);
      const double start = host_.Now() + kHoldBeforeLap;
      const double end = start + scene_.lap_seconds;
      host_.Fly(path, start);
      bool disturbed = false;
      while (!disturbed && host_.Now() < end) {
        CheckStop();
        host_.Sleep(kPoll);
        disturbed = host_.Disturbed();
      }
      if (disturbed) {
        if (++interruptions > kInterruptions) Fail("interrupted too often");
        host_.Show(Banner::kInterrupted, lap, scene_.laps);
        if (!WaitFor([&] { return !host_.Disturbed(); }, kAwaySeconds)) Fail("interrupted");
        Wait(2.0);
        continue;
      }
      if (lap > 0) {
        Wait(0.3);  // the last frames
        const std::vector<Frame> frames = host_.Frames(start, end);
        if (frames.empty()) Fail("no frames were recorded");
        for (const Frame& frame : frames) recorder.AddFrame(frame.zones, frame.draws);
        recorder.EndLap(true);
      }
      ++lap;
    }
    if (const int left = Count(); left != 0)
      Fail(std::to_string(left) + " characters or animals turned up during the run");
    result.parts.push_back(recorder.Result("frozen"));
  }

  // However the run ended.
  void PutBack() {
    window_.clear();
    if (quit_) host_.Show(Banner::kLeaving, 0, 0);
    host_.RestoreLimits();
    host_.HoldCamera(false);
    for (int i = 0; i < 100 && host_.CameraHeld(); ++i) host_.Sleep(kPoll);
    if (!quit_) return;
    // Stopped while loading: a script can only run once the area is there.
    if (loading_) {
      const double until = host_.Now() + kLoadSeconds;
      while (!host_.Loaded() && host_.Now() < until) host_.Sleep(kPoll);
      host_.Sleep(3.0);
    }
    // The controls come back when this returns: not before the title is there.
    if (host_.Script("quit", 30.0)) host_.Sleep(5.0);
  }

  Host& host_;
  const Scene& scene_;
  bool quit_ = false;
  bool loading_ = false;
  std::string window_;  // its size, while measuring
};

}  // namespace detail

// Plays the scene. `result` comes in with the build and the player's settings.
inline Outcome RunScene(Host& host, const Scene& scene, RunResult result) {
  return detail::SceneRun(host, scene).Go(std::move(result));
}

}  // namespace fable2::bench
