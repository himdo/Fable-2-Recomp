// The pub games' patched Flash movies, written at startup beside the originals.
//
// For each of data/pubgames/{keystone,magedice,wizardstower}/game.swf (never changed)
// BuildMovies writes, in the same folder:
//   pads.swf  the movie plus the recomp script (src/gui/pubgame_swf.h): the mouse
//             cursor and the 16:9 fit for wide windows. Controller art.
//   keys.swf  the same plus keycap prompts for the current key map.
// Both names are as long as "game.swf", so the guest's path can be rewritten in
// place when a table opens (fable2_hook_pubgame_movie_path in fable2_hooks.cpp,
// which picks keys.swf while the keyboard is the active device).
//
// The labels are worked out here (pure, tested in tests/native/test_swf_patch.cpp);
// the file work is in pubgame_movies.cpp.

#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>

#include "prompt_labels.h"
#include "pubgame_cursor.h"  // TableKeyMap (src/input/)

namespace fable2::pubgame {

inline constexpr std::array<const char*, 3> kGames = {"keystone", "magedice", "wizardstower"};
inline constexpr const char* kOriginalName = "game.swf";
inline constexpr const char* kKeysName = "keys.swf";
inline constexpr const char* kPadsName = "pads.swf";
static_assert(std::char_traits<char>::length(kOriginalName) ==
              std::char_traits<char>::length(kKeysName));
static_assert(std::char_traits<char>::length(kOriginalName) ==
              std::char_traits<char>::length(kPadsName));

// The keycap text for each icon label ("a", "ls", ...), from the keys the table uses.
//   cursor: the pub-game mouse cursor is on: the keys are the table key map
//           (table_map laid over key_map, pubgame::TableKeyMap) and the wheel
//           changes the bet (right stick). A button the table map names shows
//           that key, even a mouse button over a regular key (B shows RMB, not B).
//   mouse_look: otherwise the mouse is the right stick
// A label with no key bound is left out (that icon keeps its controller art).
inline std::map<std::string, std::string> IconKeyLabels(const std::string& key_map,
                                                        const std::string& table_map,
                                                        bool mouse_look, bool cursor) {
  auto labels = gui::ResolveLabels(cursor ? TableKeyMap(key_map, table_map) : key_map, "");
  if (cursor) {
    for (const auto& [button, key] : gui::ResolveLabels(table_map, "")) labels[button] = key;
  }
  std::map<std::string, std::string> out;
  for (const char* button : {"a", "b", "x", "y", "lt", "rt", "lb", "rb"}) {
    auto it = labels.find(button);
    if (it != labels.end()) out[button] = it->second;
  }
  if (auto wasd = gui::Directions(labels, "Stick")) out["ls"] = *wasd;
  if (cursor)
    out["rs"] = "Wheel";
  else if (mouse_look)
    out["rs"] = "Mouse";
  return out;
}

// What was written for one game (filled at startup, read-only afterwards).
struct GameMovies {
  bool pads = false;  // pads.swf is current
  bool keys = false;  // keys.swf is current
  double stage_width = 1800;   // the movie's stage, pixels
  double stage_height = 1300;
};

// Writes pads.swf and keys.swf for every game found under `root` (the game folder,
// holding data/). Logs what it did. Call once at startup, before the guest runs.
void BuildMovies(const std::filesystem::path& root, const std::string& key_map,
                 const std::string& table_map, bool mouse_look, bool cursor);

// The game whose folder a guest path names ("...\PubGames\keystone\game.swf", any
// case), or nullptr. Only meaningful after BuildMovies.
const GameMovies* FindGame(std::string_view guest_path);

}  // namespace fable2::pubgame
