// fable2_bench.h - runs the in-game benchmark in the real game
// (docs/feature/benchmark/technical.md).
//
// `f2 bench run <scene>` calls Start(). A thread of its own then plays the
// scene (fable2_bench_run.h): it waits, writes files and reads the frame
// recorder there, so none of that happens on the game's threads. What the
// other threads need is in fable2_bench_state.h.
#pragma once

#include <rex/logging/log_category.h>
#include <rex/perf/frame_recorder.h>
#include <rex/platform/file.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "fable2_bench_menu.h"
#include "fable2_bench_metrics.h"
#include "fable2_bench_run.h"
#include "fable2_bench_scenes.h"
#include "fable2_bench_state.h"
#include "fable2_bench_view.h"
#include "fable2_data_root.h"
#include "fable2_perf_session.h"
#include "fable2_perf_state.h"
#include "fable2_settings.h"
#include "game_branding.h"
#include "game_locales.h"
#include "photo_mode_state.h"

namespace fable2::bench {

namespace detail {

inline std::string Tr(std::string_view id, std::initializer_list<std::string_view> args = {}) {
  return fable2::menu::ResolveGameTextF(id, fable2::menu::LastGuestLocale(), args);
}

inline std::string Title(const Scene& scene) {
  return Tr("Game_Benchmark_Title", {Tr(scene.name_key)});
}

// Thrown by every wait once the app shuts down.
struct Leaving {};

// Runs that have a thread. Join waits for it.
inline std::atomic<int>& runners() {
  static std::atomic<int> v{0};
  return v;
}

class GameHost final : public Host {
 public:
  GameHost(const Scene& scene, std::filesystem::path game_root)
      : title_(Title(scene)),
        script_file_(std::move(game_root) / "data" / "scripts" / "recomp" / "bench_run.lua"),
        scene_(scene.id) {
    // The session log may have it on already.
    AskPhotoMode(false);  // the player may have it on
    Set("frame_recorder", SettingText("frame_recorder") == "0" ? "1" : "", recorder_);
  }
  ~GameHost() override { Restore(recorder_); }

  double Now() override {
    ReadFrames();
    return NowSeconds();
  }
  void Sleep(double seconds) override {
    if (run_state().leaving) throw Leaving{};
    std::this_thread::sleep_for(std::chrono::duration<double>(seconds));
  }
  bool StopRequested() override { return run_state().stop.load(); }

  std::optional<std::string> Script(const std::string& step, double timeout) override {
    const int number = ++script_number_;
    std::error_code ec;
    std::filesystem::path temp = script_file_;
    temp += ".tmp";
    {
      std::ofstream file(temp, std::ios::binary | std::ios::trunc);
      file << "return " << number << ", \"" << scene_ << "\", \"" << step << "\"\n";
      if (!file.flush()) return std::nullopt;
    }
    std::filesystem::rename(temp, script_file_, ec);
    if (ec) return std::nullopt;
    if (step == "load") world_stopped_ = false;
    run_state().script_wanted = true;
    const double until = NowSeconds() + timeout;
    while (NowSeconds() < until) {
      if (const auto answer = run_state().Answer(number)) {
        REXSYS_INFO("[bench] {}: {}", step, *answer);
        if (answer->rfind("ok", 0) != 0) return std::nullopt;
        return answer->size() > 3 ? answer->substr(3) : std::string();
      }
      Sleep(0.02);
    }
    run_state().script_wanted = false;  // not later, when nobody expects it
    REXSYS_WARN("[bench] {}: no answer within {:.0f} s", step, timeout);
    return std::nullopt;
  }

  bool Playing() override { return perfstate::Current() == perf::GameState::kGameplay; }

  bool Loaded() override {
    // The world stops updating while an area loads. (The game's own event,
    // FINISHED_TRANSITIONING_TO_GAME, doesn't fire for Debug.LoadLevel.)
    const perf::GameState state = perfstate::Current();
    if (state == perf::GameState::kOther) world_stopped_ = true;
    return world_stopped_ && state == perf::GameState::kGameplay;
  }

  void LiftLimits() override {
    Set("vsync", "false", limits_);
    Set("frame_limit", "0", limits_);
    Set("host_frame_limit", "0", limits_);
  }
  void RestoreLimits() override { Restore(limits_); }

  void HoldCamera(bool hold) override {
    run_state().frozen = true;
    run_state().camera = hold;
    if (!hold) run_state().Fly(nullptr, 0.0);
    AskPhotoMode(hold);
  }
  bool CameraHeld() override {
    const bool held = run_state().CameraHeld();
    // Photo mode gives up when it can't start at once: ask again.
    if (!held && run_state().camera) AskPhotoMode(true);
    return held;
  }
  void Freeze(bool frozen) override { run_state().frozen = frozen; }
  void Fly(const CameraPath& path, double start) override {
    frames_.clear();
    run_state().Fly(std::make_shared<const CameraPath>(path), start);
  }
  bool Disturbed() override {
    return !CameraHeld() || !fable2::photomode::window_focused().load();
  }

