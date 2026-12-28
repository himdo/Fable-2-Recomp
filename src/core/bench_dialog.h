// fable_2 - What a running benchmark is doing, at the top of the screen
// (docs/feature/benchmark/technical.md), in the game's own typeface.
//
// During a lap the text never changes, so it costs the same in every run.
#pragma once

#include <algorithm>
#include <string>

#include <imgui.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>

#include "fable2_bench_state.h"
#include "fable2_fit_window.h"
#include "photo_mode_font.h"

namespace fable2::bench {

class BenchDialog final : public rex::ui::ImGuiDialog {
 public:
  explicit BenchDialog(rex::ui::ImGuiDrawer* drawer) : rex::ui::ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    uint32_t width = 0, height = 0;
    if (fable2::fitwindow::WindowSize(width, height)) run_state().NoteWindow(width, height);
    const fable2::bench::Text text = run_state().text();
    if (text.line.empty()) return;
    dl_ = ImGui::GetForegroundDrawList();
    width_ = io.DisplaySize.x;
    unit_ = std::max(0.5f, io.DisplaySize.y / 720.0f);  // one 720p pixel

    constexpr ImU32 kCream = IM_COL32(240, 230, 204, 255);
    constexpr ImU32 kCreamDim = IM_COL32(196, 184, 156, 255);
    constexpr ImU32 kGold = IM_COL32(218, 182, 98, 255);
    const float bottom = (text.hint.empty() ? 78.0f : 106.0f) * unit_;
    dl_->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(width_, bottom), IM_COL32(0, 0, 0, 150));
    dl_->AddRectFilled(ImVec2(0.0f, bottom), ImVec2(width_, bottom + std::max(1.0f, unit_)), kGold);
    Line(8.0f, 24.0f, kGold, text.title);
    Line(38.0f, 27.0f, kCream, text.line);
    if (!text.hint.empty()) Line(72.0f, 24.0f, kCreamDim, text.hint);
  }

 private:
  // Centred, and smaller when it's wider than the window.
  void Line(float y, float size, ImU32 color, const std::string& text) {
    namespace font = fable2::gamefont;
    if (!font::AnyReady()) {
      const float w = 7.0f * float(text.size());  // the runtime doesn't export CalcTextSize
      dl_->AddText(ImVec2((width_ - w) * 0.5f, y * unit_), color, text.c_str(), nullptr);
      return;
    }
    float px = size * unit_;
    float w = font::Measure(text.c_str(), px, size);
    const float room = width_ - 40.0f * unit_;
    if (w > room && room > 0.0f) {
      px *= room / w;
      w = room;
    }
    font::Draw(dl_, ImVec2((width_ - w) * 0.5f, y * unit_), px, size, color, text.c_str());
  }

  ImDrawList* dl_ = nullptr;
  float width_ = 0.0f;
  float unit_ = 1.0f;
};

}  // namespace fable2::bench
