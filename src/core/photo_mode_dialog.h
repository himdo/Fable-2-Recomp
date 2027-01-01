// fable_2 - Photo mode menu (drawn on the UI thread over the game).
//
// Drawn like one of the game's own menus rather than as a desktop window: the
// game's GUI typeface (src/core/photo_mode_font.h), cream text over a soft
// dark fade on the left, gold highlight on the selected line, pages switched
// with LB / RB, values changed with left / right, and button prompts along the
// bottom. Everything is drawn straight into ImGui's foreground draw list, so
// there are no ImGui windows or widgets.
//
// Input: the D-pad / arrow keys arrive as counters from the guest thread and
// the input poll (photo_mode_state.h nav_*); the mouse is read from ImGuiIO
// (hover selects, click changes, drag on a bar sets it, wheel adjusts).
// The menu only edits fable2::photomode::Settings (under its mutex) and raises
// one-shot requests; the guest thread applies them to the game. The screenshot
// reads the game's own frame, so nothing drawn here is ever in a photo.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include <imgui.h>
#include <rex/logging/log_category.h>
#include <rex/ui/ui_system.h>

#include "fable2_bench_state.h"
#include "fable2_config.h"
#include "photo_mode_font.h"
#include "photo_mode_icons.h"
#include "photo_mode_state.h"
#include "game_locales.h"

#ifdef _WIN32
#include <shellapi.h>
#include <windows.h>
#endif

