// fable2_perf_metrics.h - the maths of the performance session log.
//
// The session writer (fable2_perf_session.h) records every guest frame of a
// play session; this header turns those frame times into the numbers a player
// reads (docs/feature/performance_settings/technical.md, "Metric definitions"):
//
//   - average FPS: frames / elapsed time, not the mean of per-frame FPS;
//   - 1% and 0.1% low: the mean frame time of the slowest 1% / 0.1% of the
//     frames, shown as FPS (CapFrameX calls this the "1% low average"); the
//     0.1% low needs at least kMinFramesFor01Low frames to mean anything;
//   - stutter: a frame more than kStutterRatio times the moving average of the
//     frames before it, and at least kStutterFloorMs long (Fable II runs at 30
//     FPS, so a fixed 33 ms threshold would trip on ordinary jitter);
//   - pacing: the share of frames within kPacingToleranceMs of the rhythm the
//     game ran at: the frame limit's frame time, or the multiple of it nearest
//     the median frame (a PC that can't reach a 60 FPS limit with vsync on
//     runs evenly at 33.3 ms frames);
//   - a "limited by" hint from the frame recorder's sections.
//
// It also holds the small pieces of the writer that are worth testing on their
// own: which old sessions to delete, which frames count as gameplay, the
// folder name and JSON string escaping.
//
// Standard library only, so tests/native/test_perf_metrics.cpp builds it alone.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <deque>
#include <string>
#include <string_view>
#include <vector>

namespace fable2::perf {

inline constexpr double kStutterRatio = 2.0;
inline constexpr double kStutterFloorMs = 50.0;
// Frames in the moving average a stutter is measured against, and how many it
// needs before it judges at all.
inline constexpr size_t kStutterWindow = 30;
inline constexpr size_t kStutterMinHistory = 5;
inline constexpr double kPacingToleranceMs = 2.0;
inline constexpr uint64_t kMinFramesFor01Low = 3000;
// After a load (front end or loading screen to the world), this many seconds
// of gameplay are left out of the gameplay numbers: streaming and shader
// compiles settle there.
inline constexpr double kGameplaySettleSeconds = 10.0;
// Before a load or a quit to the title, this many seconds of gameplay are left
// out too. The world stops updating before the game state can tell (up to
// perfstate::kStaleMs late), so the hitches of a load that has already begun
// are still marked gameplay. In 22 recorded sessions they came up to 2.07 s
// before the state changed.
inline constexpr double kGameplayBeforeLoadSeconds = 2.5;

// What the game was doing when a frame was recorded.
enum class GameState : char {
  kGameplay = 'G',  // the world is on top of the game-state stack
  kMenu = 'M',      // the world is updating under something: pause, map, dialogue, cutscene
  kOther = 'O',     // the world isn't updating: front end, loading
  kPhotoMode = 'P', // photo mode is on
};

// Flags a frame as a stutter against the moving average of the frames before it.
class StutterDetector {
 public:
  // Adds one frame; true when it is a stutter.
  bool Add(double frame_ms) {
    bool stutter = false;
    if (window_.size() >= kStutterMinHistory) {
      const double average = sum_ / static_cast<double>(window_.size());
      stutter = frame_ms >= kStutterFloorMs && frame_ms > kStutterRatio * average;
    }
    window_.push_back(frame_ms);
    sum_ += frame_ms;
    if (window_.size() > kStutterWindow) {
      sum_ -= window_.front();
      window_.pop_front();
    }
    return stutter;
  }

