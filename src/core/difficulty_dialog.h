// fable_2 - The difficulty cards (docs/feature/difficulty_settings/), drawn on the UI
// thread over the game in the style of the photo mode menu (src/core/photo_mode_dialog.h):
// the game's GUI typeface, cream text, a gold highlight and the game's own card back
// (art\gui\frontend\textures\cardback, loaded with the photo mode icons).
//
// Two uses (fable2::difficulty::DialogMode):
//   - New Game: after boy or girl, before the game starts. A card must be chosen; Easy
//     is selected first (decision 6).
//   - In game (F8): a debug tool for developers (2026-11-28). The current level is marked
//     and every level can be picked, Hardcore and Hardcore+ too, so existing saves can be
//     checked on each level. The game's own menu (Options > Game, OptionsDifficultyRow.cpp)
//     keeps decision 2: Hardcore can't be entered or left there.
//
// Y on the Hardcore card switches Hardcore saving (Hardcore+, save on quit only, technical.md
// 23). On New Game it starts as [patches] hardcore_saving says; in game as the hero has it.
// While a window close waits for the game to save and quit, a notice says so.
//
// Input arrives as counters from the pad read (Difficulty.cpp OnPadRead), so the
// controller and the keyboard map both work; the game sees an empty pad meanwhile.
// The dialog only raises the choice; the game's threads apply it.
#pragma once

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <imgui.h>
#include <rex/input/input_system.h>
#include <rex/logging/macros.h>
#include <rex/runtime.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>

#include "device_routing.h"  // PromptPlayerIndex: whose device the prompts follow (src/input/)
#include "fable2_config.h"  // [input] keyboard_gamepad_map, for the key prompts
#include "game_locales.h"   // every string on the cards (locales.txt, Game_Difficulty_*)
#include "hotfunc/difficulty/difficulty.h"
#include "photo_mode_font.h"
#include "photo_mode_icons.h"
#include "prompt_labels.h"  // the game's own key prompts' labels (src/gui/)