namespace fable2::photomode {

namespace menu {

// Colours (straight alpha).
constexpr ImU32 kCream = IM_COL32(240, 230, 204, 255);
constexpr ImU32 kCreamDim = IM_COL32(196, 184, 156, 255);
constexpr ImU32 kFaint = IM_COL32(160, 150, 128, 200);
constexpr ImU32 kGold = IM_COL32(218, 182, 98, 255);
constexpr ImU32 kShadow = IM_COL32(0, 0, 0, 200);

inline ImU32 with_alpha(ImU32 c, float a) {
  const int base = int((c >> IM_COL32_A_SHIFT) & 0xFF);
  const int na = std::clamp(int(base * a), 0, 255);
  return (c & ~IM_COL32_A_MASK) | (ImU32(na) << IM_COL32_A_SHIFT);
}

enum class Kind { kToggle, kSlider, kOption, kAction };

struct Box {
  ImVec2 Min, Max;
  bool Contains(ImVec2 p) const { return p.x >= Min.x && p.y >= Min.y && p.x < Max.x && p.y < Max.y; }
  float GetHeight() const { return Max.y - Min.y; }
};

struct Item {
  std::string label;
  std::string desc;
  Kind kind;
  // Slider / toggle / option value (toggle: 0 or 1; option: index).
  std::function<float(const Settings&)> get;
  std::function<void(Settings&, float)> set;
  float lo = 0, hi = 1, step = 0.05f;
  bool log = false;  // step multiplies (1 + step) instead of adding
  std::function<std::string(float)> fmt;
  std::vector<std::string> options;
  std::function<void(Settings&)> action;
  std::function<bool(const Settings&)> visible;
  int special = 0;  // 1 = undo (handled by the menu)
  bool screenshot = false;  // Take Photo: the Enter prompt must not duplicate it
};

struct Page {
  std::string name;
  std::vector<Item> items;
};

inline std::string Fmt(const char* f, float v) {
  char b[48];
  std::snprintf(b, sizeof(b), f, v);
  return b;
}

// --- Localized strings -----------------------------------------------------------
// Resolves a Game_PhotoMode_* key through locales.txt (requested locale ->
// en -> raw id), falling back to the literal English text if the key is absent
// (e.g. a missing re-parse). Every user-facing string in this menu goes through
// here so it tracks the game's live locale.
inline std::string L(std::string_view id, const char* fallback) {
  const std::string t = fable2::menu::ResolveGameTextNarrow(id, fable2::menu::LastGuestLocale());
  return t == id ? fallback : t;
}

// Pose/filter names live in photo_mode_state.h as English data (used by the
// logging and the guest side); the menu resolves its own copies by index.
namespace photo_names {
inline const char* kPoseSlugs[] = {
    "HeroicPose", "SexyPose", "VictoryArmPump", "Dance", "Laugh", "SockPuppet",
    "HatMoustacheHeadband", "ThumbsUp", "ThumbsDown", "Trophy", "Wait", "BlowKiss",
    "Kiss", "PickUpLine", "Whistle", "Worship", "ComeBackToMine", "Apologise",
    "Follow", "Gift", "BloodlustRoar", "Threaten", "Growl", "ScaryLaugh",
    "FakeOut", "Slap", "Extort", "PointAndLaugh", "Insult", "Chicken",
    "VulgarThrust", "KissMyAss", "PlayDead", "Beg", "Belch", "Fart"};
inline const char* kFilterSlugs[] = {
    "Original", "BlackAndWhite", "Noir", "Sepia", "Cyanotype", "Vintage",
    "FadedFilm", "TealAndOrange", "GoldenHour", "CoolNight", "Dusk", "Pastel",
    "Dreamy", "Polaroid", "Kodachrome", "CrossProcess", "Matte", "BleachBypass",
    "HighKey", "LowKey", "Vivid"};
static_assert(sizeof(kPoseSlugs) / sizeof(kPoseSlugs[0]) == kPoseCount, "pose slugs must match kPoses");
static_assert(sizeof(kFilterSlugs) / sizeof(kFilterSlugs[0]) == kFilterPresetCount, "filter slugs must match kFilterPresets");

inline std::string PoseName(int i) {
  if (i < 0 || i >= kPoseCount) return "";
  return L(std::string("Game_PhotoMode_Pose_") + kPoseSlugs[i], kPoses[i].label);
}
inline std::string FilterName(int i) {
  if (i < 0 || i >= kFilterPresetCount) return "";
  return L(std::string("Game_PhotoMode_Filter_") + kFilterSlugs[i], kFilterPresets[i].name);
}
}  // namespace photo_names

// --- Item builders -----------------------------------------------------------------
inline Item Toggle(std::string_view label, std::string_view desc, bool Settings::*m) {
  Item it{std::string(label), std::string(desc), Kind::kToggle};
  it.get = [m](const Settings& s) { return (s.*m) ? 1.0f : 0.0f; };
  it.set = [m](Settings& s, float v) { s.*m = v > 0.5f; };
  it.lo = 0;
  it.hi = 1;
  return it;
}
inline Item Slider(std::string_view label, std::string_view desc, float Settings::*m, float lo, float hi,
                   float step, const char* fmt, bool log = false) {
  Item it{std::string(label), std::string(desc), Kind::kSlider};
  it.get = [m](const Settings& s) { return s.*m; };
  it.set = [m](Settings& s, float v) { s.*m = v; };
  it.lo = lo;
  it.hi = hi;
  it.step = step;
  it.log = log;
  std::string f = fmt;
  it.fmt = [f](float v) { return Fmt(f.c_str(), v); };
  return it;
}
inline Item Multiplier(std::string_view label, std::string_view desc, float Settings::*m, float hi) {
  return Slider(label, desc, m, 0.0f, hi, 0.05f, "%.2fx");
}
inline Item Option(std::string_view label, std::string_view desc, std::vector<std::string> names,
                   std::function<float(const Settings&)> get,
                   std::function<void(Settings&, float)> set) {
  Item it{std::string(label), std::string(desc), Kind::kOption};
  it.options = std::move(names);
  it.get = std::move(get);
  it.set = std::move(set);
  it.lo = 0;
  it.hi = float(it.options.size() - 1);
  return it;
}
inline Item Action(std::string_view label, std::string_view desc, std::function<void(Settings&)> fn) {
  Item it{std::string(label), std::string(desc), Kind::kAction};
  it.action = std::move(fn);
  return it;
}

inline std::filesystem::path PhotosFolder() {
  std::filesystem::path dir = config::Get().photo_mode_screenshot_folder;
  if (dir.empty()) dir = "screenshots";
  if (dir.is_relative()) {
#ifdef _WIN32
    wchar_t buf[MAX_PATH];
    const DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH) return std::filesystem::path(buf).parent_path() / dir;
#endif
  }
  return dir;
}

// Values kept outside Settings (the shot plan) go through these.
inline float ShotGet(int ShotPlan::*m) {
  std::lock_guard<std::mutex> lock(shot_plan_mutex());
  return float(shot_plan_unlocked().*m);
}
inline void ShotSet(int ShotPlan::*m, float v) {
  std::lock_guard<std::mutex> lock(shot_plan_mutex());
  shot_plan_unlocked().*m = int(std::lround(v));
}

inline std::vector<Page> BuildPages() {
  std::vector<Page> pages;

  // Camera ---------------------------------------------------------------------------
  {
    Page p{L("Game_PhotoMode_Page_Camera", "Camera")};
    p.items.push_back(Toggle(L("Game_PhotoMode_Label_PauseTheWorld", "Pause the World"), L("Game_PhotoMode_Desc_PauseTheWorld", "Freeze people, creatures, water and time while you frame the shot."),
                             &Settings::freeze_world));
    p.items.push_back(Toggle(L("Game_PhotoMode_Label_HideTheHUD", "Hide the HUD"), L("Game_PhotoMode_Desc_HideTheHUD", "Hide the health bar, minimap and other on-screen information."),
                             &Settings::hide_hud));
    p.items.push_back(Toggle(L("Game_PhotoMode_Label_HideWorldMarkers", "Hide World Markers"), L("Game_PhotoMode_Desc_HideWorldMarkers", "Hide the glowing quest and interaction markers in the world."),
                             &Settings::hide_world_icons));
    p.items.push_back(Slider(L("Game_PhotoMode_Label_FieldOfView", "Field of View"), L("Game_PhotoMode_Desc_FieldOfView", "Zoom the lens. Lower values bring distant things closer."),
                             &Settings::fov_deg, 5.0f, 120.0f, 1.0f, "%.0f\xC2\xB0"));
    p.items.push_back(Slider(L("Game_PhotoMode_Label_Roll", "Roll"), L("Game_PhotoMode_Desc_Roll", "Tilt the camera to one side."), &Settings::roll_deg, -180.0f, 180.0f,
                             1.0f, "%.0f\xC2\xB0"));
    p.items.push_back(Slider(L("Game_PhotoMode_Label_CameraSpeed", "Camera Speed"), L("Game_PhotoMode_Desc_CameraSpeed", "How fast the camera flies. Hold the left stick in (or Shift) to go faster."),
                             &Settings::move_speed, 0.25f, 40.0f, 0.1f, "%.1f m/s", true));
    p.items.push_back(Slider(L("Game_PhotoMode_Label_LookSpeed", "Look Speed"), L("Game_PhotoMode_Desc_LookSpeed", "How fast the camera turns."), &Settings::look_speed, 0.2f, 3.0f, 0.1f,
                             "%.1fx"));
    p.items.push_back(Action(L("Game_PhotoMode_Label_ResetCamera", "Reset Camera"), L("Game_PhotoMode_Desc_ResetCamera", "Put the camera back where photo mode started."),
                             [](Settings&) { reset_camera_request().store(true); }));
    p.items.push_back(Action(L("Game_PhotoMode_Label_LevelTheHorizon", "Level the Horizon"), L("Game_PhotoMode_Desc_LevelTheHorizon", "Remove any roll."), [](Settings& s) { s.roll_deg = 0.0f; }));
    pages.push_back(std::move(p));
  }

  // Lens -----------------------------------------------------------------------------
  {
    Page p{L("Game_PhotoMode_Page_Lens", "Lens")};
    auto focus = [](const Settings& s) { return s.dof_mode == DofMode::kFocus; };
    p.items.push_back(Option(
        L("Game_PhotoMode_Label_DepthOfField", "Depth of Field"), L("Game_PhotoMode_Desc_DepthOfField", "Blur what is nearer or further than the point you focus on."),
        {L("Game_PhotoMode_DoF_AsInTheGame", "As in the Game"), L("Game_PhotoMode_Off", "Off"), L("Game_PhotoMode_DoF_Focus", "Focus")}, [](const Settings& s) { return float(int(s.dof_mode)); },
        [](Settings& s, float v) { s.dof_mode = static_cast<DofMode>(int(std::lround(v))); }));
    Item it = Slider(L("Game_PhotoMode_Label_FocusDistance", "Focus Distance"), L("Game_PhotoMode_Desc_FocusDistance", "How far from the camera things are sharpest."), &Settings::dof_focus,
                     0.2f, 200.0f, 0.08f, "%.1f m", true);
    it.visible = focus;
    p.items.push_back(it);
    it = Slider(L("Game_PhotoMode_Label_SharpDepth", "Sharp Depth"), L("Game_PhotoMode_Desc_SharpDepth", "How deep the sharp zone around the focus point is."), &Settings::dof_range, 0.05f,
                50.0f, 0.1f, "%.2f m", true);
    it.visible = focus;
    p.items.push_back(it);
    it = Slider(L("Game_PhotoMode_Label_BlurFalloff", "Blur Falloff"), L("Game_PhotoMode_Desc_BlurFalloff", "How gradually things blur outside the sharp zone."), &Settings::dof_falloff, 0.1f,
                100.0f, 0.1f, "%.1f m", true);
    it.visible = focus;
    p.items.push_back(it);
    it = Slider(L("Game_PhotoMode_Label_BlurStrength", "Blur Strength"), L("Game_PhotoMode_Desc_BlurStrength", "How strong the blur is."), &Settings::dof_strength, 0.0f, 1.0f, 0.05f, "%.2f");
    it.visible = focus;
    p.items.push_back(it);
    p.items.push_back(Slider(L("Game_PhotoMode_Label_Vignette", "Vignette"), L("Game_PhotoMode_Desc_Vignette", "Darken the corners of the picture."), &Settings::vignette_a, 0.0f, 1.0f,
                             0.05f, "%.2f"));
    p.items.push_back(Slider(L("Game_PhotoMode_Label_EdgeShadow", "Edge Shadow"), L("Game_PhotoMode_Desc_EdgeShadow", "A second, softer darkening around the edges."), &Settings::vignette_b,
                             0.0f, 1.0f, 0.05f, "%.2f"));
    p.items.push_back(Slider(L("Game_PhotoMode_Label_SoftLens", "Soft Lens"), L("Game_PhotoMode_Desc_SoftLens", "Blur the whole picture."), &Settings::blur, 0.0f, 1.0f, 0.05f, "%.2f"));
    pages.push_back(std::move(p));
  }

  // Colour ---------------------------------------------------------------------------
  {
    Page p{L("Game_PhotoMode_Page_Colour", "Colour")};
    std::vector<std::string> names;
    for (int i = 0; i < kFilterPresetCount; ++i) names.emplace_back(photo_names::FilterName(i));
    p.items.push_back(Option(
        L("Game_PhotoMode_Label_Filter", "Filter"), L("Game_PhotoMode_Desc_Filter", "A colour look for the whole picture. Fine-tune it with the settings below."), names,
        [](const Settings& s) { return float(s.filter); },
        [](Settings& s, float v) {
          s.filter = std::clamp(int(std::lround(v)), 0, kFilterPresetCount - 1);
          apply_filter(s, kFilterPresets[s.filter]);
        }));
    Item strength = Slider(L("Game_PhotoMode_Label_FilterStrength", "Filter Strength"), L("Game_PhotoMode_Desc_FilterStrength", "How strongly the filter is applied."), &Settings::filter_strength,
                           0.0f, 1.0f, 0.05f, "");
    strength.fmt = [](float v) { return Fmt("%.0f%%", v * 100.0f); };
    strength.visible = [](const Settings& s) { return s.filter != 0; };
    p.items.push_back(strength);
    p.items.push_back(Slider(L("Game_PhotoMode_Label_Exposure", "Exposure"), L("Game_PhotoMode_Desc_Exposure", "Brighten or darken the whole picture."), &Settings::exposure, 0.25f, 3.0f,
                             0.05f, "%.2fx"));
    p.items.push_back(Slider(L("Game_PhotoMode_Label_Contrast", "Contrast"), L("Game_PhotoMode_Desc_Contrast", "The difference between light and dark."), &Settings::contrast, 0.4f, 2.5f,
                             0.05f, "%.2fx"));
    p.items.push_back(Slider(L("Game_PhotoMode_Label_Saturation", "Saturation"), L("Game_PhotoMode_Desc_Saturation", "How strong the colours are. 0 is black and white."),
                             &Settings::saturation, 0.0f, 2.5f, 0.05f, "%.2fx"));
    p.items.push_back(Slider(L("Game_PhotoMode_Label_Brightness", "Brightness"), L("Game_PhotoMode_Desc_Brightness", "Lift or lower the mid tones, keeping black and white."),
                             &Settings::brightness, 0.4f, 2.5f, 0.05f, "%.2fx"));
    Item warm = Slider(L("Game_PhotoMode_Label_Warmth", "Warmth"), L("Game_PhotoMode_Desc_Warmth", "Cooler blue or warmer orange light."), &Settings::warmth, -1.0f, 1.0f, 0.05f, "");
    warm.fmt = [](float v) { return std::fabs(v) < 0.005f ? L("Game_PhotoMode_Neutral", "Neutral") : Fmt("%+.2f", v); };
    p.items.push_back(warm);
    Item tint = Slider(L("Game_PhotoMode_Label_Tint", "Tint"), L("Game_PhotoMode_Desc_Tint", "Shift towards green or magenta."), &Settings::tint, -1.0f, 1.0f, 0.05f, "");
    tint.fmt = [](float v) { return std::fabs(v) < 0.005f ? L("Game_PhotoMode_Neutral", "Neutral") : Fmt("%+.2f", v); };
    p.items.push_back(tint);
    p.items.push_back(Action(L("Game_PhotoMode_Label_ResetColour", "Reset Colour"), L("Game_PhotoMode_Desc_ResetColour", "No filter, and every colour setting back to the game's own."),
                             [](Settings& s) {
                               s.filter = 0;
                               s.filter_strength = 1.0f;
                               s.exposure = s.contrast = s.saturation = s.brightness = 1.0f;
                               s.warmth = s.tint = 0.0f;
                             }));
    Item undo = Action(L("Game_PhotoMode_Label_UndoLastChange", "Undo Last Change"), L("Game_PhotoMode_Desc_UndoLastChange", "Put back the setting you changed last."), [](Settings&) {});
    undo.special = 1;
    p.items.push_back(undo);
    pages.push_back(std::move(p));
  }

  // Light: the game's own lighting effects ------------------------------------------------
  {
    Page p{L("Game_PhotoMode_Page_Light", "Light")};
    p.items.push_back(Multiplier(L("Game_PhotoMode_Label_Bloom", "Bloom"), L("Game_PhotoMode_Desc_Bloom", "The glow around bright light."), &Settings::bloom, 5.0f));
    p.items.push_back(Multiplier(L("Game_PhotoMode_Label_BloomThreshold", "Bloom Threshold"), L("Game_PhotoMode_Desc_BloomThreshold", "How bright something must be to glow."),
                                 &Settings::bloom_threshold, 3.0f));
    p.items.push_back(Multiplier(L("Game_PhotoMode_Label_SunBeams", "Sun Beams"), L("Game_PhotoMode_Desc_SunBeams", "Shafts of light from the sun."), &Settings::sun_beams, 5.0f));
    p.items.push_back(Multiplier(L("Game_PhotoMode_Label_FilmTexture", "Film Texture"), L("Game_PhotoMode_Desc_FilmTexture", "The game's own film overlay."), &Settings::overlay, 4.0f));
    p.items.push_back(Multiplier(L("Game_PhotoMode_Label_Fog", "Fog"), L("Game_PhotoMode_Desc_Fog", "Haze in the distance."), &Settings::fog, 4.0f));
    p.items.push_back(Multiplier(L("Game_PhotoMode_Label_GroundMist", "Ground Mist"), L("Game_PhotoMode_Desc_GroundMist", "Mist lying low on the ground."), &Settings::ground_mist, 4.0f));
    p.items.push_back(Action(L("Game_PhotoMode_Label_ResetLight", "Reset Light"), L("Game_PhotoMode_Desc_ResetLight", "Back to the game's own lighting."), [](Settings& s) {
      s.bloom = s.bloom_threshold = s.sun_beams = s.overlay = s.fog = s.ground_mist = 1.0f;
    }));
    pages.push_back(std::move(p));
  }

  // World ----------------------------------------------------------------------------
  {
    Page p{L("Game_PhotoMode_Page_World", "World")};
    p.items.push_back(Toggle(L("Game_PhotoMode_Label_SetTheTimeOfDay", "Set the Time of Day"), L("Game_PhotoMode_Desc_SetTheTimeOfDay", "Choose the hour yourself instead of the game's clock."),
                             &Settings::override_time));
    Item t = Slider(L("Game_PhotoMode_Label_TimeOfDay", "Time of Day"), L("Game_PhotoMode_Desc_TimeOfDay", "Dawn, midday, dusk or the middle of the night."), &Settings::time_hours, 0.0f,
                    23.75f, 0.25f, "");
    t.fmt = [](float v) {
      const int mins = int(std::lround(v * 60.0f)) % (24 * 60);
      char b[16];
      std::snprintf(b, sizeof(b), "%02d:%02d", mins / 60, mins % 60);
      return std::string(b);
    };
    t.visible = [](const Settings& s) { return s.override_time; };
    p.items.push_back(t);
    const std::string mult = L("Game_PhotoMode_MultiplierNote", "1.00x is how the game has it.");
    p.items.push_back(Multiplier(L("Game_PhotoMode_Label_Rain", "Rain"), mult, &Settings::rain, 3.0f));
    p.items.push_back(Multiplier(L("Game_PhotoMode_Label_Snow", "Snow"), mult, &Settings::snow, 3.0f));
    p.items.push_back(Multiplier(L("Game_PhotoMode_Label_Stars", "Stars"), L("Game_PhotoMode_Desc_Stars", "How bright the stars are at night."), &Settings::stars, 3.0f));
    p.items.push_back(Multiplier(L("Game_PhotoMode_Label_MoonGlow", "Moon Glow"), L("Game_PhotoMode_Desc_MoonGlow", "The glow around the moon."), &Settings::moon_glare, 3.0f));
    p.items.push_back(Multiplier(L("Game_PhotoMode_Label_Sun", "Sun"), L("Game_PhotoMode_Desc_Sun", "How bright the sun's disc is."), &Settings::sun_disc, 3.0f));
    pages.push_back(std::move(p));
  }

  // Hero -----------------------------------------------------------------------------
  {
    Page p{L("Game_PhotoMode_Page_Hero", "Hero")};
    Item pose = Action(L("Game_PhotoMode_Label_Pose", "Pose"), L("Game_PhotoMode_Desc_Pose", "Pick one of your hero's expressions from the cards. Resting on a card plays it on your hero; the world runs for the hold time, then freezes again."),
                       [](Settings&) { pose_grid_open().store(true); });
    pose.fmt = [](float) {
      const Settings s = settings_copy();
      return s.pose >= 0 && s.pose < kPoseCount ? photo_names::PoseName(s.pose) : L("Game_PhotoMode_None", "None");
    };
    p.items.push_back(pose);
    Item replay = Action(L("Game_PhotoMode_Label_ReplayPose", "Replay Pose"), L("Game_PhotoMode_Desc_ReplayPose", "Play the last pose again."), [](Settings& s) {
      if (s.pose >= 0 && s.pose < kPoseCount) pose_request().store(s.pose + 1);
    });
    replay.visible = [](const Settings& s) { return s.pose >= 0; };
    p.items.push_back(replay);
    Item hold{L("Game_PhotoMode_Label_PoseHold", "Pose Hold"), L("Game_PhotoMode_Desc_PoseHold", "How long the world runs after a pose before it freezes again. Longer catches later moments of the pose."), Kind::kSlider};
    hold.get = [](const Settings& s) { return s.pose_hold; };
    hold.set = [](Settings& s, float v) { s.pose_hold = v; };
    hold.lo = 0.2f;
    hold.hi = 6.0f;
    hold.step = 0.1f;
    hold.fmt = [](float v) { return Fmt("%.1f s", v); };
    p.items.push_back(hold);
    pages.push_back(std::move(p));
  }

  // Capture --------------------------------------------------------------------------
  {
    Page p{L("Game_PhotoMode_Page_Capture", "Capture")};
    p.items.push_back(Option(
        L("Game_PhotoMode_Label_FramingGuide", "Framing Guide"), L("Game_PhotoMode_Desc_FramingGuide", "Lines to help you compose. Never in the photo."),
        {L("Game_PhotoMode_None", "None"), L("Game_PhotoMode_Guide_RuleOfThirds", "Rule of Thirds"), L("Game_PhotoMode_Guide_Centre", "Centre"), L("Game_PhotoMode_Guide_ThirdsAndCentre", "Thirds and Centre")},
        [](const Settings& s) { return float(s.guides); },
        [](Settings& s, float v) { s.guides = int(std::lround(v)); }));
    p.items.push_back(Option(
        L("Game_PhotoMode_Label_CinemaBars", "Cinema Bars"), L("Game_PhotoMode_Desc_CinemaBars", "Widescreen bars to frame the shot. Never in the photo."),
        {L("Game_PhotoMode_None", "None"), "1.85 : 1", "2.35 : 1", "2.39 : 1"}, [](const Settings& s) { return float(s.letterbox); },
        [](Settings& s, float v) { s.letterbox = int(std::lround(v)); }));
    Item timer{L("Game_PhotoMode_Label_SelfTimer", "Self-Timer"), L("Game_PhotoMode_Desc_SelfTimer", "Wait before taking the photo."), Kind::kSlider};
    timer.get = [](const Settings&) { return ShotGet(&ShotPlan::delay_s); };
    timer.set = [](Settings&, float v) { ShotSet(&ShotPlan::delay_s, v); };
    timer.lo = 0;
    timer.hi = 30;
    timer.step = 1;
    timer.fmt = [](float v) { return v < 0.5f ? L("Game_PhotoMode_Off", "Off") : Fmt("%.0f s", v); };
    p.items.push_back(timer);
    Item burst{L("Game_PhotoMode_Label_Burst", "Burst"), L("Game_PhotoMode_Desc_Burst", "How many photos to take in a row."), Kind::kSlider};
    burst.get = [](const Settings&) { return ShotGet(&ShotPlan::shots); };
    burst.set = [](Settings&, float v) { ShotSet(&ShotPlan::shots, v); };
    burst.lo = 1;
    burst.hi = 10;
    burst.step = 1;
    burst.fmt = [](float v) {
      if (v < 1.5f) return L("Game_PhotoMode_Single", "Single");
      return fable2::menu::ResolveGameTextF("Game_PhotoMode_BurstPhotos", fable2::menu::LastGuestLocale(),
                                            {std::to_string(int(v))});
    };
    p.items.push_back(burst);
    Item gap{L("Game_PhotoMode_Label_BurstInterval", "Burst Interval"), L("Game_PhotoMode_Desc_BurstInterval", "The time between photos in a burst."), Kind::kSlider};
    gap.get = [](const Settings&) { return ShotGet(&ShotPlan::spacing_ms); };
    gap.set = [](Settings&, float v) { ShotSet(&ShotPlan::spacing_ms, v); };
    gap.lo = 100;
    gap.hi = 2000;
    gap.step = 50;
    gap.fmt = [](float v) { return Fmt("%.2f s", v / 1000.0f); };
    p.items.push_back(gap);
    auto take_photo = Action(L("Game_PhotoMode_Label_TakePhoto", "Take Photo"), L("Game_PhotoMode_Desc_TakePhoto", "Saved as a PNG in the screenshots folder next to the game."),
                             [](Settings&) { screenshot_request().store(true); });
    take_photo.screenshot = true;
    p.items.push_back(take_photo);
    {
      // Controller shortcut that opens / closes photo mode (saved to
      // fable2_config.toml, [photo_mode] gamepad_toggle).
      static const uint16_t kPresets[] = {kPadGuide, 0x0040 | 0x0080, 0x0010 | 0x0020, 0x0100 | 0x0200, 0};
      Item sc = Option(
          L("Game_PhotoMode_Label_ControllerShortcut", "Controller Shortcut"), L("Game_PhotoMode_Desc_ControllerShortcut", "The controller buttons that open and close photo mode."),
          {"Guide", "L3 + R3", "Back + Start", "LB + RB", L("Game_PhotoMode_Off", "Off")},
          [](const Settings&) {
            const uint16_t m = pad_toggle_mask().load();
            for (int i = 0; i < 5; ++i)
              if (kPresets[i] == m) return float(i);
            return -1.0f;  // recorded combination: the next step goes to Guide
          },
          [](Settings&, float v) { set_pad_toggle(kPresets[std::clamp(int(std::lround(v)), 0, 4)]); });
      sc.fmt = [](float) { return PadComboName(pad_toggle_mask().load()); };
      p.items.push_back(sc);
      p.items.push_back(Action(L("Game_PhotoMode_Label_RecordShortcut", "Record Shortcut"), L("Game_PhotoMode_Desc_RecordShortcut", "Hold the controller buttons you want, then let go of them."), [](Settings&) {
                                 pad_rebind_started_ms().store(now_ms());
                                 pad_rebinding().store(true);
                               }));
    }
    p.items.push_back(Action(L("Game_PhotoMode_Label_OpenPhotoFolder", "Open Photo Folder"), L("Game_PhotoMode_Desc_OpenPhotoFolder", "Show your photos in Explorer."), [](Settings&) {
#ifdef _WIN32
      const std::filesystem::path dir = PhotosFolder();
      std::error_code ec;
      std::filesystem::create_directories(dir, ec);
      ShellExecuteW(nullptr, L"open", dir.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#endif
    }));
    pages.push_back(std::move(p));
  }
  return pages;
}

}  // namespace menu

class PhotoModeDialog final : public rex::ui::DialogBase {
 public:
  PhotoModeDialog() : pages_(menu::BuildPages()) {}

