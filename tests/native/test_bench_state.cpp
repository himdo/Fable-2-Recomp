// What a running benchmark shares between threads (src/core/fable2_bench_state.h).

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "catch_amalgamated.hpp"

#include "fable2_bench_state.h"

using namespace fable2::bench;

TEST_CASE("The benchmark's camera", "[bench-state]") {
  RunState state;

  SECTION("is nobody's before a lap") { CHECK_FALSE(state.Camera(0.0)); }

  SECTION("flies the lap from the moment it started") {
    const std::vector<CameraPoint> route{{0.0, 0.0, 0.0}, {10.0, 0.0, 0.0}};
    state.Fly(std::make_shared<const CameraPath>(route, 4.0), 100.0);
    REQUIRE(state.Camera(100.0));
    CHECK_THAT(state.Camera(100.0)->x, Catch::Matchers::WithinAbs(0.0, 1e-6));
    CHECK_THAT(state.Camera(102.0)->x, Catch::Matchers::WithinAbs(5.0, 0.01));
    CHECK_THAT(state.Camera(104.0)->x, Catch::Matchers::WithinAbs(10.0, 1e-6));
  }

  SECTION("is given back when the lap is taken away") {
    state.Fly(std::make_shared<const CameraPath>(std::vector<CameraPoint>{{1.0, 2.0, 3.0}}, 1.0), 0.0);
    state.Fly(nullptr, 0.0);
    CHECK_FALSE(state.Camera(0.0));
  }

  SECTION("counts as held only while photo mode says so") {
    CHECK_FALSE(state.CameraHeld());
    state.NoteCamera(true);
    CHECK(state.CameraHeld());
    state.NoteCamera(false);
    CHECK_FALSE(state.CameraHeld());
  }
}

TEST_CASE("The benchmark's window size", "[bench-state]") {
  RunState state;

  SECTION("is empty until it is known") { CHECK(state.Window().empty()); }

  SECTION("is written as width by height") {
    state.NoteWindow(2560, 1440);
    CHECK(state.Window() == "2560x1440");
  }
}

TEST_CASE("The benchmark script's answers", "[bench-state]") {
  RunState state;
  state.OnAnswer("7 ok 12 people");

  SECTION("are found by their number, spaces and all") {
    CHECK(state.Answer(7) == std::optional<std::string>("ok 12 people"));
  }

  SECTION("aren't taken for another request's") {
    CHECK_FALSE(state.Answer(6));
    CHECK_FALSE(state.Answer(8));
  }

  SECTION("replace the one before") {
    state.OnAnswer("8 error nobody there");
    CHECK_FALSE(state.Answer(7));
    CHECK(state.Answer(8) == std::optional<std::string>("error nobody there"));
  }

  SECTION("are ignored without a text") {
    state.OnAnswer("8");
    CHECK_FALSE(state.Answer(8));
    CHECK(state.Answer(7));
  }
}

TEST_CASE("The benchmark's text on screen", "[bench-state]") {
  RunState state;

  SECTION("stays until the next one") {
    state.SetText({"Title", "Line", "Hint"});
    CHECK(state.text().title == "Title");
    CHECK(state.text().line == "Line");
    CHECK(state.text().hint == "Hint");
    state.SetText({});
    CHECK(state.text().title.empty());
  }

  SECTION("goes away by itself when it has a time") {
    state.SetText({"Long", "", ""}, 3600.0);
    CHECK(state.text().title == "Long");
    state.SetText({"Short", "", ""}, 1e-6);
    const double shown = NowSeconds();
    while (NowSeconds() - shown < 1e-3) {
    }
    CHECK(state.text().title.empty());
  }
}
