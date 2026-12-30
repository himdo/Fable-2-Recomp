// The benchmark's own screens: the buttons (src/core/fable2_bench_menu.h) and
// the table of results (src/core/fable2_bench_view.h).

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "catch_amalgamated.hpp"

#include "fable2_bench_menu.h"
#include "fable2_bench_scenes.h"

using namespace fable2::bench;

namespace {

constexpr uint16_t kDown = 0x0002, kStart = 0x0010, kA = 0x1000, kB = 0x2000;

// The key without its prefix, and what was filled in: "Row_Guards(5)".
std::string Tr(std::string_view id, std::initializer_list<std::string_view> args) {
  std::string text(id.substr(id.rfind("Game_Benchmark_", 0) == 0 ? 15 : 0));
  for (const std::string_view arg : args) text += "(" + std::string(arg) + ")";
  return text;
}

PartResult Part(const std::string& id, double fps, double low1) {
  PartResult part;
  part.id = id;
  part.stats.avg_fps = fps;
  part.stats.low1_fps = low1;
  part.stats.max_ms = 25.0;
  part.stats.stutters = 1;
  part.limited_by = "gpu";
  return part;
}

RunResult TourRun(double fps, double low1) {
  RunResult run;
  run.commit = "abc";
  run.settings = {{"resolution_scale", "2"}};
  run.parts = {Part("frozen", fps, low1)};
  return run;
}

RunResult CrowdRun(double faster) {
  RunResult run;
  for (const int people : {0, 5, 10, 15, 20}) {
    run.parts.push_back(Part(PartId(false, people), (50.0 - people) * faster, 40.0));
    run.parts.push_back(Part(PartId(true, people), (45.0 - people) * faster, 35.0));
  }
  return run;
}

const Row& Find(const ResultsPage& page, const std::string& label) {
  const auto it = std::find_if(page.rows.begin(), page.rows.end(),
                               [&](const Row& row) { return row.label == label; });
  REQUIRE(it != page.rows.end());
  return *it;
}

}  // namespace

TEST_CASE("The benchmark menu's buttons", "[bench-menu]") {
  Menu menu;

  SECTION("reach the game while no screen is open") {
    CHECK_FALSE(menu.OnPad(kA, 0, 0));
    CHECK_FALSE(menu.Chosen());
  }

  SECTION("stay with the screen, one press at a time") {
    menu.Open(Screen::kPick);
    CHECK(menu.OnPad(kDown, 0, 0));
    CHECK(menu.OnPad(kDown, 0, 0));  // still held
    CHECK(menu.MovedY() == 1);
    CHECK(menu.MovedY() == 0);
    menu.OnPad(0, 0, 0);
    menu.OnPad(0, 0, 30000);  // the stick, up
    CHECK(menu.MovedY() == -1);
    menu.OnPad(kB, 0, 0);
    CHECK(menu.Back());
    menu.OnPad(0, 0, 0);
    menu.OnPad(kStart, 0, 0);  // Escape on a keyboard
    CHECK(menu.Back());
  }

  SECTION("the press that opened the screen doesn't choose in it") {
    menu.OnPad(kA, 0, 0);
    menu.Open(Screen::kPick);
    menu.OnPad(kA, 0, 0);
    CHECK_FALSE(menu.Chosen());
    menu.OnPad(0, 0, 0);
    menu.OnPad(kA, 0, 0);
    CHECK(menu.Chosen());
  }

  SECTION("the press that closed it doesn't reach the game either") {
    menu.Open(Screen::kPick);
    menu.OnPad(kA, 0, 0);
    menu.Open(Screen::kWaiting);
    CHECK(menu.OnPad(kA, 0, 0));
    menu.OnPad(0, 0, 0);
    CHECK_FALSE(menu.OnPad(kA, 0, 0));  // loading a save works
  }

  SECTION("move with the stick as with the d-pad, once per push") {
    menu.Open(Screen::kPick);
    menu.OnPad(0, 0, -30000);
    menu.OnPad(0, 0, -30000);
    CHECK(menu.MovedY() == 1);
    menu.OnPad(0, 0, 30000);
    CHECK(menu.MovedY() == -1);
    menu.OnPad(0, 30000, 0);
    CHECK(menu.MovedX() == 1);
    menu.OnPad(0, -30000, 0);
    CHECK(menu.MovedX() == -1);
    menu.OnPad(0, 9000, 9000);  // a stick that isn't quite centred
    CHECK(menu.MovedX() == 0);
    CHECK(menu.MovedY() == 0);
  }

  SECTION("go to the results once a run has some") {
    CHECK_FALSE(menu.results());
    ResultsView view;
    view.notes = {"a note"};
    menu.ShowResults(view);
    CHECK(menu.screen() == Screen::kResults);
    REQUIRE(menu.results());
    CHECK(menu.results()->notes == view.notes);
  }
}

