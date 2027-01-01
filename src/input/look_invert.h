// Invert Camera and Invert Aim: which directions of the stick and the mouse to flip for the
// camera and for ranged aiming (docs/feature/split_invert_options/technical.md). First-person
// view counts as aiming.
//
// The game has one option, Invert Aim, which flips up/down for both. The recomp splits it
// in two ([input] invert_camera and invert_aim) and adds left/right. "game", the default,
// follows the hero's own saved Invert Aim, so nothing changes until the player picks
// something.
//
// Used by src/core/hotfunc/camera/LookInvert.cpp (the stick, and what the mouse should flip)
// and src/core/hotfunc/camera/OptionsControlsRows.cpp (Options > Controls). The settings are
// atomics because the game's threads read them on every stick event; the settings of the same
// names set them (src/core/fable_2_app.h). Only this header's logic is here, so it can be
// tested without the game (tests/native/test_look_invert.cpp).
#pragma once

#include <atomic>
#include <cctype>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace fable2::lookinvert {

// The four choices, in the order the option lists them, and "game" (no choice made).
enum class Axes : int32_t { kGame = -1, kOff = 0, kVertical = 1, kHorizontal = 2, kBoth = 3 };
constexpr int32_t kChoiceCount = 4;

struct Flip {
  bool x = false;  // left/right
  bool y = false;  // up/down
  bool operator==(const Flip&) const = default;
};

constexpr const char* Name(Axes a) {
  switch (a) {
    case Axes::kOff: return "off";
    case Axes::kVertical: return "vertical";
    case Axes::kHorizontal: return "horizontal";
    case Axes::kBoth: return "both";
    case Axes::kGame: break;
  }
  return "game";
}

// In any case; nothing for an unknown name.
inline std::optional<Axes> Parse(std::string_view text) {
  std::string lower(text);
  for (auto& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  for (const Axes a : {Axes::kGame, Axes::kOff, Axes::kVertical, Axes::kHorizontal, Axes::kBoth}) {
    if (lower == Name(a)) return a;
  }
  return std::nullopt;
}

// What to flip. `game_inverted` is the hero's saved Invert Aim (up/down only).
constexpr Flip Resolve(Axes setting, bool game_inverted) {
  if (setting == Axes::kGame) return {false, game_inverted};
  const auto v = static_cast<int32_t>(setting);
  return {(v & 2) != 0, (v & 1) != 0};
}

// The option's choice for a setting: "game" shows as what it does now.
constexpr Axes Shown(Axes setting, bool game_inverted) {
  if (setting != Axes::kGame) return setting;
  return game_inverted ? Axes::kVertical : Axes::kOff;
}

constexpr Axes FromChoice(int32_t choice) {
  return choice >= 0 && choice < kChoiceCount ? static_cast<Axes>(choice) : Axes::kOff;
}

// What to flip before the game sees the stick, so that after its own up/down flip (made when
// `game_flips_y`) the result is `want`.
constexpr Flip Before(Flip want, bool game_flips_y) { return {want.x, want.y != game_flips_y}; }

// Whether the view's left/right flip applies to a game action: the look stick
// (ROTATE_CAMERA), except while locked on to a target, where left/right picks the next one;
// and the movement stick (PLAYER_MOVEMENT) in first person, where it looks around too.
constexpr int32_t kActionMove = 1;
constexpr int32_t kActionRotateCamera = 2;
constexpr bool TurnsCamera(int32_t action, bool locked_on, bool first_person) {
  if (action == kActionRotateCamera) return !locked_on;
  return action == kActionMove && first_person;
}

// What the direct mouse modes flip. They move the camera and the reticle without going through
// the stick, so the game's own flip isn't on top. `mouse_invert_y` (mouse_look_invert_y or
// mouse_aim_invert_y in fable2_config.toml) turns up/down around once more, for the mouse only:
// for playing with one device inverted and not the other.
constexpr Flip ForMouse(Flip want, bool mouse_invert_y) { return {want.x, want.y != mouse_invert_y}; }

struct Settings {
  Axes camera = Axes::kGame;
  Axes aim = Axes::kGame;
  bool operator==(const Settings&) const = default;
};

// The setting a view follows: in first person both sticks look around as if aiming, so that view
// goes with Invert Aim; every other view goes with Invert Camera.
constexpr Axes ForView(Settings settings, bool first_person) {
  return first_person ? settings.aim : settings.camera;
}

// What Accept on Options > Controls stores. Accepting without changing a row keeps "game",
// so looking at the page doesn't detach the setting from the hero's own.
constexpr Settings Accept(Settings now, bool game_inverted, int32_t camera_choice, int32_t aim_choice) {
  const Settings shown = {Shown(now.camera, game_inverted), Shown(now.aim, game_inverted)};
  const Settings chosen = {FromChoice(camera_choice), FromChoice(aim_choice)};
  return chosen == shown ? now : chosen;
}

inline std::atomic<Axes>& Camera() {
  static std::atomic<Axes> a{Axes::kGame};
  return a;
}
inline std::atomic<Axes>& Aim() {
  static std::atomic<Axes> a{Axes::kGame};
  return a;
}

// What the direct mouse camera and direct mouse aim flip right now, with player 1's saved Invert
// Aim for "game" (the mouse always belongs to player 1). In LookInvert.cpp: they read guest
// memory, so call them on a game thread.
Flip MouseCameraFlip(bool mouse_invert_y);
Flip MouseAimFlip(bool mouse_invert_y);

// The Options > Controls page whose Invert Camera row is in place (0 = none). Down may then go
// one row further (fable2_hook_options_controls_down_*, src/core/fable2_hooks.cpp).
inline std::atomic<uint32_t>& RowPage() {
  static std::atomic<uint32_t> page{0};
  return page;
}

// --- Saving ---------------------------------------------------------------------------
// The page applies its choice at once (on a game thread) and hands the saving to the app,
// which sets the settings, and through them fable2_config.toml, on the UI thread.

struct Saver {
  std::mutex mu;
  std::function<void(Settings)> save;
};
inline Saver& GetSaver() {
  static Saver s;
  return s;
}
inline void SetSaver(std::function<void(Settings)> save) {
  Saver& s = GetSaver();
  std::lock_guard lock(s.mu);
  s.save = std::move(save);
}
inline void Apply(Settings settings) {
  Camera().store(settings.camera);
  Aim().store(settings.aim);
  Saver& s = GetSaver();
  std::lock_guard lock(s.mu);
  if (s.save) s.save(settings);
}

}  // namespace fable2::lookinvert
