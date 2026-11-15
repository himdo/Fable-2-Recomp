// Job / expression meter judge-at-press maths (src/gui/job_meter.h): no game,
// no clock (every time is passed in). Covers:
//   - PingPong: plain motion both ways, a bounce at each end, several periods,
//     zero speed, zero time, non-finite input;
//   - StepRing: the latest step at or before a time, the gap limit, another
//     meter's steps, a new round clearing the history, Latest;
//   - PadMask and InputEdges: press and release edges, A preferred, held
//     buttons, separate users, the age limit, one press judging one hit;
//   - Decide: off, no input, no step, a stopped dot, and a used judgement;
//   - the smooth dot's samples: the expected gap, sample times, picking the
//     nearest sample (early, late, overdue), and SampleTable's seqlock
//     (mid-write, commit, invalidate, an abandoned write);
//   - a 15 Hz simulation of the game's own stepping: the judged position is
//     where the dot was at the press, the stored one up to a step behind.
#include "src/gui/job_meter.h"

#include <cmath>
#include <cstdio>

namespace jm = fable2::jobmeter;

static int failures = 0;
#define CHECK(cond)                                              \
  do {                                                           \
    if (!(cond)) {                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++failures;                                                \
    }                                                            \
  } while (0)

static bool Near(double a, double b, double eps = 1e-4) { return std::fabs(a - b) <= eps; }

static void TestPingPong() {
  CHECK(Near(jm::PingPong(10, 0.05, 100), 15));     // forward
  CHECK(Near(jm::PingPong(10, -0.05, 100), 5));     // backward
  CHECK(Near(jm::PingPong(95, 0.1, 100), 95));      // 105 bounces back to 95
  CHECK(Near(jm::PingPong(5, -0.1, 100), 5));       // -5 bounces back to 5
  CHECK(Near(jm::PingPong(100, 0.1, 50), 95));      // leaving the top end
  CHECK(Near(jm::PingPong(0, -0.1, 50), 5));        // leaving the bottom end
  CHECK(Near(jm::PingPong(50, 0.1, 2000), 50));     // a whole period (200 units)
  CHECK(Near(jm::PingPong(50, 0.1, 1500), 0));      // 50 + 150: up, back down to 0
  CHECK(Near(jm::PingPong(42, 0.0, 1000), 42));     // stopped
  CHECK(Near(jm::PingPong(42, 0.1, 0), 42));        // no time
  CHECK(Near(jm::PingPong(42, NAN, 10), 42));       // non-finite: unchanged
  CHECK(Near(jm::PingPong(42, 0.1, INFINITY), 42));
  CHECK(std::isnan(jm::PingPong(NAN, 0.1, 10)));
  CHECK(Near(jm::PingPong(42, 0.1, 10, 50, 50), 42));  // empty range: unchanged
  // Negative time runs the path backwards.
  CHECK(Near(jm::PingPong(15, 0.05, -100), 10));
}

static void TestStepRing() {
  jm::StepRing ring;
  jm::Step st;
  CHECK(!ring.Latest(st));
  CHECK(!ring.Find(0x1000, 1000, 1'000'000, st));

  ring.Record(0x1000, 1000, 0.0f, 3.5f, 0.0525f);
  ring.Record(0x1000, 67667, 3.5f, 7.0f, 0.0525f);
  ring.Record(0x1000, 134333, 7.0f, 10.5f, 0.0525f);
  CHECK(ring.Find(0x1000, 100000, 200000, st));  // between steps 2 and 3
  CHECK(st.t_us == 67667 && Near(st.pos, 7.0));
  CHECK(ring.Find(0x1000, 134333, 200000, st));  // exactly at a step
  CHECK(st.t_us == 134333);
  CHECK(!ring.Find(0x1000, 500, 200000, st));     // before every step
  CHECK(!ring.Find(0x1000, 400000, 200000, st));  // last step too long before
  CHECK(!ring.Find(0x2000, 100000, 200000, st));  // another meter
  CHECK(ring.Latest(st) && st.t_us == 134333 && Near(st.speed, 0.0525));

  // A start that isn't where the last step ended is a new round.
  ring.Record(0x1000, 900000, 100.0f, 96.5f, -0.0525f);
  CHECK(!ring.Find(0x1000, 140000, 200000, st));
  CHECK(ring.Find(0x1000, 950000, 200000, st) && Near(st.pos, 96.5) && st.speed < 0);

  // A new owner clears too.
  ring.Record(0x3000, 1000000, 50.0f, 52.0f, 0.03f);
  CHECK(!ring.Find(0x1000, 1000000, 200000, st));
  CHECK(ring.Find(0x3000, 1000000, 200000, st));

  // More steps than slots: the newest are kept.
  jm::StepRing full;
  float p = 0.0f;
  for (int i = 0; i < 20; ++i) {
    full.Record(0x1000, 1000 + i * 1000, p, p + 1.0f, 0.001f);
    p += 1.0f;
  }
  CHECK(full.Find(0x1000, 20000, 200000, st) && st.t_us == 20000 && Near(st.pos, 20.0));
  CHECK(!full.Find(0x1000, 5000, 200000, st));  // overwritten
}