  // Re-resolves every localized string in the menu (page tabs, item labels and
  // descriptions, option names, prompts). Called from the locale-change path
  // (the app re-reads the game's locale on each menu rebuild and marshals
  // this to the UI thread, the same way it refreshes the window title).
  void RefreshLocales() { pages_ = menu::BuildPages(); }

 protected:
  // Only while it shows, so that a hidden panel does not keep the window repainting.
  bool NeedsContinuousPaint() const override { return active(); }

  // Always true: false would remove the panel for good.
  bool Draw(ImGuiIO& io) override {
    const bool on = active() && !fable2::bench::Running();  // a benchmark shows its own text
    if (on && !was_on_) {
      // Fresh each time: first page, first line, nothing queued.
      page_ = 0;
      sel_ = 0;
      nav_y().store(0);
      nav_x().store(0);
      nav_tab().store(0);
      nav_tab_direct().store(0);
      nav_activate().store(0);
      nav_back().store(0);
      pose_grid_open().store(false);
      opened_ms_ = now_ms();
    }
    was_on_ = on;
    if (!on) {
      ui_wants_mouse().store(false, std::memory_order_relaxed);
      ui_wants_keyboard().store(false, std::memory_order_relaxed);
      return true;
    }
    k_ = std::max(0.5f, io.DisplaySize.y / 720.0f);
    dl_ = ImGui::GetForegroundDrawList();
    const bool shown = panel_visible().load(std::memory_order_relaxed);

    Settings s = settings_copy();
    const Settings before = s;

    DrawGuides(io, s);
    if (shown) {
      HandleInput(io, s);
      DrawMenu(io, s);
    } else {
      // Menu hidden: A / Enter still takes the photo.
      if (nav_activate().exchange(0) > 0) screenshot_request().store(true);
      nav_y().store(0);
      nav_x().store(0);
      nav_tab().store(0);
      nav_tab_direct().store(0);
      mouse_in_panel_ = false;
    }
    DrawPrompts(io, shown);
    DrawStatus(io);

    {
      std::lock_guard<std::mutex> lock(settings_mutex());
      // Only copy what the menu changed, so a value the guest moved in the
      // meantime (roll / FOV keys) is not overwritten with a stale copy.
      MergeChanged(before, s, settings_unlocked());
    }
    ui_wants_mouse().store(shown && mouse_in_panel_, std::memory_order_relaxed);
    ui_wants_keyboard().store(false, std::memory_order_relaxed);

    // Mouse wheel over the game (not over the menu) zooms.
    if (!(shown && mouse_in_panel_) && io.MouseWheel != 0.0f) {
      float w = wheel_acc().load(std::memory_order_relaxed);
      while (!wheel_acc().compare_exchange_weak(w, w + io.MouseWheel)) {
      }
    }
    return true;
  }

