// fable2_bench_metrics.h - the results of the in-game benchmark, and how two
// runs compare (docs/feature/benchmark/technical.md).
//
// A run plays one scene. The scene has one or more parts ("frozen", or
// "frozen-10" and "living-10" with ten people), and each part is flown in one or
// more laps. This header:
//
//   - collects a part's frames lap by lap, and drops a lap that was disturbed
//     (PartRecorder);
//   - keeps a run's numbers, build and settings (RunResult);
//   - writes a run to <benchmarks>/<yyyyMMdd-HHmmss>/result.json and finds the
//     newest earlier run of the same scene (SaveRun, LoadPrevious);
//   - says how two runs differ and whether that means anything (CompareRuns).
//
// The frame maths is fable2_perf_metrics.h's, so a benchmark and the session
// log give the same numbers for the same frames.
//
// Standard library only, so tests/native/test_bench_metrics.cpp builds it alone.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "fable2_perf_metrics.h"

namespace fable2::bench {

inline constexpr int kFormat = 1;
inline constexpr const char* kResultFile = "result.json";

// How large a difference between two runs has to be before it means something,
// as a share of the previous value. Measured over restarts of the same scene
// (technical.md, "What the table should call noise"). Most launches agree within
// the first limit. Now and then one is faster from start to end by itself, by up
// to 7.8% (1% low: 12.6%), so a difference between the two limits needs a second
// run.
inline constexpr double kAvgNoise = 0.03;
inline constexpr double kAvgSmall = 0.08;
inline constexpr double kLow1Noise = 0.09;
inline constexpr double kLow1Small = 0.13;

// --- Results ------------------------------------------------------------------

struct PartResult {
  std::string id;  // "frozen", or PartId()
  int laps = 0;
  perf::FrameStats stats;
  double draws_per_frame = -1.0;
  std::string limited_by;  // perf::LimitedBy's ids
};

struct RunResult {
  bool complete = false;  // false for a cancelled or failed run
  std::string started;    // yyyyMMdd-HHmmss, also the folder's name
  std::string scene;
  int scene_version = 0;  // raised whenever the scene, route or cast changes
  std::string version;    // a release's version, "" for a local build
  std::string commit;     // the commit it was built from, "-dirty" with local changes
  std::string renderer;
  std::vector<std::pair<std::string, std::string>> settings;  // cvar name, value
  double load_seconds = -1.0;  // to load the area; -1 when it isn't known
  std::vector<PartResult> parts;
};

// The name of a part of a scene with people: "frozen-10", "living-10".
inline std::string PartId(bool living, int people) {
  return (living ? "living-" : "frozen-") + std::to_string(people);
}

// What the people in a part cost, against the same part with nobody there.
struct CrowdCost {
  double fps = 0.0;  // of the FPS with nobody there: -0.10 is 10% less
  double ms = 0.0;   // more per frame
};
// Nothing for a part without people, or when there is nothing to compare with.
inline std::optional<CrowdCost> CostOfCrowd(const RunResult& run, const PartResult& part) {
  const std::string empty = part.id.substr(0, part.id.find('-')) + "-0";
  if (part.id == empty || !(part.stats.avg_fps > 0.0)) return std::nullopt;
  for (const PartResult& other : run.parts) {
    if (other.id != empty || !(other.stats.avg_fps > 0.0)) continue;
    return CrowdCost{part.stats.avg_fps / other.stats.avg_fps - 1.0,
                     1000.0 / part.stats.avg_fps - 1000.0 / other.stats.avg_fps};
  }
  return std::nullopt;
}

// Collects one part's frames. Frames count only once their lap has ended
// undisturbed, so a lap interrupted by alt-tab or a menu leaves nothing behind.
class PartRecorder {
 public:
  void AddFrame(const perf::ZoneMeans& zones, uint32_t draws) {
    const bool stutter = detector_.Add(zones.frame_ms);
    lap_.frame_ms.push_back(zones.frame_ms);
    lap_.draws += draws;
    Sum(lap_.zones, zones);
    if (stutter) {
      ++lap_.stutters;
      lap_.stutter_ms += zones.frame_ms;
    }
  }

