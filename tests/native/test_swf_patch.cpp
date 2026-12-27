// The pub games' movie patcher (src/gui/swf_patch.h, src/gui/pubgame_swf.h) and the
// cursor state (src/input/pubgame_cursor.h), on small movies built here: no game files.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "catch_amalgamated.hpp"
#include "gui/pubgame_movies.h"
#include "gui/pubgame_swf.h"
#include "input/pubgame_cursor.h"

namespace {

using namespace fable2;
using swf::Rect;
using swf::Tag;

std::vector<uint8_t> U16(uint16_t v) { return {uint8_t(v & 0xFF), uint8_t(v >> 8)}; }

// DefineShape with the given bounds and an empty shape.
Tag Shape(uint16_t id, Rect bounds) {
  Tag t;
  t.code = swf::kDefineShape;
  t.body = U16(id);
  auto rect = swf::EncodeRect(bounds);
  t.body.insert(t.body.end(), rect.begin(), rect.end());
  t.body.push_back(0);  // no fill styles
  t.body.push_back(0);  // no line styles
  t.body.push_back(0);  // NumFillBits / NumLineBits
  t.body.push_back(0);  // EndShapeRecord
  return t;
}

void Place(std::vector<uint8_t>& sprite_body, uint16_t depth, uint16_t character, bool replace) {
  std::vector<uint8_t> b = {uint8_t(replace ? 0x03 : 0x02)};
  auto d = U16(depth), c = U16(character);
  b.insert(b.end(), d.begin(), d.end());
  b.insert(b.end(), c.begin(), c.end());
  swf::AppendTag(sprite_body, swf::kPlaceObject2, b);
}

void Label(std::vector<uint8_t>& sprite_body, const char* label) {
  std::vector<uint8_t> b(label, label + std::strlen(label) + 1);
  swf::AppendTag(sprite_body, swf::kFrameLabel, b);
}

// A movie with an icon sprite like the pub games': frame "a" shows a round
// background (shape 1, depth 1) and the A glyph (shape 2, depth 12); frames "b", "x",
// "y" swap the glyph (shapes 3..5); frame "lt" replaces the background with a
// trigger picture (shape 6) on its own (left out with with_trigger = false).
swf::Movie IconMovie(bool with_trigger = true) {
  swf::Movie m;
  m.stage = {0, 1800 * 20, 0, 1300 * 20};
  m.frame_rate = 60 << 8;
  m.frame_count = 1;
  m.tags.push_back(Shape(1, {-400, 400, -400, 400}));
  for (uint16_t id = 2; id <= 5; ++id) m.tags.push_back(Shape(id, {-200, 200, -200, 200}));
  m.tags.push_back(Shape(6, {0, 600, 0, 900}));

  Tag sprite;
  sprite.code = swf::kDefineSprite;
  sprite.body = U16(10);
  auto frames = U16(5);
  sprite.body.insert(sprite.body.end(), frames.begin(), frames.end());
  Label(sprite.body, "a");
  Place(sprite.body, 1, 1, false);
  Place(sprite.body, 12, 2, false);
  swf::AppendTag(sprite.body, swf::kShowFrame, {});
  const char* labels[] = {"b", "x", "y"};
  for (int i = 0; i < 3; ++i) {
    Label(sprite.body, labels[i]);
    Place(sprite.body, 12, uint16_t(3 + i), true);
    swf::AppendTag(sprite.body, swf::kShowFrame, {});
  }
  if (with_trigger) {
    Label(sprite.body, "lt");
    Place(sprite.body, 1, 6, true);
    swf::AppendTag(sprite.body, swf::kShowFrame, {});
  }
  swf::AppendTag(sprite.body, swf::kEnd, {});
  m.tags.push_back(sprite);

  m.tags.push_back(Tag{swf::kShowFrame, {}, false});
  m.tags.push_back(Tag{swf::kEnd, {}, false});
  return m;
}

std::vector<uint8_t> Grey(const std::string&, int size) {
  return std::vector<uint8_t>(size_t(size) * size * 4, 0x80);
}

}  // namespace

