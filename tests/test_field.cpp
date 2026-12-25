// The field played without a window, and what it looks up instead of working out held against working it out.
#include <zengine.hpp>

#include <zengine/rehearsal.hpp>

#include <tree.hpp>
#include <view.hpp>
#include <waves.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <memory>
#include <sstream>
#include <tuple>
#include <unordered_map>

// The cases below look at what the field works out for itself.
#define private public
#include "../field.cpp"
#undef private

namespace {

std::string the_view() {
  std::ifstream in(FIELD_ASSETS "/field.view", std::ios::binary);
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

/// The field in a rehearsal, handed its assets as a session hands them to a boxed one.
struct Play : Rehearsal<Camp> {
  explicit Play(bool files = true) {
    if (files) hand();
  }
  using RehearsalCore::tell;
  void hand() {
    msg::Files m;
    m.files.push_back({"field.view", as_bytes(the_view())});
    tell(m);
  }
  Field& field() { return *state<Field>(); }
  void begin(const std::string& the_map) {
    click("Start a run on " + the_map);
    step(2);
  }
  /// A click on the middle of a tile, of a map that is seen whole.
  void tile(int col, int row) { click(Vector2{24 + 56 * col + 28.0, 60 + 56 * row + 28.0}); }
  void hire(Key kind, int col, int row) {
    press(kind);
    tile(col, row);
    press(Key::Escape);
  }
};

/// A recruit's numbers worked out from nothing, as every one was in each step before they were kept.
living::Stats from_nothing(const Field& f, const Tower& t) {
  living::Stats s = f.trees[t.kind].apply(f.base_of(t.kind), t.taken);
  for (const std::string& id : t.gear)
    if (const int i = Field::item_named(id); i >= 0) s = living::apply(s, Field::item_effects()[std::size_t(i)]);
  double damage = 0, faster = 0, reach = 0, pierce = 0;
  for (const Tower& b : f.towers) {
    if (&b == &t || b.kind != banner_kind || Field::down(b)) continue;
    const living::Stats bs = f.trees[b.kind].apply(f.base_of(b.kind), b.taken);
    if (f.center_of(b).distance_to(f.center_of(t)) > Field::get(bs, "aura") * Field::tile + 1) continue;
    damage = std::max(damage, Field::get(bs, "aura_damage")), faster = std::max(faster, Field::get(bs, "aura_speed"));
    reach = std::max(reach, Field::get(bs, "aura_range")), pierce = std::max(pierce, Field::get(bs, "aura_pierce"));
  }
  s["damage"] *= 1 + damage, s["reload"] /= 1 + faster, s["range"] += reach, s["pierce"] += pierce;
  if (f.studied("drill")) s["damage"] *= 1.1;
  if (f.studied("medicine")) s["regen"] += 4;
  if (f.studied("march")) s["pace"] *= 1.25;
  if (f.haste_left > 0) s["reload"] /= 1.5, s["pace"] *= 1.5;
  if (const int rank = Field::rank_of(t); rank > 0) s["damage"] *= 1 + rank_damage * rank, s["hp"] *= 1 + 0.15 * rank;
  const auto wall = [&](int col, int row) {
    return std::ranges::any_of(f.walls, [&](const Wall& w) { return w.col == col && w.row == row && w.kind == wall_defense; });
  };
  if (const double more = f.rule("lookout"); more > 0 && (wall(t.col + 1, t.row) || wall(t.col - 1, t.row) || wall(t.col, t.row + 1) || wall(t.col, t.row - 1)))
    s["range"] *= 1 + more;
  return s;
}

/// How many recruits have other numbers than those worked out from nothing.
int others(const Field& f) {
  f.forget_stats();
  return int(std::ranges::count_if(f.towers, [&](const Tower& t) { return f.stats_of(t) != from_nothing(f, t); }));
}

/// How many tiles are said to hold another wall or building than a look through all of them finds.
int other_tiles(const Field& f) {
  int out = 0;
  for (int row = -1; row <= f.rows; ++row)
    for (int col = -1; col <= f.cols; ++col) {
      const auto w = std::ranges::find_if(f.walls, [&](const Wall& x) { return x.col == col && x.row == row; });
      const auto b = std::ranges::find_if(f.buildings, [&](const Building& x) { return col >= x.col && col <= x.col + 1 && row >= x.row && row <= x.row + 1; });
      out += f.defense_at({col, row}) != (w == f.walls.end() ? nullptr : &*w) || f.building_at({col, row}) != (b == f.buildings.end() ? nullptr : &*b);
    }
  return out;
}

} // namespace

ZEN_TEST("a run is played from the command to the keep's fall, and pays its stars") {
  Play p;
  ZEN_CHECK(p.sees("Stars 0") && p.sees("Foes: The Horde (F)"));
  p.begin("The bend");
  ZEN_CHECK(p.sees("Money 150") && p.sees("Wave 0 of 15, The Horde") && p.sees("1 Archer: 50"));
  p.hire(Key::Num1, 8, 3);
  p.hire(Key::Num1, 10, 6);
  ZEN_CHECK(p.sees("Money 50"));
  p.press(Key::Space);
  p.run(30);
  ZEN_CHECK(p.sees("Wave 1 of 15") && p.sees("Send wave (Space)") && p.sees("Keep 100"));
  for (int wave = 2; wave <= 15 && !p.sees("The keep fell"); ++wave) { // two archers do not hold for long
    p.press(Key::Space);
    for (int n = 0; n < 40 && !p.sees("Send wave (Space)") && !p.sees("The keep fell"); ++n) p.run(5);
  }
  ZEN_CHECK(p.sees("The keep fell"));
  const int held = p.field().held();
  p.click("Back to the command");
  p.step(2);
  ZEN_CHECK(held >= 1 && p.sees(std::format("Stars {}", held)) && p.sees(std::format("1 run, best {} waves", held)));
  ZEN_CHECK_SAME(p.trouble(), "");
}

ZEN_TEST("a run goes on through new code as it was") {
  Play p;
  p.begin("Crossroads");
  p.hire(Key::Num1, 8, 5);
  p.press(Key::Space);
  p.run(12);
  const std::string before = p.snapshot(), words = p.words();
  p.reload();
  p.hand();
  p.step(1);
  ZEN_CHECK_SAME(p.words(), words);
  p.recall(before);
  p.hand();
  p.run(5);
  const std::string on = p.snapshot();
  p.recall(before);
  p.run(5);
  ZEN_CHECK(p.snapshot() == on); // the same luck too
}

ZEN_TEST("the bar and the shop are there without its files, and those of its files when they come") {
  Play p(false); // as one with new code, in a box, or one that looks for them where another session had them
  p.begin("The bend");
  ZEN_CHECK(p.sees("Send wave (Space)") && p.sees("6 Warden: 60") && p.sees("Q Meteor") && !p.sees("no view"));
  p.click("Send wave (Space)");
  ZEN_CHECK(p.sees("Wave under way"));
  msg::Files changed;
  changed.files.push_back({"field.view", as_bytes(the_view() + "text \"{speed}, changed\" pin=middle\n")});
  p.tell(changed);
  p.step(1);
  ZEN_CHECK(p.sees("Speed x1 (F), changed") && p.sees("Wave under way"));
  ZEN_CHECK(std::ranges::any_of(p.notes(), [](const std::string& n) { return n.find("field.view: 53 part(s) built") != std::string::npos; }));
}

ZEN_TEST("what is kept of a recruit's numbers is what they are worked out to be, whatever changes them") {
  Play p;
  p.state<Camp>()->taken = {"walls", "stonework", "lookouts", "fletchers", "gunners", "frostwrights", "veterans", "heralds"};
  p.begin("Open ground");
  Field& f = p.field();
  f.money = 100000, f.lives = 100000, f.speed = 3;
  int seen = 0;
  const auto look = [&](const char* what) {
    seen += int(f.towers.size());
    if (const int n = others(f)) testing::failed(__FILE__, __LINE__, std::format("{} recruits have other numbers after {}", n, what));
  };
  for (int k = 0; k < 6; ++k) p.hire(Key(int(Key::Num1) + k), 6 + k % 3, 3 + k / 3);
  look("hiring");
  p.press(Key::Num7); // walls beside two of them
  p.tile(5, 3), p.tile(9, 4);
  p.press(Key::Escape);
  look("a wall beside it");
  for (int i = 0; i < 6; ++i) {
    f.selected = i;
    p.press(Key::U), p.press(i % 2 ? Key::I : Key::U), p.press(Key::U), p.press(Key::U);
    look("an upgrade");
  }
  f.money = 100000;
  f.raise(forge_building, {13, 1}), f.raise(sanctum_building, {13, 6}), f.raise(academy_building, {1, 1});
  for (int i = 0; i < 6; ++i) {
    f.selected = i;
    f.equip(i), f.equip(6 + i);
    look("gear");
    f.equip((i + 1) % 6); // another weapon in the place of the first
    look("other gear");
  }
  for (int i = 0; i < 4; ++i) f.study(i), look("a study");
  p.press(Key::Space);
  for (int n = 0; n < 60; ++n) {
    if (n == 10) p.press(Key::X); // haste
    if (n % 9 == 0) f.selected = 5, f.send_to({200 + 8.0 * n, 300}); // the warden walks, and who is near it changes
    if (n == 30) f.towers[0].kills += 100, f.towers[1].kills += 25; // ranks
    if (n == 40) f.towers[5].health = 0.001, f.bitten(f.towers[5], 1); // it falls, and lifts nobody
    p.step(15);
    look("a fight");
  }
  f.research.push_back("masters"), f.research.push_back("alchemists"); // as when the kept research is given back
  look("research");
  f.selected = 2;
  p.press(Key::S);
  look("one dismissed");
  ZEN_CHECK(seen > 400);
  ZEN_CHECK_SAME(p.trouble(), "");
}

ZEN_TEST("of foes that are as near the way out, a volley is for those that came first, on every system") {
  Play p;
  p.begin("Open ground");
  Field& f = p.field();
  f.money = 100000, f.lives = 100000;
  p.hire(Key::Num5, 6, 5);
  f.selected = 0;
  for (const Key k : {Key::U, Key::I, Key::U, Key::U}) p.press(k);
  ZEN_CHECK(f.towers.size() == 1 && std::ranges::find(f.towers[0].taken, "doom") != f.towers[0].taken.end()); // five at once
  f.towers[0].at = f.towers[0].goal; // it is at its post already
  p.press(Key::Space);
  f.enemies.clear(), f.shots.clear();
  // Three tiles with sixteen on each, one after the other: more than any library sorts by putting each in its place.
  for (int n = 0; n < 48; ++n) {
    f.add_enemy(Field::kind_named("grunt"), nullptr, 0, 0);
    Enemy& e = f.enemies.back();
    e.next_col = 5 + n % 3, e.next_row = 4, e.at = {24 + 56 * e.next_col + 28.0, 60 + 56 * e.next_row + 28.0}, e.health = e.most = 1e6;
  }
  double nearest = 1e300;
  for (const Enemy& e : f.enemies) nearest = std::min(nearest, f.remaining(e));
  std::vector<int> first;
  for (const Enemy& e : f.enemies)
    if (f.remaining(e) == nearest) first.push_back(e.id);
  ZEN_CHECK_SAME(first.size(), 16u);
  f.towers[0].cooldown = 0;
  for (int n = 0; n < 60 && f.shots.empty(); ++n) p.step(1);
  if (f.shots.size() != 5) return testing::failed(__FILE__, __LINE__, std::format("{} shots, and not five, by {}", f.shots.size(), p.words()));
  std::erase(first, f.shots.back().target); // the one it aims at itself is shot at last
  for (int n = 0; n < 4; ++n) ZEN_CHECK_SAME(f.shots[std::size_t(n)].target, first[std::size_t(n)]);
}

ZEN_TEST("what stands on a tile is what a look through all of it finds, also as walls are built, taken down and broken") {
  Play p;
  p.begin("Open ground");
  Field& f = p.field();
  f.money = 100000, f.lives = 100000, f.speed = 3;
  p.press(Key::Num7);
  for (int row = 0; row < 8; ++row) p.tile(3, row);
  for (int row = 2; row < 10; ++row) p.tile(7, row);
  p.press(Key::Num8), p.tile(9, 3), p.press(Key::Num9), p.tile(9, 4), p.press(Key::Num0), p.tile(9, 5);
  ZEN_CHECK_SAME(f.walls.size(), 19u);
  ZEN_CHECK_SAME(other_tiles(f), 0);
  p.press(Key::Num7);
  p.tile(3, 2), p.tile(7, 5); // clicked again, a wall is taken down
  ZEN_CHECK_SAME(f.walls.size(), 17u);
  ZEN_CHECK_SAME(other_tiles(f), 0);
  p.tile(3, 2), p.tile(7, 5);
  f.raise(barracks_building, {11, 2}), f.raise(infirmary_building, {12, 5});
  ZEN_CHECK_SAME(f.buildings.size(), 2u);
  ZEN_CHECK_SAME(other_tiles(f), 0);
  p.press(Key::Escape);
  p.press(Key::Space);
  p.run(1);
  const std::size_t stood = f.walls.size();
  const int sapper = Field::kind_named("sapper");
  for (int n = 0; n < 12; ++n) f.add_enemy(sapper, nullptr, 0, n);
  for (int n = 0; n < 60; ++n) {
    p.run(0.5);
    ZEN_CHECK_SAME(other_tiles(f), 0);
  }
  ZEN_CHECK(f.walls.size() < stood); // they broke through
  ZEN_CHECK_SAME(p.trouble(), "");
}

ZEN_TEST("who has never held a run is told what to do next, one step at a time, and later is not") {
  Play p;
  ZEN_CHECK(p.sees("Press Enter to begin.") && p.sees("Start a run on The bend (Enter)"));
  p.press(Key::Enter);
  p.step(2);
  ZEN_CHECK_SAME(p.field().map, 0);
  ZEN_CHECK(p.sees("press 1 for an Archer") && p.sees("8 grunts"));
  p.press(Key::Num1);
  p.step(1);
  ZEN_CHECK(p.sees("the ring is how far it shoots"));
  p.tile(8, 3);
  ZEN_CHECK(p.sees("Press 1 for one more"));
  p.hire(Key::Num1, 10, 6);
  p.step(1);
  ZEN_CHECK(p.sees("Now press Space"));
  p.press(Key::Space);
  p.step(1);
  ZEN_CHECK(p.sees("Each one that falls pays you"));
  p.run(30);
  ZEN_CHECK(p.sees("that is your first star") && p.sees("Keep 100"));
  p.tile(8, 3);
  p.press(Key::U);
  ZEN_CHECK(p.sees("Space sends the next wave"));
  p.click("Leave the run");
  p.step(2);
  ZEN_CHECK(p.sees("Start a run on The Realm (Enter)") && p.sees("1 run, best 1 wave"));
  p.press(Key::Enter);
  p.step(2);
  ZEN_CHECK_SAME(p.field().map, 4);
  ZEN_CHECK(!p.sees("press 1 for an Archer"));
  ZEN_CHECK(p.field().view_box().moved(p.field().cam).contains(p.field().exit_point)); // it begins at the keep
  ZEN_CHECK_SAME(p.trouble(), "");
}

ZEN_TEST("a recruit's panel leaves the powers in sight, with two upgrades on offer") {
  Play p;
  p.begin("The bend");
  Field& f = p.field();
  f.money = 10000;
  p.press(Key::Num5); // a mage: the most is said of it
  p.press(Key::U);
  p.step(2);
  ZEN_CHECK(f.offered(0) && f.offered(1));
  double lowest = 0, powers = 1e9;
  for (const Mark& m : p.marks()) {
    if (m.text == "Back to the recruits (Esc)") lowest = m.covers().bottom();
    if (m.text.starts_with("Q Meteor")) powers = m.covers().y;
  }
  ZEN_CHECK(lowest > 0 && lowest + 14 < powers);
}

/// Where a word stands over the edge of what it stands on, or a button over the edge of its panel: a line for each.
std::string over_the_edge(const Play& p) {
  std::string out;
  std::vector<const Mark*> fills;
  const auto under = [&](Rectangle r, const Mark* itself) { // the smallest one that its left end lies on
    const Mark* best = nullptr;
    const Vector2 at{r.x + 1, r.center().y};
    for (const Mark* f : fills)
      if (f != itself && f->covers().contains(at) && f->covers().width > r.width * 0.5 && (!itself || f->covers().height > r.height + 1) &&
          (!best || f->covers().width * f->covers().height < best->covers().width * best->covers().height))
        best = f;
    return best;
  };
  const auto over = [&](const Mark& m, const Mark* on, const std::string& what) {
    if (!on) return;
    const Rectangle r = m.covers(), b = on->covers();
    if (r.right() > b.right() + 0.5 || r.bottom() > b.bottom() + 0.5) out += std::format("  {} by {:.0f}, {:.0f}\n", what, r.right() - b.right(), r.bottom() - b.bottom());
  };
  std::string last;
  for (const Mark& m : p.marks()) {
    if (m.clip && *m.clip == Field::view_box()) continue; // what is drawn in the view ends at its edge
    if (m.clip) { // in a list that is scrolled: down it may go on, but not across
      if (m.covers().right() > m.clip->right() + 0.5) out += std::format("  \"{}\" in a list by {:.0f}\n", m.text, m.covers().right() - m.clip->right());
      continue;
    }
    if (m.kind == Mark::Kind::Fill && m.color.alpha > 100 && m.covers().width > 20) {
      over(m, under(m.covers(), &m), std::format("a box at {:.0f}, {:.0f}", m.covers().x, m.covers().y));
      fills.push_back(&m);
    } else if (m.kind == Mark::Kind::Text) {
      over(m, under(m.covers(), nullptr), "\"" + m.text + "\"");
    }
  }
  return out;
}

ZEN_TEST("every word stays in its panel, also late in a run, when the numbers are long") {
  std::string found;
  Play p;
  const auto look = [&](const std::string& what) {
    p.step(3);
    if (const std::string o = over_the_edge(p); !o.empty()) found += what + ":\n" + o;
  };
  Camp& c = *p.state<Camp>();
  look("the command, first");
  c.runs = 128, c.best = 214, c.stars = 9999, c.last_waves = 214, c.last_stars = 219, c.last_won = true;
  for (int foes = 0; foes < 6; ++foes) c.faction = foes, look(std::format("the command, foes {}", foes));
  c.taken = {"walls", "stonework"};
  p.begin("The Keep");
  Field& f = p.field();
  f.money = 1284500, f.lives = 12500;
  // No sanctum and no blizzard: with those the powers in the corner reach up under the panel of a chosen recruit.
  f.raise(forge_building, {13, 1}), f.raise(academy_building, {1, 1}), f.raise(barracks_building, {1, 6});
  for (int kind = 0; kind < 6; ++kind) p.hire(Key(int(Key::Num1) + kind), 5 + kind, 2);
  look("the recruits");
  f.building_tab = true, look("the buildings"), f.building_tab = false;
  f.wave = 218, f.endless = true;
  p.step(2);
  for (int kind = 0; kind < 6; ++kind) {
    Tower& t = f.towers[std::size_t(kind)];
    t.kills = 12840, t.dealt = 98765432, t.spent = 24000;
    f.selected = kind;
    for (int level = 0; level < 5; ++level) look(std::format("recruit {}, upgrade {}", kind, level)), f.take(level % 2 && f.offered(1) ? 1 : 0);
  }
  ZEN_CHECK_SAME(found, "");
}

ZEN_TEST("all that is heard is as loud as the tutorial and begins softly, and a crowd at the keep is no louder than one foe") {
  constexpr double tutorials = 0.16; // first-steps, `sing`
  Play p;
  Camp& c = *p.state<Camp>();
  c.stars = 9999;
  c.buy(0);
  c.taken = {"walls", "stonework", "meteors", "salvage", "overcharge", "blizzard"};
  p.begin("The Keep");
  Field& f = p.field();
  f.money = 100000, f.lives = 100000;
  f.raise(sanctum_building, {10, 1});
  ZEN_CHECK(f.has(sanctum_building));
  p.hire(Key::Num1, 5, 2);
  f.selected = 0, f.take(0);
  p.press(Key::Num7), p.tile(3, 3), p.press(Key::Escape);
  f.drop_meteor(f.exit_point), f.haste(), f.blizzard(), f.overcharge();
  p.step(1);
  std::string heard_from;
  for (const auto& s : p.sounds()) heard_from += std::format("{} ", s.from);
  ZEN_CHECK_SAME(heard_from, "520 260 300 440 200 900 500 1400 300 "); // all but the blow on the keep
  // Thirty foes at the keep at the greatest speed, each with its blow at another time.
  for (int n = 0; n < 30; ++n) f.add_enemy(0), f.enemies.back().sieging = true, f.enemies.back().health = 1e9, f.enemies.back().siege_wait = 0.07 * n;
  f.speed = 3;
  const int before = f.lives;
  double sounding = 0;
  int blows = 0, over_another = 0;
  for (int n = 0; n < 180; ++n, sounding -= 1.0 / 60) {
    const std::size_t had = p.sounds().size();
    p.step(1);
    for (std::size_t i = had; i < p.sounds().size(); ++i) ++blows, over_another += sounding > 0.001, sounding = p.sounds()[i].seconds;
  }
  ZEN_CHECK(before - f.lives > 100); // so many blows fell in these three seconds
  ZEN_CHECK(blows >= 10 && over_another == 0);
  int louder = 0, harsh = 0;
  for (const auto& s : p.sounds())
    louder += s.volume != tutorials, harsh += Tone::Wave(s.wave) != Tone::Wave::Sine && Tone::Wave(s.wave) != Tone::Wave::Triangle;
  ZEN_CHECK_SAME(louder, 0);
  ZEN_CHECK_SAME(harsh, 0); // a square clicks at every turn
  ZEN_CHECK_SAME(p.trouble(), "");
}
