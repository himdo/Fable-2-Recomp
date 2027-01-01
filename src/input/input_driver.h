// fable_2 - The game's input driver (rex::hid::IInputDriver "fable2")
//
// Reads every device the game takes input from and shows the SDK one pad per
// guest user, already merged: the keyboard/mouse pads (keyboard_gamepad.h), the
// console and remote pads (remote_gamepad_driver.h) and the physical pads, which
// it reads through the SDK's own "sdl3" driver. Outside co-op every device feeds
// player 1; in co-op CoopDeviceAssignment (device_routing.h) says which of them
// feed which player.
//
// Going through this driver rather than listing "sdl3" beside it in hid.drivers
// is what keeps three things the SDK's own merge has no setting for: player 2's
// pad does not exist in the front end, a player can pick any pad
// (`device_assignment`), and the console and remote pads work without window
// focus while the physical pads do not.
//
// The app sets it up like this:
//   - OnModules: add "rexhid-sdl3", which no driver name in hid.drivers loads
//   - OnRegisterModules: add an InputDriverModule
//   - OnConfigure, title layer: hid.drivers = "fable2", hid.shared_pads = false,
//     hid.background_input = true (focus is checked here, per device)
//   - OnInit: hostkeys::InstallListener and mouseaim::InstallWheelListener
//
// Threading: the SDK calls a driver from any thread, one call at a time, with its
// input lock held. Calling IInputSystem::GetState, GetPadInfo and the like from
// here would deadlock; its key, pointer and motion calls take no lock.
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include <rex/driver.h>
#include <rex/driver_context.h>
#include <rex/driver_module.h>
#include <rex/driver_registration.h>
#include <rex/hid/input_driver.h>
#include <rex/hid/pad.h>
#include <rex/logging/log_category.h>
#include <rex/module.h>
#include <rex/result.h>
#include <rex/utility.h>
#include <rex/xam/input.h>

#include "device_routing.h"
#include "host_keys.h"
#include "keyboard_gamepad.h"
#include "remote_gamepad_driver.h"

namespace fable2 {

namespace input_driver_detail {

// How the SDK merges the devices of one user (src/hid/merge.cpp): buttons OR,
// triggers max, stick axes larger magnitude.
inline void MergeInto(rex::hid::PadState& dst, const rex::hid::PadState& src) {
  auto larger = [](int16_t a, int16_t b) { return std::abs(int(a)) >= std::abs(int(b)) ? a : b; };
  dst.buttons |= src.buttons;
  dst.left_trigger = std::max(dst.left_trigger, src.left_trigger);
  dst.right_trigger = std::max(dst.right_trigger, src.right_trigger);
  dst.thumb_lx = larger(dst.thumb_lx, src.thumb_lx);
  dst.thumb_ly = larger(dst.thumb_ly, src.thumb_ly);
  dst.thumb_rx = larger(dst.thumb_rx, src.thumb_rx);
  dst.thumb_ry = larger(dst.thumb_ry, src.thumb_ry);
}

// A neutral reading never makes its device the active one, so stick drift on an
// idle pad cannot change the prompts. One deadzone for both sticks, as in the SDK.
inline bool IsNeutral(const rex::hid::PadState& s) {
  constexpr int kDeadzone = rex::xam::kXInputGamepadLeftThumbDeadzone;
  constexpr int kTrigger = rex::xam::kXInputGamepadTriggerThreshold;
  auto past = [](int16_t axis) { return std::abs(int(axis)) >= kDeadzone; };
  return s.buttons == 0 && s.left_trigger < kTrigger && s.right_trigger < kTrigger &&
         !past(s.thumb_lx) && !past(s.thumb_ly) && !past(s.thumb_rx) && !past(s.thumb_ry);
}

// The physical pads in connection order: ordinal 0 is "gamepad1". A pad keeps its
// ordinal while it stays connected; a new one takes the lowest that is free.
inline std::vector<DeviceInfo> AssignOrdinals(const std::vector<DeviceInfo>& previous,
                                              std::span<const rex::hid::PadDevice> connected) {
  std::vector<DeviceInfo> pads;
  for (const DeviceInfo& old : previous)
    if (std::ranges::any_of(connected, [&](const auto& d) { return d.id == old.id; }))
      pads.push_back(old);
  for (const rex::hid::PadDevice& device : connected) {
    if (std::ranges::any_of(pads, [&](const DeviceInfo& p) { return p.id == device.id; })) continue;
    uint32_t ordinal = 0;
    while (std::ranges::any_of(pads, [&](const DeviceInfo& p) { return p.ordinal == ordinal; }))
      ++ordinal;
    pads.push_back({device.id, ordinal});
  }
  std::ranges::sort(pads, {}, &DeviceInfo::ordinal);
  return pads;
}

// The context the "sdl3" driver gets. It pumps SDL's events on the UI thread at
// every read and waits for it, while the UI thread waits for the SDK's input lock
// when an overlay or prompt closes: together a deadlock. So a read only queues the
// pump; the UI thread's own loop pumps the pads as well.
class GamepadContext final : public rex::IDriverContext {
 public:
  explicit GamepadContext(rex::IDriverContext& sdk) : sdk_(sdk) {}