TEST_CASE("a movie reads and writes back byte for byte") {
  swf::Movie m = IconMovie();
  // A short tag written with the long header, as authoring tools do.
  m.tags.insert(m.tags.begin(), Tag{swf::kDoAction, {0}, true});
  const auto bytes = m.Write();
  REQUIRE(bytes[0] == 'F');
  REQUIRE((bytes[4] | bytes[5] << 8 | bytes[6] << 16 | bytes[7] << 24) == int(bytes.size()));
  auto again = swf::Movie::Parse(bytes);
  REQUIRE(again);
  CHECK(again->tags.front().long_header);
  CHECK(again->stage.xmax == 1800 * 20);
  CHECK(again->Write() == bytes);
}

TEST_CASE("the icon sprite is found by its frame labels") {
  const swf::Movie m = IconMovie();
  auto plan = pubgame::PlanIcons(m);
  REQUIRE(plan);
  CHECK(plan->sprite == 10);
  CHECK(plan->background == 1);
  std::map<std::string, uint16_t> glyphs;
  for (const auto& g : plan->glyphs) glyphs[g.label] = g.glyph;
  CHECK(glyphs == std::map<std::string, uint16_t>{{"a", 2}, {"b", 3}, {"x", 4}, {"y", 5}, {"lt", 6}});
  for (const auto& g : plan->glyphs) {
    if (g.label == "lt") {
      // On its own: its own bounds.
      CHECK(g.target.xmin == 0);
      CHECK(g.target.ymax == 900);
    } else {
      // Over the background: a square the trigger keycap's size (600, the
      // smaller side of its 600x900 box), centred on the 800 wide background.
      CHECK(g.target.xmin == -300);
      CHECK(g.target.xmax == 300);
      CHECK(g.target.ymin == -300);
      CHECK(g.target.ymax == 300);
    }
  }
}

TEST_CASE("with no trigger to match, round-button keycaps take 0.7 of the background") {
  const swf::Movie m = IconMovie(false);
  auto plan = pubgame::PlanIcons(m);
  REQUIRE(plan);
  for (const auto& g : plan->glyphs) {
    CHECK(g.target.xmin == -280);
    CHECK(g.target.xmax == 280);
  }
}

TEST_CASE("a movie without an icon sprite is left alone") {
  swf::Movie m;
  m.stage = {0, 100, 0, 100};
  m.tags = {Shape(1, {0, 10, 0, 10}), Tag{swf::kShowFrame, {}, false}, Tag{swf::kEnd, {}, false}};
  CHECK_FALSE(pubgame::PlanIcons(m));
}

TEST_CASE("keycaps join the glyphs by id, with the original art kept") {
  swf::Movie m = IconMovie();
  auto plan = pubgame::PlanIcons(m);
  REQUIRE(plan);
  const std::map<std::string, std::string> labels = {
      {"a", "E"}, {"b", "B"}, {"x", "LMB"}, {"y", "RMB"}, {"lt", "Q"}};
  CHECK(pubgame::ApplyKeycaps(m, *plan, labels, Grey, 16) == 5);
  for (uint16_t id = 2; id <= 6; ++id) {
    INFO(id);
    const int i = m.IndexOfCharacter(id);
    REQUIRE(i >= 1);
    // The glyph's id is now a sprite: the original art (kPadPart), the keycap
    // (kKeyPart), and the script that picks one each frame.
    const Tag& t = m.tags[size_t(i)];
    REQUIRE(t.code == swf::kDefineSprite);
    const auto sprite = swf::ParseSprite(t);
    REQUIRE(sprite);
    REQUIRE(sprite->placements.size() == 2);
    const std::string body(t.body.begin(), t.body.end());
    CHECK(body.find(pubgame::kPadPart) != std::string::npos);
    CHECK(body.find(pubgame::kKeyPart) != std::string::npos);
    CHECK(body.find("onEnterFrame") != std::string::npos);
    CHECK(body.find("recompCursor") != std::string::npos);
    // Each part is a sprite of its own (only movie clips can be hidden from
    // ActionScript) holding one shape.
    auto part = [&](size_t n) {
      const int i = m.IndexOfCharacter(sprite->placements[n].character);
      REQUIRE(i >= 0);
      REQUIRE(m.tags[size_t(i)].code == swf::kDefineSprite);
      const auto inner = swf::ParseSprite(m.tags[size_t(i)]);
      REQUIRE(inner);
      REQUIRE(inner->placements.size() == 1);
      const int shape = m.IndexOfCharacter(inner->placements[0].character);
      REQUIRE(shape >= 1);
      return size_t(shape);
    };
    // The pad part: a copy of the original shape under a new id.
    CHECK(m.tags[part(0)].code == swf::kDefineShape);
    // The key part: a bitmap-filled shape, its bitmap defined just before it.
    const size_t key = part(1);
    CHECK(m.tags[key].code == swf::kDefineShape3);
    CHECK(m.tags[key - 1].code == swf::kDefineBitsLossless2);
  }
  // The round background keeps its art as the pad part (hidden with keycaps).
  const Tag& bg = m.tags[size_t(m.IndexOfCharacter(1))];
  CHECK(bg.code == swf::kDefineSprite);
  CHECK(swf::ParseSprite(bg)->placements.size() == 1);
  // The keycap keeps the square shape inside the trigger's tall box.
  const auto lt = swf::ParseSprite(m.tags[size_t(m.IndexOfCharacter(6))]);
  const Rect key = m.Bounds(lt->placements[1].character);
  CHECK(key.width() == key.height());
  CHECK(key.width() == 600);
  REQUIRE(swf::Movie::Parse(m.Write()));
}

