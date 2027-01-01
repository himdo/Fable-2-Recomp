// Writes the pub games' patched movies (see pubgame_movies.h).

#include "pubgame_movies.h"

#include <rex/logging/log_category.h>

#include <array>
#include <cctype>
#include <optional>
#include <vector>

#include <zlib-ng.h>

#include "bank_file.h"
#include "keycap_render.h"
#include "pubgame_swf.h"

namespace fable2::pubgame {
namespace {

std::array<GameMovies, kGames.size()> g_games{};

// game.swf as an uncompressed movie: "CWS" is inflated, "FWS" returned as is.
std::optional<std::vector<uint8_t>> ReadMovie(const std::filesystem::path& path) {
  std::vector<uint8_t> file = gui::prompt_detail::ReadAllBytes(path);
  if (file.size() < 8) return std::nullopt;
  if (file[0] == 'F' && file[1] == 'W' && file[2] == 'S') return file;
  if (file[0] != 'C' || file[1] != 'W' || file[2] != 'S') return std::nullopt;
  const uint32_t total = file[4] | (file[5] << 8) | (file[6] << 16) | (uint32_t(file[7]) << 24);
  if (total < 8 || total > (64u << 20)) return std::nullopt;
  std::vector<uint8_t> out(total);
  std::copy(file.begin(), file.begin() + 8, out.begin());
  out[0] = 'F';
  size_t out_len = total - 8;
  if (zng_uncompress(out.data() + 8, &out_len, file.data() + 8, file.size() - 8) != Z_OK ||
      out_len != total - 8)
    return std::nullopt;
  return out;
}

}  // namespace

void BuildMovies(const std::filesystem::path& root, const std::string& key_map,
                 const std::string& table_map, bool mouse_look, bool cursor) {
  const auto labels = IconKeyLabels(key_map, table_map, mouse_look, cursor);
  constexpr int kPointerBitmap = 64;
  const std::vector<uint8_t> pointer = RenderPointerRgba(kPointerBitmap);
  for (size_t i = 0; i < kGames.size(); ++i) {
    GameMovies& game = g_games[i];
    game = {};
    const auto dir = root / "data" / "pubgames" / kGames[i];
    std::error_code ec;
    if (!std::filesystem::exists(dir / kOriginalName, ec)) continue;
    auto fws = ReadMovie(dir / kOriginalName);
    auto movie = fws ? swf::Movie::Parse(*fws) : std::nullopt;
    if (!movie) {
      REXSYS_WARN("[pubgame] {}: could not read {}; the game keeps its own movie", kGames[i],
                  kOriginalName);
      continue;
    }
    game.stage_width = movie->stage.width() / 20.0;
    game.stage_height = movie->stage.height() / 20.0;
    if (!AddPointer(*movie, pointer, kPointerBitmap))
      REXSYS_WARN("[pubgame] {}: could not add the pointer; the Windows cursor stays", kGames[i]);
    const auto plan = PlanIcons(*movie);
    if (!AddCursorScript(*movie, plan ? plan->frames : std::map<std::string, int>{})) {
      REXSYS_WARN("[pubgame] {}: no first frame to add the script to", kGames[i]);
      continue;
    }
    game.pads = gui::prompt_detail::WriteIfChanged(dir / kPadsName, movie->Write());

    int replaced = 0;
    if (plan && !labels.empty()) {
      replaced = ApplyKeycaps(*movie, *plan, labels, [](const std::string& text, int size) {
        return gui::RenderKeycapRgba(text, size);
      });
    }
    if (replaced > 0) {
      game.keys = gui::prompt_detail::WriteIfChanged(dir / kKeysName, movie->Write());
    } else {
      std::filesystem::remove(dir / kKeysName, ec);
    }
    REXSYS_INFO("[pubgame] {}: pads.swf {}, keys.swf {} ({} keycaps), stage {}x{}", kGames[i],
                game.pads ? "ready" : "NOT written", game.keys ? "ready" : "not used", replaced,
                game.stage_width, game.stage_height);
  }
}

const GameMovies* FindGame(std::string_view guest_path) {
  std::string lower(guest_path);
  for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  for (size_t i = 0; i < kGames.size(); ++i) {
    const std::string needle = std::string("pubgames\\") + kGames[i];
    const std::string needle2 = std::string("pubgames/") + kGames[i];
    if (lower.find(needle) != std::string::npos || lower.find(needle2) != std::string::npos)
      return &g_games[i];
  }
  return nullptr;
}

}  // namespace fable2::pubgame