  void SetReading(bool reading) { reading_ = reading; }

  rex::ISettingsRegistry& GetSettingsRegistry() override { return sdk_.GetSettingsRegistry(); }
  rex::ILogger& GetLogger() override { return sdk_.GetLogger(); }
  rex::Result<void> RunOnUIThread(rex::MoveOnlyFunction<void()> fn) override {
    if (!reading_) return sdk_.RunOnUIThread(std::move(fn));
    sdk_.PostToUIThread(std::move(fn));
    return rex::Ok();
  }
  void PostToUIThread(rex::MoveOnlyFunction<void()> fn) override {
    sdk_.PostToUIThread(std::move(fn));
  }

 private:
  rex::IDriverContext& sdk_;
  bool reading_ = false;  // false while the driver starts and stops
};

}  // namespace input_driver_detail

// One remote::GamepadDriver to add: the console's own pad, the remote-control pad.
struct InjectionPad {
  remote::InputStateStore* state;
  std::atomic<bool>* enabled;
  rex::hid::PadDeviceID device_id = remote::GamepadDriver::kDefaultDeviceId;
};

class InputDriver final : public rex::hid::IInputDriver {
 public:
  InputDriver(rex::IInterfaceFactory& modules, const std::vector<InjectionPad>& injection_pads)
      : modules_(modules) {
    synthetic_drivers_.push_back(std::make_unique<KeyboardGamepadDriver>());
    for (const InjectionPad& pad : injection_pads)
      synthetic_drivers_.push_back(
          std::make_unique<remote::GamepadDriver>(pad.state, pad.enabled, pad.device_id));
  }

  std::string_view GetName() const override { return "fable2"; }

  rex::Result<void> Initialize(rex::IDriverContext& context) override {
    auto sdl = rex::SelectDrivers(modules_, rex::DriverType::kInput, "sdl3",
                                  gamepad_context_.emplace(context));
    if (sdl) {
      gamepad_drivers_ = std::move(*sdl);
    } else {
      REXSYS_WARN("[input] no controllers, only keyboard and mouse: {}", sdl.error().message);
    }
    gamepad_context_->SetReading(true);
    return rex::Ok();
  }

  void Shutdown() override {
    gamepad_context_->SetReading(false);
    for (const auto& driver : gamepad_drivers_) driver->Shutdown();
    devices_.clear();
    device_owners_.clear();  // holds raw driver pointers
    gamepad_drivers_.clear();
    gamepads_.clear();
  }

  // The SDK asks this at the start of every read, whoever the read is for, and
  // lists the devices again only when the answer changes. That makes it the
  // place for the once-per-poll work. The only thing that changes in the list is
  // whether player 2 is in it.
  uint64_t GetDeviceRevision() const override {
    RefreshDevices();
    return DevicesForUser(1).empty() ? 1 : 2;
  }