namespace fable2::difficulty {

inline constexpr const char* kCardBackTexture = "art\\gui\\frontend\\textures\\cardback.tex";

// The cards' pictures (delta4o's choice, 2026-11-27), read from the user's game data at
// startup (gameicons::LoadPictures): scenes from the game's loading screens (the scene is
// the top 1024 x 720 of each texture) and a quest picture (512 x 512), each cropped to the
// card's shape (210 x 320) around the subject. Easy shows the boy or the girl, whichever
// was picked on New Game (the boy in game). Without the pictures the cards keep the card
// back.
inline constexpr int kPictureW = 315, kPictureH = 480, kPictureCorner = 15;  // corner = the card's rounding
inline const std::vector<gameicons::PictureSpec>& CardPictures() {
  static const std::vector<gameicons::PictureSpec> v = {
      {"difficulty:easy_boy", "mip0", "art\\gui\\loadingscreens\\loading_boy.tex", 552, 0, 1024, 720, kPictureW,
       kPictureH, kPictureCorner},
      {"difficulty:easy_girl", "mip0", "art\\gui\\loadingscreens\\loading_girl.tex", 552, 0, 1024, 720, kPictureW,
       kPictureH, kPictureCorner},
      {"difficulty:medium", "mip0", "art\\gui\\loadingscreens\\loading_fairfax_castle.tex", 64, 0, 536, 720,
       kPictureW, kPictureH, kPictureCorner},
      {"difficulty:hard", "mip0", "art\\gui\\loadingscreens\\loading_guild_cave.tex", 184, 0, 656, 720, kPictureW,
       kPictureH, kPictureCorner},
      {"difficulty:hardcore", "world", "art\\gui\\questscreenshots\\qc130_epilogue_screen_image.tex", 88, 0, 424,
       512, kPictureW, kPictureH, kPictureCorner},
  };
  return v;
}

// Resolves a Game_Difficulty_* key in the game's live locale (requested -> en -> raw id),
// falling back to the English text when the key is absent, as photo mode's L() does.
inline std::string Tr(std::string_view id, const char* fallback) {
  const std::string t = fable2::menu::ResolveGameTextNarrow(id, fable2::menu::LastGuestLocale());
  return t == id ? fallback : t;
}

class DifficultyDialog final : public rex::ui::ImGuiDialog {
 public:
  explicit DifficultyDialog(rex::ui::ImGuiDrawer* drawer) : rex::ui::ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    PollSaveSlots();  // the slot labels' level files (throttled, host files only)
    PollClose();      // Hardcore saving: close the window once the save and quit are done
    DialogState& d = Dialog();
    const int mode = d.mode.load();
    if (ClosePending()) {
      Fit(io);
      dl_ = ImGui::GetForegroundDrawList();
      ClosingNotice(io);
    }
    if (mode == int(DialogMode::kClosed)) {
      was_open_ = false;
      // The game's boy and girl cards have no button prompts: draw ours under them.
      if (GenderCardsWaitingForInput()) {
        Fit(io);
        dl_ = ImGui::GetForegroundDrawList();
        float px = io.DisplaySize.x * 0.5f - X(160.0f);
        const float py = io.DisplaySize.y - X(70.0f);
        Prompt(px, py, "A", Tr("Game_Difficulty_Prompt_Choose", "Choose"));
        Prompt(px, py, "B", Tr("Game_Difficulty_Prompt_Back", "Back"));
      }
      return;
    }
    if (!was_open_) {
      was_open_ = true;
      current_ = mode == int(DialogMode::kInGame) ? CurrentIndex() : -1;
      sel_ = current_ >= 0 ? current_ : 0;
      current_lock_ = current_ == 3 && SavingLocked();
      REXSYS_INFO("[difficulty] cards shown ({}), selected {}",
                  mode == int(DialogMode::kNewGame) ? "New Game" : "in game", Level(sel_).name);
    }
    Fit(io);
    dl_ = ImGui::GetForegroundDrawList();
    const bool new_game = mode == int(DialogMode::kNewGame);

    // Input.
    if (const int dx = d.nav_x.exchange(0); dx != 0) {
      sel_ = std::clamp(sel_ + dx, 0, kLevelCount - 1);
    }
    if (d.toggle.exchange(0) > 0 && sel_ == 3) {
      const bool lock = !d.lock_saving.load();
      d.lock_saving.store(lock);
      REXSYS_INFO("[difficulty] Hardcore saving switched {}", lock ? "on (save on quit only)" : "off");
    }
    if (d.activate.exchange(0) > 0) {
      const bool unchanged = sel_ == current_ && (sel_ != 3 || d.lock_saving.load() == current_lock_);
      if (!new_game && unchanged) {
        CloseDialog();
        return;
      }
      REXSYS_INFO("[difficulty] card chosen: {}{}", Level(sel_).name,
                  sel_ == 3 && d.lock_saving.load() ? " (saving locked)" : "");
      Choose(sel_);
      return;
    }
    if (d.back.exchange(0) > 0) {
      if (new_game) {
        BackToGenderCards();  // back to boy or girl
      } else {
        CloseDialog();
      }
      return;
    }

    Draw(io, new_game);
  }

 private:
  bool was_open_ = false;
  int sel_ = 0;
  int current_ = -1;
  bool current_lock_ = false;  // in game: the hero is Hardcore+ (saving locked)
  float k_ = 1.0f;
  ImDrawList* dl_ = nullptr;

  // 720p units, like the photo mode menu.
  static constexpr float kLarge = 32.0f;
  static constexpr float kNormal = 27.0f;
  static constexpr float kSmall = 24.0f;
  static constexpr float kCardW = 210.0f;
  static constexpr float kCardH = 320.0f;
  static constexpr float kGap = 22.0f;
  static constexpr float kSideMargin = 40.0f;

