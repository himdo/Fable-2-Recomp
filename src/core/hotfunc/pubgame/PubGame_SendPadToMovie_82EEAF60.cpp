// Hand-tuned override
//
// PubGame_SendPadToMovie_82EEAF60(r3 = the game, r4 = the pad struct): once per frame
// while a pub game table is open, hands the pad to the game's Flash movie
// ("pubGame.SetPadValue"). Around the original, this also:
//   - before it, when the movie is the recomp's patched one
//     (fable2_hook_pubgame_movie_path picked keys.swf or pads.swf), calls its
//     recompCursor.Update(x, y, sx, sy, ox, oy, flags) (src/gui/pubgame_swf.h) with the
//     cursor in stage coordinates and the _root scale and offset that keep the movie
//     16:9 in a wider window; kFlagPointer while the movie should draw its pointer (the
//     mouse moved lately, no controller), kFlagMouseA while the mouse's A is held,
//     kFlagKeys while keyboard and mouse are the active device (keycaps, not Xbox art)
//     and kFlagWords while the mouse is the way in (dialog prompts as words).
//     Before, so the movie's SetPadValue wrapper sees this frame's flags when it routes
//     a click to a dialog's prompt;
//   - after it, stamps "a pub game is running" for the input driver
//     (src/input/pubgame_cursor.h), which then leaves the mouse free as a cursor, reads
//     the table key map and makes the wheel the bet.
//
// The arguments are built the way the original builds its eight: an array of 16-byte
// GFx values on the stack, constructed with ProcessLoopVcall_8221FC28 and
// GFxValue_Init_82EED730, filled with GFxValue_SetNumber_82EEEF90, then
// PubGameMovie_Invoke_82EEEFE0(view, path, args, count). Numbers need no destructor.
#include "fable_2_pch.h"

#include <cmath>
#include <cstring>

#include <rex/cvar.h>
#include <rex/input/input_system.h>
#include <rex/runtime.h>

#include "pubgame_cursor.h"
#include "pubgame_swf.h"

REXCVAR_DECLARE(bool, pubgame_mouse_cursor);

extern "C" void __imp__PubGame_SendPadToMovie_82EEAF60(PPCContext& ctx, uint8_t* base);
extern "C" void ProcessLoopVcall_8221FC28(PPCContext& ctx, uint8_t* base);
extern "C" void GFxValue_SetNumber_82EEEF90(PPCContext& ctx, uint8_t* base);
extern "C" void PubGame_GetMovieView_82EEF0E0(PPCContext& ctx, uint8_t* base);
extern "C" void PubGameMovie_Invoke_82EEEFE0(PPCContext& ctx, uint8_t* base);
extern "C" void Allocate_SizeBucketed_Thunk_8221F3F0(PPCContext& ctx, uint8_t* base);

namespace {

constexpr uint32_t kGFxValueInit = 0x82EED730;  // GFxValue_Init_82EED730
constexpr uint32_t kValueSize = 16;
constexpr uint32_t kArgCount = 7;
constexpr uint32_t kFrameSize = 256;  // back chain, parameter save area, then the values
constexpr uint32_t kArgsOffset = 128;
static_assert(kArgsOffset + kValueSize * kArgCount <= kFrameSize);
// The game's aspect float, which the fit-window code sets to the window's shape
// (src/core/fable2_fit_window.h); 16/9 when that is off.
constexpr uint32_t kGuestAspect = 0x8209FE7C;
constexpr const char kMethod[] = "recompCursor.Update";

uint32_t g_method = 0;  // kMethod in guest memory (allocated once, kept)

float LoadGuestFloat(uint8_t* base, uint32_t addr) {
  const uint32_t bits = REX_LOAD_U32(addr);
  float f;
  std::memcpy(&f, &bits, sizeof(f));
  return f;
}

}  // namespace

