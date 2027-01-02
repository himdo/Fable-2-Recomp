// The HUD mini-map: the setting and the layout (docs/feature/hud_minimap/technical.md).
// Drawn by src/core/hotfunc/hud/HudMiniMap.cpp, switched by the Mini-Map row on Options > Game
// (src/core/hotfunc/difficulty/OptionsDifficultyRow.cpp), [patches] hud_minimap and the F4 menu.
// No game code here, so tests/native/test_hud_minimap.cpp can check it.
#pragma once

#include <algorithm>
#include <atomic>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace fable2::hudminimap {

// The choices, in the order the option lists them.
enum class Mode : int32_t {
  kOff = 0,
  kStandard = 1,  // the whole region, as in the pause menu
  kZoom = 2,      // enlarged, with the hero in the middle
};
constexpr int32_t kModeCount = 3;
constexpr Mode kDefaultMode = Mode::kOff;  // as in the original game

constexpr const char* Name(Mode m) {
  switch (m) {
    case Mode::kOff: return "off";
    case Mode::kZoom: return "zoom";
    case Mode::kStandard: break;
  }
  return "standard";
}

// In any case; nothing for an unknown name.
inline std::optional<Mode> Parse(std::string_view text) {
  std::string lower(text);
  for (auto& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  for (const Mode m : {Mode::kOff, Mode::kStandard, Mode::kZoom}) {
    if (lower == Name(m)) return m;
  }
  return std::nullopt;
}

constexpr Mode FromChoice(int32_t choice) {
  return choice >= 0 && choice < kModeCount ? static_cast<Mode>(choice) : kDefaultMode;
}

// What is shown. Read on every HUD update.
inline std::atomic<Mode>& Current() {
  static std::atomic<Mode> mode{kDefaultMode};
  return mode;
}

// How much larger kZoom is than kStandard, in percent: the launcher's Mini-Map Zoom
// ([patches] hud_minimap_zoom_percent). Read on every HUD update.
constexpr int32_t kMinZoomPercent = 1, kMaxZoomPercent = 200, kDefaultZoomPercent = 130;
inline std::atomic<int32_t>& ZoomPercent() {
  static std::atomic<int32_t> percent{kDefaultZoomPercent};
  return percent;
}

// 100 percent more is twice as large.
constexpr float ZoomFactor(int32_t percent) {
  return 1.0f + 0.01f * static_cast<float>(std::clamp(percent, kMinZoomPercent, kMaxZoomPercent));
}

// Nothing for what isn't a whole number in the range.
inline std::optional<int32_t> ParseZoomPercent(std::string_view text) {
  int32_t percent = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), percent);
  if (error != std::errc{} || end != text.data() + text.size()) return std::nullopt;
  if (percent < kMinZoomPercent || percent > kMaxZoomPercent) return std::nullopt;
  return percent;
}

namespace detail {
inline std::function<void(Mode)>& Saver() {
  static std::function<void(Mode)> f;
  return f;
}
}  // namespace detail

// Set once at start-up (fable_2_app.h), before the game runs.
inline void SetSaver(std::function<void(Mode)> saver) { detail::Saver() = std::move(saver); }

// The player's choice in the menu: applies right away, then it is saved.
inline void Choose(Mode mode) {
  if (Current().exchange(mode) == mode) return;
  if (detail::Saver()) detail::Saver()(mode);
}

// The aspect the game is drawn at for the window's shape, 0 = the fit is off. Given by
// fable_2_app.h: fable2_fit_window.h has hooks in it, so only one file may include it.
inline float (*&AspectSource())() {
  static float (*source)() = nullptr;
  return source;
}
inline float Aspect() { return AspectSource() != nullptr ? AspectSource()() : 0.0f; }

// --- Layout ---------------------------------------------------------------------------
//
// The HUD's canvas: 1280x720 around the centre, y up. The map keeps the pause menu's own sizes
// (the pieces below, measured from the map's centre) and is scaled down as one group.

struct Point {
  float x = 0;
  float y = 0;
};

constexpr float kScale = 0.5f;            // the frame is 390 units wide in the pause menu
constexpr Point kCentre{478.0f, -225.0f};  // the map's centre on a 16:9 screen
constexpr float kMapRadius = 175.0f;      // the round picture, before kScale
constexpr float kPictureSize = 512.0f;    // the region's picture, in pixels (all with a real map)

