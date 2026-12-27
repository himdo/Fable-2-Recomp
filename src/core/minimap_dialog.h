// fable_2 - The minimap (docs/feature/minimap/), drawn on the UI thread over the game: the
// level's round map picture from the player's own game data (art\gui\minimaps\*.tex) in the
// bottom-right corner, with an arrow for the hero. Switched with [minimap]
// show_minimap and `minimap overlay on|off`.
#pragma once

#include <chrono>
#include <cmath>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>
#include <rex/logging/macros.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/immediate_drawer.h>

#include "minimap_state.h"
#include "photo_mode_icons.h"
#include "photo_mode_state.h"

namespace fable2::minimap {

// Decode the map picture with this id from the GUI texture banks under `root`.
inline gameicons::Image LoadPicture(const std::filesystem::path& root, uint32_t id) {
  gameicons::Image img;
  const auto dir = root / "data" / "art" / "gui";
  gameicons::detail::BankPair banks;
  if (!banks.tex.Open(dir / "gui_textures.bnk") || !banks.hdr.Open(dir / "gui_texture_headers.bnk")) {
    REXSYS_WARN("[minimap] the GUI texture banks could not be read");
    return img;
  }
  std::string name;
  for (const auto& e : banks.tex.entries)
    if (PictureHash(e.name) == id) name = e.name;
  std::string why = name.empty() ? " not in the bank" : "";
  if (!name.empty()) {
    std::vector<gameicons::detail::BankPair> list;
    list.push_back(std::move(banks));
    gameicons::detail::LoadEntry(list, name, img, why);
  }
  if (img.loaded) {
    REXSYS_INFO("[minimap] picture {} ({}x{})", name, img.w, img.h);
  } else {
    REXSYS_WARN("[minimap] picture {:08X} not loaded:{}", id, why);
  }
  return img;
}

class MinimapDialog final : public rex::ui::ImGuiDialog {
 public:
  MinimapDialog(rex::ui::ImGuiDrawer* drawer, std::function<rex::ui::ImmediateDrawer*()> textures,
                std::filesystem::path root)
      : rex::ui::ImGuiDialog(drawer), textures_(std::move(textures)), root_(std::move(root)) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    Shared& shared = State();
    if (!shared.overlay_on.load() || fable2::photomode::active()) return;
    Snapshot s;
    {
      const std::lock_guard<std::mutex> lock(shared.mu);
      s = shared.snapshot;
    }
    // No fresh snapshot: a menu, a loading screen or the title.
    if (std::chrono::steady_clock::now() - s.when > std::chrono::milliseconds(300)) return;
    // The game's cutscene flag can go off for a moment between two scenes: stay hidden for a
    // second after it was last on, so the map doesn't flash there.
    if (s.cutscene) cutscene_at_ = s.when;
    if (!UsePicture(s.level.picture) || s.when - cutscene_at_ < std::chrono::seconds(1)) return;

    const float size = io.DisplaySize.y * 0.26f, margin = io.DisplaySize.y * 0.03f;
    const ImVec2 mid(io.DisplaySize.x - margin - size * 0.5f, io.DisplaySize.y - margin - size * 0.5f);
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    // ImDrawList::AddImageQuad isn't exported by the runtime: add an upright picture and
    // turn its corners.
    const int first = dl->VtxBuffer.Size;
    dl->AddImage(reinterpret_cast<ImTextureID>(texture_.get()), ImVec2(mid.x - size * 0.5f, mid.y - size * 0.5f),
                 ImVec2(mid.x + size * 0.5f, mid.y + size * 0.5f), ImVec2(0, 0), ImVec2(1, 1),
                 IM_COL32(255, 255, 255, 235));
    const float a = s.level.picture_deg * kRadians, c = std::cos(a), sn = std::sin(a);
    for (int i = first; i < dl->VtxBuffer.Size; ++i) {
      ImVec2& p = dl->VtxBuffer[i].pos;
      const float x = p.x - mid.x, y = p.y - mid.y;
      p = ImVec2(mid.x + x * c + y * sn, mid.y - x * sn + y * c);
    }
    if (!s.level.has_map) return;  // a cave's picture: there is no place on it to mark

    Spot spot = WorldToMap(s.level, s.x, s.y);
    const float r = std::hypot(spot.right, spot.up);
    if (r > 0.47f) spot = {spot.right * 0.47f / r, spot.up * 0.47f / r};  // stay on the rim
    const ImVec2 at(mid.x + spot.right * size, mid.y - spot.up * size);
    const float h = HeadingOnMap(s.level, s.facing_x, s.facing_y);
    Arrow(dl, at, h, size * 0.043f, IM_COL32(24, 16, 8, 255));
    Arrow(dl, at, h, size * 0.030f, IM_COL32(255, 214, 92, 255));
  }

 private:
  static void Arrow(ImDrawList* dl, ImVec2 at, float heading, float r, ImU32 colour) {
    const float s = std::sin(heading), c = std::cos(heading);
    const auto point = [&](float right, float ahead) {
      return ImVec2(at.x + (right * c + ahead * s) * r, at.y + (right * s - ahead * c) * r);
    };
    const ImVec2 tip = point(0, 1.15f), notch = point(0, -0.35f);
    dl->AddTriangleFilled(tip, point(0.8f, -0.85f), notch, colour);
    dl->AddTriangleFilled(tip, notch, point(-0.8f, -0.85f), colour);
  }

  // True once the texture for picture `id` is ready. It is decoded on another thread; until
  // then nothing is drawn.
  bool UsePicture(uint32_t id) {
    if (pending_.valid() && pending_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
      const gameicons::Image img = pending_.get();
      rex::ui::ImmediateDrawer* drawer = textures_();
      texture_ = img.loaded && drawer
                     ? drawer->CreateTexture(uint32_t(img.w), uint32_t(img.h),
                                             rex::ui::ImmediateTextureFilter::kLinear, false, img.rgba.data())
                     : nullptr;
      have_ = pending_id_;
    }
    if (id == 0) return false;
    if (id != have_ && !pending_.valid()) {
      pending_id_ = id;
      pending_ = std::async(std::launch::async, LoadPicture, root_, id);
    }
    return id == have_ && texture_ != nullptr;
  }

  std::function<rex::ui::ImmediateDrawer*()> textures_;
  std::filesystem::path root_;
  std::unique_ptr<rex::ui::ImmediateTexture> texture_;
  std::future<gameicons::Image> pending_;
  uint32_t have_ = 0, pending_id_ = 0;
  std::chrono::steady_clock::time_point cutscene_at_{};  // the last snapshot with a cutscene on
};

}  // namespace fable2::minimap
