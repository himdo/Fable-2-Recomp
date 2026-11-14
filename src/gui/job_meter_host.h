// Job / expression meter: the guest and host side of job_meter.h.
//
//   - State(): the step history and input edges the hotfunc wrappers share.
//   - FixOn(): [patches] meter_judge_at_press, or the live `f2 meter fix` value.
//   - OnPadRead(): called from the InputGetPadState_822B2D60 overrides
//     (fable2_photo_mode.h, fable2_state_probe.h) after the game's pad read.
//   - Diag(): fable2_meter.log, for measuring the meter (`f2 meter diag on`, or
//     FABLE2_METER_DIAG=1 at launch). While it is off the hooks only touch
//     atomics. While it is on they append small records under a mutex (no
//     formatting, no file I/O); a writer thread formats and writes them every
//     250 ms.
//
// Uses the guest memory macros (REX_LOAD_*), so include it after the
// precompiled header, like the other guest-facing headers.
#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <share.h>
#include <windows.h>
#endif

#include "fable2_config.h"
#include "job_meter.h"

namespace fable2::jobmeter {

// Return addresses of the hit test's two callers (sub_824F1F00 is called only
// from these): the job judge sub_824F1B10, run on the meter's GUI input event,
// and the expression judge sub_824F19F0, run by the expression performer when
// a held expression is let go.
inline constexpr uint32_t kJobJudgeReturn = 0x824F1B28;
inline constexpr uint32_t kExpressionJudgeReturn = 0x824F1A14;

struct Shared {
  StepRing steps;
  InputEdges edges;
  // -1 = follow the config; 0 / 1 = `f2 meter fix off|on`.
  std::atomic<int> fix_override{-1};
  std::atomic<uint64_t> step_count{0};
  std::atomic<uint64_t> judge_count{0};
  std::atomic<uint64_t> judge_used{0};
  std::atomic<uint64_t> render_count{0};
  std::atomic<uint32_t> step_tid{0};
  std::atomic<uint32_t> render_tid{0};
  std::atomic<uint32_t> judge_tid{0};
  std::atomic<uint32_t> pad_tid{0};
  // The last judgement, for `f2 meter`.
  std::mutex last_mutex;
  Judgement last{};
  float last_stored = 0.0f;
  int64_t last_t = 0;
  uint32_t last_caller = 0;
  bool last_hit = false;
};

// Never destroyed: the log's writer thread is detached and may still read it
// while the process exits.
inline Shared& State() {
  static Shared* s = new Shared;
  return *s;
}

inline bool FixOn() {
  const int o = State().fix_override.load(std::memory_order_relaxed);
  return o < 0 ? config::Get().meter_judge_at_press : o != 0;
}

inline uint32_t ThreadId() {
#ifdef _WIN32
  return static_cast<uint32_t>(::GetCurrentThreadId());
#else
  return 0;
#endif
}

// --- fable2_meter.log ------------------------------------------------------------------------

struct Rec {
  char kind = 0;      // 'S' step, 'P' pad change, 'J' judge
  uint8_t reason = 0;  // J: Reason
  uint8_t hit = 0;     // J: the hit test's result
  uint8_t edge = 0;    // J: 0 press, 1 release
  uint32_t tid = 0;
  uint32_t u = 0;      // P: guest user; J: caller return address
  uint32_t m0 = 0;     // P: previous mask
  uint32_t m1 = 0;     // P: new mask
  int64_t t = 0;       // NowUs
  int64_t t2 = 0;      // S: host time since the previous step; J: press time used
  int64_t t3 = 0;      // J: time of the step carried forward
  int64_t t4 = 0;      // J: latest press edge (taken or not)
  int64_t t5 = 0;      // J: latest release edge (taken or not)
  float f0 = 0, f1 = 0, f2 = 0, f3 = 0;  // S: game dt (ms), before, after, speed
                                         // J: stored, judged, step pos, step speed
};

class MeterLog {
 public:
  MeterLog() {
    const char* env = std::getenv("FABLE2_METER_DIAG");
    if (env && env[0] == '1') on_.store(true, std::memory_order_relaxed);
  }

