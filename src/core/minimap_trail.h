// fable_2 - The minimap's quest trail: which line to draw while the game works out a new
// route. Kept free of game and SDK headers, like minimap_math.h, for the native tests.
//
// The game drops its route and builds a new one, bit by bit, each time the hero leaves the
// trail. Drawn as it is, the line would blink and grow again and again.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace fable2::minimap {

struct Place {
  float x = 0, y = 0;  // in the world
};

// What the game has at the moment.
struct GameTrail {
  bool on = false;           // there is a target to lead to
  Place target;
  std::vector<Place> route;  // from the hero to the target, or as far as it has got
};

inline float Distance(Place a, Place b) { return std::hypot(a.x - b.x, a.y - b.y); }

// The route from the place on it that is nearest to the hero, starting at the hero.
inline std::vector<Place> JoinToHero(const std::vector<Place>& route, Place hero) {
  if (route.empty()) return {};
  size_t next = 0;  // the first point still ahead
  Place join = route[0];
  float best = Distance(hero, join);
  for (size_t i = 1; i < route.size(); ++i) {
    const Place a = route[i - 1], b = route[i];
    const float dx = b.x - a.x, dy = b.y - a.y, len2 = dx * dx + dy * dy;
    const float t = len2 > 0 ? std::clamp(((hero.x - a.x) * dx + (hero.y - a.y) * dy) / len2, 0.0f, 1.0f) : 0.0f;
    const Place p{a.x + dx * t, a.y + dy * t};
    if (const float d = Distance(hero, p); d < best) {
      best = d;
      join = p;
      next = i;
    }
  }
  std::vector<Place> line{hero, join};
  line.insert(line.end(), route.begin() + std::ptrdiff_t(next), route.end());
  return line;
}

// Keeps the last finished route until the game has the next one.
class TrailKeeper {
 public:
  std::vector<Place> Update(GameTrail game, Place hero) {
    if (!game.on) {
      kept_.clear();
      return {};
    }
    if (Distance(game.target, target_) > kSamePlace) kept_.clear();  // it leads somewhere else now
    target_ = game.target;
    // Finished: it reaches from the hero to the target.
    if (!game.route.empty() && Distance(game.route.back(), game.target) < kSamePlace &&
        Distance(game.route.front(), hero) < kNearHero)
      kept_ = std::move(game.route);
    // Without a finished route yet, show what there is.
    return kept_.empty() ? std::move(game.route) : JoinToHero(kept_, hero);
  }

 private:
  static constexpr float kSamePlace = 1.5f;  // the last point is on the target
  static constexpr float kNearHero = 10.0f;  // the first is about 3 units from the hero
  Place target_;
  std::vector<Place> kept_;
};

}  // namespace fable2::minimap
