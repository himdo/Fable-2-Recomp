// F3 borrows the session writer's measurements. Only the writer touches the
// frame history or asks the OS for thread times. Each draw requests a refresh
// at the next one-second boundary, never another recorder reader or log.
#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string_view>

#include "fable2_perf_metrics.h"

namespace fable2::liveperf {

inline constexpr size_t kWindow = 4096;
inline constexpr std::array<std::string_view, 3> kThreads{"GameThread", "3D Engine", "GPU Commands"};

// ReXGlue appends " (handle)" to guest names. Match only the name or that suffix.
inline size_t ThreadSlot(std::string_view name) {
  for (size_t i = 0; i < kThreads.size(); ++i) {
    if (name == kThreads[i] ||
        (name.starts_with(kThreads[i]) && name.substr(kThreads[i].size()).starts_with(" (")))
      return i;
  }
  return kThreads.size();
}

struct ThreadTime {
  uint64_t id = 0, created = 0;
  double seconds = 0;
};
using Threads = std::array<ThreadTime, kThreads.size()>;

inline double CpuPerFrame(double before, double after, size_t frames) {
  if (!frames || before < 0 || after < before) return -1;
  return (after - before) * 1000.0 / static_cast<double>(frames);
}

inline double ThreadPerFrame(ThreadTime before, ThreadTime after, size_t frames) {
  if (!before.id || before.id != after.id || before.created != after.created) return -1;
  return CpuPerFrame(before.seconds, after.seconds, frames);
}

struct Interval {
  uint64_t idle_us = 0, fence_us = 0, pipeline_us = 0, submit_us = 0;
  uint64_t shaders = 0, pipelines = 0;
};

struct Snapshot {
  perf::FrameStats lows;
  uint64_t gameplay_stutters = 0, load_stutters = 0;
  perf::GameState state = perf::GameState::kOther;
  size_t frames = 0;
  double process_ms = -1;
  std::array<double, kThreads.size()> thread_ms{-1, -1, -1};
  Interval interval;
  std::chrono::steady_clock::time_point sampled{};
};

inline perf::FrameStats Recent(const std::vector<double>& gameplay) {
  const auto count = std::min(kWindow, gameplay.size());
  return perf::ComputeStats(std::vector<double>(gameplay.end() - count, gameplay.end()), 0, 0, 0);
}

class Channel {
 public:
  bool Requested() { return requested_.exchange(false, std::memory_order_relaxed); }

  void Publish(const Snapshot& snapshot) {
    std::lock_guard lock(mutex_);
    latest_ = snapshot;
  }

  // Never wait behind the writer on the UI thread.
  void Request(Snapshot& cached) {
    requested_.store(true, std::memory_order_relaxed);
    std::unique_lock lock(mutex_, std::try_to_lock);
    if (lock) cached = latest_;
  }

 private:
  std::atomic<bool> requested_{false};
  std::mutex mutex_;
  Snapshot latest_;
};

inline Channel& Panel() {
  static Channel channel;
  return channel;
}

}  // namespace fable2::liveperf