  bool On() const { return on_.load(std::memory_order_relaxed); }
  void SetOn(bool on) {
    if (!on) Note("diag off");
    on_.store(on, std::memory_order_relaxed);
    if (on) Note("diag on");
  }

  void Add(const Rec& r) {
    std::lock_guard<std::mutex> lock(mutex_);
    EnsureWriterLocked();
    if (pending_.size() >= kMaxPending) {
      ++dropped_;
      return;
    }
    pending_.push_back(r);
  }

  // A free-form line; dropped while diagnostics are off.
  void Note(const std::string& text) {
    if (!On()) return;
    std::lock_guard<std::mutex> lock(mutex_);
    EnsureWriterLocked();
    notes_.push_back("N t=" + std::to_string(NowUs()) + " " + text);
  }

 private:
  static constexpr size_t kMaxPending = 200'000;

  void EnsureWriterLocked() {
    if (writer_started_) return;
    writer_started_ = true;
    std::thread([this] { WriterLoop(); }).detach();
  }

  std::FILE* Open() {
#ifdef _WIN32
    return ::_fsopen("fable2_meter.log", "w", _SH_DENYNO);
#else
    return std::fopen("fable2_meter.log", "w");
#endif
  }

  static void Format(std::FILE* f, const Rec& r) {
    switch (r.kind) {
      case 'S':
        std::fprintf(f, "S t=%lld tid=%u host_dt_us=%lld game_dt_ms=%.3f pos=%.3f->%.3f speed=%.5f\n",
                     (long long)r.t, r.tid, (long long)r.t2, r.f0, r.f1, r.f2, r.f3);
        break;
      case 'P':
        std::fprintf(f, "P t=%lld tid=%u user=%u mask=%05X->%05X\n", (long long)r.t, r.tid, r.u, r.m0,
                     r.m1);
        break;
      case 'J': {
        auto age = [&](int64_t at) { return at ? (long long)(r.t - at) : -1LL; };
        std::fprintf(f,
                     "J t=%lld tid=%u caller=%08X(%s) edge=%s reason=%s hit=%u stored=%.3f judged=%.3f "
                     "press_age_us=%lld step_age_at_press_us=%lld step_pos=%.3f step_speed=%.5f "
                     "last_press_age_us=%lld last_release_age_us=%lld\n",
                     (long long)r.t, r.tid, r.u,
                     r.u == kJobJudgeReturn ? "job" : (r.u == kExpressionJudgeReturn ? "expression" : "?"),
                     r.edge ? "release" : "press", ReasonName(Reason(r.reason)), r.hit, r.f0, r.f1,
                     age(r.t2), r.t2 && r.t3 ? (long long)(r.t2 - r.t3) : -1LL, r.f2, r.f3, age(r.t4),
                     age(r.t5));
        break;
      }
      default:
        break;
    }
  }