 private:
  std::vector<menu::Page> pages_;
  int page_ = 0;
  int sel_ = 0;  // index into the page's visible items
  bool was_on_ = false;
  int64_t opened_ms_ = 0;
  float k_ = 1.0f;  // pixels per 720p unit
  ImDrawList* dl_ = nullptr;
  bool mouse_in_panel_ = false;
  ImVec2 last_mouse_{-1e9f, -1e9f};
  int drag_row_ = -1;  // slider being dragged with the mouse
  // Undo: settings before the current run of changes to one line.
  Settings undo_{};
  bool has_undo_ = false;
  int last_changed_ = -1;
  int last_changed_page_ = -1;
  // Status toast.
  std::string toast_;
  int64_t toast_ms_ = 0;

  // Layout, in 720p units.
  // Text sizes are the game's own three menu fonts at their native line
  // heights on its 720p canvas (gui_large / gui_normal / gui_small), scaled
  // with the window height exactly like the game's text.
  static constexpr float kLarge = 32.0f;
  static constexpr float kNormal = 27.0f;
  static constexpr float kSmall = 24.0f;
  static constexpr float kLeft = 64.0f;     // text column
  static constexpr float kRight = 500.0f;   // value column right edge
  static constexpr float kTitleY = 40.0f;
  static constexpr float kTabsY = 94.0f;
  static constexpr float kListY = 140.0f;
  static constexpr float kRow = 34.0f;
  static constexpr float kText = kNormal;   // menu lines
  static constexpr float kBar = 110.0f;     // slider bar width

  float X(float v) const { return v * k_; }

  std::vector<int> Visible(const Settings& s) const {
    std::vector<int> v;
    const auto& items = pages_[page_].items;
    for (int i = 0; i < int(items.size()); ++i)
      if (!items[i].visible || items[i].visible(s)) v.push_back(i);
    return v;
  }

  // --- Text ------------------------------------------------------------------------
  // `size` is one of kLarge / kNormal / kSmall; `scale` shrinks or grows it
  // for the few places that need it (button letters, the countdown).
  float TextW(const char* t, float size, float scale = 1.0f) const {
    if (gamefont::AnyReady()) return gamefont::Measure(t, X(size) * scale, size);
    return float(std::strlen(t)) * 7.0f;  // default ImGui font fallback
  }
  void Text(ImVec2 p, float size, ImU32 col, const char* t, bool shadow = true, float scale = 1.0f) {
    if (gamefont::AnyReady()) {
      const float sz = X(size) * scale;
      if (shadow) {
        const float o = std::max(1.0f, sz * 0.06f);
        gamefont::Draw(dl_, ImVec2(p.x + o, p.y + o), sz, size,
                       menu::with_alpha(menu::kShadow, ((col >> 24) & 0xFF) / 255.0f), t);
      }
      gamefont::Draw(dl_, p, sz, size, col, t);
    } else {
      if (shadow) dl_->AddText(ImVec2(p.x + 1, p.y + 1), menu::kShadow, t, nullptr);
      dl_->AddText(p, col, t, nullptr);
    }
  }
  void TextRight(float right_x, float y, float size, ImU32 col, const char* t) {
    Text(ImVec2(right_x - TextW(t, size), y), size, col, t);
  }
  // Word-wrapped text; returns the height used.
  float TextWrapped(ImVec2 p, float size, float width, ImU32 col, const char* t) {
    std::string line, word;
    float y = p.y;
    auto flush = [&]() {
      if (!line.empty()) Text(ImVec2(p.x, y), size, col, line.c_str());
      y += X(size) * 1.05f;
      line.clear();
    };
    const std::string all = t;
    size_t i = 0;
    while (i <= all.size()) {
      const size_t j = all.find(' ', i);
      word = all.substr(i, j == std::string::npos ? std::string::npos : j - i);
      const std::string trial = line.empty() ? word : line + " " + word;
      if (!line.empty() && TextW(trial.c_str(), size) > width) {
        flush();
        line = word;
      } else {
        line = trial;
      }
      if (j == std::string::npos) break;
      i = j + 1;
    }
    flush();
    return y - p.y;
  }

  // --- Ornaments ---------------------------------------------------------------------
  void Diamond(ImVec2 c, float r, ImU32 col) {
    dl_->AddQuadFilled(ImVec2(c.x, c.y - r), ImVec2(c.x + r, c.y), ImVec2(c.x, c.y + r), ImVec2(c.x - r, c.y),
                       col);
  }
  // A thin gold rule that fades out at both ends, with a diamond in the middle.
  void Rule(float x0, float x1, float y, float alpha = 1.0f) {
    const float mid = (x0 + x1) * 0.5f;
    const float h = std::max(1.0f, X(1.2f));
    const ImU32 g = menu::with_alpha(menu::kGold, 0.85f * alpha);
    const ImU32 z = menu::with_alpha(menu::kGold, 0.0f);
    dl_->AddRectFilledMultiColor(ImVec2(x0, y), ImVec2(mid, y + h), z, g, g, z);
    dl_->AddRectFilledMultiColor(ImVec2(mid, y), ImVec2(x1, y + h), g, z, z, g);
    Diamond(ImVec2(mid, y + h * 0.5f), X(3.5f), g);
  }
  void Chevron(ImVec2 c, float r, bool right, ImU32 col) {
    const float d = right ? 1.0f : -1.0f;
    dl_->AddTriangleFilled(ImVec2(c.x + d * r, c.y), ImVec2(c.x - d * r * 0.6f, c.y - r),
                           ImVec2(c.x - d * r * 0.6f, c.y + r), col);
  }

