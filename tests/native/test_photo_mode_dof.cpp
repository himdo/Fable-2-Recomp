// Camera-local lens changes must stop even if gameplay never updates the
// camera during a paused photo session.
#include <array>
#include <bit>
#include <cstdint>

#include "catch_amalgamated.hpp"
#include "photo_mode_dof.h"

namespace {
using namespace fable2::photomode;

uint32_t bits(float v) { return std::bit_cast<uint32_t>(v); }

struct Camera {
  detail::CameraDof dof;
  std::array<uint32_t, 14> words{};
  uint32_t writes = 0;
  explicit Camera(float seed = 0.125f) {
    for (unsigned i = 0; i < words.size(); ++i) words[i] = bits(seed * (i + 1));
  }

  void update(const Settings* s) {
    dof.apply(s, [&](uint32_t offset) { return words.at((offset-32)/4); },
              [&](uint32_t offset, uint32_t value) {
                words.at((offset-32)/4) = value;
                ++writes;
              });
  }
};

TEST_CASE("A paused camera releases both focus vectors and alpha", "[photo][dof]") {
  Settings s;
  Camera cam;
  cam.words[12] = bits(-0.0f);
  const auto original = cam.words;
  cam.update(&s);
  CHECK(cam.writes == 0);

  s.dof_mode = DofMode::kFocus;
  cam.update(&s);
  constexpr float focus[] = {1,1,0.01f,3,5,11};
  for (int i = 0; i < 12; ++i) CHECK(cam.words[i] == bits(focus[i%6]));
  CHECK(cam.words[12] == bits(1));
  CHECK(cam.words[13] == bits(1));
  const auto writes = cam.writes;
  cam.update(&s);
  CHECK(cam.writes == writes);

  s.dof_mode = DofMode::kGame;
  cam.update(&s);
  CHECK(cam.words == original);
  const auto restored = cam.writes;
  cam.update(nullptr);
  CHECK(cam.writes == restored);
}

TEST_CASE("Each lens mode releases only its own words on mode change or exit", "[photo][dof]") {
  constexpr DofMode modes[] = {DofMode::kGame, DofMode::kOff, DofMode::kFocus, DofMode::kRaw};
  for (auto first : modes) for (auto second : modes) {
    Camera cam;
    const auto original = cam.words;
    Settings s;
    s.dof_alpha = 0.375f;
    for (int i = 0; i < 6; ++i) s.dof_raw[i] = 3.0f + i;
    s.dof_mode = first;
    cam.update(&s);
    s.dof_mode = second;
    cam.update(&s);
    if (second == DofMode::kGame) CHECK(cam.words == original);
    if (second == DofMode::kOff) {
      auto expected = original;
      for (int i : {0,1,6,7}) expected[i] = bits(0);
      CHECK(cam.words == expected);
    }
    if (second == DofMode::kRaw) {
      for (int i = 0; i < 12; ++i) CHECK(cam.words[i] == bits(s.dof_raw[i%6]));
      CHECK(cam.words[12] == bits(s.dof_alpha));
      CHECK(cam.words[13] == bits(s.dof_alpha));
    }
    cam.update(nullptr);
    CHECK(cam.words == original);
  }
}

TEST_CASE("External updates are preserved separately for each camera", "[photo][dof]") {
  Camera a, b(0.25f);
  auto aGame = a.words;
  auto bGame = b.words;
  Settings s;
  s.dof_mode = DofMode::kFocus;
  a.update(&s);
  b.update(&s);
  a.words[4] = aGame[4] = bits(84);
  b.words[10] = bGame[10] = bits(42);
  a.update(&s);
  b.update(&s);
  a.words[13] = aGame[13] = bits(0.75f);
  b.words[1] = bGame[1] = bits(-0.0f);
  a.update(nullptr);
  CHECK(a.words == aGame);
  CHECK(b.words != bGame);
  s.dof_mode = DofMode::kGame;
  b.update(&s);
  CHECK(b.words == bGame);
}

}  // namespace
