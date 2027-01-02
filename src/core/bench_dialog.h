// fable_2 - The benchmark on screen (docs/feature/benchmark/technical.md), in the
// game's own typeface and the look of the difficulty cards: which test to play,
// what a run is doing, and the results.
//
// During a lap the text never changes, so it costs the same in every run.
#pragma once

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <imgui.h>
#include <rex/logging/log_category.h>
#include <rex/ui/ui_system.h>

#include "device_routing.h"  // PromptPlayerIndex: whose device the prompts follow
#include "fable2_bench.h"
#include "fable2_bench_menu.h"
#include "fable2_bench_scenes.h"
#include "fable2_bench_state.h"
#include "fable2_config.h"
#include "fable2_fit_window.h"
#include "fable2_perf_state.h"
#include "hotfunc/difficulty/difficulty.h"  // New Game's cards
#include "photo_mode_font.h"
#include "photo_mode_icons.h"
#include "prompt_labels.h"

namespace fable2::bench {

class BenchDialog final : public rex::ui::DialogBase {
 public:
  explicit BenchDialog(std::filesystem::path game_root) : game_root_(std::move(game_root)) {}

 protected:
  // Only while one of its screens or a benchmark's text shows, so that it does not keep the window
  // repainting.
  bool NeedsContinuousPaint() const override {
    return Running() || menu().screen() != Screen::kNone || !run_state().text().line.empty();
  }

  // Always true: false would remove the dialog for good.
  bool Draw(ImGuiIO& io) override {
    uint32_t width = 0, height = 0;
    if (fable2::fitwindow::WindowSize(width, height)) run_state().NoteWindow(width, height);
    dl_ = ImGui::GetForegroundDrawList();
    width_ = io.DisplaySize.x;
    height_ = io.DisplaySize.y;
    // One 720p pixel, but never so large that the table is wider than the window.
    unit_ = std::max(0.2f, std::min(height_ / 720.0f, width_ / (kTableW + 40.0f)));

    const Screen screen = menu().screen();
    if (screen != seen_) {
      seen_ = screen;
      selected_ = 0;
    }
    switch (screen) {
      case Screen::kPick: Pick(); return true;
      case Screen::kResults: Results(); return true;
      case Screen::kWaiting: WaitForSave(); break;
      case Screen::kNone: break;
    }
    RunText();
    return true;
  }

 private:
  static constexpr ImU32 kCream = IM_COL32(240, 230, 204, 255);
  static constexpr ImU32 kCreamDim = IM_COL32(196, 184, 156, 255);
  static constexpr ImU32 kGold = IM_COL32(218, 182, 98, 255);
  static constexpr ImU32 kGreen = IM_COL32(150, 205, 120, 255);
  static constexpr ImU32 kRed = IM_COL32(226, 122, 100, 255);
  static constexpr float kLarge = 32.0f, kNormal = 27.0f, kSmall = 24.0f;  // the font's sizes
  static constexpr float kTableW = 940.0f;

  static std::string Tr(std::string_view id) { return detail::Tr(id); }
  float X(float units) const { return units * unit_; }