  // Xbox 360-style face button / bumper / key cap, followed by its label.
  // Returns the width used.
  float Prompt(float x, float y, const char* button, const char* label, bool measure_only = false) {
    const float size = kSmall;
    float w = 0.0f;
    const float h = X(30.0f);
    const float cy = y + h * 0.5f;
    struct Face { const char* name; ImU32 col; };
    static const Face kFaces[] = {{"A", IM_COL32(92, 168, 58, 255)},
                                  {"B", IM_COL32(204, 56, 44, 255)},
                                  {"X", IM_COL32(48, 108, 206, 255)},
                                  {"Y", IM_COL32(226, 178, 34, 255)}};
    const Face* face = nullptr;
    for (const Face& f : kFaces)
      if (std::strcmp(f.name, button) == 0) face = &f;
    const int game_icon = gameicons::Find(button);
    if (gameicons::Ready(game_icon)) {
      // The game's own button art (gui_textures.bnk), a little larger than the
      // cap since the art has a margin around the button.
      const float s = h * 1.25f;
      if (!measure_only) gameicons::Draw(dl_, game_icon, ImVec2(x - (s - h) * 0.5f, cy - s * 0.5f), s);
      w = h;
    } else if (face) {
      const float r = h * 0.5f;
      if (!measure_only) {
        dl_->AddCircleFilled(ImVec2(x + r, cy), r, IM_COL32(20, 20, 20, 230), 24);
        dl_->AddCircleFilled(ImVec2(x + r, cy), r * 0.84f, face->col, 24);
        const float tw = TextW(button, size, 0.82f);
        Text(ImVec2(x + r - tw * 0.5f, cy - X(size) * 0.82f * 0.52f), size, IM_COL32(255, 255, 255, 255), button,
             false, 0.82f);
      }
      w = h;
    } else {
      // Bumpers and keys: a rounded cap with the name inside.
      const float tw = TextW(button, size, 0.78f);
      const float cw = std::max(h, tw + X(14.0f));
      if (!measure_only) {
        dl_->AddRectFilled(ImVec2(x, y), ImVec2(x + cw, y + h), IM_COL32(18, 16, 12, 220), X(6.0f), 0);
        dl_->AddRect(ImVec2(x, y), ImVec2(x + cw, y + h), menu::with_alpha(menu::kCreamDim, 0.8f), X(6.0f), 0,
                     std::max(1.0f, X(1.2f)));
        Text(ImVec2(x + (cw - tw) * 0.5f, cy - X(size) * 0.78f * 0.52f), size, menu::kCream, button, false, 0.78f);
      }
      w = cw;
    }
    if (label && *label) {
      w += X(8.0f);
      if (!measure_only) Text(ImVec2(x + w, cy - X(size) * 0.52f), size, menu::kCream, label);
      w += TextW(label, size);
    }
    return w;
  }

  // --- Input -------------------------------------------------------------------------------
  void Adjust(const menu::Item& it, Settings& s, int dir) {
    // Actions have no value: Left / Right (or the wheel) on one does nothing.
    // (Calling the empty getter threw std::bad_function_call and ended the game.)
    if (dir == 0 || it.kind == menu::Kind::kAction || !it.get || !it.set) return;
    const float v = it.get(s);
    float nv = v;
    switch (it.kind) {
      case menu::Kind::kToggle:
        nv = v > 0.5f ? 0.0f : 1.0f;
        break;
      case menu::Kind::kOption: {
        const int n = int(it.options.size());
        nv = float(((int(std::lround(v)) + dir) % n + n) % n);
        break;
      }
      case menu::Kind::kSlider:
        if (it.log)
          nv = v * std::pow(1.0f + it.step, float(dir));
        else
          nv = std::round((v + it.step * dir) / it.step) * it.step;
        nv = std::clamp(nv, it.lo, it.hi);
        break;
      case menu::Kind::kAction:
        return;
    }
    if (nv != v) it.set(s, nv);
  }

  void Activate(const menu::Item& it, Settings& s) {
    if (it.special == 1) {
      if (has_undo_) {
        s = undo_;
        has_undo_ = false;
        last_changed_ = -1;
      }
    } else if (it.kind == menu::Kind::kAction) {
      it.action(s);
    } else if (it.kind == menu::Kind::kToggle || it.kind == menu::Kind::kOption) {
      Adjust(it, s, 1);
    } else {
      screenshot_request().store(true);
    }
  }

  void SetPage(int p) {
    const int n = int(pages_.size());
    page_ = ((p % n) + n) % n;
    sel_ = 0;
    drag_row_ = -1;
  }

  // Row rectangle for visible line i (screen pixels).
  menu::Box RowRect(int i) const {
    const float y = X(kListY + kRow * i);
    return menu::Box{ImVec2(X(kLeft - 26.0f), y), ImVec2(X(kRight + 18.0f), y + X(kRow))};
  }
  float BarX0() const { return X(kRight - kBar); }
  float BarX1() const { return X(kRight); }

  // --- Pose cards -----------------------------------------------------------------------
  // A page of kPoseColumns x kPoseRows cards (the game's expression icons) in
  // place of the list, after Banjo Re-Tooie's pose cards:
  //  - the pose under the cursor plays on the hero after a short pause (live
  //    preview), so the hero shows it as well as the card;
  //  - A / Enter / a click chooses it and goes back to the list, B / Esc / a
  //    right click cancels and puts the pose chosen before back;
  //  - D-pad / arrows / left stick move (held keys repeat), LB / RB turn a page,
  //    the mouse wheel scrolls a row;
  //  - LT / RT, [ / ] or dragging the bar under the cards scrub the pose hold
  //    (how far into the pose the world freezes) and play it again.
  int grid_cursor_ = 0;
  bool grid_was_open_ = false;
  int grid_prev_pose_ = -1;   // pose chosen when the cards opened (cancel puts it back)
  int grid_previewed_ = -1;   // pose last played as a preview
  int64_t preview_due_ms_ = 0;
  int grid_page_shown_ = 0;   // for the page slide
  int64_t slide_ms_ = 0;
  int slide_dir_ = 0;
  bool hold_drag_ = false;
  static constexpr float kCardW = 104.0f;
  static constexpr float kCardH = 80.0f;
  static constexpr float kIcon = 60.0f;
  static constexpr int64_t kPreviewDelayMs = 350;  // pause before the hovered pose plays
  static constexpr float kHoldLo = 0.2f, kHoldHi = 6.0f;

  menu::Box CardRect(int slot) const {
    const int c = slot % kPoseColumns, r = slot / kPoseColumns;
    const float x = X(kLeft - 14.0f + kCardW * c);
    const float y = X(kListY + kCardH * r);
    return menu::Box{ImVec2(x, y), ImVec2(x + X(kCardW - 8.0f), y + X(kCardH - 8.0f))};
  }
  float GridBottom() const { return X(kListY + kCardH * kPoseRows); }
  // The pose hold bar under the cards.
  float HoldBarY() const { return GridBottom() + X(62.0f); }
  float HoldBarX0() const { return X(kLeft + 118.0f); }
  float HoldBarX1() const { return X(kRight - 70.0f); }

  void MoveCursor(int to) {
    to = std::clamp(to, 0, kPoseCount - 1);
    if (to == grid_cursor_) return;
    grid_cursor_ = to;
    preview_due_ms_ = now_ms() + kPreviewDelayMs;
  }
  void CloseGrid() {
    pose_grid_open().store(false);
    preview_due_ms_ = 0;
    hold_drag_ = false;
  }
  void Choose(Settings& s) {
    s.pose = grid_cursor_;
    // Play it now unless the preview of this card already did.
    if (grid_previewed_ != grid_cursor_ || preview_due_ms_ != 0) pose_request().store(grid_cursor_ + 1);
    CloseGrid();
  }
  void Cancel(Settings& s) {
    if (grid_previewed_ >= 0 && grid_previewed_ != grid_prev_pose_) {
      if (grid_prev_pose_ >= 0) {
        pose_request().store(grid_prev_pose_ + 1);  // the pose chosen before
      } else {
        world_run_request().store(3000);  // let the preview finish back to idle
      }
    }
    s.pose = grid_prev_pose_;
    CloseGrid();
  }

  void HandleGrid(ImGuiIO& io, Settings& s) {
    if (!grid_was_open_) {
      REXSYS_INFO("[photo-mode] pose cards opened");
      // Just opened: start on the chosen pose, nothing played yet.
      grid_prev_pose_ = s.pose;
      if (s.pose >= 0) grid_cursor_ = s.pose;
      grid_previewed_ = -1;
      preview_due_ms_ = 0;
      grid_page_shown_ = grid_cursor_ / kPosePage;
      slide_ms_ = 0;
    }
    nav_tab_direct().store(0);
    grid_cursor_ = std::clamp(grid_cursor_, 0, kPoseCount - 1);
    if (const int t = nav_tab().exchange(0); t != 0) MoveCursor(grid_cursor_ + t * kPosePage);
    if (const int dy = nav_y().exchange(0); dy != 0) {
      const int n = grid_cursor_ + dy * kPoseColumns;
      if (n >= 0 && n < kPoseCount) MoveCursor(n);
      else if (dy > 0) MoveCursor(kPoseCount - 1);  // short last row
    }
    if (const int dx = nav_x().exchange(0); dx != 0) MoveCursor(grid_cursor_ + dx);
    if (const int sc = nav_scrub().exchange(0); sc != 0) {
      s.pose_hold = std::clamp(std::round((s.pose_hold + 0.1f * sc) * 10.0f) / 10.0f, kHoldLo, kHoldHi);
      preview_due_ms_ = now_ms() + kPreviewDelayMs;  // play it again at the new hold
    }
    if (nav_activate().exchange(0) > 0) {
      Choose(s);
      return;
    }
    if (nav_back().exchange(0) > 0) {
      Cancel(s);
      return;
    }

    // Mouse: hover moves the cursor, a click chooses, a right click cancels,
    // the wheel scrolls a row, dragging the bar scrubs the hold.
    const ImVec2 m = io.MousePos;
    const bool moved = std::fabs(m.x - last_mouse_.x) + std::fabs(m.y - last_mouse_.y) > 0.5f;
    last_mouse_ = m;
    mouse_in_panel_ = m.x >= 0 && m.x < X(kRight + 60.0f) && m.y >= 0 && m.y < io.DisplaySize.y;
    if (moved && mouse_in_panel_) prompts_pad().store(false, std::memory_order_relaxed);
    if (mouse_in_panel_ && io.MouseWheel != 0.0f) {
      const int n = grid_cursor_ + (io.MouseWheel > 0 ? -kPoseColumns : kPoseColumns);
      if (n >= 0 && n < kPoseCount) MoveCursor(n);
    }
    const float by = HoldBarY();
    if (io.MouseClicked[0] && m.y > by - X(14.0f) && m.y < by + X(14.0f) && m.x > HoldBarX0() - X(10.0f) &&
        m.x < HoldBarX1() + X(10.0f))
      hold_drag_ = true;
    if (hold_drag_) {
      const float t = std::clamp((m.x - HoldBarX0()) / (HoldBarX1() - HoldBarX0()), 0.0f, 1.0f);
      s.pose_hold = std::round((kHoldLo + (kHoldHi - kHoldLo) * t) * 10.0f) / 10.0f;
      if (!io.MouseDown[0]) {
        hold_drag_ = false;
        preview_due_ms_ = now_ms() + 50;  // play it again at the new hold
      }
    } else {
      const int page = grid_cursor_ / kPosePage;
      for (int slot = 0; slot < kPosePage; ++slot) {
        const int index = page * kPosePage + slot;
        if (index >= kPoseCount) break;
        if (!CardRect(slot).Contains(m)) continue;
        if (moved) MoveCursor(index);
        if (io.MouseClicked[0]) {
          MoveCursor(index);
          Choose(s);
          return;
        }
        break;
      }
    }
    if (io.MouseClicked[1] && mouse_in_panel_) {
      Cancel(s);
      return;
    }

    // Live preview of the card under the cursor once it has rested there.
    if (preview_due_ms_ != 0 && now_ms() >= preview_due_ms_) {
      preview_due_ms_ = 0;
      grid_previewed_ = grid_cursor_;
      pose_request().store(grid_cursor_ + 1);
    }
  }

