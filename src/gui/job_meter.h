// Job / expression meter: judge a press where the dot was at the moment of the
// press, not where the last meter update left it.
//
// One native meter object (EM) serves blacksmithing, woodcutting and held
// expressions. Its dot moves in steps: each GUI update, sub_822AC9E0 does
// pos += speed * dt (pos 0..100 at EM+16, speed in units per real millisecond
// at EM+20) and reverses at the ends. Nothing moves it between updates, and the
// hit test sub_824F1F00 compares the STORED position with the green zone. So a
// press is judged against a position up to one update old (about 67 ms at the
// 15 Hz the GUI appears to run at), which is most of a narrow zone at high
// multipliers.
//
// The fix, applied by the hotfunc wrappers in src/core/hotfunc/gui/:
//   - the pad read records when the input last changed (InputEdges);
//   - the dot step records each step's time, position and speed (StepRing);
//   - the hit test works out the position at the press time from the last step
//     at or before it (PingPong, the game's own linear ping-pong), writes it to
//     EM+16 and lets the original compare it with the zone. The zone, the
//     speeds and the results stay the game's own: only the time the position
//     is taken at changes.
//
// Std-only so tests/native/test_job_meter.cpp can test it; the guest/host glue
// lives in job_meter_host.h.
#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace fable2::jobmeter {

// Microseconds on a steady clock, starting at 1 (0 means "never").
inline int64_t NowUs() {
  using namespace std::chrono;
  static const steady_clock::time_point epoch = steady_clock::now();
  const int64_t us = duration_cast<microseconds>(steady_clock::now() - epoch).count();
  return us > 0 ? us : 1;
}

// The meter's range (the bounds sub_822AC9E0 reverses at).
inline constexpr double kLo = 0.0;
inline constexpr double kHi = 100.0;

// A press older than this when the hit test runs is not the press being
// judged; the game's own result is kept. Covers the input poll, the GUI's
// event delivery and one or two 15 Hz updates.
inline constexpr int64_t kMaxPressAgeUs = 250'000;
// Furthest the position is carried forward from a recorded step. Beyond it the
// meter was not moving steadily (paused, just started), so the game's own
// result is kept.
inline constexpr int64_t kMaxStepGapUs = 200'000;

// Where a dot at `pos` moving at `speed` units/ms is after `dt_ms`, bouncing
// between lo and hi: the game's linear ping-pong without its per-update steps.
// Non-finite input, or an empty range, returns pos unchanged.
inline double PingPong(double pos, double speed, double dt_ms, double lo = kLo, double hi = kHi) {
  const double range = hi - lo;
  if (!std::isfinite(pos) || !std::isfinite(speed) || !std::isfinite(dt_ms) || !(range > 0.0))
    return pos;
  const double period = 2.0 * range;
  double x = std::fmod((pos - lo) + speed * dt_ms, period);
  if (x < 0.0) x += period;
  if (x > range) x = period - x;  // the return leg
  return lo + x;
}

inline uint32_t FloatBits(float f) {
  uint32_t b = 0;
  std::memcpy(&b, &f, 4);
  return b;
}
inline float BitsFloat(uint32_t b) {
  float f = 0.0f;
  std::memcpy(&f, &b, 4);
  return f;
}

struct Step {
  int64_t t_us = 0;  // host time of the step (NowUs)
  float pos = 0.0f;  // position the step left
  float speed = 0.0f;
};

// The last few steps of the meter's dot. Written by the thread that runs the
// GUI update; read by the hit test (possibly another thread), so each slot is
// published seqlock-style: time cleared, data, then time.
class StepRing {
 public:
  static constexpr size_t kSize = 8;