  std::string WindowSize() override { return run_state().Window(); }

  std::vector<Frame> Frames(double from, double to) override {
    ReadFrames();
    std::vector<Frame> out;
    for (const rex::perf::FrameRecord& row : frames_) {
      const double end = row.end_us / 1e6 + clock_offset_;
      if (end - row.frame_us / 1e6 < from || end > to) continue;
      using rex::perf::FrameZone;
      auto ms = [&row](FrameZone zone) { return row.zone_us[static_cast<uint32_t>(zone)] / 1000.0; };
      Frame frame;
      frame.zones.frame_ms = row.frame_us / 1000.0;
      frame.zones.limiter_ms = ms(FrameZone::kLimiter);
      frame.zones.reg_wait_ms = ms(FrameZone::kRegWait);
      frame.zones.fence_wait_ms = ms(FrameZone::kFenceWait);
      frame.zones.idle_ms = ms(FrameZone::kIdle);
      frame.zones.pipeline_wait_ms = ms(FrameZone::kPipelineWait);
      frame.draws = row.zone_calls[static_cast<uint32_t>(FrameZone::kDraw)];
      out.push_back(frame);
    }
    return out;
  }

  void Show(const Progress& progress) override {
    const std::string part = std::to_string(progress.part), parts = std::to_string(progress.parts);
    const std::string people = std::to_string(progress.people);
    std::string line;
    switch (progress.banner) {
      case Banner::kSettling: line = Tr("Game_Benchmark_Step_Settling"); break;
      case Banner::kLoading: line = Tr("Game_Benchmark_Step_Loading"); break;
      case Banner::kClearing: line = Tr("Game_Benchmark_Step_Clearing"); break;
      case Banner::kPreparing: line = Tr("Game_Benchmark_Step_Preparing"); break;
      case Banner::kWarmUp: line = Tr("Game_Benchmark_Step_WarmUp"); break;
      case Banner::kLap:
        line = Tr("Game_Benchmark_Step_Lap",
                  {std::to_string(progress.lap), std::to_string(progress.laps)});
        break;
      case Banner::kPlacing: line = Tr("Game_Benchmark_Step_Placing", {people}); break;
      case Banner::kFrozen: line = Tr("Game_Benchmark_Step_Frozen", {part, parts, people}); break;
      case Banner::kLiving: line = Tr("Game_Benchmark_Step_Living", {part, parts, people}); break;
      case Banner::kInterrupted: line = Tr("Game_Benchmark_Step_Interrupted"); break;
      case Banner::kLeaving: line = Tr("Game_Benchmark_Step_Leaving"); break;
    }
    REXSYS_INFO("[bench] {}", line);
    run_state().SetText(
        {title_, line,
         progress.banner == Banner::kLeaving ? std::string() : Tr("Game_Benchmark_StopHint")});
  }

 private:
  struct SavedSetting {
    std::string name;
    rex::SettingEntry entry;
  };
  using Saved = std::vector<SavedSetting>;

  static void Set(const std::string& name, const std::string& value, Saved& saved) {
    const auto setting = REX_SETTINGS().Find(fable2::detail::FullSettingName(name));
    if (!setting || value.empty()) return;
    const rex::SettingEntry before = (*setting)->GetEntry();
    if (before.text == value) return;
    if (SetSetting(name, value)) saved.push_back({name, before});
  }
  // The layer goes back too: "Save to config" writes every value of the runtime layer.
  static void Restore(Saved& saved) {
    const rex::SettingsBatch batch;
    for (const auto& [name, entry] : saved) {
      const std::string full_name = fable2::detail::FullSettingName(name);
      (void)REX_SETTINGS().Reset(full_name);
      if (entry.layer != rex::SettingLayer::kDefault)
        (void)REX_SETTINGS().SetText(entry.layer, full_name, entry.text);
    }
    saved.clear();
  }

  static void AskPhotoMode(bool on) {
    namespace pm = fable2::photomode;
    if (pm::want_active().load() != on) {
      pm::toggle_time_ms().store(pm::now_ms());
      pm::want_active().store(on);
    }
  }

  // The recorder counts from its first frame. How that clock relates to ours
  // shows in the frame read soonest after it ended.
  void ReadFrames() {
    rex::perf::FrameRecord batch[256];
    for (;;) {
      const uint32_t got = rex_frame_recorder_read(&cursor_, batch, 256);
      const double now = NowSeconds();
      frames_.insert(frames_.end(), batch, batch + got);
      if (got > 0) {
        const double offset = now - batch[got - 1].end_us / 1e6;
        clock_offset_ = have_offset_ ? std::min(clock_offset_, offset) : offset;
        have_offset_ = true;
      }
      if (got < 256) return;
    }
  }