TEST_CASE("The results of a tour", "[bench-menu]") {
  const Scene scene = MarketTour();

  SECTION("have the previous run and the difference next to them") {
    const ResultsView view = BuildResults(scene, TourRun(55.0, 48.0), TourRun(50.0, 47.0), Tr);
    CHECK(view.title == "Title(Scene_Market)");
    REQUIRE(view.pages.size() == 1);
    const Row& average = Find(view.pages[0], "Row_Average");
    CHECK(average.current == "55.0");
    CHECK(average.previous == "50.0");
    CHECK(average.difference == "+10.0%  Verdict_Better");
    CHECK(average.verdict == Verdict::kBetter);
    CHECK(Find(view.pages[0], "Row_Low1").difference == "+2.1%  Verdict_Noise");
    CHECK(view.notes == std::vector<std::string>{"Note_Same"});
  }

  SECTION("give no verdict on what varies by chance") {
    RunResult now = TourRun(50.0, 40.0);
    now.parts[0].stats.max_ms = 90.0;
    now.parts[0].stats.stutters = 4;
    const ResultsView view = BuildResults(scene, now, TourRun(50.0, 40.0), Tr);
    const Row& slowest = Find(view.pages[0], "Row_Slowest");
    CHECK(slowest.difference == "Milliseconds(+65.0)");
    CHECK(slowest.verdict == Verdict::kNone);
    const Row& stutters = Find(view.pages[0], "Row_Stutters");
    CHECK(stutters.difference == "+3");
    CHECK(stutters.verdict == Verdict::kNone);
  }

  SECTION("have the seconds of the load, without a verdict") {
    RunResult now = TourRun(50.0, 40.0), before = TourRun(50.0, 40.0);
    now.load_seconds = 3.5;
    CHECK(Find(BuildResults(scene, now, before, Tr).pages[0], "Row_Load").previous == "-");
    before.load_seconds = 4.0;
    const ResultsView view = BuildResults(scene, now, before, Tr);
    const Row& load = Find(view.pages[0], "Row_Load");
    CHECK(load.current == "Seconds(3.5)");
    CHECK(load.previous == "Seconds(4.0)");
    CHECK(load.difference == "Seconds(-0.5)");
    CHECK(load.verdict == Verdict::kNone);
  }

  SECTION("say when the world was living") {
    Scene living = scene;
    living.living = true;
    CHECK(BuildResults(living, TourRun(50.0, 40.0), std::nullopt, Tr).notes.back() == "Note_Living");
  }

  SECTION("stand alone the first time") {
    const ResultsView view = BuildResults(scene, TourRun(55.0, 48.0), std::nullopt, Tr);
    for (const Row& row : view.pages[0].rows) {
      CHECK_FALSE(row.current.empty());
      CHECK(row.previous == "-");
      CHECK((row.difference == "-" || row.label == "Row_Limit"));
    }
    CHECK(view.notes == std::vector<std::string>{"Note_First"});
  }

  SECTION("say what else changed, and when to run again") {
    RunResult now = TourRun(52.5, 40.0);
    now.commit = "def";
    now.settings[0].second = "1";
    const ResultsView view = BuildResults(scene, now, TourRun(50.0, 40.0), Tr);
    REQUIRE(view.notes.size() == 2);
    CHECK(view.notes[0] ==
          "Note_Changed(Change(Change_Build)(abc)(def), Change(resolution_scale)(2)(1))");
    CHECK(view.notes[1] == "Note_Again");
  }
}

TEST_CASE("The results of the test with people", "[bench-menu]") {
  const Scene scene = CrowdTest();
  const ResultsView view = BuildResults(scene, CrowdRun(1.0), CrowdRun(1.0), Tr);
  REQUIRE(view.pages.size() == 2);
  CHECK(view.pages[0].name == "Page_Frozen");
  CHECK(view.pages[1].name == "Page_Living");

  SECTION("have a row per step under each heading") {
    for (const ResultsPage& page : view.pages) {
      CHECK(page.rows.size() == 1 + 5 + 1 + 4 + 1 + 5);
      CHECK(std::count_if(page.rows.begin(), page.rows.end(),
                          [](const Row& row) { return row.current.empty(); }) == 3);
    }
    CHECK(view.pages[0].rows[1].current == "50.0");
    CHECK(view.pages[1].rows[1].current == "45.0");
    CHECK(view.pages[0].rows[5].label == "Row_Guards(20)");
    CHECK(view.pages[0].rows[5].current == "30.0");
  }

  SECTION("tell what the guards cost against nobody there") {
    const Row& cost = view.pages[0].rows[10];
    CHECK(cost.label == "Row_Guards(20)");
    CHECK(cost.current == "Milliseconds(13.33)");  // 1000/30 - 1000/50
    CHECK(cost.difference == "Milliseconds(+0.00)");
    CHECK(cost.verdict == Verdict::kNone);
  }

  SECTION("say which page to trust") { CHECK(view.notes.back() == "Note_Frozen"); }
}
