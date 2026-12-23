// fable2::prepscreen — the "Preparing shaders…" screen.
//
// A fresh install seeds the golden shader recording (src/core/fable2_golden_cache.h)
// and the SDK then blocks the UI thread while it replays it (every recorded
// shader translated, every recorded pipeline created). Instead of a modal box,
// Fable2App::LaunchModule shows this dialog inside the game window and asks for
// a paint before running the base launch one loop iteration later: the loop
// presents the screen while the UI thread is free, the presented frame stays on
// screen while the blocking preload works, and the guest's first frame replaces
// it afterwards.
//
// Black background, the localized message centred in the game's UI cream. Only
// the ImGui functions rexruntime.dll exports to the exe are used (Begin/End,
// PushStyleColor/Var, SetNextWindowPos/Size, TextWrapped — the same subset the
// photo mode and difficulty dialogs live within), so the screen centres itself
// with an auto-sizing window placed at the display centre instead of measuring
// text by hand.
#pragma once

#include <string>

#include <imgui.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>

namespace fable2::prepscreen {

class PreparingShadersDialog final : public rex::ui::ImGuiDialog {
 public:
  explicit PreparingShadersDialog(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

  void SetText(std::string text) { text_ = std::move(text); }
  void SetVisible(bool visible) { visible_ = visible; }
  bool visible() const { return visible_; }

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (!visible_) return;

    // 1. The whole window in opaque black, drawn first (creation order is the
    //    draw order), so the message sits on a black screen.
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::Begin("##prep_bg", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                     ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollbar |
                     ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    // 2. The message: an auto-sized window centred on the display, the text
    //    wrapped to whatever width the window ends up with. The message
    //    carries literal \n from locales.txt; ImGui renders those as breaks.
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f),
                            ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.96f, 0.90f, 0.76f, 1.0f));
    ImGui::Begin("##prep_msg", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav |
                     ImGuiWindowFlags_NoScrollbar);
    ImGui::TextWrapped("%s", text_.c_str());
    ImGui::End();
    ImGui::PopStyleColor();
  }

 private:
  std::string text_;
  bool visible_ = false;
};

}  // namespace fable2::prepscreen