TEST_CASE("a renamed copy and a sprite of named parts") {
  const Tag copy = swf::CopyWithId(Shape(7, {0, 10, 0, 10}), 42);
  CHECK(swf::DefinedId(copy) == uint16_t(42));
  const Tag sprite = swf::SpriteOfNamed(43, {{42, "pad"}}, {0x07});
  CHECK(swf::DefinedId(sprite) == uint16_t(43));
  const auto parsed = swf::ParseSprite(sprite);
  REQUIRE(parsed);
  REQUIRE(parsed->placements.size() == 1);
  CHECK(parsed->placements[0].character == 42);
  CHECK(parsed->placements[0].depth == 1);
}

TEST_CASE("a button without a key keeps the round background") {
  swf::Movie m = IconMovie();
  auto plan = pubgame::PlanIcons(m);
  REQUIRE(plan);
  CHECK(pubgame::ApplyKeycaps(m, *plan, {{"a", "E"}}, Grey, 16) == 1);
  CHECK(m.tags[size_t(m.IndexOfCharacter(1))].code == swf::kDefineShape);
}

TEST_CASE("the cursor script goes into frame 1, after the movie's own tags") {
  swf::Movie m = IconMovie();
  const size_t before = m.tags.size();
  REQUIRE(pubgame::AddCursorScript(m));
  REQUIRE(m.tags.size() == before + 1);
  const Tag& action = m.tags[before - 2];
  CHECK(action.code == swf::kDoAction);
  CHECK(action.body.back() == 0);  // ActionEnd
  CHECK(m.tags[before - 1].code == swf::kShowFrame);
}

TEST_CASE("branches jump to their labels") {
  swf::As2Writer w;
  auto end = w.NewLabel();
  w.Push({swf::Value::Bool(true)});
  w.If(end);  // 5 bytes
  w.Op(swf::kActPop);
  w.Bind(end);
  CHECK(w.AllLabelsBound());
  const auto code = w.Finish();
  // push(3 + 2) + if(3 + 2) + pop(1): the offset skips the pop.
  REQUIRE(code.size() == 11);
  CHECK(code[5] == swf::kActIf);
  CHECK((code[8] | code[9] << 8) == 1);
}

TEST_CASE("stored zlib streams carry the right checksum") {
  const std::string text = "Wikipedia";
  CHECK(swf::Adler32(reinterpret_cast<const uint8_t*>(text.data()), text.size()) == 0x11E60398u);
  const auto z = swf::ZlibStored(std::vector<uint8_t>(text.begin(), text.end()));
  CHECK(z[0] == 0x78);
  CHECK(z[2] == 1);  // the last (only) block, stored
  CHECK(z.size() == 2 + 5 + text.size() + 4);
}

