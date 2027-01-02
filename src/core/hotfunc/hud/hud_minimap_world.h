// The HUD mini-map's part on the world's thread (HudMiniMap.cpp,
// docs/feature/hud_minimap/technical.md).
#pragma once

#include <cstdint>

#include <rex/ppc/context.h>

namespace fable2::hudminimap {

// Looks for the people and enemies who get an icon, a few times a second while the map is on the screen, and
// follows them on every call. Called at the start of a world update, before the game's own (fable_2_app.h).
void OnWorldUpdate(PPCContext& ctx, uint8_t* base);

}  // namespace fable2::hudminimap