 private:
  std::deque<double> window_;
  double sum_ = 0.0;
};

// Numbers over a set of frames. -1 means "not enough frames to say".
struct FrameStats {
  uint64_t frames = 0;
  double seconds = 0.0;
  double avg_fps = -1.0;
  double low1_fps = -1.0;
  double low01_fps = -1.0;
  double p50_ms = -1.0;
  double p99_ms = -1.0;
  double max_ms = -1.0;
  double stddev_ms = -1.0;
  uint64_t stutters = 0;
  double stutters_per_min = -1.0;
  double stutter_time_share = -1.0;  // of the time, spent in stutter frames
  double pacing_share = -1.0;        // of the frames, within the tolerance of the target
};

// Nearest-rank percentile of `sorted` (ascending): the smallest value with at
// least p of the values at or below it. `sorted` must not be empty.
inline double PercentileSorted(const std::vector<double>& sorted, double p) {
  size_t rank = static_cast<size_t>(std::ceil(p * static_cast<double>(sorted.size())));
  rank = std::clamp<size_t>(rank, 1, sorted.size());
  return sorted[rank - 1];
}

// Mean of the slowest `share` of `sorted` (ascending), at least one frame.
inline double SlowestMeanSorted(const std::vector<double>& sorted, double share) {
  size_t count = static_cast<size_t>(std::ceil(share * static_cast<double>(sorted.size())));
  count = std::clamp<size_t>(count, 1, sorted.size());
  double sum = 0.0;
  for (size_t i = sorted.size() - count; i < sorted.size(); ++i) sum += sorted[i];
  return sum / static_cast<double>(count);
}

// The frame time pacing is measured against: the multiple of the frame limit's
// frame time nearest the median frame, at least the limit's own.
inline double PacingTarget(double target_ms, double median_ms) {
  if (target_ms <= 0.0) return 0.0;
  const double multiple = std::max(1.0, std::round(median_ms / target_ms));
  return target_ms * multiple;
}

// `frame_ms`: the frames' times. `stutters` / `stutter_ms`: how many of them
// were stutters and their total time (StutterDetector decides, in recording
// order). `target_ms`: the frame limit's frame time, 0 for none (no pacing
// number).
inline FrameStats ComputeStats(std::vector<double> frame_ms, uint64_t stutters, double stutter_ms,
                               double target_ms) {
  FrameStats out;
  out.frames = frame_ms.size();
  if (frame_ms.empty()) return out;
  double total = 0.0;
  for (double ms : frame_ms) total += ms;
  out.seconds = total / 1000.0;
  const double mean = total / static_cast<double>(frame_ms.size());
  double squares = 0.0;
  for (double ms : frame_ms) squares += (ms - mean) * (ms - mean);
  out.stddev_ms = std::sqrt(squares / static_cast<double>(frame_ms.size()));
  if (total > 0.0) out.avg_fps = 1000.0 * static_cast<double>(frame_ms.size()) / total;

  std::sort(frame_ms.begin(), frame_ms.end());
  out.p50_ms = PercentileSorted(frame_ms, 0.50);
  if (target_ms > 0.0) {
    const double rhythm = PacingTarget(target_ms, out.p50_ms);
    size_t paced = 0;
    for (double ms : frame_ms) {
      if (std::fabs(ms - rhythm) <= kPacingToleranceMs) ++paced;
    }
    out.pacing_share = static_cast<double>(paced) / static_cast<double>(frame_ms.size());
  }
  out.p99_ms = PercentileSorted(frame_ms, 0.99);
  out.max_ms = frame_ms.back();
  if (const double low1 = SlowestMeanSorted(frame_ms, 0.01); low1 > 0.0)
    out.low1_fps = 1000.0 / low1;
  if (frame_ms.size() >= kMinFramesFor01Low) {
    if (const double low01 = SlowestMeanSorted(frame_ms, 0.001); low01 > 0.0)
      out.low01_fps = 1000.0 / low01;
  }
  out.stutters = stutters;
  if (out.seconds > 0.0) {
    out.stutters_per_min = static_cast<double>(stutters) * 60.0 / out.seconds;
    out.stutter_time_share = std::min(1.0, stutter_ms / total);
  }
  return out;
}

// Mean time per frame in the frame recorder's sections that say what the game
// waited for. Sections run on several threads, so the shares can add up to
// more than the frame.
struct ZoneMeans {
  double frame_ms = 0.0;
  double limiter_ms = 0.0;        // the frame limiter pacing the guest swap
  double reg_wait_ms = 0.0;       // the game waiting on a GPU register (its vblank gate)
  double fence_wait_ms = 0.0;     // waiting for the host GPU to finish
  double idle_ms = 0.0;           // the GPU thread waiting for the game's commands
  double pipeline_wait_ms = 0.0;  // waiting for a pipeline still being created
};

// The likeliest limit, as a short id the launcher translates:
//   "cap"     the frame limit or the game's own vblank wait: there is headroom;
//   "gpu"     the host GPU;
//   "game"    the game's own CPU work (the GPU thread waits for commands);
//   "shaders" pipelines still being created;
//   "mixed"   none stands out;
//   ""        no frames.
// Each needs at least its share of the frame time; the one furthest over its
// share wins. The shares are a first guess, to be tuned against tester data.
inline std::string_view LimitedBy(const ZoneMeans& z) {
  if (z.frame_ms <= 0.0) return "";
  struct Candidate {
    std::string_view id;
    double ms;
    double min_share;
  };
  const Candidate candidates[] = {
      {"cap", z.limiter_ms + z.reg_wait_ms, 0.25},
      {"gpu", z.fence_wait_ms, 0.20},
      {"game", z.idle_ms, 0.30},
      {"shaders", z.pipeline_wait_ms, 0.10},
  };
  std::string_view best = "mixed";
  double best_ratio = 1.0;
  for (const Candidate& c : candidates) {
    const double ratio = (c.ms / z.frame_ms) / c.min_share;
    if (ratio >= best_ratio) {
      best_ratio = ratio;
      best = c.id;
    }
  }
  return best;
}

// Decides which frames count towards the gameplay numbers: gameplay frames,
// except the first kGameplaySettleSeconds after a load (from the front end or
// a loading screen to the world). Coming back from a menu doesn't restart it.
class GameplayFilter {
 public:
  bool Counts(GameState state, double t_seconds) {
    if (state == GameState::kOther) {
      after_load_ = true;
      return false;
    }
    if (state != GameState::kGameplay) return false;
    if (after_load_) {
      after_load_ = false;
      settle_until_ = t_seconds + kGameplaySettleSeconds;
    }
    return t_seconds >= settle_until_;
  }

