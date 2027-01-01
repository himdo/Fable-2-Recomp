// Hand-tuned override
//
// Options > Controls: Invert Aim and Invert Camera, each Off / Vertical / Horizontal / Both
// (docs/feature/split_invert_options/technical.md). The game's page has one row, Invert Aim,
// Off / On. What the settings do is in LookInvert.cpp and src/input/look_invert.h.
//
// The page (GameFace presentation art/gui/gameface/optionsscreen.bgf, page 2) has the label
// "InvertAim" and the picker "pickbox1" under Foreground.Book.Pages.Page2.Contents. Its native
// object works like the Game page's (options_row.h); read in the generated code:
//   - OptionsControls_Construct_828D9110 makes the one picker, at index 0;
//   - OptionsControls_Populate_828D9268 reads the saved byte (page+44), fills the row
//     (OptionsControls_FillInvertAim_828D93A0: Off, On) and focuses it;
//   - OptionsControls_HandleInput_828D9850: up stops at row 0, down at row 0 too (a constant),
//     left / right go to the focused picker;
//   - OptionsControls_Accept_828D9658 stores "is choice 1 selected" as the saved byte.
//
// So the second row needs:
//   1. a second picker at index 1;
//   2. its elements: clones of InvertAim and pickbox1, made in GameFace Lua, which only runs
//      safely on the GUI thread, so they're posted as an auto chunk (src/core/gui_auto_chunk.h);
//   3. four choices on both rows, and the new label's text;
//   4. Down from row 0 to row 1: two mid-asm hooks (fable2_hook_options_controls_down_*) while
//      RowPage() is this page, so the game's own code moves the focus and plays the sound;
//   5. Accept: the choices go to look_invert.h, which saves them, and the saved byte becomes
//      the aim row's up/down part, so the save still makes sense in the original game.
//
// Player 2's page (co-op) keeps the game's one row: the settings are player 1's.
#include "fable_2_pch.h"

#include <array>
#include <atomic>
#include <string>

#include <rex/logging/log_category.h>
#include <rex/ppc/context.h>

#include "game_locales.h"     // the label and choices (locales.txt)
#include "gui_auto_chunk.h"
#include "guest_language.h"   // the game's current language
#include "hotfunc/guest_entity.h"
#include "hotfunc/options_row.h"
#include "look_invert.h"

