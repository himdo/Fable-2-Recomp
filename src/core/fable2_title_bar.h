// fable2_title_bar.h - the live title-bar fps meter.
//
// The window title carries the game's name, the renderer it runs with and a
// live rate pair (composed in game_branding.h::ComposeTitle):
//   Fable 2 Recompiled - Vulkan - FPS/Host: 60/30
// The first number ("FPS") is the real system's rate: host presents per
// second, counted by the graphics system (rex::gpu::FrameStats::present_count,
// "with or without a new frame"). The second ("Host") is the guest's
// internal frame rate: the average time between guest frames over the last
// second (rex::gpu::FrameStats::frame_time_ms). A 30 FPS guest on a 60 Hz
// display therefore reads 60/30.
//
// A background thread samples both once a second, stores them as whole fps
// in fable2::branding (TitleRealFps / TitleGuestFps) and calls the app's
// refresh callback, which marshals the title rebuild onto the UI thread (the
// same pattern as the locale-driven title swap in Fable2App::OnPostSetup).
// Fable2App starts it in OnPostSetup and Stop()s it in OnShutdown.

#pragma once

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <thread>

#include <rex/gpu/graphics_system.h>

#include "game_branding.h"

namespace fable2::titlebar {

// One sample interval. A second keeps the numbers readable (a faster tick
// flickers) and matches the window FrameStats averages over.
inline constexpr int kIntervalMs = 1000;

// The sampling math, kept pure for the native tests (test_title_bar.cpp):
// whole fps from a present-count delta over a time window (-1 = no window).
inline int HostFpsFromPresents(uint64_t presents_delta, double elapsed_s) {
  if (elapsed_s <= 0.0) return -1;
  return static_cast<int>(std::lround(static_cast<double>(presents_delta) / elapsed_s));
}
// Whole fps from the guest's frame time in microseconds (-1 = no frame yet).
inline int GuestFpsFromFrameUs(int64_t frame_us) {
  if (frame_us <= 0) return -1;
  return static_cast<int>(std::lround(1000000.0 / static_cast<double>(frame_us)));
}

inline std::atomic<bool>& Running() {
  static std::atomic<bool> v{false};
  return v;
}
inline std::thread& Worker() {
  static std::thread t;
  return t;
}

// Starts the sampler thread (a no-op when one is already running).
// on_refresh runs on the sampler thread after every sample and must be safe
// from it (the app posts the title rebuild to the UI thread).
inline void Start(std::function<void()> on_refresh) {
  if (Running().exchange(true)) return;
  Worker() = std::thread([on_refresh] {
    uint64_t last_present = 0;
    bool have_last = false;
    auto last = std::chrono::steady_clock::now();
    while (Running().load(std::memory_order_relaxed)) {
      std::this_thread::sleep_for(std::chrono::milliseconds(kIntervalMs));
      if (!Running().load(std::memory_order_relaxed)) break;
      const auto now = std::chrono::steady_clock::now();
      const double elapsed_s = std::chrono::duration<double>(now - last).count();
      last = now;
      // The real system's rate: host presents per second. The first sample
      // only establishes the baseline; the rate needs two.
      rex::gpu::FrameStats stats;
      if (rex::gpu::IGraphicsSystem* graphics = REX_GRAPHICS()) {
        stats = graphics->GetFrameStats();
        const uint64_t presents = stats.present_count;
        if (have_last)
          branding::TitleRealFps().store(
              HostFpsFromPresents(presents - last_present, elapsed_s),
              std::memory_order_relaxed);
        last_present = presents;
        have_last = true;
      }
      // The guest's internal rate: the graphics system's average frame
      // time. -1 (no frame yet) keeps the meter out of the title.
      branding::TitleGuestFps().store(
          GuestFpsFromFrameUs(std::llround(stats.frame_time_ms * 1000.0)),
          std::memory_order_relaxed);
      on_refresh();
    }
  });
}

// Stops the sampler and joins it (OnShutdown). The refresh callback only
// posts to the UI thread, so a join from the UI thread cannot deadlock.
inline void Stop() {
  Running().store(false);
  if (Worker().joinable()) Worker().join();
}

}  // namespace fable2::titlebar