 private:
  bool after_load_ = true;  // a session starts at the front end
  double settle_until_ = 0.0;
};

// The gameplay numbers' running totals. GameplayFilter can't know that a load
// is about to follow, so a frame is held here for kGameplayBeforeLoadSeconds
// and only counts when no load came in that time.
class GameplayTotals {
 public:
  // Adds one frame, in recording order. `t_seconds` is when it ended, `zones`
  // its own times, `stutter` what StutterDetector said of it.
  void Add(GameState state, double t_seconds, const ZoneMeans& zones, bool stutter) {
    // From the frame's start: a load's first frame can itself take seconds.
    Release(t_seconds - zones.frame_ms / 1000.0 - kGameplayBeforeLoadSeconds);
    if (state == GameState::kOther) {
      // A load may start before the world-state sample goes stale. Attribute
      // the same discarded tail to the transition, without double counting.
      for (const Held& frame : held_)
        if (frame.stutter) ++transition_stutters_;
      held_.clear();
      if (stutter) ++transition_stutters_;
    }
    if (filter_.Counts(state, t_seconds)) held_.push_back({t_seconds, zones, stutter});
  }

  // The session ended without a load: the last frames count as well.
  void Finish() {
    for (const Held& frame : held_) Count(frame);
    held_.clear();
  }

  const std::vector<double>& frame_ms() const { return frame_ms_; }
  uint64_t stutters() const { return stutters_; }
  uint64_t transition_stutters() const { return transition_stutters_; }
  double stutter_ms() const { return stutter_ms_; }

  ZoneMeans Means() const {
    ZoneMeans z = sums_;
    const double n = static_cast<double>(std::max<size_t>(frame_ms_.size(), 1));
    z.frame_ms /= n;
    z.limiter_ms /= n;
    z.reg_wait_ms /= n;
    z.fence_wait_ms /= n;
    z.idle_ms /= n;
    z.pipeline_wait_ms /= n;
    return z;
  }

 private:
  struct Held {
    double t_seconds;
    ZoneMeans zones;
    bool stutter;
  };

  void Release(double until) {
    while (!held_.empty() && held_.front().t_seconds <= until) {
      Count(held_.front());
      held_.pop_front();
    }
  }

  void Count(const Held& frame) {
    const ZoneMeans& z = frame.zones;
    frame_ms_.push_back(z.frame_ms);
    if (frame.stutter) {
      ++stutters_;
      stutter_ms_ += z.frame_ms;
    }
    sums_.frame_ms += z.frame_ms;
    sums_.limiter_ms += z.limiter_ms;
    sums_.reg_wait_ms += z.reg_wait_ms;
    sums_.fence_wait_ms += z.fence_wait_ms;
    sums_.idle_ms += z.idle_ms;
    sums_.pipeline_wait_ms += z.pipeline_wait_ms;
  }

