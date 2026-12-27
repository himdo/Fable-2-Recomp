// What the recomp changes in the pub games' Flash movies (Keystone, Spinnerbox and
// Fortune's Tower: data/pubgames/{keystone,magedice,wizardstower}/game.swf).
// Pure: works on a parsed swf::Movie, so tests/native/test_swf_patch.cpp covers it
// without game files. The file work is in src/gui/pubgame_movies.cpp.
//
// 1. Keycap prompts. Every movie draws its controller prompts with one icon sprite
//    whose frames are labelled "a", "b", "x", "y", "ls", "rs", "lt", "rt", "lb",
//    "rb"; the movie's code picks one with gotoAndStop(label). A/B/X/Y and the
//    sticks are a glyph drawn over a shared round background; the triggers and
//    bumpers are one picture each. Fortune's Tower also places the same glyph
//    characters in its own big button sprites. So the patcher finds that sprite by
//    its labels, and replaces each glyph character (by id, so every use changes)
//    with a keycap picture, and the round background with nothing. The keycaps
//    over the round background are the triggers' keycap size (centred on it), so
//    a prompt row's caps match. Nothing is keyed on fixed ids: if a movie doesn't
//    have such a sprite, it is left alone.
//
// 2. A script added to frame 1 (after the movie's own code), defining
//    _global.recompCursor (also _root.recompCursor):
//      Update(x, y, sx, sy, ox, oy, flags): called by the host every frame
//        (PubGame_SendPadToMovie_82EEAF60 override). Sets _root's _xscale,
//        _yscale, _x and _y (the 16:9 fit for wide windows) and stores the cursor
//        point (stage coordinates) and flags (kFlagMoved latches .moved,
//        kFlagCursor says the mouse cursor is in use). With kFlagPointer it
//        attaches the recomp pointer (AddPointer: an exported sprite with the
//        picture from pubgame_pointer.h) to _root once, moves it to the cursor and
//        shows it; without, it hides it.
//    and, in Keystone, wraps Keystone.prototype.Navigate (the betting-board
//    navigation the game runs from its loop while the player chooses a space):
//    when the mouse has moved, the space under the cursor (hit-tested against the
//    board's per-space focus clips, _root.overs[BetIdToString(id) + "over"]) gets
//    the focus through the game's own JumpToNewLocation(id, false, group);
//    otherwise the original Navigate runs (keys and stick).
//    In all three games (OverlayManager and PubGame are shared by them) it also:
//      - wraps the list menus (kListMenus: the bank, the first menu, the Esc menu,
//        the merge menu): the line under the cursor gets the selection when the
//        mouse moves; SelectBankingOption notes on the menu clip which options are
//        enabled, so hover redraws them as the game does;
//      - wraps PubGame.SetPadValue (the host's pad, every frame): while a dialog is
//        open (OverlayManager.AbsorbedInput), the press of the mouse's A
//        (kFlagMouseA) means what recompCursor.Pick finds under the cursor: a
//        prompt's button (overlay.buttonN; its icon's frame -> frameBits), A on a
//        list menu's line, the chip slider, or nothing; on the table, a press on
//        one of the hints at the bottom (recompCursor.PickHint) is that hint's
//        button or trigger, and anywhere else it stays A.
//        While the pointer shows, dialog prompts are words only (ShowIcons hides
//        their icons; keys or a controller bring them back), and the one under
//        the pointer grows;
//      - wraps BankingSubMenu: a press that began on the slider bar drags the
//        amount; each wheel notch (right stick) steps it.
//    In Fortune's Tower it also wraps Fade.Init and Fade's IncrementTime so the
//    newest fade on a clip wins: an older one still running on that clip ends
//    when the new one starts (it left "Adjust Bet" over "Take Offer").

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "pubgame_pointer.h"
#include "swf_patch.h"

