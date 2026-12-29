// Marking a benchmark route by flying it (src/core/fable2_bench_route.h): the
// route's file, marks at the end and halfway, taking them back, and previews.

#include <filesystem>
#include <fstream>
#include <string>

#include "catch_amalgamated.hpp"

#include "fable2_bench_route.h"

using namespace fable2::bench;
using Catch::Approx;
using News = RouteTool::News;
namespace fs = std::filesystem;

namespace {

struct Folder {
  fs::path path = fs::temp_directory_path() / "fable2_test_bench_route";
  Folder() { fs::remove_all(path); }
  ~Folder() { fs::remove_all(path); }
};

CameraPoint At(double y, double yaw = 0.0) { return {1.0, y, 2.0, yaw, 0.0}; }

void Mark(RouteTool& tool, const CameraPoint& p, News expected = News::kMarked) {
  tool.RequestMark();
  CHECK(tool.Step(0.0, p).news == expected);
}

}  // namespace

TEST_CASE("Benchmark route files", "[bench-route]") {
  SECTION("read back what was written") {
    const auto read = ParseRoute(RouteText({{-97.93, 110.061, 18.4, -165.25, -4.5}, {1, 2, 3, 4, 5}}));
    REQUIRE(read);
    REQUIRE(read->size() == 2);
    CHECK(read->front().x == Approx(-97.93));
    CHECK(read->front().y == Approx(110.061));
    CHECK(read->front().yaw_deg == Approx(-165.25));
    CHECK(read->back().pitch_deg == Approx(5.0));
  }
  SECTION("may have empty lines and Windows line ends") {
    CHECK(ParseRoute("")->empty());
    CHECK(ParseRoute("{1, 2, 3, 4, 5},\r\n\r\n  \n{2, 2, 3, 4, 5}")->size() == 2);
  }
  SECTION("are refused whole when a line isn't a point") {
    CHECK_FALSE(ParseRoute("{1, 2, 3, 4, 5},\n{1, 2, 3},\n"));
    CHECK_FALSE(ParseRoute("{1, 2, 3, 4, 5, 6},\n"));
    CHECK_FALSE(ParseRoute("hello\n"));
  }
}

TEST_CASE("Marking a benchmark route", "[bench-route]") {
  const Folder folder;
  RouteTool tool;

  SECTION("does nothing until a route is open") {
    tool.RequestMark();
    CHECK(tool.Step(0.0, At(0)).news == News::kNone);
    CHECK(tool.points().empty());
  }

  SECTION("keeps the points for the next time it is opened") {
    REQUIRE(tool.Open(folder.path, "lane").empty());
    Mark(tool, At(0));
    Mark(tool, At(10));
    REQUIRE(tool.Save());
    RouteTool later;
    REQUIRE(later.Open(folder.path, "lane").empty());
    REQUIRE(later.points().size() == 2);
    CHECK(later.points()[1].y == Approx(10.0));
    Mark(later, At(20));
    CHECK(later.points()[2].y == Approx(20.0));
    CHECK_FALSE(fs::exists(folder.path / "bench_route_lane.txt.tmp"));
  }

  SECTION("leaves a file it can't read alone") {
    fs::create_directories(folder.path);
    std::ofstream(folder.path / "bench_route_lane.txt") << "notes\n";
    CHECK_FALSE(tool.Open(folder.path, "lane").empty());
    CHECK_FALSE(tool.is_open());
    CHECK_FALSE(tool.Open(folder.path, "../lane").empty());
    CHECK_FALSE(tool.Open(folder.path, "").empty());
  }

  SECTION("refuses the same place twice, and takes marks back") {
    REQUIRE(tool.Open(folder.path, "lane").empty());
    tool.RequestUnmark();
    CHECK(tool.Step(0.0, At(0)).news == News::kNothingToUnmark);
    Mark(tool, At(0));
    Mark(tool, At(0), News::kAlreadyThere);
    Mark(tool, At(0, 90));  // the same place, looking elsewhere
    tool.RequestUnmark();
    const auto update = tool.Step(0.0, At(5));
    CHECK(update.news == News::kUnmarked);
    CHECK(update.point == 2);
    CHECK(update.points == 1);
    CHECK(update.save);
  }
}

TEST_CASE("Previewing a benchmark route", "[bench-route]") {
  const Folder folder;
  RouteTool tool;
  REQUIRE(tool.Open(folder.path, "lane").empty());
  Mark(tool, At(0));

  SECTION("needs two points") {
    tool.RequestPreview(10.0);
    const auto update = tool.Step(0.0, At(0));
    CHECK(update.news == News::kNeedsPoints);
    CHECK_FALSE(update.camera);
  }

  Mark(tool, At(10));
  Mark(tool, At(20));
  tool.RequestPreview(10.0);
  const auto first = tool.Step(100.0, At(77));
  CHECK(first.news == News::kPreviewStarted);
  REQUIRE(first.camera);
  CHECK(first.camera->y == Approx(0.0));  // the route's start, not the camera's

  SECTION("flies to the end by time, then marks go at the end") {
    CHECK(tool.Step(105.0, At(0)).camera->y == Approx(10.0).margin(0.05));
    CHECK(tool.previewing());
    CHECK(tool.Step(110.0, At(20)).news == News::kPreviewDone);
    CHECK_FALSE(tool.previewing());
    Mark(tool, At(30));
    CHECK(tool.points().back().y == Approx(30.0));
  }

  SECTION("puts the next marks on the stretch where it was stopped") {
    tool.Step(107.0, At(0));
    tool.RequestStop();
    CHECK(tool.Step(107.1, At(14)).news == News::kPreviewStopped);
    Mark(tool, At(14, 5));
    Mark(tool, At(16, 5));
    const auto points = tool.points();
    REQUIRE(points.size() == 5);
    CHECK(points[1].y == Approx(10.0));
    CHECK(points[2].y == Approx(14.0));
    CHECK(points[3].y == Approx(16.0));
    CHECK(points[4].y == Approx(20.0));
  }

  SECTION("ends when photo mode is left") {
    tool.Leave();
    CHECK_FALSE(tool.previewing());
    CHECK_FALSE(tool.Step(103.0, At(3)).camera);
  }

  SECTION("doesn't mark while it flies") {
    tool.RequestMark();
    tool.Step(103.0, At(3));
    CHECK(tool.points().size() == 3);
    CHECK(tool.Step(103.1, At(3)).news == News::kNone);
  }
}
