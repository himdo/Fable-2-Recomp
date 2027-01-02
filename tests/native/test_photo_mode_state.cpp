// Photo mode's controller shortcut and key repeat (src/input/photo_mode_state.h).

#include <cstdint>
#include <string>
#include <vector>

#include "catch_amalgamated.hpp"

#include "photo_mode_state.h"

using namespace fable2::photomode;

namespace {

constexpr uint16_t kUnchanged = 0xFFFF;

// The buttons a shortcut's text stands for, or kUnchanged when it is refused.
uint16_t Parse(const std::string& text) {
  uint16_t mask = kUnchanged;
  const bool ok = ParsePadCombo(text, mask);
  CHECK(ok == (mask != kUnchanged));
  return mask;
}

}  // namespace

TEST_CASE("ParsePadCombo", "[photo-mode]") {
  SECTION("reads one button or several, in any case and with any spacing") {
    CHECK(Parse("Guide") == 0x0400);
    CHECK(Parse("L3 + R3") == 0x00C0);
    CHECK(Parse("back+START") == 0x0030);
    CHECK(Parse("\tLB ,x ") == 0x4100);
  }

  SECTION("knows the other names of a button") {
    CHECK(Parse("ls+rs") == Parse("L3 + R3"));
    CHECK(Parse("LThumb+RThumb") == Parse("L3 + R3"));
    CHECK(Parse("select") == Parse("Back"));
    CHECK(Parse("home") == Parse("Guide"));
    CHECK(Parse("xbox") == Parse("Guide"));
  }

  SECTION("reads off as no shortcut, and a plain true as Guide") {
    CHECK(Parse("Off") == 0);
    CHECK(Parse("none") == 0);
    CHECK(Parse("false") == 0);
    CHECK(Parse("") == 0);
    CHECK(Parse("true") == kPadGuide);
  }

  SECTION("refuses an unknown button and leaves the old shortcut") {
    CHECK(Parse("L4") == kUnchanged);
    CHECK(Parse("L3 + paddle") == kUnchanged);
    CHECK(Parse("paddle + L3") == kUnchanged);
  }
}

TEST_CASE("PadComboName", "[photo-mode]") {
  SECTION("names the buttons, or says the shortcut is off") {
    CHECK(PadComboName(0) == "Off");
    CHECK(PadComboName(0x0400) == "Guide");
    CHECK(PadComboName(0x00C0) == "L3 + R3");
  }

  SECTION("writes what ParsePadCombo reads back, for every button") {
    for (const auto& button : kPadButtonNames) {
      CAPTURE(button.name);
      CHECK(Parse(PadComboName(button.mask)) == button.mask);
      CHECK(Parse(PadComboName(button.mask | 0x0100)) == (button.mask | 0x0100));
    }
  }
}

TEST_CASE("set_pad_toggle", "[photo-mode]") {
  std::vector<std::string> saved;
  pad_toggle_saver() = [&](const std::string& text) { saved.push_back(text); };

  SECTION("takes the shortcut over at once and saves it by name") {
    set_pad_toggle(0x00C0);
    CHECK(pad_toggle_mask().load() == 0x00C0);
    CHECK(saved == std::vector<std::string>{"L3 + R3"});
  }

  pad_toggle_saver() = nullptr;
}

TEST_CASE("PadTogglePressed", "[photo-mode]") {
  uint16_t last[4] = {};
  // One pad read of on_pad_read (src/core/fable2_photo_mode.h).
  const auto read = [&](int user, uint16_t buttons, uint16_t mask = kPadGuide) {
    const bool pressed = PadTogglePressed(buttons, last, mask);
    last[user] = buttons;
    return pressed;
  };

  SECTION("fires once per press, however long the button is held") {
    CHECK(read(0, kPadGuide));
    CHECK_FALSE(read(0, kPadGuide));
    CHECK_FALSE(read(0, 0));
    CHECK(read(0, kPadGuide));
  }

  SECTION("fires once for player 2's pad, which both players' reads show") {
    CHECK(read(0, kPadGuide));
    CHECK_FALSE(read(1, kPadGuide));
    CHECK_FALSE(read(0, 0));
    CHECK_FALSE(read(1, 0));
    CHECK(read(1, kPadGuide));
    CHECK_FALSE(read(0, kPadGuide));
  }

  SECTION("needs every button of the shortcut, and never fires when it is off") {
    CHECK_FALSE(read(0, 0x0040, 0x00C0));
    CHECK(read(0, 0x10C0, 0x00C0));
    CHECK_FALSE(read(1, 0xFFFF, 0));
  }
}

TEST_CASE("Repeater", "[photo-mode]") {
  Repeater key;
  REQUIRE(key.Fire(true, 1000) == 1);  // the press itself

  SECTION("waits before the first repeat") {
    CHECK(key.Fire(true, 1379) == 0);
    CHECK(key.Fire(true, 1380) == 1);
  }

  SECTION("goes faster the longer the key is held") {
    // Fires in half a second of polls, 1 ms apart, from `start`.
    const auto fires = [&](int64_t start) {
      int count = 0;
      for (int64_t now = start; now < start + 500; ++now) count += key.Fire(true, now);
      return count;
    };
    const int first = fires(1400), later = fires(2000), last = fires(3000);
    CHECK(first == 5);
    CHECK(later > first);
    CHECK(last > later);
  }

  SECTION("fires once for a poll that comes late") {
    CHECK(key.Fire(true, 60000) == 1);
    CHECK(key.Fire(true, 60001) == 0);
  }

  SECTION("starts over after a release") {
    CHECK(key.Fire(false, 1100) == 0);
    CHECK(key.Fire(true, 1101) == 1);
    CHECK(key.Fire(true, 1480) == 0);
  }
}