  void DrawGrid(const Settings& s, float fade) {
    const int page = grid_cursor_ / kPosePage;
    const int pages = (kPoseCount + kPosePage - 1) / kPosePage;
    // Pages slide in from the side they were turned to.
    if (page != grid_page_shown_) {
      slide_dir_ = page > grid_page_shown_ ? 1 : -1;
      grid_page_shown_ = page;
      slide_ms_ = now_ms();
    }
    float slide = 1.0f;
    if (slide_ms_ != 0) {
      slide = std::clamp(float(now_ms() - slide_ms_) / 180.0f, 0.0f, 1.0f);
      slide = 1.0f - (1.0f - slide) * (1.0f - slide);  // ease out
      if (slide >= 1.0f) slide_ms_ = 0;
    }
    const float offset = (1.0f - slide) * X(48.0f) * float(slide_dir_);
    const float cards_fade = fade * (0.35f + 0.65f * slide);
    // The cursor card breathes a little.
    const float pulse = 0.5f + 0.5f * std::sin(float(now_ms() % 100000) / 1000.0f * 4.0f);

    for (int slot = 0; slot < kPosePage; ++slot) {
      const int index = page * kPosePage + slot;
      if (index >= kPoseCount) break;
      menu::Box r = CardRect(slot);
      r.Min.x += offset;
      r.Max.x += offset;
      const bool cur = index == grid_cursor_;
      const bool chosen = index == s.pose;
      if (cur) {
        // Soft gold glow behind the cursor card.
        const float gl = X(5.0f);
        dl_->AddRectFilled(ImVec2(r.Min.x - gl, r.Min.y - gl), ImVec2(r.Max.x + gl, r.Max.y + gl),
                           menu::with_alpha(menu::kGold, (0.10f + 0.10f * pulse) * cards_fade), X(9.0f), 0);
      }
      dl_->AddRectFilled(r.Min, r.Max, IM_COL32(18, 15, 10, int((cur ? 225 : 160) * cards_fade)), X(6.0f), 0);
      const ImU32 edge = cur      ? menu::with_alpha(menu::kGold, cards_fade)
                         : chosen ? menu::with_alpha(menu::kGold, 0.55f * cards_fade)
                                  : menu::with_alpha(menu::kCreamDim, 0.22f * cards_fade);
      dl_->AddRect(r.Min, r.Max, edge, X(6.0f), 0, std::max(1.0f, X(cur ? 2.0f : 1.0f)));
      const float icon = X(kIcon) * (cur ? 1.08f : 1.0f);
      const ImVec2 c((r.Min.x + r.Max.x) * 0.5f, (r.Min.y + r.Max.y) * 0.5f);
      const int img = gameicons::FindExtra(kPoses[index].icon);
      if (gameicons::ExtraReady(img)) {
        gameicons::DrawExtra(dl_, img, ImVec2(c.x - icon * 0.5f, c.y - icon * 0.5f), icon,
                             menu::with_alpha(IM_COL32(255, 255, 255, 255), (cur || chosen ? 1.0f : 0.72f) * cards_fade));
      } else {
        // No icon (game data missing or not decodable): the name instead.
        TextWrapped(ImVec2(r.Min.x + X(6.0f), r.Min.y + X(8.0f)), kSmall, (r.Max.x - r.Min.x) - X(12.0f),
                    menu::with_alpha(cur ? menu::kCream : menu::kCreamDim, cards_fade), menu::photo_names::PoseName(index).c_str());
      }
      if (chosen)
        Diamond(ImVec2(r.Max.x - X(9.0f), r.Min.y + X(9.0f)), X(4.0f), menu::with_alpha(menu::kGold, cards_fade));
    }

    // Under the cards: the name of the card under the cursor, the page, and
    // the pose hold bar.
    const float y = GridBottom() + X(2.0f);
    Rule(X(kLeft - 14.0f), X(kRight + 10.0f), y, 0.5f * fade);
    Text(ImVec2(X(kLeft), y + X(8.0f)), kNormal, menu::with_alpha(menu::kCream, fade), menu::photo_names::PoseName(grid_cursor_).c_str());
    if (pages > 1) {
      const std::string pg = std::to_string(page + 1) + " / " + std::to_string(pages);
      TextRight(X(kRight), y + X(11.0f), kSmall, menu::with_alpha(menu::kFaint, fade), pg.c_str());
    }
    const float by = HoldBarY();
    const float ly = by - X(kSmall) * 0.52f;
    Text(ImVec2(X(kLeft), ly), kSmall, menu::with_alpha(menu::kCreamDim, fade), menu::L("Game_PhotoMode_Hold", "Hold").c_str());
    const bool pad = prompts_pad().load(std::memory_order_relaxed);
    {
      // LT / [ on the left of the bar, RT / ] on the right.
      const float pw = Prompt(0, 0, pad ? "LT" : "[", nullptr, true);
      Prompt(HoldBarX0() - pw - X(10.0f), by - X(15.0f), pad ? "LT" : "[", nullptr);
      Prompt(HoldBarX1() + X(10.0f), by - X(15.0f), pad ? "RT" : "]", nullptr);
    }
    const float t = std::clamp((s.pose_hold - kHoldLo) / (kHoldHi - kHoldLo), 0.0f, 1.0f);
    const float bh = std::max(2.0f, X(3.0f));
    const float x0 = HoldBarX0(), x1 = HoldBarX1();
    dl_->AddRectFilled(ImVec2(x0, by - bh * 0.5f), ImVec2(x1, by + bh * 0.5f), IM_COL32(255, 255, 255, int(40 * fade)),
                       bh * 0.5f, 0);
    dl_->AddRectFilled(ImVec2(x0, by - bh * 0.5f), ImVec2(x0 + (x1 - x0) * t, by + bh * 0.5f),
                       menu::with_alpha(menu::kGold, fade), bh * 0.5f, 0);
    Diamond(ImVec2(x0 + (x1 - x0) * t, by), X(hold_drag_ ? 7.0f : 6.0f), menu::with_alpha(menu::kGold, fade));
    const std::string hv = menu::Fmt("%.1f s", s.pose_hold);
    TextRight(X(kRight + 10.0f), ly, kSmall, menu::with_alpha(menu::kCream, fade), hv.c_str());
  }

  void HandleInput(ImGuiIO& io, Settings& s) {
    const bool grid = pose_grid_open().load();
    if (grid) {
      HandleGrid(io, s);
      grid_was_open_ = pose_grid_open().load();
      return;
    }
    grid_was_open_ = false;
    nav_back().store(0);
    nav_scrub().store(0);
    const Settings start = s;
    if (const int d = nav_tab_direct().exchange(0); d > 0 && d <= int(pages_.size())) SetPage(d - 1);
    if (const int t = nav_tab().exchange(0); t != 0) SetPage(page_ + t);

    std::vector<int> vis = Visible(s);
    if (vis.empty()) return;
    sel_ = std::clamp(sel_, 0, int(vis.size()) - 1);

    if (const int dy = nav_y().exchange(0); dy != 0) {
      const int n = int(vis.size());
      sel_ = ((sel_ + dy) % n + n) % n;
    }
    const auto& items = pages_[page_].items;
    if (const int dx = nav_x().exchange(0); dx != 0) {
      const auto& it = items[vis[sel_]];
      if (it.kind == menu::Kind::kToggle || it.kind == menu::Kind::kOption)
        Adjust(it, s, dx > 0 ? 1 : -1);
      else
        for (int i = 0; i < std::abs(dx); ++i) Adjust(it, s, dx > 0 ? 1 : -1);
    }
    for (int a = nav_activate().exchange(0); a > 0; --a) Activate(items[vis[sel_]], s);

    // Mouse.
    const ImVec2 m = io.MousePos;
    const bool moved = std::fabs(m.x - last_mouse_.x) + std::fabs(m.y - last_mouse_.y) > 0.5f;
    last_mouse_ = m;
    mouse_in_panel_ = m.x >= 0 && m.x < X(kRight + 60.0f) && m.y >= 0 && m.y < io.DisplaySize.y;
    if (moved && mouse_in_panel_) prompts_pad().store(false, std::memory_order_relaxed);

    // Page names.
    if (io.MouseClicked[0]) {
      float x = X(kLeft);
      for (int p = 0; p < int(pages_.size()); ++p) {
        const float w = TextW(pages_[p].name.c_str(), kSmall);
        if (m.x >= x - X(6) && m.x < x + w + X(6) && m.y >= X(kTabsY - 4) && m.y < X(kTabsY + 30)) {
          SetPage(p);
          vis = Visible(s);
          return;
        }
        x += w + X(20.0f);
      }
    }
    if (!io.MouseDown[0]) drag_row_ = -1;
    for (int i = 0; i < int(vis.size()); ++i) {
      const menu::Box r = RowRect(i);
      if (!r.Contains(m)) continue;
      if (moved && drag_row_ < 0) sel_ = i;
      const auto& it = items[vis[i]];
      if (io.MouseClicked[0]) {
        sel_ = i;
        if (it.kind == menu::Kind::kSlider && m.x >= BarX0() - X(8)) {
          drag_row_ = i;
        } else if (it.kind == menu::Kind::kOption && m.x < BarX0() + X(kBar * 0.5f) && m.x > BarX0() - X(60)) {
          Adjust(it, s, -1);
        } else {
          Activate(it, s);
        }
      }
      if (io.MouseWheel != 0.0f && it.kind != menu::Kind::kAction) {
        sel_ = i;
        Adjust(it, s, io.MouseWheel > 0 ? 1 : -1);
      }
      break;
    }
    if (drag_row_ >= 0 && drag_row_ < int(vis.size())) {
      const auto& it = items[vis[drag_row_]];
      float t = std::clamp((m.x - BarX0()) / (BarX1() - BarX0()), 0.0f, 1.0f);
      float v = it.log ? it.lo * std::pow(it.hi / it.lo, t) : it.lo + (it.hi - it.lo) * t;
      if (!it.log && it.step > 0) v = std::round(v / it.step) * it.step;
      it.set(s, std::clamp(v, it.lo, it.hi));
    }

    // Undo keeps the settings from before a run of changes to one line.
    if (std::memcmp(&start, &s, sizeof(Settings)) != 0) {
      const int line = vis.empty() ? -1 : vis[std::min(sel_, int(vis.size()) - 1)];
      if (line != last_changed_ || page_ != last_changed_page_) {
        undo_ = start;
        has_undo_ = true;
      }
      last_changed_ = line;
      last_changed_page_ = page_;
    }
  }

