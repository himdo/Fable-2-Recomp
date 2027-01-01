// Synthetic standalone test for the keyboard/mouse -> guest gamepad map
// parsing (src/input/keyboard_gamepad.h). No game, GPU, SDL or audio device
// needed: it links the SDK's real key names (rex::ParseVirtualKey, in rexbase).

// src/input/keyboard_gamepad.h calls fable2::f5lua::poll_f5() from the
// driver's per-frame poll (real declaration: src/core/fable2_f5_lua.h).
// This test never instantiates the driver, so a bare declaration suffices
// and the symbol is never emitted.
namespace fable2::f5lua {
void poll_f5(bool focused);
}

#include "src/input/keyboard_gamepad.h"
// The built-in default map (src/core/fable2_config.h) must parse fully too.
#include "src/core/fable2_config.h"

#include <optional>
#include <string>

#include "catch_amalgamated.hpp"

using M = fable2::input_detail::Mapping;
using V = rex::VirtualKey;
using fable2::input_detail::FillGuestTarget;
using fable2::input_detail::ParseKey;
using fable2::input_detail::ParseMap;

// Find a binding by VirtualKey code (returns nullopt when absent).
static std::optional<M> Find(const std::vector<M>& map, V key) {
  for (const auto& m : map) {
    if (m.vk == static_cast<uint16_t>(key)) return m;
  }
  return std::nullopt;
}

static void CheckBinding(const std::vector<M>& map, V key, uint16_t button, char trigger = 0,
                         int8_t axis = 0, int8_t axis_sign = 0) {
  INFO("key 0x" << std::hex << static_cast<int>(key));
  const auto m = Find(map, key);
  REQUIRE(m.has_value());
  CHECK(m->button == button);
  CHECK(m->trigger == trigger);
  CHECK(int(m->axis) == int(axis));
  CHECK(int(m->axis_sign) == int(axis_sign));
}

