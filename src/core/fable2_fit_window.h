// fable_2 - ReXGlue Recompiled Project
//
// Fit the game to the window: render at the window's aspect ratio, so a wide
// window shows a wider view instead of a stretched or letterboxed 16:9 image.
//
// How Fable II picks its aspect ratio: the camera code (e.g.
// ProcessAndProcessAndProcess1605_821A5D80, sub_822933D8, sub_8235A7E0,
// ProcessAndProcessAndProcess1632_8322B050) checks the cached video mode's
// is_widescreen flag (0x83360158 + 12) and then loads two .rdata floats:
//   0x8209FE7C = 16/9  the projection aspect ratio (widescreen path)
//   0x8209FDF4 =  4/3  the 4:3 reference the FOV is widened from (Hor+)
// The scene is drawn into a fixed 1120x720 buffer (InitRenderSettings_8238DE58) and the
// presenter scales it to the display, so the buffer is already anamorphic.
// Pepper's Xenia "21:9 Widescreen" patch sets these two floats to 21/9 and
// 16/9; this keeps the same 4:3 ratio between them for any window shape:
//   0x8209FE7C = A, 0x8209FDF4 = A * 3/4, where A = window width / height.
// Both are data reads at runtime (lfs from .rdata), so writing guest memory
// is enough; no code patch is needed.
//
// The presenter then has to stretch the frame to the whole window instead of
// keeping the 16:9 video mode shape, so this also sets gpu.xenos.present_letterbox =
// false and gpu.xenos.present_safe_area_x/y = 100 (in memory only).
//
// The aspect is written at startup and again whenever the window is resized.
// Turn it off with `fit_game_to_window = false` in fable_2.toml. The developer
// console's `f2 widescreen` commands switch it, force an aspect and re-apply
// while the game runs (SetEnabled, SetForcedAspect, Reapply below).
//
// The HUD is moved out to the window edges by fable2_fit_window_ui.h.

#pragma once

#include <rex/hid/input_system.h>
#include <rex/kernel/title_runtime.h>
#include <rex/logging/log_category.h>
#include <rex/settings_registry.h>
#include <rex/ui/ui_system.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string_view>

#include "fable2_settings.h"
#include "fable2_fit_window_ui.h"  // also brings pubgame_cursor.h (NoteStartupAspect)