extern "C" void __imp__OptionsControls_Construct_828D9110(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__OptionsControls_Populate_828D9268(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__OptionsControls_FillInvertAim_828D93A0(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__OptionsControls_HandleInput_828D9850(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__OptionsControls_Accept_828D9658(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__Picker_Select_828862E8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__Picker_SetHighlighted_82886558(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__IntMap_Find_822641F0(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__Text_FromId_82301D40(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__ReleaseGlobalRef_821C6868(PPCContext& ctx, uint8_t* base);

namespace {

namespace li = fable2::lookinvert;
using namespace fable2::optionsrow;

constexpr uint32_t kAimRow = 0;     // the game's
constexpr uint32_t kCameraRow = 1;  // ours
constexpr uint32_t kOffTextId = 0x820CD510u;  // the game's own "GUI_CONTROLS_OFF"

constexpr const char* kContentsPath = "Foreground.Book.Pages.Page2.Contents";

std::atomic<uint32_t> g_picker_page{0};  // the page that got our picker last
std::atomic<uint32_t> g_page{0};         // the last populated page object
std::atomic<size_t> g_page_thread{0};    // the thread that populated it
std::atomic<bool> g_bind_pending{false};

// Permanent guest strings: the two element paths as ref-string handles (built once).
uint32_t g_pickbox_path = 0;
uint32_t g_label_path = 0;

// The player component whose option the page shows, if it is player 1's, else 0. The page finds
// its player the same way (OptionsControls_LoadSettings_828D9490): key 1 or 2, by two bytes of
// *(game+140), in the map at *(game+156); the entity's weak handle is at +12 of the result.
uint32_t PagePlayer1Component(PPCContext& ctx, uint8_t* base) {
  const uint32_t root = U32(0x83496920u);
  const uint32_t game = Ptr(root) ? U32(root + 12) : 0;
  if (!Ptr(game)) return 0;
  const uint32_t flags = U32(game + 140), map = U32(game + 156);
  if (!Ptr(flags) || !Ptr(map)) return 0;
  Frame f(ctx);
  ctx.r3.u64 = map;
  ctx.r4.u64 = U8(flags + 52) != 0 && U8(flags + 53) != 0 ? 1 : 2;
  __imp__IntMap_Find_822641F0(ctx, base);
  const uint32_t player = ctx.r3.u32;
  if (!Ptr(player)) return 0;
  const uint32_t entity = HandleEntity(player + 12);
  return Ptr(entity) && entity == Player1Entity() ? FindComponent(entity, kPlayerComponent) : 0;
}

bool SavedInvert(uint32_t component) { return U8(component + kLookInvertedOffset) != 0; }

uint32_t CameraPicker(PPCContext& ctx, uint8_t* base, uint32_t page) {
  return page == g_picker_page.load() ? PickerAt(ctx, base, page, kCameraRow) : 0;
}

void SelectChoice(PPCContext& ctx, uint8_t* base, uint32_t picker, int32_t choice) {
  Frame f(ctx);
  ctx.r3.u64 = picker;
  ctx.r4.s64 = choice;
  __imp__Picker_Select_828862E8(ctx, base);
}

// Off (the game's own text), Vertical, Horizontal, Both, in look_invert.h's order.
void FillChoices(PPCContext& ctx, uint8_t* base, uint32_t picker, li::Axes shown) {
  {
    Frame f(ctx);
    const uint32_t id = f.at(0), text = f.at(8);
    W32(id, 0);
    W32(text, 0);
    ctx.r3.u64 = id;
    ctx.r4.u64 = kOffTextId;
    ctx.r5.s64 = -1;
    __imp__ConstructRefCounted_8222CF18(ctx, base);
    ctx.r3.u64 = text;
    ctx.r4.u64 = id;  // Text_FromId destroys it
    __imp__Text_FromId_82301D40(ctx, base);
    ctx.r3.u64 = picker + 44;
    ctx.r4.u64 = text;
    __imp__StringList_PushBack_82356488(ctx, base);
    ctx.r3.u64 = text;
    __imp__ReleaseGlobalRef_821C6868(ctx, base);
  }
  const std::string locale = fable2::menu::CurrentGuestLanguage(base);
  for (const char* id : {"Game_Controls_InvertVertical", "Game_Controls_InvertHorizontal",
                         "Game_Controls_InvertBoth"}) {
    AddChoice(ctx, base, picker, fable2::menu::ResolveGameTextNarrow(id, locale));
  }
  SelectChoice(ctx, base, picker, static_cast<int32_t>(shown));
}

// The GUI Lua that makes the second row (it runs in the options presentation's state): clone
// InvertAim and pickbox1, rename the copies, and move them one row down. Returns "ready".
// clone() keeps the old name and the copy comes last among the children (seen with the
// difficulty row), so the last of each name is the copy.
std::string CloneChunk() {
  return std::string("local p = getElement('Scene.Layer.") + kContentsPath + "') or getElement('Scene." +
         kContentsPath +
         "')\n"
         "local function last(n) local f for _, c in ipairs(getChildren(p)) do if getAttribute(c, 'name') == n "
         "then f = c end end return f end\n"
         "if not last('InvertCamera_pickbox') then\n"
         "  for old, new in pairs({InvertAim = 'InvertCamera', pickbox1 = 'InvertCamera_pickbox'}) do\n"
         "    local from = last(old)\n"
         "    if not from or not clone(from, new, p) then return 'clone failed: ' .. old end\n"
         "    local copy = last(old)\n"
         "    setAttribute(copy, 'position.y', getAttribute(from, 'position.y') - 85)\n"
         "    setAttribute(copy, 'name', new)\n"
         "  end\n"
         "end\n"
         "return 'ready'";
}

// The copy is made from the row in focus, after the game filled it: it starts lit up, and the
// Invert Aim value set just before can show in the copy and not in its own row. Puts both right.
// GuiElement_SetText_823F8268 ignores a text equal to the one it has, so selecting the same
// choice again would draw nothing: each row goes to another choice first.
void SettleRows(PPCContext& ctx, uint8_t* base, uint32_t page, uint32_t camera) {
  const bool focused = U32(page + 40) == kCameraRow;
  W32(camera + 28, focused ? 1 : 2);  // the slide it is on: not the one we want, so it always moves
  {
    Frame f(ctx);
    ctx.r3.u64 = camera;
    ctx.r4.u64 = focused ? 1 : 0;
    __imp__Picker_SetHighlighted_82886558(ctx, base);
  }
  for (const uint32_t picker : {PickerAt(ctx, base, page, kAimRow), camera}) {
    if (!PickerBound(picker)) continue;
    const int32_t choice = PickerChoice(picker);
    SelectChoice(ctx, base, picker, choice == 0 ? 1 : 0);
    SelectChoice(ctx, base, picker, choice);
  }
}

std::string WhereControlsPage() {
  return std::string("(getElement('Scene.Layer.") + kContentsPath + "') or getElement('Scene." + kContentsPath +
         "')) ~= nil";
}

// Binds our picker to the cloned pickbox and fills it. Runs on the page's thread. False while
// the elements aren't there.
bool BindAndFill(PPCContext& ctx, uint8_t* base, uint32_t page) {
  g_bind_pending.store(false);
  const uint32_t component = PagePlayer1Component(ctx, base);
  const uint32_t gui = PageGui();
  const uint32_t picker = CameraPicker(ctx, base, page);
  if (!Ptr(component) || !Ptr(gui) || !Ptr(picker)) return false;
  if (g_pickbox_path == 0) {
    g_pickbox_path = MakePathHandle(ctx, base, std::string(kContentsPath) + ".InvertCamera_pickbox");
  }
  if (g_label_path == 0) g_label_path = MakePathHandle(ctx, base, std::string(kContentsPath) + ".InvertCamera");
  if (g_pickbox_path == 0 || g_label_path == 0) return false;
  if (!BindPicker(ctx, base, picker, gui, g_pickbox_path)) return false;
  const li::Axes shown = li::Shown(li::Camera().load(), SavedInvert(component));
  FillChoices(ctx, base, picker, shown);
  SettleRows(ctx, base, page, picker);
  const bool labelled = SetElementText(
      ctx, base, gui, g_label_path,
      fable2::menu::ResolveGameTextNarrow("Game_Controls_InvertCamera", fable2::menu::CurrentGuestLanguage(base)));
  li::RowPage().store(page);  // from here on, Down reaches it
  REXSYS_INFO("[invert] Options > Controls: Invert Camera row ready ({}, label {})", li::Name(shown),
              labelled ? "set" : "not found");
  return true;
}

void PostCloneChunk() {
  fable2::guilua::PostAutoChunk(
      WhereControlsPage(), CloneChunk(), [](PPCContext& ctx, uint8_t* base, const std::string& r) {
        REXSYS_INFO("[invert] Options > Controls: clone chunk -> {}", r);
        if (r != "ok ready") return;
        if (ThreadKey() == g_page_thread.load()) {
          BindAndFill(ctx, base, g_page.load());
        } else {
          g_bind_pending.store(true);  // the next input on the page binds it
        }
      });
}

}  // namespace

// r3 = the page; returns it. Adds the second picker after the game's one.
extern "C" void OptionsControls_Construct_828D9110(PPCContext& __restrict ctx, uint8_t* base) {
  __imp__OptionsControls_Construct_828D9110(ctx, base);
  const uint32_t page = ctx.r3.u32;
  if (!Ptr(page)) return;
  li::RowPage().store(0);
  g_picker_page.store(AddPicker(ctx, base, page, kCameraRow) ? page : 0);
}

// r3 = the page. After the game's row: ours, at once if the elements are already there (the
// page was open before), else once the GUI thread has cloned them.
// The page object outlives the menu's elements, and so does our picker, which still points at the
// ones from the last time. The original ends by moving the focus to row 0, and that first turns
// off the light of the row that was left in focus (OptionsPage_MoveFocus_828D8FF0): with ours,
// it called into freed memory and crashed. So ours is unbound first; the game binds its own anew.
extern "C" void OptionsControls_Populate_828D9268(PPCContext& __restrict ctx, uint8_t* base) {
  const uint32_t page = ctx.r3.u32;
  li::RowPage().store(0);
  if (Ptr(page)) UnbindPicker(CameraPicker(ctx, base, page));
  __imp__OptionsControls_Populate_828D9268(ctx, base);
  if (!Ptr(page) || !Ptr(PagePlayer1Component(ctx, base))) return;
  g_page.store(page);
  g_page_thread.store(ThreadKey());
  if (!BindAndFill(ctx, base, page)) PostCloneChunk();
}

// r3 = the page, r4 = &the picker's shared handle (released here), r5 = the GUI, r6 = the
// element path, r7 = the saved byte. Returns whether the picker could be bound. For player 1
// the row gets our four choices instead of Off / On.
extern "C" void OptionsControls_FillInvertAim_828D93A0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint32_t component = PagePlayer1Component(ctx, base);
  if (!Ptr(component)) {
    __imp__OptionsControls_FillInvertAim_828D93A0(ctx, base);
    return;
  }
  const uint32_t handle = ctx.r4.u32, gui = ctx.r5.u32, path = ctx.r6.u32;
  const uint32_t picker = U32(handle);
  const bool bound = BindPicker(ctx, base, picker, gui, path);
  if (bound) FillChoices(ctx, base, picker, li::Shown(li::Aim().load(), SavedInvert(component)));
  {
    Frame f(ctx);
    ctx.r3.u64 = handle;
    __imp__Release_RefCounted_829FF648(ctx, base);
  }
  ctx.r3.u64 = bound ? 1 : 0;
}

// r3 = the page.
extern "C" void OptionsControls_HandleInput_828D9850(PPCContext& __restrict ctx, uint8_t* base) {
  if (g_bind_pending.load() && ctx.r3.u32 == g_page.load()) BindAndFill(ctx, base, ctx.r3.u32);
  __imp__OptionsControls_HandleInput_828D9850(ctx, base);
}

// r3 = the page.
extern "C" void OptionsControls_Accept_828D9658(PPCContext& __restrict ctx, uint8_t* base) {
  const uint32_t page = ctx.r3.u32;
  const uint32_t component = PagePlayer1Component(ctx, base);
  const uint32_t aim = Ptr(component) ? PickerAt(ctx, base, page, kAimRow) : 0;
  if (!PickerBound(aim)) {
    __imp__OptionsControls_Accept_828D9658(ctx, base);
    return;
  }
  const li::Settings now = {li::Camera().load(), li::Aim().load()};
  const bool saved = SavedInvert(component);
  const uint32_t camera = CameraPicker(ctx, base, page);
  const int32_t camera_choice =
      PickerBound(camera) ? PickerChoice(camera) : static_cast<int32_t>(li::Shown(now.camera, saved));
  const li::Settings next = li::Accept(now, saved, camera_choice, PickerChoice(aim));
  __imp__OptionsControls_Accept_828D9658(ctx, base);
  // The original stored "choice 1", which is right for Off and Vertical only.
  *Mem(component + kLookInvertedOffset) = li::Resolve(next.aim, saved).y ? 1 : 0;
  if (next == now) return;
  li::Apply(next);
  REXSYS_INFO("[invert] Options > Controls: camera {}, aim {}", li::Name(next.camera), li::Name(next.aim));
}