// The icons we add are as large as the shops' coins and the exits' crosses, which are painted into
// the region's picture and 18 of its pixels across. An icon's file is 32 pixels wide with more or
// less of a margin, so its scale depends on how many of them it fills: the geometric mean of its
// width and height.
constexpr float kElementSize = 100.0f;  // a picture's width and height at scale 1
constexpr float IconScale(float pixels) {
  return 18.0f / kPictureSize * 2.0f * kMapRadius / (pixels / 32.0f * kElementSize);
}
constexpr float kMarkerScale = 0.23f;  // the game's quest markers, as large as in the pause menu (measured)
constexpr float kOrbScale = IconScale(14.0f);          // minimap4, 7 and 9
constexpr float kDoorScale = IconScale(15.0f);         // minimap20 and 21
constexpr float kFamilyScale = IconScale(16.5f);       // minimap14, 13 x 21
constexpr float kCoinScale = IconScale(18.0f);         // minimap22 to 24, painted into the maps pixel for pixel
constexpr float kHeroScale = kOrbScale * 14.0f / 13.0f;  // minimap6: the green inside its rim is 13 wide

// A HUD edge element's extra shift on a window of this aspect, the same as the HUD's own edge
// elements get (fable2_fit_window_ui.h). 0 = the fit is off.
constexpr float EdgeShift(float aspect) { return aspect > 0.0f ? 360.0f * aspect - 640.0f : 0.0f; }

inline bool OnMap(Point p) { return std::hypot(p.x, p.y) <= kMapRadius; }

// A marker beyond the map's edge sits on the edge, in its direction.
inline Point ToEdge(Point p) {
  const float d = std::hypot(p.x, p.y);
  if (d <= kMapRadius) return p;
  return {p.x * kMapRadius / d, p.y * kMapRadius / d};
}

// --- Fading ---------------------------------------------------------------------------
//
// The map comes and goes with the gestures at the bottom left. Those also hide when they have
// nothing to offer, with every swing of a sword for one, and the map stays up then.

// The black (or coloured) sheet the game fades the screen with: how opaque its colour is at the
// fade's start and end (0-255), and how far the fade is (0-1).
struct ScreenFade {
  uint8_t from = 0;
  uint8_t to = 0;
  float progress = 1;
};
// On its way out, gone, or still on its way back.
constexpr bool Dark(ScreenFade f) { return f.to != 0 || (f.from != 0 && f.progress < 1.0f); }

constexpr float kFadeOutSeconds = 0.2f;  // as the gestures' own animations (in game)
constexpr float kFadeInSeconds = 0.27f;

// The map's opacity (0-1) `seconds` after `now`. On a dark screen it goes where the gestures are:
// out with them, or up as long as they are. Otherwise it comes back, never behind them.
constexpr float FadeStep(float now, float gestures, bool dark, float seconds) {
  if (!dark) return std::max(gestures, std::min(1.0f, now + seconds / kFadeInSeconds));
  return now > gestures ? std::max(gestures, now - seconds / kFadeOutSeconds) : gestures;
}

// The cells [first, end) of a row of square cells, 2^shift units wide and starting at `min`, that
// hold `at` - range to `at` + range. None outside min to max.
struct Cells {
  int32_t first = 0;
  int32_t end = 0;
};
inline Cells CellsNear(float at, float range, int32_t min, int32_t max, uint32_t shift) {
  if (!std::isfinite(at) || max <= min) return {};
  const auto low = static_cast<float>(min), high = static_cast<float>(max - 1);
  if (at + range < low || at - range > high) return {};
  const auto cell = [&](float v) { return (static_cast<int32_t>(std::floor(std::clamp(v, low, high))) - min) >> shift; };
  return {cell(at - range), cell(at + range) + 1};
}

// The hero arrow's rotation (radians), as the pause menu turns it: the map's own turn minus the
// way the hero faces.
inline float ArrowAngle(float icon_degrees, float map_degrees, float forward_x, float forward_y) {
  return (icon_degrees + map_degrees) * 0.017453f - std::atan2(forward_x, forward_y);
}

// --- Who has which icon ---------------------------------------------------------------

