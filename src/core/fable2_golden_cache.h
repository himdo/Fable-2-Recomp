// fable2_golden_cache.h
//
// Seeds the runtime shader cache from the committed golden recording.
//
// The SDK stores every guest shader it compiles (<title>.xsh) and every
// pipeline it creates (<title>.<fbo|fsi>.vk.xpso, <title>.<rtv|rov>.d3d12.xpso)
// in <cache>/shaders/shareable as append-only, hash-keyed record streams, and
// replays them at startup (GraphicsSystem::InitializeShaderStorage, blocking,
// before the guest module resumes). A fresh install starts with an empty cache
// and hitches through its first run while every shader is compiled mid-game.
//
// The golden recording is the same storage files, captured from real play
// sessions (tools/golden_shaders.py capture/merge) and committed under
// golden/shaders/ next to the game's default.xex hash stamp (golden/golden.json,
// stamped with the SHA-256 of the default.xex the recording was made from).
// CMakeLists.txt stages golden/ next to the exe and tools/package_release.py
// ships it in the release, so a fresh install seeds the empty cache from it and
// the startup preload replays everything before the game starts.
//
// Seeding happens once, only when the cache has no storage files yet and the
// stamp matches the installed default.xex; afterwards the SDK's own recording
// takes over and the player's cache only ever grows (straggler shaders a golden
// run missed are merged back with `tools/golden_shaders.py merge`).
#pragma once

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include "xex_verify.h"  // xexverify::Sha256File

namespace fable2::goldencache {

struct Result {
  bool seeded = false;
  // What happened, for the log line (never shown raw to the player).
  std::string detail;
};

// The xex_sha256 list from golden/shaders/../golden.json: every default.xex
// hash the recording was captured or merged from. Tolerates a missing or
// malformed file (empty list = "seeds any build").
inline std::vector<std::string> StampedXexHashes(const std::filesystem::path& golden_dir) {
  std::vector<std::string> hashes;
  std::ifstream manifest(golden_dir.parent_path() / "golden.json");
  if (!manifest) return hashes;
  std::string text((std::istreambuf_iterator<char>(manifest)),
                   std::istreambuf_iterator<char>());
  const auto key = text.find("\"xex_sha256\"");
  if (key == std::string::npos) return hashes;
  const auto open = text.find_first_of("[\"", key + 12);
  if (open == std::string::npos) return hashes;
  if (text[open] == '"') {
    // A bare string instead of a list.
    const auto close = text.find('"', open + 1);
    if (close != std::string::npos) hashes.push_back(text.substr(open + 1, close - open - 1));
    return hashes;
  }
  const auto close = text.find(']', open);
  if (close == std::string::npos) return hashes;
  for (auto pos = open + 1;;) {
    const auto quote = text.find('"', pos);
    if (quote == std::string::npos || quote > close) break;
    const auto end = text.find('"', quote + 1);
    if (end == std::string::npos || end > close) break;
    hashes.push_back(text.substr(quote + 1, end - quote - 1));
    pos = end + 1;
  }
  return hashes;
}

// Whether the cache already holds shader storage (any .xsh/.xpso stream).
inline bool HasStorageFiles(const std::filesystem::path& shareable) {
  std::error_code ec;
  if (!std::filesystem::is_directory(shareable, ec)) return false;
  for (const auto& entry : std::filesystem::directory_iterator(shareable, ec)) {
    if (!entry.is_regular_file()) continue;
    const std::string name = entry.path().filename().string();
    const auto ends = [&](std::string_view suffix) {
      return name.size() >= suffix.size() &&
             name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0;
    };
    if (ends(".xsh") || ends(".vk.xpso") || ends(".d3d12.xpso")) return true;
  }
  return false;
}

// Copies golden/shaders/* into <cache_root>/shaders/shareable when the cache
// is empty and the stamp matches the installed default.xex. Never overwrites
// an existing recording; reports what it did either way.
inline Result Seed(const std::filesystem::path& exe_dir,
                   const std::filesystem::path& game_data_root,
                   const std::filesystem::path& cache_root) {
  Result result;
  const auto shareable = cache_root / "shaders" / "shareable";
  if (HasStorageFiles(shareable)) {
    result.detail = "cache already holds shader storage; nothing to seed";
    return result;
  }
  // The golden folder ships next to the exe (self-contained layout and the
  // release zip); the game content root is the fallback for hand-built trees.
  std::filesystem::path golden_dir = exe_dir / "golden" / "shaders";
  if (!std::filesystem::is_directory(golden_dir)) {
    golden_dir = game_data_root / "golden" / "shaders";
  }
  if (!std::filesystem::is_directory(golden_dir)) {
    result.detail = "no golden shader recording next to the exe; recording this run";
    return result;
  }
  const auto hashes = StampedXexHashes(golden_dir);
  if (!hashes.empty()) {
    std::string actual;
    if (!xexverify::Sha256File(game_data_root / "default.xex", actual)) {
      result.detail = "default.xex unreadable; golden recording not seeded";
      return result;
    }
    bool match = false;
    for (const auto& hash : hashes) match = match || hash == actual;
    if (!match) {
      result.detail = "golden recording is for a different default.xex (" + actual +
                      "); recording this run instead";
      return result;
    }
  }
  std::error_code ec;
  std::filesystem::create_directories(shareable, ec);
  size_t copied = 0;
  for (const auto& entry : std::filesystem::directory_iterator(golden_dir, ec)) {
    if (!entry.is_regular_file()) continue;
    std::filesystem::copy_file(entry.path(), shareable / entry.path().filename(),
                               std::filesystem::copy_options::skip_existing, ec);
    if (!ec) ++copied;
  }
  result.seeded = copied > 0;
  result.detail = std::to_string(copied) + " golden shader storage files seeded into " +
                  shareable.string();
  return result;
}

}  // namespace fable2::goldencache