namespace fable2::pubgame {

using swf::Movie;
using swf::Rect;

inline constexpr uint32_t kFlagMoved = 1;   // the cursor moved since the last call
inline constexpr uint32_t kFlagCursor = 2;  // the mouse cursor is in use
inline constexpr uint32_t kFlagPointer = 4;  // draw the recomp pointer at the cursor
inline constexpr uint32_t kFlagMouseA = 8;   // a mouse button that sends A is held
inline constexpr uint32_t kFlagWords = 32;   // the mouse is in use: dialog prompts are words
inline constexpr uint32_t kFlagKeys = 64;    // keyboard and mouse: icons show keycaps

// XInput button bits, as the movies' GamePad reads them.
inline constexpr int32_t kPadA = 0x1000, kPadB = 0x2000, kPadX = 0x4000, kPadY = 0x8000;
// What recompCursor.Pick returns for the bank submenu's slider bar.
inline constexpr int32_t kPickSlider = -2;
// What a click on a trigger prompt picks (frameBits, PickHint): above the button
// bits, since a trigger is not a button. SetPadValue turns it into that trigger
// pulled all the way (the movies' GamePad counts it past TRIGGER_THRESHOLD, 30).
inline constexpr int32_t kPickLeftTrigger = 0x10000, kPickRightTrigger = 0x20000;
inline constexpr int32_t kTriggerPulled = 255;
// A table hint (PickHint) counts while at least this opaque (the games fade them).
inline constexpr int32_t kHintMinAlpha = 50;
// The colour a dialog prompt's word takes under the pointer (the dialogs' title red).
inline constexpr int32_t kPromptHoverColor = 0x7A1414;
// The wheel steps the bank submenu's slider by max / this (at least 1).
inline constexpr int32_t kSliderWheelSteps = 20;
// The bank submenu's slider bar takes clicks this far past its ends (share of its length).
inline constexpr double kSliderSlack = 0.05;

// With no trigger or bumper glyph to match, a keycap over the round background
// takes this share of the background's side.
inline constexpr double kDiscKeycapFallback = 0.7;

// The icon frame labels the movies use, in the order they are listed in docs.
inline const std::vector<std::string>& IconLabels() {
  static const std::vector<std::string> labels = {"a",  "b",  "x",  "y",  "ls",
                                                  "rs", "lt", "rt", "lb", "rb"};
  return labels;
}

struct IconGlyph {
  std::string label;   // "a", "lt", ...
  uint16_t glyph = 0;  // the character drawn for it
  Rect target;         // where the keycap goes, in the glyph's own coordinates (twips)
};

struct IconPlan {
  uint16_t sprite = 0;      // the icon sprite
  uint16_t background = 0;  // the round background under A/B/X/Y/LS/RS (0 if none)
  std::vector<IconGlyph> glyphs;
  std::map<std::string, int> frames;  // label -> frame (1-based), for clickable prompts
};

// Finds the icon sprite (the one with at least the a, b, x and y labels) and works
// out each glyph and where its keycap goes.
inline std::optional<IconPlan> PlanIcons(const Movie& movie) {
  for (const swf::Tag& tag : movie.tags) {
    if (tag.code != swf::kDefineSprite) continue;
    auto sprite = swf::ParseSprite(tag);
    if (!sprite) continue;
    std::map<std::string, int> frame_of;
    for (const auto& [frame, label] : sprite->labels) frame_of[label] = frame;
    if (!frame_of.count("a") || !frame_of.count("b") || !frame_of.count("x") || !frame_of.count("y"))
      continue;

    IconPlan plan;
    plan.sprite = sprite->id;
    plan.frames = frame_of;
    // Frame "a" shows the background (lowest depth) and the A glyph (highest).
    const swf::Placement* bg = nullptr;
    const swf::Placement* first_glyph = nullptr;
    for (const swf::Placement& p : sprite->placements) {
      if (p.frame != frame_of["a"] || !p.character) continue;
      if (!bg || p.depth < bg->depth) bg = &p;
      if (!first_glyph || p.depth > first_glyph->depth) first_glyph = &p;
    }
    if (bg == first_glyph) bg = nullptr;
    // The background's area, in the sprite's coordinates.
    Rect bg_area;
    if (bg) {
      plan.background = bg->character;
      bg_area = bg->matrix.Apply(movie.Bounds(bg->character));
    }

    // Each label's glyph (the highest depth in its frame).
    std::vector<std::pair<std::string, const swf::Placement*>> found;
    for (const std::string& label : IconLabels()) {
      auto f = frame_of.find(label);
      if (f == frame_of.end()) continue;
      const swf::Placement* glyph = nullptr;
      for (const swf::Placement& p : sprite->placements) {
        if (p.frame != f->second || !p.character) continue;
        if (!glyph || p.depth > glyph->depth) glyph = &p;
      }
      if (!glyph || glyph->character == plan.background) continue;
      found.emplace_back(label, glyph);
    }
    auto over_background = [&](const swf::Placement* glyph) {
      return bg && glyph->depth > bg->depth && !bg_area.empty();
    };
    // The keycap side of the glyphs drawn on their own (triggers, bumpers), in the
    // sprite's coordinates; the glyphs over the background get keycaps this size, so
    // every cap in a prompt row matches (the background is much bigger than them).
    std::vector<int32_t> own_sides;
    for (const auto& [label, glyph] : found) {
      if (over_background(glyph)) continue;
      const Rect r = glyph->matrix.Apply(movie.Bounds(glyph->character));
      if (!r.empty()) own_sides.push_back(std::min(r.width(), r.height()));
    }
    int32_t cap_side = 0;
    if (bg) {
      const int32_t disc_side = std::min(bg_area.width(), bg_area.height());
      cap_side = static_cast<int32_t>(disc_side * kDiscKeycapFallback);
      if (!own_sides.empty()) {
        std::sort(own_sides.begin(), own_sides.end());
        cap_side = std::min(disc_side, own_sides[own_sides.size() / 2]);
      }
    }

    for (const auto& [label, glyph] : found) {
      IconGlyph g;
      g.label = label;
      g.glyph = glyph->character;
      // A glyph drawn over the background gets a keycap of cap_side centred on the
      // background; one drawn on its own (triggers, bumpers) the size of itself.
      if (over_background(glyph)) {
        auto inverse = glyph->matrix.Inverse();
        if (!inverse) continue;
        const int32_t cx = (bg_area.xmin + bg_area.xmax) / 2;
        const int32_t cy = (bg_area.ymin + bg_area.ymax) / 2;
        const Rect cap{cx - cap_side / 2, cx + cap_side / 2, cy - cap_side / 2, cy + cap_side / 2};
        g.target = inverse->Apply(cap);
      } else {
        g.target = movie.Bounds(glyph->character);
      }
      if (g.target.empty()) continue;
      // Two labels can share one glyph character (the movies draw LT and RT with
      // the same picture); the first label decides its keycap.
      bool seen = false;
      for (const IconGlyph& other : plan.glyphs) seen |= other.glyph == g.glyph;
      if (!seen) plan.glyphs.push_back(g);
    }
    if (plan.glyphs.empty()) continue;
    return plan;
  }
  return std::nullopt;
}

// Renders a keycap: label -> size x size straight R,G,B,A.
using KeycapRenderer = std::function<std::vector<uint8_t>(const std::string& label, int size)>;

// The instance names of the two arts in the sprites ApplyKeycaps makes.
inline constexpr const char* kKeyPart = "recompKey";
inline constexpr const char* kPadPart = "recompPad";

// The frame script of the sprites ApplyKeycaps makes: shows the child kKeyPart
// (the keycap) while _global.recompCursor.keys is true (keyboard and mouse, set by
// Update from kFlagKeys) and the child kPadPart (the original Xbox art) otherwise,
// checked every frame (onEnterFrame), so the prompts follow a device change
// without reloading the movie.
inline std::vector<uint8_t> BuildIconToggle() {
  using swf::Value;
  swf::As2Writer w;
  w.Push({Value::Str("this")});
  w.Op(swf::kActGetVariable);
  w.Push({Value::Str("onEnterFrame")});
  {
    swf::As2Writer f;  // r1 = this, r2 = _global, r3 = k, r4 = cursor
    auto counted = f.NewLabel();
    f.Push({Value::Reg(2), Value::Str("recompCursor")});
    f.Op(swf::kActGetMember);
    f.StoreRegister(4);
    f.Op(swf::kActPop);
    f.Push({Value::Reg(4), Value::Str("keys")});
    f.Op(swf::kActGetMember);
    f.Push({Value::Bool(true)});
    f.Op(swf::kActEquals2);
    f.StoreRegister(3);
    f.Op(swf::kActPop);
    // this[kKeyPart]._visible = k; this[kPadPart]._visible = !k
    f.Push({Value::Reg(1), Value::Str(kKeyPart)});
    f.Op(swf::kActGetMember);
    f.Push({Value::Str("_visible"), Value::Reg(3)});
    f.Op(swf::kActSetMember);
    f.Push({Value::Reg(1), Value::Str(kPadPart)});
    f.Op(swf::kActGetMember);
    f.Push({Value::Str("_visible"), Value::Reg(3)});
    f.Op(swf::kActNot);
    f.Op(swf::kActSetMember);
    w.DefineFunction2("", 5,
                      swf::kPreloadThis | swf::kPreloadGlobal | swf::kSuppressArguments |
                          swf::kSuppressSuper,
                      {}, f);
  }
  w.Op(swf::kActSetMember);
  // this.onEnterFrame();  (right away, so the first frame is already right)
  w.Push({Value::Int(0), Value::Str("this")});
  w.Op(swf::kActGetVariable);
  w.Push({Value::Str("onEnterFrame")});
  w.Op(swf::kActCallMethod);
  w.Op(swf::kActPop);
  return w.Finish();
}

// Adds a keycap for each planned glyph whose label has a keycap text in `labels`
// (keyed by the icon label: "a", "ls", ...), next to the original art, so one
// movie shows either. The glyph's id becomes a sprite holding a copy of the
// original glyph (instance kPadPart) and the keycap picture (kKeyPart), each in
// a sprite of its own so the script can hide it, with the
// BuildIconToggle script choosing. The round background becomes a sprite
// holding its copy as kPadPart (hidden with keycaps), but only when every glyph drawn
// over it got a keycap, so a button without a key keeps its original look.
// Returns the number of glyphs given a keycap.
inline int ApplyKeycaps(Movie& movie, const IconPlan& plan,
                        const std::map<std::string, std::string>& labels,
                        const KeycapRenderer& render, int bitmap_size = 128) {
  uint32_t next_id = static_cast<uint32_t>(movie.MaxCharacterId()) + 1;
  const std::vector<uint8_t> toggle = BuildIconToggle();
  int replaced = 0;
  bool all_over_background = true;
  for (const IconGlyph& g : plan.glyphs) {
    auto it = labels.find(g.label);
    const bool over_background = g.label == "a" || g.label == "b" || g.label == "x" ||
                                 g.label == "y" || g.label == "ls" || g.label == "rs";
    if (it == labels.end() || it->second.empty()) {
      if (over_background) all_over_background = false;
      continue;
    }
    if (next_id + 5 > 0xFFFF) break;
    const int index = movie.IndexOfCharacter(g.glyph);
    if (index < 0) continue;
    const std::vector<uint8_t> rgba = render(it->second, bitmap_size);
    if (rgba.size() != static_cast<size_t>(bitmap_size) * bitmap_size * 4) continue;
    const auto original = static_cast<uint16_t>(next_id++);
    const auto pad_clip = static_cast<uint16_t>(next_id++);
    const auto bitmap_id = static_cast<uint16_t>(next_id++);
    const auto keycap = static_cast<uint16_t>(next_id++);
    const auto key_clip = static_cast<uint16_t>(next_id++);
    // The keycap picture is square (a 60x48 cap in a 64x64 canvas), so keep it square.
    const Rect area = swf::FitAspect(g.target, 1.0);
    // Each part is wrapped in a sprite of its own: only movie clips can be shown and
    // hidden from ActionScript (a named shape isn't scriptable).
    std::vector<swf::Tag> defs;
    defs.push_back(swf::CopyWithId(movie.tags[static_cast<size_t>(index)], original));
    defs.push_back(swf::SpriteOf(pad_clip, original));
    defs.push_back(swf::BitmapTag(bitmap_id, bitmap_size, bitmap_size, rgba));
    defs.push_back(swf::BitmapRectShape(keycap, bitmap_id, bitmap_size, bitmap_size, area));
    defs.push_back(swf::SpriteOf(key_clip, keycap));
    defs.push_back(swf::SpriteOfNamed(g.glyph, {{pad_clip, kPadPart}, {key_clip, kKeyPart}}, toggle));
    if (movie.ReplaceCharacter(g.glyph, std::move(defs))) ++replaced;
  }
  if (replaced && plan.background && all_over_background && next_id + 1 <= 0xFFFF) {
    const int index = movie.IndexOfCharacter(plan.background);
    if (index >= 0) {
      const auto original = static_cast<uint16_t>(next_id++);
      const auto pad_clip = static_cast<uint16_t>(next_id++);
      std::vector<swf::Tag> defs;
      defs.push_back(swf::CopyWithId(movie.tags[static_cast<size_t>(index)], original));
      defs.push_back(swf::SpriteOf(pad_clip, original));
      defs.push_back(swf::SpriteOfNamed(plan.background, {{pad_clip, kPadPart}}, toggle));
      movie.ReplaceCharacter(plan.background, std::move(defs));
    }
  }
  return replaced;
}

// ---------------------------------------------------------------------------
// The added script
// ---------------------------------------------------------------------------

// The pointer's export name (AddPointer) and the _root depth Update attaches it
// at: above the depths the games' own attachMovie calls use.
inline constexpr const char* kPointerExport = "recompPointer";
inline constexpr int32_t kPointerDepth = 1048000;
// The hit-test calibration (BuildCalibrate): a hidden copy of the pointer
// stretched into a half-plane, at a depth of its own, measured over +-kProbeSpan.
inline constexpr const char* kProbeName = "recompProbe";
inline constexpr int32_t kProbeDepth = 1047999;
inline constexpr int32_t kProbeScale = 1000000;  // percent: 10000x the pointer
inline constexpr int32_t kProbeSpan = 200000;
inline constexpr int32_t kProbeSteps = 32;       // binary search steps per edge
inline constexpr int32_t kCalibrateEvery = 300;  // Update calls between checks

using swf::As2Writer;
using swf::Value;

namespace detail {

// Pushes _global[cls].prototype (no registers: top-level code). Undefined when the
// movie has no such class.
inline void PushPrototype(As2Writer& w, const char* cls) {
  w.Push({Value::Str("_global")});
  w.Op(swf::kActGetVariable);
  w.Push({Value::Str(cls)});
  w.Op(swf::kActGetMember);
  w.Push({Value::Str("prototype")});
  w.Op(swf::kActGetMember);
}

// Top-level code: if _global[cls].prototype[method] exists, keeps it as
// "recomp" + method and replaces it with the function `build` writes.
inline void WrapMethod(As2Writer& w, const char* cls, const std::string& method,
                       uint8_t register_count, uint16_t flags,
                       const std::vector<std::pair<uint8_t, std::string>>& params,
                       const std::function<void(As2Writer&)>& build) {
  auto end = w.NewLabel();
  PushPrototype(w, cls);
  w.Push({Value::Str(method)});
  w.Op(swf::kActGetMember);
  w.Push({Value::Undefined()});
  w.Op(swf::kActEquals2);
  w.If(end);
  PushPrototype(w, cls);
  w.Push({Value::Str("recomp" + method)});
  PushPrototype(w, cls);
  w.Push({Value::Str(method)});
  w.Op(swf::kActGetMember);
  w.Op(swf::kActSetMember);
  PushPrototype(w, cls);
  w.Push({Value::Str(method)});
  {
    As2Writer f;
    build(f);
    w.DefineFunction2("", register_count, flags, params, f);
  }
  w.Op(swf::kActSetMember);
  w.Bind(end);
}

// function(x, y, sx, sy, ox, oy, flags) -- r1 = _root, r2 = _global,
// r10 = cursor, r11 = the pointer, r12/r13 = the cursor in _root's coordinates,
// r14 = a point.
inline void BuildUpdate(As2Writer& f) {
  for (auto [prop, reg] : std::initializer_list<std::pair<const char*, int>>{
           {"_xscale", 5}, {"_yscale", 6}, {"_x", 7}, {"_y", 8}}) {
    f.Push({Value::Reg(1), Value::Str(prop), Value::Reg(reg)});
    f.Op(swf::kActSetMember);
  }
  f.Push({Value::Reg(2), Value::Str("recompCursor")});
  f.Op(swf::kActGetMember);
  f.StoreRegister(10);
  f.Op(swf::kActPop);
  for (auto [prop, reg] :
       std::initializer_list<std::pair<const char*, int>>{{"x", 3}, {"y", 4}, {"flags", 9}}) {
    f.Push({Value::Reg(10), Value::Str(prop), Value::Reg(reg)});
    f.Op(swf::kActSetMember);
  }
  auto skip = f.NewLabel();
  f.Push({Value::Reg(9), Value::Int(static_cast<int32_t>(kFlagMoved))});
  f.Op(swf::kActBitAnd);
  f.Op(swf::kActNot);
  f.If(skip);
  f.Push({Value::Reg(10), Value::Str("moved"), Value::Bool(true)});
  f.Op(swf::kActSetMember);
  f.Bind(skip);
  // cursor.keys = (flags & kFlagKeys) != 0: the icons show keycaps, not Xbox buttons.
  f.Push({Value::Reg(10), Value::Str("keys"), Value::Reg(9), Value::Int(static_cast<int32_t>(kFlagKeys))});
  f.Op(swf::kActBitAnd);
  f.Push({Value::Int(0)});
  f.Op(swf::kActEquals2);
  f.Op(swf::kActNot);
  f.Op(swf::kActSetMember);

  // The cursor in _root's coordinates (undo the 16:9 fit set above): where the
  // pointer is drawn. lx = (x - ox) * 100 / sx, ly likewise.
  for (auto [coord, offset, scale, out] :
       std::initializer_list<std::tuple<int, int, int, int>>{{3, 7, 5, 12}, {4, 8, 6, 13}}) {
    f.Push({Value::Reg(coord), Value::Reg(offset)});
    f.Op(swf::kActSubtract);
    f.Push({Value::Int(100)});
    f.Op(swf::kActMultiply);
    f.Push({Value::Reg(scale)});
    f.Op(swf::kActDivide);
    f.StoreRegister(out);
    f.Op(swf::kActPop);
  }
  // cursor.gx/gy = _root.localToGlobal({x: lx, y: ly}): the pointer's point in
  // the space localToGlobal/globalToLocal use (not the stage coordinates hitTest
  // takes), for the slider's globalToLocal.
  f.Push({Value::Str("x"), Value::Reg(12), Value::Str("y"), Value::Reg(13), Value::Int(2)});
  f.Op(swf::kActInitObject);
  f.StoreRegister(14);
  f.Op(swf::kActPop);
  f.Push({Value::Reg(14), Value::Int(1), Value::Reg(1), Value::Str("localToGlobal")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActPop);
  f.Push({Value::Reg(10), Value::Str("gx"), Value::Reg(14), Value::Str("x")});
  f.Op(swf::kActGetMember);
  f.Op(swf::kActSetMember);
  f.Push({Value::Reg(10), Value::Str("gy"), Value::Reg(14), Value::Str("y")});
  f.Op(swf::kActGetMember);
  f.Op(swf::kActSetMember);

  // cursor.hx/hy: the pointer's point in the space hitTest takes, from the
  // calibration (BuildCalibrate), redone when the 16:9 fit changes and every
  // kCalibrateEvery calls; the stage point when it couldn't be measured.
  {
    auto measured = f.NewLabel();
    auto fresh = f.NewLabel();
    auto apply = f.NewLabel();
    auto fallback = f.NewLabel();
    auto done = f.NewLabel();
    // key = sx + "," + sy + "," + ox + "," + oy
    f.Push({Value::Reg(5), Value::Str(",")});
    f.Op(swf::kActAdd2);
    f.Push({Value::Reg(6)});
    f.Op(swf::kActAdd2);
    f.Push({Value::Str(",")});
    f.Op(swf::kActAdd2);
    f.Push({Value::Reg(7)});
    f.Op(swf::kActAdd2);
    f.Push({Value::Str(",")});
    f.Op(swf::kActAdd2);
    f.Push({Value::Reg(8)});
    f.Op(swf::kActAdd2);
    f.StoreRegister(15);
    f.Op(swf::kActPop);
    //   if (cursor.calibKey != key || !(cursor.calibAge < kCalibrateEvery)) Calibrate()
    f.Push({Value::Reg(10), Value::Str("calibKey")});
    f.Op(swf::kActGetMember);
    f.Push({Value::Reg(15)});
    f.Op(swf::kActEquals2);
    f.Op(swf::kActNot);
    f.If(measured);
    f.Push({Value::Reg(10), Value::Str("calibAge")});
    f.Op(swf::kActGetMember);
    f.Push({Value::Int(kCalibrateEvery)});
    f.Op(swf::kActLess2);
    f.If(fresh);
    f.Bind(measured);
    f.Push({Value::Reg(10), Value::Str("calibKey"), Value::Reg(15)});
    f.Op(swf::kActSetMember);
    f.Push({Value::Reg(10), Value::Str("calibAge"), Value::Int(0)});
    f.Op(swf::kActSetMember);
    f.Push({Value::Int(0), Value::Reg(10), Value::Str("Calibrate")});
    f.Op(swf::kActCallMethod);
    f.Op(swf::kActPop);
    f.Bind(fresh);
    f.Push({Value::Reg(10), Value::Str("calibAge"), Value::Reg(10), Value::Str("calibAge")});
    f.Op(swf::kActGetMember);
    f.Op(swf::kActIncrement);
    f.Op(swf::kActSetMember);
    //   if (cursor.calibrated) { hx = ax * lx + bx; hy = ay * ly + by } else { hx = x; hy = y }
    f.Push({Value::Reg(10), Value::Str("calibrated")});
    f.Op(swf::kActGetMember);
    f.Op(swf::kActNot);
    f.If(fallback);
    f.Bind(apply);
    for (auto [out, a, b, local] : std::initializer_list<std::tuple<const char*, const char*, const char*, int>>{
             {"hx", "ax", "bx", 12}, {"hy", "ay", "by", 13}}) {
      f.Push({Value::Reg(10), Value::Str(out), Value::Reg(10), Value::Str(a)});
      f.Op(swf::kActGetMember);
      f.Push({Value::Reg(local)});
      f.Op(swf::kActMultiply);
      f.Push({Value::Reg(10), Value::Str(b)});
      f.Op(swf::kActGetMember);
      f.Op(swf::kActAdd2);
      f.Op(swf::kActSetMember);
    }
    f.Jump(done);
    f.Bind(fallback);
    f.Push({Value::Reg(10), Value::Str("hx"), Value::Reg(3)});
    f.Op(swf::kActSetMember);
    f.Push({Value::Reg(10), Value::Str("hy"), Value::Reg(4)});
    f.Op(swf::kActSetMember);
    f.Bind(done);
  }

  // The pointer (AddPointer): p = _root.recompPointer; made on first use with
  // _root.attachMovie at a depth above the game's own clips, then moved to the
  // cursor and shown while kFlagPointer is set.
  auto have = f.NewLabel();
  auto end = f.NewLabel();
  f.Push({Value::Reg(1), Value::Str(kPointerExport)});
  f.Op(swf::kActGetMember);
  f.StoreRegister(11);
  f.Op(swf::kActPop);
  f.Push({Value::Reg(11), Value::Undefined()});
  f.Op(swf::kActEquals2);
  f.Op(swf::kActNot);
  f.If(have);
  //   none yet: only make it when it is wanted
  f.Push({Value::Reg(9), Value::Int(static_cast<int32_t>(kFlagPointer))});
  f.Op(swf::kActBitAnd);
  f.Op(swf::kActNot);
  f.If(end);
  f.Push({Value::Int(kPointerDepth), Value::Str(kPointerExport), Value::Str(kPointerExport),
          Value::Int(3), Value::Reg(1), Value::Str("attachMovie")});
  f.Op(swf::kActCallMethod);
  f.StoreRegister(11);
  f.Op(swf::kActPop);
  f.Bind(have);
  f.Push({Value::Reg(11), Value::Str("_x"), Value::Reg(12)});
  f.Op(swf::kActSetMember);
  f.Push({Value::Reg(11), Value::Str("_y"), Value::Reg(13)});
  f.Op(swf::kActSetMember);
  //   p._visible = (flags & kFlagPointer) != 0
  f.Push({Value::Reg(11), Value::Str("_visible"), Value::Reg(9),
          Value::Int(static_cast<int32_t>(kFlagPointer))});
  f.Op(swf::kActBitAnd);
  f.Push({Value::Int(0)});
  f.Op(swf::kActEquals2);
  f.Op(swf::kActNot);
  f.Op(swf::kActSetMember);
  f.Bind(end);
}

// One edge search for BuildCalibrate: with the probe (r4) set up so that
// hitTest is true from some point on along `axis` ("x": p.hitTest(v, 500), "y":
// p.hitTest(500, v)), binary-searches that point over +-kProbeSpan and stores
// it in `out`. Leaves `out` undefined when the probe doesn't answer as a
// half-plane (no hit at +span, or a hit at -span). r5/r6 = lo/hi, r7 = steps,
// r8 = mid.
inline void EmitEdgeSearch(As2Writer& f, bool x_axis, int out) {
  auto loop = f.NewLabel();
  auto inside = f.NewLabel();
  auto next = f.NewLabel();
  auto bad = f.NewLabel();
  auto done = f.NewLabel();
  auto hit = [&](Value v) {  // pushes p.hitTest(...)
    if (x_axis) f.Push({Value::Bool(false), Value::Int(500), v});
    else f.Push({Value::Bool(false), v, Value::Int(500)});
    f.Push({Value::Int(3), Value::Reg(4), Value::Str("hitTest")});
    f.Op(swf::kActCallMethod);
  };
  f.Push({Value::Undefined()});
  f.StoreRegister(out);
  f.Op(swf::kActPop);
  hit(Value::Int(kProbeSpan));
  f.Op(swf::kActNot);
  f.If(bad);
  hit(Value::Int(-kProbeSpan));
  f.If(bad);
  f.Push({Value::Int(-kProbeSpan)});
  f.StoreRegister(5);
  f.Op(swf::kActPop);
  f.Push({Value::Int(kProbeSpan)});
  f.StoreRegister(6);
  f.Op(swf::kActPop);
  f.Push({Value::Int(kProbeSteps)});
  f.StoreRegister(7);
  f.Op(swf::kActPop);
  f.Bind(loop);
  f.Push({Value::Reg(7), Value::Int(0)});
  f.Op(swf::kActGreater);
  f.Op(swf::kActNot);
  f.If(done);
  f.Push({Value::Reg(5), Value::Reg(6)});
  f.Op(swf::kActAdd2);
  f.Push({Value::Int(2)});
  f.Op(swf::kActDivide);
  f.StoreRegister(8);
  f.Op(swf::kActPop);
  hit(Value::Reg(8));
  f.If(inside);
  f.Push({Value::Reg(8)});
  f.StoreRegister(5);
  f.Op(swf::kActPop);
  f.Jump(next);
  f.Bind(inside);
  f.Push({Value::Reg(8)});
  f.StoreRegister(6);
  f.Op(swf::kActPop);
  f.Bind(next);
  f.Push({Value::Reg(7)});
  f.Op(swf::kActDecrement);
  f.StoreRegister(7);
  f.Op(swf::kActPop);
  f.Jump(loop);
  f.Bind(done);
  f.Push({Value::Reg(6)});
  f.StoreRegister(out);
  f.Op(swf::kActPop);
  f.Bind(bad);
}

// recompCursor.Calibrate() -- r1 = _root, r2 = _global, r3 = cursor, r4 = the
// probe, r5..r8 = the edge search, r9/r10 = the first edge (hit space /
// _root space), r11/r12 = the second, r13 = bounds.
// Measures how hitTest's coordinates relate to _root's: a hidden copy of the
// pointer (_alpha 0) is stretched into a half-plane whose edge is at a known
// _root position (getBounds(_root)), and a binary search with hitTest finds
// where that edge is in hitTest's space; two edge positions per axis give
// hx = ax * lx + bx (and y alike). Sets cursor.calibrated and ax/bx/ay/by.
inline void BuildCalibrate(As2Writer& f) {
  auto fail = f.NewLabel();
  auto end = f.NewLabel();
  f.Push({Value::Reg(2), Value::Str("recompCursor")});
  f.Op(swf::kActGetMember);
  f.StoreRegister(3);
  f.Op(swf::kActPop);
  f.Push({Value::Reg(3), Value::Str("calibrated"), Value::Bool(false)});
  f.Op(swf::kActSetMember);
  // p = _root.attachMovie(kPointerExport, kProbeName, kProbeDepth); p._alpha = 0
  f.Push({Value::Int(kProbeDepth), Value::Str(kProbeName), Value::Str(kPointerExport), Value::Int(3),
          Value::Reg(1), Value::Str("attachMovie")});
  f.Op(swf::kActCallMethod);
  f.StoreRegister(4);
  f.Op(swf::kActPop);
  f.Push({Value::Reg(4), Value::Undefined()});
  f.Op(swf::kActEquals2);
  f.If(end);
  for (auto [prop, v] : std::initializer_list<std::pair<const char*, int32_t>>{
           {"_alpha", 0}, {"_xscale", kProbeScale}, {"_yscale", kProbeScale}}) {
    f.Push({Value::Reg(4), Value::Str(prop), Value::Int(v)});
    f.Op(swf::kActSetMember);
  }
  // One axis: two probe positions, each: set position, edge in _root space from
  // getBounds(_root), edge in hit space from the search.
  auto axis = [&](bool x_axis) {
    const char* along = x_axis ? "_x" : "_y";
    const char* across = x_axis ? "_y" : "_x";
    const char* bound = x_axis ? "xMin" : "yMin";
    f.Push({Value::Reg(4), Value::Str(across), Value::Int(-kProbeSpan)});
    f.Op(swf::kActSetMember);
    for (auto [pos, hit_reg, root_reg] :
         std::initializer_list<std::tuple<int32_t, int, int>>{{0, 9, 10}, {10000, 11, 12}}) {
      f.Push({Value::Reg(4), Value::Str(along), Value::Int(pos)});
      f.Op(swf::kActSetMember);
      f.Push({Value::Reg(1), Value::Int(1), Value::Reg(4), Value::Str("getBounds")});
      f.Op(swf::kActCallMethod);
      f.Push({Value::Str(bound)});
      f.Op(swf::kActGetMember);
      f.StoreRegister(root_reg);
      f.Op(swf::kActPop);
      EmitEdgeSearch(f, x_axis, hit_reg);
      f.Push({Value::Reg(hit_reg), Value::Undefined()});
      f.Op(swf::kActEquals2);
      f.If(fail);
    }
    // a = (h2 - h1) / (r2 - r1); b = h1 - a * r1
    const char* a = x_axis ? "ax" : "ay";
    const char* b = x_axis ? "bx" : "by";
    f.Push({Value::Reg(3), Value::Str(a), Value::Reg(11), Value::Reg(9)});
    f.Op(swf::kActSubtract);
    f.Push({Value::Reg(12), Value::Reg(10)});
    f.Op(swf::kActSubtract);
    f.Op(swf::kActDivide);
    f.Op(swf::kActSetMember);
    f.Push({Value::Reg(3), Value::Str(b), Value::Reg(9), Value::Reg(3), Value::Str(a)});
    f.Op(swf::kActGetMember);
    f.Push({Value::Reg(10)});
    f.Op(swf::kActMultiply);
    f.Op(swf::kActSubtract);
    f.Op(swf::kActSetMember);
  };
  axis(true);
  axis(false);
  f.Push({Value::Reg(3), Value::Str("calibrated"), Value::Bool(true)});
  f.Op(swf::kActSetMember);
  f.Bind(fail);
  f.Push({Value::Int(0), Value::Reg(4), Value::Str("removeMovieClip")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActPop);
  f.Bind(end);
}

// recompCursor.Reach(game) -- r1 = game (Keystone), r2 = seen, r3 = queue,
// r4 = an id, r5 = its neighbour list, r6 = i, r7 = a neighbour id.
// The spaces the game's own stick navigation can reach from game.current: a
// walk over game.angleMap (InitAngleMap; id -> [{ang, id}], what
// NextBetLocation steps through). Verified in the movie: the map is split, the
// arch spaces (OUT3..OUT18) only lead to each other and the inside spaces only to
// each other, so this is the set of spaces the current betting phase allows.
// Returns an object with seen[id] = true.
inline void BuildReach(As2Writer& f) {
  auto loop = f.NewLabel();
  auto inner = f.NewLabel();
  auto skip = f.NewLabel();
  auto done = f.NewLabel();
  f.Push({Value::Int(0)});
  f.Op(swf::kActInitObject);
  f.StoreRegister(2);
  f.Op(swf::kActPop);
  // queue = [game.current]; seen[game.current] = true
  f.Push({Value::Reg(1), Value::Str("current")});
  f.Op(swf::kActGetMember);
  f.Push({Value::Int(1)});
  f.Op(swf::kActInitArray);
  f.StoreRegister(3);
  f.Op(swf::kActPop);
  f.Push({Value::Reg(2), Value::Reg(1), Value::Str("current")});
  f.Op(swf::kActGetMember);
  f.Push({Value::Bool(true)});
  f.Op(swf::kActSetMember);
  // while (queue.length > 0)
  f.Bind(loop);
  f.Push({Value::Reg(3), Value::Str("length")});
  f.Op(swf::kActGetMember);
  f.Push({Value::Int(0)});
  f.Op(swf::kActGreater);
  f.Op(swf::kActNot);
  f.If(done);
  //   id = queue.shift(); list = game.angleMap[id]; if (list == undefined) continue
  f.Push({Value::Int(0), Value::Reg(3), Value::Str("shift")});
  f.Op(swf::kActCallMethod);
  f.StoreRegister(4);
  f.Op(swf::kActPop);
  f.Push({Value::Reg(1), Value::Str("angleMap")});
  f.Op(swf::kActGetMember);
  f.Push({Value::Reg(4)});
  f.Op(swf::kActGetMember);
  f.StoreRegister(5);
  f.Op(swf::kActPop);
  f.Push({Value::Reg(5), Value::Undefined()});
  f.Op(swf::kActEquals2);
  f.If(loop);
  f.Push({Value::Int(0)});
  f.StoreRegister(6);
  f.Op(swf::kActPop);
  //   for (i = 0; i < list.length; i++)
  f.Bind(inner);
  f.Push({Value::Reg(6), Value::Reg(5), Value::Str("length")});
  f.Op(swf::kActGetMember);
  f.Op(swf::kActLess2);
  f.Op(swf::kActNot);
  f.If(loop);
  //     n = list[i].id; if (n != null && !seen[n]) { seen[n] = true; queue.push(n) }
  f.Push({Value::Reg(5), Value::Reg(6)});
  f.Op(swf::kActGetMember);
  f.Push({Value::Str("id")});
  f.Op(swf::kActGetMember);
  f.StoreRegister(7);
  f.Op(swf::kActPop);
  f.Push({Value::Reg(7), Value::Null()});
  f.Op(swf::kActEquals2);
  f.If(skip);
  f.Push({Value::Reg(2), Value::Reg(7)});
  f.Op(swf::kActGetMember);
  f.If(skip);
  f.Push({Value::Reg(2), Value::Reg(7), Value::Bool(true)});
  f.Op(swf::kActSetMember);
  f.Push({Value::Reg(7), Value::Int(1), Value::Reg(3), Value::Str("push")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActPop);
  f.Bind(skip);
  f.Push({Value::Reg(6)});
  f.Op(swf::kActIncrement);
  f.StoreRegister(6);
  f.Op(swf::kActPop);
  f.Jump(inner);
  f.Bind(done);
  f.Push({Value::Reg(2)});
  f.Op(swf::kActReturn);
}

// function(pad, ticks, group) -- r1 = this (the Keystone game), r2 = _root,
// r3 = _global, r4..r6 = the parameters, r7 = cursor, r8 = space id,
// r9 = the Keystone class, r10 = the space's focus clip, r11 = the spaces the
// current phase allows (recompCursor.Reach: only those take the focus).
inline void BuildNavigate(As2Writer& f) {
  auto original = f.NewLabel();
  auto loop = f.NewLabel();
  auto next = f.NewLabel();
  auto done = f.NewLabel();

  f.Push({Value::Reg(3), Value::Str("recompCursor")});
  f.Op(swf::kActGetMember);
  f.StoreRegister(7);
  f.Op(swf::kActPop);
  // if (!cursor.moved) -> original
  f.Push({Value::Reg(7), Value::Str("moved")});
  f.Op(swf::kActGetMember);
  f.Op(swf::kActNot);
  f.If(original);
  f.Push({Value::Reg(7), Value::Str("moved"), Value::Bool(false)});
  f.Op(swf::kActSetMember);
  // if (!(cursor.flags & kFlagCursor)) -> original
  f.Push({Value::Reg(7), Value::Str("flags")});
  f.Op(swf::kActGetMember);
  f.Push({Value::Int(static_cast<int32_t>(kFlagCursor))});
  f.Op(swf::kActBitAnd);
  f.Op(swf::kActNot);
  f.If(original);
  // allowed = cursor.Reach(this)
  f.Push({Value::Reg(1), Value::Int(1), Value::Reg(7), Value::Str("Reach")});
  f.Op(swf::kActCallMethod);
  f.StoreRegister(11);
  f.Op(swf::kActPop);
  // id = Keystone.FIRST_BET_SPACE
  f.Push({Value::Reg(3), Value::Str("Keystone")});
  f.Op(swf::kActGetMember);
  f.StoreRegister(9);
  f.Op(swf::kActPop);
  f.Push({Value::Reg(9), Value::Str("FIRST_BET_SPACE")});
  f.Op(swf::kActGetMember);
  f.StoreRegister(8);
  f.Op(swf::kActPop);
  // while (!(id > Keystone.LAST_BET_SPACE))
  f.Bind(loop);
  f.Push({Value::Reg(8), Value::Reg(9), Value::Str("LAST_BET_SPACE")});
  f.Op(swf::kActGetMember);
  f.Op(swf::kActGreater);
  f.If(original);
  //   if (!allowed[id]) -> next  (another phase's space)
  f.Push({Value::Reg(11), Value::Reg(8)});
  f.Op(swf::kActGetMember);
  f.Op(swf::kActNot);
  f.If(next);
  //   clip = _root.overs[this.BetIdToString(id) + "over"]
  f.Push({Value::Reg(2), Value::Str("overs")});
  f.Op(swf::kActGetMember);
  f.Push({Value::Reg(8), Value::Int(1), Value::Reg(1), Value::Str("BetIdToString")});
  f.Op(swf::kActCallMethod);
  f.Push({Value::Str("over")});
  f.Op(swf::kActAdd2);
  f.Op(swf::kActGetMember);
  f.StoreRegister(10);
  f.Op(swf::kActPop);
  //   if (clip.hitTest(cursor.hx, cursor.hy, true))  (measured space, see HitTestCursor)
  f.Push({Value::Bool(true), Value::Reg(7), Value::Str("hy")});
  f.Op(swf::kActGetMember);
  f.Push({Value::Reg(7), Value::Str("hx")});
  f.Op(swf::kActGetMember);
  f.Push({Value::Int(3), Value::Reg(10), Value::Str("hitTest")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActNot);
  f.If(next);
  //     if (id != this.current) this.JumpToNewLocation(id, false, group)
  f.Push({Value::Reg(8), Value::Reg(1), Value::Str("current")});
  f.Op(swf::kActGetMember);
  f.Op(swf::kActEquals2);
  f.If(done);
  f.Push({Value::Reg(6), Value::Bool(false), Value::Reg(8), Value::Int(3), Value::Reg(1),
          Value::Str("JumpToNewLocation")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActPop);
  f.Bind(done);
  f.Push({Value::Undefined()});
  f.Op(swf::kActReturn);
  //   id++
  f.Bind(next);
  f.Push({Value::Reg(8)});
  f.Op(swf::kActIncrement);
  f.StoreRegister(8);
  f.Op(swf::kActPop);
  f.Jump(loop);
  // return this.recompNavigate(pad, ticks, group)
  f.Bind(original);
  f.Push({Value::Reg(6), Value::Reg(5), Value::Reg(4), Value::Int(3), Value::Reg(1),
          Value::Str("recompNavigate")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActReturn);
}

// The games' list menus (OverlayManager, Verified in the three movies): lines
// line0..N in their overlay clip, an option index between first and last, an
// input flag that gates the keys, all redrawn through SelectBankingOption.
struct ListMenu {
  const char* method;     // OverlayManager method run each frame while it shows
  const char* clip;       // its overlay in this.overlays
  const char* option;     // the selected index
  const char* first;
  const char* last;
  const char* input;      // the keys are read only while this is true
  const char* show_time;  // the time SelectBankingOption animates with
  const char* showing;    // true while it is open (for Pick)
  bool hide_back;         // with the mouse, hide the B prompt too (the list has its own way back)
};
inline constexpr ListMenu kListMenus[] = {
    {"BankingMenu", "overlay_bank", "bankOption", "bankOptionFirst", "bankOptionLast",
     "bankInputEnabled", "bankOptionShowTime", "bankShowing", false},
    {"ShimMenu", "overlay_shim", "shimOption", "shimOptionFirst", "shimOptionLast",
     "shimInputEnabled", "shimOptionShowTime", "shimShowing", false},
    {"ShimPauseMenu", "overlay_shim_pause", "shimPauseOption", "shimPauseOptionFirst",
     "shimPauseOptionLast", "shimInputEnabled", "shimOptionShowTime", "shimPauseShowing", true},
    {"ShimMergeMenu", "overlay_shim_merge", "shimMergeOption", "shimMergeOptionFirst",
     "shimMergeOptionLast", "shimMergeInputEnabled", "shimOptionShowTime", "shimMergeShowing",
     false},
};

// OverlayManager.SelectBankingOption(select, option, enabled, time, clip) --
// r1 = this, r2..r6 = the parameters. Notes each option's `enabled` on the menu
// clip (clip.recompEnabled[option]; the menus call this for every option when they
// open), so hover can redraw an option the way the game would.
inline void BuildSelectBankingOption(As2Writer& f) {
  auto have = f.NewLabel();
  auto call = f.NewLabel();
  f.Push({Value::Reg(6), Value::Undefined()});
  f.Op(swf::kActEquals2);
  f.If(call);
  f.Push({Value::Reg(6), Value::Str("recompEnabled")});
  f.Op(swf::kActGetMember);
  f.Push({Value::Undefined()});
  f.Op(swf::kActEquals2);
  f.Op(swf::kActNot);
  f.If(have);
  f.Push({Value::Reg(6), Value::Str("recompEnabled"), Value::Int(0)});
  f.Op(swf::kActInitObject);
  f.Op(swf::kActSetMember);
  f.Bind(have);
  f.Push({Value::Reg(6), Value::Str("recompEnabled")});
  f.Op(swf::kActGetMember);
  f.Push({Value::Reg(3), Value::Reg(4)});
  f.Op(swf::kActSetMember);
  // return this.recompSelectBankingOption(select, option, enabled, time, clip)
  f.Bind(call);
  f.Push({Value::Reg(6), Value::Reg(5), Value::Reg(4), Value::Reg(3), Value::Reg(2), Value::Int(5),
          Value::Reg(1), Value::Str("recompSelectBankingOption")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActReturn);
}

// Pushes this.SelectBankingOption(select, option, clip.recompEnabled[option],
// this[menu.show_time], clip) and pops the result; the clip is r7, `option` a register.
inline void CallSelectBankingOption(As2Writer& f, const ListMenu& menu, bool select, int option) {
  f.Push({Value::Reg(7), Value::Reg(1), Value::Str(menu.show_time)});
  f.Op(swf::kActGetMember);
  f.Push({Value::Reg(7), Value::Str("recompEnabled")});
  f.Op(swf::kActGetMember);
  f.Push({Value::Reg(option)});
  f.Op(swf::kActGetMember);
  f.Push({Value::Reg(option), Value::Bool(select), Value::Int(5), Value::Reg(1),
          Value::Str("SelectBankingOption")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActPop);
}

// Small helpers for the builders below.
inline void GetMember(As2Writer& f, int reg, const char* name) {
  f.Push({Value::Reg(reg), Value::Str(name)});
  f.Op(swf::kActGetMember);
}
inline void Store(As2Writer& f, int reg) {
  f.StoreRegister(reg);
  f.Op(swf::kActPop);
}
// Pushes (flags & bit) != 0 for the cursor object in `cursor`.
inline void PushFlag(As2Writer& f, int cursor, uint32_t bit) {
  GetMember(f, cursor, "flags");
  f.Push({Value::Int(static_cast<int32_t>(bit))});
  f.Op(swf::kActBitAnd);
  f.Push({Value::Int(0)});
  f.Op(swf::kActEquals2);
  f.Op(swf::kActNot);
}
// Pushes clip.hitTest(cursor.hx, cursor.hy, false); the clip is on the stack.
// hitTest in GFx 2.1 takes neither the stage point nor the localToGlobal point
// (Reported: both put hover off, by about x1.45 around the centre on a wide
// window, or entirely), so hx/hy come from measuring it (BuildCalibrate).
inline void HitTestCursor(As2Writer& f, int cursor) {
  // stack: clip -> keep it in a temporary order: args first, so store the clip.
  f.StoreRegister(0);  // r0: scratch (not a declared register)
  f.Op(swf::kActPop);
  f.Push({Value::Bool(false)});
  GetMember(f, cursor, "hy");
  GetMember(f, cursor, "hx");
  f.Push({Value::Int(3), Value::Reg(0), Value::Str("hitTest")});
  f.Op(swf::kActCallMethod);
}

// recompCursor.Slider(clip) -- r1 = _global, r2 = clip (overlay_banksub),
// r3 = cursor, r4 = the point, r5 = thumb0._x, r6 = thumb1._x, r7 = the fraction,
// r8 = the thumb's _y, r9 = its height. Returns where the pointer is along the bar
// (0 at thumb0, 1 at thumb1, not clamped) and sets cursor.sliderOn while it is on
// the bar. The pointer's point (cursor.gx/gy, from _root.localToGlobal of where
// the pointer is drawn) goes through clip.globalToLocal, and thumb0/thumb1 are
// the bar's ends in the clip's own coordinates (the game moves `thumb` between
// them), so it matches what is on screen whatever GFx calls "global".
inline void BuildSlider(As2Writer& f) {
  auto done = f.NewLabel();
  GetMember(f, 1, "recompCursor");
  Store(f, 3);
  // pt = {x: cursor.gx, y: cursor.gy}; clip.globalToLocal(pt)
  f.Push({Value::Str("x")});
  GetMember(f, 3, "gx");
  f.Push({Value::Str("y")});
  GetMember(f, 3, "gy");
  f.Push({Value::Int(2)});
  f.Op(swf::kActInitObject);
  Store(f, 4);
  f.Push({Value::Reg(4), Value::Int(1), Value::Reg(2), Value::Str("globalToLocal")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActPop);
  GetMember(f, 2, "thumb0");
  f.Push({Value::Str("_x")});
  f.Op(swf::kActGetMember);
  Store(f, 5);
  GetMember(f, 2, "thumb1");
  f.Push({Value::Str("_x")});
  f.Op(swf::kActGetMember);
  Store(f, 6);
  GetMember(f, 2, "thumb");
  f.Push({Value::Str("_y")});
  f.Op(swf::kActGetMember);
  Store(f, 8);
  GetMember(f, 2, "thumb");
  f.Push({Value::Str("_height")});
  f.Op(swf::kActGetMember);
  Store(f, 9);
  f.Push({Value::Reg(3), Value::Str("sliderOn"), Value::Bool(false)});
  f.Op(swf::kActSetMember);
  f.Push({Value::Int(0)});
  Store(f, 7);
  // if (!(t1 > t0)) -> done
  f.Push({Value::Reg(6), Value::Reg(5)});
  f.Op(swf::kActGreater);
  f.Op(swf::kActNot);
  f.If(done);
  // fraction = (pt.x - t0) / (t1 - t0)
  GetMember(f, 4, "x");
  f.Push({Value::Reg(5)});
  f.Op(swf::kActSubtract);
  f.Push({Value::Reg(6), Value::Reg(5)});
  f.Op(swf::kActSubtract);
  f.Op(swf::kActDivide);
  Store(f, 7);
  // on the bar: fraction within -slack..1+slack, pt.y within thumb._y - h/2 .. thumb._y + 1.5h
  f.Push({Value::Reg(7), Value::Num(-kSliderSlack)});
  f.Op(swf::kActLess2);
  f.If(done);
  f.Push({Value::Reg(7), Value::Num(1 + kSliderSlack)});
  f.Op(swf::kActGreater);
  f.If(done);
  GetMember(f, 4, "y");
  f.Push({Value::Reg(8), Value::Reg(9), Value::Num(0.5)});
  f.Op(swf::kActMultiply);
  f.Op(swf::kActSubtract);
  f.Op(swf::kActLess2);
  f.If(done);
  GetMember(f, 4, "y");
  f.Push({Value::Reg(8), Value::Reg(9), Value::Num(1.5)});
  f.Op(swf::kActMultiply);
  f.Op(swf::kActAdd2);
  f.Op(swf::kActGreater);
  f.If(done);
  f.Push({Value::Reg(3), Value::Str("sliderOn"), Value::Bool(true)});
  f.Op(swf::kActSetMember);
  f.Bind(done);
  f.Push({Value::Reg(7)});
  f.Op(swf::kActReturn);
}

// A list menu's method (ticks, pad, depth) -- r1 = this, r2 = _global,
// r3..r5 = the parameters, r6 = cursor, r7 = the menu clip, r8 = option,
// r10 = the old option. When the mouse moved over a line
// (this.overlays[menu.clip]["line" + i], bounding box), that option gets the
// selection, as W/S would give it. Then the original runs. (Clicks are routed
// by PubGame.SetPadValue below: a click on a line is A, beside the list nothing.)
inline void BuildListMenu(As2Writer& f, const ListMenu& menu) {
  auto call = f.NewLabel();
  auto loop = f.NewLabel();
  auto found = f.NewLabel();

  GetMember(f, 2, "recompCursor");
  Store(f, 6);
  // if (!cursor.moved || !(cursor.flags & kFlagCursor) || !this[menu.input]) -> call
  GetMember(f, 6, "moved");
  f.Op(swf::kActNot);
  f.If(call);
  PushFlag(f, 6, kFlagCursor);
  f.Op(swf::kActNot);
  f.If(call);
  GetMember(f, 1, menu.input);
  f.Op(swf::kActNot);
  f.If(call);
  // clip = this.overlays[menu.clip]; if (clip == undefined) -> call
  GetMember(f, 1, "overlays");
  f.Push({Value::Str(menu.clip)});
  f.Op(swf::kActGetMember);
  Store(f, 7);
  f.Push({Value::Reg(7), Value::Undefined()});
  f.Op(swf::kActEquals2);
  f.If(call);
  f.Push({Value::Reg(6), Value::Str("moved"), Value::Bool(false)});
  f.Op(swf::kActSetMember);
  // for (i = this[menu.first]; !(i > this[menu.last]); i++)
  GetMember(f, 1, menu.first);
  Store(f, 8);
  f.Bind(loop);
  f.Push({Value::Reg(8)});
  GetMember(f, 1, menu.last);
  f.Op(swf::kActGreater);
  f.If(call);
  f.Push({Value::Reg(7), Value::Str("line"), Value::Reg(8)});
  f.Op(swf::kActAdd2);
  f.Op(swf::kActGetMember);
  HitTestCursor(f, 6);
  f.If(found);
  f.Push({Value::Reg(8)});
  f.Op(swf::kActIncrement);
  Store(f, 8);
  f.Jump(loop);

  f.Bind(found);
  //   if (i == this[menu.option]) -> call
  f.Push({Value::Reg(8)});
  GetMember(f, 1, menu.option);
  f.Op(swf::kActEquals2);
  f.If(call);
  //   old = this[menu.option]; select i, unselect old; this[menu.option] = i
  GetMember(f, 1, menu.option);
  Store(f, 10);
  CallSelectBankingOption(f, menu, true, 8);
  CallSelectBankingOption(f, menu, false, 10);
  f.Push({Value::Reg(1), Value::Str(menu.option), Value::Reg(8)});
  f.Op(swf::kActSetMember);
  //   Audio.PlaySound("G_moveSelector"), the sound W/S make
  f.Push({Value::Str("G_moveSelector"), Value::Int(1), Value::Str("Audio")});
  f.Op(swf::kActGetVariable);
  f.Push({Value::Str("PlaySound")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActPop);

  // return this["recomp" + menu.method](ticks, pad, depth)
  f.Bind(call);
  f.Push({Value::Reg(5), Value::Reg(4), Value::Reg(3), Value::Int(3), Value::Reg(1),
          Value::Str(std::string("recomp") + menu.method)});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActReturn);
}

// recompCursor.Pick(om) -- r1 = _global, r2 = om (the OverlayManager), r3 = cursor,
// r4 = result, r5 = a name from the overlays, r6 = an overlay, r7 = n,
// r8 = a prompt, r9 = its button bit, r10 = a point, r11 = the clip.
// What a left click at the cursor means while a dialog is open:
//   - over a prompt (overlay.buttonN, N = 1..5, visible): the button its icon
//     shows (frameBits[icon._currentframe]); the prompt is left in cursor.pickPrompt;
//   - over a line of an open list menu (kListMenus): A (hover has selected it);
//   - over the bank submenu's slider bar: kPickSlider;
//   - else 0.
inline void BuildPick(As2Writer& f) {
  auto names = f.NewLabel();
  auto names_done = f.NewLabel();
  auto prompts = f.NewLabel();
  auto prompt_next = f.NewLabel();
  auto after_prompts = f.NewLabel();
  auto slider = f.NewLabel();
  auto nothing = f.NewLabel();

  GetMember(f, 1, "recompCursor");
  Store(f, 3);
  f.Push({Value::Reg(3), Value::Str("pickPrompt"), Value::Undefined()});
  f.Op(swf::kActSetMember);
  f.Push({Value::Int(0)});
  Store(f, 4);

  // for (name in om.overlays): every name is consumed, so the stack stays even.
  GetMember(f, 2, "overlays");
  f.Op(swf::kActEnumerate2);
  f.Bind(names);
  f.StoreRegister(5);
  f.Push({Value::Null()});
  f.Op(swf::kActEquals2);
  f.If(names_done);
  GetMember(f, 2, "overlays");
  f.Push({Value::Reg(5)});
  f.Op(swf::kActGetMember);
  Store(f, 6);
  f.Push({Value::Int(1)});
  Store(f, 7);
  //   for (n = 1; !(n > 5); n++)
  f.Bind(prompts);
  f.Push({Value::Reg(7), Value::Int(5)});
  f.Op(swf::kActGreater);
  f.If(names);
  f.Push({Value::Reg(6), Value::Str("button"), Value::Reg(7)});
  f.Op(swf::kActAdd2);
  f.Op(swf::kActGetMember);
  Store(f, 8);
  //     if (result == 0 && prompt._visible && prompt.hitTest(x, y, false))
  f.Push({Value::Reg(4), Value::Int(0)});
  f.Op(swf::kActEquals2);
  f.Op(swf::kActNot);
  f.If(prompt_next);
  GetMember(f, 8, "_visible");
  f.Op(swf::kActNot);
  f.If(prompt_next);
  f.Push({Value::Reg(8)});
  HitTestCursor(f, 3);
  f.Op(swf::kActNot);
  f.If(prompt_next);
  //       bit = cursor.frameBits[prompt.button._currentframe]
  GetMember(f, 3, "frameBits");
  GetMember(f, 8, "button");
  f.Push({Value::Str("_currentframe")});
  f.Op(swf::kActGetMember);
  f.Op(swf::kActGetMember);
  Store(f, 9);
  f.Push({Value::Reg(9), Value::Undefined()});
  f.Op(swf::kActEquals2);
  f.If(prompt_next);
  f.Push({Value::Reg(9)});
  Store(f, 4);
  f.Push({Value::Reg(3), Value::Str("pickPrompt"), Value::Reg(8)});
  f.Op(swf::kActSetMember);
  f.Bind(prompt_next);
  f.Push({Value::Reg(7)});
  f.Op(swf::kActIncrement);
  Store(f, 7);
  f.Jump(prompts);
  f.Bind(names_done);

  // if (result != 0) return result
  f.Push({Value::Reg(4), Value::Int(0)});
  f.Op(swf::kActEquals2);
  f.If(after_prompts);
  f.Push({Value::Reg(4)});
  f.Op(swf::kActReturn);
  f.Bind(after_prompts);

  // List menu lines: for each open list menu, if a line is hit return A (hover
  // has selected it).
  for (const ListMenu& menu : kListMenus) {
    auto lines = f.NewLabel();
    auto line_next = f.NewLabel();
    auto menu_done = f.NewLabel();
    GetMember(f, 2, menu.showing);
    f.Op(swf::kActNot);
    f.If(menu_done);
    GetMember(f, 2, "overlays");
    f.Push({Value::Str(menu.clip)});
    f.Op(swf::kActGetMember);
    Store(f, 11);
    f.Push({Value::Reg(11), Value::Undefined()});
    f.Op(swf::kActEquals2);
    f.If(menu_done);
    GetMember(f, 2, menu.first);
    Store(f, 7);
    f.Bind(lines);
    f.Push({Value::Reg(7)});
    GetMember(f, 2, menu.last);
    f.Op(swf::kActGreater);
    f.If(menu_done);
    f.Push({Value::Reg(11), Value::Str("line"), Value::Reg(7)});
    f.Op(swf::kActAdd2);
    f.Op(swf::kActGetMember);
    HitTestCursor(f, 3);
    f.Op(swf::kActNot);
    f.If(line_next);
    f.Push({Value::Int(kPadA)});
    f.Op(swf::kActReturn);
    f.Bind(line_next);
    f.Push({Value::Reg(7)});
    f.Op(swf::kActIncrement);
    Store(f, 7);
    f.Jump(lines);
    f.Bind(menu_done);
  }

  // Slider: if (om.bankSubMenuShowing) and the cursor is on the bar (Slider).
  f.Bind(slider);  // (falls through from the list menus)
  GetMember(f, 2, "bankSubMenuShowing");
  f.Op(swf::kActNot);
  f.If(nothing);
  GetMember(f, 2, "overlays");
  f.Push({Value::Str("overlay_banksub")});
  f.Op(swf::kActGetMember);
  Store(f, 11);
  f.Push({Value::Reg(11), Value::Undefined()});
  f.Op(swf::kActEquals2);
  f.If(nothing);
  //   cursor.Slider(clip); if (!cursor.sliderOn) -> nothing
  f.Push({Value::Reg(11), Value::Int(1), Value::Reg(3), Value::Str("Slider")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActPop);
  GetMember(f, 3, "sliderOn");
  f.Op(swf::kActNot);
  f.If(nothing);
  f.Push({Value::Int(kPickSlider)});
  f.Op(swf::kActReturn);

  f.Bind(nothing);
  f.Push({Value::Int(0)});
  f.Op(swf::kActReturn);
}

// Fortune's Tower's table hints: _root[name + "button"] (its own big button
// sprite, not the icon sprite) beside _root[name + "ButtonText"] (the words, a
// clip holding the StatusText field), and what a click on each means. LS (adjust
// the bet) is left out: it has no single press, and the wheel already does it.
struct TowerHint {
  const char* name;
  int32_t value;
};
inline constexpr TowerHint kTowerHints[] = {
    {"A", kPadA}, {"B", kPadB}, {"X", kPadX}, {"Y", kPadY},
    {"LT", kPickLeftTrigger}, {"RT", kPickRightTrigger},
};

// Pushes whether the clip in `clip` is shown: clip._visible && !(clip._alpha < kHintMinAlpha).
// The games fade their hints with _alpha and leave _visible alone.
inline void PushHintShown(As2Writer& f, int clip) {
  auto done = f.NewLabel();
  GetMember(f, clip, "_visible");
  f.Op(swf::kActPushDuplicate);
  f.Op(swf::kActNot);
  f.If(done);  // hidden: leaves false
  f.Op(swf::kActPop);
  GetMember(f, clip, "_alpha");
  f.Push({Value::Int(kHintMinAlpha)});
  f.Op(swf::kActLess2);
  f.Op(swf::kActNot);
  f.Bind(done);
}

// recompCursor.OverWords(clip, field) -- r1 = _global, r2 = clip, r3 = field (a
// text field in clip), r4 = cursor, r5 = the point, r6 = the words' width,
// r7 = their alignment (0 left, 0.5 centre, 1 right), r8 = their left edge.
// Whether the pointer is over the words of the field, not the whole field: a
// hint's field is much wider than its word (Reported: with the field's box, the
// Odds hint took clicks over most of Place Bet beside it). The pointer's point
// (cursor.gx/gy) goes through clip.globalToLocal, as in Slider; the words take
// textWidth (+4, the field's gutters) at the field's scale, placed by the
// format's align (a localized string can set it).
inline void BuildOverWords(As2Writer& f) {
  auto no = f.NewLabel();
  auto not_centre = f.NewLabel();
  auto not_right = f.NewLabel();
  f.Push({Value::Reg(3), Value::Undefined()});
  f.Op(swf::kActEquals2);
  f.If(no);
  GetMember(f, 1, "recompCursor");
  Store(f, 4);
  // pt = {x: cursor.gx, y: cursor.gy}; clip.globalToLocal(pt)
  f.Push({Value::Str("x")});
  GetMember(f, 4, "gx");
  f.Push({Value::Str("y")});
  GetMember(f, 4, "gy");
  f.Push({Value::Int(2)});
  f.Op(swf::kActInitObject);
  Store(f, 5);
  f.Push({Value::Reg(5), Value::Int(1), Value::Reg(2), Value::Str("globalToLocal")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActPop);
  // w = (field.textWidth + 4) * field._xscale / 100
  GetMember(f, 3, "textWidth");
  f.Push({Value::Int(4)});
  f.Op(swf::kActAdd2);
  GetMember(f, 3, "_xscale");
  f.Op(swf::kActMultiply);
  f.Push({Value::Int(100)});
  f.Op(swf::kActDivide);
  Store(f, 6);
  // k = align "center" -> 0.5, "right" -> 1, else 0
  f.Push({Value::Int(0)});
  Store(f, 7);
  f.Push({Value::Int(0), Value::Reg(3), Value::Str("getTextFormat")});
  f.Op(swf::kActCallMethod);
  f.Push({Value::Str("align")});
  f.Op(swf::kActGetMember);
  Store(f, 8);
  f.Push({Value::Reg(8), Value::Str("center")});
  f.Op(swf::kActEquals2);
  f.Op(swf::kActNot);
  f.If(not_centre);
  f.Push({Value::Num(0.5)});
  Store(f, 7);
  f.Bind(not_centre);
  f.Push({Value::Reg(8), Value::Str("right")});
  f.Op(swf::kActEquals2);
  f.Op(swf::kActNot);
  f.If(not_right);
  f.Push({Value::Int(1)});
  Store(f, 7);
  f.Bind(not_right);
  // x0 = field._x + (field._width - w) * k
  GetMember(f, 3, "_x");
  GetMember(f, 3, "_width");
  f.Push({Value::Reg(6)});
  f.Op(swf::kActSubtract);
  f.Push({Value::Reg(7)});
  f.Op(swf::kActMultiply);
  f.Op(swf::kActAdd2);
  Store(f, 8);
  // inside x0 .. x0 + w and field._y .. field._y + field._height
  GetMember(f, 5, "x");
  f.Push({Value::Reg(8)});
  f.Op(swf::kActLess2);
  f.If(no);
  GetMember(f, 5, "x");
  f.Push({Value::Reg(8), Value::Reg(6)});
  f.Op(swf::kActAdd2);
  f.Op(swf::kActGreater);
  f.If(no);
  GetMember(f, 5, "y");
  GetMember(f, 3, "_y");
  f.Op(swf::kActLess2);
  f.If(no);
  GetMember(f, 5, "y");
  GetMember(f, 3, "_y");
  GetMember(f, 3, "_height");
  f.Op(swf::kActAdd2);
  f.Op(swf::kActGreater);
  f.If(no);
  f.Push({Value::Bool(true)});
  f.Op(swf::kActReturn);
  f.Bind(no);
  f.Push({Value::Bool(false)});
  f.Op(swf::kActReturn);
}

// Pushes cursor.OverWords(clip, clip[field]) for the cursor in `cursor` and the clip in `clip`.
inline void PushOverWords(As2Writer& f, int cursor, int clip, const char* field) {
  GetMember(f, clip, field);
  f.Push({Value::Reg(clip), Value::Int(2), Value::Reg(cursor), Value::Str("OverWords")});
  f.Op(swf::kActCallMethod);
}

// recompCursor.PickHint() -- r1 = _root, r2 = _global, r3 = cursor, r4 = n,
// r5 = a hint, r6 = its value, r7 = its words.
// What a left click at the cursor means on the table (no dialog open): the button
// of the hint under it (the row of prompts at the bottom: Spin, Payouts, Bank,
// Stats, ...), or 0 (the click stays A). Leaves cursor.pickHint = something with
// a `label` text field for the hover colour (as Pick's pickPrompt), or undefined.
//   - Keystone, Spinnerbox: _root["button" + n], n = 1..5 (the games' ShowLegend),
//     its icon _root["button" + n].button: frameBits[icon._currentframe];
//   - Fortune's Tower: kTowerHints (the icon or its words).
inline void BuildPickHint(As2Writer& f) {
  auto legends = f.NewLabel();
  auto legend_next = f.NewLabel();
  auto legends_done = f.NewLabel();
  auto found = f.NewLabel();

  GetMember(f, 2, "recompCursor");
  Store(f, 3);
  f.Push({Value::Reg(3), Value::Str("pickHint"), Value::Undefined()});
  f.Op(swf::kActSetMember);

  // for (n = 1; !(n > 5); n++)
  f.Push({Value::Int(1)});
  Store(f, 4);
  f.Bind(legends);
  f.Push({Value::Reg(4), Value::Int(5)});
  f.Op(swf::kActGreater);
  f.If(legends_done);
  f.Push({Value::Reg(1), Value::Str("button"), Value::Reg(4)});
  f.Op(swf::kActAdd2);
  f.Op(swf::kActGetMember);
  Store(f, 5);
  //   if (!shown(hint)) -> next
  PushHintShown(f, 5);
  f.Op(swf::kActNot);
  f.If(legend_next);
  //   value = cursor.frameBits[hint.button._currentframe]; if undefined -> next
  GetMember(f, 3, "frameBits");
  GetMember(f, 5, "button");
  f.Push({Value::Str("_currentframe")});
  f.Op(swf::kActGetMember);
  f.Op(swf::kActGetMember);
  Store(f, 6);
  f.Push({Value::Reg(6), Value::Undefined()});
  f.Op(swf::kActEquals2);
  f.If(legend_next);
  //   over its icon (hint.button, bounding box) or its words (hint.label, OverWords):
  //   found, with the hint itself for the hover colour
  auto legend_hit = f.NewLabel();
  GetMember(f, 5, "button");
  HitTestCursor(f, 3);
  f.If(legend_hit);
  PushOverWords(f, 3, 5, "label");
  f.Op(swf::kActNot);
  f.If(legend_next);
  f.Bind(legend_hit);
  f.Push({Value::Reg(3), Value::Str("pickHint"), Value::Reg(5)});
  f.Op(swf::kActSetMember);
  f.Jump(found);
  f.Bind(legend_next);
  f.Push({Value::Reg(4)});
  f.Op(swf::kActIncrement);
  Store(f, 4);
  f.Jump(legends);
  f.Bind(legends_done);

  for (const TowerHint& hint : kTowerHints) {
    auto next = f.NewLabel();
    auto hit = f.NewLabel();
    auto has_hover = f.NewLabel();
    // hint = _root[name + "button"]; if (!shown(hint)) -> next
    GetMember(f, 1, (std::string(hint.name) + "button").c_str());
    Store(f, 5);
    PushHintShown(f, 5);
    f.Op(swf::kActNot);
    f.If(next);
    // words = _root[name + "ButtonText"]; hit on the icon or the words
    GetMember(f, 1, (std::string(hint.name) + "ButtonText").c_str());
    Store(f, 7);
    f.Push({Value::Reg(5)});
    HitTestCursor(f, 3);
    f.If(hit);
    f.Push({Value::Reg(7), Value::Undefined()});
    f.Op(swf::kActEquals2);
    f.If(next);
    PushOverWords(f, 3, 7, "StatusText");
    f.Op(swf::kActNot);
    f.If(next);
    f.Bind(hit);
    // The hover colour goes on the words' field, through an object made once:
    // if (hint.recompHint == undefined) hint.recompHint = {label: words.StatusText}
    GetMember(f, 5, "recompHint");
    f.Push({Value::Undefined()});
    f.Op(swf::kActEquals2);
    f.Op(swf::kActNot);
    f.If(has_hover);
    f.Push({Value::Reg(5), Value::Str("recompHint"), Value::Str("label")});
    GetMember(f, 7, "StatusText");
    f.Push({Value::Int(1)});
    f.Op(swf::kActInitObject);
    f.Op(swf::kActSetMember);
    f.Bind(has_hover);
    f.Push({Value::Reg(3), Value::Str("pickHint")});
    GetMember(f, 5, "recompHint");
    f.Op(swf::kActSetMember);
    f.Push({Value::Int(hint.value)});
    Store(f, 6);
    f.Jump(found);
    f.Bind(next);
  }
  f.Push({Value::Int(0)});
  f.Op(swf::kActReturn);

  f.Bind(found);
  f.Push({Value::Reg(6)});
  f.Op(swf::kActReturn);
}

// recompCursor.ShowIcons(om, show) -- r1 = _global, r2 = om, r3 = show (false
// while the mouse is in use: kFlagWords), r4 = a name from the overlays,
// r5 = an overlay, r6 = n, r7 = a prompt's icon, r8 = the overlay is a list menu,
// r9 = the prompt, r10 = cursor, r11 = hide its B prompt too, r12 = a button bit,
// r13/r14 = the two prompts' word centres, r15 = a prompt.
// Sets every dialog prompt's icon (overlay.buttonN.button) visible or not, so
// with the mouse in use the prompts are plain clickable words. In the list menus
// (kListMenus) the A prompt ("Select") is hidden as a whole with the mouse, as is
// the B prompt where the list has its own way back (hide_back); a prompt left
// alone is moved to the middle of the pair (its original _x kept in recompX).
inline void BuildShowIcons(As2Writer& f) {
  auto names = f.NewLabel();
  auto names_done = f.NewLabel();
  auto prompts = f.NewLabel();
  auto next = f.NewLabel();
  auto icon_only = f.NewLabel();
  auto hide_prompt = f.NewLabel();
  auto post = f.NewLabel();
  GetMember(f, 1, "recompCursor");
  Store(f, 10);
  GetMember(f, 2, "overlays");
  f.Op(swf::kActEnumerate2);
  f.Bind(names);
  f.StoreRegister(4);
  f.Push({Value::Null()});
  f.Op(swf::kActEquals2);
  f.If(names_done);
  GetMember(f, 2, "overlays");
  f.Push({Value::Reg(4)});
  f.Op(swf::kActGetMember);
  Store(f, 5);
  // isList / hideBack from the overlay's name
  f.Push({Value::Bool(false)});
  Store(f, 8);
  f.Push({Value::Bool(false)});
  Store(f, 11);
  for (const ListMenu& menu : kListMenus) {
    auto other = f.NewLabel();
    f.Push({Value::Reg(4), Value::Str(menu.clip)});
    f.Op(swf::kActEquals2);
    f.Op(swf::kActNot);
    f.If(other);
    f.Push({Value::Bool(true)});
    Store(f, 8);
    f.Push({Value::Bool(menu.hide_back)});
    Store(f, 11);
    f.Bind(other);
  }
  f.Push({Value::Int(1)});
  Store(f, 6);
  f.Bind(prompts);
  f.Push({Value::Reg(6), Value::Int(5)});
  f.Op(swf::kActGreater);
  f.If(post);
  //   prompt = overlay["button" + n]; icon = prompt.button; if (icon == undefined) next
  f.Push({Value::Reg(5), Value::Str("button"), Value::Reg(6)});
  f.Op(swf::kActAdd2);
  f.Op(swf::kActGetMember);
  Store(f, 9);
  GetMember(f, 9, "button");
  Store(f, 7);
  f.Push({Value::Reg(7), Value::Undefined()});
  f.Op(swf::kActEquals2);
  f.If(next);
  //   in a list menu: bit = frameBits[icon._currentframe];
  //   if (bit == A || (hideBack && bit == B)) prompt._visible = show
  f.Push({Value::Reg(8)});
  f.Op(swf::kActNot);
  f.If(icon_only);
  GetMember(f, 10, "frameBits");
  GetMember(f, 7, "_currentframe");
  f.Op(swf::kActGetMember);
  Store(f, 12);
  f.Push({Value::Reg(12), Value::Int(kPadA)});
  f.Op(swf::kActEquals2);
  f.If(hide_prompt);
  f.Push({Value::Reg(11)});
  f.Op(swf::kActNot);
  f.If(icon_only);
  f.Push({Value::Reg(12), Value::Int(kPadB)});
  f.Op(swf::kActEquals2);
  f.Op(swf::kActNot);
  f.If(icon_only);
  f.Bind(hide_prompt);
  f.Push({Value::Reg(9), Value::Str("_visible"), Value::Reg(3)});
  f.Op(swf::kActSetMember);
  f.Bind(icon_only);
  //   if (icon._visible != show) icon._visible = show
  GetMember(f, 7, "_visible");
  f.Push({Value::Reg(3)});
  f.Op(swf::kActEquals2);
  f.If(next);
  f.Push({Value::Reg(7), Value::Str("_visible"), Value::Reg(3)});
  f.Op(swf::kActSetMember);
  f.Bind(next);
  f.Push({Value::Reg(6)});
  f.Op(swf::kActIncrement);
  Store(f, 6);
  f.Jump(prompts);

  // After a list menu's prompts: centre a lone prompt (button1/button2), or put
  // both back when the icons show.
  f.Bind(post);
  f.Push({Value::Reg(8)});
  f.Op(swf::kActNot);
  f.If(names);
  for (const char* name : {"button1", "button2"}) {
    auto known = f.NewLabel();
    GetMember(f, 5, name);
    Store(f, 15);
    f.Push({Value::Reg(15), Value::Undefined()});
    f.Op(swf::kActEquals2);
    f.If(names);
    GetMember(f, 15, "recompX");
    f.Push({Value::Undefined()});
    f.Op(swf::kActEquals2);
    f.Op(swf::kActNot);
    f.If(known);
    f.Push({Value::Reg(15), Value::Str("recompX")});
    GetMember(f, 15, "_x");
    f.Op(swf::kActSetMember);
    f.Bind(known);
  }
  auto centre = f.NewLabel();
  f.Push({Value::Reg(3)});
  f.Op(swf::kActNot);
  f.If(centre);
  //   show: both back where they were
  for (const char* name : {"button1", "button2"}) {
    GetMember(f, 5, name);
    f.Push({Value::Str("_x")});
    GetMember(f, 5, name);
    f.Push({Value::Str("recompX")});
    f.Op(swf::kActGetMember);
    f.Op(swf::kActSetMember);
  }
  f.Jump(names);
  f.Bind(centre);
  //   c = prompt.recompX + prompt.label._x + prompt.label.textWidth / 2
  for (auto [name, reg] : std::initializer_list<std::pair<const char*, int>>{{"button1", 13},
                                                                            {"button2", 14}}) {
    GetMember(f, 5, name);
    Store(f, 15);
    GetMember(f, 15, "recompX");
    GetMember(f, 15, "label");
    f.Push({Value::Str("_x")});
    f.Op(swf::kActGetMember);
    f.Op(swf::kActAdd2);
    GetMember(f, 15, "label");
    f.Push({Value::Str("textWidth")});
    f.Op(swf::kActGetMember);
    f.Push({Value::Int(2)});
    f.Op(swf::kActDivide);
    f.Op(swf::kActAdd2);
    Store(f, reg);
  }
  //   a prompt still visible while the other isn't moves by mid - its centre
  for (auto [name, other, own] : std::initializer_list<std::tuple<const char*, const char*, int>>{
           {"button1", "button2", 13}, {"button2", "button1", 14}}) {
    auto skip = f.NewLabel();
    GetMember(f, 5, name);
    f.Push({Value::Str("_visible")});
    f.Op(swf::kActGetMember);
    f.Op(swf::kActNot);
    f.If(skip);
    GetMember(f, 5, other);
    f.Push({Value::Str("_visible")});
    f.Op(swf::kActGetMember);
    f.If(skip);
    GetMember(f, 5, name);
    f.Push({Value::Str("_x")});
    GetMember(f, 5, name);
    f.Push({Value::Str("recompX")});
    f.Op(swf::kActGetMember);
    f.Push({Value::Reg(13), Value::Reg(14)});
    f.Op(swf::kActAdd2);
    f.Push({Value::Int(2)});
    f.Op(swf::kActDivide);
    f.Op(swf::kActAdd2);
    f.Push({Value::Reg(own)});
    f.Op(swf::kActSubtract);
    f.Op(swf::kActSetMember);
    f.Bind(skip);
  }
  f.Jump(names);
  f.Bind(names_done);
}

// PubGame.SetPadValue(index, lt, rt, lx, ly, rx, ry, buttons) -- r1 = this (the
// pub game), r2 = _global, r3..r10 = the parameters, r11 = cursor, r12 = the
// OverlayManager, r13 = the mouse's A is held, r14 = a picked value / icon.
// The host calls this every frame with the pad. While a dialog is open
// (om.AbsorbedInput()), the press of the mouse's A is routed by recompCursor.Pick:
// a prompt's button, A on a bank line, the slider (no button; the drag is done
// in BankingSubMenu) or nothing; the choice holds until the button is released.
// On the table, a press on one of the hints at the bottom (recompCursor.PickHint)
// is that hint's button; anywhere else the mouse's A stays A. A trigger's pick
// (kPickLeftTrigger / kPickRightTrigger) pulls that trigger instead of a button.
// Also colours the prompt or hint under the pointer.
inline void BuildSetPadValue(As2Writer& f) {
  auto up = f.NewLabel();
  auto held = f.NewLabel();
  auto apply = f.NewLabel();
  auto hover = f.NewLabel();
  auto no_slider = f.NewLabel();
  auto table = f.NewLabel();
  auto set_hot = f.NewLabel();
  auto same = f.NewLabel();
  auto no_old = f.NewLabel();
  auto no_new = f.NewLabel();
  auto call = f.NewLabel();

  GetMember(f, 2, "recompCursor");
  Store(f, 11);
  GetMember(f, 1, "overlayManager");
  Store(f, 12);
  f.Push({Value::Reg(12), Value::Undefined()});
  f.Op(swf::kActEquals2);
  f.If(call);
  PushFlag(f, 11, kFlagMouseA);
  Store(f, 13);
  f.Push({Value::Reg(13)});
  f.Op(swf::kActNot);
  f.If(up);
  // Held: on the press edge, decide what it means.
  GetMember(f, 11, "leftWas");
  f.If(held);
  f.Push({Value::Reg(11), Value::Str("leftTarget"), Value::Int(-1)});
  f.Op(swf::kActSetMember);
  f.Push({Value::Int(0), Value::Reg(12), Value::Str("AbsorbedInput")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActNot);
  f.If(table);
  f.Push({Value::Reg(12), Value::Int(1), Value::Reg(11), Value::Str("Pick")});
  f.Op(swf::kActCallMethod);
  Store(f, 14);
  f.Push({Value::Reg(14), Value::Int(kPickSlider)});
  f.Op(swf::kActEquals2);
  f.Op(swf::kActNot);
  f.If(no_slider);
  f.Push({Value::Reg(11), Value::Str("sliderDrag"), Value::Bool(true)});
  f.Op(swf::kActSetMember);
  f.Push({Value::Int(0)});
  Store(f, 14);
  f.Bind(no_slider);
  f.Push({Value::Reg(11), Value::Str("leftTarget"), Value::Reg(14)});
  f.Op(swf::kActSetMember);
  f.Jump(held);
  // On the table: a hint's button (PickHint), else the click stays A (leftTarget -1).
  f.Bind(table);
  f.Push({Value::Int(0), Value::Reg(11), Value::Str("PickHint")});
  f.Op(swf::kActCallMethod);
  Store(f, 14);
  f.Push({Value::Reg(14), Value::Int(0)});
  f.Op(swf::kActEquals2);
  f.If(held);
  f.Push({Value::Reg(11), Value::Str("leftTarget"), Value::Reg(14)});
  f.Op(swf::kActSetMember);
  f.Jump(held);
  // Up: forget the press.
  f.Bind(up);
  f.Push({Value::Reg(11), Value::Str("leftTarget"), Value::Int(-1)});
  f.Op(swf::kActSetMember);
  f.Push({Value::Reg(11), Value::Str("sliderDrag"), Value::Bool(false)});
  f.Op(swf::kActSetMember);
  f.Bind(held);
  f.Push({Value::Reg(11), Value::Str("leftWas"), Value::Reg(13)});
  f.Op(swf::kActSetMember);
  // if (held && !(leftTarget < 0)): buttons = buttons - (buttons & A), then a
  // trigger pick pulls that trigger (lt or rt = kTriggerPulled), any other pick
  // is OR-ed into buttons.
  f.Push({Value::Reg(13)});
  f.Op(swf::kActNot);
  f.If(hover);
  GetMember(f, 11, "leftTarget");
  f.Push({Value::Int(0)});
  f.Op(swf::kActLess2);
  f.If(hover);
  f.Bind(apply);
  f.Push({Value::Reg(10), Value::Reg(10), Value::Int(kPadA)});
  f.Op(swf::kActBitAnd);
  f.Op(swf::kActSubtract);
  Store(f, 10);
  GetMember(f, 11, "leftTarget");
  Store(f, 14);
  for (auto [pick, trigger_reg] : {std::pair<int32_t, int>{kPickLeftTrigger, 4},
                                   std::pair<int32_t, int>{kPickRightTrigger, 5}}) {
    auto other = f.NewLabel();
    f.Push({Value::Reg(14), Value::Int(pick)});
    f.Op(swf::kActEquals2);
    f.Op(swf::kActNot);
    f.If(other);
    f.Push({Value::Int(kTriggerPulled)});
    Store(f, trigger_reg);
    f.Jump(hover);
    f.Bind(other);
  }
  f.Push({Value::Reg(10), Value::Reg(14)});
  f.Op(swf::kActBitOr);
  Store(f, 10);

  // Words: while a dialog is open, its prompts' icons show unless the mouse is in
  // use (kFlagWords): cursor.ShowIcons(om, !words).
  f.Bind(hover);
  auto no_dialog = f.NewLabel();
  f.Push({Value::Int(0), Value::Reg(12), Value::Str("AbsorbedInput")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActNot);
  f.If(no_dialog);
  PushFlag(f, 11, kFlagWords);
  f.Op(swf::kActNot);
  f.Push({Value::Reg(12), Value::Int(2), Value::Reg(11), Value::Str("ShowIcons")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActPop);
  f.Bind(no_dialog);

  // Hover: the word of the prompt under the pointer (a dialog's prompt, or on the
  // table a hint from PickHint) takes the dialogs' title red; the old one gets its
  // colour back. Colour only, so nothing moves (a scaled prompt grew from its left edge).
  auto table_hover = f.NewLabel();
  f.Push({Value::Undefined()});
  Store(f, 14);
  PushFlag(f, 11, kFlagPointer);
  f.Op(swf::kActNot);
  f.If(set_hot);
  f.Push({Value::Int(0), Value::Reg(12), Value::Str("AbsorbedInput")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActNot);
  f.If(table_hover);
  f.Push({Value::Reg(12), Value::Int(1), Value::Reg(11), Value::Str("Pick")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActPop);
  GetMember(f, 11, "pickPrompt");
  Store(f, 14);
  f.Jump(set_hot);
  f.Bind(table_hover);
  f.Push({Value::Int(0), Value::Reg(11), Value::Str("PickHint")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActPop);
  GetMember(f, 11, "pickHint");
  Store(f, 14);
  f.Bind(set_hot);
  // if (prompt != cursor.hot): give the old label its colour back, colour the new one.
  f.Push({Value::Reg(14)});
  GetMember(f, 11, "hot");
  f.Op(swf::kActEquals2);
  f.If(same);
  GetMember(f, 11, "hot");
  f.Push({Value::Undefined()});
  f.Op(swf::kActEquals2);
  f.If(no_old);
  GetMember(f, 11, "hot");
  f.Push({Value::Str("label")});
  f.Op(swf::kActGetMember);
  f.Push({Value::Str("textColor")});
  GetMember(f, 11, "hotColor");
  f.Op(swf::kActSetMember);
  f.Bind(no_old);
  f.Push({Value::Reg(11), Value::Str("hot"), Value::Reg(14)});
  f.Op(swf::kActSetMember);
  f.Push({Value::Reg(14), Value::Undefined()});
  f.Op(swf::kActEquals2);
  f.If(no_new);
  f.Push({Value::Reg(11), Value::Str("hotColor")});
  GetMember(f, 14, "label");
  f.Push({Value::Str("textColor")});
  f.Op(swf::kActGetMember);
  f.Op(swf::kActSetMember);
  GetMember(f, 14, "label");
  f.Push({Value::Str("textColor"), Value::Int(kPromptHoverColor)});
  f.Op(swf::kActSetMember);
  f.Bind(no_new);
  f.Bind(same);

  // return this.recompSetPadValue(index, lt, rt, lx, ly, rx, ry, buttons)
  f.Bind(call);
  f.Push({Value::Reg(10), Value::Reg(9), Value::Reg(8), Value::Reg(7), Value::Reg(6), Value::Reg(5),
          Value::Reg(4), Value::Reg(3), Value::Int(8), Value::Reg(1), Value::Str("recompSetPadValue")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActReturn);
}

// OverlayManager.BankingSubMenu(ticks, pad, depth) -- r1 = this, r2 = _global,
// r3..r5 = the parameters, r6 = cursor, r7 = the menu clip, r8 = max,
// r9 = the amount, r10 = a point, r11 = thumb0._x, r12 = thumb1._x, r13 = the
// wheel's direction, r14 = the step. Before the original (which places the
// thumb from bankSliderDelta and reads the keys): while a press that began on
// the bar is held, the amount follows the cursor along the bar; each wheel
// notch (the right stick, unused here) steps it by max/20.
inline void BuildBankingSubMenu(As2Writer& f) {
  auto call = f.NewLabel();
  auto wheel = f.NewLabel();
  auto not_up = f.NewLabel();
  auto dir_done = f.NewLabel();
  auto no_step = f.NewLabel();
  auto clamp_hi = f.NewLabel();
  auto clamped = f.NewLabel();
  auto unchanged = f.NewLabel();

  GetMember(f, 2, "recompCursor");
  Store(f, 6);
  PushFlag(f, 6, kFlagCursor);
  f.Op(swf::kActNot);
  f.If(call);
  GetMember(f, 1, "bankInputEnabled");
  f.Op(swf::kActNot);
  f.If(call);
  GetMember(f, 1, "overlays");
  f.Push({Value::Str("overlay_banksub")});
  f.Op(swf::kActGetMember);
  Store(f, 7);
  f.Push({Value::Reg(7), Value::Undefined()});
  f.Op(swf::kActEquals2);
  f.If(call);
  GetMember(f, 1, "bankSliderMax");
  Store(f, 8);
  GetMember(f, 1, "bankSliderDelta");
  Store(f, 9);

  // Drag: if (cursor.sliderDrag && held)
  //   amount = Math.round(cursor.Slider(clip) * max)
  GetMember(f, 6, "sliderDrag");
  f.Op(swf::kActNot);
  f.If(wheel);
  PushFlag(f, 6, kFlagMouseA);
  f.Op(swf::kActNot);
  f.If(wheel);
  f.Push({Value::Reg(7), Value::Int(1), Value::Reg(6), Value::Str("Slider")});
  f.Op(swf::kActCallMethod);
  f.Push({Value::Reg(8)});
  f.Op(swf::kActMultiply);
  f.Push({Value::Int(1), Value::Str("Math")});
  f.Op(swf::kActGetVariable);
  f.Push({Value::Str("round")});
  f.Op(swf::kActCallMethod);
  Store(f, 9);

  // Wheel: dir = RightThumbUp ? 1 : RightThumbDown ? -1 : 0; a step on each new push.
  f.Bind(wheel);
  f.Push({Value::Int(0)});
  Store(f, 13);
  f.Push({Value::Int(0), Value::Reg(4), Value::Str("__get__RightThumbUp")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActNot);
  f.If(not_up);
  f.Push({Value::Int(1)});
  Store(f, 13);
  f.Jump(dir_done);
  f.Bind(not_up);
  f.Push({Value::Int(0), Value::Reg(4), Value::Str("__get__RightThumbDown")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActNot);
  f.If(dir_done);
  f.Push({Value::Int(-1)});
  Store(f, 13);
  f.Bind(dir_done);
  //   if (dir != 0 && dir != cursor.wheelDir) amount += dir * max(1, ceil(max / 20))
  f.Push({Value::Reg(13), Value::Int(0)});
  f.Op(swf::kActEquals2);
  f.If(no_step);
  f.Push({Value::Reg(13)});
  GetMember(f, 6, "wheelDir");
  f.Op(swf::kActEquals2);
  f.If(no_step);
  f.Push({Value::Reg(8), Value::Int(kSliderWheelSteps)});
  f.Op(swf::kActDivide);
  f.Push({Value::Int(1), Value::Str("Math")});
  f.Op(swf::kActGetVariable);
  f.Push({Value::Str("ceil")});
  f.Op(swf::kActCallMethod);
  f.Push({Value::Int(1), Value::Int(2), Value::Str("Math")});
  f.Op(swf::kActGetVariable);
  f.Push({Value::Str("max")});
  f.Op(swf::kActCallMethod);
  f.Push({Value::Reg(13)});
  f.Op(swf::kActMultiply);
  f.Push({Value::Reg(9)});
  f.Op(swf::kActAdd2);
  Store(f, 9);
  f.Push({Value::Str("G_sliderUp"), Value::Int(1), Value::Str("Audio")});
  f.Op(swf::kActGetVariable);
  f.Push({Value::Str("PlaySound")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActPop);
  f.Bind(no_step);
  f.Push({Value::Reg(6), Value::Str("wheelDir"), Value::Reg(13)});
  f.Op(swf::kActSetMember);

  // Clamp to 0..max and store if it changed.
  f.Push({Value::Reg(9), Value::Int(0)});
  f.Op(swf::kActLess2);
  f.Op(swf::kActNot);
  f.If(clamp_hi);
  f.Push({Value::Int(0)});
  Store(f, 9);
  f.Bind(clamp_hi);
  f.Push({Value::Reg(9), Value::Reg(8)});
  f.Op(swf::kActGreater);
  f.Op(swf::kActNot);
  f.If(clamped);
  f.Push({Value::Reg(8)});
  Store(f, 9);
  f.Bind(clamped);
  f.Push({Value::Reg(9)});
  GetMember(f, 1, "bankSliderDelta");
  f.Op(swf::kActEquals2);
  f.If(unchanged);
  f.Push({Value::Reg(1), Value::Str("bankSliderDelta"), Value::Reg(9)});
  f.Op(swf::kActSetMember);
  f.Bind(unchanged);

  // return this.recompBankingSubMenu(ticks, pad, depth)
  f.Bind(call);
  f.Push({Value::Reg(5), Value::Reg(4), Value::Reg(3), Value::Int(3), Value::Reg(1),
          Value::Str("recompBankingSubMenu")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActReturn);
}

// Fortune's Tower: the newest fade on a clip wins. The movie's Fade actions
// (_global.Fade, a pool in Fade.Preallocated) each blend a clip's _alpha from what
// it is when they start to their own target, until their own time is up, and the
// game's CallbackManager runs every unfinished one each tick. Nothing stops an
// older fade on the same clip, so a long fade-in still running when a short
// fade-out starts puts the clip back once the fade-out is done. That is what
// leaves the left stick's "Adjust Bet" (LSButtonText) over B's "Take Offer" in the
// same place: the table's 1 s fade-in (PostGameViewInit) is frozen while the first
// menu is open (GameLoop doesn't tick the actions under a dialog), and the deal's
// 0.5 s fade-out ends before it.
//
// Fade.Init(thingToFade, finalAlpha, duration, group) -- r1 = this, r2 = _global,
// r3..r6 = the parameters, r7 = _global.Fade. Numbers each fade in the order it is
// made (Fade.recompSeq), and clears recompRetired (the pool reuses objects).
inline void BuildFadeInit(As2Writer& f) {
  // this.recompInit(thingToFade, finalAlpha, duration, group);
  f.Push({Value::Reg(6), Value::Reg(5), Value::Reg(4), Value::Reg(3), Value::Int(4), Value::Reg(1),
          Value::Str("recompInit")});
  f.Op(swf::kActCallMethod);
  f.Op(swf::kActPop);
  f.Push({Value::Reg(2), Value::Str("Fade")});
  f.Op(swf::kActGetMember);
  f.StoreRegister(7);
  f.Op(swf::kActPop);
  // Fade.recompSeq = Fade.recompSeq + 1; this.recompSeq = Fade.recompSeq;
  f.Push({Value::Reg(7), Value::Str("recompSeq"), Value::Reg(7), Value::Str("recompSeq")});
  f.Op(swf::kActGetMember);
  f.Op(swf::kActIncrement);
  f.Op(swf::kActSetMember);
  f.Push({Value::Reg(1), Value::Str("recompSeq"), Value::Reg(7), Value::Str("recompSeq")});
  f.Op(swf::kActGetMember);
  f.Op(swf::kActSetMember);
  f.Push({Value::Reg(1), Value::Str("recompRetired"), Value::Bool(false)});
  f.Op(swf::kActSetMember);
}

// Fade's IncrementTime(ticks) (Action's, which Fade.Run calls first each tick and
// which says whether the fade runs this tick) -- r1 = this, r2 = _global,
// r3 = ticks, r4 = the pool, r5 = index, r6 = a fade, r7 = the clip.
//   - a retired fade ends now and leaves the clip as it is: Run then sets _alpha
//     to StartAlpha + PercentDone * (FinalAlpha - StartAlpha), both the clip's own
//     _alpha, and drops it, which also ends any wait on it (BlockOn);
//   - when a fade starts (the original says it runs, and StartAlpha, which Run
//     sets on the first run, is still null), every older fade on the same clip
//     still in use is retired. Fades queued behind one another on a clip (Out
//     then In in SetButtonText's group) start one after the other, so they are
//     never cut short.
inline void BuildFadeIncrementTime(As2Writer& f) {
  auto live = f.NewLabel();
  auto started = f.NewLabel();
  auto loop = f.NewLabel();
  auto next = f.NewLabel();
  auto done = f.NewLabel();
  // if (this.recompRetired) { ... return true; }
  f.Push({Value::Reg(1), Value::Str("recompRetired")});
  f.Op(swf::kActGetMember);
  f.Op(swf::kActNot);
  f.If(live);
  f.Push({Value::Reg(1), Value::Str("callbackData")});
  f.Op(swf::kActGetMember);
  f.StoreRegister(7);
  f.Op(swf::kActPop);
  for (const char* field : {"StartAlpha", "FinalAlpha"}) {
    f.Push({Value::Reg(1), Value::Str(field), Value::Reg(7), Value::Str("_alpha")});
    f.Op(swf::kActGetMember);
    f.Op(swf::kActSetMember);
  }
  f.Push({Value::Reg(1), Value::Str("PercentDone"), Value::Int(1)});
  f.Op(swf::kActSetMember);
  f.Push({Value::Bool(true)});
  f.Op(swf::kActReturn);
  // if (!this.recompIncrementTime(ticks)) return false;
  f.Bind(live);
  f.Push({Value::Reg(3), Value::Int(1), Value::Reg(1), Value::Str("recompIncrementTime")});
  f.Op(swf::kActCallMethod);
  f.If(started);
  f.Push({Value::Bool(false)});
  f.Op(swf::kActReturn);
  // if (this.StartAlpha != null) return true;   (it started on an earlier tick)
  f.Bind(started);
  f.Push({Value::Reg(1), Value::Str("StartAlpha")});
  f.Op(swf::kActGetMember);
  f.Push({Value::Null()});
  f.Op(swf::kActEquals2);
  f.Op(swf::kActNot);
  f.If(done);
  // pool = _global.Fade.Preallocated; for (i = 0; i < pool.length; i++)
  f.Push({Value::Reg(2), Value::Str("Fade")});
  f.Op(swf::kActGetMember);
  f.Push({Value::Str("Preallocated")});
  f.Op(swf::kActGetMember);
  f.StoreRegister(4);
  f.Op(swf::kActPop);
  f.Push({Value::Int(0)});
  f.StoreRegister(5);
  f.Op(swf::kActPop);
  f.Bind(loop);
  f.Push({Value::Reg(5), Value::Reg(4), Value::Str("length")});
  f.Op(swf::kActGetMember);
  f.Op(swf::kActLess2);
  f.Op(swf::kActNot);
  f.If(done);
  f.Push({Value::Reg(4), Value::Reg(5)});
  f.Op(swf::kActGetMember);
  f.StoreRegister(6);
  f.Op(swf::kActPop);
  //   if (fade == this || !fade.InUse || fade.callbackData != this.callbackData
  //       || !(fade.recompSeq < this.recompSeq)) continue;
  f.Push({Value::Reg(6), Value::Reg(1)});
  f.Op(swf::kActEquals2);
  f.If(next);
  f.Push({Value::Reg(6), Value::Str("InUse")});
  f.Op(swf::kActGetMember);
  f.Op(swf::kActNot);
  f.If(next);
  f.Push({Value::Reg(6), Value::Str("callbackData")});
  f.Op(swf::kActGetMember);
  f.Push({Value::Reg(1), Value::Str("callbackData")});
  f.Op(swf::kActGetMember);
  f.Op(swf::kActEquals2);
  f.Op(swf::kActNot);
  f.If(next);
  f.Push({Value::Reg(6), Value::Str("recompSeq")});
  f.Op(swf::kActGetMember);
  f.Push({Value::Reg(1), Value::Str("recompSeq")});
  f.Op(swf::kActGetMember);
  f.Op(swf::kActLess2);
  f.Op(swf::kActNot);
  f.If(next);
  //   fade.recompRetired = true;
  f.Push({Value::Reg(6), Value::Str("recompRetired"), Value::Bool(true)});
  f.Op(swf::kActSetMember);
  f.Bind(next);
  f.Push({Value::Reg(5)});
  f.Op(swf::kActIncrement);
  f.StoreRegister(5);
  f.Op(swf::kActPop);
  f.Jump(loop);
  f.Bind(done);
  f.Push({Value::Bool(true)});
  f.Op(swf::kActReturn);
}

}  // namespace detail

// The frame-1 script (see the top of this file), as bytecode without ActionEnd.
// `icon_frames` is the icon sprite's label -> frame map (IconPlan::frames): with
// it, a dialog's prompts are clickable (recompCursor.frameBits).
inline std::vector<uint8_t> BuildCursorScript(const std::map<std::string, int>& icon_frames = {}) {
  using namespace swf;
  As2Writer w;
  // _global.recompCursor = {};
  w.Push({Value::Str("_global")});
  w.Op(kActGetVariable);
  w.Push({Value::Str("recompCursor"), Value::Int(0)});
  w.Op(kActInitObject);
  w.Op(kActSetMember);
  // _global.recompCursor.Update = function(...) {...};
  w.Push({Value::Str("_global")});
  w.Op(kActGetVariable);
  w.Push({Value::Str("recompCursor")});
  w.Op(kActGetMember);
  w.Push({Value::Str("Update")});
  {
    As2Writer f;
    detail::BuildUpdate(f);
    w.DefineFunction2("", 16,
                      kPreloadRoot | kPreloadGlobal | kSuppressThis | kSuppressArguments | kSuppressSuper,
                      {{3, "x"}, {4, "y"}, {5, "sx"}, {6, "sy"}, {7, "ox"}, {8, "oy"}, {9, "flags"}}, f);
  }
  w.Op(kActSetMember);
  // recompCursor = _global.recompCursor;  (on _root, for the host's Invoke path)
  w.Push({Value::Str("recompCursor"), Value::Str("_global")});
  w.Op(kActGetVariable);
  w.Push({Value::Str("recompCursor")});
  w.Op(kActGetMember);
  w.Op(kActSetVariable);

  // recompCursor.frameBits = {<frame of "a">: A, ...}
  w.Push({Value::Str("_global")});
  w.Op(kActGetVariable);
  w.Push({Value::Str("recompCursor")});
  w.Op(kActGetMember);
  w.Push({Value::Str("frameBits"), Value::Int(0)});
  w.Op(kActInitObject);
  w.Op(kActSetMember);
  for (auto [label, bit] : std::initializer_list<std::pair<const char*, int32_t>>{
           {"a", kPadA}, {"b", kPadB}, {"x", kPadX}, {"y", kPadY},
           {"lt", kPickLeftTrigger}, {"rt", kPickRightTrigger}}) {
    const auto it = icon_frames.find(label);
    if (it == icon_frames.end()) continue;
    w.Push({Value::Str("_global")});
    w.Op(kActGetVariable);
    w.Push({Value::Str("recompCursor")});
    w.Op(kActGetMember);
    w.Push({Value::Str("frameBits")});
    w.Op(kActGetMember);
    w.Push({Value::Int(it->second), Value::Int(bit)});
    w.Op(kActSetMember);
  }
  // recompCursor.Pick = function(om) {...};
  w.Push({Value::Str("_global")});
  w.Op(kActGetVariable);
  w.Push({Value::Str("recompCursor")});
  w.Op(kActGetMember);
  w.Push({Value::Str("Pick")});
  {
    As2Writer f;
    detail::BuildPick(f);
    w.DefineFunction2("", 12, kPreloadGlobal | kSuppressThis | kSuppressArguments | kSuppressSuper,
                      {{2, "om"}}, f);
  }
  w.Op(kActSetMember);
  // recompCursor.PickHint = function() {...};
  w.Push({Value::Str("_global")});
  w.Op(kActGetVariable);
  w.Push({Value::Str("recompCursor")});
  w.Op(kActGetMember);
  w.Push({Value::Str("PickHint")});
  {
    As2Writer f;
    detail::BuildPickHint(f);
    w.DefineFunction2("", 8,
                      kPreloadRoot | kPreloadGlobal | kSuppressThis | kSuppressArguments | kSuppressSuper,
                      {}, f);
  }
  w.Op(kActSetMember);
  // recompCursor.OverWords = function(clip, field) {...};
  w.Push({Value::Str("_global")});
  w.Op(kActGetVariable);
  w.Push({Value::Str("recompCursor")});
  w.Op(kActGetMember);
  w.Push({Value::Str("OverWords")});
  {
    As2Writer f;
    detail::BuildOverWords(f);
    w.DefineFunction2("", 9, kPreloadGlobal | kSuppressThis | kSuppressArguments | kSuppressSuper,
                      {{2, "clip"}, {3, "field"}}, f);
  }
  w.Op(kActSetMember);
  // recompCursor.ShowIcons = function(om, show) {...};
  w.Push({Value::Str("_global")});
  w.Op(kActGetVariable);
  w.Push({Value::Str("recompCursor")});
  w.Op(kActGetMember);
  w.Push({Value::Str("ShowIcons")});
  {
    As2Writer f;
    detail::BuildShowIcons(f);
    w.DefineFunction2("", 16, kPreloadGlobal | kSuppressThis | kSuppressArguments | kSuppressSuper,
                      {{2, "om"}, {3, "show"}}, f);
  }
  w.Op(kActSetMember);
  // recompCursor.Slider = function(clip) {...};
  w.Push({Value::Str("_global")});
  w.Op(kActGetVariable);
  w.Push({Value::Str("recompCursor")});
  w.Op(kActGetMember);
  w.Push({Value::Str("Slider")});
  {
    As2Writer f;
    detail::BuildSlider(f);
    w.DefineFunction2("", 12, kPreloadGlobal | kSuppressThis | kSuppressArguments | kSuppressSuper,
                      {{2, "clip"}}, f);
  }
  w.Op(kActSetMember);
  // recompCursor.Calibrate = function() {...};
  w.Push({Value::Str("_global")});
  w.Op(kActGetVariable);
  w.Push({Value::Str("recompCursor")});
  w.Op(kActGetMember);
  w.Push({Value::Str("Calibrate")});
  {
    As2Writer f;
    detail::BuildCalibrate(f);
    w.DefineFunction2("", 14,
                      kPreloadRoot | kPreloadGlobal | kSuppressThis | kSuppressArguments | kSuppressSuper,
                      {}, f);
  }
  w.Op(kActSetMember);
  // recompCursor.Reach = function(game) {...};
  w.Push({Value::Str("_global")});
  w.Op(kActGetVariable);
  w.Push({Value::Str("recompCursor")});
  w.Op(kActGetMember);
  w.Push({Value::Str("Reach")});
  {
    As2Writer f;
    detail::BuildReach(f);
    w.DefineFunction2("", 8, kSuppressThis | kSuppressArguments | kSuppressSuper, {{1, "game"}}, f);
  }
  w.Op(kActSetMember);

  // Keystone only: wrap Navigate.
  detail::WrapMethod(w, "Keystone", "Navigate", 12,
                     kPreloadThis | kPreloadRoot | kPreloadGlobal | kSuppressArguments | kSuppressSuper,
                     {{4, "pad"}, {5, "ticks"}, {6, "group"}}, detail::BuildNavigate);
  // All three games (OverlayManager is shared by them): the list menus' hover.
  detail::WrapMethod(w, "OverlayManager", "SelectBankingOption", 7,
                     kPreloadThis | kSuppressArguments | kSuppressSuper,
                     {{2, "select"}, {3, "option"}, {4, "enabled"}, {5, "time"}, {6, "clip"}},
                     detail::BuildSelectBankingOption);
  for (const detail::ListMenu& menu : detail::kListMenus) {
    detail::WrapMethod(w, "OverlayManager", menu.method, 13,
                       kPreloadThis | kPreloadGlobal | kSuppressArguments | kSuppressSuper,
                       {{3, "ticks"}, {4, "pad"}, {5, "depth"}},
                       [&menu](As2Writer& f) { detail::BuildListMenu(f, menu); });
  }
  detail::WrapMethod(w, "OverlayManager", "BankingSubMenu", 15,
                     kPreloadThis | kPreloadGlobal | kSuppressArguments | kSuppressSuper,
                     {{3, "ticks"}, {4, "pad"}, {5, "depth"}}, detail::BuildBankingSubMenu);
  // All three games: route the mouse's A in dialogs (the pad goes through here).
  detail::WrapMethod(w, "PubGame", "SetPadValue", 15,
                     kPreloadThis | kPreloadGlobal | kSuppressArguments | kSuppressSuper,
                     {{3, "index"}, {4, "leftTrigger"}, {5, "rightTrigger"}, {6, "thumbLX"},
                      {7, "thumbLY"}, {8, "thumbRX"}, {9, "thumbRY"}, {10, "buttons"}},
                     detail::BuildSetPadValue);
  // Fortune's Tower only (Spinnerbox's Fade is other code, Keystone has none): the
  // newest fade on a clip wins (BuildFadeIncrementTime).
  {
    auto not_tower = w.NewLabel();
    w.Push({Value::Str("_global")});
    w.Op(kActGetVariable);
    w.Push({Value::Str("WizardsTower")});
    w.Op(kActGetMember);
    w.Push({Value::Undefined()});
    w.Op(kActEquals2);
    w.If(not_tower);
    // _global.Fade.recompSeq = 0;
    w.Push({Value::Str("_global")});
    w.Op(kActGetVariable);
    w.Push({Value::Str("Fade")});
    w.Op(kActGetMember);
    w.Push({Value::Str("recompSeq"), Value::Int(0)});
    w.Op(kActSetMember);
    constexpr uint16_t kFadeFlags = kPreloadThis | kPreloadGlobal | kSuppressArguments | kSuppressSuper;
    detail::WrapMethod(w, "Fade", "Init", 8, kFadeFlags,
                       {{3, "thingToFade"}, {4, "finalAlpha"}, {5, "duration"}, {6, "group"}},
                       detail::BuildFadeInit);
    detail::WrapMethod(w, "Fade", "IncrementTime", 8, kFadeFlags, {{3, "ticks"}},
                       detail::BuildFadeIncrementTime);
    w.Bind(not_tower);
  }
  return w.Finish();
}

// Adds the script to frame 1. False if the movie has no ShowFrame.
inline bool AddCursorScript(Movie& movie, const std::map<std::string, int>& icon_frames = {}) {
  return movie.InsertIntoFirstFrame(swf::DoActionTag(BuildCursorScript(icon_frames)));
}

// The pointer's size on the stage (pixels; the stage is 1300 high).
inline constexpr int kPointerStagePx = 48;

// Adds the pointer to frame 1: a bitmap (`rgba`, size x size straight RGBA, from
// RenderPointerRgba), a shape filled with it whose tip is at (0, 0), a sprite
// holding the shape, and an export of the sprite as kPointerExport. Call before
// AddCursorScript. False if the picture is the wrong size or there is no frame 1.
inline bool AddPointer(Movie& movie, const std::vector<uint8_t>& rgba, int size) {
  if (size <= 0 || rgba.size() != static_cast<size_t>(size) * size * 4) return false;
  const int max_id = movie.MaxCharacterId();
  if (max_id + 3 >= 0xFFFF) return false;
  const auto bitmap = static_cast<uint16_t>(max_id + 1);
  const auto shape = static_cast<uint16_t>(max_id + 2);
  const auto sprite = static_cast<uint16_t>(max_id + 3);
  const int32_t side = kPointerStagePx * 20;  // twips
  const auto tip = static_cast<int32_t>(std::lround(kPointerTip * side));
  const Rect area{-tip, side - tip, -tip, side - tip};
  for (swf::Tag tag : {swf::BitmapTag(bitmap, size, size, rgba),
                       swf::BitmapRectShape(shape, bitmap, size, size, area),
                       swf::SpriteOf(sprite, shape), swf::ExportTag(sprite, kPointerExport)}) {
    if (!movie.InsertIntoFirstFrame(std::move(tag))) return false;
  }
  return true;
}

// ---------------------------------------------------------------------------
// Window -> stage mapping and the 16:9 fit
// ---------------------------------------------------------------------------

// What the host sends to Update each frame.
struct FrameView {
  double x = 0, y = 0;          // cursor, stage coordinates (twips / 20 = pixels)
  double sx = 100, sy = 100;    // _root._xscale / _yscale (percent)
  double ox = 0, oy = 0;        // _root._x / _y
};

// The movies are 1800x1300 and shown "show all": scaled to the frame buffer's
// height and centred, so a 16:9 buffer shows a wider strip of stage than the
// stage rect. The presenter then stretches the buffer over the window.
//
//   nx, ny       cursor position in the window's client area, 0..1
//   stage_w/h    the movie's stage size in pixels
//   window_aspect width / height of the window
//   buffer_aspect width / height of the frame the movie is drawn into (16/9)
//   fit          keep the movie 16:9 in the window (squeeze _root to undo the stretch)
//   letterboxed  the presenter keeps the buffer's shape inside the window (fit window
//                off): nx, ny are first mapped into that centred box
inline FrameView ComputeFrameView(double nx, double ny, double stage_w, double stage_h,
                                  double window_aspect, double buffer_aspect, bool fit,
                                  bool letterboxed) {
  FrameView v;
  if (letterboxed && window_aspect > 0) {
    if (window_aspect > buffer_aspect) {  // bars left and right
      const double w = buffer_aspect / window_aspect;
      nx = (nx - (1 - w) / 2) / w;
    } else {  // bars top and bottom
      const double h = window_aspect / buffer_aspect;
      ny = (ny - (1 - h) / 2) / h;
    }
    window_aspect = buffer_aspect;
  }
  // Visible stage area ("show all", centred).
  const double stage_aspect = stage_w / stage_h;
  double vis_w = stage_w, vis_h = stage_h;
  if (buffer_aspect > stage_aspect) vis_w = stage_h * buffer_aspect; else vis_h = stage_w / buffer_aspect;
  const double vis_x = (stage_w - vis_w) / 2, vis_y = (stage_h - vis_h) / 2;
  v.x = vis_x + nx * vis_w;
  v.y = vis_y + ny * vis_h;
  if (fit && window_aspect > 0) {
    // The buffer is stretched by window_aspect / buffer_aspect across; squeeze
    // _root by the inverse around the centre of the view.
    const double cx = vis_x + vis_w / 2, cy = vis_y + vis_h / 2;
    if (window_aspect > buffer_aspect) {
      const double s = buffer_aspect / window_aspect;
      v.sx = 100 * s;
      v.ox = cx * (1 - s);
    } else if (window_aspect < buffer_aspect) {
      const double s = window_aspect / buffer_aspect;
      v.sy = 100 * s;
      v.oy = cy * (1 - s);
    }
  }
  return v;
}

}  // namespace fable2::pubgame
