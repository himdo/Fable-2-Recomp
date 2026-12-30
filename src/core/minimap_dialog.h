// fable_2 - The minimap (docs/feature/minimap/), drawn on the UI thread over the game: the
// level's round map picture from the player's own game data (art\gui\minimaps\*.tex) in the
// bottom-right corner, with an arrow for the hero. Switched with [minimap]
// show_minimap and `minimap overlay on|off`.
#pragma once

#include <algorithm>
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
    // No fresh snapshot: a menu, a loading screen, a video or the title.
    const auto now = std::chrono::steady_clock::now();
    const bool stale = now - s.when > std::chrono::milliseconds(300);
    // Stay hidden for a second after that and after a cutscene: the world runs again before
    // the pause menu is off the screen, and the cutscene flag can go off for a moment between
    // two scenes.
    if (stale || s.cutscene) hidden_at_ = now;
    if (stale || !UsePicture(s.level.picture) || now - hidden_at_ < std::chrono::seconds(1)) return;
    // The expression wheel has its button hints in this corner. The game goes on meanwhile, so
    // there is nothing to wait for afterwards.
    if (s.quick_menu) return;

    // Fade in whenever it wasn't on the screen just before. It goes away at once, so that it
    // doesn't linger over a menu.
    if (now - drawn_at_ > std::chrono::milliseconds(200)) fade_from_ = now;
    drawn_at_ = now;
    const float fade = std::min(1.0f, std::chrono::duration<float>(now - fade_from_).count() / 0.4f);
    const auto faded = [fade](int r, int g, int b, int a) { return IM_COL32(r, g, b, int(float(a) * fade)); };

    const float size = io.DisplaySize.y * 0.26f, margin = io.DisplaySize.y * 0.03f;
    const ImVec2 mid(io.DisplaySize.x - margin - size * 0.5f, io.DisplaySize.y - margin - size * 0.5f);
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    // ImDrawList::AddImageQuad isn't exported by the runtime: add an upright picture and
    // turn its corners.
    const int first = dl->VtxBuffer.Size;
    dl->AddImage(reinterpret_cast<ImTextureID>(texture_.get()), ImVec2(mid.x - size * 0.5f, mid.y - size * 0.5f),
                 ImVec2(mid.x + size * 0.5f, mid.y + size * 0.5f), ImVec2(0, 0), ImVec2(1, 1),
                 faded(255, 255, 255, 235));
    const float a = s.level.picture_deg * kRadians, c = std::cos(a), sn = std::sin(a);
    for (int i = first; i < dl->VtxBuffer.Size; ++i) {
      ImVec2& p = dl->VtxBuffer[i].pos;
      const float x = p.x - mid.x, y = p.y - mid.y;
      p = ImVec2(mid.x + x * c + y * sn, mid.y - x * sn + y * c);
    }
    if (!s.level.has_map) return;  // a cave's picture: there is no place on it to mark

    Trail(dl, s, mid, size, faded(24, 16, 8, 200), faded(255, 214, 92, 255));
    Marks(dl, s, shared, mid, size, fade);
    if (!shared.Shows(Element::kArrow)) return;
    Spot spot = WorldToMap(s.level, s.x, s.y);
    const float r = std::hypot(spot.right, spot.up);
    if (r > 0.47f) spot = {spot.right * 0.47f / r, spot.up * 0.47f / r};  // stay on the rim
    const ImVec2 at(mid.x + spot.right * size, mid.y - spot.up * size);
    const float h = HeadingOnMap(s.level, s.facing_x, s.facing_y);
    Arrow(dl, at, h, size * 0.043f, faded(24, 16, 8, 255));
    Arrow(dl, at, h, size * 0.030f, faded(255, 214, 92, 255));
  }

 private:
  // The glowing trail's route as a thin line, with a dot at its target.
  static void Trail(ImDrawList* dl, const Snapshot& s, ImVec2 mid, float size, ImU32 edge, ImU32 colour) {
    std::vector<ImVec2> line;
    for (const Place& p : s.trail) {
      const Spot spot = WorldToMap(s.level, p.x, p.y);
      if (std::hypot(spot.right, spot.up) > 0.48f) break;  // it leaves the picture
      line.emplace_back(mid.x + spot.right * size, mid.y - spot.up * size);
    }
    if (line.size() < 2) return;
    const bool whole = line.size() == s.trail.size();
    if (whole) dl->AddCircleFilled(line.back(), size * 0.018f, edge);
    for (size_t i = 1; i < line.size(); ++i) dl->AddLine(line[i - 1], line[i], edge, size * 0.014f);
    for (size_t i = 1; i < line.size(); ++i) dl->AddLine(line[i - 1], line[i], colour, size * 0.007f);
    if (whole) dl->AddCircleFilled(line.back(), size * 0.012f, colour);
  }

  // Shops as blue squares, people as dots: merchants green, villagers white, enemies red.
  static void Marks(ImDrawList* dl, const Snapshot& s, const Shared& shared, ImVec2 mid, float size, float fade) {
    const auto alpha = [fade](int a) { return int(float(a) * fade); };
    const ImU32 edge = IM_COL32(24, 16, 8, alpha(220));
    for (const Element kind : {Element::kShops, Element::kVillagers, Element::kMerchants, Element::kEnemies}) {
      if (!shared.Shows(kind)) continue;
      const ImU32 colour = kind == Element::kShops       ? IM_COL32(92, 160, 255, alpha(255))
                           : kind == Element::kMerchants ? IM_COL32(96, 220, 110, alpha(255))
                           : kind == Element::kEnemies   ? IM_COL32(235, 60, 48, alpha(255))
                                                         : IM_COL32(240, 240, 240, alpha(230));
      const float r = size * (kind == Element::kVillagers ? 0.007f : 0.011f), out = r + size * 0.004f;
      for (const Mark& mark : s.marks) {
        if (mark.kind != kind) continue;
        const Spot spot = WorldToMap(s.level, mark.at.x, mark.at.y);
        if (std::hypot(spot.right, spot.up) > 0.48f) continue;
        const ImVec2 at(mid.x + spot.right * size, mid.y - spot.up * size);
        if (kind == Element::kShops) {
          dl->AddRectFilled(ImVec2(at.x - out, at.y - out), ImVec2(at.x + out, at.y + out), edge);
          dl->AddRectFilled(ImVec2(at.x - r, at.y - r), ImVec2(at.x + r, at.y + r), colour);
        } else {
          dl->AddCircleFilled(at, out, edge);
          dl->AddCircleFilled(at, r, colour);
        }
      }
    }
  }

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
  std::chrono::steady_clock::time_point hidden_at_{};  // when a menu or a cutscene last hid it
  std::chrono::steady_clock::time_point drawn_at_{}, fade_from_{};  // last drawn, came on
};

}  // namespace fable2::minimap
