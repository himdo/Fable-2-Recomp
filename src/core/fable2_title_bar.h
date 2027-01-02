// fable2_title_bar.h - the live title-bar fps meter.
//
// The window title carries the game's name, the renderer it runs with and the
// live frame rate (composed in game_branding.h::ComposeTitle):
//   Fable 2 Recompiled - Vulkan - FPS: 60
// It is the guest's frame rate: the average time between guest frames over the
// last second (rex::gpu::FrameStats::frame_time_ms). The SDK presents only new
// frames, so the host's rate is the same.
//
// A background thread samples it once a second, stores it as whole fps in
// fable2::branding (TitleGuestFps) and calls the app's refresh callback, which marshals the title rebuild onto the UI thread (the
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

// One sample interval. A second keeps the number readable (a faster tick
// flickers) and matches the window FrameStats averages over.
inline constexpr int kIntervalMs = 1000;

// The sampling math, kept pure for the native tests (test_title_bar.cpp):
// whole fps from the guest's frame time in microseconds (-1 = no frame yet).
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
    while (Running().load(std::memory_order_relaxed)) {
      std::this_thread::sleep_for(std::chrono::milliseconds(kIntervalMs));
      if (!Running().load(std::memory_order_relaxed)) break;
      rex::gpu::FrameStats stats;
      if (rex::gpu::IGraphicsSystem* graphics = REX_GRAPHICS()) stats = graphics->GetFrameStats();
      // -1 (no frame yet) keeps the meter out of the title.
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
