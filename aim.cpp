#include "aim.hpp"

#include <cmath>

namespace living {

std::string_view name_of(Prefer p) {
  switch (p) {
  case Prefer::First: return "first";
  case Prefer::Last: return "last";
  case Prefer::Nearest: return "nearest";
  case Prefer::Strongest: return "strongest";
  case Prefer::Weakest: return "weakest";
  }
  return "first";
}

std::optional<Prefer> prefer_named(std::string_view name) {
  for (const Prefer p : {Prefer::First, Prefer::Last, Prefer::Nearest, Prefer::Strongest, Prefer::Weakest})
    if (name_of(p) == name) return p;
  return std::nullopt;
}

int pick(Vec from, double range, const std::vector<Candidate>& candidates, Prefer prefer) {
  int best = -1;
  double best_score = 0;
  for (int i = 0; i < int(candidates.size()); ++i) {
    const Candidate& c = candidates[std::size_t(i)];
    const double dx = c.at.x - from.x, dy = c.at.y - from.y, d2 = dx * dx + dy * dy;
    if (d2 > range * range) continue;
    double score = 0; // higher is better
    switch (prefer) {
    case Prefer::First: score = c.progress; break;
    case Prefer::Last: score = -c.progress; break;
    case Prefer::Nearest: score = -d2; break;
    case Prefer::Strongest: score = c.strength; break;
    case Prefer::Weakest: score = -c.strength; break;
    }
    if (best < 0 || score > best_score) best = i, best_score = score;
  }
  return best;
}

std::optional<Vec> lead(Vec from, double speed, Vec at, Vec velocity) {
  // |at + velocity t - from| = speed t, for the least t >= 0.
  const double rx = at.x - from.x, ry = at.y - from.y;
  const double a = velocity.x * velocity.x + velocity.y * velocity.y - speed * speed;
  const double b = 2 * (rx * velocity.x + ry * velocity.y);
  const double c = rx * rx + ry * ry;
  double t = -1;
  if (std::abs(a) < 1e-12) {
    if (std::abs(b) > 1e-12) t = -c / b;
  } else {
    const double disc = b * b - 4 * a * c;
    if (disc >= 0) {
      const double s = std::sqrt(disc), t1 = (-b - s) / (2 * a), t2 = (-b + s) / (2 * a);
      const double lo = std::min(t1, t2), hi = std::max(t1, t2);
      t = lo >= 0 ? lo : hi;
    }
  }
  if (c == 0) t = 0;
  if (t < 0 || !std::isfinite(t)) return std::nullopt;
  return Vec{at.x + velocity.x * t, at.y + velocity.y * t};
}

} // namespace living