  void EnumerateDevices(std::vector<rex::hid::PadDevice>& out) override {
    out.clear();
    for (uint32_t user = 0; user < static_cast<uint32_t>(kCoopPlayers); ++user) {
      if (DevicesForUser(user).empty()) continue;
      rex::hid::PadDevice device;
      device.id = {user + 1};
      device.name = user == 0 ? "Fable II player 1" : "Fable II player 2";
      device.identity.xinput_slot = static_cast<int32_t>(user);  // the guest user it feeds
      out.push_back(std::move(device));
    }
  }

  rex::Result<rex::hid::PadState> GetDeviceState(rex::hid::PadDeviceID id) override {
    const uint32_t user = UserOf(id);
    const std::vector<rex::hid::PadDeviceID> ids = DevicesForUser(user);
    if (ids.empty()) return NotConnected();
    rex::hid::PadState merged;
    for (const rex::hid::PadDeviceID device : ids) {
      const auto state = DriverForDevice(device)->GetDeviceState(device);
      const bool synthetic = IsSynthetic(device);
      // The synthetic pads check the window focus themselves, where they need it.
      if (!state || (!synthetic && !hostkeys::AppFocused())) continue;
      if (!input_driver_detail::IsNeutral(*state)) NoteActiveDevice(user, synthetic);
      input_driver_detail::MergeInto(merged, *state);
    }
    return merged;
  }

  uint16_t TakeDevicePresses(rex::hid::PadDeviceID id) override {
    uint16_t presses = 0;
    for (const rex::hid::PadDeviceID device : DevicesForUser(UserOf(id)))
      presses |= DriverForDevice(device)->TakeDevicePresses(device);
    return hostkeys::AppFocused() ? presses : uint16_t{0};
  }

  // Prefer the kind of device in hand, so button glyphs follow it.
  rex::Result<rex::hid::PadCapabilities> GetDeviceCapabilities(rex::hid::PadDeviceID id) override {
    const uint32_t user = UserOf(id);
    const std::vector<rex::hid::PadDeviceID> ids = DevicesForUser(user);
    if (ids.empty()) return NotConnected();
    rex::hid::PadDeviceID chosen = ids.front();
    for (const rex::hid::PadDeviceID device : ids) {
      if (IsSynthetic(device) == ActiveDeviceIsKeyboard(user)) {
        chosen = device;
        break;
      }
    }
    return DriverForDevice(chosen)->GetDeviceCapabilities(chosen);
  }

  // Every pad on this user belongs to the same player, so all of them buzz.
  // Only pads decide the result: synthetic devices accept any vibration and
  // would otherwise report success for a pad that never rumbled.
  rex::Result<void> SetDeviceVibration(rex::hid::PadDeviceID id,
                                       const rex::hid::PadVibration& vibration) override {
    const std::vector<rex::hid::PadDeviceID> ids = DevicesForUser(UserOf(id));
    if (ids.empty()) return NotConnected();
    rex::Result<void> result = rex::Ok();
    bool pad_rumbled = false;
    for (const rex::hid::PadDeviceID device : ids) {
      auto set = DriverForDevice(device)->SetDeviceVibration(device, vibration);
      if (IsSynthetic(device)) continue;
      pad_rumbled = pad_rumbled || set.has_value();
      if (!set) result = std::move(set);
    }
    return pad_rumbled ? rex::Ok() : result;
  }

 private:
  static uint32_t UserOf(rex::hid::PadDeviceID id) { return static_cast<uint32_t>(id.value - 1); }

  static std::unexpected<rex::Error> NotConnected() {
    return std::unexpected(rex::Error(rex::ErrorCategory::kNotFound, "the player has no device"));
  }

  rex::hid::IInputDriver* Gamepads() const {
    return gamepad_drivers_.empty()
               ? nullptr
               : static_cast<rex::hid::IInputDriver*>(gamepad_drivers_.front().get());
  }