  // One step of meter `owner` (the EM address) from `before` to `after`. A new
  // owner, or a start that isn't where the last step ended (a new round set
  // the position), clears the history first.
  void Record(uint32_t owner, int64_t t_us, float before, float after, float speed) {
    const bool same_owner = owner_.load(std::memory_order_relaxed) == owner;
    const bool continues = same_owner && count_.load(std::memory_order_relaxed) > 0 &&
                           last_after_.load(std::memory_order_relaxed) == FloatBits(before);
    if (!continues) {
      Clear();
      owner_.store(owner, std::memory_order_relaxed);
    }
    const uint32_t i = next_.load(std::memory_order_relaxed);
    Slot& s = slots_[i % kSize];
    s.t.store(0, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    s.data.store((uint64_t(FloatBits(after)) << 32) | FloatBits(speed), std::memory_order_relaxed);
    s.t.store(t_us, std::memory_order_release);
    next_.store(i + 1, std::memory_order_relaxed);
    const uint32_t c = count_.load(std::memory_order_relaxed);
    if (c < kSize) count_.store(c + 1, std::memory_order_relaxed);
    last_after_.store(FloatBits(after), std::memory_order_relaxed);
  }

  void Clear() {
    for (Slot& s : slots_) s.t.store(0, std::memory_order_relaxed);
    count_.store(0, std::memory_order_relaxed);
  }

  // The latest step of `owner` at or before `at_us`, if it is no more than
  // `max_gap_us` before it.
  bool Find(uint32_t owner, int64_t at_us, int64_t max_gap_us, Step& out) const {
    if (owner_.load(std::memory_order_relaxed) != owner) return false;
    bool found = false;
    for (const Slot& s : slots_) {
      const int64_t t = s.t.load(std::memory_order_acquire);
      if (t == 0 || t > at_us) continue;
      const uint64_t d = s.data.load(std::memory_order_relaxed);
      std::atomic_thread_fence(std::memory_order_acquire);
      if (s.t.load(std::memory_order_relaxed) != t) continue;  // rewritten while read
      if (found && t <= out.t_us) continue;
      out.t_us = t;
      out.pos = BitsFloat(uint32_t(d >> 32));
      out.speed = BitsFloat(uint32_t(d));
      found = true;
    }
    return found && at_us - out.t_us <= max_gap_us;
  }

  // The meter (EM address) the history belongs to, or 0.
  uint32_t Owner() const { return owner_.load(std::memory_order_relaxed); }

  // The newest step, whatever its owner (status and diagnostics).
  bool Latest(Step& out) const {
    if (count_.load(std::memory_order_relaxed) == 0) return false;
    return Find(owner_.load(std::memory_order_relaxed), INT64_MAX, INT64_MAX, out);
  }

 private:
  struct Slot {
    std::atomic<int64_t> t{0};
    std::atomic<uint64_t> data{0};
  };
  std::array<Slot, kSize> slots_{};
  std::atomic<uint32_t> owner_{0};
  std::atomic<uint32_t> next_{0};
  std::atomic<uint32_t> count_{0};
  std::atomic<uint32_t> last_after_{0};
};

// The guest pad state as one mask: the 16 digital buttons (XINPUT wButtons),
// plus bit 16 / 17 for the left / right trigger past XInput's threshold.
inline constexpr uint32_t kButtonA = 0x1000;
inline constexpr uint32_t kLeftTriggerBit = 1u << 16;
inline constexpr uint32_t kRightTriggerBit = 1u << 17;
inline constexpr uint8_t kTriggerThreshold = 30;  // XINPUT_GAMEPAD_TRIGGER_THRESHOLD

inline uint32_t PadMask(uint16_t buttons, uint8_t left_trigger, uint8_t right_trigger) {
  uint32_t m = buttons;
  if (left_trigger > kTriggerThreshold) m |= kLeftTriggerBit;
  if (right_trigger > kTriggerThreshold) m |= kRightTriggerBit;
  return m;
}

enum class Edge { kPress, kRelease };

// When the game's input last changed, as the game's own pad read sees it (the
// merged keyboard, controller and remote state). Jobs are judged on a press,
// held expressions on a release. A-button edges are preferred, since jobs use
// A; any other button or trigger edge is the fallback, because which button an
// expression is held with depends on the expression.
class InputEdges {
 public:
  // One pad read of guest user `user` (0..3). Returns that user's previous mask.
  uint32_t Observe(uint32_t user, uint32_t mask, int64_t now_us) {
    std::atomic<uint32_t>& prev = prev_[user & 3];
    const uint32_t before = prev.exchange(mask, std::memory_order_relaxed);
    const uint32_t down = mask & ~before;
    const uint32_t up = before & ~mask;
    if (down) {
      any_press_.store(now_us, std::memory_order_relaxed);
      if (down & kButtonA) a_press_.store(now_us, std::memory_order_relaxed);
    }
    if (up) {
      any_release_.store(now_us, std::memory_order_relaxed);
      if (up & kButtonA) a_release_.store(now_us, std::memory_order_relaxed);
    }
    return before;
  }