static void TestInputEdges() {
  CHECK(jm::PadMask(0x1000, 0, 0) == 0x1000);
  CHECK(jm::PadMask(0, 31, 0) == jm::kLeftTriggerBit);
  CHECK(jm::PadMask(0, 30, 255) == jm::kRightTriggerBit);  // 30 is not past the threshold

  jm::InputEdges e;
  CHECK(e.Peek(jm::Edge::kPress, 1000, 250000) == 0);
  CHECK(e.Observe(0, 0x1000, 1000) == 0);  // A down
  CHECK(e.Observe(0, 0x1000, 2000) == 0x1000);  // still down: no new edge
  CHECK(e.Peek(jm::Edge::kPress, 3000, 250000) == 1000);
  CHECK(e.Peek(jm::Edge::kRelease, 3000, 250000) == 0);
  CHECK(e.Peek(jm::Edge::kPress, 300000, 250000) == 0);  // too old

  // One press judges one hit.
  CHECK(e.Take(jm::Edge::kPress, 3000, 250000) == 1000);
  CHECK(e.Take(jm::Edge::kPress, 4000, 250000) == 0);

  // A wins over a later D-pad press; another button is the fallback.
  e.Observe(0, 0x0000, 10000);
  e.Observe(0, 0x1000, 20000);  // A
  e.Observe(0, 0x1001, 30000);  // D-pad up as well
  CHECK(e.Peek(jm::Edge::kPress, 40000, 250000) == 20000);
  CHECK(e.Take(jm::Edge::kPress, 40000, 250000) == 20000);
  // The later D-pad press is a new press of its own; once taken, it's gone.
  CHECK(e.Peek(jm::Edge::kPress, 40000, 250000) == 30000);
  CHECK(e.Take(jm::Edge::kPress, 40000, 250000) == 30000);
  CHECK(e.Peek(jm::Edge::kPress, 40000, 250000) == 0);
  e.Observe(0, 0x1003, 50000);  // D-pad down: not A
  CHECK(e.Peek(jm::Edge::kPress, 60000, 250000) == 50000);

  // Releases, e.g. letting go of a held expression.
  e.Observe(0, 0x0000, 70000);
  CHECK(e.Peek(jm::Edge::kRelease, 80000, 250000) == 70000);
  CHECK(e.Take(jm::Edge::kRelease, 80000, 250000) == 70000);
  CHECK(e.Take(jm::Edge::kRelease, 80000, 250000) == 0);

  // Users are tracked separately: user 1 holding A is not an edge for user 0.
  jm::InputEdges u;
  u.Observe(1, 0x1000, 1000);
  u.Take(jm::Edge::kPress, 1000, 250000);
  u.Observe(0, 0x0000, 2000);
  u.Observe(1, 0x1000, 3000);
  CHECK(u.Peek(jm::Edge::kPress, 4000, 250000) == 0);
  // A future edge (the poll's clock ahead of the judge's) isn't used.
  u.Observe(0, 0x2000, 9000);
  CHECK(u.Peek(jm::Edge::kPress, 5000, 250000) == 0);
}