TEST_CASE("window position to stage, and the 16:9 fit") {
  SECTION("16:9 window: the middle is the stage's middle, no squeeze") {
    auto v = pubgame::ComputeFrameView(0.5, 0.5, 1800, 1300, 16.0 / 9, 16.0 / 9, true, false);
    CHECK(v.x == Catch::Approx(900));
    CHECK(v.y == Catch::Approx(650));
    CHECK(v.sx == Catch::Approx(100));
    CHECK(v.ox == Catch::Approx(0));
  }
  SECTION("16:9 shows more than the 1800 wide stage") {
    auto v = pubgame::ComputeFrameView(0, 0, 1800, 1300, 16.0 / 9, 16.0 / 9, true, false);
    CHECK(v.x == Catch::Approx(900 - 1300 * 16.0 / 9 / 2));
    CHECK(v.y == Catch::Approx(0));
  }
  SECTION("21:9 window, fit on: _root squeezed around the middle") {
    auto v = pubgame::ComputeFrameView(0.5, 0.5, 1800, 1300, 21.0 / 9, 16.0 / 9, true, false);
    const double s = (16.0 / 9) / (21.0 / 9);
    CHECK(v.sx == Catch::Approx(100 * s));
    CHECK(v.ox == Catch::Approx(900 * (1 - s)));
    CHECK(v.sy == Catch::Approx(100));
  }
  SECTION("21:9 window, fit off: the bars are outside the picture") {
    const double w = (16.0 / 9) / (21.0 / 9);
    auto v = pubgame::ComputeFrameView((1 - w) / 2, 0.5, 1800, 1300, 21.0 / 9, 16.0 / 9, false, true);
    CHECK(v.x == Catch::Approx(900 - 1300 * 16.0 / 9 / 2));
    CHECK(v.sx == Catch::Approx(100));
  }
  SECTION("4:3 window, fit on: squeezed up and down instead") {
    auto v = pubgame::ComputeFrameView(0.5, 0.5, 1800, 1300, 4.0 / 3, 16.0 / 9, true, false);
    CHECK(v.sx == Catch::Approx(100));
    CHECK(v.sy == Catch::Approx(100 * (4.0 / 3) / (16.0 / 9)));
  }
}

TEST_CASE("keycap labels for the pub games' icons") {
  const std::string map = "LMB:X,RMB:Y,E:A,B:B,Q:LT,R:RT,Z:LB,Tab:RB,W:StickUp,S:StickDown,"
                          "A:StickLeft,D:StickRight";
  auto labels = pubgame::IconKeyLabels(map, "", true, true);
  CHECK(labels["a"] == "E");
  CHECK(labels["x"] == "LMB");
  CHECK(labels["lt"] == "Q");
  CHECK(labels["rb"] == "Tab");
  CHECK(labels["ls"] == "W A\nS D");
  CHECK(labels["rs"] == "Wheel");
  CHECK(pubgame::IconKeyLabels(map, "", true, false)["rs"] == "Mouse");
  CHECK(pubgame::IconKeyLabels(map, "", false, false).count("rs") == 0);
}

TEST_CASE("the table key map lays the pub game keys over the normal map") {
  const std::string normal = "LMB:X,RMB:Y,MMB:B,Shift:A,E:A,Q:LT,R:RT,B:B";
  SECTION("a key the table map names loses its normal jobs; the rest stay") {
    CHECK(pubgame::TableKeyMap(normal, "LMB:A,RMB:B,E:X,Q:Y,F:LT") ==
          "LMB:A,RMB:B,E:X,Q:Y,F:LT,MMB:B,Shift:A,R:RT,B:B");
  }
  SECTION("key names match in any case and spelling") {
    CHECK(pubgame::TableKeyMap("LeftMouse:X, e:A ,R:RT", "lmb:A,E:X") == "lmb:A,E:X,R:RT");
  }
  SECTION("an empty table map keeps the normal map") {
    CHECK(pubgame::TableKeyMap(normal, "") == normal);
  }
}

TEST_CASE("the table's prompts show the table keys") {
  const std::string map = "LMB:X,RMB:Y,MMB:B,Shift:A,E:A,Q:LT,Tab:RB,R:RT,Z:LB,B:B,"
                          "W:StickUp,S:StickDown,A:StickLeft,D:StickRight";
  auto labels = pubgame::IconKeyLabels(map, "LMB:A,RMB:B,E:X,Q:Y,F:LT", true, true);
  CHECK(labels["a"] == "LMB");
  CHECK(labels["b"] == "RMB");  // over the B key, which also sends B
  CHECK(labels["x"] == "E");
  CHECK(labels["y"] == "Q");
  CHECK(labels["lt"] == "F");
  CHECK(labels["rt"] == "R");
  CHECK(labels["rs"] == "Wheel");
  SECTION("with the cursor off the table map isn't used") {
    CHECK(pubgame::IconKeyLabels(map, "LMB:A", true, false)["a"] == "E");
  }
}