  // The time of the latest edge of `kind` no older than `max_age_us` and not
  // taken before, or 0. Taking it means one press judges one hit.
  int64_t Take(Edge kind, int64_t now_us, int64_t max_age_us) {
    const int64_t t = Peek(kind, now_us, max_age_us);
    if (t != 0) Consumed(kind).store(t, std::memory_order_relaxed);
    return t;
  }

  int64_t Peek(Edge kind, int64_t now_us, int64_t max_age_us) const {
    const int64_t used = Consumed(kind).load(std::memory_order_relaxed);
    auto fresh = [&](int64_t t) { return t != 0 && t > used && t <= now_us && now_us - t <= max_age_us; };
    const int64_t a = (kind == Edge::kPress ? a_press_ : a_release_).load(std::memory_order_relaxed);
    if (fresh(a)) return a;
    const int64_t any = (kind == Edge::kPress ? any_press_ : any_release_).load(std::memory_order_relaxed);
    return fresh(any) ? any : 0;
  }

  // Latest edge times, whether taken or not (diagnostics).
  int64_t LastPress() const { return any_press_.load(std::memory_order_relaxed); }
  int64_t LastRelease() const { return any_release_.load(std::memory_order_relaxed); }

 private:
  std::atomic<int64_t>& Consumed(Edge kind) { return kind == Edge::kPress ? used_press_ : used_release_; }
  const std::atomic<int64_t>& Consumed(Edge kind) const {
    return kind == Edge::kPress ? used_press_ : used_release_;
  }