static void TestDecide() {
  jm::StepRing ring;
  ring.Record(0x1000, 100000, 20.0f, 23.5f, 0.0525f);
  ring.Record(0x1000, 166667, 23.5f, 27.0f, 0.0525f);

  {
    jm::InputEdges e;
    e.Observe(0, 0x1000, 200000);
    const jm::Judgement j = jm::Decide(false, ring, e, 0x1000, 27.0f, jm::Edge::kPress, 210000);
    CHECK(j.reason == jm::Reason::kOff && j.pos == 27.0f);
    CHECK(e.Peek(jm::Edge::kPress, 210000, 250000) == 200000);  // not taken
  }
  {
    jm::InputEdges e;
    const jm::Judgement j = jm::Decide(true, ring, e, 0x1000, 27.0f, jm::Edge::kPress, 210000);
    CHECK(j.reason == jm::Reason::kNoInput && j.pos == 27.0f);
  }
  {
    jm::InputEdges e;
    e.Observe(0, 0x1000, 50000);  // before every step
    const jm::Judgement j = jm::Decide(true, ring, e, 0x1000, 27.0f, jm::Edge::kPress, 210000);
    CHECK(j.reason == jm::Reason::kNoStep && j.pos == 27.0f);
  }
  {
    jm::StepRing stopped;
    stopped.Record(0x1000, 100000, 20.0f, 20.5f, 0.0f);
    jm::InputEdges e;
    e.Observe(0, 0x1000, 120000);
    const jm::Judgement j = jm::Decide(true, stopped, e, 0x1000, 20.5f, jm::Edge::kPress, 130000);
    CHECK(j.reason == jm::Reason::kStopped && j.pos == 20.5f);
  }
  {
    jm::InputEdges e;
    e.Observe(0, 0x1000, 200000);  // 33.3 ms after the last step
    const jm::Judgement j = jm::Decide(true, ring, e, 0x1000, 27.0f, jm::Edge::kPress, 230000);
    CHECK(j.reason == jm::Reason::kUsed);
    CHECK(Near(j.pos, 27.0 + 0.0525 * 33.333, 1e-3));
    CHECK(j.press_us == 200000 && j.step.t_us == 166667);
    // The press is taken: a second hit test doesn't reuse it.
    const jm::Judgement again = jm::Decide(true, ring, e, 0x1000, j.pos, jm::Edge::kPress, 240000);
    CHECK(again.reason == jm::Reason::kNoInput && again.pos == j.pos);
  }
  {
    // A press between two steps, judged after the later one: carried forward
    // from the earlier step, so the judged position is behind the stored one.
    jm::InputEdges e;
    e.Observe(0, 0x1000, 140000);
    const jm::Judgement j = jm::Decide(true, ring, e, 0x1000, 27.0f, jm::Edge::kPress, 180000);
    CHECK(j.reason == jm::Reason::kUsed && j.step.t_us == 100000);
    CHECK(Near(j.pos, 23.5 + 0.0525 * 40.0, 1e-3));
  }
  {
    // After a used judgement the hit test clears the history, so the second
    // check of the same round (on the release) keeps the judged position.
    jm::StepRing round;
    round.Record(0x1000, 100000, 20.0f, 23.5f, 0.0525f);
    jm::InputEdges e;
    e.Observe(0, 0x1000, 140000);
    const jm::Judgement first = jm::Decide(true, round, e, 0x1000, 23.5f, jm::Edge::kPress, 141000);
    CHECK(first.reason == jm::Reason::kUsed);
    round.Clear();
    e.Observe(0, 0x0000, 280000);
    const jm::Judgement second = jm::Decide(true, round, e, 0x1000, first.pos, jm::Edge::kRelease, 290000);
    CHECK(second.reason == jm::Reason::kNoStep && second.pos == first.pos);
  }
  {
    // A held expression is judged on the release, not the press that started it.
    jm::InputEdges e;
    e.Observe(0, 0x1000, 150000);
    e.Observe(0, 0x0000, 200000);
    const jm::Judgement j = jm::Decide(true, ring, e, 0x1000, 27.0f, jm::Edge::kRelease, 210000);
    CHECK(j.reason == jm::Reason::kUsed && j.press_us == 200000);
  }
}

static void TestSmoothSamples() {
  // The expected gap is the game's dt, within limits.
  CHECK(jm::SmoothGapUs(33.3) == 33300);
  CHECK(jm::SmoothGapUs(1.0) == jm::kSmoothMinGapUs);
  CHECK(jm::SmoothGapUs(500.0) == jm::kSmoothMaxGapUs);
  CHECK(jm::SmoothGapUs(NAN) == jm::kSmoothMaxGapUs);
  // Sample times span the gap; the last is the next update.
  CHECK(Near(jm::SampleDtMs(0, 33333), 0.0));
  CHECK(Near(jm::SampleDtMs(4, 33333), 16.6665));
  CHECK(Near(jm::SampleDtMs(jm::kSmoothIntervals, 33333), 33.333));
  // Picking the nearest sample.
  const int64_t gap = 32000;  // 4 ms per interval
  CHECK(jm::PickSample(-1, gap) == -1);  // before the step
  CHECK(jm::PickSample(0, gap) == 0);
  CHECK(jm::PickSample(1999, gap) == 0);
  CHECK(jm::PickSample(2000, gap) == 1);
  CHECK(jm::PickSample(16000, gap) == 4);
  CHECK(jm::PickSample(31000, gap) == 8);
  CHECK(jm::PickSample(40000, gap) == 8);   // update a little late: hold at the end
  CHECK(jm::PickSample(gap + jm::kSmoothMaxLateUs + 1, gap) == -1);  // overdue: stop
  CHECK(jm::PickSample(1000, 0) == -1);
  // Near an end the samples bounce like the game's dot (99 + 0.12 * 25 = 102 -> 98).
  CHECK(Near(jm::PingPong(99.0, 0.12, jm::SampleDtMs(jm::kSmoothIntervals, 25000)), 98.0, 1e-3));
}

