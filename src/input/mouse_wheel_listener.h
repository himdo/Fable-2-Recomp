// Mouse wheel → mouseaim::Wheel() (the wheel target hop of direct mouse aim,
// src/input/mouse_aim.h). The keyboard/mouse pad polls the cursor and
// has no wheel, so this listens to the window's input events.
//
// It never marks the event handled: ImGui (photo mode zoom, the debug menu)
// still gets every notch. The SDK keeps a notch from the listeners while the
// mouse is over an ImGui window.
// A notch only counts while aiming with a target highlighted; anything older
// than kWheelFreshUs when the cursor update next runs is dropped.
#pragma once

#include <cmath>
#include <cstdint>

#include <rex/input_keys.h>
#include <rex/ui/ui_event.h>
#include <rex/ui/ui_system.h>
#include <rex/utility.h>

#include "mouse_aim.h"
#include "mouse_diag.h"  // fable2::mousediag::NowUs
#include "pubgame_cursor.h"  // the pub games' wheel = bet

namespace fable2::mouseaim {

class WheelListener final : public rex::ui::IUIEventListener {
 public:
  void OnUIEvent(const rex::ui::UIEvent&) override {}

  void OnInputEvent(rex::InputEvent& e) override {
    if (e.type != rex::InputEvent::Type::kWheel) return;
    const auto scroll_y = static_cast<int32_t>(std::lround(e.scroll_y * kScrollPerDetent));
    if (scroll_y != 0) {
      Wheel().Feed(scroll_y, fable2::mousediag::NowUs());
      // Pub games: one notch per event; the driver turns it into a bet change.
      if (fable2::pubgame::Active(fable2::pubgame::NowUs()))
        fable2::pubgame::FeedWheel(scroll_y > 0 ? 1 : -1);
    }
  }
};

// The listener stays installed as long as the returned guard lives.
[[nodiscard]] inline rex::ScopeGuard InstallWheelListener(rex::ui::IUISystem& ui) {
  static WheelListener listener;
  return ui.AddEventListener(listener);
}

}  // namespace fable2::mouseaim