  std::array<std::atomic<uint32_t>, 4> prev_{};
  std::atomic<int64_t> a_press_{0}, a_release_{0}, any_press_{0}, any_release_{0};
  std::atomic<int64_t> used_press_{0}, used_release_{0};
};

// --- Smooth dot ------------------------------------------------------------------------------
//
// The game moves and draws the dot only on its GUI update (15 a second, 30
// with high_tick_rate) while the renderer may draw 60 frames a second. The
// GUI thread posts each redraw as a command (the dot's transform) on its
// render channel; the render thread applies the channels once a frame, then
// draws. So between updates the dot stands still.
//
// The smooth dot keeps the drawing code on the GUI thread, where the game
// runs it: right after each real step, the step wrapper has the game build the
// dot's transform at kSmoothIntervals + 1 positions across the next update
// (PingPong from the step, the same maths the judging uses), and keeps the
// transforms here. On every render frame, right after the GUI channel is
// applied, the render thread applies the transform for "now" through the
// game's own direct path. Only the picture changes.

// Intervals per update: 8 gives 0.5-unit steps at level 5, x15, 30 Hz.
inline constexpr size_t kSmoothIntervals = 8;
inline constexpr size_t kSmoothSamples = kSmoothIntervals + 1;
// The dot's transform object as the step passes it to sub_82261A80: a 16-byte
// header (vtable, flags) and the 521-byte payload CopyStructure_82400600
// copies, rounded up to 16.
inline constexpr size_t kXformBytes = 544;
// The expected time to the next update is the game's own dt for this one,
// within these limits.
inline constexpr int64_t kSmoothMinGapUs = 10'000;
inline constexpr int64_t kSmoothMaxGapUs = 100'000;
// Stop applying samples once the last update is this much later than expected
// (the meter stopped, the game paused): the dot then holds where it was.
inline constexpr int64_t kSmoothMaxLateUs = 50'000;

inline int64_t SmoothGapUs(double game_dt_ms) {
  if (!std::isfinite(game_dt_ms)) return kSmoothMaxGapUs;
  const int64_t us = static_cast<int64_t>(game_dt_ms * 1000.0);
  return us < kSmoothMinGapUs ? kSmoothMinGapUs : (us > kSmoothMaxGapUs ? kSmoothMaxGapUs : us);
}

// Milliseconds after the step that sample `i` shows.
inline double SampleDtMs(size_t i, int64_t gap_us) {
  return double(gap_us) * double(i) / double(kSmoothIntervals) / 1000.0;
}

// The sample to show `age_us` after the step, or -1 when none should be shown
// (before the step, or the next update is overdue).
inline int PickSample(int64_t age_us, int64_t gap_us) {
  if (age_us < 0 || gap_us <= 0 || age_us > gap_us + kSmoothMaxLateUs) return -1;
  if (age_us >= gap_us) return int(kSmoothIntervals);
  return int((age_us * int64_t(kSmoothIntervals) + gap_us / 2) / gap_us);  // nearest
}

// The transforms of the last update, written by the GUI thread, read by the
// render thread. Seqlock: odd while written; a reader keeps a copy only if
// the sequence was even and unchanged across it. Stored in atomics so the
// overlapping read is not a data race.
class SampleTable {
 public:
  static constexpr size_t kWords = kXformBytes / 8;
  static_assert(kXformBytes % 8 == 0);