  // Ends the lap: keeps its frames, or drops them when it was disturbed.
  void EndLap(bool keep) {
    if (keep && !lap_.frame_ms.empty()) {
      total_.frame_ms.insert(total_.frame_ms.end(), lap_.frame_ms.begin(), lap_.frame_ms.end());
      total_.draws += lap_.draws;
      total_.stutters += lap_.stutters;
      total_.stutter_ms += lap_.stutter_ms;
      Sum(total_.zones, lap_.zones);
      ++laps_;
    }
    lap_ = {};
    // The next lap starts somewhere else, so its first frames must not be
    // judged against this lap's last ones.
    detector_ = {};
  }

  int laps() const { return laps_; }

  PartResult Result(std::string id) const {
    PartResult out;
    out.id = std::move(id);
    out.laps = laps_;
    out.stats = perf::ComputeStats(total_.frame_ms, total_.stutters, total_.stutter_ms, 0.0);
    if (!total_.frame_ms.empty()) {
      const double n = static_cast<double>(total_.frame_ms.size());
      out.draws_per_frame = static_cast<double>(total_.draws) / n;
      perf::ZoneMeans mean = total_.zones;
      mean.frame_ms /= n;
      mean.limiter_ms /= n;
      mean.reg_wait_ms /= n;
      mean.fence_wait_ms /= n;
      mean.idle_ms /= n;
      mean.pipeline_wait_ms /= n;
      out.limited_by = perf::LimitedBy(mean);
    }
    return out;
  }

 private:
  struct Frames {
    std::vector<double> frame_ms;
    uint64_t draws = 0;
    uint64_t stutters = 0;
    double stutter_ms = 0.0;
    perf::ZoneMeans zones;  // sums
  };

  static void Sum(perf::ZoneMeans& to, const perf::ZoneMeans& add) {
    to.frame_ms += add.frame_ms;
    to.limiter_ms += add.limiter_ms;
    to.reg_wait_ms += add.reg_wait_ms;
    to.fence_wait_ms += add.fence_wait_ms;
    to.idle_ms += add.idle_ms;
    to.pipeline_wait_ms += add.pipeline_wait_ms;
  }

