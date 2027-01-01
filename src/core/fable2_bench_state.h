// fable2_bench_state.h - what a running benchmark shares between threads
// (docs/feature/benchmark/technical.md).
//
// The runner has a thread of its own (fable2_bench.h). While it runs:
//   - the input code (keyboard_gamepad.h, photo mode's pad read) keeps every
//     key and button from the game and passes on only Escape and Start;
//   - photo mode (fable2_photo_mode.h) freezes the world and puts its camera
//     where Camera() says;
//   - console::service_world_thread runs bench_stage.lua when asked;
//   - the UI thread draws the text and notes the window's size (bench_dialog.h).
//
// Standard library only.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "fable2_bench_path.h"

namespace fable2::bench {

inline double NowSeconds() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

struct Text {
  std::string title, line, hint;
};

class RunState {
 public:
  std::atomic<bool> running{false};
  std::atomic<bool> stop{false};
  std::atomic<bool> leaving{false};        // the app shuts down: the run ends where it is
  std::atomic<bool> camera{false};         // the runner wants photo mode's camera
  std::atomic<bool> frozen{true};          // and the world to stand still
  std::atomic<bool> script_wanted{false};  // bench_stage.lua should run

  // --- Camera ---
  void Fly(std::shared_ptr<const CameraPath> path, double start) {
    std::lock_guard<std::mutex> lock(mutex_);
    path_ = std::move(path);
    start_ = start;
  }
  std::optional<CameraPoint> Camera(double now) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!path_) return std::nullopt;
    return path_->At(now - start_);
  }
  // Each world update, from photo mode: it has the camera and nothing is over
  // the world.
  void NoteCamera(bool held) {
    held_ = held;
    held_at_ = NowSeconds();
  }
  bool CameraHeld() const { return held_ && NowSeconds() - held_at_ < 1.0; }

  // --- The window, in pixels, as the UI thread last drew it ---
  void NoteWindow(uint32_t width, uint32_t height) { window_ = uint64_t(width) << 32 | height; }
  std::string Window() const {  // "2560x1440", or nothing when it isn't known
    const uint64_t size = window_;
    if (!size) return {};
    return std::to_string(size >> 32) + "x" + std::to_string(uint32_t(size));
  }

  // --- bench_stage.lua's answers: "<number> ok <text>" or "<number> error <text>" ---
  void OnAnswer(std::string_view answer) {
    const size_t space = answer.find(' ');
    if (space == std::string_view::npos) return;
    std::lock_guard<std::mutex> lock(mutex_);
    answer_number_ = std::atoi(std::string(answer.substr(0, space)).c_str());
    answer_ = answer.substr(space + 1);
  }
  std::optional<std::string> Answer(int number) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (answer_number_ != number) return std::nullopt;
    return answer_;
  }

  // --- On screen ---
  void SetText(Text text, double seconds = 0.0) {  // 0: until the next one
    std::lock_guard<std::mutex> lock(mutex_);
    text_ = std::move(text);
    text_until_ = seconds > 0.0 ? NowSeconds() + seconds : 0.0;
  }
  Text text() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (text_until_ > 0.0 && NowSeconds() > text_until_) return {};
    return text_;
  }

 private:
  mutable std::mutex mutex_;
  std::shared_ptr<const CameraPath> path_;
  double start_ = 0.0;
  std::atomic<bool> held_{false};
  std::atomic<double> held_at_{0.0};
  std::atomic<uint64_t> window_{0};  // both sides in one, so they always belong together
  int answer_number_ = 0;
  std::string answer_;
  Text text_;
  double text_until_ = 0.0;
};

inline RunState& run_state() {
  static RunState* state = new RunState;  // outlives the runner's thread
  return *state;
}
inline bool Running() { return run_state().running.load(std::memory_order_relaxed); }

}  // namespace fable2::bench