  // Writer (one thread). Begin, Put each sample in turn, then Commit or
  // Invalidate.
  void Begin() {
    seq_.store(seq_.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    count_.store(0, std::memory_order_relaxed);
  }
  // Sample i: the transform bytes and the dot position they show.
  void Put(size_t i, const uint8_t* bytes, float pos) {
    if (i >= kSmoothSamples) return;
    pos_[i].store(FloatBits(pos), std::memory_order_relaxed);
    for (size_t w = 0; w < kWords; ++w) {
      uint64_t v = 0;
      std::memcpy(&v, bytes + w * 8, 8);
      data_[i][w].store(v, std::memory_order_relaxed);
    }
  }
  void Commit(uint32_t owner, uint32_t handle, uint32_t channel, int64_t t_us, int64_t gap_us) {
    owner_.store(owner, std::memory_order_relaxed);
    handle_.store(handle, std::memory_order_relaxed);
    channel_.store(channel, std::memory_order_relaxed);
    t_.store(t_us, std::memory_order_relaxed);
    gap_.store(gap_us, std::memory_order_relaxed);
    count_.store(uint32_t(kSmoothSamples), std::memory_order_relaxed);
    End();
  }
  // No samples until the next Commit. Safe whether or not Begin was called.
  void Invalidate() {
    if ((seq_.load(std::memory_order_relaxed) & 1) == 0) Begin();
    count_.store(0, std::memory_order_relaxed);
    End();
  }

  bool Live() const { return count_.load(std::memory_order_relaxed) != 0; }
  uint32_t Owner() const { return owner_.load(std::memory_order_relaxed); }
  uint32_t Channel() const { return channel_.load(std::memory_order_relaxed); }
  uint32_t Handle() const { return handle_.load(std::memory_order_relaxed); }

  enum class ReadResult { kOk, kEmpty, kAge, kTorn };

  // Reader: the sample for `now_us` into out (kXformBytes), with its handle
  // and (if pos is given) the dot position it shows.
  ReadResult Read(int64_t now_us, uint8_t* out, uint32_t& handle, int& index, float* pos = nullptr) const {
    const uint32_t s1 = seq_.load(std::memory_order_acquire);
    if (s1 & 1) return ReadResult::kTorn;
    if (count_.load(std::memory_order_relaxed) == 0) return ReadResult::kEmpty;
    const int64_t t = t_.load(std::memory_order_relaxed);
    const int64_t gap = gap_.load(std::memory_order_relaxed);
    index = PickSample(now_us - t, gap);
    if (index < 0) return ReadResult::kAge;
    handle = handle_.load(std::memory_order_relaxed);
    for (size_t w = 0; w < kWords; ++w) {
      const uint64_t v = data_[size_t(index)][w].load(std::memory_order_relaxed);
      std::memcpy(out + w * 8, &v, 8);
    }
    if (pos) *pos = BitsFloat(pos_[size_t(index)].load(std::memory_order_relaxed));
    std::atomic_thread_fence(std::memory_order_acquire);
    if (seq_.load(std::memory_order_relaxed) != s1) return ReadResult::kTorn;
    return ReadResult::kOk;
  }

 private:
  void End() {
    std::atomic_thread_fence(std::memory_order_release);
    seq_.store(seq_.load(std::memory_order_relaxed) + 1, std::memory_order_release);
  }

  std::atomic<uint32_t> seq_{0};
  std::atomic<uint32_t> count_{0};
  std::atomic<uint32_t> owner_{0}, handle_{0}, channel_{0};
  std::atomic<int64_t> t_{0}, gap_{0};
  std::array<std::array<std::atomic<uint64_t>, kWords>, kSmoothSamples> data_{};
  std::array<std::atomic<uint32_t>, kSmoothSamples> pos_{};
};

// Why a judgement used, or didn't use, the press time.
enum class Reason : uint8_t {
  kUsed,      // judged at the press time
  kOff,       // the fix is switched off
  kNoInput,   // no fresh press/release to judge
  kNoStep,    // no recent step at or before the press
  kStopped,   // the dot wasn't moving
};

inline const char* ReasonName(Reason r) {
  switch (r) {
    case Reason::kUsed: return "used";
    case Reason::kOff: return "off";
    case Reason::kNoInput: return "no-input";
    case Reason::kNoStep: return "no-step";
    case Reason::kStopped: return "stopped";
  }
  return "?";
}

struct Judgement {
  Reason reason = Reason::kOff;
  float pos = 0.0f;       // position to judge (the stored one unless kUsed)
  int64_t press_us = 0;   // the press/release used, or 0
  Step step;              // the step it was carried forward from
};

// The position a hit test of meter `owner` should judge, `stored` being the
// position the last update left. Takes the edge it uses.
inline Judgement Decide(bool fix_on, const StepRing& steps, InputEdges& edges, uint32_t owner,
                        float stored, Edge kind, int64_t now_us) {
  Judgement j;
  j.pos = stored;
  if (!fix_on) return j;
  const int64_t press = edges.Peek(kind, now_us, kMaxPressAgeUs);
  if (press == 0) return j.reason = Reason::kNoInput, j;
  Step st;
  if (!steps.Find(owner, press, kMaxStepGapUs, st)) return j.reason = Reason::kNoStep, j;
  if (st.speed == 0.0f || !std::isfinite(st.speed)) return j.reason = Reason::kStopped, j;
  edges.Take(kind, now_us, kMaxPressAgeUs);
  const double dt_ms = double(press - st.t_us) / 1000.0;
  j.pos = static_cast<float>(PingPong(st.pos, st.speed, dt_ms));
  j.press_us = press;
  j.step = st;
  j.reason = Reason::kUsed;
  return j;
}

}  // namespace fable2::jobmeter
