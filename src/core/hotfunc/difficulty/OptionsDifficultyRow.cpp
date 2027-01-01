// Difficulty settings (docs/feature/difficulty_settings/ technical.md 24): a sixth row on the
// pause menu's Options > Game page, "Difficulty", with an Easy / Medium / Hard picker like the
// game's Glowing Trail Brightness. On a Hardcore hero it shows "Hardcore" (or "Hardcore+")
// and can't be changed (decision 2). F8 still opens the cards.
//
// The page (GameFace presentation art/gui/gameface/optionsscreen.bgf, page 1) has five rows,
// each a text element and a "<name>_pickbox" element under
// Foreground.Book.Pages.Page1.Contents.Options. The native page object (`self`) keeps one
// picker object per row in a map at self+28 (index -> shared handle) and the focused row at
// self+40 (read in the generated code):
//   - OptionsGame_Populate_828D7588 clears the map, OptionsGame_CreatePickers_828D7290 makes
//     the pickers (rows 1-4 only in game), OptionsGame_LoadSettings_828D84E0 reads the
//     settings, then each row's filler binds its picker to the element path
//     (Picker_Bind_828860E8), pushes the choices (StringList_PushBack_82356488 on picker+44)
//     and selects the value (Picker_Select_828862E8).
//   - OptionsGame_HandleInput_828D8E80: up stops at row 0, down at row 4 (a constant), left /
//     right go to the focused picker, Accept is OptionsGame_Accept_828D8AF0 (reads rows 0-4).
//
// So the row needs:
//   1. the elements: the Auto_joinable label and pickbox are cloned in GameFace Lua (clone()
//      keeps the old name, so they're renamed) and the six rows are respaced 70 apart (85
//      before) so the last one stays above Cancel / Accept (seen in game 2026-11-28). GUI Lua
//      only runs safely on the GUI thread, on the state calling a native, so it's posted as
//      an auto chunk (src/core/gui_auto_chunk.h);
//   2. a sixth picker at index 5, bound to "...Options.Difficulty_pickbox", with our choices;
//   3. the label's text set natively (GuiElement_SetText_823F8268): GameFace's textstring
//      doesn't show; the game localizes each text element from its text ID;
//   4. Down from row 4 to row 5, and the level applied on Accept, right away (the pause menu
//      stops the world update).
#include "fable_2_pch.h"

#include <array>
#include <atomic>
#include <cstring>
#include <functional>
#include <string>
#include <thread>

#include <rex/logging/log_category.h>
#include <rex/ppc/context.h>

#include "difficulty.h"
#include "fable2_patches.h"   // fable2::patches::GuestBase
#include "game_locales.h"     // the label and choices (locales.txt)
#include "gui_auto_chunk.h"
#include "guest_language.h"   // the game's current language
#include "hotfunc/options_row.h"  // pickers, labels and guest strings for an added row