  Frames lap_, total_;
  perf::StutterDetector detector_;
  int laps_ = 0;
};

// --- Comparison ---------------------------------------------------------------

enum class Verdict {
  kNone,         // nothing to compare with
  kNoise,        // too small to mean anything
  kSmallBetter,  // may be real: run again to confirm
  kSmallWorse,
  kBetter,
  kWorse,
};

struct Delta {
  double change = 0.0;  // of the previous value: 0.10 is 10% more
  Verdict verdict = Verdict::kNone;
};

// Compares two FPS values (more is better). Below `noise` the difference means
// nothing, from there to `small_change` it needs a second run.
inline Delta CompareFps(double current, double previous, double noise, double small_change) {
  Delta out;
  if (!(current > 0.0) || !(previous > 0.0)) return out;
  out.change = (current - previous) / previous;
  const double size = std::fabs(out.change);
  const bool better = out.change > 0.0;
  if (size < noise) {
    out.verdict = Verdict::kNoise;
  } else if (size < small_change) {
    out.verdict = better ? Verdict::kSmallBetter : Verdict::kSmallWorse;
  } else {
    out.verdict = better ? Verdict::kBetter : Verdict::kWorse;
  }
  return out;
}

struct PartComparison {
  std::string id;
  PartResult current;
  std::optional<PartResult> previous;
  Delta avg;
  Delta low1;
};

struct Change {
  std::string name;  // a cvar, or "version", "commit", "renderer"
  std::string previous;
  std::string current;
};

struct Comparison {
  std::vector<PartComparison> parts;  // the current run's, in its order
  std::vector<Change> changes;        // what else differs between the runs
};

inline Comparison CompareRuns(const RunResult& current, const std::optional<RunResult>& previous) {
  Comparison out;
  for (const PartResult& part : current.parts) {
    PartComparison c;
    c.id = part.id;
    c.current = part;
    if (previous) {
      for (const PartResult& old : previous->parts) {
        if (old.id != part.id) continue;
        c.previous = old;
        c.avg = CompareFps(part.stats.avg_fps, old.stats.avg_fps, kAvgNoise, kAvgSmall);
        c.low1 = CompareFps(part.stats.low1_fps, old.stats.low1_fps, kLow1Noise, kLow1Small);
        break;
      }
    }
    out.parts.push_back(std::move(c));
  }
  if (!previous) return out;

  auto add = [&out](std::string_view name, const std::string& before, const std::string& now) {
    if (before != now) out.changes.push_back({std::string(name), before, now});
  };
  add("version", previous->version, current.version);
  add("commit", previous->commit, current.commit);
  add("renderer", previous->renderer, current.renderer);
  for (const auto& [name, value] : current.settings) {
    // A setting the older run didn't record isn't a change the player made.
    for (const auto& [old_name, old_value] : previous->settings) {
      if (old_name == name) add(name, old_value, value);
    }
  }
  return out;
}

// --- JSON ---------------------------------------------------------------------

inline std::string RunJson(const RunResult& run) {
  using perf::JsonNumber;
  using perf::JsonString;
  std::string j = "{\n";
  j += "  \"format\": " + std::to_string(kFormat) + ",\n";
  j += "  \"complete\": " + std::string(run.complete ? "true" : "false") + ",\n";
  j += "  \"started\": " + JsonString(run.started) + ",\n";
  j += "  \"scene\": " + JsonString(run.scene) + ",\n";
  j += "  \"scene_version\": " + std::to_string(run.scene_version) + ",\n";
  j += "  \"build\": {\"version\": " + JsonString(run.version) +
       ", \"commit\": " + JsonString(run.commit) + ", \"renderer\": " + JsonString(run.renderer) +
       "},\n";
  j += "  \"settings\": {";
  for (size_t i = 0; i < run.settings.size(); ++i) {
    j += (i ? ", " : "") + JsonString(run.settings[i].first) + ": " +
         JsonString(run.settings[i].second);
  }
  j += "},\n  \"load_seconds\": " + JsonNumber(run.load_seconds);
  j += ",\n  \"parts\": [";
  for (size_t i = 0; i < run.parts.size(); ++i) {
    const PartResult& p = run.parts[i];
    j += (i ? ",\n    " : "\n    ");
    j += "{\"id\": " + JsonString(p.id) + ", \"laps\": " + std::to_string(p.laps) +
         ", \"draws_per_frame\": " + JsonNumber(p.draws_per_frame) +
         ", \"limited_by\": " + JsonString(p.limited_by) + ", \"stats\": " + perf::StatsJson(p.stats) +
         "}";
  }
  j += run.parts.empty() ? "]\n}\n" : "\n  ]\n}\n";
  return j;
}

namespace detail {

// A small JSON reader for the files RunJson writes. It takes any valid JSON,
// and says no to anything else: a result cut off by a crash must read as "no
// result", never as zeros.
struct JsonValue {
  enum class Kind { kNull, kBool, kNumber, kString, kArray, kObject } kind = Kind::kNull;
  bool boolean = false;
  double number = 0.0;
  std::string text;
  std::vector<JsonValue> items;
  std::vector<std::pair<std::string, JsonValue>> members;

  // clang with libstdc++ needs it declared: the pair above asks for it before
  // the pair itself is complete.
  JsonValue() = default;

  const JsonValue* Find(std::string_view name) const {
    for (const auto& [key, value] : members) {
      if (key == name) return &value;
    }
    return nullptr;
  }
};

class JsonReader {
 public:
  static std::optional<JsonValue> Read(std::string_view text) {
    JsonReader reader(text);
    JsonValue value;
    if (!reader.Value(value, 0)) return std::nullopt;
    reader.Space();
    if (reader.at_ != text.size()) return std::nullopt;
    return value;
  }

 private:
  static constexpr int kMaxDepth = 16;

  explicit JsonReader(std::string_view text) : text_(text) {}

  void Space() {
    while (at_ < text_.size() && std::string_view(" \t\r\n").find(text_[at_]) != std::string_view::npos)
      ++at_;
  }
  bool Take(char c) {
    Space();
    if (at_ >= text_.size() || text_[at_] != c) return false;
    ++at_;
    return true;
  }
  bool Word(std::string_view word) {
    if (text_.substr(at_, word.size()) != word) return false;
    at_ += word.size();
    return true;
  }