  // --- Drawing -------------------------------------------------------------------------------
  void DrawMenu(ImGuiIO& io, Settings& s) {
    const float H = io.DisplaySize.y;
    // Fade in over the first 150 ms.
    const float fade = std::clamp(float(now_ms() - opened_ms_) / 150.0f, 0.0f, 1.0f);

    // Background: dark on the left, fading into the picture.
    const ImU32 dark = IM_COL32(6, 5, 3, int(205 * fade));
    const ImU32 clear = IM_COL32(6, 5, 3, 0);
    dl_->AddRectFilled(ImVec2(0, 0), ImVec2(X(kRight + 30.0f), H), dark, 0.0f, 0);
    dl_->AddRectFilledMultiColor(ImVec2(X(kRight + 30.0f), 0), ImVec2(X(kRight + 260.0f), H), dark, clear, clear,
                                 dark);

    // Title and rule.
    const std::string title = pose_grid_open().load() ? menu::L("Game_PhotoMode_PoseTitle", "Poses")
                                                       : menu::L("Game_PhotoMode_Title", "Photo Mode");
    Text(ImVec2(X(kLeft), X(kTitleY)), kLarge, menu::with_alpha(menu::kCream, fade), title.c_str());
    Rule(X(kLeft - 14.0f), X(kRight + 10.0f), X(kTitleY + 40.0f), fade);

    // Pages: LB  Camera  Lens  Colour  World  Capture  RB
    const bool pad = prompts_pad().load(std::memory_order_relaxed);
    float x = X(kLeft);
    const float ty = X(kTabsY);
    if (pad) {
      const float w = Prompt(0, 0, "LB", nullptr, true);
      Prompt(X(kLeft - 12.0f) - w, ty - X(1.0f), "LB", nullptr);
    }
    for (int p = 0; p < int(pages_.size()); ++p) {
      const bool cur = p == page_;
      const float w = TextW(pages_[p].name.c_str(), kSmall);
      Text(ImVec2(x, ty), kSmall, menu::with_alpha(cur ? menu::kGold : menu::kFaint, fade), pages_[p].name.c_str());
      if (cur) {
        const float uy = ty + X(28.0f);
        dl_->AddRectFilled(ImVec2(x, uy), ImVec2(x + w, uy + std::max(1.0f, X(1.5f))),
                           menu::with_alpha(menu::kGold, fade), 0.0f, 0);
      }
      x += w + X(20.0f);
    }
    if (pad) Prompt(x - X(10.0f), ty - X(1.0f), "RB", nullptr);

    if (pose_grid_open().load()) {
      DrawGrid(s, fade);
      return;
    }

    // Lines.
    const auto vis = Visible(s);
    sel_ = std::clamp(sel_, 0, std::max(0, int(vis.size()) - 1));
    const auto& items = pages_[page_].items;
    for (int i = 0; i < int(vis.size()); ++i) {
      const auto& it = items[vis[i]];
      const menu::Box r = RowRect(i);
      const bool cur = i == sel_;
      const float ty2 = r.Min.y + (r.GetHeight() - X(kText)) * 0.5f;
      if (cur) {
        const ImU32 a = IM_COL32(218, 182, 98, int(70 * fade));
        const ImU32 z = IM_COL32(218, 182, 98, 0);
        dl_->AddRectFilledMultiColor(r.Min, ImVec2(r.Max.x, r.Max.y), a, z, z, a);
        dl_->AddRectFilled(ImVec2(r.Min.x, r.Min.y), ImVec2(r.Min.x + std::max(1.0f, X(2.0f)), r.Max.y),
                           menu::with_alpha(menu::kGold, fade), 0.0f, 0);
        Diamond(ImVec2(X(kLeft - 12.0f), (r.Min.y + r.Max.y) * 0.5f), X(3.5f), menu::with_alpha(menu::kGold, fade));
      }
      const ImU32 label_col = menu::with_alpha(cur ? menu::kCream : menu::kCreamDim, fade);
      Text(ImVec2(X(kLeft), ty2), kText, label_col, it.label.c_str());

      const float cy = (r.Min.y + r.Max.y) * 0.5f;
      switch (it.kind) {
        case menu::Kind::kToggle: {
          const bool v = it.get(s) > 0.5f;
          const std::string onoff = v ? menu::L("Game_PhotoMode_On", "On") : menu::L("Game_PhotoMode_Off", "Off");
          TextRight(BarX1(), ty2, kText, menu::with_alpha(v ? menu::kGold : menu::kCreamDim, fade), onoff.c_str());
          break;
        }
        case menu::Kind::kOption: {
          const int idx = std::clamp(int(std::lround(it.get(s))), 0, int(it.options.size()) - 1);
          const std::string shown = it.fmt ? it.fmt(float(idx)) : it.options[idx];
          const char* name = shown.c_str();
          const float right = cur ? BarX1() - X(14.0f) : BarX1();
          TextRight(right, ty2, kText, label_col, name);
          if (cur) {
            const float w = TextW(name, kText);
            Chevron(ImVec2(right - w - X(12.0f), cy), X(5.0f), false, menu::with_alpha(menu::kGold, fade));
            Chevron(ImVec2(BarX1() - X(4.0f), cy), X(5.0f), true, menu::with_alpha(menu::kGold, fade));
          }
          break;
        }
        case menu::Kind::kSlider: {
          const float v = it.get(s);
          float t = it.log ? std::log(v / it.lo) / std::log(it.hi / it.lo) : (v - it.lo) / (it.hi - it.lo);
          t = std::clamp(t, 0.0f, 1.0f);
          const float bh = std::max(2.0f, X(3.0f));
          const float x0 = BarX0(), x1 = BarX1();
          dl_->AddRectFilled(ImVec2(x0, cy - bh * 0.5f), ImVec2(x1, cy + bh * 0.5f), IM_COL32(255, 255, 255, int(40 * fade)),
                             bh * 0.5f, 0);
          dl_->AddRectFilled(ImVec2(x0, cy - bh * 0.5f), ImVec2(x0 + (x1 - x0) * t, cy + bh * 0.5f),
                             menu::with_alpha(cur ? menu::kGold : menu::kCreamDim, fade * (cur ? 1.0f : 0.7f)), bh * 0.5f, 0);
          Diamond(ImVec2(x0 + (x1 - x0) * t, cy), X(cur ? 6.0f : 4.5f),
                  menu::with_alpha(cur ? menu::kGold : menu::kCreamDim, fade));
          const std::string val = it.fmt ? it.fmt(v) : menu::Fmt("%.2f", v);
          TextRight(x0 - X(14.0f), ty2, kText, label_col, val.c_str());
          break;
        }
        case menu::Kind::kAction:
          if (it.fmt) {
            // An action that shows its current value (e.g. the chosen pose).
            const std::string val = it.fmt(0.0f);
            TextRight(cur ? BarX1() - X(14.0f) : BarX1(), ty2, kText, label_col, val.c_str());
          }
          if (cur) Chevron(ImVec2(BarX1() - X(4.0f), cy), X(5.0f), true, menu::with_alpha(menu::kGold, fade));
          break;
      }
    }

    // Description of the selected line.
    if (!vis.empty()) {
      const float y = X(kListY + kRow * vis.size() + 14.0f);
      Rule(X(kLeft - 14.0f), X(kRight + 10.0f), y, 0.5f * fade);
      TextWrapped(ImVec2(X(kLeft), y + X(12.0f)), kSmall, X(kRight - kLeft), menu::with_alpha(menu::kFaint, fade),
                  items[vis[sel_]].desc.c_str());
    }
  }

