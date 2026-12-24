#pragma once

// Which of several things in range to aim at, and where to aim so that a shot meets a mover.
//
//     std::vector<living::Candidate> in_sight;   // one per enemy: where, how far along, how strong
//     int i = living::pick(tower_at, range, in_sight, living::Prefer::First);
//     if (i >= 0) {
//       auto meet = living::lead(tower_at, shot_speed, in_sight[i].at, enemy_velocity);
//       fire_toward(meet ? *meet : in_sight[i].at);
//     }
//
// On the standard library alone.

#include <optional>
#include <string_view>
#include <vector>

namespace living {

struct Vec {
  double x = 0, y = 0;
  constexpr bool operator==(const Vec&) const = default;
};

/// One thing that may be aimed at.
struct Candidate {
  Vec at;
  double progress = 0; ///< how far along its way it is: the further, the nearer its goal
  double strength = 0; ///< what is left of it, such as its health
};

enum class Prefer {
  First,     ///< the one furthest along its way
  Last,      ///< the one least far along
  Nearest,   ///< the one closest to the one aiming
  Strongest, ///< the one with the most strength
  Weakest,   ///< the one with the least strength
};

/// The words for each, as a game might let its player choose: "first", "last", "nearest",
/// "strongest", "weakest".
std::string_view name_of(Prefer p);
std::optional<Prefer> prefer_named(std::string_view name);

/// The index of the candidate to aim at among those within `range` of `from` (the edge counts),
/// or -1 when none is. Of equals, the first in the list.
int pick(Vec from, double range, const std::vector<Candidate>& candidates, Prefer prefer);

/// Where a shot from `from` at `speed` meets something at `at` moving at `velocity`, at the earliest
/// time it can; nothing when the shot can never catch it.
std::optional<Vec> lead(Vec from, double speed, Vec at, Vec velocity);

} // namespace living