extern "C" void __imp__OptionsGame_CreatePickers_828D7290(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__OptionsGame_Populate_828D7588(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__OptionsGame_HandleInput_828D8E80(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__OptionsGame_Accept_828D8AF0(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__OptionsGame_SetFocus_828D8DE8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__MenuInput_Translate_82841730(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__Picker_Select_828862E8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__GuiScreens_Find_823381B8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__Speech_PlayByKey_82306098(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__Handle_Release_822ADE08(PPCContext& ctx, uint8_t* base);

namespace {

namespace d = fable2::difficulty;
using namespace fable2::optionsrow;

// --- The page ---------------------------------------------------------------------

constexpr uint32_t kRow = 5;           // our picker's index (the game's rows are 0-4)
constexpr uint32_t kGameRows = 5;
constexpr uint32_t kDownCode = 29;     // MenuInput_Translate_82841730: 28 up, 29 down, 36 accept
constexpr int32_t kDownSound = -30852; // the key OptionsGame_HandleInput plays on down (0x834A0000+)

constexpr const char* kOptionsPath = "Foreground.Book.Pages.Page1.Contents.Options";

std::atomic<uint32_t> g_row_page{0};      // the page that got our picker (index 5) last
std::atomic<uint32_t> g_page{0};          // the last populated page object
std::atomic<size_t> g_page_thread{0};     // the thread that populated it
std::atomic<bool> g_elements_ready{false};
std::atomic<bool> g_bind_pending{false};
thread_local int32_t t_last_input = -1;   // MenuInput_Translate_82841730's last result

// Permanent guest strings: the two element paths as ref-string handles (built once).
uint32_t g_pickbox_path = 0;  // address of a handle
uint32_t g_label_path = 0;

// Our picker. Only asked for on a page that got it: whether a missing index would be added by
// the lookup wasn't read.
uint32_t RowPicker(PPCContext& ctx, uint8_t* base, uint32_t self) {
  return self == g_row_page.load() ? PickerAt(ctx, base, self, kRow) : 0;
}

// The GUI Lua that makes the row (it runs in the options presentation's state): clone the
// Auto_joinable label and pickbox, rename them, respace the six rows. Returns "ready".
std::string CloneChunk() {
  return std::string(
             "local p = getElement('Scene.Layer.") + kOptionsPath + "') or getElement('Scene." + kOptionsPath +
         "')\n"
         "local function kid(n) for _, c in ipairs(getChildren(p)) do if getAttribute(c, 'name') == n then "
         "return c end end end\n"
         "if not kid('Difficulty_pickbox') then\n"
         "  local lab = clone(kid('Auto_joinable'), 'Difficulty', p)\n"
         "  local pick = clone(kid('Auto_joinable_pickbox'), 'Difficulty_pickbox', p)\n"
         "  if not lab or not pick then return 'clone failed' end\n"
         // clone() keeps the old name and the copies come last among the children: rename the
         // last of each.
         "  local L, P\n"
         "  for _, c in ipairs(getChildren(p)) do local n = getAttribute(c, 'name')\n"
         "    if n == 'Auto_joinable' then L = c elseif n == 'Auto_joinable_pickbox' then P = c end end\n"
         "  setAttribute(L, 'name', 'Difficulty') setAttribute(P, 'name', 'Difficulty_pickbox')\n"
         "end\n"
         "local rows = {'Subtitles', 'BreadcrumbSize', 'TutorialBoxes', 'MultiplayerOrbs', 'Auto_joinable', "
         "'Difficulty'}\n"
         "for i, n in ipairs(rows) do local y = 95 - 70 * (i - 1)\n"
         "  local a, b = kid(n), kid(n .. '_pickbox')\n"
         "  if a then setAttribute(a, 'position.y', y) end if b then setAttribute(b, 'position.y', y - 40) end end\n"
         "return 'ready'";
}

std::string WhereOptionsPage() {
  return std::string("(getElement('Scene.Layer.") + kOptionsPath + "') or getElement('Scene." + kOptionsPath +
         "')) ~= nil";
}

void EnsurePaths(PPCContext& ctx, uint8_t* base) {
  if (g_pickbox_path == 0) g_pickbox_path = MakePathHandle(ctx, base, std::string(kOptionsPath) + ".Difficulty_pickbox");
  if (g_label_path == 0) g_label_path = MakePathHandle(ctx, base, std::string(kOptionsPath) + ".Difficulty");
}

// Binds picker 5 to the cloned pickbox and fills it. Runs on the page's thread.
void BindAndFill(PPCContext& ctx, uint8_t* base, uint32_t self) {
  g_bind_pending.store(false);
  if (!Ptr(self) || d::CurrentIndex() < 0) return;
  const uint32_t gui = PageGui();
  if (!Ptr(gui)) return;
  EnsurePaths(ctx, base);
  if (g_pickbox_path == 0 || g_label_path == 0) return;
  const uint32_t picker = RowPicker(ctx, base, self);
  if (!Ptr(picker)) return;
  if (!BindPicker(ctx, base, picker, gui, g_pickbox_path)) {
    REXSYS_INFO("[difficulty] Options > Game: Difficulty_pickbox not there yet (picker {:08X})", picker);
    return;
  }
  const int now = d::CurrentIndex();
  const bool locked = now == 3;  // Hardcore can't be changed (decision 2)
  const std::string locale = fable2::menu::CurrentGuestLanguage(base);
  std::array<std::string, 3> choices = {d::LevelText(0, locale), d::LevelText(1, locale),
                                        d::LevelText(2, locale)};
  const size_t count = locked ? 1 : choices.size();
  if (locked) choices[0] = d::LevelText(d::SavingLocked() ? d::kLevelCount : now, locale);
  for (size_t i = 0; i < count; ++i) AddChoice(ctx, base, picker, choices[i]);
  {
    Frame f(ctx);
    ctx.r3.u64 = picker;
    ctx.r4.u64 = locked ? 0 : static_cast<uint32_t>(now);
    __imp__Picker_Select_828862E8(ctx, base);
  }
  if (!SetElementText(ctx, base, gui, g_label_path,
                      fable2::menu::ResolveGameTextNarrow("Game_Difficulty_Title", locale))) {
    REXSYS_INFO("[difficulty] Options > Game: the Difficulty label wasn't found");
  }
  REXSYS_INFO("[difficulty] Options > Game: Difficulty row ready ({}, picker {:08X}, thread {:X})",
              locked ? "locked" : d::Level(now).name, picker, ThreadKey());
}

void PostCloneChunk() {
  fable2::guilua::PostAutoChunk(
      WhereOptionsPage(), CloneChunk(), [](PPCContext& ctx, uint8_t* base, const std::string& r) {
        const bool ok = r == "ok ready";
        g_elements_ready.store(ok);
        REXSYS_INFO("[difficulty] Options > Game: clone chunk -> {} (GUI thread {:X}, page thread {:X})", r,
                    ThreadKey(), g_page_thread.load());
        if (!ok) return;
        if (ThreadKey() == g_page_thread.load()) {
          BindAndFill(ctx, base, g_page.load());
        } else {
          g_bind_pending.store(true);  // the next input on the page binds it
        }
      });
}

}  // namespace

// r3 = the page. Makes the pickers, rows 1-4 only when GuiScreens_Find_823381B8(*(*(0x834968A4)
// +28), 0) is absent or its +4 is 0 (in game). Adds a sixth, the same way, at index 5.
extern "C" void OptionsGame_CreatePickers_828D7290(PPCContext& __restrict ctx, uint8_t* base) {
  const uint32_t self = ctx.r3.u32;
  __imp__OptionsGame_CreatePickers_828D7290(ctx, base);
  if (!Ptr(self) || d::CurrentIndex() < 0) return;
  Frame f(ctx);
  {
    const uint32_t root = U32(0x834968A4u);
    ctx.r3.u64 = Ptr(root) ? U32(root + 28) : 0;
    ctx.r4.u64 = 0;
    if (!Ptr(ctx.r3.u32)) return;
    __imp__GuiScreens_Find_823381B8(ctx, base);
    const uint32_t screen = ctx.r3.u32;
    if (Ptr(screen) && U32(screen + 4) != 0) return;  // the game's rows 1-4 aren't there either
  }
  if (AddPicker(ctx, base, self, kRow)) g_row_page.store(self);
}

// r3 = the page. After the game's rows: the elements (once per presentation), then the row.
extern "C" void OptionsGame_Populate_828D7588(PPCContext& __restrict ctx, uint8_t* base) {
  const uint32_t self = ctx.r3.u32;
  __imp__OptionsGame_Populate_828D7588(ctx, base);
  if (!Ptr(self) || d::CurrentIndex() < 0) return;
  g_page.store(self);
  g_page_thread.store(ThreadKey());
  BindAndFill(ctx, base, self);  // the elements may already be there (the page was open before)
  const uint32_t picker = RowPicker(ctx, base, self);
  if (!PickerBound(picker)) PostCloneChunk();
}

// r3 = the repeat state at page+72; returns the input code (28 up, 29 down, 36 accept, ...).
// It keeps auto-repeat state, so it is only recorded here, never called twice.
extern "C" void MenuInput_Translate_82841730(PPCContext& __restrict ctx, uint8_t* base) {
  __imp__MenuInput_Translate_82841730(ctx, base);
  t_last_input = ctx.r3.s32;
}

// r3 = the page. Down from row 4 goes to our row; everything else is the game's.
extern "C" void OptionsGame_HandleInput_828D8E80(PPCContext& __restrict ctx, uint8_t* base) {
  const uint32_t self = ctx.r3.u32;
  if (g_bind_pending.load() && self == g_page.load()) BindAndFill(ctx, base, self);
  const uint32_t before = Ptr(self) ? U32(self + 40) : 0;
  t_last_input = -1;
  __imp__OptionsGame_HandleInput_828D8E80(ctx, base);
  if (!Ptr(self) || t_last_input != static_cast<int32_t>(kDownCode)) return;
  if (before != kGameRows - 1 || U32(self + 40) != kGameRows - 1) return;
  if (!PickerBound(RowPicker(ctx, base, self))) return;
  Frame f(ctx);
  ctx.r3.u64 = self;
  ctx.r4.u64 = kRow;
  __imp__OptionsGame_SetFocus_828D8DE8(ctx, base);
  // The down sound, as the game plays it (Speech_PlayByKey_82306098 into a handle, released).
  const uint32_t handle = f.at(0);
  W32(handle, 0);
  W32(handle + 4, 0);
  ctx.r3.u64 = handle;
  ctx.r4.u64 = U32(0x834968A4u);
  ctx.r5.u64 = 0x834A0000u + static_cast<uint32_t>(kDownSound);
  ctx.r6.u64 = 0;
  __imp__Speech_PlayByKey_82306098(ctx, base);
  ctx.r3.u64 = handle;
  __imp__Handle_Release_822ADE08(ctx, base);
}

// r3 = the page. The game stores rows 0-4; then our row's choice is applied.
extern "C" void OptionsGame_Accept_828D8AF0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint32_t self = ctx.r3.u32;
  __imp__OptionsGame_Accept_828D8AF0(ctx, base);
  if (!Ptr(self) || d::CurrentIndex() < 0) return;
  const uint32_t picker = RowPicker(ctx, base, self);
  if (!PickerBound(picker)) return;
  const int32_t chosen = PickerChoice(picker);
  if (!d::ApplyLevelNow(ctx, base, chosen)) {
    REXSYS_INFO("[difficulty] Options > Game: Accept, level kept ({})", d::CurrentLevelName());
  }
}