namespace {

// Calls recompCursor.Update for a patched movie. Leaves r3/r4 clobbered.
void SendCursor(PPCContext& __restrict ctx, uint8_t* base, uint32_t game) {
  namespace pg = fable2::pubgame;
  pg::CursorState& s = pg::State();
  if (!s.patched.load() || game == 0) return;

  if (g_method == 0) {
    ctx.r3.u64 = sizeof(kMethod);
    Allocate_SizeBucketed_Thunk_8221F3F0(ctx, base);
    if (ctx.r3.u32 == 0) return;
    std::memcpy(base + ctx.r3.u32, kMethod, sizeof(kMethod));
    g_method = ctx.r3.u32;
  }

  // Where the cursor is on the stage, and how to keep the movie 16:9.
  const float window_aspect = s.window_aspect.load(std::memory_order_relaxed);
  const float guest_aspect = LoadGuestFloat(base, kGuestAspect);
  // After a resize away from the startup shape the table is letterboxed at 16:9
  // (NeedsBars; TickVideo turns the presenter's letterbox on from s.bars), so the
  // board is not squeezed and the cursor maps into the box. It stays on until the
  // player leaves the table (KeepBars). Active() is still the previous frame's
  // stamp here: true while this table was already open.
  const bool bars = pg::KeepBars(
      pg::NeedsBars(s.startup_aspect.load(std::memory_order_relaxed), guest_aspect),
      pg::Active(pg::NowUs()), s.bars.load(std::memory_order_relaxed));
  s.bars.store(bars, std::memory_order_relaxed);
  const bool fit = !bars && std::fabs(guest_aspect - window_aspect) < 0.01f;
  const pg::FrameView view =
      pg::ComputeFrameView(s.nx.load(std::memory_order_relaxed), s.ny.load(std::memory_order_relaxed),
                           s.stage_width.load(), s.stage_height.load(), window_aspect, 16.0 / 9.0,
                           fit, !fit);
  uint32_t flags = 0;
  if (pg::TakeMoved()) flags |= pg::kFlagMoved;
  const bool inside = s.inside.load(std::memory_order_relaxed);
  if (REXCVAR_GET(pubgame_mouse_cursor) && inside) {
    flags |= pg::kFlagCursor;
    if (pg::PointerShown(inside, s.pointer_allowed.load(std::memory_order_relaxed),
                         s.last_move_us.load(std::memory_order_relaxed), pg::NowUs()))
      flags |= pg::kFlagPointer;
    if (s.mouse_a.load(std::memory_order_relaxed)) flags |= pg::kFlagMouseA;
  }
  // Keycaps or Xbox art (the movie holds both), and words in dialogs.
  auto* rt = rex::Runtime::instance();
  auto* input = rt ? static_cast<rex::input::InputSystem*>(rt->input_system()) : nullptr;
  const bool keyboard = input && input->ActiveDeviceIsSynthetic(0);
  if (keyboard) flags |= pg::kFlagKeys;
  if (pg::MouseWords(REXCVAR_GET(pubgame_mouse_cursor),
                     s.pointer_allowed.load(std::memory_order_relaxed), keyboard,
                     s.last_move_us.load(std::memory_order_relaxed),
                     s.last_key_us.load(std::memory_order_relaxed)))
    flags |= pg::kFlagWords;
  const double numbers[kArgCount] = {view.x,  view.y,  view.sx,           view.sy,
                                     view.ox, view.oy, static_cast<double>(flags)};

  // A stack frame for the argument array.
  const uint32_t caller_sp = ctx.r1.u32;
  ctx.r1.u32 = caller_sp - kFrameSize;
  REX_STORE_U32(ctx.r1.u32, caller_sp);
  const uint32_t args = ctx.r1.u32 + kArgsOffset;

  ctx.r3.u64 = args;
  ctx.r4.u64 = kValueSize;
  ctx.r5.u64 = kArgCount;
  ctx.r6.u64 = kGFxValueInit;
  ProcessLoopVcall_8221FC28(ctx, base);
  for (uint32_t i = 0; i < kArgCount; ++i) {
    ctx.r3.u64 = args + i * kValueSize;
    ctx.f1.f64 = numbers[i];
    GFxValue_SetNumber_82EEEF90(ctx, base);
  }
  ctx.r3.u64 = game;
  PubGame_GetMovieView_82EEF0E0(ctx, base);
  const uint32_t movie_view = ctx.r3.u32;
  if (movie_view != 0) {
    ctx.r3.u64 = movie_view;
    ctx.r4.u64 = g_method;
    ctx.r5.u64 = args;
    ctx.r6.u64 = kArgCount;
    PubGameMovie_Invoke_82EEEFE0(ctx, base);
  }
  ctx.r1.u32 = caller_sp;
}

}  // namespace

extern "C" void PubGame_SendPadToMovie_82EEAF60(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t game = ctx.r3.u64;
  const uint64_t pad = ctx.r4.u64;
  SendCursor(ctx, base, static_cast<uint32_t>(game));
  ctx.r3.u64 = game;
  ctx.r4.u64 = pad;
  __imp__PubGame_SendPadToMovie_82EEAF60(ctx, base);
  fable2::pubgame::Stamp(fable2::pubgame::NowUs());
}
