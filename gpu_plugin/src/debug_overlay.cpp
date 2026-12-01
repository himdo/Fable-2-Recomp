// ReGPU's F3 debug overlay (see debug_overlay.h).
#include "debug_overlay.h"

#include <windows.h>
#include <chrono>
#include <cstdint>
#include <cstdio>

#include <rex/perf/counter.h>

namespace fable2::gpuplugin
{
namespace
{
// Half-second rolling average of the guest frame interval, the same window the
// SDK's GuestFrameMeter uses (xenos plugin records it in the command processor).
class FrameMeter
{
public:
  int64_t Record(std::chrono::steady_clock::time_point now)
  {
    if (!started_)
    {
      started_ = true;
      start_ = now;
      return 0;
    }
    ++intervals_;
    auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(now - start_).count();
    if (elapsed >= 500000)
    {
      mean_us_ = elapsed / intervals_;
      intervals_ = 0;
      start_ = now;
    }
    return mean_us_;
  }

private:
  bool started_ = false;
  std::chrono::steady_clock::time_point start_{};
  int64_t intervals_ = 0;
  int64_t mean_us_ = 0;
};

FrameMeter s_frameMeter;
bool s_enabled = false;   // F3 toggle state
bool s_lastF3Down = false;  // rising-edge state
}  // namespace

void OnFrameDone(uint64_t /* frame */)
{
  const int64_t mean_us = s_frameMeter.Record(std::chrono::steady_clock::now());
  // The SDK's command processor records the same counters the F3 overlay reads;
  // do it here so the readout works on the ReGPU build too. ResetFrameCounters()
  // snapshots them (kFrameTimeUs is an accumulator, not a gauge).
  rex::perf::SetCounter(rex::perf::CounterId::kFrameTimeUs, mean_us);
  rex::perf::SetCounter(rex::perf::CounterId::kFps, mean_us > 0 ? 1000000 / mean_us : 0);
  rex::perf::ResetFrameCounters();
}

bool OverlayLines(std::vector<std::string>& lines)
{
  // Toggle only while the game window is focused (same gate F12 uses); the key
  // state is tracked regardless, so a press that ends in the background can't
  // leave the toggle stuck.
  const bool down = (GetAsyncKeyState(VK_F3) & 0x8000) != 0;
  DWORD pid = 0;
  GetWindowThreadProcessId(GetForegroundWindow(), &pid);
  const bool foreground = pid == GetCurrentProcessId();
  if (down && !s_lastF3Down && foreground)
    s_enabled = !s_enabled;
  s_lastF3Down = down;
  if (!s_enabled)
    return false;

  const int64_t ft_us = rex::perf::GetSnapshotCounter(rex::perf::CounterId::kFrameTimeUs);
  char line[256];
  if (ft_us > 0)
  {
    std::snprintf(line, sizeof(line), "Guest: %.1f FPS (%.2f ms)", 1000000.0 / double(ft_us),
                  double(ft_us) / 1000.0);
  }
  else
  {
    std::snprintf(line, sizeof(line), "Guest: (waiting for the first frame)");
  }
  lines.push_back(line);
  return true;
}
}  // namespace fable2::gpuplugin
