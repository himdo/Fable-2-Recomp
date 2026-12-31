// Invert Camera and Invert Aim (src/input/look_invert.h): the setting's names, which axes to
// flip, what the Options > Controls rows show and store. No game needed.
#include "catch_amalgamated.hpp"

#include "src/input/look_invert.h"

using namespace fable2::lookinvert;

namespace {
constexpr Axes kAll[] = {Axes::kGame, Axes::kOff, Axes::kVertical, Axes::kHorizontal, Axes::kBoth};

// What the game does with the stick's up/down after our flip: one more flip if its own option
// is on. Returns the flips the player ends up with.
Flip AfterGame(Flip before, bool game_flips_y) { return {before.x, before.y != game_flips_y}; }
}  // namespace

TEST_CASE("Invert settings") {
  SECTION("every name parses back, in any case") {
    for (const Axes a : kAll) CHECK(Parse(Name(a)) == a);
    CHECK(Parse("BOTH") == Axes::kBoth);
    CHECK(Parse("Horizontal") == Axes::kHorizontal);
  }
  SECTION("an unknown name is refused") {
    CHECK_FALSE(Parse("").has_value());
    CHECK_FALSE(Parse("sideways").has_value());
    CHECK_FALSE(Parse("both ").has_value());
  }
  SECTION("\"game\" follows the hero's own option: up/down only") {
    CHECK(Resolve(Axes::kGame, false) == Flip{false, false});
    CHECK(Resolve(Axes::kGame, true) == Flip{false, true});
  }
  SECTION("a chosen setting doesn't depend on the hero's own option") {
    for (const bool game : {false, true}) {
      CHECK(Resolve(Axes::kOff, game) == Flip{false, false});
      CHECK(Resolve(Axes::kVertical, game) == Flip{false, true});
      CHECK(Resolve(Axes::kHorizontal, game) == Flip{true, false});
      CHECK(Resolve(Axes::kBoth, game) == Flip{true, true});
    }
  }
  SECTION("with the game's own flip on top, the result is the setting") {
    for (const Axes a : kAll) {
      for (const bool game : {false, true}) {
        const Flip want = Resolve(a, game);
        CHECK(AfterGame(Before(want, game), game) == want);
      }
    }
  }
  SECTION("\"game\" changes nothing before the game's own flip") {
    for (const bool game : {false, true}) CHECK(Before(Resolve(Axes::kGame, game), game) == Flip{});
  }
}

TEST_CASE("Left/right on the camera") {
  SECTION("the look stick is flipped, except while locked on") {
    CHECK(TurnsCamera(kActionRotateCamera, false, false));
    CHECK(TurnsCamera(kActionRotateCamera, false, true));
    CHECK_FALSE(TurnsCamera(kActionRotateCamera, true, false));
  }
  SECTION("the movement stick only in first person") {
    CHECK(TurnsCamera(kActionMove, false, true));
    CHECK_FALSE(TurnsCamera(kActionMove, false, false));
  }
  SECTION("first person follows Invert Aim, the other views Invert Camera") {
    for (const Axes camera : kAll) {
      for (const Axes aim : kAll) {
        CHECK(ForView({camera, aim}, true) == aim);
        CHECK(ForView({camera, aim}, false) == camera);
      }
    }
  }
  SECTION("no other action") {
    for (const int32_t action : {0, 3, 4, 57, 71}) CHECK_FALSE(TurnsCamera(action, false, true));
  }
}

TEST_CASE("The direct mouse modes") {
  SECTION("flip what the setting says, as the stick ends up doing") {
    for (const Axes a : kAll) {
      for (const bool game : {false, true}) {
        const Flip want = Resolve(a, game);
        CHECK(ForMouse(want, false) == want);
        CHECK(ForMouse(want, false) == AfterGame(Before(want, game), game));
      }
    }
  }
  SECTION("the mouse's own switch turns up/down around once more, never left/right") {
    for (const Axes a : kAll) {
      for (const bool game : {false, true}) {
        const Flip want = Resolve(a, game);
        CHECK(ForMouse(want, true) == Flip{want.x, !want.y});
      }
    }
  }
  SECTION("with nothing set, the switch alone decides, as before these options") {
    CHECK(ForMouse(Resolve(Axes::kGame, false), false) == Flip{});
    CHECK(ForMouse(Resolve(Axes::kGame, false), true) == Flip{false, true});
  }
}

TEST_CASE("Options > Controls rows") {
  SECTION("\"game\" shows as Off or Vertical") {
    CHECK(Shown(Axes::kGame, false) == Axes::kOff);
    CHECK(Shown(Axes::kGame, true) == Axes::kVertical);
    CHECK(Shown(Axes::kBoth, false) == Axes::kBoth);
  }
  SECTION("accepting an unchanged page keeps both settings") {
    for (const Axes camera : kAll) {
      for (const Axes aim : kAll) {
        for (const bool game : {false, true}) {
          const Settings now{camera, aim};
          CHECK(Accept(now, game, static_cast<int32_t>(Shown(camera, game)),
                       static_cast<int32_t>(Shown(aim, game))) == now);
        }
      }
    }
  }
  SECTION("changing one row pins the other to what it showed") {
    // The aim row also sets the hero's own option, so a camera left on "game" would change
    // with it.
    const Settings next = Accept({}, true, 1, 0);
    CHECK(next == Settings{Axes::kVertical, Axes::kOff});
    CHECK(Resolve(next.camera, false) == Flip{false, true});
  }
  SECTION("a choice that isn't in the list counts as Off") {
    CHECK(FromChoice(-1) == Axes::kOff);
    CHECK(FromChoice(kChoiceCount) == Axes::kOff);
    CHECK(FromChoice(3) == Axes::kBoth);
  }
}

TEST_CASE("Applying a choice") {
  Settings saved;
  int calls = 0;
  SetSaver([&](Settings s) { saved = s; ++calls; });
  Apply({Axes::kHorizontal, Axes::kBoth});
  SetSaver(nullptr);
  CHECK(Camera().load() == Axes::kHorizontal);
  CHECK(Aim().load() == Axes::kBoth);
  CHECK(calls == 1);
  CHECK(saved == Settings{Axes::kHorizontal, Axes::kBoth});
  Apply({});  // no saver: only the live values change
  CHECK(Camera().load() == Axes::kGame);
  CHECK(calls == 1);
}
