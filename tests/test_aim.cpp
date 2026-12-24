// Choosing what to aim at, and leading a mover, against answers worked out by hand.

#include "aim.hpp"

#include <cmath>
#include <cstdio>

using namespace living;

static int failures = 0;
#define CHECK(...)                                                                                 \
  do {                                                                                             \
    if (!(__VA_ARGS__)) std::printf("FAILED line %d: %s\n", __LINE__, #__VA_ARGS__), ++failures;                       \
  } while (0)

static bool near(Vec a, Vec b) { return std::abs(a.x - b.x) < 1e-6 && std::abs(a.y - b.y) < 1e-6; }

int main() {
  // Four, from (0,0): 0 is out of range; 1 is nearest; 2 is furthest along; 3 is strongest.
  const std::vector<Candidate> c{
      {{200, 0}, 90, 50}, // out of range 100
      {{10, 0}, 20, 30},
      {{0, 60}, 80, 10},
      {{60, 80}, 50, 70}, // exactly 100 away: the edge counts
  };
  CHECK(pick({0, 0}, 100, c, Prefer::First) == 2);
  CHECK(pick({0, 0}, 100, c, Prefer::Last) == 1);
  CHECK(pick({0, 0}, 100, c, Prefer::Nearest) == 1);
  CHECK(pick({0, 0}, 100, c, Prefer::Strongest) == 3);
  CHECK(pick({0, 0}, 100, c, Prefer::Weakest) == 2);
  CHECK(pick({0, 0}, 5, c, Prefer::First) == -1);
  CHECK(pick({0, 0}, 100, {}, Prefer::First) == -1);
  // Of equals, the first.
  CHECK(pick({0, 0}, 100, {{{1, 0}, 5, 1}, {{2, 0}, 5, 1}}, Prefer::First) == 0);

  CHECK(prefer_named("strongest") == Prefer::Strongest);
  CHECK(!prefer_named("loudest"));
  CHECK(name_of(Prefer::Nearest) == "nearest");

  // Standing still: aim where it is.
  CHECK(near(*lead({0, 0}, 10, {30, 40}, {0, 0}), {30, 40}));
  // Crossing at 3 across, shot at 5: from (0,0) to one at (0,40) moving (3,0). |(3t,40)| = 5t, t=10.
  CHECK(near(*lead({0, 0}, 5, {0, 40}, {3, 0}), {30, 40}));
  // Running away faster than the shot: never.
  CHECK(!lead({0, 0}, 5, {0, 40}, {0, 6}));
  // As fast as the shot, coming straight at it: meets halfway.
  CHECK(near(*lead({0, 0}, 5, {0, 40}, {0, -5}), {0, 20}));
  // Already there.
  CHECK(near(*lead({7, 7}, 5, {7, 7}, {3, 3}), {7, 7}));

  if (failures) return 1;
  std::printf("aim: all passed\n");
  return 0;
}
