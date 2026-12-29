// fable2_bench_view.h - a benchmark's result as the player reads it: Current,
// Previous, Difference (docs/feature/benchmark/technical.md). bench_dialog.h
// draws it.
//
// A tour is one page. The test with people has two, for the world standing
// still and moving, each with a row per number of guards.
//
// Standard library only, so tests/native/test_bench_menu.cpp builds it alone.
#pragma once

#include <cstdio>
#include <functional>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "fable2_bench_metrics.h"
#include "fable2_bench_run.h"

namespace fable2::bench {

struct Row {
  std::string label;
  std::string current, previous, difference;  // all empty: a heading
  Verdict verdict = Verdict::kNone;
};

struct ResultsPage {
  std::string name;  // empty when there is only one
  std::vector<Row> rows;
};

struct ResultsView {
  std::string title;
  std::vector<ResultsPage> pages;
  std::vector<std::string> notes;
};

// Text from locales.txt, with its {0}-style places filled in.
using Translate = std::function<std::string(std::string_view, std::initializer_list<std::string_view>)>;

namespace detail {

inline std::string Number(double value, int decimals, bool sign = false) {
  char text[48];
  std::snprintf(text, sizeof(text), sign ? "%+.*f" : "%.*f", decimals, value);
  return text;
}

class ViewBuilder {
 public:
  ViewBuilder(const Scene& scene, const RunResult& run, const std::optional<RunResult>& previous,
              const Translate& tr)
      : scene_(scene), run_(run), previous_(previous), tr_(tr), compared_(CompareRuns(run, previous)) {}

  ResultsView Build() {
    ResultsView view;
    view.title = tr_("Game_Benchmark_Title", {tr_(scene_.name_key, {})});
    if (scene_.crowd.empty()) {
      view.pages.push_back({{}, TourRows()});
    } else {
      view.pages.push_back({tr_("Game_Benchmark_Page_Frozen", {}), CrowdRows(false)});
      view.pages.push_back({tr_("Game_Benchmark_Page_Living", {}), CrowdRows(true)});
    }
    view.notes = Notes();
    return view;
  }

 private:
  static constexpr const char* kNothing = "-";

  std::string Percent(const Delta& delta) const {
    std::string text = Number(100.0 * delta.change, 1, true) + "%";
    switch (delta.verdict) {
      case Verdict::kNone: return kNothing;
      case Verdict::kNoise: return text + "  " + tr_("Game_Benchmark_Verdict_Noise", {});
      case Verdict::kSmallBetter:
      case Verdict::kSmallWorse: return text + "  " + tr_("Game_Benchmark_Verdict_Again", {});
      case Verdict::kBetter: return text + "  " + tr_("Game_Benchmark_Verdict_Better", {});
      case Verdict::kWorse: return text + "  " + tr_("Game_Benchmark_Verdict_Worse", {});
    }
    return text;
  }

  Row FpsRow(std::string label, double now, std::optional<double> before, const Delta& delta) const {
    return {std::move(label), Number(now, 1), before ? Number(*before, 1) : kNothing, Percent(delta),
            delta.verdict};
  }
  Row Average(std::string label, const PartComparison& part) const {
    return FpsRow(std::move(label), part.current.stats.avg_fps,
                  part.previous ? std::optional(part.previous->stats.avg_fps) : std::nullopt, part.avg);
  }
  Row Low1(std::string label, const PartComparison& part) const {
    return FpsRow(std::move(label), part.current.stats.low1_fps,
                  part.previous ? std::optional(part.previous->stats.low1_fps) : std::nullopt, part.low1);
  }
  // These vary by chance, or are a cost rather than a score: no verdict.
  Row Milliseconds(std::string label, double now, std::optional<double> before, int decimals) const {
    auto ms = [&](double value, bool sign) {
      return tr_("Game_Benchmark_Milliseconds", {Number(value, decimals, sign)});
    };
    return {std::move(label), ms(now, false), before ? ms(*before, false) : kNothing,
            before ? ms(now - *before, true) : kNothing};
  }
  std::string Limit(const std::string& id) const {
    return id.empty() ? kNothing : tr_("Game_Benchmark_Limit_" + id, {});
  }

  Row LoadRow() const {
    const double now = run_.load_seconds, before = previous_ ? previous_->load_seconds : -1.0;
    auto seconds = [&](double value, bool sign) {
      return tr_("Game_Benchmark_Seconds", {Number(value, 1, sign)});
    };
    return {tr_("Game_Benchmark_Row_Load", {}), now < 0.0 ? kNothing : seconds(now, false),
            before < 0.0 ? kNothing : seconds(before, false),
            now < 0.0 || before < 0.0 ? kNothing : seconds(now - before, true)};
  }