static void TestSampleTable() {
  static jm::SampleTable table;  // ~5 KB
  uint8_t blob[jm::kXformBytes];
  uint8_t out[jm::kXformBytes];
  uint32_t handle = 0;
  int index = 0;
  CHECK(!table.Live());
  CHECK(table.Read(1000, out, handle, index) == jm::SampleTable::ReadResult::kEmpty);

  table.Begin();
  for (size_t i = 0; i < jm::kSmoothSamples; ++i) {
    std::memset(blob, int(0x10 + i), sizeof(blob));
    table.Put(i, blob, 40.0f + float(i));
  }
  CHECK(table.Read(1000, out, handle, index) == jm::SampleTable::ReadResult::kTorn);  // mid-write
  table.Commit(0x1000, 0x2A, 1, 100000, 32000);
  CHECK(table.Live() && table.Owner() == 0x1000 && table.Channel() == 1);

  float shown = 0.0f;
  CHECK(table.Read(116000, out, handle, index, &shown) == jm::SampleTable::ReadResult::kOk);
  CHECK(index == 4 && handle == 0x2A && out[0] == 0x14 && out[jm::kXformBytes - 1] == 0x14);
  CHECK(shown == 44.0f);  // the position stored with sample 4
  CHECK(table.Read(100000, out, handle, index) == jm::SampleTable::ReadResult::kOk && out[5] == 0x10);
  CHECK(table.Read(99000, out, handle, index) == jm::SampleTable::ReadResult::kAge);
  CHECK(table.Read(200000, out, handle, index) == jm::SampleTable::ReadResult::kAge);

  // A judgement or a stop invalidates; invalidating twice is harmless.
  table.Invalidate();
  CHECK(!table.Live());
  CHECK(table.Read(116000, out, handle, index) == jm::SampleTable::ReadResult::kEmpty);
  table.Invalidate();
  CHECK(table.Read(116000, out, handle, index) == jm::SampleTable::ReadResult::kEmpty);
  // An abandoned write (Begin, then Invalidate) leaves it readable as empty, not torn.
  table.Begin();
  table.Invalidate();
  CHECK(table.Read(116000, out, handle, index) == jm::SampleTable::ReadResult::kEmpty);
}

// The game's own step (sub_822AC9E0): pos += speed * dt, clamp to the ends and
// reverse.
static void GameStep(float& pos, float& speed, float dt_ms) {
  pos = std::fma(speed, dt_ms, pos);
  if (pos > 100.0f) speed = -speed, pos = 100.0f;
  else if (pos < 0.0f) speed = -speed, pos = 0.0f;
}

static void TestFifteenHzSimulation() {
  // Level 5, x15: 0.1275 units/ms, 8.5 units a 15 Hz step.
  float pos = 0.0f, speed = 0.1275f;
  jm::StepRing ring;
  const int64_t tick = 66667;
  int64_t t = 1000;
  double worst_stored = 0.0, worst_judged = 0.0;
  for (int i = 0; i < 40; ++i) {
    const float before = pos;
    GameStep(pos, speed, tick / 1000.0f);
    t += tick;
    ring.Record(0x1000, t, before, pos, speed);
    // A press 40 ms into the next update, judged when that update arrives.
    const int64_t press = t + 40000;
    float truth_pos = pos, truth_speed = speed;
    GameStep(truth_pos, truth_speed, 40.0f);  // where the dot is at the press
    jm::InputEdges e;
    e.Observe(0, 0x1000, press);
    const jm::Judgement j = jm::Decide(true, ring, e, 0x1000, pos, jm::Edge::kPress, t + tick);
    CHECK(j.reason == jm::Reason::kUsed);
    // The game clamps at the ends, losing the overshoot; PingPong reflects it.
    // Away from the ends the two agree exactly.
    if (truth_pos > 1.0f && truth_pos < 99.0f && pos > 1.0f && pos < 99.0f) {
      worst_judged = std::fmax(worst_judged, std::fabs(j.pos - truth_pos));
      worst_stored = std::fmax(worst_stored, std::fabs(pos - truth_pos));
    }
  }
  CHECK(worst_judged < 1e-3);
  CHECK(worst_stored > 5.0);  // the stored position is 40 ms (5.1 units) behind
  std::printf("15 Hz at 0.1275/ms: stored position off by up to %.2f, judged by %.5f\n", worst_stored,
              worst_judged);
}

int main() {
  TestPingPong();
  TestStepRing();
  TestInputEdges();
  TestDecide();
  TestSmoothSamples();
  TestSampleTable();
  TestFifteenHzSimulation();
  if (failures) {
    std::printf("%d failure(s)\n", failures);
    return 1;
  }
  std::printf("job meter tests passed\n");
  return 0;
}
