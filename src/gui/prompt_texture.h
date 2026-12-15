// A button prompt texture in both versions, as the live swap needs it.
#ifndef FABLE2_GUI_PROMPT_TEXTURE_H
#define FABLE2_GUI_PROMPT_TEXTURE_H

#include <cstdint>
#include <string>
#include <vector>

namespace fable2::gui {

inline constexpr const char* kTextureBank = "data/art/gui/gui_textures.bnk";
inline constexpr const char* kHeaderBank = "data/art/gui/gui_texture_headers.bnk";

// How many versions of each prompt texture exist, and what each one is for.
// They are the live swap's modes (fable2_keycap_swap.h), in the same order.
enum PromptMode {
  kPromptController = 0,  // the game's own art
  kPromptKeycap = 1,      // the key that drives that button
  kPromptDual = 2,        // both: the keycap with the art as a corner badge
  kPromptModeCount = 3,
};

// The version two players' devices call for. Both on keys wants keycaps and
// both on pads wants the game's own art; one of each has no single answer --
// Fable 2's co-op shares one screen, and one texture serves all of it -- so
// the dual version carries both.
inline PromptMode PromptModeForPlayers(bool player1_keyboard, bool player2_keyboard) {
  if (player1_keyboard != player2_keyboard) return kPromptDual;
  return player1_keyboard ? kPromptKeycap : kPromptController;
}

// One prompt texture, ready for the live swap, in every PromptMode.
struct PromptTexture {
  std::string name;     // lowercase bank entry name
  uint64_t offset = 0;  // payload offset in the texture bank as rebuilt
  bool raw_bc3 = false;
  std::vector<uint8_t> payload[kPromptModeCount];  // bank payload
  std::vector<uint8_t> live[kPromptModeCount];     // the bytes in guest memory once loaded
};

}  // namespace fable2::gui

#endif  // FABLE2_GUI_PROMPT_TEXTURE_H
