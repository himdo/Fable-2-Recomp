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

extern "C" void __imp__sub_822AC9E0(PPCContext& ctx, uint8_t* base);  // the dot step (original)
// The render-object update (original): the dot's transform onto its render
// channel (r5 > 0) or, with r5 <= 0, applied at once under the scene lock.
extern "C" void __imp__ProcessAndProcessAndProcess640_82261A80(PPCContext& ctx, uint8_t* base);
// The direct path's pieces: the scene lock, the render object's transform
// update with an explicit time (f1), and the unlock.
extern "C" void __imp__ProcessAndProcessAndProcess313_82A492B0(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__ProcessAndProcessAndProcess641_821F7BD8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__ProcessAndProcessAndProcess314_82A493A8(PPCContext& ctx, uint8_t* base);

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
  // -1 = follow the config; 0 / 1 = `f2 meter smooth off|on`.
  std::atomic<int> smooth_override{-1};
  std::atomic<uint64_t> step_count{0};
  std::atomic<uint64_t> judge_count{0};
  std::atomic<uint64_t> judge_used{0};
  std::atomic<uint64_t> render_count{0};
  std::atomic<uint32_t> step_tid{0};
  std::atomic<uint32_t> render_tid{0};
  std::atomic<uint32_t> judge_tid{0};
  std::atomic<uint32_t> pad_tid{0};
  // Smooth dot: the transforms of the last update (CaptureSamples) and what the
  // render thread did with them (OnDrain).
  SampleTable samples;
  std::atomic<uint64_t> frame_count{0};       // main-loop frames (CountFrame)
  std::atomic<uint64_t> captures{0};          // updates with a full sample table
  std::atomic<uint64_t> capture_failed{0};    // the game didn't draw a sample
  std::atomic<uint64_t> drains{0};            // render-frame drains of the dot's channel
  std::atomic<uint64_t> smooth_applies{0};    // samples applied
  std::atomic<uint64_t> smooth_skip_age{0};   // drains with the update overdue / not yet
  std::atomic<uint64_t> smooth_skip_torn{0};  // drains that met a table being written
  std::atomic<uint64_t> smooth_skip_gone{0};  // drains after the meter stopped / the dot was removed
  std::atomic<uint32_t> frame_tid{0};
  std::atomic<uint32_t> drain_tid{0};
  // The meter whose dot last stepped (EM), so `F` records work with the
  // smooth dot off too; and the position the last render frame showed.
  std::atomic<uint32_t> dot_em{0};
  std::atomic<uint32_t> last_shown_bits{0};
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

inline bool SmoothOn() {
  const int o = State().smooth_override.load(std::memory_order_relaxed);
  return o < 0 ? config::Get().meter_smooth_dot : o != 0;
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
  char kind = 0;      // 'S' step, 'P' pad change, 'J' judge, 'H' dot handle change, 'F' frame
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
                                         // F: shown, ideal, step pos, step speed
  float f4 = 0;        // J: last shown (the latest F frame's position); F: render object's blend
  uint8_t same = 0;    // F: 1 = the render object's previous and current transforms match, 2 = no object
  uint8_t flag = 0;    // J: samples were live; F: smooth dot on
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
      case 'H':
        std::fprintf(f, "H t=%lld tid=%u em=%08X dot_handle=%08X->%08X\n", (long long)r.t, r.tid, r.u,
                     r.m0, r.m1);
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
                     "last_press_age_us=%lld last_release_age_us=%lld last_shown=%.3f samples_live=%u\n",
                     (long long)r.t, r.tid, r.u,
                     r.u == kJobJudgeReturn ? "job" : (r.u == kExpressionJudgeReturn ? "expression" : "?"),
                     r.edge ? "release" : "press", ReasonName(Reason(r.reason)), r.hit, r.f0, r.f1,
                     age(r.t2), r.t2 && r.t3 ? (long long)(r.t2 - r.t3) : -1LL, r.f2, r.f3, age(r.t4),
                     age(r.t5), r.f4, r.flag);
        break;
      }
      case 'F':
        // mode: s = a smooth-dot sample applied, g = the game's own update just
        // drained, h = nothing new (the dot holds). skip: why no sample was
        // applied (- none skipped, o smoothing off, n no samples, a overdue,
        // t mid-write, g meter stopped / dot changed).
        std::fprintf(f,
                     "F t=%lld tid=%u sm=%u mode=%c skip=%c i=%d new_steps=%u shown=%.3f ideal=%.3f "
                     "step_age_us=%lld step_pos=%.3f speed=%.5f handle=%08X last_blend=%.3f prev_eq_cur=%d\n",
                     (long long)r.t, r.tid, r.flag, r.edge ? char(r.edge) : '?', r.reason ? char(r.reason) : '-',
                     r.u == 0xFFFFFFFFu ? -1 : int(r.u), r.m0, r.f0, r.f1, (long long)r.t2, r.f2, r.f3, r.m1, r.f4,
                     r.same == 2 ? -1 : int(r.same));
        break;
      default:
        break;
    }
  }

  void WriterLoop() {
    std::FILE* f = Open();
    std::vector<Rec> batch;
    std::vector<std::string> notes;
    Shared& s = State();
    uint64_t steps_prev = 0, render_prev = 0, frames_prev = 0;
    uint64_t captures_prev = 0, drains_prev = 0, applies_prev = 0;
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
        const uint64_t frames = s.frame_count.load(std::memory_order_relaxed);
        const uint64_t captures = s.captures.load(std::memory_order_relaxed);
        const uint64_t drains = s.drains.load(std::memory_order_relaxed);
        const uint64_t applies = s.smooth_applies.load(std::memory_order_relaxed);
        if (On()) {
          const double secs = double(now - window_start) / 1e6;
          std::fprintf(f,
                       "T t=%lld steps_per_s=%.1f step_gap_us=%lld..%lld render_slot_per_s=%.1f "
                       "step_tid=%u render_tid=%u judge_tid=%u pad_tid=%u frames_per_s=%.1f frame_tid=%u "
                       "drains_per_s=%.1f drain_tid=%u captures_per_s=%.1f smooth_applies_per_s=%.1f "
                       "capture_failed=%llu smooth_skip_age=%llu smooth_skip_torn=%llu "
                       "smooth_skip_gone=%llu\n",
                       (long long)now, double(steps - steps_prev) / secs,
                       gap_min == INT64_MAX ? 0LL : (long long)gap_min, (long long)gap_max,
                       double(renders - render_prev) / secs, s.step_tid.load(), s.render_tid.load(),
                       s.judge_tid.load(), s.pad_tid.load(), double(frames - frames_prev) / secs,
                       s.frame_tid.load(), double(drains - drains_prev) / secs, s.drain_tid.load(),
                       double(captures - captures_prev) / secs, double(applies - applies_prev) / secs,
                       (unsigned long long)s.capture_failed.load(),
                       (unsigned long long)s.smooth_skip_age.load(),
                       (unsigned long long)s.smooth_skip_torn.load(),
                       (unsigned long long)s.smooth_skip_gone.load());
        }
        steps_prev = steps;
        render_prev = renders;
        frames_prev = frames;
        captures_prev = captures;
        drains_prev = drains;
        applies_prev = applies;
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

// --- Smooth dot (see job_meter.h) ------------------------------------------------------------

// Once per main-loop frame (MainRenderLoop_82B9CD68 hook in
// src/diagnostics/fps_meter.h): counts frames for the T line, and F8 (only
// while the game window has focus) switches the smooth dot on and off without
// the console, noted in fable2_meter.log for A/B comparisons.
inline void CountFrame() {
  Shared& s = State();
  s.frame_count.fetch_add(1, std::memory_order_relaxed);
  if (Diag().On()) s.frame_tid.store(ThreadId(), std::memory_order_relaxed);
#ifdef _WIN32
  static bool f7_was_down = false;
  bool focused = false;
  if (HWND fg = ::GetForegroundWindow()) {
    DWORD pid = 0;
    ::GetWindowThreadProcessId(fg, &pid);
    focused = pid == ::GetCurrentProcessId();
  }
  const bool down = focused && (::GetAsyncKeyState(VK_F8) & 0x8000) != 0;
  if (down && !f7_was_down) {
    const bool on = !SmoothOn();
    s.smooth_override.store(on ? 1 : 0, std::memory_order_relaxed);
    Diag().Note(std::string("smooth ") + (on ? "on" : "off") + " (F8)");
  }
  f7_was_down = down;
#endif
}

// Set while CaptureSamples has the game redraw the dot: the render-object
// update wrapper (RenderObjUpdate_82261A80.cpp) then copies the transform
// here instead of posting it.
struct Capture {
  uint8_t bytes[kXformBytes];
  uint32_t handle = 0;
  int32_t channel = 0;
  bool got = false;
};
inline thread_local Capture* t_capture = nullptr;

inline bool Capturing() { return t_capture != nullptr; }

// From the render-object update wrapper while capturing: r3 = handle, r4 = the
// transform object, r5 = channel.
inline void CaptureXform(uint8_t* base, uint32_t handle, uint32_t xform, int32_t channel) {
  Capture& c = *t_capture;
  std::memcpy(c.bytes, REX_RAW_ADDR(xform), kXformBytes);
  c.handle = handle;
  c.channel = channel;
  c.got = true;
}

// Has the game draw the dot at `pos` (the original step with dt = 0: the
// move adds nothing, then the same drawing code as every update). With
// `capture`, the transform is kept instead of posted. Restores the dot's
// position and speed and every register.
inline bool DrawDotAt(PPCContext& ctx, uint8_t* base, uint32_t pip, float pos, Capture* capture) {
  const PPCContext saved = ctx;
  const uint32_t pos_bits = REX_LOAD_U32(pip + 4);
  const uint32_t speed_bits = REX_LOAD_U32(pip + 8);
  REX_STORE_U32(pip + 4, FloatBits(pos));
  if (capture) capture->got = false;
  t_capture = capture;
  ctx.r3.u64 = pip;
  ctx.f1.f64 = 0.0;
  const uint32_t handle = REX_LOAD_U32(pip + 20);
  __imp__sub_822AC9E0(ctx, base);
  t_capture = nullptr;
  const bool same_handle = REX_LOAD_U32(pip + 20) == handle;
  REX_STORE_U32(pip + 4, pos_bits);
  REX_STORE_U32(pip + 8, speed_bits);
  ctx = saved;
  return same_handle && (capture == nullptr || capture->got);
}

// On the GUI thread, right after a real step of the dot at pip (EM+12) left it
// at `after` with `speed`: has the game build the dot's transform at each
// sample position across the next update, and publishes them.
inline void CaptureSamples(PPCContext& ctx, uint8_t* base, uint32_t pip, float after, float speed,
                           int64_t now_us, double game_dt_ms) {
  Shared& s = State();
  if (!SmoothOn() || speed == 0.0f || !std::isfinite(speed) || REX_LOAD_U32(pip + 20) == 0xFFFFFFFFu) {
    if (s.samples.Live()) s.samples.Invalidate();
    return;
  }
  static thread_local Capture* capture = new Capture;  // GUI thread only; never freed
  const int64_t gap = SmoothGapUs(game_dt_ms);
  uint32_t handle = 0;
  int32_t channel = 0;
  s.samples.Begin();
  for (size_t i = 0; i < kSmoothSamples; ++i) {
    const float pos = static_cast<float>(PingPong(after, speed, SampleDtMs(i, gap)));
    if (!DrawDotAt(ctx, base, pip, pos, capture) || capture->channel <= 0 ||
        (i > 0 && capture->handle != handle)) {
      s.samples.Invalidate();
      s.capture_failed.fetch_add(1, std::memory_order_relaxed);
      return;
    }
    handle = capture->handle;
    channel = capture->channel;
    s.samples.Put(i, capture->bytes, pos);
  }
  s.samples.Commit(pip - 12, handle, uint32_t(channel), now_us, gap);
  s.captures.fetch_add(1, std::memory_order_relaxed);
}

// The render channel the dot's updates are posted on (the step calls
// sub_82261A80 with r5 = 1; captures confirm it).
inline constexpr uint32_t kDotChannel = 1;

// The dot's render object (class with vtable 0x820050A0, 1472 bytes, built by
// sub_82A608F8 through the transform's factory slot 0x82A3B5D0). Verified in
// the generated code on 2026-11-15:
//   +72 / +80   double: time of the previous / current transform update
//   +88         float: blend factor the renderer last used
//   +96 / +624  the previous / current transform (528 bytes each)
// Its transform update (vtable slot 5, sub_82A60DE8, reached through
// sub_821F7BD8 from both the channel drain and the direct path) moves current
// to previous when the update is newer, then writes current. Each frame,
// sub_821DD2C0 draws it blended between previous and current by
// (render time - t_prev) / (t_cur - t_prev), clamped to 0..1.
inline constexpr uint32_t kRenderObjTable = 0x8349F4A8;  // vector: +4 begin, +8 end
inline constexpr uint32_t kObjPrevXform = 96;
inline constexpr uint32_t kObjCurXform = 624;
inline constexpr uint32_t kObjBlend = 88;
inline constexpr uint32_t kObjTimeCur = 80;

// The render object for `handle`, or 0.
inline uint32_t RenderObject(uint8_t* base, uint32_t handle) {
  const uint32_t begin = REX_LOAD_U32(kRenderObjTable + 4);
  const uint32_t end = REX_LOAD_U32(kRenderObjTable + 8);
  if (begin == 0 || end <= begin || handle >= (end - begin) / 4) return 0;
  return REX_LOAD_U32(begin + handle * 4);
}

// On the render thread, after its frame applied render channel `index`
// (sub_822E0508 with r5 = 0, from the render frame sub_821C38C8). When that
// is the dot's channel, applies the sample for now through the game's direct
// path (sub_82261A80 with r5 = 0: the scene lock, then the render object's own
// transform update), so it replaces the update just applied and is what this
// frame draws. The transform is copied onto this thread's guest stack, below
// the caller's frame; every register is restored.
//
// With `f2 meter diag` on it also writes one 'F' record per frame while the
// dot exists, smoothing on or off: where the dot is drawn this frame (the
// sample applied, the game's update just drained, or unchanged) next to where
// it really is now (PingPong from the last step). tools/meter_stats.py reads
// them.
inline void OnDrain(PPCContext& ctx, uint8_t* base, uint32_t index) {
  Shared& s = State();
  const bool live = s.samples.Live();
  const bool diag = Diag().On();
  if (index != (live ? s.samples.Channel() : kDotChannel)) return;
  if (!live && !diag) return;
  const uint32_t em = live ? s.samples.Owner() : s.dot_em.load(std::memory_order_relaxed);
  if (em == 0) return;
  const uint32_t pip = em + 12;
  const uint32_t live_handle = REX_LOAD_U32(pip + 20);
  if (live) {
    s.drains.fetch_add(1, std::memory_order_relaxed);
    if (diag) s.drain_tid.store(ThreadId(), std::memory_order_relaxed);
  }
  const bool smooth = SmoothOn();
  // The blend the renderer drew this dot with on the last frame (+88, before
  // this frame's updates reset it), for the 'F' record.
  float last_blend = -2.0f;
  if (diag && live_handle != 0xFFFFFFFFu) {
    if (const uint32_t ro = RenderObject(base, live_handle)) last_blend = BitsFloat(REX_LOAD_U32(ro + kObjBlend));
  }
  char skip = '-';
  bool applied = false;
  int sample = -1;
  float sample_pos = 0.0f;
  if (!smooth) {
    skip = 'o';
  } else if (!live) {
    skip = 'n';
  } else {
    // The GUI thread invalidates on a judgement or a new/removed render
    // object, but this frame may have read the table just before. So check
    // the guest state too: the same handle at pip+20, and the meter still
    // active (pip bytes 0 or 1, which the step checks before it draws).
    const bool active = REX_LOAD_U8(pip + 0) != 0 || REX_LOAD_U8(pip + 1) != 0;
    uint8_t xform[kXformBytes];
    uint32_t handle = 0;
    if (!active || live_handle != s.samples.Handle()) {
      skip = 'g';
      s.smooth_skip_gone.fetch_add(1, std::memory_order_relaxed);
    } else {
      switch (s.samples.Read(NowUs(), xform, handle, sample, &sample_pos)) {
        case SampleTable::ReadResult::kOk:
          if (handle != REX_LOAD_U32(pip + 20)) {  // the table changed since the check above
            skip = 'g';
            s.smooth_skip_gone.fetch_add(1, std::memory_order_relaxed);
          } else {
            applied = true;
          }
          break;
        case SampleTable::ReadResult::kAge:
          skip = 'a';
          s.smooth_skip_age.fetch_add(1, std::memory_order_relaxed);
          break;
        case SampleTable::ReadResult::kTorn:
          skip = 't';
          s.smooth_skip_torn.fetch_add(1, std::memory_order_relaxed);
          break;
        default:
          skip = 'n';
          break;
      }
    }
    if (applied) {
      const PPCContext saved = ctx;
      constexpr uint32_t kFrame = 1024;  // our frame: back chain, then the transform at +128
      const uint32_t sp = (ctx.r1.u32 - kFrame) & ~0xFu;
      const uint32_t obj = sp + 128;
      static_assert(128 + kXformBytes + 16 <= kFrame);
      REX_STORE_U32(sp, ctx.r1.u32);
      std::memcpy(REX_RAW_ADDR(obj), xform, kXformBytes);
      // Twice: the render object draws blended between its previous and
      // current transform (see RenderObject above). On a frame that also
      // drained the game's own update, one apply leaves previous = the game's
      // position, and the frame's render time (taken before the drain) gives a
      // blend of 0, so the game's older position was drawn on those frames and
      // the sample on the others: two dots, 30 times a second (run 9).
      //
      // The second apply must carry a later time than the first, or the
      // object doesn't move current to previous: the game's clock only ticks
      // once a frame, so two "now" applies in one frame share a time, and
      // previous stayed the last frame's sample (run 10: prev != cur on every
      // frame; the dot settled one frame's travel forward when a press stopped
      // the samples). So the second one goes through the same lock and update
      // with the current time plus 1 microsecond: previous = current = the
      // sample.
      ctx.r1.u64 = sp;
      ctx.r3.u64 = handle;
      ctx.r4.u64 = obj;
      ctx.r5.u64 = 0;
      __imp__ProcessAndProcessAndProcess640_82261A80(ctx, base);
      if (const uint32_t ro = RenderObject(base, handle)) {
        uint64_t t_bits = REX_LOAD_U64(ro + kObjTimeCur);
        double t_cur = 0.0;
        std::memcpy(&t_cur, &t_bits, 8);
        if (std::isfinite(t_cur)) {
          ctx.r1.u64 = sp;
          __imp__ProcessAndProcessAndProcess313_82A492B0(ctx, base);  // lock
          ctx.r3.u64 = handle;
          ctx.r4.u64 = obj;
          ctx.f1.f64 = t_cur + 1e-6;
          __imp__ProcessAndProcessAndProcess641_821F7BD8(ctx, base);
          __imp__ProcessAndProcessAndProcess314_82A493A8(ctx, base);  // unlock
        }
      }
      ctx = saved;
      s.smooth_applies.fetch_add(1, std::memory_order_relaxed);
    }
  }
  if (!diag || live_handle == 0xFFFFFFFFu) return;

  // 'F': what this frame shows. Render thread only, so plain statics are fine.
  static uint64_t steps_seen = 0;
  const uint64_t steps_now = s.step_count.load(std::memory_order_relaxed);
  const uint32_t new_steps = static_cast<uint32_t>(steps_now - steps_seen);
  steps_seen = steps_now;
  const int64_t now = NowUs();
  Step st;
  const bool have_step = s.steps.Latest(st) && s.steps.Owner() == em;
  float shown = BitsFloat(s.last_shown_bits.load(std::memory_order_relaxed));
  char mode = 'h';
  if (applied) {
    shown = sample_pos;
    mode = 's';
  } else if (new_steps > 0 && have_step) {
    shown = st.pos;  // the game's own update, posted at that step, drained now
    mode = 'g';
  }
  s.last_shown_bits.store(FloatBits(shown), std::memory_order_relaxed);
  Rec r;
  r.kind = 'F';
  r.tid = ThreadId();
  r.t = now;
  r.flag = smooth ? 1 : 0;
  r.edge = static_cast<uint8_t>(mode);
  r.reason = static_cast<uint8_t>(skip);
  r.u = sample < 0 ? 0xFFFFFFFFu : uint32_t(sample);
  r.m0 = new_steps;
  r.m1 = live_handle;
  r.f0 = shown;
  r.f1 = have_step ? static_cast<float>(PingPong(st.pos, st.speed, double(now - st.t_us) / 1000.0)) : -1.0f;
  r.f2 = have_step ? st.pos : -1.0f;
  r.f3 = have_step ? st.speed : 0.0f;
  r.t2 = have_step ? now - st.t_us : -1;
  // The render object: the blend it drew the last frame with (read before
  // this frame's updates), and whether previous == current after them (the
  // header word and float, and the matrices at +16..272), i.e. whether the
  // blend can show anything other than current.
  r.same = 2;
  r.f4 = last_blend;
  if (const uint32_t ro = RenderObject(base, live_handle)) {
    // CopyStructure2_82815108 copies +0..8 and +16..528 of a transform, not
    // +8..16, so those bytes are skipped (run 10's "always different" was this).
    const bool head = std::memcmp(REX_RAW_ADDR(ro + kObjPrevXform), REX_RAW_ADDR(ro + kObjCurXform), 8) == 0;
    const bool mats =
        std::memcmp(REX_RAW_ADDR(ro + kObjPrevXform + 16), REX_RAW_ADDR(ro + kObjCurXform + 16), 256) == 0;
    r.same = head && mats ? 1 : 0;
  }
  Diag().Add(r);
}

// At the start of a hit test of meter `em`: stops the smooth dot (the meter
// stops once judged). The dot keeps the last sample shown, the frame nearest
// the press.
inline void StopSmooth(uint32_t em) {
  Shared& s = State();
  if (s.samples.Live() && s.samples.Owner() == em) s.samples.Invalidate();
}

// After every call of the dot step (GUI thread): when the dot's render object
// was created or removed (handle at pip+20 changed), the samples are for a
// render object that may no longer exist, so they stop. Logged as an 'H'
// record with diag on.
inline void WatchHandle(uint32_t pip, uint32_t handle_before, uint32_t handle_after) {
  if (handle_before == handle_after) return;
  Shared& s = State();
  if (s.samples.Live()) s.samples.Invalidate();
  if (Diag().On()) {
    Rec r;
    r.kind = 'H';
    r.tid = ThreadId();
    r.t = NowUs();
    r.u = pip - 12;
    r.m0 = handle_before;
    r.m1 = handle_after;
    Diag().Add(r);
  }
}

// `f2 meter`: one status line.
inline std::string StatusLine() {
  Shared& s = State();
  const int64_t now = NowUs();
  const int o = s.fix_override.load();
  const int so = s.smooth_override.load();
  std::string line = std::string("fix ") + (FixOn() ? "on" : "off") +
                     (o < 0 ? " (config)" : " (console)") + ", smooth " + (SmoothOn() ? "on" : "off") +
                     (so < 0 ? " (config)" : " (console)") + " (" + std::to_string(s.smooth_applies.load()) +
                     " frames smoothed, " + std::to_string(s.captures.load()) + " updates sampled, " +
                     std::to_string(s.capture_failed.load()) + " failed)" +
                     ", diag " + (Diag().On() ? "on" : "off") +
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