  // --- Which test? ---
  void Pick() {
    const std::vector<Scene> scenes = Scenes();
    const int count = static_cast<int>(scenes.size());
    selected_ = std::clamp(selected_ + menu().MovedY(), 0, std::max(0, count - 1));
    menu().MovedX();
    if (menu().Back() || count == 0) {
      run_state().SetText({});
      menu().Open(Screen::kNone);
      return;
    }
    if (menu().Chosen()) {
      waiting_for_ = scenes[selected_].id;
      REXSYS_INFO("[bench] chosen in the menu: {}", waiting_for_);
      run_state().SetText({detail::Title(scenes[selected_]), Tr("Game_Benchmark_Waiting"),
                           Tr("Game_Benchmark_Waiting_Hint")});
      menu().Open(Screen::kWaiting);
      return;
    }

    constexpr float kRowH = 92.0f, kGap = 16.0f, kRowW = 640.0f;
    constexpr int kShown = 4;  // more don't fit: the list scrolls
    const int shown = std::min(count, kShown);
    const int first = std::clamp(selected_ - kShown / 2, 0, count - shown);
    const float cx = width_ * 0.5f;
    float y = height_ * 0.5f - X((kRowH + kGap) * shown * 0.5f + 90.0f);
    dl_->AddRectFilled(ImVec2(0, 0), ImVec2(width_, height_), IM_COL32(0, 0, 0, 180));
    std::string title = Tr("Game_Benchmark_Menu_Title");
    if (count > shown) title += "  (" + std::to_string(selected_ + 1) + "/" + std::to_string(count) + ")";
    Centred(cx, y, kLarge, kCream, title);
    y += X(60.0f);
    for (int i = first; i < first + shown; ++i) {
      const bool on = i == selected_;
      const ImVec2 p0(cx - X(kRowW * 0.5f), y), p1(cx + X(kRowW * 0.5f), y + X(kRowH));
      dl_->AddRectFilled(p0, p1, IM_COL32(28, 22, 14, 235), X(8.0f));
      dl_->AddRect(p0, p1, on ? kGold : IM_COL32(196, 184, 156, 110), X(8.0f), 0,
                   std::max(1.0f, X(on ? 3.0f : 1.4f)));
      Centred(cx, y + X(14.0f), kNormal, on ? kGold : kCream, Tr(scenes[i].name_key));
      Centred(cx, y + X(50.0f), kSmall, kCreamDim, Tr(std::string(scenes[i].name_key) + "_About"));
      y += X(kRowH + kGap);
    }
    if (count > shown) {
      const float height = (kRowH + kGap) * shown - kGap, part = height / count;
      const float x = cx + X(kRowW * 0.5f + 14.0f), top = y - X(height + kGap);
      dl_->AddRectFilled(ImVec2(x, top), ImVec2(x + X(8.0f), top + X(height)), IM_COL32(196, 184, 156, 60), X(4.0f));
      dl_->AddRectFilled(ImVec2(x, top + X(part * first)), ImVec2(x + X(8.0f), top + X(part * (first + shown))), kGold,
                         X(4.0f));
    }
    Centred(cx, y + X(8.0f), kSmall, kCreamDim, Tr("Game_Benchmark_Menu_Note"));
    float px = cx - X(120.0f);
    Prompt(px, "A", Tr("Game_Benchmark_Prompt_Choose"));
    Prompt(px, "B", Tr("Game_Benchmark_Prompt_Back"));
  }

  // The run starts once the player's save is there. A new game isn't one.
  void WaitForSave() {
    if (fable2::difficulty::GenderCardsWaitingForInput() || fable2::difficulty::DialogOpen()) {
      REXSYS_INFO("[bench] a new game: not starting the benchmark");
      run_state().SetText({});
      menu().Open(Screen::kNone);
      return;
    }
    if (perfstate::Current() != perf::GameState::kGameplay) return;
    const std::string wrong = Start(
        waiting_for_, game_root_,
        [](const std::string& line, bool error) {
          if (error) REXSYS_WARN("[bench] {}", line);
          else REXSYS_INFO("[bench] {}", line);
        },
        true);
    if (wrong.empty()) return;
    REXSYS_WARN("[bench] {}", wrong);
    run_state().SetText({});
    menu().Open(Screen::kNone);
  }

  // --- Current, Previous, Difference ---
  void Results() {
    const auto view = menu().results();
    const bool close = menu().Chosen() | menu().Back();
    if (close || !view || view->pages.empty()) {
      menu().Open(Screen::kNone);
      return;
    }
    const int pages = static_cast<int>(view->pages.size());
    selected_ = std::clamp(selected_ + menu().MovedX(), 0, pages - 1);
    menu().MovedY();
    const ResultsPage& page = view->pages[selected_];

    // Lines get closer together when there are many, so a page always fits.
    const float room = 720.0f - 134.0f - 86.0f - 26.0f * float(view->notes.size());
    const float line = std::min(34.0f, room / float(page.rows.size() + 1));
    const float size = std::min(1.0f, line / 27.0f);
    const float x0 = (width_ - X(kTableW)) * 0.5f, cx = width_ * 0.5f;
    const float columns[3] = {x0 + X(400.0f), x0 + X(550.0f), x0 + X(700.0f)};

    dl_->AddRectFilled(ImVec2(0, 0), ImVec2(width_, height_), IM_COL32(0, 0, 0, 215));
    Centred(cx, X(28.0f), kLarge, kGold, view->title);
    if (!page.name.empty())
      Centred(cx, X(68.0f), kNormal, kCream,
              page.name + "  (" + std::to_string(selected_ + 1) + "/" + std::to_string(pages) + ")");
    float y = X(108.0f);
    const char* const heads[3] = {"Game_Benchmark_Column_Current", "Game_Benchmark_Column_Previous",
                                  "Game_Benchmark_Column_Difference"};
    for (int i = 0; i < 3; ++i) Text(ImVec2(columns[i], y), kSmall, kGold, Tr(heads[i]), size);
    y += X(line);
    dl_->AddRectFilled(ImVec2(x0, y - X(3.0f)), ImVec2(x0 + X(kTableW), y - X(3.0f) + std::max(1.0f, X(1.0f))), kGold);
    for (const Row& row : page.rows) {
      const bool heading = row.current.empty();
      Text(ImVec2(x0 + (heading ? 0.0f : X(18.0f)), y), kSmall, heading ? kGold : kCream, row.label, size);
      if (!heading) {
        Text(ImVec2(columns[0], y), kSmall, kCream, row.current, size);
        Text(ImVec2(columns[1], y), kSmall, kCreamDim, row.previous, size);
        Text(ImVec2(columns[2], y), kSmall, VerdictColour(row.verdict), row.difference, size);
      }
      y += X(line);
    }
    y += X(10.0f);
    for (const std::string& note : view->notes) {
      Centred(cx, y, kSmall, kCreamDim, note, 0.85f);
      y += X(26.0f);
    }
    float px = cx - X(pages > 1 ? 190.0f : 50.0f);
    Prompt(px, "A", Tr("Game_Benchmark_Prompt_Close"));
    if (pages > 1) {
      const bool first = selected_ == 0;
      Prompt(px, first ? "Right" : "Left", view->pages[first ? 1 : 0].name);
    }
  }

