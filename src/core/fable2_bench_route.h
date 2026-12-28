// fable2_bench_route.h - marking a benchmark route by flying it
// (docs/feature/benchmark/technical.md).
//
// `f2 bench route <name>` opens a route. From then on, in photo mode, M marks
// where the camera is, Backspace takes the last mark back and P flies the
// route without measuring; `f2 bench mark`, `unmark` and `preview` do the same.
// Stopping a preview where it cuts a corner makes the next mark an extra point
// on that stretch.
//
// The route is kept in console/bench_route_<name>.txt, a point per line in the
// form the scene list in the code takes: {x, y, z, yaw, pitch},
//
// Standard library only, so tests/native/test_bench_route.cpp builds it alone.
#pragma once

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "fable2_bench_path.h"

namespace fable2::bench {

inline constexpr double kLapSeconds = 30.0;

inline std::string RouteText(const std::vector<CameraPoint>& points) {
  std::string text;
  for (const CameraPoint& p : points) {
    char line[160];
    std::snprintf(line, sizeof(line), "{%.3f, %.3f, %.3f, %.2f, %.2f},\n", p.x, p.y, p.z,
                  p.yaw_deg, p.pitch_deg);
    text += line;
  }
  return text;
}

// Nothing if any line isn't a point: half a route would fly somewhere else.
inline std::optional<std::vector<CameraPoint>> ParseRoute(const std::string& text) {
  std::vector<CameraPoint> points;
  std::istringstream lines(text);
  for (std::string line; std::getline(lines, line);) {
    for (char& c : line)
      if (c == '{' || c == '}' || c == ',') c = ' ';
    std::istringstream in(line);
    in >> std::ws;
    if (in.eof()) continue;
    CameraPoint p;
    std::string more;
    if (!(in >> p.x >> p.y >> p.z >> p.yaw_deg >> p.pitch_deg) || in >> more) return std::nullopt;
    points.push_back(p);
  }
  return points;
}

class RouteTool {
 public:
  enum class News { kNone, kMarked, kAlreadyThere, kUnmarked, kNothingToUnmark, kNeedsPoints,
                    kPreviewStarted, kPreviewDone, kPreviewStopped };

  // What one update of the free camera leads to.
  struct Update {
    News news = News::kNone;
    size_t point = 0, points = 0;       // the point it is about, counted from 1
    bool save = false;                  // the route changed: call Save()
    std::optional<CameraPoint> camera;  // a preview is flying: put the camera here
  };

  // Opens a route, with the points marked before. Says what went wrong, or
  // nothing.
  std::string Open(const std::filesystem::path& folder, const std::string& name) {
    const bool plain = !name.empty() && std::all_of(name.begin(), name.end(), [](unsigned char c) {
      return std::isalnum(c) || c == '_';
    });
    if (!plain) return "a route's name is letters, digits and _";
    const std::filesystem::path file = folder / ("bench_route_" + name + ".txt");
    std::vector<CameraPoint> points;
    std::error_code ec;
    if (std::filesystem::exists(file, ec)) {
      std::ifstream in(file, std::ios::binary);
      std::ostringstream text;
      text << in.rdbuf();
      const auto read = in ? ParseRoute(text.str()) : std::nullopt;
      if (!read) return "can't read " + file.filename().string();
      points = *read;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    file_ = file;
    points_ = std::move(points);
    next_ = points_.size();
    path_.reset();
    mark_ = unmark_ = stop_ = false;
    preview_ = 0.0;
    open_ = true;
    return {};
  }

  bool is_open() const { return open_; }
  std::vector<CameraPoint> points() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return points_;
  }

  // From any thread. The next Step carries them out.
  void RequestMark() { mark_ = true; }
  void RequestUnmark() { unmark_ = true; }
  void RequestPreview(double seconds = kLapSeconds) { preview_ = seconds; }
  void RequestStop() { stop_ = true; }
  bool previewing() const { return previewing_; }