  // Lists the physical pads, in connection order, and then the synthetic devices.
  // The latter are enumerated on every poll: that is when the keyboard driver
  // pumps the host-side keys (KeyboardGamepadDriver::EnumerateDevices).
  void RefreshDevices() const {
    std::vector<rex::hid::PadDevice> enumerated;
    if (rex::hid::IInputDriver* driver = Gamepads()) {
      const uint64_t revision = driver->GetDeviceRevision();
      if (revision != gamepad_revision_) {
        gamepad_revision_ = revision;
        driver->EnumerateDevices(enumerated);
        gamepads_ = input_driver_detail::AssignOrdinals(gamepads_, enumerated);
      }
    }
    devices_ = gamepads_;
    device_owners_.assign(gamepads_.size(), Gamepads());
    for (const auto& driver : synthetic_drivers_) {
      driver->EnumerateDevices(enumerated);
      for (const rex::hid::PadDevice& device : enumerated) {
        devices_.push_back({.id = device.id, .synthetic = true});
        device_owners_.push_back(driver.get());
      }
    }
    coop_assignment_.OnDevicesChanged(devices_);
  }

  // The devices that feed a guest user, none when the user is not connected.
  // Player 1 always has some: the injection pads never disconnect.
  std::vector<rex::hid::PadDeviceID> DevicesForUser(uint32_t user_index) const {
    std::vector<rex::hid::PadDeviceID> out;
    if (fable2::config::Get().enable_coop) {
      coop_assignment_.DevicesForUser(user_index, out);
    } else if (user_index == 0) {
      for (const DeviceInfo& device : devices_) out.push_back(device.id);
    }
    return out;
  }

  // Both take an id DevicesForUser returned, so the device is in the list.
  rex::hid::IInputDriver* DriverForDevice(rex::hid::PadDeviceID id) const {
    return device_owners_[std::ranges::find(devices_, id, &DeviceInfo::id) - devices_.begin()];
  }
  bool IsSynthetic(rex::hid::PadDeviceID id) const {
    return std::ranges::find(devices_, id, &DeviceInfo::id)->synthetic;
  }

  rex::IInterfaceFactory& modules_;
  std::optional<input_driver_detail::GamepadContext> gamepad_context_;
  std::vector<std::unique_ptr<rex::IDriver>> gamepad_drivers_;  // "sdl3", or empty
  std::vector<std::unique_ptr<rex::hid::IInputDriver>> synthetic_drivers_;
  // Kept up to date by GetDeviceRevision, which the interface makes const.
  mutable uint64_t gamepad_revision_ = 0;
  mutable std::vector<DeviceInfo> gamepads_;
  mutable std::vector<DeviceInfo> devices_;
  mutable std::vector<rex::hid::IInputDriver*> device_owners_;  // the driver of each device
  mutable CoopDeviceAssignment coop_assignment_;
};

// Serves the driver. One per process, a member of the app.
class InputDriverModule final : public rex::Module, public rex::IDriverModule {
 public:
  REX_MODULE_NAME("fable2input")
  REX_SERVES(rex::IDriverModule)

  explicit InputDriverModule(std::vector<InjectionPad> injection_pads)
      : injection_pads_(std::move(injection_pads)) {
    instance_ = this;
  }
  ~InputDriverModule() override { instance_ = nullptr; }

  rex::Result<void> Connect(rex::IInterfaceFactory& factory) override {
    modules_ = &factory;
    return rex::Ok();
  }

  std::span<const rex::DriverRegistration> GetDrivers() const override {
    static constexpr std::array<rex::DriverRegistration, 1> kDrivers = {
        rex::DriverRegistration{rex::DriverType::kInput, "fable2", {}, &Create}};
    return kDrivers;
  }

 private:
  // A registration takes a plain function, so the module is found through instance_.
  static std::unique_ptr<rex::IDriver> Create() {
    return std::make_unique<InputDriver>(*instance_->modules_, instance_->injection_pads_);
  }

  inline static InputDriverModule* instance_ = nullptr;
  rex::IInterfaceFactory* modules_ = nullptr;
  std::vector<InjectionPad> injection_pads_;
};

}  // namespace fable2