namespace fable2::fitwindow {

inline constexpr uint32_t kAspectAddress = 0x8209FE7C;    // 16/9 originally
inline constexpr uint32_t kReferenceAddress = 0x8209FDF4;  // 4/3 originally
inline constexpr float kOriginalAspect = 16.0f / 9.0f;
inline constexpr float kOriginalReference = 4.0f / 3.0f;
// The widescreen camera path is the one being retuned, so keep the aspect in
// its range: no narrower than 4:3, no wider than 4:1 (beyond 32:9).
inline constexpr float kMinAspect = 4.0f / 3.0f;
inline constexpr float kMaxAspect = 4.0f;

namespace detail {

inline std::atomic<uint32_t*> g_aspect{nullptr};
inline std::atomic<uint32_t*> g_reference{nullptr};
inline std::atomic<float> g_last_aspect{0.0f};
inline std::atomic<float> g_forced_aspect{0.0f};  // console override; 0 = follow the window
inline rex::ScopeGuard g_listening;  // removes the resize listener
// Told the new UI aspect (16/9 when the fit is off) whenever it changes; the
// console points it at the GUI bridge so live screens follow (__fitwin_A).
inline std::atomic<void (*)(float)> g_aspect_listener{nullptr};
inline void NotifyAspect(float aspect) {
  if (auto* f = g_aspect_listener.load()) f(aspect);
}

inline uint32_t ToGuestFloat(float value) {
  uint32_t bits;
  std::memcpy(&bits, &value, sizeof(bits));
  return __builtin_bswap32(bits);
}

inline float FromGuestFloat(uint32_t guest) {
  const uint32_t bits = __builtin_bswap32(guest);
  float value;
  std::memcpy(&value, &bits, sizeof(value));
  return value;
}

inline void Store(uint32_t* host, float value) {
  std::atomic_ref<uint32_t>(*host).store(ToGuestFloat(value),
                                         std::memory_order_relaxed);
}

inline void SetPresenterSetting(std::string_view name, std::string_view value) {
  if (fable2::SettingText(name) == value) return;
  // The title layer: a save from the F4 menu leaves it out of fable_2.toml.
  if (REX_SETTINGS().SetText(rex::SettingLayer::kTitle, name, value)) {
    REXSYS_INFO("[fit-window] set {} = {} so the frame fills the window", name,
                value);
  } else {
    REXSYS_WARN("[fit-window] could not set {} = {}; the frame may be "
                "letterboxed",
                name, value);
  }
}

// Puts a presenter setting back to its default (fit turned off from the console).
inline void RestorePresenterSetting(std::string_view name) {
  (void)REX_SETTINGS().Reset(name);
}

}  // namespace detail

// The aspect currently written, or 0 before the first window size is known.
inline float CurrentAspect() { return detail::g_last_aspect.load(); }

// Writes a value into the game's aspect float without changing what
// CurrentAspect reports (the 2D text hook uses it for the length of a call).
inline bool WriteGuestAspect(float aspect) {
  uint32_t* aspect_ptr = detail::g_aspect.load();
  if (!aspect_ptr) return false;
  detail::Store(aspect_ptr, aspect);
  return true;
}

// Writes the aspect for a surface of width x height pixels. Safe to call from
// any thread once Install() has succeeded; does nothing before that.
inline void ApplySize(uint32_t width, uint32_t height) {
  uint32_t* aspect_ptr = detail::g_aspect.load();
  uint32_t* reference_ptr = detail::g_reference.load();
  if (!aspect_ptr || !reference_ptr || width == 0 || height == 0) return;
  if (!fable2::Settings().fit_game_to_window.Get()) return;

  const float forced = detail::g_forced_aspect.load();
  float aspect = std::clamp(forced > 0.0f ? forced : float(width) / float(height),
                            kMinAspect, kMaxAspect);
  float reference = aspect * 0.75f;
  // A 16:9 window gets the game's own constants back bit for bit.
  if (std::fabs(aspect - kOriginalAspect) < 0.005f) {
    aspect = kOriginalAspect;
    reference = kOriginalReference;
  }
  // The pub games letterbox once the aspect moves away from this first one
  // (pubgame::NeedsBars, src/input/pubgame_cursor.h).
  pubgame::NoteStartupAspect(aspect);
  if (detail::g_last_aspect.exchange(aspect) == aspect) return;

  detail::Store(aspect_ptr, aspect);
  detail::Store(reference_ptr, reference);
  detail::NotifyAspect(aspect);
  REXSYS_INFO("[fit-window] window {}x{}: aspect {:.4f} (0x{:08X}), 4:3 "
              "reference {:.4f} (0x{:08X})",
              width, height, aspect, kAspectAddress, reference,
              kReferenceAddress);
}

inline bool WindowSize(uint32_t& width, uint32_t& height);

// Follows window resizes. Static storage, so it outlives the window.
class ResizeListener final : public rex::ui::IUIEventListener {
 public:
  void OnUIEvent(const rex::ui::UIEvent& event) override {
    if (event.GetType() != rex::ui::UIEvent::Type::kResize) return;
    // The input system learns the new size after the listeners, so read it from a task.
    REX_UI()->PostTask([] {
      uint32_t width = 0, height = 0;
      if (WindowSize(width, height)) ApplySize(width, height);
    });
  }
  void OnInputEvent(rex::InputEvent&) override {}
};

inline ResizeListener& Listener() {
  static ResizeListener listener;
  return listener;
}

// Call once, after default.xex is in guest memory and the window exists
// (Fable2App::OnTitleLaunch). Makes the page holding the two floats
// writable for the rest of the run (it is .rdata, read-only after load),
// checks they still hold the stock values, points the presenter at the whole
// window, applies the current window size and starts following resizes.
inline void Install() {
  if (!fable2::Settings().fit_game_to_window.Get()) {
    REXSYS_INFO("[fit-window] off (fit_game_to_window = false): original 16:9");
    return;
  }
  rex::kernel::GuestMemory* memory = REX_GUEST_MEMORY();
  if (!memory) {
    REXSYS_ERROR("[fit-window] no guest memory; not installed");
    return;
  }
  constexpr uint32_t kRange = kAspectAddress + sizeof(float) - kReferenceAddress;
  if (!memory->Protect(kReferenceAddress, kRange, rex::kernel::GuestProtect::kReadWrite)) {
    REXSYS_ERROR("[fit-window] could not make 0x{:08X} writable; not installed",
                 kReferenceAddress);
    return;
  }
  const auto floats = memory->GetWritableSpan(kReferenceAddress, kRange);
  if (!floats) {
    REXSYS_ERROR("[fit-window] no guest memory at 0x{:08X}; not installed",
                 kReferenceAddress);
    return;
  }

  auto* aspect_ptr =
      reinterpret_cast<uint32_t*>(floats->data() + (kAspectAddress - kReferenceAddress));
  auto* reference_ptr = reinterpret_cast<uint32_t*>(floats->data());
  const float stock_aspect = detail::FromGuestFloat(*aspect_ptr);
  const float stock_reference = detail::FromGuestFloat(*reference_ptr);
  if (stock_aspect != kOriginalAspect || stock_reference != kOriginalReference) {
    REXSYS_ERROR("[fit-window] unexpected values at 0x{:08X} ({}) and 0x{:08X} "
                 "({}); this default.xex differs, not installed",
                 kAspectAddress, stock_aspect, kReferenceAddress,
                 stock_reference);
    return;
  }
  detail::g_aspect.store(aspect_ptr);
  detail::g_reference.store(reference_ptr);

  detail::SetPresenterSetting("gpu.xenos.present_letterbox", "false");
  detail::SetPresenterSetting("gpu.xenos.present_safe_area_x", "100");
  detail::SetPresenterSetting("gpu.xenos.present_safe_area_y", "100");
  ui::Install(memory);

  rex::ui::IUISystem* ui_system = REX_UI();
  if (ui_system && ui_system->HasWindow()) {
    detail::g_listening = ui_system->AddEventListener(Listener());
    uint32_t width = 0, height = 0;
    if (WindowSize(width, height)) ApplySize(width, height);
    if (detail::g_last_aspect.load() == 0.0f) {
      REXSYS_INFO("[fit-window] window size not known yet; waiting for the "
                  "first resize");
    }
  } else {
    REXSYS_WARN("[fit-window] no window; the aspect stays 16:9");
  }
}

// Call when the title unloads (Fable2App::OnTitleUnload): the two floats go away
// with the guest memory, and the listener has to go before the UI system does.
inline void Uninstall() {
  detail::g_listening.Reset();
  detail::g_aspect.store(nullptr);
  detail::g_reference.store(nullptr);
}

// --- Console control (f2 widescreen in fable2_console.h) ---------------------

// True once the two floats are writable and checked (Install succeeded).
inline bool Installed() { return detail::g_aspect.load() != nullptr; }

// Called with the UI aspect each time it changes (16/9 when the fit is off).
inline void SetAspectListener(void (*f)(float)) { detail::g_aspect_listener.store(f); }

// The aspect the UI layout should use now: the written one, or 16/9 when off.
inline float UiAspect() {
  const float a = CurrentAspect();
  return a > 0.0f ? a : kOriginalAspect;
}

// The aspect forced from the console, or 0 when following the window.
inline float ForcedAspect() { return detail::g_forced_aspect.load(); }

// In physical pixels. The input system knows the size, the UI system does not tell it.
inline bool WindowSize(uint32_t& width, uint32_t& height) {
  rex::hid::IInputSystem* input = REX_INPUT();
  if (!input) return false;
  const rex::PointerState pointer = input->GetPointer();
  width = pointer.window_width;
  height = pointer.window_height;
  return width && height;
}

// Writes the aspect again from the window size (or the forced aspect).
inline void Reapply() {
  uint32_t width = 0, height = 0;
  if (!WindowSize(width, height)) return;
  detail::g_last_aspect.store(0.0f);
  ApplySize(width, height);
}

// 0 goes back to following the window. Clamped like the window aspect.
inline void SetForcedAspect(float aspect) {
  detail::g_forced_aspect.store(aspect > 0.0f ? aspect : 0.0f);
  Reapply();
}

// Turns the fit on or off while the game runs. Off writes the stock 16:9 and
// 4:3 back and returns the presenter settings to their defaults. The HUD script
// only runs when a UI screen loads, so HUD changes show on the next screen.
inline bool SetEnabled(bool on) {
  fable2::SetSetting("fit_game_to_window", on ? "true" : "false");
  if (on) {
    if (!Installed()) {
      Install();
      return Installed();
    }
    detail::SetPresenterSetting("gpu.xenos.present_letterbox", "false");
    detail::SetPresenterSetting("gpu.xenos.present_safe_area_x", "100");
    detail::SetPresenterSetting("gpu.xenos.present_safe_area_y", "100");
    Reapply();
    return true;
  }
  if (Installed()) {
    detail::Store(detail::g_aspect.load(), kOriginalAspect);
    detail::Store(detail::g_reference.load(), kOriginalReference);
  }
  detail::g_last_aspect.store(0.0f);
  detail::RestorePresenterSetting("gpu.xenos.present_letterbox");
  detail::RestorePresenterSetting("gpu.xenos.present_safe_area_x");
  detail::RestorePresenterSetting("gpu.xenos.present_safe_area_y");
  detail::NotifyAspect(kOriginalAspect);
  REXSYS_INFO("[fit-window] off from the console: original 16:9");
  return true;
}

// The two floats as the camera reads them now (0 before Install).
inline float GuestAspect() {
  uint32_t* p = detail::g_aspect.load();
  return p ? detail::FromGuestFloat(*p) : 0.0f;
}
inline float GuestReference() {
  uint32_t* p = detail::g_reference.load();
  return p ? detail::FromGuestFloat(*p) : 0.0f;
}

}  // namespace fable2::fitwindow