  std::vector<Row> TourRows() const {
    std::vector<Row> rows;
    for (const PartComparison& part : compared_.parts) {
      const auto& now = part.current;
      const auto& before = part.previous;
      rows.push_back(Average(tr_("Game_Benchmark_Row_Average", {}), part));
      rows.push_back(Low1(tr_("Game_Benchmark_Row_Low1", {}), part));
      rows.push_back(Milliseconds(tr_("Game_Benchmark_Row_Slowest", {}), now.stats.max_ms,
                                  before ? std::optional(before->stats.max_ms) : std::nullopt, 1));
      rows.push_back({tr_("Game_Benchmark_Row_Stutters", {}), std::to_string(now.stats.stutters),
                      before ? std::to_string(before->stats.stutters) : kNothing,
                      before ? Number(double(now.stats.stutters) - double(before->stats.stutters), 0, true)
                             : kNothing});
      rows.push_back({tr_("Game_Benchmark_Row_Limit", {}), Limit(now.limited_by),
                      before ? Limit(before->limited_by) : kNothing, {}});
    }
    rows.push_back(LoadRow());
    return rows;
  }

  std::vector<Row> CrowdRows(bool living) const {
    std::vector<Row> average, cost, low1;
    average.push_back(Row{tr_("Game_Benchmark_Row_Average", {})});
    cost.push_back(Row{tr_("Game_Benchmark_Row_Cost", {})});
    low1.push_back(Row{tr_("Game_Benchmark_Row_Low1", {})});
    for (const int people : scene_.crowd) {
      const std::string guards = tr_("Game_Benchmark_Row_Guards", {std::to_string(people)});
      for (const PartComparison& part : compared_.parts) {
        if (part.id != PartId(living, people)) continue;
        average.push_back(Average(guards, part));
        low1.push_back(Low1(guards, part));
        if (const auto now = CostOfCrowd(run_, part.current)) {
          std::optional<double> before;
          if (previous_ && part.previous)
            if (const auto old = CostOfCrowd(*previous_, *part.previous)) before = old->ms;
          cost.push_back(Milliseconds(guards, now->ms, before, 2));
        }
      }
    }
    average.insert(average.end(), cost.begin(), cost.end());
    average.insert(average.end(), low1.begin(), low1.end());
    return average;
  }

  std::string ChangeText(const Change& change) const {
    std::string name = change.name;
    if (name == "version" || name == "commit") name = tr_("Game_Benchmark_Change_Build", {});
    if (name == "renderer") name = tr_("Game_Benchmark_Change_Renderer", {});
    auto value = [](const std::string& text) { return text.empty() ? std::string(kNothing) : text; };
    return tr_("Game_Benchmark_Change", {name, value(change.previous), value(change.current)});
  }

  std::vector<std::string> Notes() const {
    std::vector<std::string> notes;
    if (!previous_) {
      notes.push_back(tr_("Game_Benchmark_Note_First", {}));
    } else if (compared_.changes.empty()) {
      notes.push_back(tr_("Game_Benchmark_Note_Same", {}));
    } else {
      constexpr size_t kShown = 3;
      std::string list;
      for (size_t i = 0; i < compared_.changes.size() && i < kShown; ++i)
        list += (i ? ", " : "") + ChangeText(compared_.changes[i]);
      if (compared_.changes.size() > kShown)
        list += " " + tr_("Game_Benchmark_Note_More", {std::to_string(compared_.changes.size() - kShown)});
      notes.push_back(tr_("Game_Benchmark_Note_Changed", {list}));
    }
    bool again = false;
    for (const PartComparison& part : compared_.parts)
      for (const Verdict verdict : {part.avg.verdict, part.low1.verdict})
        again |= verdict == Verdict::kSmallBetter || verdict == Verdict::kSmallWorse;
    if (again) notes.push_back(tr_("Game_Benchmark_Note_Again", {}));
    if (scene_.living) notes.push_back(tr_("Game_Benchmark_Note_Living", {}));
    if (!scene_.crowd.empty()) notes.push_back(tr_("Game_Benchmark_Note_Frozen", {}));
    return notes;
  }

  const Scene& scene_;
  const RunResult& run_;
  const std::optional<RunResult>& previous_;
  const Translate& tr_;
  const Comparison compared_;
};

}  // namespace detail

inline ResultsView BuildResults(const Scene& scene, const RunResult& run,
                                const std::optional<RunResult>& previous, const Translate& tr) {
  return detail::ViewBuilder(scene, run, previous, tr).Build();
}

}  // namespace fable2::bench