// An entity's id, both halves. All zero: nobody.
using EntityId = std::pair<uint32_t, uint32_t>;

// Gives the `found` an icon each, of `slots.size()`. Who had one keeps it: with the icons in the order
// of who is nearest, those that overlap would change places.
inline void AssignSlots(std::vector<EntityId>& slots, const std::vector<EntityId>& found) {
  const auto has = [](const std::vector<EntityId>& ids, EntityId id) {
    return std::find(ids.begin(), ids.end(), id) != ids.end();
  };
  for (EntityId& slot : slots) {
    if (!has(found, slot)) slot = {};
  }
  for (const EntityId id : found) {
    if (id == EntityId{} || has(slots, id)) continue;
    const auto free = std::find(slots.begin(), slots.end(), EntityId{});
    if (free == slots.end()) return;
    *free = id;
  }
}

// --- Zoom -----------------------------------------------------------------------------
//
// The picture is square with a round map in it, so an enlarged one would stick out of the frame.
// It is drawn through a stack of strips instead. Together they cover the frame's opening, and their
// corners end under its ring. They don't overlap: that would show while the map fades.

constexpr float kRingInner = 169.0f;  // the ring's opaque part, measured on screenshots
constexpr float kRingOuter = 185.0f;
constexpr int kSteps = 6;
constexpr int kWindows = 2 * kSteps - 1;

// Strip `i`: the first is the widest, across the middle, and the others come in pairs above and below.
struct Strip {
  Point centre, half;
};
inline Strip WindowStrip(int i) {
  const float step = kRingOuter * kRingOuter - kRingInner * kRingInner;
  const auto top = [step](int n) { return std::min(static_cast<float>(n + 1) * step, kRingInner * kRingInner); };
  const int n = (i + 1) / 2;
  const float y1 = std::sqrt(top(n)), x = std::sqrt(kRingOuter * kRingOuter - top(n));
  if (n == 0) return {{0, 0}, {x, y1}};
  const float y0 = std::sqrt(top(n - 1));
  return {{0, (i % 2 != 0 ? 0.5f : -0.5f) * (y0 + y1)}, {x, 0.5f * (y1 - y0)}};
}

// A rectangle to draw: where, how large, and which part of the picture (0-1, v going up; the game
// draws a texture at scale * uv + pivot).
struct Window {
  Point centre, size;
  Point scale, pivot;
};

// Strip `i` with `hero` (a place on the picture, from its centre, before zooming) in the
// middle. Cut off at the picture's edge, where the game would smear its last pixels. Nothing if
// none of it is left.
inline std::optional<Window> ZoomWindow(int i, Point hero, float zoom) {
  // The outermost pixels of the picture are a pale line, which the pause menu has under the ring.
  constexpr float kEdge = kMapRadius * (1.0f - 4.0f / kPictureSize);
  const Strip s = WindowStrip(i);
  const float x0 = std::max(-s.half.x, (-kEdge - hero.x) * zoom);
  const float x1 = std::min(s.half.x, (kEdge - hero.x) * zoom);
  const float y0 = std::max(s.centre.y - s.half.y, (-kEdge - hero.y) * zoom);
  const float y1 = std::min(s.centre.y + s.half.y, (kEdge - hero.y) * zoom);
  if (x1 - x0 < 1.0f || y1 - y0 < 1.0f) return std::nullopt;
  constexpr float kPicture = 2.0f * kMapRadius;
  return Window{{(x0 + x1) / 2, (y0 + y1) / 2},
                {x1 - x0, y1 - y0},
                {(x1 - x0) / (kPicture * zoom), (y1 - y0) / (kPicture * zoom)},
                {0.5f + (hero.x + x0 / zoom) / kPicture, 0.5f + (hero.y + y0 / zoom) / kPicture}};
}

// Where a place on the whole map is once `middle` is in the middle and it is enlarged.
inline Point Zoomed(Point p, Point middle, float zoom) {
  return {(p.x - middle.x) * zoom, (p.y - middle.y) * zoom};
}

// `p` turned by `radians`, counter-clockwise, as the map's own turn is.
inline Point Turn(Point p, float radians) {
  const float c = std::cos(radians), s = std::sin(radians);
  return {p.x * c - p.y * s, p.x * s + p.y * c};
}

}  // namespace fable2::hudminimap