TEST_CASE("the pointer picture") {
  const auto rgba = pubgame::RenderPointerRgba(64);
  REQUIRE(rgba.size() == 64u * 64 * 4);
  auto px = [&](int x, int y) { return &rgba[(size_t(y) * 64 + x) * 4]; };
  SECTION("gold inside, opaque") {
    const uint8_t* p = px(10, 29);
    CHECK(p[3] == 255);
    CHECK(p[0] > p[2]);
  }
  SECTION("a dark outline along the edge") {
    const uint8_t* p = px(5, 20);
    CHECK(p[3] == 255);
    CHECK(p[0] < 100);
  }
  SECTION("clear outside") { CHECK(px(63, 0)[3] == 0); }
}

TEST_CASE("the pointer goes into frame 1 as an exported sprite") {
  swf::Movie m = IconMovie();
  const int max_id = m.MaxCharacterId();
  const size_t before = m.tags.size();
  REQUIRE(pubgame::AddPointer(m, pubgame::RenderPointerRgba(16), 16));
  REQUIRE(m.tags.size() == before + 4);
  CHECK(m.tags[before - 2].code == swf::kDefineBitsLossless2);
  CHECK(m.tags[before - 1].code == swf::kDefineShape3);
  CHECK(m.tags[before].code == swf::kDefineSprite);
  const Tag& exp = m.tags[before + 1];
  CHECK(exp.code == swf::kExportAssets);
  CHECK((exp.body[2] | exp.body[3] << 8) == max_id + 3);
  CHECK(std::string(reinterpret_cast<const char*>(&exp.body[4])) == pubgame::kPointerExport);
  CHECK(m.tags[before + 2].code == swf::kShowFrame);
  // The shape's tip is at the sprite's origin.
  const Rect r = m.Bounds(uint16_t(max_id + 2));
  CHECK(r.xmin < 0);
  CHECK(r.xmin == r.ymin);
  CHECK(swf::ParseSprite(m.tags[before]));
  REQUIRE(swf::Movie::Parse(m.Write()));
  SECTION("a picture of the wrong size is refused") {
    CHECK_FALSE(pubgame::AddPointer(m, std::vector<uint8_t>(10), 16));
  }
}

TEST_CASE("Update attaches and moves the pointer") {
  const auto code = pubgame::BuildCursorScript();
  const std::string text(code.begin(), code.end());
  CHECK(text.find("attachMovie") != std::string::npos);
  CHECK(text.find(pubgame::kPointerExport) != std::string::npos);
  CHECK(text.find("_visible") != std::string::npos);
}

TEST_CASE("the script wraps the board navigation and the bank menu") {
  const auto code = pubgame::BuildCursorScript();
  const std::string text(code.begin(), code.end());
  for (const char* s : {"Keystone", "recompNavigate", "Reach", "angleMap", "shift",
                        "OverlayManager", "recompBankingMenu",
                        "recompSelectBankingOption", "recompEnabled", "overlay_bank",
                        "bankOptionFirst", "bankOptionLast", "G_moveSelector",
                        // the other list menus: the first menu, the Esc menu, merge
                        "recompShimMenu", "overlay_shim", "shimOption", "shimInputEnabled",
                        "recompShimPauseMenu", "overlay_shim_pause", "shimPauseOption",
                        "shimPauseShowing", "recompShimMergeMenu", "overlay_shim_merge",
                        "shimMergeOption", "shimMergeInputEnabled", "shimOptionShowTime"}) {
    INFO(s);
    CHECK(text.find(s) != std::string::npos);
  }
  // Still one valid DoAction in a movie.
  swf::Movie m = IconMovie();
  REQUIRE(pubgame::AddCursorScript(m));
  CHECK(swf::Movie::Parse(m.Write()));
}

TEST_CASE("the script routes clicks in dialogs and drives the chip slider") {
  const auto code = pubgame::BuildCursorScript();
  const std::string text(code.begin(), code.end());
  for (const char* s : {"PubGame", "recompSetPadValue", "overlayManager", "AbsorbedInput", "Pick",
                        "frameBits", "pickPrompt", "ShowIcons", "_currentframe",
                        "recompBankingSubMenu",
                        "overlay_banksub", "globalToLocal", "Slider", "sliderOn", "thumb0", "thumb1", "bankSliderDelta", "bankSliderMax",
                        "__get__RightThumbUp", "G_sliderUp"}) {
    INFO(s);
    CHECK(text.find(s) != std::string::npos);
  }
  CHECK(std::count(code.begin(), code.end(), swf::kActEnumerate2) >= 1);
}