  GameplayFilter filter_;
  std::deque<Held> held_;
  std::vector<double> frame_ms_;
  uint64_t stutters_ = 0;
  uint64_t transition_stutters_ = 0;
  double stutter_ms_ = 0.0;
  ZoneMeans sums_;
};

// A setting as the session started with it, and the last other value it had
// while the game ran ("" when it never changed). Putting it back doesn't
// clear that: part of the session ran with the other value.
struct TrackedSetting {
  std::string name;
  std::string start;
  std::string changed_to;

  // Takes the value it has now; true when that is news.
  bool Note(const std::string& value) {
    if (value == start || value == changed_to) return false;
    changed_to = value;
    return true;
  }
};

// One stored session folder, for retention.
struct StoredSession {
  std::string name;  // yyyyMMdd-HHmmss, so names sort by time
  uint64_t bytes = 0;
  bool pinned = false;
};

// The folders to delete, oldest first, so that at most `keep` unpinned
// sessions of at most `max_bytes` in all are left (0 = no limit). Pinned
// sessions are never deleted and count towards neither limit.
inline std::vector<std::string> SessionsToDelete(std::vector<StoredSession> sessions, size_t keep,
                                                 uint64_t max_bytes) {
  std::sort(sessions.begin(), sessions.end(),
            [](const StoredSession& a, const StoredSession& b) { return a.name < b.name; });
  size_t count = 0;
  uint64_t bytes = 0;
  for (const StoredSession& s : sessions) {
    if (s.pinned) continue;
    ++count;
    bytes += s.bytes;
  }
  std::vector<std::string> doomed;
  for (const StoredSession& s : sessions) {
    if (count <= keep && (max_bytes == 0 || bytes <= max_bytes)) break;
    if (s.pinned) continue;
    doomed.push_back(s.name);
    --count;
    bytes -= s.bytes;
  }
  return doomed;
}

// yyyyMMdd-HHmmss, the session folder's name.
inline std::string SessionFolderName(const std::tm& local) {
  char buffer[32];
  std::snprintf(buffer, sizeof(buffer), "%04d%02d%02d-%02d%02d%02d", local.tm_year + 1900,
                local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min, local.tm_sec);
  return buffer;
}

// `text` as a JSON string literal, quotes included. Bytes 0x80 and up pass
// through, so UTF-8 stays UTF-8.
inline std::string JsonString(std::string_view text) {
  std::string out;
  out.reserve(text.size() + 2);
  out += '"';
  for (const char c : text) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (static_cast<unsigned char>(c) < 0x20) {
          char buffer[8];
          std::snprintf(buffer, sizeof(buffer), "\\u%04x", static_cast<unsigned>(c));
          out += buffer;
        } else {
          out += c;
        }
    }
  }
  out += '"';
  return out;
}

// A number for JSON: three decimals, or null for "not enough frames" (-1) and
// anything that isn't finite.
inline std::string JsonNumber(double value) {
  if (!std::isfinite(value) || value < 0.0) return "null";
  char buffer[48];
  std::snprintf(buffer, sizeof(buffer), "%.3f", value);
  return buffer;
}

// FrameStats as a JSON object.
inline std::string StatsJson(const FrameStats& s) {
  std::string out = "{";
  out += "\"frames\":" + std::to_string(s.frames);
  out += ",\"seconds\":" + JsonNumber(s.seconds);
  out += ",\"avg_fps\":" + JsonNumber(s.avg_fps);
  out += ",\"low1_fps\":" + JsonNumber(s.low1_fps);
  out += ",\"low01_fps\":" + JsonNumber(s.low01_fps);
  out += ",\"p50_ms\":" + JsonNumber(s.p50_ms);
  out += ",\"p99_ms\":" + JsonNumber(s.p99_ms);
  out += ",\"max_ms\":" + JsonNumber(s.max_ms);
  out += ",\"stddev_ms\":" + JsonNumber(s.stddev_ms);
  out += ",\"stutters\":" + std::to_string(s.stutters);
  out += ",\"stutters_per_min\":" + JsonNumber(s.stutters_per_min);
  out += ",\"stutter_time_share\":" + JsonNumber(s.stutter_time_share);
  out += ",\"pacing_share\":" + JsonNumber(s.pacing_share);
  out += "}";
  return out;
}

}  // namespace fable2::perf
