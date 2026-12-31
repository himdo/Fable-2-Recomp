// fable2_bench_run.h - how one benchmark run goes, from loading the scene to
// the result (docs/feature/benchmark/technical.md).
//
// RunScene() is one straight story: block saving, load the area, clear it,
// hand the camera over, fly the laps, put everything back and quit to the
// title. In a scene with a crowd, more people join between the laps. It talks
// to the game only through Host, so tests/native/test_bench_run.cpp can play a
// whole run against a fake game with a fake clock. The real Host is in
// fable2_bench.h.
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
  const char* name_key;     // its name in locales.txt; the same with _About says what it is
  std::vector<CameraPoint> route;
  double lap_seconds = 30.0;
  int laps = 2;             // measured per part, after one lap to warm up
  // How many people stand there, step by step (it only goes up). Each step is
  // measured frozen and then living. Nothing: a tour, frozen, with nobody.
  std::vector<int> crowd;
  // A tour in the living world: nobody is sent away and nothing is frozen.
  bool living = false;
};

// What a run measures one after the other.
struct Part {
  std::string id;  // PartId()
  int people = 0;
  bool living = false;  // the world runs
};

inline std::vector<Part> Parts(const Scene& scene) {
  if (scene.living) return {{"living", 0, true}};
  if (scene.crowd.empty()) return {{"frozen"}};
  std::vector<Part> parts;
  for (const int people : scene.crowd) {
    parts.push_back({PartId(false, people), people, false});
    parts.push_back({PartId(true, people), people, true});
  }
  return parts;
}

// What the player reads at the top of the screen.
enum class Banner {
  kSettling,  // a save was just loaded
  kLoading,
  kClearing,
  kPreparing,  // a living scene, where nobody is sent away
  kWarmUp,
  kLap,
  kPlacing,  // people
  kFrozen,   // measuring a crowd
  kLiving,
  kInterrupted,
  kLeaving,
};