  std::string title_;
  std::filesystem::path script_file_;
  std::string scene_;
  int script_number_ = 0;
  bool world_stopped_ = false;  // since the "load" step
  Saved limits_, recorder_;
  rex::perf::FrameRecorderCursor cursor_{};
  std::vector<rex::perf::FrameRecord> frames_;
  double clock_offset_ = 0.0;
  bool have_offset_ = false;
};

inline RunResult NewResult(const std::filesystem::path& exe_dir) {
  RunResult result;
  result.started = perf::SessionFolderName(perfsession::detail::NowLocal());
  result.version = perfsession::detail::BuildInfo(exe_dir, "version");
  result.commit = perfsession::detail::BuildInfo(exe_dir, "commit");
  result.renderer = branding::RendererName();
  for (const auto& [name, engine_name] : perfsession::detail::kSettings) {
    const std::string_view skip = name;
    if (skip == "frame_recorder") continue;  // the run's own
    if (skip == "window_width" || skip == "window_height") continue;  // the run adds the real size
    result.settings.push_back({name, perfsession::detail::LauncherText(name)});
  }
  return result;
}

}  // namespace detail

// Starts a run on a thread of its own; its results open by themselves.
// `report` gets lines for the console. `just_loaded`: see RunScene(). Says what
// is wrong, or nothing.
inline std::string Start(const std::string& id, std::filesystem::path game_root,
                         std::function<void(const std::string&, bool error)> report,
                         bool just_loaded = false) {
  std::optional<Scene> scene;
  std::string known;
  for (Scene& s : Scenes()) {
    known += (known.empty() ? "" : ", ") + s.id;
    if (s.id == id) scene = std::move(s);
  }
  if (!scene) return "unknown scene \"" + id + "\" (there is: " + (known.empty() ? "none" : known) + ")";
  if (run_state().running.exchange(true)) return "a benchmark is running already";
  run_state().stop = false;
  menu().Open(Screen::kNone);

  detail::runners().fetch_add(1);
  std::thread([scene = std::move(*scene), game_root = std::move(game_root),
               report = std::move(report), just_loaded] {
    const struct Done {
      ~Done() {
        detail::runners().fetch_sub(1);
        detail::runners().notify_all();
      }
    } done;
    const std::filesystem::path exe_dir = rex::platform::GetExecutableFolder();
    const std::filesystem::path results = dataroot::Resolve(exe_dir) / "perf" / "benchmarks";
    const std::string title = detail::Title(scene);
    Outcome out;
    try {
      detail::GameHost host(scene, game_root);
      out = RunScene(host, scene, detail::NewResult(exe_dir), just_loaded);
    } catch (const detail::Leaving&) {
      return;
    }
    run_state().running = false;

    if (out.end == End::kStopped) {
      run_state().SetText({title, detail::Tr("Game_Benchmark_Stopped"), {}}, 10.0);
      report("stopped", false);
      return;
    }
    if (out.end == End::kResized) {
      run_state().SetText({title, detail::Tr("Game_Benchmark_Resized"), {}}, 15.0);
      report("doesn't count: " + out.error, true);
      return;
    }
    if (out.end == End::kFailed) {
      run_state().SetText({title, detail::Tr("Game_Benchmark_Failed"), {}}, 15.0);
      report("failed: " + out.error, true);
      return;
    }
    const std::optional<RunResult> previous = LoadPrevious(results, out.result);
    const bool saved = SaveRun(results, out.result);
    const Comparison comparison = CompareRuns(out.result, previous);
    for (const PartComparison& part : comparison.parts) {
      const auto& now = part.current.stats;
      char line[256];
      std::snprintf(line, sizeof(line),
                    "%s: average %.1f FPS, 1%% low %.1f, slowest frame %.1f ms, %d laps, %.0f draws",
                    part.id.c_str(), now.avg_fps, now.low1_fps, now.max_ms, part.current.laps,
                    part.current.draws_per_frame);
      report(line, false);
      if (const auto cost = CostOfCrowd(out.result, part.current)) {
        std::snprintf(line, sizeof(line), "%s against nobody there: %+.1f%% FPS, %+.2f ms a frame",
                      part.id.c_str(), 100.0 * cost->fps, cost->ms);
        report(line, false);
      }
      if (part.previous) {
        std::snprintf(line, sizeof(line), "%s before: average %.1f FPS (%+.1f%%), 1%% low %.1f (%+.1f%%)",
                      part.id.c_str(), part.previous->stats.avg_fps, 100.0 * part.avg.change,
                      part.previous->stats.low1_fps, 100.0 * part.low1.change);
        report(line, false);
      }
    }
    run_state().SetText({});
    menu().ShowResults(BuildResults(scene, out.result, previous, detail::Tr));
    for (const Change& change : comparison.changes)
      report("changed since then: " + change.name + " " + change.previous + " -> " + change.current, false);
    report(saved ? "finished " + out.result.started : "finished, but the result could not be saved", !saved);
  }).detach();
  return {};
}

// Ends a run at once and waits for its thread. Call from Fable2App::OnShutdown:
// a run uses the SDK's settings and frame recorder, which go away after it.
inline void Join() {
  run_state().leaving = true;
  for (int n = detail::runners(); n > 0; n = detail::runners()) detail::runners().wait(n);
}

}  // namespace fable2::bench