TEST_CASE("ParseMap", "[input]") {
  SECTION("parses the requested mouse-button config in full") {
    const auto map = ParseMap(
        "LMB:X,RMB:Y,MMB:B,Shift:A,Space:A,E:A,Q:LT,Tab:RB,R:RT,Z:LB,B:B,"
        "W:StickUp,S:StickDown,A:StickLeft,D:StickRight,Escape:Pause,M:Select,"
        "Up:Up,Down:Down,Left:Left,Right:Right,F1:Up,F2:Down,F3:Left");
    CHECK(map.size() == 24);  // every entry valid (duplicate targets are fine)
    // Mouse buttons -> guest face buttons.
    CheckBinding(map, V::kLButton, rex::hid::kPadX);
    CheckBinding(map, V::kRButton, rex::hid::kPadY);
    CheckBinding(map, V::kMButton, rex::hid::kPadB);
    // Keyboard keys.
    CheckBinding(map, V::kShift, rex::hid::kPadA);
    CheckBinding(map, V::kSpace, rex::hid::kPadA);
    CheckBinding(map, V::kE, rex::hid::kPadA);
    CheckBinding(map, V::kQ, 0, 'L');
    CheckBinding(map, V::kTab, rex::hid::kPadRightShoulder);
    CheckBinding(map, V::kR, 0, 'R');
    CheckBinding(map, V::kZ, rex::hid::kPadLeftShoulder);
    CheckBinding(map, V::kB, rex::hid::kPadB);
    // Left stick axes (signs match the driver's convention).
    CheckBinding(map, V::kW, 0, 0, 2, 1);
    CheckBinding(map, V::kS, 0, 0, 2, -1);
    CheckBinding(map, V::kA, 0, 0, 1, -1);
    CheckBinding(map, V::kD, 0, 0, 1, 1);
    // Dpad / menu / back.
    CheckBinding(map, V::kEscape, rex::hid::kPadStart);
    CheckBinding(map, V::kM, rex::hid::kPadBack);
    CheckBinding(map, V::kUp, rex::hid::kPadDPadUp);
    CheckBinding(map, V::kDown, rex::hid::kPadDPadDown);
    CheckBinding(map, V::kLeft, rex::hid::kPadDPadLeft);
    CheckBinding(map, V::kRight, rex::hid::kPadDPadRight);
    CheckBinding(map, V::kF1, rex::hid::kPadDPadUp);
    CheckBinding(map, V::kF2, rex::hid::kPadDPadDown);
    CheckBinding(map, V::kF3, rex::hid::kPadDPadLeft);
  }

  SECTION("binds the mouse side buttons") {
    const auto side = ParseMap("XMB1:A,XMB2:LT");
    CHECK(side.size() == 2);
    CheckBinding(side, V::kXButton1, rex::hid::kPadA);
    CheckBinding(side, V::kXButton2, 0, 'L');
  }

  SECTION("skips malformed and unknown entries and keeps the rest") {
    const auto bad = ParseMap("NotAKey:A,LMB:NotAButton,,E:A,Space:");
    CHECK(bad.size() == 1);
    CheckBinding(bad, V::kE, rex::hid::kPadA);
    CHECK(ParseMap("").empty());
    CHECK(ParseMap(",,,").empty());
  }

  SECTION("parses the built-in default map in full") {
    const auto def = ParseMap(fable2::config::kDefaultKeyboardGamepadMap);
    CHECK(def.size() == 20);
    CheckBinding(def, V::kLButton, rex::hid::kPadX);
    CheckBinding(def, V::kRButton, rex::hid::kPadY);
    CheckBinding(def, V::kMButton, rex::hid::kPadB);
    CheckBinding(def, V::kShift, rex::hid::kPadA);
    CheckBinding(def, V::kE, rex::hid::kPadA);
    CheckBinding(def, V::kB, rex::hid::kPadB);
    CheckBinding(def, V::kQ, 0, 'L');
    CheckBinding(def, V::kTab, rex::hid::kPadRightShoulder);
    CheckBinding(def, V::kR, 0, 'R');
    CheckBinding(def, V::kZ, rex::hid::kPadLeftShoulder);
    CheckBinding(def, V::kW, 0, 0, 2, 1);
    CheckBinding(def, V::kS, 0, 0, 2, -1);
    CheckBinding(def, V::kA, 0, 0, 1, -1);
    CheckBinding(def, V::kD, 0, 0, 1, 1);
    CheckBinding(def, V::kEscape, rex::hid::kPadStart);
    CheckBinding(def, V::kM, rex::hid::kPadBack);
    CheckBinding(def, V::kUp, rex::hid::kPadDPadUp);
    CheckBinding(def, V::kDown, rex::hid::kPadDPadDown);
    CheckBinding(def, V::kLeft, rex::hid::kPadDPadLeft);
    CheckBinding(def, V::kRight, rex::hid::kPadDPadRight);
  }
}

TEST_CASE("ParseKey", "[input]") {
  SECTION("reads the mouse buttons from the SDK's table") {
    CHECK(ParseKey("LMB") == V::kLButton);
    CHECK(ParseKey("RMB") == V::kRButton);
    CHECK(ParseKey("MMB") == V::kMButton);
  }

  SECTION("reads mouse-button names in any case") {
    CHECK(ParseKey("lmb") == V::kLButton);
    CHECK(ParseKey("rmb") == V::kRButton);
    CHECK(ParseKey("mmb") == V::kMButton);
  }

  SECTION("reads the side buttons under each name, ignoring stray spaces") {
    CHECK(ParseKey(" XMB1 ") == V::kXButton1);
    CHECK(ParseKey("xmb2") == V::kXButton2);
    CHECK(ParseKey("XButton1") == V::kXButton1);
    CHECK(ParseKey("SideButton2") == V::kXButton2);
  }
}

TEST_CASE("FillGuestTarget", "[input]") {
  M m;

  SECTION("resolves button aliases in any case") {
    FillGuestTarget(m, "lShoulder");
    CHECK(m.button == rex::hid::kPadLeftShoulder);
    FillGuestTarget(m, "VIEW");
    CHECK(m.button == rex::hid::kPadBack);
  }

  SECTION("resolves trigger and stick aliases") {
    FillGuestTarget(m, "ltrigger");
    CHECK(m.trigger == 'L');
    FillGuestTarget(m, "StIckRighT");
    CHECK(int(m.axis) == 1);
    CHECK(int(m.axis_sign) == 1);
  }

  SECTION("leaves an unknown target invalid") {
    FillGuestTarget(m, "Bogus");
    CHECK_FALSE(m.valid());
  }
}