  bool Value(JsonValue& out, int depth) {
    if (depth > kMaxDepth) return false;
    Space();
    if (at_ >= text_.size()) return false;
    switch (text_[at_]) {
      case '{': return Object(out, depth);
      case '[': return Array(out, depth);
      case '"': out.kind = JsonValue::Kind::kString; return String(out.text);
      case 't': out.kind = JsonValue::Kind::kBool; out.boolean = true; return Word("true");
      case 'f': out.kind = JsonValue::Kind::kBool; return Word("false");
      case 'n': return Word("null");
      default: return Number(out);
    }
  }

  bool Object(JsonValue& out, int depth) {
    out.kind = JsonValue::Kind::kObject;
    ++at_;
    if (Take('}')) return true;
    do {
      Space();
      std::pair<std::string, JsonValue> member;
      if (!String(member.first) || !Take(':') || !Value(member.second, depth + 1)) return false;
      out.members.push_back(std::move(member));
    } while (Take(','));
    return Take('}');
  }

  bool Array(JsonValue& out, int depth) {
    out.kind = JsonValue::Kind::kArray;
    ++at_;
    if (Take(']')) return true;
    do {
      out.items.emplace_back();
      if (!Value(out.items.back(), depth + 1)) return false;
    } while (Take(','));
    return Take(']');
  }

  bool Number(JsonValue& out) {
    const size_t from = at_;
    while (at_ < text_.size() && std::string_view("+-.eE0123456789").find(text_[at_]) != std::string_view::npos)
      ++at_;
    if (at_ == from) return false;
    const std::string digits(text_.substr(from, at_ - from));
    char* end = nullptr;
    out.kind = JsonValue::Kind::kNumber;
    out.number = std::strtod(digits.c_str(), &end);
    return end == digits.c_str() + digits.size() && std::isfinite(out.number);
  }

  bool String(std::string& out) {
    if (at_ >= text_.size() || text_[at_] != '"') return false;
    for (++at_; at_ < text_.size(); ++at_) {
      const char c = text_[at_];
      if (c == '"') {
        ++at_;
        return true;
      }
      if (c != '\\') {
        out += c;
        continue;
      }
      if (++at_ >= text_.size()) return false;
      switch (text_[at_]) {
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': {
          // JsonString only escapes control characters this way.
          const std::string hex(text_.substr(at_ + 1, 4));
          char* end = nullptr;
          const unsigned long code = std::strtoul(hex.c_str(), &end, 16);
          if (hex.size() != 4 || end != hex.c_str() + 4 || code > 0x7F) return false;
          out += static_cast<char>(code);
          at_ += 4;
          break;
        }
        case '"': case '\\': case '/': out += text_[at_]; break;
        default: return false;
      }
    }
    return false;
  }

  std::string_view text_;
  size_t at_ = 0;
};

inline std::string Text(const JsonValue& in, std::string_view name) {
  const JsonValue* v = in.Find(name);
  return v && v->kind == JsonValue::Kind::kString ? v->text : std::string();
}
// -1 for a missing number or null, as FrameStats has it.
inline double Num(const JsonValue& in, std::string_view name) {
  const JsonValue* v = in.Find(name);
  return v && v->kind == JsonValue::Kind::kNumber ? v->number : -1.0;
}
inline uint64_t Count(const JsonValue& in, std::string_view name) {
  return static_cast<uint64_t>(std::max(0.0, Num(in, name)));
}

}  // namespace detail