  void WriterLoop() {
    std::FILE* f = Open();
    std::vector<Rec> batch;
    std::vector<std::string> notes;
    Shared& s = State();
    uint64_t steps_prev = 0, render_prev = 0;
    int64_t window_start = NowUs();
    int64_t gap_min = INT64_MAX, gap_max = 0;
    for (;;) {
      std::this_thread::sleep_for(std::chrono::milliseconds(250));
      uint64_t dropped = 0;
      {
        std::lock_guard<std::mutex> lock(mutex_);
        batch.swap(pending_);
        notes.swap(notes_);
        dropped = dropped_;
        dropped_ = 0;
      }
      if (!f) f = Open();
      if (!f) {
        batch.clear();
        notes.clear();
        continue;
      }
      for (const std::string& n : notes) std::fprintf(f, "%s\n", n.c_str());
      for (const Rec& r : batch) {
        if (r.kind == 'S' && r.t2 > 0) {
          gap_min = (std::min)(gap_min, r.t2);
          gap_max = (std::max)(gap_max, r.t2);
        }
        Format(f, r);
      }
      if (dropped) std::fprintf(f, "N dropped %llu records\n", (unsigned long long)dropped);
      batch.clear();
      notes.clear();
      // Once a second while diagnostics are on: rates and threads.
      const int64_t now = NowUs();
      if (now - window_start >= 1'000'000) {
        const uint64_t steps = s.step_count.load(std::memory_order_relaxed);
        const uint64_t renders = s.render_count.load(std::memory_order_relaxed);
        if (On()) {
          const double secs = double(now - window_start) / 1e6;
          std::fprintf(f,
                       "T t=%lld steps_per_s=%.1f step_gap_us=%lld..%lld render_slot_per_s=%.1f "
                       "step_tid=%u render_tid=%u judge_tid=%u pad_tid=%u\n",
                       (long long)now, double(steps - steps_prev) / secs,
                       gap_min == INT64_MAX ? 0LL : (long long)gap_min, (long long)gap_max,
                       double(renders - render_prev) / secs, s.step_tid.load(), s.render_tid.load(),
                       s.judge_tid.load(), s.pad_tid.load());
        }
        steps_prev = steps;
        render_prev = renders;
        window_start = now;
        gap_min = INT64_MAX;
        gap_max = 0;
      }
      std::fflush(f);
    }
  }

  std::atomic<bool> on_{false};
  std::mutex mutex_;
  std::vector<Rec> pending_;
  std::vector<std::string> notes_;
  uint64_t dropped_ = 0;
  bool writer_started_ = false;
};

inline MeterLog& Diag() {
  static MeterLog* log = new MeterLog;  // never destroyed, see State()
  return *log;
}

// --- Hook bodies -----------------------------------------------------------------------------

// After the game's pad read (InputGetPadState_822B2D60): note input changes.
// `result` is XamInputGetState's return (0 = connected). The XINPUT_STATE at
// state_ptr is big-endian: wButtons at +4, triggers at +6 / +7.
inline void OnPadRead(uint8_t* base, uint32_t user, uint32_t state_ptr, uint32_t result) {
  if (result != 0 || state_ptr == 0) return;
  const uint32_t mask =
      PadMask(REX_LOAD_U16(state_ptr + 4), REX_LOAD_U8(state_ptr + 6), REX_LOAD_U8(state_ptr + 7));
  const int64_t now = NowUs();
  Shared& s = State();
  const uint32_t before = s.edges.Observe(user, mask, now);
  if (before != mask && Diag().On()) {
    s.pad_tid.store(ThreadId(), std::memory_order_relaxed);
    Rec r;
    r.kind = 'P';
    r.tid = ThreadId();
    r.t = now;
    r.u = user;
    r.m0 = before;
    r.m1 = mask;
    Diag().Add(r);
  }
}

// `f2 meter`: one status line.
inline std::string StatusLine() {
  Shared& s = State();
  const int64_t now = NowUs();
  const int o = s.fix_override.load();
  std::string line = std::string("fix ") + (FixOn() ? "on" : "off") +
                     (o < 0 ? " (config)" : " (console)") + ", diag " + (Diag().On() ? "on" : "off") +
                     ", steps " + std::to_string(s.step_count.load()) + ", judged " +
                     std::to_string(s.judge_count.load()) + " (" + std::to_string(s.judge_used.load()) +
                     " at press time)";
  Step st;
  if (s.steps.Latest(st)) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), ", last step %.1f s ago pos %.2f speed %.4f",
                  double(now - st.t_us) / 1e6, st.pos, st.speed);
    line += buf;
  }
  std::lock_guard<std::mutex> lock(s.last_mutex);
  if (s.last_t != 0) {
    char buf[200];
    std::snprintf(buf, sizeof(buf), "; last judge %.1f s ago (%s): %s, stored %.2f judged %.2f, %s",
                  double(now - s.last_t) / 1e6, s.last_caller == kExpressionJudgeReturn ? "expression" : "job",
                  ReasonName(s.last.reason), s.last_stored, s.last.pos, s.last_hit ? "hit" : "miss");
    line += buf;
  }
  return line;
}

}  // namespace fable2::jobmeter