  // The size of one 720p unit in pixels: by the window's height, but never so large that
  // the row of cards (plus a margin each side) is wider than the window. Height alone let
  // the row run off narrow, tall or very small windows (himdo's review of #257).
  void Fit(const ImGuiIO& io) {
    constexpr float kRowW = kLevelCount * kCardW + (kLevelCount - 1) * kGap + 2.0f * kSideMargin;
    width_ = io.DisplaySize.x;
    k_ = std::max(0.2f, std::min(io.DisplaySize.y / 720.0f, io.DisplaySize.x / kRowW));
  }
  float width_ = 1280.0f;

  static constexpr ImU32 kCream = IM_COL32(240, 230, 204, 255);
  static constexpr ImU32 kCreamDim = IM_COL32(196, 184, 156, 255);
  static constexpr ImU32 kGold = IM_COL32(218, 182, 98, 255);
  static constexpr ImU32 kShadow = IM_COL32(0, 0, 0, 200);

  float X(float v) const { return v * k_; }

  static ImU32 Alpha(ImU32 c, float a) {
    const int base = int((c >> IM_COL32_A_SHIFT) & 0xFF);
    return (c & ~IM_COL32_A_MASK) | (ImU32(std::clamp(int(base * a), 0, 255)) << IM_COL32_A_SHIFT);
  }

  float TextW(const char* t, float size, float scale = 1.0f) const {
    if (gamefont::AnyReady()) return gamefont::Measure(t, X(size) * scale, size);
    return float(std::strlen(t)) * 7.0f;
  }
  void Text(ImVec2 p, float size, ImU32 col, const char* t, float scale = 1.0f) {
    if (gamefont::AnyReady()) {
      const float sz = X(size) * scale;
      const float o = std::max(1.0f, sz * 0.06f);
      gamefont::Draw(dl_, ImVec2(p.x + o, p.y + o), sz, size, Alpha(kShadow, ((col >> 24) & 0xFF) / 255.0f), t);
      gamefont::Draw(dl_, p, sz, size, col, t);
    } else {
      dl_->AddText(ImVec2(p.x + 1, p.y + 1), kShadow, t, nullptr);
      dl_->AddText(p, col, t, nullptr);
    }
  }
  // Centred on cx; a line wider than the window (minus a margin) is drawn smaller so it fits.
  void TextCentred(float cx, float y, float size, ImU32 col, const char* t, float scale = 1.0f) {
    float w = TextW(t, size, scale);
    const float room = width_ - 2.0f * X(kSideMargin);
    if (gamefont::AnyReady() && w > room && room > 0.0f) {
      scale *= room / w;
      w = room;
    }
    Text(ImVec2(cx - w * 0.5f, y), size, col, t, scale);
  }

  // A thin gold rule that fades out at both ends (as in photo mode).
  void Rule(float x0, float x1, float y, float alpha) {
    const float mid = (x0 + x1) * 0.5f;
    const float h = std::max(1.0f, X(1.2f));
    const ImU32 g = Alpha(kGold, 0.85f * alpha);
    const ImU32 z = Alpha(kGold, 0.0f);
    dl_->AddRectFilledMultiColor(ImVec2(x0, y), ImVec2(mid, y + h), z, g, g, z);
    dl_->AddRectFilledMultiColor(ImVec2(mid, y), ImVec2(x1, y + h), g, z, z, g);
  }

  // The game's card back, a square texture: its middle strip, as wide as the card is
  // in proportion to its height, stretched over the card. (The runtime doesn't export
  // ImDrawList::PushClipRect, so the crop is done with the texture coordinates.)
  void CardBack(ImVec2 p0, ImVec2 p1, float alpha) {
    const int tex = gameicons::FindExtra(kCardBackTexture);
    if (!gameicons::ExtraReady(tex)) return;
    const gameicons::Image& img = gameicons::extras()[tex].img;
    ImFontAtlasRect r;
    if (!img.atlas || !img.atlas->GetCustomRect(img.rect_id, &r)) return;
    const float frac = std::clamp((p1.x - p0.x) / std::max(1.0f, p1.y - p0.y), 0.0f, 1.0f);
    const float u0 = r.uv0.x + (r.uv1.x - r.uv0.x) * (0.5f - frac * 0.5f);
    const float u1 = r.uv0.x + (r.uv1.x - r.uv0.x) * (0.5f + frac * 0.5f);
    dl_->AddImage(dl_->_CmdHeader.TexRef, p0, p1, ImVec2(u0, r.uv0.y), ImVec2(u1, r.uv1.y),
                  Alpha(IM_COL32_WHITE, alpha));
  }