// A run from its JSON, or nothing when the text is damaged, of another format,
// or lacks what a comparison needs.
inline std::optional<RunResult> ParseRun(std::string_view text) {
  using detail::JsonValue;
  const std::optional<JsonValue> root = detail::JsonReader::Read(text);
  if (!root || root->kind != JsonValue::Kind::kObject) return std::nullopt;
  if (detail::Num(*root, "format") != kFormat) return std::nullopt;
  RunResult run;
  if (const JsonValue* v = root->Find("complete")) run.complete = v->boolean;
  run.started = detail::Text(*root, "started");
  run.scene = detail::Text(*root, "scene");
  run.scene_version = static_cast<int>(detail::Num(*root, "scene_version"));
  if (run.scene.empty() || run.started.empty()) return std::nullopt;
  if (const JsonValue* build = root->Find("build")) {
    run.version = detail::Text(*build, "version");
    run.commit = detail::Text(*build, "commit");
    run.renderer = detail::Text(*build, "renderer");
  }
  if (const JsonValue* settings = root->Find("settings")) {
    for (const auto& [name, value] : settings->members) run.settings.emplace_back(name, value.text);
  }
  run.load_seconds = detail::Num(*root, "load_seconds");
  const JsonValue* parts = root->Find("parts");
  if (!parts) return std::nullopt;
  for (const JsonValue& in : parts->items) {
    PartResult part;
    part.id = detail::Text(in, "id");
    part.laps = static_cast<int>(detail::Count(in, "laps"));
    part.draws_per_frame = detail::Num(in, "draws_per_frame");
    part.limited_by = detail::Text(in, "limited_by");
    const JsonValue* stats = in.Find("stats");
    if (part.id.empty() || !stats) return std::nullopt;
    perf::FrameStats& s = part.stats;
    s.frames = detail::Count(*stats, "frames");
    s.seconds = std::max(0.0, detail::Num(*stats, "seconds"));
    s.avg_fps = detail::Num(*stats, "avg_fps");
    s.low1_fps = detail::Num(*stats, "low1_fps");
    s.low01_fps = detail::Num(*stats, "low01_fps");
    s.p50_ms = detail::Num(*stats, "p50_ms");
    s.p99_ms = detail::Num(*stats, "p99_ms");
    s.max_ms = detail::Num(*stats, "max_ms");
    s.stddev_ms = detail::Num(*stats, "stddev_ms");
    s.stutters = detail::Count(*stats, "stutters");
    s.stutters_per_min = detail::Num(*stats, "stutters_per_min");
    s.stutter_time_share = detail::Num(*stats, "stutter_time_share");
    s.pacing_share = detail::Num(*stats, "pacing_share");
    run.parts.push_back(std::move(part));
  }
  return run;
}

// --- Files --------------------------------------------------------------------

// Writes <benchmarks>/<run.started>/result.json, next to the file first and
// then moved over it, so a crash never leaves half a result.
inline bool SaveRun(const std::filesystem::path& benchmarks, const RunResult& run) {
  std::error_code ec;
  const std::filesystem::path folder = benchmarks / run.started;
  std::filesystem::create_directories(folder, ec);
  if (ec) return false;
  const std::filesystem::path temp = folder / (std::string(kResultFile) + ".tmp");
  {
    std::ofstream file(temp, std::ios::binary | std::ios::trunc);
    file << RunJson(run);
    if (!file.flush()) return false;
  }
  std::filesystem::rename(temp, folder / kResultFile, ec);
  return !ec;
}

// The newest finished run before `current` of the same scene and scene
// version. Damaged and unfinished results are passed over.
inline std::optional<RunResult> LoadPrevious(const std::filesystem::path& benchmarks,
                                             const RunResult& current) {
  std::error_code ec;
  std::vector<std::string> names;
  for (auto it = std::filesystem::directory_iterator(benchmarks, ec);
       !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
    // Not string(): that throws on a name the system's code page doesn't have.
    const std::u8string file = it->path().filename().u8string();
    std::string name(file.begin(), file.end());
    // The names sort by time. Anything else in the folder isn't a run.
    if (name.size() == current.started.size() && name < current.started &&
        name.find_first_not_of("0123456789-") == std::string::npos)
      names.push_back(std::move(name));
  }
  std::sort(names.rbegin(), names.rend());
  for (const std::string& name : names) {
    std::ifstream file(benchmarks / name / kResultFile, std::ios::binary);
    if (!file) continue;
    const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    std::optional<RunResult> run = ParseRun(text);
    if (run && run->complete && run->scene == current.scene &&
        run->scene_version == current.scene_version)
      return run;
  }
  return std::nullopt;
}

}  // namespace fable2::bench