  void DrawPrompts(ImGuiIO& io, bool shown) {
    const float W = io.DisplaySize.x, H = io.DisplaySize.y;
    const bool pad = prompts_pad().load(std::memory_order_relaxed);
    struct P { std::string button, label; };
    std::vector<P> list;
    if (shown) {
      const Settings s = settings_copy();
      const auto vis = Visible(s);
      std::string a = menu::L("Game_PhotoMode_Label_TakePhoto", "Take Photo");
      bool is_screenshot = false;
      if (!vis.empty()) {
        const auto& it = pages_[page_].items[vis[std::min(sel_, int(vis.size()) - 1)]];
        if (it.kind == menu::Kind::kAction) {
          a = it.label;
          is_screenshot = it.screenshot;
        } else if (it.kind != menu::Kind::kSlider) a = menu::L("Game_PhotoMode_Change", "Change");
      }
      const std::string choose = menu::L("Game_PhotoMode_Choose", "Choose");
      const std::string hide_menu = menu::L("Game_PhotoMode_HideMenu", "Hide Menu");
      const std::string cancel = menu::L("Game_PhotoMode_Cancel", "Cancel");
      const std::string exit = menu::L("Game_PhotoMode_Exit", "Exit");
      const std::string show_menu = menu::L("Game_PhotoMode_ShowMenu", "Show Menu");
      const std::string take_photo = menu::L("Game_PhotoMode_Label_TakePhoto", "Take Photo");
      const std::string reset_camera = menu::L("Game_PhotoMode_Label_ResetCamera", "Reset Camera");
      if (pose_grid_open().load()) {
        list = pad ? std::vector<P>{{"A", choose}, {"Y", hide_menu}, {"B", cancel}}
                   : std::vector<P>{{"Enter", choose}, {"H", hide_menu}, {"Esc", cancel}};
      } else if (pad) {
        list = {{"A", a}, {"X", reset_camera}, {"Y", hide_menu}, {"B", exit}};
      } else {
        list.clear();
        if (!is_screenshot) list.push_back({"Enter", a});
        list.push_back({config::Get().photo_mode_screenshot_key, take_photo});
        list.push_back({"H", hide_menu});
        list.push_back({"Esc", exit});
      }
      // A thin dark band behind the prompts.
      dl_->AddRectFilledMultiColor(ImVec2(0, H - X(90.0f)), ImVec2(W, H), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0),
                                   IM_COL32(0, 0, 0, 150), IM_COL32(0, 0, 0, 150));
    } else {
      const std::string take_photo = menu::L("Game_PhotoMode_Label_TakePhoto", "Take Photo");
      const std::string show_menu = menu::L("Game_PhotoMode_ShowMenu", "Show Menu");
      list = pad ? std::vector<P>{{"A", take_photo}, {"Y", show_menu}}
                 : std::vector<P>{{config::Get().photo_mode_screenshot_key, take_photo}, {"H", show_menu}};
    }
    // Right-aligned row along the bottom.
    float total = 0.0f;
    const float gap = X(30.0f);
    for (const P& p : list) total += Prompt(0, 0, p.button.c_str(), p.label.c_str(), true) + gap;
    float x = W - X(48.0f) - (total - gap);
    const float y = H - X(56.0f);
    for (const P& p : list) x += Prompt(x, y, p.button.c_str(), p.label.c_str()) + gap;
    if (shown && !pad) {
      // Camera keys on the left, when there is room beside the prompts.
      const std::string keys = menu::L("Game_PhotoMode_CameraKeys", "WASD Move    Q / E Down, Up    Right Mouse Look");
      if (X(kLeft) + TextW(keys.c_str(), kSmall) + X(40.0f) < W - X(48.0f) - (total - gap))
        Text(ImVec2(X(kLeft), y + X(30.0f) * 0.5f - X(kSmall) * 0.52f), kSmall, menu::kFaint, keys.c_str());
    }
  }

  void DrawStatus(ImGuiIO& io) {
    const float W = io.DisplaySize.x;
    const std::string st = status();
    if (st != toast_) {
      toast_ = st;
      toast_ms_ = now_ms();
    }
    // Self-timer countdown in the middle of the top edge.
    const int64_t due = shot_next_ms().load();
    if (due != 0 && shots_left().load() > 0) {
      const int64_t left = due - now_ms();
      if (left > 300) {
        char b[8];
        std::snprintf(b, sizeof(b), "%d", int((left + 999) / 1000));
        const float w = TextW(b, kLarge, 2.0f);
        Text(ImVec2(W * 0.5f - w * 0.5f, X(40.0f)), kLarge, menu::kCream, b, true, 2.0f);
      }
    }
    if (pad_rebinding().load()) {
      // Recording a controller shortcut: say so in the middle of the screen.
      const float H = io.DisplaySize.y;
      const std::string t1 = menu::L("Game_PhotoMode_RebindHint", "Hold the buttons for the new shortcut, then let go");
      const std::string t2 = menu::L("Game_PhotoMode_RebindKeep", "Nothing pressed for 10 seconds keeps the current one");
      const float w1 = TextW(t1.c_str(), kNormal), w2 = TextW(t2.c_str(), kSmall);
      const float cy = H * 0.5f;
      dl_->AddRectFilled(ImVec2(0, cy - X(50.0f)), ImVec2(W, cy + X(50.0f)), IM_COL32(0, 0, 0, 170), 0.0f, 0);
      Rule(W * 0.5f - X(260.0f), W * 0.5f + X(260.0f), cy - X(50.0f), 1.0f);
      Rule(W * 0.5f - X(260.0f), W * 0.5f + X(260.0f), cy + X(50.0f), 1.0f);
      Text(ImVec2(W * 0.5f - w1 * 0.5f, cy - X(32.0f)), kNormal, menu::kCream, t1.c_str());
      Text(ImVec2(W * 0.5f - w2 * 0.5f, cy + X(6.0f)), kSmall, menu::with_alpha(menu::kCreamDim, 0.9f), t2.c_str());
    }
    if (toast_.empty()) return;
    const float age = float(now_ms() - toast_ms_) / 1000.0f;
    if (age > 3.5f) return;
    const float a = age < 3.0f ? 1.0f : 1.0f - (age - 3.0f) / 0.5f;
    // The toast text IS the message; the saved case is the short localized one.
    const char* t = toast_.c_str();
    const float w = TextW(t, kNormal);
    const float x = W - X(48.0f) - w;
    Rule(x - X(20.0f), W - X(28.0f), X(80.0f), a);
    Text(ImVec2(x, X(46.0f)), kNormal, menu::with_alpha(menu::kCream, a), t);
  }

  // Thirds, centre grid and cinema bars, drawn over the game (never in photos).
  void DrawGuides(ImGuiIO& io, const Settings& s) {
    const float w = io.DisplaySize.x;
    const float h = io.DisplaySize.y;
    if (s.letterbox != 0) {
      static const float kRatios[] = {0.0f, 1.85f, 2.35f, 2.39f};
      const float bar = std::max(0.0f, (h - w / kRatios[std::clamp(s.letterbox, 0, 3)]) * 0.5f);
      if (bar > 0.5f) {
        dl_->AddRectFilled(ImVec2(0, 0), ImVec2(w, bar), IM_COL32(0, 0, 0, 255), 0.0f, 0);
        dl_->AddRectFilled(ImVec2(0, h - bar), ImVec2(w, h), IM_COL32(0, 0, 0, 255), 0.0f, 0);
      }
    }
    if (s.guides == 0) return;
    const ImU32 line = IM_COL32(255, 255, 255, 90);
    if (s.guides == 1 || s.guides == 3) {
      for (int i = 1; i <= 2; ++i) {
        dl_->AddLine(ImVec2(w * i / 3.0f, 0.0f), ImVec2(w * i / 3.0f, h), line, 1.0f);
        dl_->AddLine(ImVec2(0.0f, h * i / 3.0f), ImVec2(w, h * i / 3.0f), line, 1.0f);
      }
    }
    if (s.guides == 2 || s.guides == 3) {
      const float c = X(10.0f);
      dl_->AddLine(ImVec2(w * 0.5f - c, h * 0.5f), ImVec2(w * 0.5f + c, h * 0.5f), line, 1.0f);
      dl_->AddLine(ImVec2(w * 0.5f, h * 0.5f - c), ImVec2(w * 0.5f, h * 0.5f + c), line, 1.0f);
    }
  }

  static void MergeChanged(const Settings& before, const Settings& after, Settings& live) {
#define FABLE2_PM_MERGE(f) \
  if (std::memcmp(&before.f, &after.f, sizeof(before.f)) != 0) \
    std::memcpy(&live.f, &after.f, sizeof(live.f));
    FABLE2_PM_MERGE(freeze_world)
    FABLE2_PM_MERGE(hide_hud)
    FABLE2_PM_MERGE(hide_world_icons)
    FABLE2_PM_MERGE(move_speed)
    FABLE2_PM_MERGE(look_speed)
    FABLE2_PM_MERGE(fov_deg)
    FABLE2_PM_MERGE(roll_deg)
    FABLE2_PM_MERGE(dof_mode)
    FABLE2_PM_MERGE(dof_focus)
    FABLE2_PM_MERGE(dof_range)
    FABLE2_PM_MERGE(dof_falloff)
    FABLE2_PM_MERGE(dof_strength)
    FABLE2_PM_MERGE(dof_raw)
    FABLE2_PM_MERGE(dof_alpha)
    FABLE2_PM_MERGE(vignette_a)
    FABLE2_PM_MERGE(vignette_b)
    FABLE2_PM_MERGE(blur)
    FABLE2_PM_MERGE(exposure)
    FABLE2_PM_MERGE(contrast)
    FABLE2_PM_MERGE(saturation)
    FABLE2_PM_MERGE(brightness)
    FABLE2_PM_MERGE(bloom)
    FABLE2_PM_MERGE(bloom_threshold)
    FABLE2_PM_MERGE(sun_beams)
    FABLE2_PM_MERGE(overlay)
    FABLE2_PM_MERGE(fog)
    FABLE2_PM_MERGE(ground_mist)
    FABLE2_PM_MERGE(rain)
    FABLE2_PM_MERGE(snow)
    FABLE2_PM_MERGE(stars)
    FABLE2_PM_MERGE(moon_glare)
    FABLE2_PM_MERGE(sun_disc)
    FABLE2_PM_MERGE(guides)
    FABLE2_PM_MERGE(letterbox)
    FABLE2_PM_MERGE(filter)
    FABLE2_PM_MERGE(filter_strength)
    FABLE2_PM_MERGE(warmth)
    FABLE2_PM_MERGE(tint)
    FABLE2_PM_MERGE(override_time)
    FABLE2_PM_MERGE(time_hours)
    FABLE2_PM_MERGE(pose)
    FABLE2_PM_MERGE(pose_hold)
#undef FABLE2_PM_MERGE
  }
};

}  // namespace fable2::photomode
