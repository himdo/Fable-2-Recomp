// fable_2 - Remote (AI) gamepad driver
//
// Synthetic gamepad driven by the remote control server (see
// src/input/remote_control_server.h and plans/ai-remote-input-control.md). It
// presents the latest InputSnapshot published into the shared
// InputStateStore as ordinary pad state, so the guest sees a normal
// gamepad: works in menus, cutscenes, and gameplay alike.
//
// Unlike the keyboard driver (src/input/keyboard_gamepad.h) this one is NOT gated
// on window focus: the AI harness must be able to drive the game even while
// the window is not in the foreground (which needs hid.background_input, see
// src/input/input_driver.h). It still OR-merges with the
// keyboard/physical pads (synthetic devices route to guest user 0, see
// src/input/device_routing.h), so a human can keep playing while inputs are injected.
//
// `enabled` false -> the driver emits an all-zero state (indistinguishable
// from no input). We deliberately keep the device continuously *connected*
// rather than connect/disconnecting it: some game code keys off device
// arrival/edge state, and the plan is to never change connectivity except
// via the server's enable/disable command (which is a state change, not a
// device-removal event).

#pragma once

#include <atomic>
#include <cstdint>
#include <string_view>
#include <vector>

#include <rex/hid/input_driver.h>
#include <rex/hid/pad.h>
#include <rex/xam/input.h>

#include "remote_input_state.h"

namespace fable2::remote {

using rex::hid::PadCapabilities;
using rex::hid::PadDevice;
using rex::hid::PadDeviceID;
using rex::hid::PadState;
using rex::hid::PadVibration;

class GamepadDriver final : public rex::hid::IInputDriver {
 public:
  // Each instance needs its own device_id: the input driver finds a device's
  // driver by id, so two instances sharing one would shadow each other.
  GamepadDriver(InputStateStore* state, std::atomic<bool>* enabled,
                PadDeviceID device_id = kDefaultDeviceId)
      : state_(state),
        enabled_(enabled),
        device_id_(device_id) {}

  std::string_view GetName() const override { return "fable2-remote"; }

  rex::Result<void> Initialize(rex::IDriverContext&) override { return rex::Ok(); }
  void Shutdown() override {}

  // The game's input driver enumerates on every poll and never asks.
  uint64_t GetDeviceRevision() const override { return 0; }

  void EnumerateDevices(std::vector<PadDevice>& out) override {
    out.clear();
    PadDevice info;
    info.id = device_id_;
    info.name = "Remote (AI) gamepad";
    out.push_back(info);
  }

  rex::Result<PadState> GetDeviceState(PadDeviceID id) override {
    if (id != device_id_) return NotConnected();

    InputSnapshot s;
    if (enabled_ && enabled_->load(std::memory_order_relaxed))
      s = state_->Snapshot();  // disabled -> all-zero state

    PadState out_state;
    out_state.buttons = s.buttons;
    out_state.left_trigger = s.left_trigger;
    out_state.right_trigger = s.right_trigger;
    out_state.thumb_lx = ToI16(s.stk_lx);
    out_state.thumb_ly = ToI16(s.stk_ly);
    out_state.thumb_rx = ToI16(s.stk_rx);
    out_state.thumb_ry = ToI16(s.stk_ry);
    return out_state;
  }

  rex::Result<PadCapabilities> GetDeviceCapabilities(PadDeviceID id) override {
    if (id != device_id_) return NotConnected();
    PadCapabilities out_caps;
    out_caps.subtype = 0x05;  // XINPUT_SUBTYPE_GAMEPAD
    out_caps.flags = rex::xam::kXInputCapsFFBSupported;
    return out_caps;
  }

  rex::Result<void> SetDeviceVibration(PadDeviceID id, const PadVibration& vibration) override {
    (void)vibration;
    if (id != device_id_) return NotConnected();
    return rex::Ok();
  }

 private:
  static int16_t ToI16(int32_t v) {
    constexpr int32_t kMax = 32767;
    if (v > kMax) return kMax;
    if (v < -kMax) return -kMax;
    return static_cast<int16_t>(v);
  }

  static std::unexpected<rex::Error> NotConnected() {
    return std::unexpected(rex::Error(rex::ErrorCategory::kNotFound, "not the remote pad"));
  }

 public:
  // Synthetic device id. MUST NOT collide with the SDL driver's sequential
  // ids (they start at 1) or the keyboard driver's 1<<60 / 1<<58 (see
  // src/input/keyboard_gamepad.h): InputDriver::DriverForDevice() resolves an id by
  // first match. The console's own pad passes 1<<62 instead (fable_2_app.h);
  // co-op routes both to player 1 by "synthetic and not a keyboard pad"
  // (src/input/device_routing.h).
  static constexpr PadDeviceID kDefaultDeviceId{1ull << 61};

 private:
  PadDeviceID device_id_;

  InputStateStore* state_;
  std::atomic<bool>* enabled_;
};

}  // namespace fable2::remote