struct Progress {
  Banner banner = Banner::kLoading;
  int lap = 0, laps = 0;
  int part = 0, parts = 0;
  int people = 0;
};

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
  // The player is in the game, with nothing over the world.
  virtual bool Playing() = 0;
  // The area asked for with the "load" step is there and the world runs.
  virtual bool Loaded() = 0;
  // Takes the player's frame limits off, and puts them back.
  virtual void LiftLimits() = 0;
  virtual void RestoreLimits() = 0;
  // Freezes the world and takes the camera, or gives both back.
  virtual void HoldCamera(bool hold) = 0;
  virtual bool CameraHeld() = 0;
  // With the camera held: whether the world stands still, which it does at
  // first, or runs.
  virtual void Freeze(bool frozen) = 0;
  // The camera follows the path, which starts at `start`; it waits at the
  // first point until then.
  virtual void Fly(const CameraPath& path, double start) = 0;
  // Something other than the benchmark is on screen, or the window isn't.
  virtual bool Disturbed() = 0;
  // The window's real size, such as "2560x1440", or nothing when it isn't
  // known. It decides how much of the scene the camera sees.
  virtual std::string WindowSize() = 0;
  virtual std::vector<Frame> Frames(double from, double to) = 0;
  virtual void Show(const Progress& progress) = 0;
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
  SceneRun(Host& host, const Scene& scene, bool just_loaded)
      : host_(host), scene_(scene), just_loaded_(just_loaded) {}

  Outcome Go(RunResult result) {
    Outcome out;
    out.result = std::move(result);
    out.result.scene = scene_.id;
    out.result.scene_version = scene_.version;
    try {
      if (just_loaded_) Settle();
      Stage(out.result);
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
  static constexpr int kInterruptions = 5;       // before giving up
  static constexpr double kAwaySeconds = 120.0;  // how long the player may be away
  static constexpr double kLoadSeconds = 120.0;
  // Starting a script right after a save has loaded crashed the game for some
  // saves; photo mode waits this long too (kWarmupSettleMs).
  static constexpr double kSettleSeconds = 20.0;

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

  void Settle() {
    host_.Show({Banner::kSettling});
    const double give_up = host_.Now() + kAwaySeconds;
    double since = host_.Now();
    while (host_.Now() - since < kSettleSeconds) {
      if (host_.Now() >= give_up) Fail("the game didn't get going after the save loaded");
      Wait(kPoll);
      if (!host_.Playing()) since = host_.Now();
    }
  }

  void Stage(RunResult& result) {
    host_.Show({Banner::kLoading});
    CheckStop();
    if (host_.Script("block", 10.0) != "blocked") Fail("no game is running: load a save first");
    // From here on the run has to end at the title: that is what makes saving
    // work again, and what throws the changed area away.
    quit_ = true;
    const double asked = host_.Now();
    Do("load");
    loading_ = true;
    if (!WaitFor([&] { return host_.Loaded(); }, kLoadSeconds)) Fail("the area didn't load");
    result.load_seconds = host_.Now() - asked;
    loading_ = false;
    Wait(8.0);
    if (Do("arrived") != "yes") Fail("the hero isn't in the area");

    host_.Show({scene_.living ? Banner::kPreparing : Banner::kClearing});
    Do("clear");
    if (scene_.living) {
      Wait(12.0);  // for the name of the area to leave the screen, and for the people to come
      return;
    }
    int left = -1;
    for (int i = 0; i < 4 && left != 0; ++i) {
      Wait(5.0);
      Do("empty");
      Wait(2.0);
      left = Count(0);
    }
    if (left != 0) Fail(std::to_string(left) + " characters or animals stayed");
    // The name of the area leaves the screen only while the world runs.
    Wait(5.0);
  }

  // Everyone but the hero and the dog. The first `placed` are ours, and the
  // step fails when one of those left its place. In a living scene it is always
  // 0, and the step fails when a fighter of its battle is gone.
  int Count(int placed) {
    return std::atoi(Do(placed ? "count 1 " + std::to_string(placed) : "count").c_str());
  }

  void TakeCamera() {
    host_.HoldCamera(true);
    if (!WaitFor([&] { return host_.CameraHeld(); }, kAwaySeconds)) Fail("the camera isn't free");
  }

  // Something got in the way: waits until the player is back.
  void WaitItOut(Progress progress) {
    if (++interruptions_ > kInterruptions) Fail("interrupted too often");
    progress.banner = Banner::kInterrupted;
    host_.Show(progress);
    if (!WaitFor([&] { return !host_.Disturbed(); }, kAwaySeconds)) Fail("interrupted");
    Wait(2.0);
  }

  // Flies one lap, again and again until nothing interrupts it. Says when that
  // lap began.
  double FlyLap(const CameraPath& path, const Progress& progress) {
    for (;;) {
      host_.Show(progress);
      const double start = host_.Now() + kHoldBeforeLap;
      const double end = start + scene_.lap_seconds;
      host_.Fly(path, start);
      bool disturbed = false;
      while (!disturbed && host_.Now() < end) {
        CheckStop();
        host_.Sleep(kPoll);
        disturbed = host_.Disturbed();
      }
      if (!disturbed) return start;
      WaitItOut(progress);
    }
  }

  // The next people take their places, while the world runs.
  void Place(int before, int people, Progress progress) {
    if (host_.Disturbed()) WaitItOut(progress);
    progress.banner = Banner::kPlacing;
    host_.Show(progress);
    host_.Freeze(false);
    const std::string which = std::to_string(before + 1) + " " + std::to_string(people);
    Do("people " + which);
    Wait(3.0);  // they have to be there before they can be told to stand still
    Do("hold " + which);
    Wait(8.0);
  }

  void Measure(RunResult& result) {
    // From here on the window has to keep its size. The result has the real
    // one: the settings only say how large the window was at the start.
    window_ = host_.WindowSize();
    if (!window_.empty()) result.settings.push_back({"window", window_});
    const std::vector<Part> parts = Parts(scene_);
    host_.Show({Banner::kWarmUp});
    host_.LiftLimits();
    TakeCamera();
    host_.Freeze(!scene_.living);
    const CameraPath path(scene_.route, scene_.lap_seconds);
    FlyLap(path, {Banner::kWarmUp});
    int people = 0;
    for (size_t i = 0; i < parts.size(); ++i) {
      const Part& part = parts[i];
      Progress progress;
      progress.part = static_cast<int>(i) + 1;
      progress.parts = static_cast<int>(parts.size());
      progress.people = part.people;
      progress.laps = scene_.laps;
      if (part.people > people) Place(people, part.people, progress);
      people = part.people;
      host_.Freeze(!part.living);
      progress.banner = scene_.crowd.empty() ? Banner::kLap
                        : part.living        ? Banner::kLiving
                                             : Banner::kFrozen;
      PartRecorder recorder;
      for (progress.lap = 1; progress.lap <= scene_.laps; ++progress.lap) {
        const double start = FlyLap(path, progress);
        Wait(0.3);  // the last frames
        const std::vector<Frame> frames = host_.Frames(start, start + scene_.lap_seconds);
        if (frames.empty()) Fail("no frames were recorded");
        for (const Frame& frame : frames) recorder.AddFrame(frame.zones, frame.draws);
        recorder.EndLap(true);
      }
      if (const int there = Count(people); there != people)
        Fail(std::to_string(there) + " characters or animals after \"" + part.id + "\", not " +
             std::to_string(people));
      result.parts.push_back(recorder.Result(part.id));
    }
  }

  // However the run ended.
  void PutBack() {
    window_.clear();
    if (quit_) host_.Show({Banner::kLeaving});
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
  const bool just_loaded_;
  int interruptions_ = 0;
  bool quit_ = false;
  bool loading_ = false;
  std::string window_;  // its size, while measuring
};

}  // namespace detail

// Plays the scene. `result` comes in with the build and the player's settings.
// `just_loaded`: a save is still settling, so give it time first.
inline Outcome RunScene(Host& host, const Scene& scene, RunResult result, bool just_loaded = false) {
  return detail::SceneRun(host, scene, just_loaded).Go(std::move(result));
}

}  // namespace fable2::bench