  static ImU32 VerdictColour(Verdict verdict) {
    switch (verdict) {
      case Verdict::kBetter: return kGreen;
      case Verdict::kWorse: return kRed;
      case Verdict::kSmallBetter:
      case Verdict::kSmallWorse: return kGold;
      default: return kCreamDim;
    }
  }

  // --- What a run is doing ---
  void RunText() {
    const fable2::bench::Text text = run_state().text();
    if (text.line.empty()) return;
    const float bottom = X(text.hint.empty() ? 78.0f : 106.0f);
    dl_->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(width_, bottom), IM_COL32(0, 0, 0, 150));
    dl_->AddRectFilled(ImVec2(0.0f, bottom), ImVec2(width_, bottom + std::max(1.0f, unit_)), kGold);
    Centred(width_ * 0.5f, X(8.0f), kSmall, kGold, text.title);
    Centred(width_ * 0.5f, X(38.0f), kNormal, kCream, text.line);
    if (!text.hint.empty()) Centred(width_ * 0.5f, X(72.0f), kSmall, kCreamDim, text.hint);
  }

  // --- Drawing ---
  float Width(const std::string& text, float size, float scale = 1.0f) const {
    if (gamefont::AnyReady()) return gamefont::Measure(text.c_str(), X(size) * scale, size);
    return 6.0f * float(text.size());  // 6 px a letter in ImGui's own font
  }
  void Text(ImVec2 at, float size, ImU32 colour, const std::string& text, float scale = 1.0f) {
    if (gamefont::AnyReady()) {
      gamefont::Draw(dl_, at, X(size) * scale, size, colour, text.c_str());
    } else {
      dl_->AddText(at, colour, text.c_str(), nullptr);
    }
  }
  // Smaller when it's wider than the window.
  void Centred(float cx, float y, float size, ImU32 colour, const std::string& text, float scale = 1.0f) {
    float w = Width(text, size, scale);
    const float room = width_ - X(40.0f);
    if (gamefont::AnyReady() && w > room && room > 0.0f) {
      scale *= room / w;
      w = room;
    }
    Text(ImVec2(cx - w * 0.5f, y), size, colour, text, scale);
  }

  // A button and what it does, at the bottom: the game's icon on a controller,
  // the key it is bound to on a keyboard.
  void Prompt(float& x, const char* button, const std::string& text) {
    const float h = X(30.0f), y = height_ - X(56.0f);
    std::string key;
    if (ActiveDeviceIsKeyboard(PromptPlayerIndex())) {
      const auto labels = gui::ResolveLabels(config::Get().keyboard_gamepad_map, "");
      if (const auto it = labels.find(gui::Ci(button)); it != labels.end()) key = it->second;
    }
    const int icon = gameicons::Find(button);
    float w = h;
    if (key.empty() && gameicons::Ready(icon)) {
      gameicons::Draw(dl_, icon, ImVec2(x - h * 0.125f, y - h * 0.125f), h * 1.25f);
    } else {
      if (key.empty()) key = button;
      const float tw = Width(key, kSmall, 0.78f);
      w = std::max(h, tw + X(14.0f));
      dl_->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), kCreamDim, X(6.0f), 0, std::max(1.0f, X(1.2f)));
      Text(ImVec2(x + (w - tw) * 0.5f, y + X(5.0f)), kSmall, kCream, key, 0.78f);
    }
    x += w + X(8.0f);
    Text(ImVec2(x, y + X(2.0f)), kSmall, kCream, text);
    x += Width(text, kSmall) + X(28.0f);
  }

  const std::filesystem::path game_root_;
  std::string waiting_for_;  // the chosen test
  Screen seen_ = Screen::kNone;
  int selected_ = 0;  // a test, or a page of the results
  ImDrawList* dl_ = nullptr;
  float width_ = 0.0f, height_ = 0.0f, unit_ = 1.0f;
};

}  // namespace fable2::bench
