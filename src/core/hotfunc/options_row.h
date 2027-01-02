// Helpers for adding a row to one of the game's options pages. Used by the difficulty row on
// Options > Game (difficulty/OptionsDifficultyRow.cpp) and the two invert rows on
// Options > Controls (camera/OptionsControlsRows.cpp).
//
// A page object keeps one picker per row in a map at page+28 (index -> shared handle) and the
// focused row at page+40. A picker is bound to an element of the page's GameFace presentation
// by path (Picker_Bind_828860E8), gets its choices as wide strings (StringList_PushBack_82356488
// on picker+44) and selects one by index (Picker_Select_828862E8; the selected index is at
// picker+36, and the byte at +12 says whether it is bound). Read in the generated code; more in
// docs/feature/difficulty_settings/technical.md 24.
//
// All of these run on the guest thread that is inside the page's own code.
#pragma once

#include "fable_2_pch.h"

#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <thread>

#include <rex/ppc/context.h>

#include "game_locales.h"  // Utf8ToUtf16
#include "hotfunc/guest_entity.h"

extern "C" void __imp__OptionsPage_GetPicker_828D9FE8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__OptionsPage_SetPicker_8247BDD0(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__SharedHandle_Make_8247D448(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__Picker_Construct_82886070(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__Picker_Bind_828860E8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__StringList_PushBack_82356488(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__Allocate_OrDbgBreak_8221F388(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__WideString_Assign_82B39DD8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__Release_RefCounted_821C67D8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__Release_RefCounted_829FF648(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__ConstructRefCounted_8222CF18(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__CopyAssign_RefCounted_821F0108(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__Gui_FindElement_823F8C30(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__Text_FromId_82301D40(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__ReleaseGlobalRef_821C6868(PPCContext& ctx, uint8_t* base);
// The difficulty feature's override: it sets the text unless it's a slot label.
extern "C" void GuiElement_SetText_823F8268(PPCContext& ctx, uint8_t* base);

namespace fable2::optionsrow {

using namespace fable2::guest;  // guest memory

inline size_t ThreadKey() { return std::hash<std::thread::id>{}(std::this_thread::get_id()); }

// The page's GUI: *(*(*(0x834968A4)+56)+152), as OptionsGame_Populate_828D7588 passes it to
// the fillers.
inline uint32_t PageGui() {
  uint32_t a = U32(0x834968A4u);
  if (!Ptr(a)) return 0;
  a = U32(a + 56);
  return Ptr(a) ? U32(a + 152) : 0;
}

// A fresh guest frame below the caller's: back chain at sp, scratch from sp + 0x100. Puts every
// register back when it goes out of scope.
struct Frame {
  PPCContext& ctx;
  const PPCContext saved;
  uint32_t sp;
  explicit Frame(PPCContext& c, uint32_t size = 0x300) : ctx(c), saved(c) {
    sp = (c.r1.u32 - size) & ~0xFu;
    W32(sp, c.r1.u32);
    c.r1.u64 = sp;
  }
  ~Frame() { ctx = saved; }
  uint32_t at(uint32_t off) const { return sp + 0x100u + off; }
};

inline uint32_t GuestAlloc(PPCContext& ctx, uint8_t* base, uint32_t size) {
  ctx.r3.u64 = size;
  __imp__Allocate_OrDbgBreak_8221F388(ctx, base);
  return ctx.r3.u32;
}

// --- Strings --------------------------------------------------------------------------

// A permanent ref-string handle holding `text` (ConstructRefCounted_8222CF18, as the game
// builds its own path globals, e.g. 0x8349CB68 for the Online Orbs pickbox).
inline uint32_t MakePathHandle(PPCContext& ctx, uint8_t* base, const std::string& text) {
  Frame f(ctx);
  const uint32_t chars = GuestAlloc(ctx, base, static_cast<uint32_t>(text.size()) + 1);
  const uint32_t handle = GuestAlloc(ctx, base, 4);
  if (!Ptr(chars) || !Ptr(handle)) return 0;
  std::memcpy(Mem(chars), text.c_str(), text.size() + 1);
  W32(handle, 0);
  ctx.r3.u64 = handle;
  ctx.r4.u64 = chars;
  ctx.r5.s64 = -1;
  __imp__ConstructRefCounted_8222CF18(ctx, base);
  return handle;
}

// A new wide string record with one reference (the way the slot label builds one,
// Difficulty.cpp), stored in the handle at `handle`. Release it with ReleaseWide.
// `utf8` is converted to UTF-16, so a translated label keeps its accents.
inline bool MakeWide(PPCContext& ctx, uint8_t* base, uint32_t handle, const std::string& utf8) {
  const std::u16string text = fable2::menu::locales_detail::Utf8ToUtf16(utf8);
  Frame f(ctx, 0x200 + 2 * static_cast<uint32_t>(text.size()));
  const uint32_t chars = f.at(0);
  for (size_t i = 0; i < text.size(); ++i) W16(chars + 2 * static_cast<uint32_t>(i), text[i]);
  W16(chars + 2 * static_cast<uint32_t>(text.size()), 0);
  const uint32_t rec = GuestAlloc(ctx, base, 16);
  if (!Ptr(rec)) return false;
  W32(rec, 0);
  W32(rec + 4, 0);
  W32(rec + 8, 0);
  ctx.r3.u64 = rec;
  ctx.r4.u64 = chars;
  ctx.r5.u64 = text.size();
  __imp__WideString_Assign_82B39DD8(ctx, base);
  W32(rec + 12, 1);
  W32(handle, rec);
  return true;
}

inline void ReleaseWide(PPCContext& ctx, uint8_t* base, uint32_t handle) {
  Frame f(ctx);
  ctx.r3.u64 = handle;
  __imp__Release_RefCounted_821C67D8(ctx, base);
}

// --- Pickers --------------------------------------------------------------------------

// Makes a picker and puts it into the page's map at `index`, as the pages' own constructors
// do. False if that failed.
inline bool AddPicker(PPCContext& ctx, uint8_t* base, uint32_t page, uint32_t index) {
  Frame f(ctx);
  const uint32_t obj = GuestAlloc(ctx, base, 64);
  const uint32_t h = f.at(0);
  W32(h, 0);
  W32(h + 4, 0);
  if (Ptr(obj)) {
    ctx.r3.u64 = obj;
    __imp__Picker_Construct_82886070(ctx, base);
    *Mem(obj + 12) = 0;  // not bound yet
    W32(h, ctx.r3.u32);
    ctx.r3.u64 = h;
    __imp__SharedHandle_Make_8247D448(ctx, base);
  }
  ctx.r3.u64 = page + 28;
  ctx.r4.u64 = h;
  ctx.r5.u64 = index;
  __imp__OptionsPage_SetPicker_8247BDD0(ctx, base);
  return (ctx.r3.u32 & 0xFFu) != 0 && Ptr(obj);
}

// Picker `index` of the page: OptionsPage_GetPicker_828D9FE8(&tmp, page+28, index) gives a
// shared handle {object, control}; the object is returned and the handle released. Only ask
// for a row the page has: whether a missing index would be added wasn't read.
inline uint32_t PickerAt(PPCContext& ctx, uint8_t* base, uint32_t page, uint32_t index) {
  Frame f(ctx);
  const uint32_t tmp = f.at(0);
  W32(tmp, 0);
  W32(tmp + 4, 0);
  ctx.r3.u64 = tmp;
  ctx.r4.u64 = page + 28;
  ctx.r5.u64 = index;
  __imp__OptionsPage_GetPicker_828D9FE8(ctx, base);
  const uint32_t picker = U32(tmp);
  ctx.r3.u64 = tmp;
  __imp__Release_RefCounted_829FF648(ctx, base);
  return picker;
}

inline bool PickerBound(uint32_t picker) { return Ptr(picker) && U8(picker + 12) != 0; }
// The picker's element pointers (+32, +40) are only good while the menu's presentation is loaded.
// An unbound picker is never drawn to: Picker_SetHighlighted_82886558 and Picker_Select_828862E8
// do nothing.
inline void UnbindPicker(uint32_t picker) {
  if (Ptr(picker)) *Mem(picker + 12) = 0;
}
inline int32_t PickerChoice(uint32_t picker) { return static_cast<int32_t>(U32(picker + 36)); }

// Binds a picker to the element at `path` (a ref-string handle). False while the element isn't
// there. Picker_Bind_828860E8 sets the bound byte but leaves it alone when it fails, so a picker
// that was bound before would still look bound once the menu's elements are made anew: it is
// cleared first.
inline bool BindPicker(PPCContext& ctx, uint8_t* base, uint32_t picker, uint32_t gui, uint32_t path) {
  UnbindPicker(picker);
  Frame f(ctx);
  ctx.r3.u64 = picker;
  ctx.r4.u64 = gui;
  ctx.r5.u64 = path;
  __imp__Picker_Bind_828860E8(ctx, base);
  return PickerBound(picker);
}

inline void AddChoice(PPCContext& ctx, uint8_t* base, uint32_t picker, const std::string& utf8) {
  Frame f(ctx);
  const uint32_t wide = f.at(0);
  if (!MakeWide(ctx, base, wide, utf8)) return;
  ctx.r3.u64 = picker + 44;
  ctx.r4.u64 = wide;
  __imp__StringList_PushBack_82356488(ctx, base);  // takes its own reference
  ReleaseWide(ctx, base, wide);
}

// A choice with one of the game's own texts: `text_id` = the address of the text ID's characters.
inline void AddGameChoice(PPCContext& ctx, uint8_t* base, uint32_t picker, uint32_t text_id) {
  Frame f(ctx);
  const uint32_t id = f.at(0), text = f.at(8);
  W32(id, 0);
  W32(text, 0);
  ctx.r3.u64 = id;
  ctx.r4.u64 = text_id;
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
constexpr uint32_t kGameOffText = 0x820CD510u;  // "GUI_CONTROLS_OFF"

// --- Labels ---------------------------------------------------------------------------

// Sets a text element's text: Gui_FindElement_823F8C30(copy of the path, gui), then
// GuiElement_SetText_823F8268(element, gui, &wide). False if the element isn't there.
inline bool SetElementText(PPCContext& ctx, uint8_t* base, uint32_t gui, uint32_t path, const std::string& utf8) {
  Frame f(ctx);
  const uint32_t name = f.at(0), wide = f.at(8);
  W32(name, 0);
  ctx.r3.u64 = name;
  ctx.r4.u64 = path;
  __imp__CopyAssign_RefCounted_821F0108(ctx, base);
  ctx.r4.u64 = gui;  // r3 = the name handle; Gui_FindElement destroys it
  __imp__Gui_FindElement_823F8C30(ctx, base);
  const uint32_t element = ctx.r3.u32;
  if (!Ptr(element) || !MakeWide(ctx, base, wide, utf8)) return false;
  ctx.r3.u64 = element;
  ctx.r4.u64 = gui;
  ctx.r5.u64 = wide;
  GuiElement_SetText_823F8268(ctx, base);
  ReleaseWide(ctx, base, wide);
  return true;
}

}  // namespace fable2::optionsrow
