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
  bool operator==(const Place&) const = default;
};

// What the game has at the moment.
struct GameTrail {
  bool on = false;           // there is a target to lead to
  Place target;
  std::vector<Place> route;  // from the hero to the target, or as far as it has got
};

inline float Distance(Place a, Place b) { return std::hypot(a.x - b.x, a.y - b.y); }

// Keeps the last finished route until the game has the next one, and makes it longer with
// the way the hero walks meanwhile, so that the line goes back around a corner, not across it.
class TrailKeeper {
 public:
  std::vector<Place> Update(GameTrail game, Place hero) {
    if (!game.on || (!steps_.empty() && Distance(steps_.back(), hero) > kJump)) *this = {};
    if (!game.on) return {};
    if (steps_.empty() || Distance(steps_.back(), hero) >= 1) steps_.push_back(hero);
    if (steps_.size() > kSteps) steps_.erase(steps_.begin());

    if (Distance(game.target, target_) > kSamePlace) {  // it leads somewhere else now
      line_.clear();
      route_.clear();
    }
    target_ = game.target;
    // Finished: it reaches from the hero to the target. The game keeps giving the same one
    // while the hero is only a little off it: that is no reason to forget the way back.
    if (!game.route.empty() && Distance(game.route.back(), game.target) < kSamePlace &&
        Distance(game.route.front(), hero) < kNearHero && game.route != route_) {
      line_ = route_ = game.route;
      // The hero walked on while the game built it: add the steps since its start.
      const auto start = std::find_if(steps_.rbegin(), steps_.rend(),
                                      [&](Place p) { return Distance(p, route_.front()) <= kClose; });
      if (start != steps_.rend())
        for (auto step = start.base(); step != steps_.end(); ++step) Walk(*step);
    }
    if (!line_.empty()) Walk(hero);
    if (line_.size() > kMostPoints) line_.clear();
    // Without a finished route yet, show what there is.
    if (line_.empty()) return std::move(game.route);
    std::vector<Place> out{hero};
    out.insert(out.end(), line_.begin(), line_.end());
    return out;
  }

 private:
  // The hero is at `to` now. Back at a later part of the line (further along the route, or
  // after a circle): it starts there from now on. Otherwise `to` goes in front of it.
  void Walk(Place to) {
    float along = Distance(to, line_[0]);  // from the hero over the line, to line_[i - 1]
    const float gap = along;
    size_t next = 0;  // the first point after the cut, 0 = no cut
    Place cut;
    for (size_t i = 1; i < line_.size(); ++i) {
      const Place a = line_[i - 1], b = line_[i];
      const float dx = b.x - a.x, dy = b.y - a.y, len = Distance(a, b);
      const float t =
          len > 0 ? std::clamp(((to.x - a.x) * dx + (to.y - a.y) * dy) / (len * len), 0.0f, 1.0f) : 0.0f;
      const Place p{a.x + dx * t, a.y + dy * t};
      if (Distance(to, p) <= kClose && along + len * t > 2 * kClose) {
        cut = p;
        next = i;
      }
      along += len;
    }
    if (next) {
      line_.erase(line_.begin(), line_.begin() + std::ptrdiff_t(next));
      line_.insert(line_.begin(), cut);
    } else if (gap >= kStep) {
      line_.insert(line_.begin(), to);
    }
  }

  static constexpr float kSamePlace = 1.5f;  // the last point is on the target
  static constexpr float kNearHero = 10.0f;  // the first is about 3 units from the hero
  static constexpr float kClose = 3.0f;      // back on the line; about 4 pixels on a 1440p screen
  static constexpr float kStep = 2.0f;       // between the points added behind the hero
  static constexpr float kJump = 10.0f;      // in one update: moved by the game, not walking
  static constexpr size_t kSteps = 40;       // enough for a route's start within kNearHero
  static constexpr size_t kMostPoints = 4000;  // twice the longest route that is read
  Place target_;
  std::vector<Place> route_;  // the last finished one, as the game gave it
  std::vector<Place> line_;   // the walked way back to it, and the rest of it
  std::vector<Place> steps_;  // where the hero was last, a unit apart
};

}  // namespace fable2::minimap