  static double NowS() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
  }

  // "Prices x1.15", "Enemy damage x2" (no trailing zeros). `id`'s text carries the number
  // as {0}, so a translation can put it where its language wants it.
  static std::string Factor(std::string_view id, const char* fallback, double v) {
    char n[16];
    std::snprintf(n, sizeof(n), "%.2f", v);
    std::string s = n;
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return fable2::menu::FormatGameText(Tr(id, fallback), {s});
  }

  // The lines of a multi-line string (the file's \n escapes are already decoded).
  static std::vector<std::string> Lines(const std::string& text) {
    std::vector<std::string> out;
    size_t start = 0;
    for (size_t nl; (nl = text.find('\n', start)) != std::string::npos; start = nl + 1) {
      out.push_back(text.substr(start, nl - start));
    }
    out.push_back(text.substr(start));
    return out;
  }

  void Card(int i, ImVec2 p0, bool selected, bool dim, bool new_game) {
    const LevelInfo& L = Level(i);
    const float lift = selected ? X(14.0f) : 0.0f;
    p0.y -= lift;
    const ImVec2 p1(p0.x + X(kCardW), p0.y + X(kCardH));
    const float a = dim ? 0.45f : 1.0f;
    const float round = X(10.0f);

    dl_->AddRectFilled(ImVec2(p0.x + X(6), p0.y + X(8)), ImVec2(p1.x + X(6), p1.y + X(8)),
                       IM_COL32(0, 0, 0, 120), round);  // drop shadow
    dl_->AddRectFilled(p0, p1, Alpha(IM_COL32(28, 22, 14, 235), a), round);

    // Foot of the card.
    std::string foot;
    if (!new_game && i == current_) {
      foot = i == 3 && current_lock_
                 ? fable2::menu::FormatGameText(Tr("Game_Difficulty_Card_CurrentLevel", "Current: {0}"),
                                                {LevelText(kLevelCount, fable2::menu::LastGuestLocale())})
                 : Tr("Game_Difficulty_Card_Current", "Current");
    }

    // The text: the name and subtitle at the top, the multipliers (Easy: what it is) at the
    // bottom.
    const std::vector<std::string> body =
        i == 0 ? Lines(Tr("Game_Difficulty_Card_Original", "The original game\nEvery value as it\nalways was"))
               : std::vector<std::string>{
                     Factor("Game_Difficulty_Factor_Gold", "Gold earned x{0}", L.gold),
                     Factor("Game_Difficulty_Factor_Prices", "Prices x{0}", L.prices),
                     Factor("Game_Difficulty_Factor_EnemyDamage", "Enemy damage x{0}", L.enemy_damage),
                     Factor("Game_Difficulty_Factor_EnemyHealth", "Enemy health x{0}", L.enemy_health),
                     Factor("Game_Difficulty_Factor_Xp", "XP x{0}", L.xp)};
    const float fs = 0.8f;
    const float line = X(kSmall) * fs * 1.15f;
    const int lines = static_cast<int>(body.size());
    const float block = X(14.0f) + lines * line + (i == 3 ? X(6.0f) + line : 0.0f);
    const float block_y = p1.y - (!foot.empty() ? X(40.0f) : X(20.0f)) - block;

    const int pic = gameicons::FindExtra(PictureKey(i, new_game));
    const bool has_pic = gameicons::ExtraReady(pic);
    if (has_pic) {
      // The picture over the whole card, a dark fade under the name and a darker one
      // under the multipliers.
      Picture(pic, p0, p1, a);
      const ImU32 d0 = Alpha(IM_COL32(10, 8, 5, 255), 0.0f);
      const ImU32 dt = Alpha(IM_COL32(10, 8, 5, 255), 0.8f * a);
      const ImU32 db = Alpha(IM_COL32(10, 8, 5, 255), 0.9f * a);
      const float top = p0.y + X(96.0f);
      dl_->AddRectFilledMultiColor(ImVec2(p0.x + X(2), p0.y + X(2)), ImVec2(p1.x - X(2), top), dt, dt, d0, d0);
      const float fade = block_y - X(36.0f);
      dl_->AddRectFilledMultiColor(ImVec2(p0.x + X(2), fade), ImVec2(p1.x - X(2), block_y), d0, d0, db, db);
      dl_->AddRectFilled(ImVec2(p0.x + X(2), block_y), ImVec2(p1.x - X(2), p1.y - X(2)), db, round);
    } else {
      CardBack(p0, p1, 0.55f * a);
      // Darken the middle so the text reads over the art.
      dl_->AddRectFilled(ImVec2(p0.x + X(12), p0.y + X(60)), ImVec2(p1.x - X(12), p1.y - X(40)),
                         Alpha(IM_COL32(12, 9, 5, 170), a), X(6.0f));
    }
    dl_->AddRect(p0, p1, Alpha(selected ? kGold : kCreamDim, selected ? 1.0f : 0.55f * a), round, 0,
                 std::max(1.0f, X(selected ? 3.0f : 1.4f)));

    const float cx = (p0.x + p1.x) * 0.5f;
    float y = p0.y + X(18.0f);
    const std::string locale = fable2::menu::LastGuestLocale();
    TextCentred(cx, y, kLarge, Alpha(selected ? kGold : kCream, a), LevelText(i, locale).c_str());
    y += X(36.0f);
    TextCentred(cx, y, kSmall, Alpha(kCreamDim, a), SubtitleText(i, locale).c_str(), 0.9f);
    y = has_pic ? block_y : y + X(34.0f);
    Rule(p0.x + X(20), p1.x - X(20), y, a);
    y += X(14.0f);

    // Easy's first line is brighter, like the multipliers; the rest of its text is dimmer.
    for (size_t n = 0; n < body.size(); ++n) {
      const ImU32 col = i == 0 && n > 0 ? kCreamDim : kCream;
      TextCentred(cx, y, kSmall, Alpha(col, a), body[n].c_str(), fs);
      y += line;
    }
    if (i == 3) {
      y += X(6.0f);
      TextCentred(cx, y, kSmall, Alpha(kGold, a), Tr("Game_Difficulty_Card_ChosenOnce", "Chosen once, for good").c_str(),
                  fs);
    }

    if (!foot.empty()) TextCentred(cx, p1.y - X(34.0f), kSmall, Alpha(kGold, a), foot.c_str(), 0.85f);
  }

  // The picture key for card i (Easy: the boy or the girl picked on New Game).
  static const char* PictureKey(int i, bool new_game) {
    switch (i) {
      case 0:
        return new_game && NewGameIsGirl() ? "difficulty:easy_girl" : "difficulty:easy_boy";
      case 1:
        return "difficulty:medium";
      case 2:
        return "difficulty:hard";
      default:
        return "difficulty:hardcore";
    }
  }

  // A card picture over the whole card (cropped to the card's shape, corners cut out).
  void Picture(int extra, ImVec2 p0, ImVec2 p1, float alpha) {
    const gameicons::Image& img = gameicons::extras()[extra].img;
    ImFontAtlasRect r;
    if (!img.atlas || !img.atlas->GetCustomRect(img.rect_id, &r)) return;
    dl_->AddImage(dl_->_CmdHeader.TexRef, p0, p1, r.uv0, r.uv1, Alpha(IM_COL32_WHITE, alpha));
  }

  // The last input came from the keyboard or mouse (the SDK's synthetic device), as the
  // game's own prompt swap decides it (fable2_keycap_swap.h ActiveDeviceIsKeyboard).
  // The user asked is the keyboard player (PromptPlayerIndex), which in co-op is player 2
  // when player 1 took the pad -- these cards are opened from the keyboard, so asking the
  // pad player's device would show a pad prompt to the person holding the keys.
  static bool KeyboardActive() {
    auto* rt = rex::Runtime::instance();
    auto* input = rt ? static_cast<rex::input::InputSystem*>(rt->input_system()) : nullptr;
    return input && input->ActiveDeviceIsSynthetic(PromptPlayerIndex());
  }

  // The key the keyboard map ([input] keyboard_gamepad_map, "Key:Button,...") binds to
  // `button` ("A", "B", "Y"), labelled the way the game's own keyboard prompts label it
  // (fable2::gui::ResolveLabels): a regular key beats a modifier or a mouse button, and a
  // mouse button shows as "LMB" / "RMB" / "MMB" (the default map binds Y only to RMB).
  // "" when nothing is bound.
  static std::string KeyFor(const char* button) {
    static std::string map_seen;
    static std::unordered_map<std::string, std::string> labels;
    const std::string& map = config::Get().keyboard_gamepad_map;
    if (map != map_seen || labels.empty()) {
      labels = gui::ResolveLabels(map, "");
      map_seen = map;
    }
    const auto it = labels.find(gui::Ci(button));
    return it != labels.end() ? it->second : std::string();
  }

  // A key cap with the key's name, like photo mode's keyboard prompts.
  float KeyCap(float x, float y, const char* key) {
    const float h = X(30.0f);
    const float tw = TextW(key, kSmall, 0.78f);
    const float cw = std::max(h, tw + X(14.0f));
    dl_->AddRectFilled(ImVec2(x, y), ImVec2(x + cw, y + h), IM_COL32(18, 16, 12, 220), X(6.0f), 0);
    dl_->AddRect(ImVec2(x, y), ImVec2(x + cw, y + h), Alpha(kCreamDim, 0.8f), X(6.0f), 0,
                 std::max(1.0f, X(1.2f)));
    Text(ImVec2(x + (cw - tw) * 0.5f, y + h * 0.5f - X(kSmall) * 0.78f * 0.52f), kSmall, kCream, key, 0.78f);
    return cw;
  }

  // `button` is the pad button's name ("A", "B"): the game's icon on a controller, the
  // bound key's cap after keyboard input.
  void Prompt(float& x, float y, const char* button, const std::string& text) {
    const char* label = text.c_str();
    const float h = X(30.0f);
    float w = h;
    const std::string key = KeyboardActive() ? KeyFor(button) : std::string();
    const int icon = gameicons::Find(button);
    if (!key.empty()) {
      w = KeyCap(x, y, key.c_str());
    } else if (gameicons::Ready(icon)) {
      const float s = h * 1.25f;
      gameicons::Draw(dl_, icon, ImVec2(x - (s - h) * 0.5f, y + h * 0.5f - s * 0.5f), s);
    }
    x += w + X(8.0f);
    Text(ImVec2(x, y + h * 0.5f - X(kSmall) * 0.52f), kSmall, kCream, label);
    x += TextW(label, kSmall) + X(28.0f);
  }

  void Draw(ImGuiIO& io, bool new_game) {
    const ImVec2 ds = io.DisplaySize;
    dl_->AddRectFilled(ImVec2(0, 0), ds, IM_COL32(0, 0, 0, new_game ? 150 : 170));

    const float cx = ds.x * 0.5f;
    float y = ds.y * 0.5f - X(kCardH * 0.5f + 120.0f);
    const std::string title = new_game ? Tr("Game_Difficulty_NewGameTitle", "How hard shall the tale be?")
                                       : Tr("Game_Difficulty_Title", "Difficulty");
    TextCentred(cx, y, kLarge, kCream, title.c_str());
    y += X(42.0f);
    const std::string sub =
        new_game ? Tr("Game_Difficulty_NewGameHint", "You can change Easy, Medium and Hard later. Hardcore is for good.")
                 : Tr("Game_Difficulty_DebugHint",
                      "Debug (F8): every level can be picked here, Hardcore and Hardcore+ too.");
    TextCentred(cx, y, kSmall, kCreamDim, sub.c_str(), 0.9f);
    Rule(cx - X(360), cx + X(360), y + X(36.0f), 1.0f);

    const float total = kLevelCount * kCardW + (kLevelCount - 1) * kGap;
    const float x0 = cx - X(total * 0.5f);
    const float cy = ds.y * 0.5f - X(kCardH * 0.5f) + X(20.0f);
    for (int i = 0; i < kLevelCount; ++i) {
      Card(i, ImVec2(x0 + X((kCardW + kGap) * i), cy), i == sel_, false, new_game);
    }

    // Hardcore saving (technical.md 23): the switch on the Hardcore card.
    const bool saving_card = sel_ == 3;
    const bool lock = Dialog().lock_saving.load();
    if (saving_card) {
      const bool on = lock;
      const std::string state = on ? Tr("Game_Difficulty_Saving_OnQuit", "Saving: only on quit")
                                   : Tr("Game_Difficulty_Saving_Original", "Saving: as in the original");
      const std::string hint =
          on ? Tr("Game_Difficulty_Saving_OnQuitHint",
                  "No Save and Continue, no Quit without saving, no reloading. Closing the game saves first.")
             : Tr("Game_Difficulty_Saving_OriginalHint",
                  "Save and Continue, Quit without saving and the reload box all stay.");
      TextCentred(cx, cy + X(kCardH + 22.0f), kNormal, on ? kGold : kCream, state.c_str());
      TextCentred(cx, cy + X(kCardH + 54.0f), kSmall, kCreamDim, hint.c_str(), 0.85f);
    }

    float px = cx - X(saving_card ? 250.0f : 160.0f);
    const float py = ds.y - X(70.0f);
    Prompt(px, py, "A", Tr("Game_Difficulty_Prompt_Choose", "Choose"));
    Prompt(px, py, "B", Tr("Game_Difficulty_Prompt_Back", "Back"));
    if (saving_card) {
      Prompt(px, py, "Y",
             lock ? Tr("Game_Difficulty_Prompt_SavingOnQuit", "Saving: on quit only")
                  : Tr("Game_Difficulty_Prompt_SavingNormal", "Saving: normal"));
    }
  }

  // While a window close waits for the game to save and quit (Hardcore saving, or the pause
  // Save box's Save and Quit to Desktop).
  void ClosingNotice(ImGuiIO& io) {
    const ImVec2 ds = io.DisplaySize;
    const float w = X(560.0f), h = X(74.0f);
    const ImVec2 p0(ds.x * 0.5f - w * 0.5f, X(40.0f));
    dl_->AddRectFilled(p0, ImVec2(p0.x + w, p0.y + h), IM_COL32(18, 14, 9, 225), X(8.0f));
    dl_->AddRect(p0, ImVec2(p0.x + w, p0.y + h), Alpha(kGold, 0.8f), X(8.0f), 0, std::max(1.0f, X(1.4f)));
    const std::string title = CloseIsQuitToDesktop()
                                  ? Tr("Game_QuitToDesktop_Closing_Title", "Saving before the game closes")
                                  : Tr("Game_Difficulty_Closing_Title", "Hardcore: saving before the game closes");
    TextCentred(ds.x * 0.5f, p0.y + X(10.0f), kNormal, kGold, title.c_str());
    TextCentred(ds.x * 0.5f, p0.y + X(42.0f), kSmall, kCreamDim,
                Tr("Game_Difficulty_Closing_Hint",
                   "It waits until the game can save. Close again after 15 s to quit without saving.")
                    .c_str(),
                0.8f);
  }
};

}  // namespace fable2::difficulty