  // Once per update of the free camera: `now` in seconds, `camera` where it is.
  Update Step(double now, const CameraPoint& camera) {
    std::lock_guard<std::mutex> lock(mutex_);
    Update out;
    if (!open_) return out;
    const bool mark = mark_.exchange(false), unmark = unmark_.exchange(false);
    const bool stop = stop_.exchange(false);
    const double preview = preview_.exchange(0.0);

    if (path_) {
      const double t = now - start_;
      if (stop || t >= path_->seconds()) {
        // Stopped on the way: the next mark goes on this stretch.
        next_ = t >= path_->seconds() ? points_.size() : path_->LegAt(t) + 1;
        out.news = t >= path_->seconds() ? News::kPreviewDone : News::kPreviewStopped;
        out.point = next_;
        path_.reset();
        previewing_ = false;
      } else {
        out.camera = path_->At(t);
      }
    } else if (preview > 0.0) {
      if (points_.size() < 2) {
        out.news = News::kNeedsPoints;
      } else {
        path_.emplace(points_, preview);
        start_ = now;
        previewing_ = true;
        out.camera = path_->At(0.0);
        out.news = News::kPreviewStarted;
      }
    } else if (mark) {
      // A second mark in the same place adds nothing and would throw off the
      // count of the legs.
      const bool before = next_ > 0 && Same(points_[next_ - 1], camera);
      const bool there = before || (next_ < points_.size() && Same(points_[next_], camera));
      if (!there) {
        points_.insert(points_.begin() + static_cast<std::ptrdiff_t>(next_), camera);
        ++next_;
        out.save = true;
      }
      out.news = there ? News::kAlreadyThere : News::kMarked;
      out.point = there && !before ? next_ + 1 : next_;
    } else if (unmark) {
      if (next_ > 0) {
        out.point = next_--;
        points_.erase(points_.begin() + static_cast<std::ptrdiff_t>(next_));
        out.save = true;
      }
      out.news = out.save ? News::kUnmarked : News::kNothingToUnmark;
    }
    out.points = points_.size();
    return out;
  }

  // Photo mode was left: a preview ends there.
  void Leave() {
    std::lock_guard<std::mutex> lock(mutex_);
    path_.reset();
    previewing_ = false;
    next_ = points_.size();
    mark_ = unmark_ = stop_ = false;
    preview_ = 0.0;
  }

  // Not from a guest thread: it writes a file. The points are read under the
  // same lock as the write, so two saves can't end with the older route.
  bool Save() const {
    std::lock_guard<std::mutex> saving(save_mutex_);
    std::filesystem::path file;
    std::string text;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      file = file_;
      text = RouteText(points_);
    }
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    std::filesystem::path temp = file;
    temp += ".tmp";
    {
      std::ofstream f(temp, std::ios::binary | std::ios::trunc);
      f << text;
      if (!f.flush()) return false;
    }
    std::filesystem::rename(temp, file, ec);
    return !ec;
  }

 private:
  static bool Same(const CameraPoint& a, const CameraPoint& b) {
    return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z) < 0.01 &&
           std::fabs(std::remainder(a.yaw_deg - b.yaw_deg, 360.0)) < 0.1 &&
           std::fabs(a.pitch_deg - b.pitch_deg) < 0.1;
  }

  mutable std::mutex mutex_, save_mutex_;
  std::filesystem::path file_;
  std::vector<CameraPoint> points_;
  size_t next_ = 0;  // where the next mark goes
  std::optional<CameraPath> path_;
  double start_ = 0.0;
  std::atomic<bool> open_{false}, previewing_{false};
  std::atomic<bool> mark_{false}, unmark_{false}, stop_{false};
  std::atomic<double> preview_{0.0};
};

inline RouteTool& route_tool() {
  static RouteTool tool;
  return tool;
}

}  // namespace fable2::bench
