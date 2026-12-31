// fable2_bench_menu.h - the benchmark's own screens: which one is open, and the
// buttons for it (docs/feature/benchmark/technical.md).
//
//   the main menu's Benchmark item -> pick a test -> the player loads a save
//   -> the run (fable2_bench.h) -> the results
//
// The game's threads open the menu (src/menu/main_menu.cpp) and read the pad
// (fable2_photo_mode.h). The UI thread draws the screens and acts on the
// buttons (bench_dialog.h).
//
// Standard library only, so tests/native/test_bench_menu.cpp builds it alone.
#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <utility>

#include "fable2_bench_view.h"

namespace fable2::bench {

enum class Screen {
  kNone,
  kPick,     // which test?
  kWaiting,  // a test is chosen, the player loads a save: the game has the pad
  kResults,
};

class Menu {
 public:
  Screen screen() const { return screen_; }
  void Open(Screen screen) {
    Take(moved_x_), Take(moved_y_), Take(chosen_), Take(back_);
    // The button that closes a screen must not also reach the game's menu.
    if (screen == Screen::kNone || screen == Screen::kWaiting) blank_until_released_ = true;
    screen_ = screen;
  }

  // Presses since the last call, for the UI thread.
  int MovedX() { return Take(moved_x_); }
  int MovedY() { return Take(moved_y_); }
  bool Chosen() { return Take(chosen_) > 0; }
  bool Back() { return Take(back_) > 0; }

  // One pad read, on the game's thread. True when the game must see no buttons.
  bool OnPad(uint16_t buttons, int16_t lx, int16_t ly) {
    constexpr uint16_t kUp = 0x0001, kDown = 0x0002, kLeft = 0x0004, kRight = 0x0008;
    constexpr uint16_t kStart = 0x0010, kBack = 0x0020, kA = 0x1000, kB = 0x2000;
    constexpr int kStick = 16000;
    uint16_t held = buttons;
    if (ly > kStick) held |= kUp;
    if (ly < -kStick) held |= kDown;
    if (lx < -kStick) held |= kLeft;
    if (lx > kStick) held |= kRight;
    const uint16_t pressed = held & static_cast<uint16_t>(~held_);
    held_ = held;

    const Screen screen = screen_;
    if (screen == Screen::kPick || screen == Screen::kResults) {
      if (pressed & kUp) --moved_y_;
      if (pressed & kDown) ++moved_y_;
      if (pressed & kLeft) --moved_x_;
      if (pressed & kRight) ++moved_x_;
      if (pressed & kA) ++chosen_;
      if (pressed & (kB | kBack | kStart)) ++back_;  // Escape is Start on the keyboard
      return true;
    }
    if (blank_until_released_ && held == 0) blank_until_released_ = false;
    return blank_until_released_;
  }

  void ShowResults(ResultsView view) {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      results_ = std::make_shared<const ResultsView>(std::move(view));
    }
    Open(Screen::kResults);
  }
  std::shared_ptr<const ResultsView> results() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return results_;
  }

 private:
  static int Take(std::atomic<int>& presses) { return presses.exchange(0); }

  std::atomic<Screen> screen_{Screen::kNone};
  std::atomic<int> moved_x_{0}, moved_y_{0}, chosen_{0}, back_{0};
  std::atomic<bool> blank_until_released_{false};
  uint16_t held_ = 0;  // the pad thread's
  mutable std::mutex mutex_;
  std::shared_ptr<const ResultsView> results_;
};

inline Menu& menu() {
  static Menu* menu = new Menu;  // outlives the runner's thread
  return *menu;
}

// The main menu's item. While it waits for a save, this is how to go back.
inline void OpenMenu() { menu().Open(Screen::kPick); }

// Set at startup by --benchmark=true: the main menu opens the list, once.
inline std::atomic<bool> open_at_main_menu{false};

}  // namespace fable2::bench
