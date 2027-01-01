// Hand-tuned override
//
// Invert Camera and Invert Aim, for player 1 (src/input/look_invert.h,
// docs/feature/split_invert_options/technical.md). The game flips up/down for the camera and
// for ranged aiming from one saved byte (player component +42). These two overrides flip the
// stick in the game action first, so that after the game's own flip the result is what
// [input] invert_camera / invert_aim ask for. The action is put back afterwards: other
// listeners get the same object.
//
// Both settings start as "game" = the saved byte, up/down only. Then nothing is flipped here
// and the originals do exactly what they did.
//
// Player 2 in co-op keeps the game's own option. The direct mouse camera and direct mouse aim
// don't use the stick, so they don't come through the overrides: they ask MouseCameraFlip and
// MouseAimFlip below what to flip. The "stick" mouse modes do come through them.
#include "fable_2_pch.h"

#include <rex/ppc/context.h>

#include "hotfunc/guest_entity.h"
#include "hotfunc/options_row.h"  // Frame
#include "look_invert.h"

extern "C" void __imp__CameraManager_DispatchGameAction_8244E7B8(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__AimRanged_HandleCursorMovementAction_82747090(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__LuaPlayer_HasPlayerMode_821AA740(PPCContext& ctx, uint8_t* base);

namespace {

namespace li = fable2::lookinvert;
using namespace fable2::guest;

// EPlayerMode, from the game's scripts.
constexpr uint32_t kModeFirstPerson = 3;
constexpr uint32_t kModeTargetLock = 4;

// A game action: +0 its number (EGameAction), +4 x and +8 y as floats.
constexpr uint32_t kActionX = 4;
constexpr uint32_t kActionY = 8;

bool HasPlayerMode(PPCContext& ctx, uint8_t* base, uint32_t component, uint32_t mode) {
  fable2::optionsrow::Frame f(ctx);
  ctx.r3.u64 = component;
  ctx.r4.u64 = mode;
  __imp__LuaPlayer_HasPlayerMode_821AA740(ctx, base);
  return (ctx.r3.u32 & 0xFFu) != 0;
}

// Player 1's component if the weak handle {list, record} at `handle` is player 1's, else 0.
uint32_t Player1Component(uint32_t handle) {
  const uint32_t entity = HandleEntity(handle);
  return Ptr(entity) && entity == Player1Entity() ? FindComponent(entity, kPlayerComponent) : 0;
}

// Player 1's saved Invert Aim (false without a hero, as on the title screen).
bool Player1LookInverted() {
  const uint32_t component = FindComponent(Player1Entity(), kPlayerComponent);
  return Ptr(component) && U8(component + kLookInvertedOffset) != 0;
}

// The saved option only matters for "game", so only that looks it up.
li::Flip MouseFlip(li::Axes setting, bool mouse_invert_y) {
  const bool game_inverted = setting == li::Axes::kGame && Player1LookInverted();
  return li::ForMouse(li::Resolve(setting, game_inverted), mouse_invert_y);
}

// Flips an action's stick for as long as it is in scope (the sign bit, as fneg does).
class FlippedAction {
 public:
  FlippedAction(uint32_t action, li::Flip flip)
      : action_(action), flip_(flip), x_(U32(action + kActionX)), y_(U32(action + kActionY)) {
    if (flip_.x) W32(action_ + kActionX, x_ ^ 0x80000000u);
    if (flip_.y) W32(action_ + kActionY, y_ ^ 0x80000000u);
  }
  ~FlippedAction() {
    if (flip_.x) W32(action_ + kActionX, x_);
    if (flip_.y) W32(action_ + kActionY, y_);
  }
  FlippedAction(const FlippedAction&) = delete;
  FlippedAction& operator=(const FlippedAction&) = delete;

 private:
  const uint32_t action_;
  const li::Flip flip_;
  const uint32_t x_, y_;
};

}  // namespace

// The direct mouse camera only drives the normal gameplay camera (mouse_direct.lua), never first
// person: there the mouse is the stick and goes through the override below. So this is always
// Invert Camera.
fable2::lookinvert::Flip fable2::lookinvert::MouseCameraFlip(bool mouse_invert_y) {
  return MouseFlip(Camera().load(), mouse_invert_y);
}

fable2::lookinvert::Flip fable2::lookinvert::MouseAimFlip(bool mouse_invert_y) {
  return MouseFlip(Aim().load(), mouse_invert_y);
}

// r3 = the camera manager (its viewer at +4; the viewer's weak handle to the player entity at
// +12), r4 = the action. First-person view follows Invert Aim, the other views Invert Camera.
extern "C" void CameraManager_DispatchGameAction_8244E7B8(PPCContext& __restrict ctx, uint8_t* base) {
  const li::Settings settings = {li::Camera().load(), li::Aim().load()};
  const uint32_t self = ctx.r3.u32, action = ctx.r4.u32;
  uint32_t component = 0;
  if (settings != li::Settings{} && Ptr(self) && Ptr(action)) {
    const uint32_t viewer = U32(self + 4);
    if (Ptr(viewer)) component = Player1Component(viewer + 12);
  }
  if (!Ptr(component)) {
    __imp__CameraManager_DispatchGameAction_8244E7B8(ctx, base);
    return;
  }
  const bool game_flips_y = U8(component + kLookInvertedOffset) != 0;
  const bool first_person = HasPlayerMode(ctx, base, component, kModeFirstPerson);
  li::Flip flip = li::Before(li::Resolve(li::ForView(settings, first_person), game_flips_y), game_flips_y);
  const auto id = static_cast<int32_t>(U32(action));
  if (flip.x && (id == li::kActionRotateCamera || id == li::kActionMove)) {
    flip.x = li::TurnsCamera(id, HasPlayerMode(ctx, base, component, kModeTargetLock), first_person);
  } else {
    flip.x = false;
  }
  FlippedAction flipped(action, flip);
  __imp__CameraManager_DispatchGameAction_8244E7B8(ctx, base);
}

// r3 = the handler (its weak handle to the player entity at +8), r4 = the action. The original
// acts only on RANGED_CURSOR_MOVEMENT (71) while aiming. It flips up/down when the byte at +90
// of the aiming mode is 0; AimRanged_Update_827B4450 copies the saved byte there every tick,
// and the stick's y is the other way up here than for the camera, so "byte set" is still the
// inverted case.
extern "C" void AimRanged_HandleCursorMovementAction_82747090(PPCContext& __restrict ctx, uint8_t* base) {
  constexpr int32_t kRangedCursorMovement = 71;
  const li::Axes setting = li::Aim().load();
  const uint32_t self = ctx.r3.u32, action = ctx.r4.u32;
  uint32_t component = 0;
  if (setting != li::Axes::kGame && Ptr(self) && Ptr(action) &&
      static_cast<int32_t>(U32(action)) == kRangedCursorMovement) {
    component = Player1Component(self + 8);
  }
  if (!Ptr(component)) {
    __imp__AimRanged_HandleCursorMovementAction_82747090(ctx, base);
    return;
  }
  const bool game_inverts = U8(component + kLookInvertedOffset) != 0;
  FlippedAction flipped(action, li::Before(li::Resolve(setting, game_inverts), game_inverts));
  __imp__AimRanged_HandleCursorMovementAction_82747090(ctx, base);
}