TEST_CASE("the script works where the pointer is drawn and measures hitTest") {
  const auto code = pubgame::BuildCursorScript();
  const std::string text(code.begin(), code.end());
  for (const char* s : {"localToGlobal", "gx", "gy", "keys", "recompX", "textWidth",
                        "textColor", "hotColor", "Calibrate", "calibrated", "hx", "hy",
                        pubgame::kProbeName, "getBounds", "removeMovieClip"}) {
    INFO(s);
    CHECK(text.find(s) != std::string::npos);
  }
  // Only the pause menu hides its B prompt (it has "resume" as its first line).
  for (const auto& menu : pubgame::detail::kListMenus)
    CHECK(menu.hide_back == (std::string(menu.method) == "ShimPauseMenu"));
}

TEST_CASE("in Fortune's Tower the newest fade on a clip wins") {
  const auto code = pubgame::BuildCursorScript();
  const std::string text(code.begin(), code.end());
  // Only where the Fortune's Tower class is: wraps Fade.Init (numbers each fade)
  // and Fade's IncrementTime (retires older fades on the same clip from the pool).
  for (const char* s : {"WizardsTower", "Fade", "recompInit", "recompIncrementTime", "recompSeq",
                        "recompRetired", "Preallocated", "InUse", "callbackData", "StartAlpha",
                        "FinalAlpha", "PercentDone"}) {
    INFO(s);
    CHECK(text.find(s) != std::string::npos);
  }
  // Still one valid movie.
  swf::Movie m = IconMovie();
  REQUIRE(pubgame::AddCursorScript(m));
  CHECK(swf::Movie::Parse(m.Write()));
}

TEST_CASE("dialog prompts are words while the mouse is the way in") {
  CHECK(pubgame::MouseWords(true, true, true, 200, 100));
  CHECK(pubgame::MouseWords(true, true, true, 100, 100));
  CHECK_FALSE(pubgame::MouseWords(true, true, true, 100, 200));   // a key since
  CHECK_FALSE(pubgame::MouseWords(true, false, true, 200, 100));  // a controller
  CHECK_FALSE(pubgame::MouseWords(true, true, false, 200, 100));  // not keyboard and mouse
  CHECK_FALSE(pubgame::MouseWords(false, true, true, 200, 100));  // cursor off
  CHECK_FALSE(pubgame::MouseWords(true, true, true, 0, 0));       // never used
}

TEST_CASE("the prompts' frames become button bits") {
  // Push of an int: type 7 then the value, little-endian.
  auto has_int = [](const std::vector<uint8_t>& code, int32_t v) {
    const uint8_t b[5] = {7, uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24)};
    return std::search(code.begin(), code.end(), b, b + 5) != code.end();
  };
  const auto none = pubgame::BuildCursorScript();
  const auto with = pubgame::BuildCursorScript({{"a", 101}, {"b", 102}, {"x", 103}, {"y", 104}});
  CHECK(with.size() > none.size());
  for (int32_t frame : {101, 102, 103, 104}) {
    CHECK(has_int(with, frame));
    CHECK_FALSE(has_int(none, frame));
  }
  // The icon plan carries the frames.
  const auto plan = pubgame::PlanIcons(IconMovie());
  REQUIRE(plan);
  CHECK(plan->frames.count("a") == 1);
  CHECK(plan->frames.count("y") == 1);
}

TEST_CASE("the table's hints are clickable, triggers included") {
  auto has_int = [](const std::vector<uint8_t>& code, int32_t v) {
    const uint8_t b[5] = {7, uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24)};
    return std::search(code.begin(), code.end(), b, b + 5) != code.end();
  };
  const auto code = pubgame::BuildCursorScript({{"a", 101}, {"lt", 105}, {"rt", 106}});
  const std::string text(code.begin(), code.end());
  // Keystone and Spinnerbox: _root["button" + n] and its icon; Fortune's Tower:
  // _root[name + "button"] and its words.
  // A hint is its icon's box or its words' width (OverWords), never the whole text
  // field, which is much wider than its word.
  for (const char* s : {"PickHint", "pickHint", "_alpha", "_visible", "recompHint", "StatusText",
                        "OverWords", "getTextFormat", "align", "center", "right", "textWidth",
                        "Abutton", "Ybutton", "LTbutton", "RTbutton", "LTButtonText",
                        "RTButtonText"}) {
    INFO(s);
    CHECK(text.find(s) != std::string::npos);
  }
  // Adjust Bet (LS) has no single press: never a hint.
  CHECK(text.find("LSbutton") == std::string::npos);
  // The trigger frames map to the trigger picks, which SetPadValue turns into a pull.
  for (int32_t v : {105, 106, pubgame::kPickLeftTrigger, pubgame::kPickRightTrigger,
                    pubgame::kTriggerPulled, pubgame::kHintMinAlpha}) {
    INFO(v);
    CHECK(has_int(code, v));
  }
  // The picks are not button bits, and never "no pick" (< 0) or "nothing" (0).
  for (int32_t pick : {pubgame::kPickLeftTrigger, pubgame::kPickRightTrigger}) {
    CHECK(pick > 0);
    CHECK((pick & (pubgame::kPadA | pubgame::kPadB | pubgame::kPadX | pubgame::kPadY)) == 0);
  }
  // Still one valid movie.
  swf::Movie m = IconMovie();
  REQUIRE(pubgame::AddCursorScript(m, {{"lt", 105}}));
  CHECK(swf::Movie::Parse(m.Write()));
}

TEST_CASE("a table is letterboxed once the window leaves its startup shape") {
  const float wide = 3440.0f / 1440.0f, tv = 16.0f / 9.0f;
  CHECK_FALSE(pubgame::NeedsBars(0.0f, wide));   // no startup aspect (fit window off)
  CHECK_FALSE(pubgame::NeedsBars(tv, tv));       // never resized
  CHECK_FALSE(pubgame::NeedsBars(wide, wide));   // started wide: squeezed as before
  CHECK_FALSE(pubgame::NeedsBars(wide, wide + 0.005f));
  CHECK(pubgame::NeedsBars(tv, wide));           // started 16:9, maximized (Reported)
  CHECK(pubgame::NeedsBars(wide, tv));
  // Once on at a table, the letterbox stays until the player leaves it.
  CHECK(pubgame::KeepBars(true, false, false));
  CHECK(pubgame::KeepBars(false, true, true));         // back to the startup shape, still seated
  CHECK_FALSE(pubgame::KeepBars(false, false, true));  // a new table at the startup shape
  CHECK_FALSE(pubgame::KeepBars(false, true, false));
  // Only the first aspect the fit-window code writes counts.
  pubgame::State().startup_aspect.store(0.0f);
  pubgame::NoteStartupAspect(tv);
  pubgame::NoteStartupAspect(wide);
  CHECK(pubgame::State().startup_aspect.load() == tv);
  pubgame::State().startup_aspect.store(0.0f);
}

TEST_CASE("the pointer shows while the mouse is in use") {
  const int64_t now = 100'000'000;
  CHECK(pubgame::PointerShown(true, true, now - 1'000'000, now));
  CHECK_FALSE(pubgame::PointerShown(true, true, now - pubgame::kPointerIdleUs, now));  // idle
  CHECK_FALSE(pubgame::PointerShown(false, true, now, now));  // outside the window
  CHECK_FALSE(pubgame::PointerShown(true, false, now, now));  // a controller has priority
  CHECK_FALSE(pubgame::PointerShown(true, true, 0, now));     // never moved
}

TEST_CASE("each wheel notch is one short push of the stick") {
  std::atomic<int32_t> wheel{2};
  int phase = 0, direction = 0;
  std::vector<int32_t> polls;
  for (int i = 0; i < 4 * pubgame::kPulsePolls + 2; ++i)
    polls.push_back(pubgame::WheelPulse(phase, direction, wheel));
  const int n = pubgame::kPulsePolls;
  for (int i = 0; i < n; ++i) CHECK(polls[size_t(i)] == 32767);
  for (int i = n; i < 2 * n; ++i) CHECK(polls[size_t(i)] == 0);
  for (int i = 2 * n; i < 3 * n; ++i) CHECK(polls[size_t(i)] == 32767);
  for (size_t i = size_t(3 * n); i < polls.size(); ++i) CHECK(polls[i] == 0);
  CHECK(wheel.load() == 0);

  wheel = -1;
  CHECK(pubgame::WheelPulse(phase, direction, wheel) == -32767);
}
