// The field: a tower defense. Foes come in waves and walk to the way out; towers built beside
// their way shoot them; each that gets out costs lives. Built on core/grid (the board, and the
// flow foes walk down), core/waves (what comes when), core/aim (what a tower shoots at) and
// core/tree (what a tower becomes, and the research every run begins with).
//
// The game begins in the command (Camp), where stars won in runs buy research; a run is a Field
// put over it, on a map chosen there, and ends back there. On The bend foes keep to a set path; on
// Open ground they walk any free tile, and the towers and walls built there make their way.
//
// Keys in a run: 1 2 3 pick a tower to build, 4 a wall (open ground; a click on a wall with it
// takes the wall down), a click builds on a free tile; a click on a tower selects it; U and I take
// its first and second upgrade on offer, S sells, T changes what it aims at; Space sends the next
// wave; F goes faster (x1, x2, x3); Q aims a meteor (a click drops it), W and E cast blizzard and
// overcharge once researched; Escape lets go. In the command: a click takes research, Enter
// starts a run on The bend. F9 gives 500 money in a run and 10 stars in the command, said in the
// notes, for trying things.
#include "aim.hpp"

#include <zengine.hpp>
#include <zengine/grid.hpp>

#include <tree.hpp>
#include <view.hpp>
#include <waves.hpp>

#include <field_view.hpp> // assets/field.view as this was built with it (CMakeLists.txt)

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <array>
#include <format>
#include <tuple>
#include <unordered_map>

using namespace zen;

// ---- what there is: changed here, and the running game takes it at its next build ----

struct EnemyKind {
  const char* name;
  double health, speed; ///< speed in tiles a second
  int bounty, armor;    ///< armor is taken from each hit, down to one
  double radius;        ///< in tiles
  Color color;
  const char* says = "";
  int lives = 1;               ///< what it costs if it gets through
  double shield = 0;           ///< takes hits first; comes back when left alone
  bool flies = false;          ///< straight over, not along the path; only towers that hit air reach it
  bool boss = false;           ///< cannot be frozen, slowed half as much, faster below half health
  double heals = 0;            ///< now and then, this share of their most to the foes around it
  const char* splits = "";     ///< the kind it bursts into when it falls
  int split_count = 0;
  bool leaps = false;          ///< now and then over a wall or tower, where that cuts the way short
  double bite = 8;             ///< damage a second to a recruit it is held by; a boss's to each it tramples
  const char* brood = "";      ///< the kind it leaves behind as it walks (a broodmother's swarm, a lich's dead)
  int brood_count = 0;
  double brood_every = 0;      ///< seconds between broods
  bool rises = false;          ///< it stands again once after it falls, at half its health
  double shoots = 0;           ///< damage it shoots at a recruit in reach (a crossbowman), every shot_every s
  double shot_reach = 0, shot_every = 0;
  double haunts = 0;           ///< damage a second to each recruit it passes close by (a wraith)
  int role = 0;                ///< a `Role`: a raider slips past heroes for the keep; a brawler goes for the
                               ///< heroes near it; an assassin hunts the weakest hero; a sapper breaks walls
  int pattern = 0;             ///< its shots at recruits: 1 aimed (a burst at the nearest), 2 a ring, 3 a spiral
  int pattern_shots = 0;       ///< bullets a burst or ring; a spiral's are one at a time
  double pattern_every = 0, pattern_damage = 0, pattern_reach = 0; ///< seconds; each bullet; tiles (aimed)
};

constexpr std::array enemy_kinds{
    EnemyKind{.name = "grunt", .health = 60, .speed = 1.1, .bounty = 5, .armor = 0, .radius = 0.22,
              .color = Color::hex(0xc8644a), .bite = 8},
    EnemyKind{.name = "runner", .health = 28, .speed = 2.0, .bounty = 4, .armor = 0, .radius = 0.17,
              .color = Color::hex(0xe8c840), .says = "fast and frail", .bite = 5},
    EnemyKind{.name = "brute", .health = 240, .speed = 0.65, .bounty = 14, .armor = 4, .radius = 0.32,
              .color = Color::hex(0x8a4a9a), .says = "armor 4: small hits do little", .lives = 2, .bite = 20, .role = 1},
    EnemyKind{.name = "swarm", .health = 12, .speed = 1.5, .bounty = 1, .armor = 0, .radius = 0.13,
              .color = Color::hex(0x60c060), .says = "many and small", .bite = 3},
    EnemyKind{.name = "bat", .health = 40, .speed = 1.35, .bounty = 6, .armor = 0, .radius = 0.18,
              .color = Color::hex(0x6a78b8), .says = "flies over; cannons miss it", .flies = true, .bite = 0},
    EnemyKind{.name = "knight", .health = 70, .speed = 0.9, .bounty = 9, .armor = 1, .radius = 0.24,
              .color = Color::hex(0xb8c0d0), .says = "a shield that comes back", .shield = 70, .bite = 12, .role = 1},
    EnemyKind{.name = "blob", .health = 130, .speed = 0.8, .bounty = 6, .armor = 0, .radius = 0.3,
              .color = Color::hex(0x48a868), .says = "bursts into four swarm", .splits = "swarm", .split_count = 4, .bite = 10},
    EnemyKind{.name = "mender", .health = 80, .speed = 0.9, .bounty = 10, .armor = 0, .radius = 0.22,
              .color = Color::hex(0xf0ecc8), .says = "heals the foes near it", .heals = 0.12, .bite = 4},
    EnemyKind{.name = "leaper", .health = 50, .speed = 1.0, .bounty = 7, .armor = 0, .radius = 0.21,
              .color = Color::hex(0xd89a38), .says = "leaps a wall or tower where the maze turns back", .leaps = true, .bite = 7},
    EnemyKind{.name = "colossus", .health = 1400, .speed = 0.45, .bounty = 120, .armor = 6, .radius = 0.46,
              .color = Color::hex(0x9a2a2a), .says = "never frozen; angry when hurt; tramples", .lives = 8, .boss = true, .bite = 45},
    // The Horde's own.
    EnemyKind{.name = "ravager", .health = 150, .speed = 1.3, .bounty = 9, .armor = 2, .radius = 0.27,
              .color = Color::hex(0xb83030), .says = "fast, armored, and bites hard", .bite = 25, .role = 1},
    EnemyKind{.name = "cutthroat", .health = 70, .speed = 1.7, .bounty = 8, .armor = 0, .radius = 0.2,
              .color = Color::hex(0x3a3a44), .says = "hunts your weakest hero", .bite = 28, .role = 2},
    EnemyKind{.name = "sapper", .health = 100, .speed = 0.9, .bounty = 9, .armor = 1, .radius = 0.24,
              .color = Color::hex(0x8a6a3a), .says = "breaks walls to open a way", .bite = 8, .role = 3},
    // The Swarm's mother.
    EnemyKind{.name = "broodmother", .health = 900, .speed = 0.5, .bounty = 100, .armor = 3, .radius = 0.44,
              .color = Color::hex(0x406a30), .says = "never frozen; leaves swarm behind as she walks", .lives = 8,
              .boss = true, .bite = 30, .brood = "swarm", .brood_count = 3, .brood_every = 5},
    // The Order's own.
    EnemyKind{.name = "crossbowman", .health = 55, .speed = 0.9, .bounty = 8, .armor = 1, .radius = 0.21,
              .color = Color::hex(0xa09080), .says = "shoots your recruits from afar", .bite = 6, .role = 1, .pattern = 1, .pattern_shots = 1,
              .pattern_every = 2.0, .pattern_damage = 5, .pattern_reach = 2.0},
    EnemyKind{.name = "paladin", .health = 1000, .speed = 0.45, .bounty = 110, .armor = 4, .radius = 0.45,
              .color = Color::hex(0xe0d090), .says = "never frozen; shielded, and heals those near", .lives = 8,
              .shield = 300, .boss = true, .heals = 0.06, .bite = 40},
    // The Froth (after Bubble Tanks): bubbles of every size, each with a pattern, popping into less.
    EnemyKind{.name = "fizz", .health = 14, .speed = 2.2, .bounty = 1, .armor = 0, .radius = 0.11,
              .color = Color::hex(0x9fe8ff), .says = "tiny and quick", .bite = 3},
    EnemyKind{.name = "lancer", .health = 60, .speed = 1.8, .bounty = 6, .armor = 0, .radius = 0.18,
              .color = Color::hex(0xa0f0e0), .says = "quick; fires bursts of three at your recruits", .bite = 5, .role = 2, .pattern = 1,
              .pattern_shots = 3, .pattern_every = 2.5, .pattern_damage = 3, .pattern_reach = 2.5},
    EnemyKind{.name = "bubbler", .health = 90, .speed = 1.2, .bounty = 5, .armor = 0, .radius = 0.25,
              .color = Color::hex(0x60c8f0), .says = "shoots a ring around it; pops into two fizz", .splits = "fizz",
              .split_count = 2, .bite = 8, .role = 1, .pattern = 2, .pattern_shots = 6, .pattern_every = 3, .pattern_damage = 4},
    EnemyKind{.name = "spinner", .health = 220, .speed = 0.75, .bounty = 10, .armor = 1, .radius = 0.34,
              .color = Color::hex(0x3a90d0), .says = "slow; spins out a spiral; pops into two bubblers", .splits = "bubbler",
              .split_count = 2, .bite = 14, .pattern = 3, .pattern_shots = 1, .pattern_every = 0.3, .pattern_damage = 3},
    EnemyKind{.name = "behemoth", .health = 900, .speed = 0.4, .bounty = 120, .armor = 3, .radius = 0.5,
              .color = Color::hex(0x2060a0), .says = "never frozen; great rings of bubbles; pops into three spinners",
              .lives = 8, .boss = true, .splits = "spinner", .split_count = 3, .bite = 35, .pattern = 2, .pattern_shots = 12,
              .pattern_every = 3, .pattern_damage = 6},
    // The Restless.
    EnemyKind{.name = "skeleton", .health = 40, .speed = 1.0, .bounty = 5, .armor = 0, .radius = 0.2,
              .color = Color::hex(0xd8d4c0), .says = "rises once again after it falls", .bite = 7, .rises = true},
    EnemyKind{.name = "ghoul", .health = 70, .speed = 1.4, .bounty = 5, .armor = 0, .radius = 0.22,
              .color = Color::hex(0x7a8a60), .says = "fast, and bites hard", .bite = 14, .role = 1},
    EnemyKind{.name = "wraith", .health = 50, .speed = 1.45, .bounty = 7, .armor = 0, .radius = 0.2,
              .color = Color::hex(0x9ab0d0), .says = "flies over walls, and saps the recruits it passes", .flies = true,
              .bite = 0, .haunts = 6, .role = 2},
    EnemyKind{.name = "lich", .health = 1200, .speed = 0.45, .bounty = 110, .armor = 3, .radius = 0.45,
              .color = Color::hex(0x6a3a8a), .says = "never frozen; raises the dead around it", .lives = 8, .boss = true,
              .bite = 35, .brood = "skeleton", .brood_count = 3, .brood_every = 6},
};

// A tower's numbers, by name. Every tower has every one; a tree's `does` changes them.
//   damage, range (tiles), reload (seconds), shot_speed (tiles a second), splash (tiles, 0: one foe)
//   air: 1 if it can hit what flies; slow (0 to 1) for slow_time seconds; brittle: a slowed foe
//   takes that much more from every hit; freeze: seconds a foe stands still (then it cannot be
//   frozen again for a while); pierce: armor ignored; chain: foes a bolt leaps on to; focus: each
//   shot at the same foe hits that much harder than the last; burn: damage a second on the ground
//   where a shell lands, for burn_time; shards: small shots a shell bursts into (they hit air)
//   And, for the kinds and paths after the first three (Warcraft III's tower defense maps gave the
//   ideas): poison: damage a second per stack, ignoring armor, for poison_time, up to poison_stacks
//   stacks; spread: tiles a poisoned foe's venom reaches when it falls; magic: armor ignored
//   wholly; shield_mult: a hit counts so many times against a shield; shield_stop: seconds a
//   shield stays down; mark: every hit on a marked foe so much harder, for mark_time; stun and
//   stun_chance: seconds stood still, and how often; shred: armor stripped for good each hit;
//   air_mult and boss_mult: damage against fliers and bosses; knock and knock_chance: tiles a foe
//   is thrown back along its way, and how often; multishot: foes shot at once; crit and
//   crit_mult: how often a hit strikes true, and how much harder; gold: money for each foe the
//   tower fells; support: it does not shoot (a banner); aura_*: what a banner gives the towers in
//   its range (damage, speed, range, pierce) and the foes that fall there (gold); income: money a
//   wave held.
//   And, as recruits (the towers became recruits that walk, as in an RTS): hp: its health; ward:
//   the share of a bite it turns; block: foes on foot it holds back at once; pace: tiles a second;
//   regen: health a second back when no foe is at it; aura: the reach of what a warden gives.
//   And its skill, a passive attack in a pattern of its own (after Bubble Tanks), cast by itself
//   every skill_every seconds when a foe is in reach: skill 1 a fan of skill_shots (a barrage), 2 a
//   ring of them (a burst, a nova), 3 a spiral of them, 4 a beam held on one foe for 3 s, 5 blades
//   (skill_shots of them) turning about it for 4 s, 6 bubbles (skill_shots of them) swinging out and
//   through it along turning axes for 5 s, the arcane pattern; skill_mult: their damage, of its own.
//   And its default attack's pattern, which an item (a weapon) may change: attack 0 a shot; 1 a fan
//   and 2 a ring of attack_shots; 3 a spiral of them; 4 a beam held on its foe; 6 a bubble; 7 a
//   lance through every foe in its line; attack_mult: their damage, of its own.
constexpr const char* common_base = "splash=0, air=1, slow=0, slow_time=1.6, brittle=0, freeze=0, pierce=0, chain=0, "
                                    "focus=0, burn=0, burn_time=2.5, shards=0, poison=0, poison_time=4, "
                                    "poison_stacks=1, spread=0, magic=0, shield_mult=1, shield_stop=0, mark=0, "
                                    "mark_time=3, stun=0, stun_chance=0, shred=0, air_mult=1, boss_mult=1, knock=0, "
                                    "knock_chance=0, multishot=1, crit=0, crit_mult=2, gold=0, support=0, "
                                    "aura=0, aura_damage=0, aura_speed=0, aura_range=0, aura_pierce=0, aura_gold=0, income=0, "
                                    "hp=80, ward=0, block=1, pace=1.6, regen=3, skill=0, skill_every=8, skill_shots=0, skill_mult=1, "
                                    "attack=0, attack_shots=1, attack_mult=1";

struct TowerKind {
  const char* name;
  int cost;
  const char* base; ///< its numbers, as `core/tree` effects
  const char* tree; ///< what it becomes, a `core/tree`
  Color color;
};

// Each kind grows as Tabula Rasa's classes do: a first upgrade for all; then a class, one of two;
// then an elite of that class, one of two; then the elite's mastery. Four ends to each kind, each
// with a purpose of its own, though some share a means (stuns, marks, stripped armor).
constexpr std::array tower_kinds{
    TowerKind{"Archer", 50, "damage=11, range=2.6, reload=0.45, shot_speed=9, hp=70, skill=1, skill_every=6, skill_shots=7",
              R"(sharp: Sharp bolts | cost 35 | does damage*1.4 | says Each bolt hits harder
marksman: Marksman | cost 55 | after sharp | branch class | does range+0.5, damage*1.3 | says Class: one foe at a time, from farther
sniper: Sniper | cost 115 | after marksman | branch marksman | does range*1.6, damage*2.4, reload*1.8, pierce+6, shot_speed*2, boss_mult*1.3 | says Far, heavy shots through armor; bosses fear it
deadeye: Deadeye | cost 170 | after sniper | does damage*1.4, focus+0.25, crit+0.15 | says Each shot at one foe harder; some strike true
hunter: Hunter | cost 115 | after marksman | branch marksman | does air_mult*2, reload*0.7, shot_speed*1.5 | says Twice the damage to fliers, and quick
falconer: Falconer | cost 170 | after hunter | does skill_shots+5, multishot+2, air_mult*1.25 | says Three shots at once; a barrage of twelve
storm: Stormcaller | cost 55 | after sharp | branch class | does chain+1, damage*1.05 | says Class: bolts leap on to another foe
tempest: Tempest | cost 115 | after storm | branch storm | does chain+2, reload*0.85 | says Two leaps more
maelstrom: Maelstrom | cost 170 | after tempest | does skill_every*0.7, chain+2, reload*0.8 | says Two more, and faster still; the barrage comes sooner
thunder: Thunderhead | cost 115 | after storm | branch storm | does stun+0.5, stun_chance+0.2, damage*1.2 | says A fifth of hits stun for half a second
thunderlord: Thunderlord | cost 170 | after thunder | does stun_chance+0.15, chain+1, damage*1.3 | says Stuns more often, and leaps once more
)",
              Color::hex(0x9fb4d8)},
    TowerKind{"Grenadier", 90, "damage=28, range=2.3, reload=1.4, splash=0.9, shot_speed=5, air=0, hp=100, ward=0.1, skill=2, skill_every=8, skill_shots=10, skill_mult=0.5",
              R"(bore: Wide bore | cost 60 | does splash*1.3, damage*1.2 | says Bigger blasts
artillery: Artillery | cost 65 | after bore | branch class | does range+0.6, damage*1.25 | says Class: farther and heavier
mortar: Mortar | cost 125 | after artillery | branch artillery | does range*1.7, splash*1.3, burn+10, reload*1.2 | says Across the board; the ground burns
napalm: Napalm | cost 180 | after mortar | does skill_shots+6, burn*2.2, burn_time+1.5 | says Hotter fire that burns longer; a burst of sixteen
siege: Siege gun | cost 125 | after artillery | branch artillery | does damage*2.2, splash*0.7, shred+1, boss_mult*1.5 | says Each hit strips a point of armor for good; bosses fear it
breaker: Breaker | cost 180 | after siege | does shred+1, damage*1.4 | says Two points of armor a hit, and harder
demolisher: Demolisher | cost 65 | after bore | branch class | does reload*0.8, splash*1.15 | says Class: faster shells
cluster: Cluster shells | cost 125 | after demolisher | branch demolisher | does shards+5 | says Five shards, which hit fliers too
barrage: Barrage | cost 180 | after cluster | does skill_every*0.7, reload*0.65, shards+3 | says Faster, with eight shards; the burst comes sooner
concussion: Concussion | cost 125 | after demolisher | branch demolisher | does knock+1, knock_chance+0.25, stun+0.3, stun_chance+0.25 | says Blasts throw foes back down the way
quake: Quake | cost 180 | after concussion | does knock+1, splash*1.4, stun_chance+0.15 | says Two tiles back, and wider
)",
              Color::hex(0xd89a50)},
    TowerKind{"Frostcaller", 70, "damage=4, range=2.0, reload=0.9, splash=0.6, slow=0.45, shot_speed=7, hp=70, skill=2, skill_every=7, skill_shots=12",
              R"(chill: Deep chill | cost 45 | does slow+0.15, slow_time+0.8 | says Slows more, for longer
glacier: Glacier | cost 55 | after chill | branch class | does freeze+0.6 | says Class: freezes foes still for a moment
permafrost: Permafrost | cost 115 | after glacier | branch glacier | does freeze+0.6, splash*1.4 | says Longer and wider freezes
absolute: Absolute zero | cost 170 | after permafrost | does freeze+0.4, range+0.6, splash*1.2 | says Farther, wider and longer
avalanche: Avalanche | cost 115 | after glacier | branch glacier | does splash*1.8, range+0.8, reload*0.8 | says Cold over a wide field
whiteout: Whiteout | cost 170 | after avalanche | does skill_shots+8, splash*1.3, slow+0.1, slow_time+1.5 | says Wider, and the cold stays; a nova of twenty
shard: Shardcaster | cost 55 | after chill | branch class | does brittle+0.3, damage*3 | says Class: chilled foes take 30% more
shatter: Shatter | cost 115 | after shard | branch shard | does brittle+0.4, damage*2.5 | says 70% more, and hard ice
sunder: Sunder | cost 170 | after shatter | does brittle+0.3, mark+0.15 | says And every hit on them, from any tower, 15% harder
icicle: Icicle | cost 115 | after shard | branch shard | does splash*0, damage*4, pierce+8, range+0.8, reload*0.8 | says Ice lances through armor
spear: Glacial spear | cost 170 | after icicle | does damage*1.8, chain+2 | says Lances that pass on to two more
)",
              Color::hex(0x80d8e8)},
    TowerKind{"Alchemist", 65, "damage=3, range=2.3, reload=0.8, poison=6, poison_time=4, poison_stacks=3, shot_speed=8, hp=85, skill=3, skill_every=8, skill_shots=16",
              R"(potent: Potent venom | cost 45 | does poison*1.4 | says Stronger venom
plague: Plague | cost 60 | after potent | branch class | does splash+0.7 | says Class: venom splashes on all near
pestilence: Pestilence | cost 115 | after plague | branch plague | does spread+1.3, poison*1.3 | says The fallen pass their venom on
blight: Blight | cost 170 | after pestilence | does skill_shots+10, spread+0.5, poison_stacks+2 | says Wider, and it builds higher; a spiral of twenty-six
miasma: Miasma | cost 115 | after plague | branch plague | does slow+0.25, slow_time+2, splash*1.3 | says A choking cloud: it slows as it poisons
pall: Pall | cost 170 | after miasma | does splash*1.3, mark+0.15, mark_time+2 | says And marks: every hit on them 15% harder
toxin: Toxin | cost 60 | after potent | branch class | does poison_stacks+3, reload*0.75 | says Class: stacks build higher, faster
neuro: Neurotoxin | cost 115 | after toxin | branch toxin | does stun+0.6, stun_chance+0.15, poison*1.3 | says Some hits seize the foe
paralysis: Paralysis | cost 170 | after neuro | does stun_chance+0.15, poison_stacks+2 | says More often, and deeper
corrosive: Corrosive | cost 115 | after toxin | branch toxin | does shred+1, poison*1.4 | says Eats a point of armor each hit, for good
acid: Acid | cost 170 | after corrosive | does shred+1, poison*1.5, damage*4 | says Two points, and it burns
)",
              Color::hex(0x7ccf5a)},
    TowerKind{"Mage", 85, "damage=30, range=3.0, reload=1.6, magic=1, shield_mult=2.5, shot_speed=11, hp=65, skill=6, skill_every=8, skill_shots=3, skill_mult=1",
              R"(crystal: Focusing crystal | cost 55 | does damage*1.4 | says Harder bolts
sorcerer: Sorcerer | cost 70 | after crystal | branch class | does damage*1.4, reload*0.85 | says Class: raw power
arcanist: Arcanist | cost 140 | after sorcerer | branch sorcerer | does damage*2, boss_mult*1.5, range+0.5 | says Great bolts that bosses dread
archmage: Archmage | cost 205 | after arcanist | does skill_mult*1.5, damage*1.5, crit+0.2, crit_mult+1 | says A fifth of bolts strike threefold; bubbles half again as strong
disruptor: Disruptor | cost 140 | after sorcerer | branch sorcerer | does shield_mult*2, shield_stop+4, splash+0.5 | says Shields burst, and stay down
nullifier: Nullifier | cost 205 | after disruptor | does skill_every*0.7, shield_mult*1.5, splash*1.6, reload*0.7 | says Wider and faster; the bubbles come sooner
enchanter: Enchanter | cost 70 | after crystal | branch class | does mark+0.15, mark_time+3, reload*0.8 | says Class: marks foes, every hit on them 15% harder
hexer: Hexer | cost 140 | after enchanter | branch enchanter | does mark+0.15, multishot+2 | says Marks three at once, 30% harder
doom: Doom | cost 205 | after hexer | does mark+0.15, multishot+2, mark_time+2 | says Five at once, 45% harder
warp: Warp | cost 140 | after enchanter | branch enchanter | does knock+3, knock_chance+0.3 | says Sends foes back down the way
rift: Rift | cost 205 | after warp | does knock+2, knock_chance+0.15, reload*0.75 | says Farther back, more often
)",
              Color::hex(0xb070ff)},
    TowerKind{"Warden", 60, "damage=9, range=0.9, reload=0.8, shot_speed=14, air=0, aura=1.6, aura_damage=0.1, hp=220, ward=0.25, block=3, pace=1.3, skill=5, skill_every=9, skill_shots=4, skill_mult=1.5",
              R"(standard: Raised standard | cost 40 | does aura_damage+0.05, aura+0.4 | says Farther, and a little stronger
warlord: Warlord | cost 55 | after standard | branch class | does aura_damage+0.1 | says Class: towers near hit harder
warcry: War cry | cost 105 | after warlord | branch warlord | does aura_speed+0.2 | says And fire 20% faster
hymn: Battle hymn | cost 160 | after warcry | does skill_shots+2, aura_speed+0.15, aura_damage+0.1 | says Faster and harder still; six blades turn about it
watch: Watchtower | cost 105 | after warlord | branch warlord | does aura_range+0.5 | says Towers near reach half a tile farther
beacon: Beacon | cost 160 | after watch | does aura_range+0.4, aura+0.8 | says Farther still, over a wider field
quarter: Quartermaster | cost 55 | after standard | branch class | does aura_gold+0.25 | says Class: foes that fall near pay a quarter more
treasury: Treasury | cost 105 | after quarter | branch quarter | does income+20 | says 20 money each wave held
mint: Mint | cost 160 | after treasury | does income+30, aura_gold+0.15 | says 50 a wave, and more for the fallen
armory: Armory | cost 105 | after quarter | branch quarter | does aura_pierce+2 | says Towers near ignore 2 armor
forge: Forge | cost 160 | after armory | does skill_mult*1.5, aura_pierce+2, aura_damage+0.1 | says 4 armor, and harder; its blades half again as sharp
)",
              Color::hex(0xe8c860)},
};

// The look a class or elite gives its tower: a ring of its own color, the elite's over the class's.
static Color accent_of(std::string_view id) {
  static constexpr std::pair<std::string_view, std::uint32_t> accents[]{
      {"marksman", 0xff9a8a}, {"sniper", 0xff6a5a},  {"hunter", 0x8aff8a},      {"storm", 0xb48cff},
      {"tempest", 0x9a7aff},  {"thunder", 0xffe85a}, {"artillery", 0xffb070},  {"mortar", 0xff8a30},
      {"siege", 0xc0c0c0},    {"demolisher", 0xffd070}, {"cluster", 0xffe060}, {"concussion", 0xa0e0ff},
      {"glacier", 0xf4ffff},  {"permafrost", 0xd8f8ff}, {"avalanche", 0xa8e8ff}, {"shard", 0xf0a0ff},
      {"shatter", 0xe070ff},  {"icicle", 0x70c0ff},  {"plague", 0xa0ff60},     {"pestilence", 0x60c040},
      {"miasma", 0xc0e080},   {"toxin", 0x40ff90},   {"neuro", 0xffff70},       {"corrosive", 0xd0ff40},
      {"sorcerer", 0xd090ff}, {"arcanist", 0xff70ff}, {"disruptor", 0x90b8ff},  {"enchanter", 0xff90c0},
      {"hexer", 0xff5070},    {"warp", 0x60ffe0},    {"warlord", 0xff6040},     {"warcry", 0xff3020},
      {"watch", 0x80c0ff},    {"quarter", 0xffe070}, {"treasury", 0xfff0a0},    {"armory", 0xb0b0c0}};
  for (const auto& [name, hex] : accents)
    if (name == id) return Color::hex(hex);
  return Color::hex(0xffffff);
}

constexpr const char* wave_text = R"(
wave: 8 grunt every 1.1
wave: 12 runner every 0.7
wave: 10 grunt every 0.9; 3 brute every 2.5 after 4
wave: 30 swarm every 0.3
wave: 7 bat every 1.2; 8 grunt every 1 after 2
wave: 7 knight every 1.4; 6 runner every 0.5 after 3; 5 leaper every 1 after 5
wave: 6 blob every 2; 10 grunt every 0.8 after 1
wave: 8 brute every 1.8; 3 mender every 4 after 2
wave: 24 grunt every 0.5; 24 swarm every 0.22 after 5; 10 bat every 0.7 after 4
wave: 1 colossus every 1; 14 runner every 0.45 after 3; 6 knight every 1.2 after 6
wave: 14 knight every 0.8; 5 mender every 2.5 after 2; 10 leaper every 0.6 after 4
wave: 14 blob every 1; 16 bat every 0.6 after 4
wave: 22 runner every 0.3; 10 brute every 1.2 after 3; 5 mender every 2.5 after 5
wave: 50 swarm every 0.15; 16 knight every 0.7 after 2; 14 bat every 0.5 after 4
wave: 2 colossus every 7; 16 brute every 1 after 3; 26 runner every 0.35 after 6; 6 mender every 2 after 8
rest 8
)";

constexpr double freeze_guard = 2.5;   ///< seconds after a freeze before a foe can be frozen again
constexpr double heal_every = 2.5;     ///< seconds between a mender's heals
constexpr double heal_reach = 1.6;     ///< tiles
constexpr double shield_rest = 2.0;    ///< seconds unhit before a shield comes back
constexpr double shield_return = 0.25; ///< share of a full shield back each second after that

// ---- the maps: 16 by 10 tiles ----
// '.' ground to build on, '=' path, 'x' rock, 'A' where foes come in, 'B' where they leave (both
// on the board's left and right edges). On open ground foes walk any tile not built on or rock,
// so towers and walls make their way; a build that would close it is refused.
struct MapKind {
  const char* name;
  const char* says;
  bool open;
  const char* text; ///< its rows, one a line: '.' ground, '=' path, 'x' rock, 'w' water, 'A' a gate, 'K' the keep
  int money = 0; ///< more to begin with, on a map whose way must be built
};

constexpr std::array maps{
    MapKind{"The bend", "a set path that passes the middle twice", false,
            R"(
................
................
A=========......
.........=......
.........=......
.........=......
.........=......
.........======B
................
................
)"},
    MapKind{"Open ground", "no path: walls make the maze, and recruits may stand on them; 150 more to begin", true,
            R"(
................
....x...........
..........x.....
................
A..............B
................
.....x..........
...........x....
................
................
)", 150},
    MapKind{"Crossroads", "two ways in that meet in the middle; the waves split between them", false,
            R"(
................
A=======........
.......=........
.......=........
.......======...
.......=....=...
.......=....=...
.......=....===B
A=======........
................
)"},
    MapKind{"The Keep", "your keep in the middle, gates on every side: defenses choose the way foes come; 150 more to begin",
            true,
            R"(
........A.......
..x..........x..
................
.....x....x.....
A......KK......A
.......KK.......
.....x....x.....
................
..x..........x..
.......A........
)", 150},
    MapKind{"The Realm", "four times as wide and tall: rivers with fords, forests, gates on every side; the camera pans (arrows, Home, the map in the corner); 400 more to begin",
            true, R"(
.............ww.....A.......................A....ww.............
...x..x......ww..................................ww.............
..xx..x......ww..................................ww.............
...x.........ww.........................xx.x.....ww.............
..x.x........ww...............xx.................ww.............
.............ww............x......................ww............
..............ww...........x.xx...................ww............
.............................x....................ww............
...........................xx.....................ww............
..............wwx....xx..x.xx.x...................ww............
A.............ww.........x...x...................ww............A
..............ww.........x.xxx...................ww.....x.......
.............ww......x...x..x.xx.................ww.....x.......
.............ww.x....x.x..................................x.....
.............ww..............x.x.......................x........
.............ww.......................x..x........ww......x.....
.......x.....ww......................x..........x.ww............
.......x.....ww...............................xxx.wwx...........
..............ww.................................xwwx...........
......x.......ww...............KK.................ww............
....x.x.......ww...............KK.............x.xwwx..x.........
.......x......ww.................................wwx.....x...x..
....x.x.x.....ww.................................wwxx.x....xx...
.....x........ww.................................ww...x.....x...
.............ww..................................ww..xx.....x...
.....x.......ww...................................ww.....x...x..
........x....ww................................x................
.............ww................................x.x..............
......x......ww...................................ww............
A............ww...............................x...ww...........A
.................................................ww.............
.................................................ww.............
..............ww................................xww.............
..............ww.............................x...ww.............
..........x...ww.................................ww.............
.........x...xwwx............................x..xxww............
.............wwx..................................ww............
.........x...ww...................................ww............
..........xxxww...................................ww............
.............ww....A........................A.....ww............
)", 400},
};

/// A map's rows, read once from its text.
static const std::vector<std::string>& rows_of(int map) {
  static std::array<std::vector<std::string>, maps.size()> read;
  auto& rows = read[std::size_t(std::clamp(map, 0, int(maps.size()) - 1))];
  if (rows.empty()) {
    std::string_view text = maps[std::size_t(std::clamp(map, 0, int(maps.size()) - 1))].text;
    while (!text.empty()) {
      const auto end = text.find('\n');
      const std::string_view line = text.substr(0, end);
      if (!line.empty()) rows.emplace_back(line);
      if (end == std::string_view::npos) break;
      text.remove_prefix(end + 1);
    }
  }
  return rows;
}
constexpr int first_map = 4; ///< The Realm: what Enter begins, and first in the command
constexpr int newcomers_map = 0; ///< The bend: the same for who has never held a run, as all of it is in sight
constexpr int wall_choice = int(tower_kinds.size()); ///< the choice that builds a wall; the next ones moat, tar, spikes
enum Role { raider_role = 0, brawler_role, assassin_role, sapper_role };
constexpr double keep_strength = 5; ///< the keep's health: so many times the research's lives
constexpr double garrison = 10;     ///< damage a second the keep's garrison does each foe laying siege, more each wave
constexpr double siege_every = 2;   ///< seconds between a sieging foe's blows on the keep; a boss's, half again

// ---- research: what carries from one run to the next, bought with stars in the command ----
// Its numbers are what each run starts with; a recruit's are named by its kind (`archer.`, `mage.`...)
// and its own name, and change that kind's numbers before its tree does.
constexpr const char* research_base =
    "money=150, lives=20, sell_back=0.7, interest=0, bounty=1, tower_cost=1, upgrade_cost=1, cooldown=1, "
    "meteor_damage=220, meteor_radius=1.3, blizzard=0, overcharge=0, wall_cost=5, thick_walls=0, lookout=0";
constexpr const char* research_text = R"(coffers: Coffers | cost 2 | does money+60 | says Each run starts with 60 more money
walls: Walls | cost 2 | does lives+5 | says Five more lives each run
salvage: Salvage | cost 2 | does sell_back+0.15 | says Towers sell back for 85%
fletchers: Fletchers | cost 3 | does archer.damage*1.15, archer.range+0.2 | says Archers hit harder and reach farther
gunners: Gunners | cost 3 | does grenadier.reload*0.88, grenadier.splash*1.1 | says Grenadiers throw faster and blast wider
frostwrights: Frostwrights | cost 3 | does frostcaller.slow+0.05, frostcaller.range+0.3 | says Frostcallers slow more, from farther
meteors: Heavy meteors | cost 3 | does meteor_damage*1.6, meteor_radius*1.25 | says The meteor (Q) hits harder and wider
interest: Interest | cost 5 | after coffers | does interest+0.05 | says 5% of your money paid each wave held
ramparts: Ramparts | cost 4 | after walls | does lives+10 | says Ten more lives
blizzard: Blizzard | cost 4 | after walls | does blizzard=1 | says A power (W): every foe on the board frozen
overcharge: Overcharge | cost 4 | after salvage | does overcharge=1 | says A power (E): towers fire twice as fast for 6 s
quick: Quick powers | cost 5 | after meteors | does cooldown*0.75 | says Powers come back a quarter sooner
veterans: Veterans | cost 6 | after fletchers gunners frostwrights | does tower_cost*0.85 | says Every recruit costs 15% less
masters: Masters | cost 7 | after veterans | does upgrade_cost*0.8 | says Upgrades cost 20% less
fortress: Fortress | cost 6 | after ramparts | branch doctrine | does lives+15, bounty*0.9 | says Doctrine: far more lives, a little less pay
plunder: Plunder | cost 6 | after interest | branch doctrine | does bounty*1.3, lives-5 | says Doctrine: 30% more pay, five fewer lives
stonework: Stonework | cost 3 | after walls | does wall_cost=3, thick_walls=1 | says Walls cost 3, and leapers cannot leap them
lookouts: Lookouts | cost 4 | after stonework | does lookout=0.15 | says A tower beside a wall reaches 15% farther
alchemists: Alchemists | cost 4 | after veterans | does alchemist.poison*1.25, alchemist.range+0.2 | says Alchemists' venom stronger, from farther
arcanists: Arcanists | cost 4 | after veterans | does mage.damage*1.2, mage.range+0.3 | says Mages' bolts harder, from farther
heralds: Heralds | cost 4 | after veterans | does warden.aura+0.4, warden.aura_damage+0.05 | says Wardens' auras reach farther and lift more
)";

// The powers: seconds of waves before each comes back, and what they do.
constexpr double meteor_every = 35, blizzard_every = 60, overcharge_every = 50;
constexpr double meteor_burn = 15, blizzard_hold = 2.5, overcharge_for = 6;
constexpr int stars_for_winning = 5;
// Endless waves, past the written ones: each grown from a budget of threat (core/waves' `grown`),
// the last written wave's threat and so much more for each wave after; a colossus every fifth.
constexpr double endless_growth = 1.12;
// A tower's rank, by the foes it has felled: each rank, so much more damage.
constexpr std::array rank_kills{25, 100, 250};
constexpr double rank_damage = 0.1;
constexpr int banner_kind = 5; ///< the warden: it holds foes back, and lifts the recruits near it
constexpr double fall_time = 8; ///< seconds a fallen recruit is down, and two more for each rank
constexpr double leap_every = 4; ///< seconds between a leaper's leaps
constexpr int leap_saves = 3;    ///< the fewest steps a leap must cut from the way out
struct Threat {
  const char* kind;
  double cost;
  int from; ///< the first endless wave (counted from 0) it may come in
  int most; ///< the most in one group; 0: no most
};
/// Who comes: a faction's foes, its fifteen waves, its boss, and what its endless waves grow from.
struct Faction {
  const char* name;
  const char* says;
  const char* waves; ///< `core/waves` text
  const char* boss;  ///< every fifth endless wave
  std::array<Threat, 10> threats; ///< unused ones have no kind
};
constexpr std::array factions{
    Faction{"All comers", "every kind of foe, as the field began", wave_text, "colossus",
            {Threat{"grunt", 1, 0, 0}, {"runner", 0.6, 0, 0}, {"brute", 4, 0, 0}, {"swarm", 0.3, 0, 0}, {"bat", 1.2, 0, 0},
             {"knight", 2.2, 0, 0}, {"blob", 2.6, 0, 20}, {"mender", 2.6, 0, 6}, {"leaper", 1.1, 0, 0}}},
    Faction{"The Horde", "raiders, brutes, cutthroats who hunt heroes, sappers who break walls; a colossus", R"(
wave: 8 grunt every 1.1
wave: 12 runner every 0.7
wave: 10 grunt every 0.9; 3 brute every 2.5 after 4
wave: 16 runner every 0.4; 6 grunt every 1 after 3; 3 cutthroat every 1.5 after 5
wave: 4 ravager every 2; 8 grunt every 0.8 after 2
wave: 14 leaper every 0.7; 8 grunt every 0.8 after 3
wave: 5 brute every 2; 10 runner every 0.5 after 2; 4 sapper every 2 after 3
wave: 10 ravager every 1.2; 10 grunt every 0.6 after 3
wave: 30 grunt every 0.4; 12 leaper every 0.6 after 5; 6 cutthroat every 0.8 after 8
wave: 1 colossus every 1; 14 runner every 0.45 after 3; 6 ravager every 1.2 after 6
wave: 8 brute every 1.4; 12 leaper every 0.6 after 3; 10 grunt every 0.6 after 6
wave: 12 ravager every 0.9; 20 runner every 0.35 after 4; 6 sapper every 1.5 after 6
wave: 10 brute every 1.2; 22 runner every 0.3 after 3; 8 ravager every 1 after 6
wave: 40 grunt every 0.25; 14 ravager every 0.7 after 4; 10 cutthroat every 0.5 after 8
wave: 2 colossus every 7; 16 brute every 1 after 3; 26 runner every 0.35 after 6; 8 ravager every 1.2 after 8
rest 8
)", "colossus",
            {Threat{"grunt", 1, 0, 0}, {"runner", 0.6, 0, 0}, {"brute", 4, 0, 0}, {"leaper", 1.1, 0, 0},
             {"ravager", 3, 0, 0}, {"cutthroat", 1.8, 0, 0}, {"sapper", 2, 0, 0}}},
    Faction{"The Swarm", "many and small: swarm, blobs and bats, and a broodmother", R"(
wave: 24 swarm every 0.35
wave: 12 runner every 0.7
wave: 8 bat every 1.2; 30 swarm every 0.3 after 3
wave: 4 blob every 2
wave: 10 bat every 1; 20 swarm every 0.3 after 2
wave: 6 blob every 1.6; 12 runner every 0.5 after 3
wave: 60 swarm every 0.15; 6 bat every 1 after 4
wave: 10 blob every 1.2; 10 bat every 0.8 after 3
wave: 80 swarm every 0.12; 12 bat every 0.7 after 5; 10 runner every 0.5 after 8
wave: 1 broodmother every 1; 16 runner every 0.4 after 3; 10 bat every 0.8 after 6
wave: 14 blob every 0.9; 20 swarm every 0.2 after 3; 10 bat every 0.8 after 6
wave: 14 blob every 1; 16 bat every 0.6 after 4
wave: 100 swarm every 0.08; 14 bat every 0.5 after 4; 8 blob every 1 after 8
wave: 1 broodmother every 1; 16 blob every 0.8 after 2; 20 bat every 0.5 after 5
wave: 2 broodmother every 7; 20 blob every 0.8 after 3; 26 bat every 0.4 after 6; 60 swarm every 0.15 after 8
rest 8
)", "broodmother",
            {Threat{"swarm", 0.3, 0, 0}, {"blob", 2.6, 0, 20}, {"bat", 1.2, 0, 0}, {"runner", 0.6, 0, 0}}},
    Faction{"The Order", "knights who stand and fight, healers, crossbows, sappers; a paladin", R"(
wave: 8 grunt every 1.1
wave: 6 crossbowman every 1.2
wave: 6 knight every 1.4; 4 grunt every 1 after 3
wave: 8 crossbowman every 0.8
wave: 4 knight every 1.2; 2 mender every 3 after 2; 4 crossbowman every 1 after 4; 3 sapper every 2 after 6
wave: 6 knight every 1; 5 crossbowman every 0.8 after 3
wave: 10 grunt every 0.7; 5 knight every 1 after 2; 2 mender every 3 after 4
wave: 12 knight every 0.9; 8 crossbowman every 0.7 after 4
wave: 20 grunt every 0.5; 10 crossbowman every 0.6 after 3; 4 mender every 2 after 6; 5 sapper every 1.5 after 8
wave: 1 paladin every 1; 10 knight every 1 after 3; 6 crossbowman every 0.8 after 6
wave: 14 knight every 0.8; 5 mender every 2.5 after 2; 8 crossbowman every 0.7 after 4
wave: 16 crossbowman every 0.5; 10 knight every 0.9 after 3; 6 mender every 2 after 6
wave: 18 knight every 0.6; 6 mender every 2 after 3; 12 crossbowman every 0.5 after 5; 8 sapper every 1 after 8
wave: 30 grunt every 0.3; 16 knight every 0.7 after 2; 14 crossbowman every 0.5 after 4
wave: 2 paladin every 7; 20 knight every 0.8 after 3; 16 crossbowman every 0.5 after 6; 8 mender every 1.6 after 8
rest 8
)", "paladin",
            {Threat{"grunt", 1, 0, 0}, {"knight", 2.2, 0, 0}, {"mender", 2.6, 0, 6}, {"crossbowman", 1.6, 0, 0},
             {"sapper", 2, 0, 0}}},
    Faction{"The Froth", "bubbles of every size and speed, in rings, spirals and bursts (after Bubble Tanks)", R"(
wave: 30 fizz every 0.3
wave: 8 lancer every 1
wave: 6 bubbler every 1.6; 16 fizz every 0.3 after 3
wave: 40 fizz every 0.2
wave: 10 lancer every 0.8; 4 bubbler every 1.5 after 3
wave: 3 spinner every 3; 20 fizz every 0.3 after 2
wave: 8 bubbler every 1.2; 10 lancer every 0.7 after 4
wave: 5 spinner every 2.2; 30 fizz every 0.2 after 3
wave: 14 lancer every 0.5; 10 bubbler every 0.9 after 4
wave: 1 behemoth every 1; 20 fizz every 0.25 after 3; 8 lancer every 0.8 after 6
wave: 8 spinner every 1.5; 12 lancer every 0.6 after 5
wave: 16 bubbler every 0.8; 50 fizz every 0.15 after 4
wave: 10 spinner every 1.2; 16 lancer every 0.5 after 4; 8 bubbler every 1 after 8
wave: 1 behemoth every 1; 14 bubbler every 0.7 after 3; 20 lancer every 0.4 after 6
wave: 2 behemoth every 7; 12 spinner every 1 after 3; 24 lancer every 0.4 after 6; 60 fizz every 0.15 after 8
rest 8
)", "behemoth",
            {Threat{"fizz", 0.35, 0, 0}, {"lancer", 1.4, 0, 0}, {"bubbler", 2.6, 0, 16}, {"spinner", 6, 0, 8}}},
    Faction{"The Restless", "the dead: skeletons that rise again, ghouls, wraiths, and a lich", R"(
wave: 8 skeleton every 1.1
wave: 6 ghoul every 1
wave: 14 skeleton every 0.8; 3 ghoul every 2 after 4
wave: 8 wraith every 1
wave: 12 skeleton every 0.6; 4 wraith every 1.2 after 3
wave: 12 ghoul every 0.6; 8 skeleton every 0.7 after 3
wave: 10 wraith every 0.8; 12 skeleton every 0.5 after 2
wave: 20 ghoul every 0.5; 10 skeleton every 0.6 after 4
wave: 24 skeleton every 0.4; 8 wraith every 0.8 after 5
wave: 1 lich every 1; 14 ghoul every 0.5 after 3; 6 wraith every 1 after 6
wave: 30 skeleton every 0.4; 12 ghoul every 0.6 after 4
wave: 18 wraith every 0.5; 14 ghoul every 0.6 after 4; 10 skeleton every 0.6 after 7
wave: 26 ghoul every 0.4; 20 skeleton every 0.4 after 3; 8 wraith every 0.8 after 6
wave: 40 skeleton every 0.25; 12 wraith every 0.6 after 4
wave: 2 lich every 7; 30 ghoul every 0.4 after 3; 20 wraith every 0.5 after 6; 30 skeleton every 0.3 after 8
rest 8
)", "lich",
            {Threat{"skeleton", 1.3, 0, 0}, {"ghoul", 1.3, 0, 0}, {"wraith", 1.4, 0, 0}}},
};
constexpr double toughening = 0.31; ///< how much tougher each wave's foes are than the last's, of the first's

// ---- what the game keeps ----

struct Enemy {
  int id = 0, kind = 0;
  Vector2 at;                   ///< where it is
  int next_col = 0, next_row = 0; ///< the tile it walks to; next_col -1: out by the exit
  int face_col = 1, face_row = 0; ///< the way it last stepped
  double health = 1, most = 1;
  double shield = 0, shield_most = 0, unhit_for = 0;
  double slowed = 0, slow_for = 0, brittle = 0; ///< how much, for how long yet, and how brittle meanwhile
  double frozen_for = 0, guard_for = 0;
  double since_heal = 0;
  int last_by = 0; ///< the tower that hit it last, for the kill
  double leap_wait = 0; ///< a leaper's time before it can leap again
  bool leaping = false; ///< in the air, over a wall or tower, to its next tile
  double stunned_for = 0;                     ///< stood still by a stun
  double poison = 0, poison_for = 0;          ///< damage a second from venom, and for how long yet
  int poison_stacks = 0, poison_from = 0;     ///< how many stacks, and the tower whose venom it is
  double poison_spread = 0;                   ///< tiles its venom reaches others when it falls
  double mark = 0, mark_for = 0;              ///< every hit on it so much harder, for so long yet
  double shred = 0;                           ///< armor stripped from it for good
  double knock_guard = 0;                     ///< seconds before it can be thrown back again
  int held_by = 0;                            ///< the recruit (by id) that holds it, fighting; 0: none
  double since_brood = 0, shot_wait = 0;      ///< seconds since its last brood; before its next shot
  double spin = 0;                            ///< a spiral's turn
  bool sieging = false;                       ///< at the keep, striking it
  int chase = 0;                              ///< the hero (by id) a brawler or assassin goes after; 0: none
  double siege_wait = 0;
  bool risen = false;                         ///< it has stood again once already
  ZEN_KEEP(id, kind, at, next_col, next_row, face_col, face_row, health, most, shield, shield_most, unhit_for, slowed,
           slow_for, brittle, frozen_for, guard_for, since_heal, last_by, leap_wait, leaping, stunned_for, poison,
           poison_for, poison_stacks, poison_from, poison_spread, mark, mark_for, shred, knock_guard, held_by, since_brood, shot_wait, risen, spin, sieging, siege_wait, chase);
};

/// A defense built on a tile: a wall (blocks; a sapper breaks it), a moat (blocks foes on foot and
/// heroes), tar (foes cross it slowly), or spikes (they hurt the foes that cross).
struct Wall {
  int col = 0, row = 0;
  int kind = 0;       ///< a `Defense`
  double hp = 80;     ///< a wall's, against sappers
  ZEN_KEEP(col, row, kind, hp);
};
enum Defense { wall_defense = 0, moat_defense, tar_defense, spikes_defense, defense_kinds };

/// A building, two tiles by two, on open ground; foes on foot go round it.
struct Building {
  int col = 0, row = 0, kind = 0; ///< its top left tile, and a `BuildingKind`
  ZEN_KEEP(col, row, kind);
};
enum BuildingKind { barracks_building = 0, infirmary_building, academy_building, sanctum_building, forge_building, building_kinds };
struct BuildingInfo {
  const char* name;
  int cost;
  const char* says;
  std::uint32_t roof;
};
constexpr std::array<BuildingInfo, building_kinds> building_info{
    BuildingInfo{"Barracks", 120, "heroes are hired here, and the fallen rise here, near the fight", 0xa04030},
    BuildingInfo{"Infirmary", 100, "heroes within 3 tiles heal 8 a second, fighting or not", 0xe8e8e0},
    BuildingInfo{"Academy", 150, "a star more each wave held; studies to buy", 0x4060b0},
    BuildingInfo{"Sanctum", 140, "spells: Heal (Z), Haste (X), Chain lightning (C), Quake (V)", 0x8050c0},
    BuildingInfo{"Forge", 130, "items for the chosen hero", 0xd07030}};
/// What an academy teaches, once a run each.
struct Study {
  const char* id;
  const char* name;
  int cost;
  const char* says;
};
constexpr std::array studies_offered{Study{"drill", "Drill", 120, "every hero hits 10% harder"},
                                     Study{"medicine", "Field medicine", 100, "every hero's health comes back 4 a second more"},
                                     Study{"march", "Forced march", 90, "every hero 25% quicker on its feet"},
                                     Study{"fortify", "Fortify", 120, "the keep 40 stronger"}};
/// What the forge makes: a weapon (slot 0) gives a hero's default attack a pattern of its own; a
/// charm (slot 1) only changes its numbers. Either is `core/tree` effects, applied after the
/// hero's kind and tree, so its class's effects ride on whatever attack it has.
struct Item {
  const char* id;
  const char* name;
  int slot, cost;
  const char* does;
  const char* says;
};
constexpr std::array items{
    Item{"fanbow", "Fan bow", 0, 90, "attack=1, attack_shots=3, attack_mult=0.55", "three shots in a fan"},
    Item{"censer", "Ring censer", 0, 110, "attack=2, attack_shots=6, attack_mult=0.4", "a ring of six each time"},
    Item{"spiralrod", "Spiral rod", 0, 110, "attack=3, attack_shots=4, attack_mult=0.45", "four shots wheeling out"},
    Item{"beamcrystal", "Beam crystal", 0, 120, "attack=4, attack_mult=1", "a beam held on its foe"},
    Item{"bubblestaff", "Bubble staff", 0, 130, "attack=6, attack_mult=0.9", "a bubble swinging out with each attack"},
    Item{"lance", "Lance", 0, 100, "attack=7, attack_mult=0.9, range+0.5", "a lance through every foe in its line"},
    Item{"whetstone", "Whetstone", 1, 80, "damage*1.2", "20% harder"},
    Item{"lens", "Lens", 1, 70, "range+0.6", "reaches farther"},
    Item{"boots", "Swift boots", 1, 70, "pace*1.5, reload*0.9", "quicker afoot and in hand"},
    Item{"amulet", "Amulet of life", 1, 90, "hp*1.5, regen+3", "half again the health"},
    Item{"vial", "Venom vial", 1, 80, "poison+4, poison_stacks+2", "venom on every hit"},
    Item{"frostshard", "Frost shard", 1, 80, "slow+0.15, slow_time+1", "every hit chills"}};

/// The sanctum's spells: seconds before each comes again.
enum Spell { no_spell = 0, heal_spell, lightning_spell, quake_spell };
constexpr double heal_spell_every = 30, haste_every = 40, lightning_every = 25, quake_every = 45;
constexpr std::array<const char*, defense_kinds> defense_names{"Wall", "Moat", "Tar", "Spikes"};
constexpr std::array<int, defense_kinds> defense_costs{0, 8, 6, 10}; ///< a wall's is the research's

/// A recruit (a tower, once): a hero of its kind that walks where it is sent and holds its post
/// there. `col` and `row` are its post's tile, which its upgrades, ranks and auras are reckoned by.
struct Tower {
  int col = 0, row = 0, kind = 0;
  Vector2 at, goal;      ///< where it stands, and where it walks to (its post's middle)
  double health = -1;    ///< -1: kept from before recruits, and stood at its tile on the next step
  double down_for = 0;   ///< fallen: seconds before it rises again at the base
  double quiet_for = 0;  ///< seconds since a foe was at it, for its health coming back
  std::vector<std::string> gear; ///< equipment, to come
  double skill_wait = 3;  ///< seconds before its skill can come again
  int burst_left = 0;     ///< a spiral's shots still to come
  double burst_angle = 0, burst_wait = 0;
  double beam_left = 0;   ///< seconds of a beam still to hold
  int beam_on = 0;        ///< the foe (by id) a beam is held on
  double beam_mult = 1;   ///< its damage, of the hero's own
  double orbit_left = 0, orbit_angle = 0; ///< seconds of blades still turning about it, and where they are
  std::vector<std::string> taken; ///< ids in its kind's tree
  double cooldown = 0;
  int prefer = 0; ///< a living::Prefer
  int spent = 0;  ///< what it has cost, for selling
  int focus_on = 0, focus = 0; ///< the foe it shot last, and how many times in a row
  int id = 0;                   ///< for what it has done, as shots and fires carry it
  double dealt = 0;             ///< damage it has done, its fires and shards and leaps too
  int kills = 0;
  ZEN_KEEP(col, row, kind, taken, cooldown, prefer, spent, focus_on, focus, id, dealt, kills, at, goal, health, down_for,
           quiet_for, gear, skill_wait, burst_left, burst_angle, burst_wait, beam_left, beam_on, orbit_left, orbit_angle, beam_mult);
};

/// What a shot does where it lands: its tower's numbers when it was fired.
struct Hit {
  double damage = 0, splash = 0, slow = 0, slow_time = 0, brittle = 0, freeze = 0, pierce = 0;
  double burn = 0, burn_time = 0;
  int chain = 0, shards = 0;
  bool air = true;
  int from = 0; ///< the tower's id; 0 for a power
  double poison = 0, poison_time = 0, spread = 0;
  int poison_stacks = 0;
  bool magic = false;
  double shield_mult = 1, shield_stop = 0, mark = 0, mark_time = 0, stun = 0, stun_chance = 0, shred = 0;
  double air_mult = 1, boss_mult = 1, knock = 0, knock_chance = 0;
  ZEN_KEEP(damage, splash, slow, slow_time, brittle, freeze, pierce, burn, burn_time, chain, shards, air, from, poison,
           poison_time, spread, poison_stacks, magic, shield_mult, shield_stop, mark, mark_time, stun, stun_chance,
           shred, air_mult, boss_mult, knock, knock_chance);
};

struct Shot {
  Vector2 at, toward;
  int target = 0; ///< an Enemy's id; it flies on to `toward` if that one is gone
  int tower_kind = 0;
  double speed = 0;
  Hit hit;
  std::vector<int> struck; ///< foes a chain has struck already
  bool loose = false; ///< a skill's shot: it flies straight to `toward`, striking the first foe it meets
  bool through = false; ///< a lance: it strikes every foe it passes, once
  ZEN_KEEP(at, toward, target, tower_kind, speed, hit, struck, loose, through);
};

/// A bubble of the arcane pattern: it swings out from its caster along a slowly turning axis and
/// back through it, lingering at the far edges and racing through the middle, and hurts what it
/// touches.
struct Orb {
  int owner = 0;          ///< the hero (by id) it swings about
  double axis = 0, turn = 0;   ///< its axis now (radians), and how fast it turns
  double reach = 0, beat = 0, phase = 0; ///< how far out it swings (pixels), how fast (radians a second), where in the swing
  double left = 0, power = 0;  ///< seconds yet; damage a second to what it touches
  double pierce = 0, shield_mult = 1;
  bool magic = false, air = true;
  Vector2 at;
  ZEN_KEEP(owner, axis, turn, reach, beat, phase, left, power, pierce, shield_mult, magic, air, at);
};

/// A foe's shot (Bubble Tanks' rings, spirals and bursts): it flies straight on and hurts the first
/// recruit it touches.
struct Bullet {
  Vector2 at, velocity;
  double damage = 0, left = 0; ///< what it does; seconds before it is spent
  ZEN_KEEP(at, velocity, damage, left);
};

struct Burst {
  Vector2 at;
  double radius = 0, left = 0;
  int look = 0; ///< 0 a blast, 1 a heal
  ZEN_KEEP(at, radius, left, look);
};

struct Fire {
  Vector2 at;
  double radius = 0, per_second = 0, left = 0;
  int from = 0; ///< the tower whose shell lit it
  ZEN_KEEP(at, radius, per_second, left, from);
};

struct Arc {
  Vector2 from, to;
  double left = 0;
  ZEN_KEEP(from, to, left);
};

// ---- what is heard: every tone of the game is made by `heard` ----
/// How loud the whole game is, and the one number to change for it. It is what the tones of WeaverOS's tutorial have, so
/// that whoever turned the PC up for those is not startled by these.
constexpr double loudness = 0.16;
/// A tone that slides from one pitch to another, in hertz. As a sine it begins without a click.
Tone heard(double from, double to, double seconds, Tone::Wave wave = Tone::Wave::Sine) {
  return {.from = from, .to = to, .seconds = seconds, .wave = wave, .volume = loudness};
}
/// Seconds that a blow on the keep sounds. It stands out by its tone, the only triangle, and not by its force: of the blows
/// that fall while one sounds none is heard, so that a crowd at the keep is no louder than one foe.
constexpr double blow_sounds = 0.2;

class Field;

/// The command: between runs, where stars won are spent on research that every run after starts
/// with. The game begins here; a run is a Field put over it, which comes back here when it ends.
class Camp : public GameState {
public:
  int stars = 0, runs = 0, best = 0;
  std::vector<std::string> taken;       ///< research: ids in `research_text`
  int last_waves = -1, last_stars = 0;  ///< the run just ended; -1 before any
  bool last_won = false;
  int faction = 1;                      ///< who the next run is fought against: an index in `factions`
  ZEN_KEEP(stars, runs, best, taken, last_waves, last_stars, last_won, faction);

  Camp();
  void update(double dt) override;
  void draw(Graphics& g) override;
  static Window window() { return {.title = "Tower defense", .width = 1230, .height = 680}; }
  /// A run ended, having held `waves` waves: pays its stars, and says so.
  void ran(int waves, bool won);

private:
  living::Tree tree;
  static Rectangle box_of(living::Tree::Place p) { return {40 + p.column * 250.0, 110 + p.row * 66.0, 220, 54}; }
  int node_at(Vector2 at) const;
  void buy(int i);
  void begin_run(int map);
  int enter_map() const { return runs > 0 ? first_map : newcomers_map; }
};

class Field : public GameState {
public:
  int cols = 16, rows = 10; ///< the board's, from its map
  static constexpr double tile = 56;

  int map = 0; ///< which of `maps`, chosen in the command
  std::vector<Tower> towers;
  std::vector<Wall> walls;
  std::vector<Enemy> enemies;
  std::vector<Shot> shots;
  std::vector<Burst> bursts;
  std::vector<Fire> fires;
  std::vector<Arc> arcs;
  int money = 0, lives = 1; // set from the research as the run starts
  int wave = -1;        ///< the wave under way or last sent; -1 before the first
  double wave_time = 0; ///< seconds since the wave under way began
  bool wave_running = false;
  int choice = -1;   ///< wall_choice and on: clicks build defenses; else they choose and send recruits
  int selected = -1; ///< a recruit's index, or -1
  std::vector<int> party; ///< recruits chosen with the selected one (by id), sent where it is sent
  int next_id = 1, leaked = 0, killed = 0;
  std::vector<std::string> research; ///< taken in the command when this run began
  double meteor_wait = 0, blizzard_wait = 0, overcharge_wait = 0; ///< seconds of waves before each is back
  double overcharge_left = 0, flash = 0;
  double blow_heard = -1; ///< when a blow on the keep was last heard, by `time()`
  bool aiming = false; ///< a meteor waits for a click on the board
  int speed = 1;       ///< 1, 2 or 3: how fast the world goes
  bool endless = false; ///< every written wave held, and holding on against grown ones
  int faction = 0;      ///< who comes: an index in `factions`
  std::vector<Bullet> bullets; ///< foes' shots in flight
  double keep_wait = 0;        ///< seconds before the keep's next arrow
  Vector2 cam;                 ///< the camera: how far the view has panned across a big map, in pixels
  std::vector<Building> buildings;
  std::vector<Orb> orbs;            ///< bubbles of the arcane pattern
  std::vector<std::string> studies; ///< what the academy has taught this run
  int bonus_stars = 0;              ///< an academy's, for waves held while it stood
  bool building_tab = false;        ///< the shop shows buildings, not heroes
  int spell_aim = 0;                ///< a `Spell` waiting for a click on the board
  double heal_wait = 0, haste_wait = 0, lightning_wait = 0, quake_wait = 0, haste_left = 0;
  int leaps = 0;        ///< leaps over walls and towers in this wave
  std::uint64_t chance_state = 0x5eed; ///< the stream crits, stuns and throws are drawn from: kept, so a
                                       ///< run goes on the same after a reload
  ZEN_KEEP(map, towers, walls, enemies, shots, bursts, fires, arcs, money, lives, wave, wave_time, wave_running, choice,
           selected, next_id, leaked, killed, research, meteor_wait, blizzard_wait, overcharge_wait, overcharge_left,
           flash, aiming, speed, endless, leaps, chance_state, party, faction, bullets, keep_wait, cam, buildings, studies,
           bonus_stars, building_tab, spell_aim, heal_wait, haste_wait, lightning_wait, quake_wait, haste_left, orbs);

  Field() {
    std::string why;
    load_waves();
    for (const Faction& f : factions)
      for (const Threat& t : f.threats)
        if (t.kind && kind_named(t.kind) < 0) log("{} sends '{}', which there is not", f.name, t.kind);
    if (auto common = living::parse_effects(common_base, &why)) common_effects = std::move(*common);
    else log("The common numbers do not read: {}", why);
    for (std::size_t k = 0; k < tower_kinds.size(); ++k) {
      if (auto t = living::Tree::parse(tower_kinds[k].tree, &why)) trees[k] = std::move(*t);
      else log("{}'s tree does not read: {}", tower_kinds[k].name, why);
      if (auto own = living::parse_effects(tower_kinds[k].base, &why)) own_effects[k] = std::move(*own);
      else log("{}'s numbers do not read: {}", tower_kinds[k].name, why);
    }
    if (auto r = living::Tree::parse(research_text, &why)) research_tree = std::move(*r);
    else log("The research does not read: {}", why);
    if (auto b = living::parse_effects(research_base, &why)) research_effects = std::move(*b);
    else log("The research's numbers do not read: {}", why);
    for (const EnemyKind& k : enemy_kinds)
      if (*k.splits && kind_named(k.splits) < 0) log("{} splits into '{}', which there is not", k.name, k.splits);

    auto& top = root.add<Layout>().horizontal().spacing(22).pin(Spot::Top, {0, 16});
    top.add<Text>([this] { return std::format("Money {}", money); }).text_size(22);
    top.add<Text>([this] { return std::format("Keep {}", lives); }).text_size(22);
    top.add<Text>([this] {
         return endless ? std::format("Wave {}, endless, {}", wave + 1, foes().name)
                        : std::format("Wave {} of {}, {}", wave + 1, written_waves, foes().name);
       }).text_size(22);

    // The bar of towers and the speed and the wave: from assets/field.view (with the powers).
    view_holder = &root.add<Layout>().width(fill()).height(fill());
    open_view();

    // It ends above the powers in the corner under it, also with two upgrades on offer.
    auto& panel = root.add<Layout>().panel().spacing(6).width(270).pin(Spot::TopRight, {-8, 60});
    panel.shown_when([this] { return selected_tower() != nullptr; });
    panel.add<Text>([this] { return describe_selected(); }).text_size(16);
    for (int i = 0; i < 2; ++i) {
      panel.add<Button>([this, i] {
             const living::Node* n = offered(i);
             return n ? std::format("({}) {}: {}", i == 0 ? 'U' : 'I', n->name, upgrade_cost(*n)) : std::string();
           })
          .width(fill())
          .shown_when([this, i] { return offered(i) != nullptr; })
          .enabled_when([this, i] { return offered(i) && money >= upgrade_cost(*offered(i)); })
          .on_click([this, i] { take(i); });
      panel.add<Text>([this, i] { return offered(i) ? offered(i)->says : std::string(); })
          .text_size(14)
          .shown_when([this, i] { return offered(i) != nullptr; });
    }
    panel.add<Button>([this] { return std::format("Aim at: {} (T)", aim_name()); })
        .width(fill())
        .text_size(15)
        .on_click([this] { retarget(); });
    panel.add<Button>([this] { return std::format("Dismiss (S): {}", sell_price()); })
        .width(fill())
        .text_size(15)
        .on_click([this] { sell(); });
    panel.add<Button>("Back to the recruits (Esc)").width(fill()).text_size(15).on_click([this] { selected = -1, party.clear(); });

    auto& coming = root.add<Layout>().panel().spacing(6).width(270).pin(Spot::TopRight, {-8, 60});
    coming.shown_when([this] { return selected_tower() == nullptr && !over() && shown_wave() >= 0; });
    coming.add<Text>([this] { return wave_title(); });
    coming.add<Text>([this] { return wave_words(); }).text_size(15);

    root.add<Button>("Leave the run").pin(Spot::TopRight, {-8, 12}).shown_when([this] { return !over(); }).on_click([this] {
      log("The run was left after {} waves held", held());
      leave_run();
    });

    auto& end = root.add<Layout>().panel().spacing(12).align(Align::Center).pin(Spot::Middle);
    end.shown_when([this] { return over(); });
    end.add<Text>([this] { return lives <= 0 ? std::string("The keep fell") : std::string("Every wave held!"); })
        .text_size(34);
    end.add<Text>([this] { return std::format("{} defeated, {} got through", killed, leaked); });
    end.add<Text>([this] { return std::format("{} wave{} held: {} star{}", held(), held() == 1 ? "" : "s", stars_won(), stars_won() == 1 ? "" : "s"); });
    end.add<Text>("Stars buy research, and every run after begins with it.").text_size(15).shown_when([this] { return newcomer(); });
    end.add<Button>("Hold on: endless waves")
        .shown_when([this] { return lives > 0; })
        .on_click([this] {
          endless = true;
          log("Endless waves: each held is a star more");
        });
    end.add<Button>("Back to the command").primary().on_click([this] { leave_run(); });
  }

  void start() override {
    // A new run begins with what the command has researched.
    if (const Camp* c = below<Camp>()) research = c->taken;
    money = int(rule("money")) + maps[std::size_t(std::clamp(map, 0, int(maps.size()) - 1))].money;
    lives = int(rule("lives") * keep_strength);
    ensure_ways();
    if (big()) look_at(exit_point); // the keep, and not an empty corner
  }

  /// Whether this is the first run of somebody who has never held one.
  bool newcomer() const {
    const Camp* c = below<Camp>();
    return c && c->runs == 0;
  }
  /// What to do next, a sentence or two at a time, for a newcomer, until the third wave is sent.
  std::string advice() const {
    if (!newcomer() || over() || wave > 1 || (wave == 1 && wave_running)) return {};
    if (towers.empty() && !wave_running)
      return std::format("Foes will come {} to your keep. Hire somebody who stops them: press 1 for an Archer, or click it on the right.",
                         maps[std::size_t(map)].open ? "from the gates" : "along the path");
    if (wave < 0) {
      if (selected >= 0 && towers[std::size_t(selected)].goal.distance_to(base_point()) < tile * 1.5)
        return std::format("This is your {}, and the ring is how far it shoots. Click on the grass beside the path, and it goes there.",
                           tower_kinds[std::size_t(towers[std::size_t(selected)].kind)].name);
      if (towers.size() == 1 && money >= tower_cost(0)) return "Good. Press 1 for one more, and send it to another place that the foes come by.";
      return "Now press Space, or the blue button, and the first foes come.";
    }
    if (wave_running) return "Each one that falls pays you. Each one that gets through costs the keep, and at 0 it falls.";
    if (wave == 0) {
      if (std::ranges::all_of(towers, [](const Tower& t) { return t.taken.empty(); }) && money >= 35)
        return "Held: that is your first star! Now click an Archer and press U, and it hits harder from here on.";
      return "Hire another (Esc shows them all), or save your money. Space sends the next wave.";
    }
    return "That is all there is to it: hire, send, upgrade, Space. A Grenadier is for crowds, a Frostcaller slows them down. F makes it faster.";
  }

  // ---- the view: the bar and the powers, from a file among its assets ----

  living::view::Bindings view_names;
  std::unique_ptr<living::view::File> view; ///< its asset, watched
  living::view::Parsed view_fixed;          ///< or, where that is not found, the one it was built with, not watched
  living::view::Built view_built;
  Layout* view_holder = nullptr;

  void name_view() {
    auto& b = view_names;
    for (int k = 0; k < int(tower_kinds.size()); ++k) {
      static constexpr std::array names{"archer", "grenadier", "frostcaller", "alchemist", "mage", "warden"};
      static_assert(names.size() == tower_kinds.size());
      b.words(names[std::size_t(k)], [this, k] {
        return std::format("{} {}: {}", k + 1, tower_kinds[k].name, tower_cost(k));
      });
      b.action(names[std::size_t(k)], [this, k] { recruit(k); });
    }
    for (int d = 0; d < defense_kinds; ++d) {
      static constexpr std::array names{"wall", "moat", "tar", "spikes"};
      b.words(names[std::size_t(d)], [this, d] {
        return std::format("{}{} {}: {}", choice == wall_choice + d ? "> " : "", (wall_choice + d + 1) % 10, defense_names[std::size_t(d)],
                           defense_cost(d));
      });
      if (d > 0)
        b.action(names[std::size_t(d)], [this, d] {
          choice = choice == wall_choice + d ? -1 : wall_choice + d, selected = -1, party.clear();
        });
    }
    b.flag("shop", [this] { return selected_tower() == nullptr && !building_tab; });
    b.flag("builder", [this] { return selected_tower() == nullptr && building_tab && maps[std::size_t(map)].open; });
    b.words("tab", [this] { return building_tab ? std::string("Heroes (B)") : std::string("Buildings (B)"); });
    b.action("tab", [this] { building_tab = !building_tab; });
    b.flag("open", [this] { return maps[std::size_t(map)].open; });
    for (int k = 0; k < building_kinds; ++k) {
      static constexpr std::array names{"barracks", "infirmary", "academy", "sanctum", "forge"};
      b.words(names[std::size_t(k)], [this, k] {
        return std::format("{}{}: {}", choice == building_choice + k ? "> " : "", building_info[std::size_t(k)].name,
                           building_info[std::size_t(k)].cost);
      });
      b.action(names[std::size_t(k)], [this, k] {
        choice = choice == building_choice + k ? -1 : building_choice + k, selected = -1, party.clear();
      });
    }
    b.flag("academy", [this] { return has(academy_building) && selected_tower() == nullptr; });
    for (int i = 0; i < int(studies_offered.size()); ++i) {
      const std::string id = std::string("study") + char('1' + i);
      b.words(id, [this, i] {
        const Study& st = studies_offered[std::size_t(i)];
        return studied(st.id) ? std::format("{}: learned", st.name) : std::format("{}: {}", st.name, st.cost);
      });
      b.flag(id + "_open", [this, i] {
        const Study& st = studies_offered[std::size_t(i)];
        return !studied(st.id) && money >= st.cost;
      });
      b.action(id, [this, i] { study(i); });
    }
    b.flag("sanctum", [this] { return has(sanctum_building); });
    b.flag("forge", [this] { return has(forge_building) && selected_tower() != nullptr; });
    for (int i = 0; i < int(items.size()); ++i) {
      const std::string id = std::string("item") + std::to_string(i + 1);
      b.words(id, [this, i] {
        const Item& it = items[std::size_t(i)];
        const Tower* t = selected_tower();
        const bool own = t && std::ranges::find(t->gear, std::string(it.id)) != t->gear.end();
        return own ? std::format("{}: carried", it.name) : std::format("{}: {}", it.name, it.cost);
      });
      b.flag(id + "_open", [this, i] { return money >= items[std::size_t(i)].cost; });
      b.action(id, [this, i] { equip(i); });
    }
    const auto spell_words = [](const char* key, const char* name, double wait) {
      return wait > 0 ? std::format("{} {} {:.0f}", key, name, wait) : std::format("{} {}", key, name);
    };
    b.words("heal", [this, spell_words] { return spell_words("Z", "Heal", heal_wait); });
    b.words("haste", [this, spell_words] { return spell_words("X", "Haste", haste_wait); });
    b.words("lightning", [this, spell_words] { return spell_words("C", "Lightning", lightning_wait); });
    b.words("quake", [this, spell_words] { return spell_words("V", "Quake", quake_wait); });
    b.action("heal", [this] { ready_spell(heal_spell); });
    b.action("haste", [this] { haste(); });
    b.action("lightning", [this] { ready_spell(lightning_spell); });
    b.action("quake", [this] { ready_spell(quake_spell); });
    b.action("wall", [this] { choice = choice == wall_choice ? -1 : wall_choice, selected = -1, party.clear(); });
    b.flag("open_map", [this] { return maps[std::size_t(map)].open; });
    b.words("speed", [this] { return std::format("Speed x{} (F)", speed); });
    b.action("speed", [this] { speed = speed % 3 + 1; });
    b.words("send", [this] { return wave_running ? std::string("Wave under way") : std::string("Send wave (Space)"); });
    b.flag("can_send", [this] { return can_send(); });
    b.action("send", [this] { send_wave(); });
    b.words("meteor", [this] { return power_label("Q", "Meteor", meteor_wait, aiming ? ": click the board" : ""); });
    b.flag("meteor_ready", [this] { return meteor_wait <= 0 && !over(); });
    b.action("meteor", [this] { aiming = !aiming; });
    b.words("blizzard", [this] { return power_label("W", "Blizzard", blizzard_wait, ""); });
    b.flag("has_blizzard", [this] { return rule("blizzard") > 0; });
    b.flag("blizzard_ready", [this] { return blizzard_wait <= 0 && !over(); });
    b.action("blizzard", [this] { blizzard(); });
    b.words("overcharge", [this] { return power_label("E", "Overcharge", overcharge_wait, overcharge_left > 0 ? ": on" : ""); });
    b.flag("has_overcharge", [this] { return rule("overcharge") > 0; });
    b.flag("overcharge_ready", [this] { return overcharge_wait <= 0 && !over(); });
    b.action("overcharge", [this] { overcharge(); });
  }
  /// `field.view` is built and watched, so that it can be changed while the field runs. Where it is
  /// not found, the one the field was built with stands in until it is: a boxed field that was given
  /// new code is made before it is handed its files, and a native one that takes up what another
  /// session kept looks for them where that session had them.
  void open_view() {
    name_view();
    view = std::make_unique<living::view::File>("field.view", *view_holder, view_names);
    if (!view->missing()) return said_view();
    view_fixed = living::view::parse(field_view);
    view_built = living::view::build(view_fixed.nodes, *view_holder, view_names);
  }
  void said_view() {
    log("{}", view->said());
    for (const auto& p : view->problems()) log("field.view, line {}: {}", p.line, p.words);
  }

  // ---- the camera ----
  /// The part of the window the board is seen in.
  static Rectangle view_box() { return {24, 60, 16 * tile, 10 * tile}; }
  bool big() const { return cols > 16 || rows > 10; }
  void clamp_cam() {
    cam.x = std::clamp(cam.x, 0.0, std::max(0.0, cols * tile - view_box().width));
    cam.y = std::clamp(cam.y, 0.0, std::max(0.0, rows * tile - view_box().height));
  }
  void look_at(Vector2 world) { cam = world - Vector2{view_box().x + view_box().width / 2, view_box().y + view_box().height / 2}, clamp_cam(); }
  /// The world point under the mouse.
  Vector2 mouse_world() const { return input.mouse() + cam; }
  /// The minimap: the whole board small, in the view's lower right corner, on a big map.
  Rectangle minimap() const {
    const double w = 224, h = w * rows / std::max(1, cols);
    return {view_box().x + view_box().width - w - 8, view_box().y + view_box().height - h - 8, w, h};
  }
  void pan(double dt) {
    if (!big()) {
      cam = {};
      return;
    }
    cam += Vector2{input.axis(Key::Left, Key::Right), input.axis(Key::Up, Key::Down)} * (900 * dt);
    if (input.pressed(Key::Home)) look_at(exit_point);
    clamp_cam();
  }
  void draw_minimap(Graphics& g) const {
    const Rectangle m = minimap();
    const double sx = m.width / (cols * tile), sy = m.height / (rows * tile);
    g.fill_rectangle({m.x - 2, m.y - 2, m.width + 4, m.height + 4}, Color::hex(0x101810).faded(0.85), 4);
    const double cw = m.width / cols, ch = m.height / rows;
    for (int r = 0; r < rows; ++r)
      for (int c = 0; c < cols; ++c) {
        const char t = tile_of({c, r});
        if (t == '.') continue;
        const Color col = t == 'w' ? Color::hex(0x2a5a8a) : t == 'x' ? Color::hex(0x55554e) : is_keep(t) ? Color::hex(0xe8c860) : Color::hex(0x8a7650);
        g.fill_rectangle({m.x + c * cw, m.y + r * ch, cw + 0.5, ch + 0.5}, col);
      }
    for (const Wall& w : walls) g.fill_rectangle({m.x + w.col * cw, m.y + w.row * ch, cw, ch}, Color::hex(0xb0a890));
    const Vector2 o = board().at;
    for (const Enemy& e : enemies) g.fill_circle({m.x + (e.at.x - o.x) * sx, m.y + (e.at.y - o.y) * sy}, 2, Color::hex(0xff5040));
    for (const Tower& t : towers)
      if (!down(t)) g.fill_circle({m.x + (t.at.x - o.x) * sx, m.y + (t.at.y - o.y) * sy}, 2.5, Color::hex(0x60d0ff));
    g.draw_rectangle({m.x + cam.x * sx, m.y + cam.y * sy, view_box().width * sx, view_box().height * sy}, Color::hex(0xffffff).faded(0.7), 1);
  }

  void update(double dt) override {
    if (view->update(dt)) said_view();
    ensure_ways();
    if (waves_of != faction) load_waves();
    if (endless) grow_waves(wave + 2);
    for (Tower& t : towers)
      if (t.id == 0) t.id = next_id++; // built before towers were told apart
    for (Tower& t : towers)
      if (t.health < 0) {
        // Kept from when it was a tower: it stands where it was built, as a recruit at its post.
        t.at = t.goal = board().center({t.col, t.row});
        t.health = get(stats_of(t), "hp");
      }
    if (over()) return;
    pan(dt);
    keys();
    if (input.clicked() && input.mouse_over()) {
      if (big() && minimap().contains(input.mouse())) {
        // A click on the minimap looks there.
        const Rectangle m = minimap();
        look_at({board().at.x + (input.mouse().x - m.x) / m.width * cols * tile, board().at.y + (input.mouse().y - m.y) / m.height * rows * tile});
      } else if (view_box().contains(input.mouse())) {
        if (aiming) drop_meteor(mouse_world());
        else if (spell_aim != no_spell) cast(mouse_world());
        else click(mouse_world());
      }
    }
    // Fast forward: the world moved on in as many steps as the speed says.
    for (int i = 0; i < std::clamp(speed, 1, 3) && !over(); ++i) run(dt);
  }

  /// The world moved on by `dt` seconds.
  void run(double dt) {
    forget_stats(); // recruits walk, so auras change; and ranks, upgrades and hires since
    if (wave_running) {
      meteor_wait = std::max(0.0, meteor_wait - dt);
      blizzard_wait = std::max(0.0, blizzard_wait - dt);
      overcharge_wait = std::max(0.0, overcharge_wait - dt);
    }
    overcharge_left = std::max(0.0, overcharge_left - dt);
    for (double* w : {&heal_wait, &haste_wait, &lightning_wait, &quake_wait, &haste_left}) *w = std::max(0.0, *w - dt);
    flash = std::max(0.0, flash - dt);
    spawn(dt);
    move_recruits(dt);
    move_enemies(dt);
    foe_patterns(dt);
    move_bullets(dt);
    burn(dt);
    fire(dt);
    keep_fire(dt);
    skills(dt);
    move_orbs(dt);
    move_shots(dt);
    for (Burst& b : bursts) b.left -= dt;
    std::erase_if(bursts, [](const Burst& b) { return b.left <= 0; });
    for (Arc& a : arcs) a.left -= dt;
    std::erase_if(arcs, [](const Arc& a) { return a.left <= 0; });
    if (wave_running && enemies.empty() && wave_time > waves.length(wave)) {
      wave_running = false, bullets.clear();
      const int interest = int(money * rule("interest"));
      int income = 0;
      for (const Tower& t : towers) income += int(get(stats_of(t), "income"));
      money += 15 + 4 * wave + interest + income;
      if (income > 0) log("The treasuries paid {}", income);
      if (const int academies = int(std::ranges::count_if(buildings, [](const Building& b) { return b.kind == academy_building; })))
        bonus_stars += academies;
      const std::string leapt = leaps > 0 ? std::format("; {} leapt the maze", leaps) : std::string();
      if (interest > 0) log("Wave {} held; {} in interest{}", wave + 1, interest, leapt);
      else log("Wave {} held{}", wave + 1, leapt);
      leaps = 0;
    }
  }

  void draw(Graphics& g) override {
    ensure_ways();
    g.fill_rectangle(screen(), Color::hex(0x1b2418));
    clamp_cam();
    {
    auto inside = g.clipped(view_box());
    auto shifted = g.moved(Vector2{} - cam);
    const Grid b = board();
    const int c0 = std::max(0, int(cam.x / tile)), c1 = std::min(cols, int((cam.x + view_box().width) / tile) + 1);
    const int r0 = std::max(0, int(cam.y / tile)), r1 = std::min(rows, int((cam.y + view_box().height) / tile) + 1);
    for (int r = r0; r < r1; ++r)
      for (int c = c0; c < c1; ++c) {
        const Rectangle cell{b.at.x + c * tile + 1, b.at.y + r * tile + 1, tile - 2, tile - 2};
        const char t = tile_of({c, r});
        if (water(t)) {
          g.fill_rectangle({cell.x - 1, cell.y - 1, tile, tile}, Color::hex(0x24507a));
          g.draw_line({cell.x + 10, cell.y + 22}, {cell.x + 26, cell.y + 18}, Color::hex(0x4a80b0), 2);
          continue;
        }
        g.fill_rectangle(cell, t == '.' || t == 'x' ? Color::hex(0x2f4a2a) : is_keep(t) && big() ? Color::hex(0x9a8050) : Color::hex(0x8a7650));
        if (t == 'x') g.fill_circle(b.center({c, r}), tile * 0.36, Color::hex(0x8a8a80), Color::hex(0x55554e));
      }
    if (tile_of(exit_cell) == 'B') { // on the others the keep's own tiles are seen
      const Vector2 at = exit_point;
      const Color stone = Color::hex(0xb8b0a0), dark = Color::hex(0x6a6458);
      g.fill_rectangle({at.x - 22, at.y - 8, 44, 30}, stone, dark, 2);
      for (const double x : {-24.0, 12.0}) {
        g.fill_rectangle({at.x + x, at.y - 18, 12, 40}, stone, dark, 2);
        g.fill_rectangle({at.x + x - 2, at.y - 24, 16, 8}, stone, dark, 2);
      }
      g.fill_rectangle({at.x - 7, at.y + 4, 14, 18}, Color::hex(0x3a3028), 4);
    }
    for (const Cell in : entries) // where they come from, until they do
      if (wave < 0 && !big()) {
        const Vector2 at = b.center(in);
        const auto next = b.downhill(flow, in);
        const Vector2 way = next ? (b.center(*next) - at).normalized() : Vector2{1, 0}, side{-way.y, way.x};
        for (const double on : {-14.0, 0.0, 14.0})
          g.fill_shape({at + way * (on + 8), at + way * (on - 4) + side * 10.0, at + way * (on - 4) - side * 10.0}, Color::hex(0xffe0a0).faded(0.7));
      }
    for (const Wall& w : walls) {
      const Rectangle box{b.at.x + w.col * tile + 4, b.at.y + w.row * tile + 4, tile - 8, tile - 8};
      const Rectangle whole{b.at.x + w.col * tile, b.at.y + w.row * tile, tile, tile};
      if (w.kind == moat_defense) {
        g.fill_rectangle(whole, Color::hex(0x2a5a8a));
        g.draw_line({whole.x + 8, whole.y + 20}, {whole.x + 24, whole.y + 16}, Color::hex(0x6aa0d0), 2);
        g.draw_line({whole.x + 28, whole.y + 38}, {whole.x + 46, whole.y + 34}, Color::hex(0x6aa0d0), 2);
      } else if (w.kind == tar_defense) {
        g.fill_rectangle(box, Color::hex(0x2a2018), Color::hex(0x1a1410), 10);
        g.fill_circle({box.x + 14, box.y + 16}, 4, Color::hex(0x4a3a28));
        g.fill_circle({box.x + 32, box.y + 30}, 5, Color::hex(0x4a3a28));
      } else if (w.kind == spikes_defense) {
        for (int n = 0; n < 3; ++n)
          for (int m = 0; m < 3; ++m) {
            const Vector2 at{box.x + 8 + n * 16, box.y + 14 + m * 14};
            g.fill_shape({{at.x, at.y - 7}, {at.x + 5, at.y + 4}, {at.x - 5, at.y + 4}}, Color::hex(0xb0b0b8));
          }
      } else {
        g.fill_rectangle(box, Color::hex(0x9a8f7a), Color::hex(0x6a604e), 4);
        if (w.hp < 80) g.fill_rectangle({box.x, box.y - 5, box.width * std::max(0.0, w.hp / 80), 3}, Color::hex(0xe0a040));
      }
    }
    for (const Building& bu : buildings) {
      const BuildingInfo& info = building_info[std::size_t(bu.kind)];
      const Rectangle box{b.at.x + bu.col * tile + 5, b.at.y + bu.row * tile + 5, tile * 2 - 10, tile * 2 - 10};
      g.fill_rectangle({box.x + 6, box.y + 10, box.width, box.height}, Color::hex(0x000000).faded(0.25), 8);
      g.fill_rectangle(box, Color::hex(0x6a5a48), Color::hex(0x3a3028), 8);
      g.fill_shape({{box.x - 4, box.y + 30}, {box.x + box.width / 2, box.y - 6}, {box.x + box.width + 4, box.y + 30}},
                   Color::hex(info.roof));
      const Vector2 mid = middle_of(bu) + Vector2{0, 10};
      if (bu.kind == infirmary_building) {
        g.fill_rectangle({mid.x - 4, mid.y - 13, 8, 26}, Color::hex(0xd03030));
        g.fill_rectangle({mid.x - 13, mid.y - 4, 26, 8}, Color::hex(0xd03030));
        g.draw_circle(mid, tile * 3, Color::hex(0x90ff90).faded(0.15), 1);
      } else if (bu.kind == sanctum_building) {
        g.fill_shape({{mid.x, mid.y - 14}, {mid.x + 12, mid.y + 10}, {mid.x - 12, mid.y + 10}}, Color::hex(0xd0b0ff));
      } else if (bu.kind == forge_building) {
        g.fill_rectangle({mid.x - 14, mid.y - 4, 28, 8}, Color::hex(0x303030));
        g.fill_rectangle({mid.x - 6, mid.y + 4, 12, 10}, Color::hex(0x303030));
      } else if (bu.kind == academy_building) {
        g.fill_rectangle({mid.x - 13, mid.y - 9, 26, 18}, Color::hex(0xe8e0c8), Color::hex(0x6a5a40), 2);
        g.draw_line({mid.x, mid.y - 9}, {mid.x, mid.y + 9}, Color::hex(0x6a5a40), 2);
      } else {
        for (int n = 0; n < 3; ++n) g.draw_line({mid.x - 12 + n * 12, mid.y - 12}, {mid.x - 12 + n * 12, mid.y + 12}, Color::hex(0xc0c0c8), 3);
      }
      g.draw_text(info.name, {box.x + 6, box.y + box.height - 18}, 13, Color::hex(0xffffff).faded(0.85));
    }
    if (maps[std::size_t(map)].open) {
      // The way foes will walk now, so the player sees what a build does to it.
      // The way foes will walk now, by what each step costs them, as they walk it.
      for (const Cell in : entries) {
        Cell c = in;
        for (int n = 0; n < cols * rows; ++n) {
          g.fill_circle(b.center(c), 3, Color::hex(0xe8d8a0).faded(0.45));
          const auto next = b.downhill(flow, c);
          if (!next) break;
          c = *next;
        }
      }
    }
    for (const Fire& f : fires)
      g.fill_circle(f.at, f.radius, Color::hex(0xff6a20).faded(0.18 + 0.12 * std::min(1.0, f.left)));
    draw_hover(g);
    for (int i = 0; i < int(towers.size()); ++i) {
      const Tower& t = towers[std::size_t(i)];
      if (down(t)) {
        // Fallen: a mark at the base, with the seconds before it rises.
        const Vector2 at = base_point() + Vector2{-tile * 0.25 * (i % 4), -tile * 0.55};
        g.fill_circle(at, tile * 0.14, tower_kinds[t.kind].color.faded(0.35));
        g.draw_text(std::format("{:.0f}", t.down_for), {at.x - 6, at.y - 24}, 14, Color::hex(0xffffff).faded(0.8));
        continue;
      }
      const bool in_party = std::ranges::find(party, t.id) != party.end();
      if (i == selected || in_party)
        if (t.at.distance_to(t.goal) > 2) g.draw_line(t.at, t.goal, Color::hex(0xfff060).faded(0.35), 1);
      draw_tower(g, t, i == selected, in_party);
    }
    if (overcharge_left > 0)
      for (const Tower& t : towers) g.draw_circle(center_of(t), tile * 0.48, Color::hex(0xfff060).faded(0.7), 2);
    for (const Enemy& e : enemies)
      if (!flies(e)) draw_enemy(g, e);
    for (const Enemy& e : enemies)
      if (flies(e)) draw_enemy(g, e);
    for (const Shot& s : shots) {
      if (s.tower_kind < 0) { // a meteor, falling
        const Vector2 back = s.at - (s.toward - s.at).normalized() * 60;
        g.draw_line(back, s.at, Color::hex(0xffa040).faded(0.5), 8);
        g.fill_circle(s.at, 12, Color::hex(0xfff0c0), Color::hex(0xff6020));
      } else {
        g.fill_circle(s.at, s.hit.splash > 0 ? 5 : 3, tower_kinds[s.tower_kind].color.lighter(0.4));
      }
    }
    for (const Arc& a : arcs) draw_arc(g, a);
    // Skills under way: beams held, blades turning; and foes' bullets.
    for (const Tower& t : towers) {
      if (down(t)) continue;
      if (t.beam_left > 0)
        for (const Enemy& e : enemies)
          if (e.id == t.beam_on) {
            g.draw_line(t.at, where(e), Color::hex(0xb070ff).faded(0.35), 9);
            g.draw_line(t.at, where(e), Color::hex(0xf0d8ff), 3);
          }
      if (t.orbit_left > 0) {
        const int blades = std::max(1, int(get(stats_of(t), "skill_shots")));
        for (int blade = 0; blade < blades; ++blade) {
          const double a = t.orbit_angle + 6.2832 * blade / blades;
          const Vector2 at = t.at + Vector2{std::cos(a), std::sin(a)} * (tile * 0.9);
          g.fill_shape({at + Vector2{std::cos(a + 1.57), std::sin(a + 1.57)} * 9.0, at + Vector2{std::cos(a), std::sin(a)} * 4.0,
                        at - Vector2{std::cos(a + 1.57), std::sin(a + 1.57)} * 9.0, at - Vector2{std::cos(a), std::sin(a)} * 4.0},
                       Color::hex(0xe8e0c8));
        }
      }
    }
    for (const Bullet& shot : bullets) g.fill_circle(shot.at, 4, Color::hex(0xffd0f0), Color::hex(0xd060a0));
    for (const Orb& o : orbs) {
      const double fade = std::min(1.0, o.left * 2);
      g.fill_circle(o.at, tile * 0.22, Color::hex(0xb070ff).faded(0.35 * fade));
      g.draw_circle(o.at, tile * 0.22, Color::hex(0xe8d0ff).faded(0.9 * fade), 2);
      g.fill_circle(o.at + Vector2{-tile * 0.07, -tile * 0.08}, tile * 0.05, Color::hex(0xffffff).faded(0.8 * fade));
    }
    for (const Burst& bu : bursts) {
      const double t = bu.left / 0.25;
      if (bu.look == 1) g.draw_circle(bu.at, bu.radius * (1.1 - t * 0.6), Color::hex(0x90ff90).faded(t * 0.7), 2);
      else if (bu.look == 2) g.draw_circle(bu.at, bu.radius * (0.4 + t * 0.6), Color::hex(0x60ffe0).faded(t * 0.8), 3);
      else if (bu.look == 3) g.fill_circle(bu.at, bu.radius * (1.1 - t * 0.3), Color::hex(0x70d040).faded(t * 0.3));
      else if (bu.look == 4) g.draw_circle(bu.at, bu.radius * (1.4 - t), Color::hex(0xfff0a0).faded(t * 0.8), 2);
      else g.fill_circle(bu.at, bu.radius * (1.2 - t * 0.2), Color::hex(0xffd080).faded(t * 0.5));
    }
    if (aiming && input.mouse_over()) {
      const double r = rule("meteor_radius") * tile;
      g.fill_circle(mouse_world(), r, Color::hex(0xff6020).faded(0.15));
      g.draw_circle(mouse_world(), r, Color::hex(0xff8040), 2);
    }
    if (spell_aim != no_spell && input.mouse_over()) {
      const Color c = spell_aim == heal_spell ? Color::hex(0x90ff90) : spell_aim == lightning_spell ? Color::hex(0xd8c8ff) : Color::hex(0xc0a060);
      g.draw_circle(mouse_world(), tile * (spell_aim == lightning_spell ? 2 : 2.5), c, 2);
    }
    }
    if (big()) draw_minimap(g);
    if (const std::string words = advice(); !words.empty()) {
      // At the board's lower edge. It is drawn and no component, so that a click on it goes to the board.
      const Vector2 room = g.measure_text(words, 17, 600);
      const Rectangle box{view_box().x + view_box().width / 2 - 316 - (big() ? 112 : 0), view_box().y + view_box().height - room.y - 28, 632, room.y + 20};
      g.fill_rectangle(box, Color::hex(0x10181f).faded(0.92), 8);
      g.draw_rectangle(box, Color::hex(0xffd860).faded(0.7), 2, 8);
      g.draw_text(words, Rectangle{box.x + 16, box.y + 10, 600, room.y}, 17, Color::hex(0xfff4d0), Align::Start);
    }
    if (flash > 0) g.fill_rectangle(screen(), Color::hex(0xe8f8ff).faded(flash * 0.6));
  }

private:
  living::Waves waves;
  int written_waves = 0; ///< those the faction's text has; grown ones come after
  int waves_of = -1;     ///< the faction `waves` were read for

  const Faction& foes() const { return factions[std::size_t(std::clamp(faction, 0, int(factions.size()) - 1))]; }
  /// The faction's waves, read again when the faction is not the one they were read for (a run
  /// begun, or kept across a reload); grown ones grown again as far as the run has gone.
  void load_waves() {
    std::string why;
    if (auto w = living::Waves::parse(foes().waves, &why)) waves = std::move(*w);
    else log("{}'s waves do not read: {}", foes().name, why);
    written_waves = int(waves.waves.size()), waves_of = faction;
    if (endless) grow_waves(wave + 2);
  }

  /// Grows waves past the written ones until there are `count`; the same ones each time.
  void grow_waves(int count) {
    if (written_waves == 0) return;
    std::vector<living::Kind> kinds;
    for (const Threat& t : foes().threats)
      if (t.kind) kinds.push_back({t.kind, t.cost, written_waves + t.from, t.most});
    double last = 0;
    for (const living::Group& g : waves.waves[std::size_t(written_waves - 1)].groups)
      for (const Threat& t : foes().threats)
        if (t.kind && g.kind == t.kind) last += g.count * t.cost;
    while (int(waves.waves.size()) < count) {
      const int n = int(waves.waves.size()); // its index; the first grown one is written_waves
      living::Wave w = living::grown(n, kinds, last * std::pow(endless_growth, n - written_waves + 1), std::uint64_t(map));
      if ((n + 1) % 5 == 0) w.groups.insert(w.groups.begin(), {foes().boss, 1 + (n - written_waves) / 10, 6, 0});
      waves.waves.push_back(std::move(w));
    }
  }
  std::array<living::Tree, tower_kinds.size()> trees;
  std::vector<living::Effect> common_effects, research_effects;
  std::array<std::vector<living::Effect>, tower_kinds.size()> own_effects;
  living::Tree research_tree;
  // Worked out from the research when it is first needed, and again if it changes (as when the
  // kept research is given back after the state is made).
  mutable bool prepared = false;
  mutable std::vector<std::string> prepared_for;
  mutable living::Stats rules;
  mutable std::array<living::Stats, tower_kinds.size()> bases;

  void ready() const {
    if (prepared && prepared_for == research) return;
    prepared = true, prepared_for = research;
    numbers.clear(); // they were worked out from the research before
    rules = research_tree.apply(living::apply({}, research_effects), research);
    for (std::size_t k = 0; k < tower_kinds.size(); ++k) {
      // A tower's numbers: the common ones, its own, then the research's for its kind.
      std::string prefix = tower_kinds[k].name;
      std::ranges::transform(prefix, prefix.begin(), [](char c) { return char(std::tolower(c)); });
      prefix += ".";
      std::vector<living::Effect> researched;
      for (const std::string& id : research)
        if (const living::Node* n = research_tree.find(id))
          for (living::Effect e : n->does)
            if (e.stat.starts_with(prefix)) e.stat.erase(0, prefix.size()), researched.push_back(std::move(e));
      bases[k] = living::apply(living::apply(living::apply({}, common_effects), own_effects[k]), researched);
    }
  }
  /// A number the research sets for the run: "money", "bounty", "cooldown"...
  double rule(std::string_view name) const { return ready(), get(rules, name); }
  const living::Stats& base_of(int kind) const { return ready(), bases[std::size_t(kind)]; }
  int tower_cost(int kind) const { return int(std::lround(tower_kinds[std::size_t(kind)].cost * rule("tower_cost"))); }
  int upgrade_cost(const living::Node& n) const { return int(std::lround(n.cost * rule("upgrade_cost"))); }

  // ---- the run's end ----
  /// Every written wave held, whatever came after.
  bool won() const { return held() >= written_waves; }
  /// Waves held: every one sent and ended, but for the one the keep fell in.
  int held() const { return std::max(0, lives > 0 && !wave_running ? wave + 1 : wave); }
  int stars_won() const { return held() + (won() ? stars_for_winning : 0) + bonus_stars; }
  void leave_run();

  // ---- the powers ----
  static std::string power_label(const char* key, const char* name, double wait, const char* state) {
    return wait > 0 ? std::format("{} {}: back in {:.0f} s", key, name, std::ceil(wait))
                    : std::format("{} {}{}", key, name, state);
  }
  void drop_meteor(Vector2 at) {
    aiming = false;
    if (meteor_wait > 0 || !board().cell_at({at.x, at.y})) return;
    meteor_wait = meteor_every * rule("cooldown");
    Shot m;
    m.at = at - Vector2{160, 420}, m.toward = at, m.tower_kind = -1, m.speed = 900;
    m.hit = {.damage = rule("meteor_damage"), .splash = rule("meteor_radius") * tile, .burn = meteor_burn, .burn_time = 3,
             .air = true};
    shots.push_back(std::move(m));
    play(heard(900, 120, 0.5));
  }
  /// A spell from the sanctum: aimed ones wait for a click; Haste is cast at once.
  void ready_spell(int spell) {
    if (!has(sanctum_building) || over()) return;
    const double wait = spell == heal_spell ? heal_wait : spell == lightning_spell ? lightning_wait : quake_wait;
    if (wait > 0) return;
    aiming = false, spell_aim = spell_aim == spell ? no_spell : spell;
  }
  void haste() {
    if (!has(sanctum_building) || haste_wait > 0 || over()) return;
    haste_wait = haste_every, haste_left = 8;
    log("Haste: every hero half again as quick, for 8 s");
    play(heard(500, 1000, 0.2));
  }
  void cast(Vector2 at) {
    const int spell = std::exchange(spell_aim, no_spell);
    const double power = 1 + 0.2 * std::max(0, wave);
    if (spell == heal_spell) {
      heal_wait = heal_spell_every;
      for (Tower& t : towers)
        if (!down(t) && t.at.distance_to(at) <= tile * 2.5) t.health = std::min(get(stats_of(t), "hp"), t.health + get(stats_of(t), "hp") * 0.6);
      bursts.push_back({at, tile * 2.5, 0.5, 1});
    } else if (spell == lightning_spell) {
      lightning_wait = lightning_every;
      std::vector<int> struck;
      Vector2 from = at - Vector2{0, tile * 3};
      for (int n = 0; n < 8; ++n) {
        const auto near_ones = near(n == 0 ? at : from, n == 0 ? tile * 2 : tile * 2.5, struck);
        if (near_ones.empty()) break;
        Enemy& e = *near_ones.front();
        arcs.push_back({from, where(e), 0.3});
        hurt(e, 80 * power, 0, 0, true);
        struck.push_back(e.id), from = where(e);
      }
    } else if (spell == quake_spell) {
      quake_wait = quake_every;
      for (Enemy& e : enemies)
        if (!flies(e) && where(e).distance_to(at) <= tile * 2.5) {
          hurt(e, 40 * power, 0, 0);
          if (!enemy_kinds[e.kind].boss) e.stunned_for = std::max(e.stunned_for, 2.5);
        }
      bursts.push_back({at, tile * 2.5, 0.5, 0});
      flash = 0.2;
    }
    reap();
  }
  void blizzard() {
    if (rule("blizzard") <= 0 || blizzard_wait > 0 || over()) return;
    blizzard_wait = blizzard_every * rule("cooldown");
    flash = 0.6;
    for (Enemy& e : enemies) {
      if (enemy_kinds[e.kind].boss) {
        e.slowed = std::max(e.slow_for > 0 ? e.slowed : 0.0, 0.5), e.slow_for = std::max(e.slow_for, 4.0);
      } else {
        e.frozen_for = blizzard_hold, e.guard_for = blizzard_hold + freeze_guard;
      }
    }
    log("Blizzard: {} foes frozen", enemies.size());
    play(heard(1400, 700, 0.4));
  }
  void overcharge() {
    if (rule("overcharge") <= 0 || overcharge_wait > 0 || over()) return;
    overcharge_wait = overcharge_every * rule("cooldown");
    overcharge_left = overcharge_for;
    play(heard(300, 1200, 0.3));
  }
  std::vector<Cell> entries; ///< the ways in, 'A' on the map; foes take them in turn
  std::vector<Vector2> entry_points; ///< a tile off the board, beyond each
  Cell exit_cell;
  Vector2 exit_point;                ///< a tile off the board, beyond it
  std::vector<int> flow;            ///< each tile's cost to the keep, by core/grid's costs_to
  std::vector<int> sapper_flow;     ///< the same for a sapper, whose way may go through walls
  int laid_for = -1;                ///< the map the ways were laid for; -1: not yet
  int ways_version = 0;             ///< one more each time they are laid again
  std::size_t laid_walls = 0;
  /// What stands on each tile, by its index: the first of `walls` and of `buildings` there, or -1. A foe asks at every
  /// step, and a way looks at every tile of the board, so neither goes through all of them.
  std::vector<int> wall_on, building_on;
  /// The ways laid again only when the map or the defenses changed.
  void ensure_ways() {
    if (laid_for != map || laid_walls != walls.size() + 1000 * buildings.size())
      lay_ways(), laid_walls = walls.size() + 1000 * buildings.size();
  }

  static double get(const living::Stats& s, std::string_view name) {
    const auto at = s.find(name);
    return at == s.end() ? 0 : at->second;
  }
  static int item_named(std::string_view id) {
    for (int i = 0; i < int(items.size()); ++i)
      if (id == items[std::size_t(i)].id) return i;
    return -1;
  }
  /// The items' effects, read once.
  static const std::vector<std::vector<living::Effect>>& item_effects() {
    static const auto read = [] {
      std::vector<std::vector<living::Effect>> out;
      for (const Item& it : items) out.push_back(living::parse_effects(it.does).value_or(std::vector<living::Effect>{}));
      return out;
    }();
    return read;
  }
  /// The chosen hero buys an item at the forge; a weapon or charm it has is given up for it.
  void equip(int i) {
    Tower* t = selected_tower();
    const Item& it = items[std::size_t(i)];
    if (!t || !has(forge_building) || money < it.cost) return;
    if (std::ranges::find(t->gear, std::string(it.id)) != t->gear.end()) return;
    std::erase_if(t->gear, [&](const std::string& id) { const int j = item_named(id); return j >= 0 && items[std::size_t(j)].slot == it.slot; });
    t->gear.push_back(it.id), money -= it.cost, t->spent += it.cost;
    forget_stats();
    log("The {} took up the {}: {}", tower_kinds[t->kind].name, it.name, it.says);
  }
  static int kind_named(std::string_view name) {
    for (int k = 0; k < int(enemy_kinds.size()); ++k)
      if (name == enemy_kinds[k].name) return k;
    return -1;
  }
  static bool flies(const Enemy& e) { return enemy_kinds[e.kind].flies; }
  /// What lifts a recruit's numbers for now, beyond what it is and carries.
  struct Lift {
    double damage = 0, faster = 0, reach = 0, pierce = 0; ///< from the banners in reach
    bool drill = false, medicine = false, march = false, haste = false;
    int rank = 0;
    double lookout = 0; ///< a lookout's reach, beside a wall
    bool operator==(const Lift&) const = default;
  };
  /// A recruit's numbers as they were last worked out, and what for.
  struct Numbers {
    int step = -1; ///< the step they were last asked for in
    int kind = -1;
    std::vector<std::string> taken, gear;
    living::Stats own, now; ///< its kind's, its tree's and its gear's; and those lifted (none: not worked out yet)
    double aura = 0;        ///< a banner's reach and what it gives, which gear does not change
    Lift gives, lift;
  };
  /// A recruit's numbers, looked at once a step, when they are first asked for (`forget_stats` at each step's start and
  /// when a recruit changes), and kept by its id: every foe asks them of every recruit, every step. They are worked out
  /// again only when something they come from is another than it was, since that was most of what a big fight cost.
  const living::Stats& stats_of(const Tower& t) const {
    ready();
    Numbers& n = numbers[key_of(t)];
    if (n.step == stats_step && !n.now.empty()) return n.now;
    n.step = stats_step;
    own_numbers(t, n);
    if (const Lift lift = lift_of(t); n.now.empty() || lift != n.lift) n.lift = lift, n.now = lifted(n.own, lift);
    return n.now;
  }
  void forget_stats() const { ++stats_step; }
  mutable int stats_step = 0;
  mutable std::unordered_map<int, Numbers> numbers;
  /// By its id, or by its place among the others before it has one.
  int key_of(const Tower& t) const { return t.id != 0 ? t.id : -1 - int(&t - towers.data()); }
  /// Makes `n` a recruit's own numbers, its kind's, its tree's and its gear's, where they were for something else.
  void own_numbers(const Tower& t, Numbers& n) const {
    if (n.kind == t.kind && n.taken == t.taken && n.gear == t.gear) return;
    n.kind = t.kind, n.taken = t.taken, n.gear = t.gear, n.now.clear();
    n.own = trees[t.kind].apply(base_of(t.kind), t.taken);
    n.aura = get(n.own, "aura");
    n.gives = {.damage = get(n.own, "aura_damage"), .faster = get(n.own, "aura_speed"), .reach = get(n.own, "aura_range"),
               .pierce = get(n.own, "aura_pierce")};
    for (const std::string& id : t.gear)
      if (const int i = item_named(id); i >= 0) n.own = living::apply(std::move(n.own), item_effects()[std::size_t(i)]);
  }
  Lift lift_of(const Tower& t) const {
    Lift l{.drill = studied("drill"), .medicine = studied("medicine"), .march = studied("march"), .haste = haste_left > 0, .rank = rank_of(t)};
    // Banners in reach: the best of each kind of aura, not their sum, as Warcraft's auras.
    for (const Tower& b : towers) {
      if (&b == &t || b.kind != banner_kind || down(b)) continue;
      Numbers& n = numbers[key_of(b)];
      own_numbers(b, n);
      if (center_of(b).distance_to(center_of(t)) > n.aura * tile + 1) continue;
      l.damage = std::max(l.damage, n.gives.damage), l.faster = std::max(l.faster, n.gives.faster);
      l.reach = std::max(l.reach, n.gives.reach), l.pierce = std::max(l.pierce, n.gives.pierce);
    }
    if (const double more = rule("lookout"); more > 0 && beside_wall(t)) l.lookout = more;
    return l;
  }
  static living::Stats lifted(living::Stats s, const Lift& l) {
    s["damage"] *= 1 + l.damage, s["reload"] /= 1 + l.faster, s["range"] += l.reach, s["pierce"] += l.pierce;
    if (l.drill) s["damage"] *= 1.1;
    if (l.medicine) s["regen"] += 4;
    if (l.march) s["pace"] *= 1.25;
    if (l.haste) s["reload"] /= 1.5, s["pace"] *= 1.5;
    if (l.rank > 0) s["damage"] *= 1 + rank_damage * l.rank, s["hp"] *= 1 + 0.15 * l.rank;
    if (l.lookout > 0) s["range"] *= 1 + l.lookout;
    return s;
  }
  static int rank_of(const Tower& t) {
    int rank = 0;
    while (rank < int(rank_kills.size()) && t.kills >= rank_kills[std::size_t(rank)]) ++rank;
    return rank;
  }
  bool wall_at(Cell c) const {
    const Wall* w = defense_at(c);
    return w && w->kind == wall_defense;
  }
  bool beside_wall(const Tower& t) const {
    return wall_at({t.col + 1, t.row}) || wall_at({t.col - 1, t.row}) || wall_at({t.col, t.row + 1}) || wall_at({t.col, t.row - 1});
  }
  int wall_cost() const { return int(std::lround(rule("wall_cost"))); }
  int defense_cost(int kind) const { return kind == wall_defense ? wall_cost() : defense_costs[std::size_t(kind)]; }
  bool building() const { return choice >= wall_choice && choice < wall_choice + defense_kinds; }
  static constexpr int building_choice = wall_choice + defense_kinds; ///< and on: clicks put up a building
  bool raising() const { return choice >= building_choice && choice < building_choice + building_kinds; }
  /// The building on a tile, if any.
  const Building* building_at(Cell c) const {
    const int i = on_tile(building_on, c);
    return i < 0 ? nullptr : &buildings[std::size_t(i)];
  }
  int on_tile(const std::vector<int>& what, Cell c) const {
    return board().inside(c) && !what.empty() ? what[std::size_t(board().index(c))] : -1;
  }
  bool has(int kind) const {
    return std::ranges::any_of(buildings, [&](const Building& b) { return b.kind == kind; });
  }
  Vector2 middle_of(const Building& b) const { return board().center({b.col, b.row}) + Vector2{tile / 2, tile / 2}; }
  /// The nearest barracks to a point, or the keep where there is none: where heroes come and rise.
  Vector2 muster(Vector2 near) const {
    Vector2 best = base_point();
    double nearest = 1e18;
    for (const Building& b : buildings)
      if (b.kind == barracks_building)
        if (const double d = middle_of(b).distance_to(near); d < nearest) nearest = d, best = middle_of(b) + Vector2{0, tile * 1.2};
    return best;
  }
  /// Puts up a building with its top left on a tile: four tiles of free open ground, leaving the ways open.
  void raise(int kind, Cell at) {
    const BuildingInfo& info = building_info[std::size_t(kind)];
    for (int dc = 0; dc < 2; ++dc)
      for (int dr = 0; dr < 2; ++dr)
        if (!maps[std::size_t(map)].open || !buildable({at.col + dc, at.row + dr})) return log("No {} there: the ground is not free", info.name);
    const Grid b = board();
    const auto after = b.distances_to(exit_cell, [&](Cell x) {
      return (x.col >= at.col && x.col <= at.col + 1 && x.row >= at.row && x.row <= at.row + 1) || !walkable(x);
    });
    for (const Cell in : entries)
      if (after[std::size_t(b.index(in))] < 0) return log("No {} there: that would close the way", info.name);
    if (money < info.cost) return log("Not enough money for {}", info.name);
    money -= info.cost;
    buildings.push_back({at.col, at.row, kind});
    log("{} raised at {},{}: {}", info.name, at.col, at.row, info.says);
    lay_ways();
    play(heard(260, 520, 0.15));
  }
  void study(int i) {
    const Study& st = studies_offered[std::size_t(i)];
    if (!has(academy_building) || std::ranges::find(studies, std::string(st.id)) != studies.end() || money < st.cost) return;
    money -= st.cost, studies.push_back(st.id);
    if (std::string_view(st.id) == "fortify") lives += 40;
    log("Studied: {}, {}", st.name, st.says);
  }
  bool studied(std::string_view id) const { return std::ranges::find(studies, std::string(id)) != studies.end(); }
  /// The key that builds a defense: 7, 8, 9 and 0.
  static Key defense_key(int kind) { return Key(int(Key::Num1) + wall_choice + kind); }
  /// The specialization a tower took, or empty.
  std::string way_of(const Tower& t) const {
    std::string way;
    for (const std::string& id : t.taken)
      if (const living::Node* n = trees[t.kind].find(id); n && !n->branch.empty()) way = id;
    return way;
  }
  /// How many upgrades the longest way through its kind's tree has.
  int path_length(int kind) const {
    int most = 0;
    for (const living::Node& n : trees[std::size_t(kind)].nodes) most = std::max(most, trees[std::size_t(kind)].depth(n.id) + 1);
    return most;
  }

  // ---- the board ----

  Grid board() const {
    return {.cols = cols, .rows = rows, .at = {24, 60}, .tile = tile};
  }
  char tile_of(Cell c) const {
    if (c.col < 0 || c.row < 0 || c.col >= cols || c.row >= rows) return 'x';
    const auto& lines = rows_of(map);
    if (c.row >= int(lines.size()) || c.col >= int(lines[std::size_t(c.row)].size())) return 'x';
    return lines[std::size_t(c.row)][std::size_t(c.col)];
  }
  bool built_on(Cell c) const { return defense_at(c) != nullptr; }
  const Wall* defense_at(Cell c) const {
    const int i = on_tile(wall_on, c);
    return i < 0 ? nullptr : &walls[std::size_t(i)];
  }
  static bool is_keep(char t) { return t == 'K' || t == 'B'; }
  /// Ground a foe on foot may walk at all (a path, a way in, the keep, or open ground), defenses aside.
  bool ground(Cell c) const {
    const char t = tile_of(c);
    return t == '=' || t == 'A' || is_keep(t) || (t == '.' && maps[std::size_t(map)].open);
  }
  static bool water(char t) { return t == 'w'; }
  /// Where a foe on foot can go: ground with no wall or moat on it.
  bool walkable(Cell c) const {
    if (!ground(c) || building_at(c)) return false;
    const Wall* d = defense_at(c);
    return !d || (d->kind != wall_defense && d->kind != moat_defense);
  }
  /// What stepping into a tile costs a foe on foot, for `core/grid`'s `costs_to`: tar and spikes
  /// cost more, so foes go round them where that is cheaper; a wall only a sapper's way, to break.
  int step_cost(Cell c, bool sapper) const {
    if (!ground(c) || building_at(c)) return -1;
    if (const Wall* d = defense_at(c)) switch (d->kind) {
        case wall_defense: return sapper ? 6 : -1;
        case moat_defense: return -1;
        case tar_defense: return 6;
        case spikes_defense: return 5;
        default: break;
      }
    return 1;
  }
  bool buildable(Cell c) const { return tile_of(c) == '.' && !built_on(c) && !building_at(c); }
  /// The point a tile beyond an edge tile, off the board: where foes come from or go to.
  Vector2 off_board(Cell c) const {
    const Vector2 at = board().center(c);
    if (c.col == 0) return at - Vector2{tile, 0};
    if (c.col == cols - 1) return at + Vector2{tile, 0};
    if (c.row == 0) return at - Vector2{0, tile};
    if (c.row == rows - 1) return at + Vector2{0, tile};
    return at;
  }
  /// Where foes come in and go out, and every tile's steps to the way out.
  void lay_ways() {
    const auto& lines = rows_of(map);
    rows = int(lines.size()), cols = lines.empty() ? 16 : int(lines.front().size());
    laid_for = map, ++ways_version;
    const Grid b = board();
    wall_on.assign(std::size_t(b.count()), -1), building_on.assign(std::size_t(b.count()), -1);
    for (int i = int(walls.size()) - 1; i >= 0; --i)
      if (b.inside({walls[std::size_t(i)].col, walls[std::size_t(i)].row})) wall_on[std::size_t(b.index({walls[std::size_t(i)].col, walls[std::size_t(i)].row}))] = i;
    for (int i = int(buildings.size()) - 1; i >= 0; --i)
      for (int n = 0; n < 4; ++n)
        if (const Cell c{buildings[std::size_t(i)].col + n % 2, buildings[std::size_t(i)].row + n / 2}; b.inside(c)) building_on[std::size_t(b.index(c))] = i;
    entries.clear(), entry_points.clear();
    for (int r = 0; r < rows; ++r)
      for (int c = 0; c < cols; ++c) {
        if (tile_of({c, r}) == 'A') entries.push_back({c, r}), entry_points.push_back(off_board({c, r}));
      }
    bool found = false;
    for (int r = 0; r < rows && !found; ++r)
      for (int c = 0; c < cols && !found; ++c)
        if (is_keep(tile_of({c, r}))) exit_cell = {c, r}, found = true;
    if (entries.empty()) entries.push_back({0, 0}), entry_points.push_back(off_board({0, 0}));
    exit_point = b.center(exit_cell); // the keep; foes that reach it lay siege to it there
    flow = b.costs_to(exit_cell, [this](Cell c) { return step_cost(c, false); });
    sapper_flow = b.costs_to(exit_cell, [this](Cell c) { return step_cost(c, true); });
  }
  /// Whether building on a tile would leave a foe no way out, or stand where one is walking.
  std::string closes(Cell c) const {
    if (!maps[std::size_t(map)].open) return {};
    const Grid b = board();
    const auto after = b.distances_to(exit_cell, [&](Cell x) { return x == c || !walkable(x); });
    for (const Cell in : entries)
      if (after[std::size_t(b.index(in))] < 0) return "that would close the way";
    for (const Enemy& e : enemies) {
      if (flies(e) || e.next_col < 0) continue;
      const Cell next{e.next_col, e.next_row};
      if (next == c || b.cell_at({e.at.x, e.at.y}) == c) return "a foe is there";
      if (after[std::size_t(b.index(next))] < 0) return "that would shut a foe in";
    }
    return {};
  }
  Vector2 where(const Enemy& e) const { return e.at; }
  /// The point it walks to now.
  Vector2 goal_of(const Enemy& e) const {
    if (flies(e) || e.next_col < 0) return exit_point;
    return board().center({e.next_col, e.next_row});
  }
  /// How far it has yet to go, in pixels.
  double remaining(const Enemy& e) const {
    double rest = e.at.distance_to(goal_of(e));
    if (!flies(e) && e.next_col >= 0) {
      const Grid b = board();
      const auto& field = enemy_kinds[e.kind].role == sapper_role ? sapper_flow : flow;
      const int steps = field.empty() ? 0 : std::max(0, field[std::size_t(b.index({e.next_col, e.next_row}))]);
      rest += (steps + 1) * tile;
    }
    return rest;
  }
  /// Walks it on by `step` pixels: to its tile, then downhill on the flow, then out. True when out.
  bool walk(Enemy& e, double step) {
    const Grid b = board();
    for (int turns = 0; step > 0 && turns < 8; ++turns) {
      const Vector2 goal = goal_of(e);
      const double gap = e.at.distance_to(goal);
      if (gap > step) {
        e.at += (goal - e.at) * (step / gap);
        return false;
      }
      e.at = goal, step -= gap;
      if (flies(e) || e.next_col < 0) return true;
      const Cell here{e.next_col, e.next_row};
      if (is_keep(tile_of(here))) return true; // at the keep
      e.leaping = false;
      if (enemy_kinds[e.kind].leaps && e.leap_wait <= 0)
        if (const auto land = leap_from(here)) {
          e.face_col = (land->col - here.col) / 2, e.face_row = (land->row - here.row) / 2;
          e.next_col = land->col, e.next_row = land->row;
          e.leaping = true, e.leap_wait = leap_every, ++leaps;
          continue;
        }
      const bool sapper = enemy_kinds[e.kind].role == sapper_role;
      const auto next = here == exit_cell ? std::nullopt : b.downhill(sapper ? sapper_flow : flow, here, {e.face_col, e.face_row});
      if (next && sapper)
        if (const Wall* w = defense_at(*next); w && w->kind == wall_defense) return false; // it breaks the wall first
      if (next) e.face_col = next->col - here.col, e.face_row = next->row - here.row, e.next_col = next->col, e.next_row = next->row;
      else e.next_col = -1; // at the exit, or (never, as builds that would close the way are refused) shut in
    }
    return false;
  }
  /// Where a leaper at `here` would land: two tiles on, over a wall or tower, on a tile it can
  /// walk, when that cuts at least `leap_saves` steps from its way out; the one that cuts most.
  std::optional<Cell> leap_from(Cell here) const {
    const Grid b = board();
    if (flow.empty() || here == exit_cell) return std::nullopt;
    const int from = flow[std::size_t(b.index(here))];
    std::optional<Cell> best;
    int best_saved = leap_saves - 1;
    for (const Cell d : {Cell{1, 0}, {0, 1}, {-1, 0}, {0, -1}}) {
      const Cell over{here.col + d.col, here.row + d.row}, land{here.col + 2 * d.col, here.row + 2 * d.row};
      const Wall* under = defense_at(over);
      if (!under || (under->kind != wall_defense && under->kind != moat_defense) || !walkable(land) ||
          (rule("thick_walls") > 0 && under->kind == wall_defense))
        continue;
      const int to = flow[std::size_t(b.index(land))];
      if (to < 0) continue;
      if (const int saved = from - (to + 2); saved > best_saved) best_saved = saved, best = land;
    }
    return best;
  }
  int tower_at(int c, int r) const {
    for (int i = 0; i < int(towers.size()); ++i)
      if (towers[i].col == c && towers[i].row == r) return i;
    return -1;
  }
  Vector2 center_of(const Tower& t) const { return t.health < 0 ? board().center({t.col, t.row}) : t.at; }
  static bool down(const Tower& t) { return t.down_for > 0; }
  /// Where recruits are hired and rise again: the base, at the way out.
  Vector2 base_point() const { return board().center(exit_cell); }
  /// The recruit at a point: one standing within half a tile, or one whose post is the tile.
  int recruit_at(Vector2 p) const {
    int best = -1;
    double nearest = tile * 0.5;
    for (int i = 0; i < int(towers.size()); ++i)
      if (const double d = towers[i].at.distance_to(p); !down(towers[i]) && d < nearest) nearest = d, best = i;
    if (best >= 0) return best;
    if (const auto cell = board().cell_at({p.x, p.y}))
      for (int i = 0; i < int(towers.size()); ++i)
        if (towers[i].col == cell->col && towers[i].row == cell->row && !down(towers[i])) return i;
    return -1;
  }
  /// Hires a recruit of a kind at the base, and chooses it.
  void recruit(int kind) {
    const TowerKind& k = tower_kinds[std::size_t(kind)];
    const int cost = tower_cost(kind);
    if (over()) return;
    if (money < cost) return log("Not enough money for a {}", k.name);
    money -= cost;
    Tower t;
    t.kind = kind, t.spent = cost, t.id = next_id++, t.col = exit_cell.col, t.row = exit_cell.row;
    // Side by side at the base, so the newly hired are not one on another.
    const int n = int(towers.size()) % 6;
    t.at = t.goal = muster(cam + Vector2{view_box().x + view_box().width / 2, view_box().y + view_box().height / 2}) +
                    Vector2{-tile * 0.3 * (n % 3), tile * 0.3 * (n / 3) - tile * 0.15};
    t.health = get(stats_of(t), "hp");
    towers.push_back(std::move(t));
    selected = int(towers.size()) - 1, party.clear();
    choice = -1;
    play(heard(300, 520, 0.06));
  }
  /// Sends the chosen recruits to a point, as freely as a person points: the selected one to it,
  /// the party in a ring about it.
  void send_to(Vector2 to) {
    std::vector<int> going;
    if (selected >= 0 && selected < int(towers.size())) going.push_back(selected);
    for (const int id : party)
      for (int i = 0; i < int(towers.size()); ++i)
        if (towers[i].id == id && i != selected) going.push_back(i);
    const Grid b = board();
    for (std::size_t n = 0; n < going.size(); ++n) {
      Vector2 at = to;
      if (n > 0) {
        const double a = 6.2832 * double(n - 1) / double(std::max<std::size_t>(1, going.size() - 1));
        at += Vector2{std::cos(a), std::sin(a)} * (tile * (going.size() > 7 ? 0.9 : 0.6));
      }
      at.x = std::clamp(at.x, b.at.x + 4.0, b.at.x + cols * tile - 4), at.y = std::clamp(at.y, b.at.y + 4.0, b.at.y + rows * tile - 4);
      Tower& t = towers[std::size_t(going[n])];
      t.goal = at;
      if (const auto c = b.cell_at({at.x, at.y})) t.col = c->col, t.row = c->row;
    }
  }
  /// Whether a hero can stand on a point: not in water or rock.
  bool hero_ground(Vector2 p) const {
    const auto c = board().cell_at({p.x, p.y});
    if (!c || tile_of(*c) == 'x' || water(tile_of(*c)) || building_at(*c)) return false;
    const Wall* d = defense_at(*c);
    return !d || d->kind != moat_defense;
  }

  // ---- what the player does ----

  void keys() {
    for (int k = 0; k < int(tower_kinds.size()); ++k)
      if (input.pressed(Key(int(Key::Num1) + k))) recruit(k);
    for (int d = 0; d < defense_kinds; ++d)
      if (input.pressed(defense_key(d)) && maps[std::size_t(map)].open)
        choice = choice == wall_choice + d ? -1 : wall_choice + d, selected = -1, party.clear();
    if (input.pressed(Key::A) && !towers.empty()) {
      // All of them, the first selected.
      selected = 0, party.clear();
      for (std::size_t i = 1; i < towers.size(); ++i) party.push_back(towers[i].id);
    }
    if (input.pressed(Key::Space) && can_send()) send_wave();
    if (input.pressed(Key::Escape)) {
      if (aiming || spell_aim != no_spell) aiming = false, spell_aim = no_spell;
      else if (building() || raising()) choice = -1;
      else selected = -1, party.clear();
    }
    if (input.pressed(Key::Q) && meteor_wait <= 0) aiming = !aiming, spell_aim = no_spell;
    if (input.pressed(Key::Z)) ready_spell(heal_spell);
    if (input.pressed(Key::X)) haste();
    if (input.pressed(Key::C)) ready_spell(lightning_spell);
    if (input.pressed(Key::V)) ready_spell(quake_spell);
    if (input.pressed(Key::B)) building_tab = !building_tab;
    if (input.pressed(Key::W)) blizzard();
    if (input.pressed(Key::E)) overcharge();
    if (input.pressed(Key::F)) speed = speed % 3 + 1;
    if (input.pressed(Key::U)) take(0);
    if (input.pressed(Key::I)) take(1);
    if (input.pressed(Key::S)) sell();
    if (input.pressed(Key::T)) retarget();
    if (input.pressed(Key::F9)) money += 500, log("Developer money: +500, {} now", money); // for trying things
  }

  void click(Vector2 at) {
    const auto cell = board().cell_at({at.x, at.y});
    if (!cell) {
      selected = -1, party.clear();
      return;
    }
    if (raising()) {
      raise(choice - building_choice, *cell);
      return;
    }
    if (building()) {
      // A defense: built on free ground of an open map, or, clicked again, taken down for what it cost.
      const int kind = choice - wall_choice;
      if (const auto w = std::ranges::find_if(walls, [&](const Wall& x) { return x.col == cell->col && x.row == cell->row; });
          w != walls.end()) {
        money += defense_cost(w->kind);
        walls.erase(w);
        lay_ways();
        return;
      }
      if (!maps[std::size_t(map)].open || !buildable(*cell)) return;
      const char* name = defense_names[std::size_t(kind)];
      if (kind == wall_defense || kind == moat_defense)
        if (const std::string no = closes(*cell); !no.empty()) return log("No {} there: {}", name, no);
      if (money < defense_cost(kind)) return log("Not enough money for {}", name);
      money -= defense_cost(kind);
      walls.push_back({cell->col, cell->row, kind});
      lay_ways();
      play(heard(200, 260, 0.05));
      return;
    }
    // A recruit clicked is chosen (with Shift, added to the party, or taken out of it); ground
    // clicked sends the chosen there.
    if (const int r = recruit_at(at); r >= 0) {
      if (input.shift() && selected >= 0 && r != selected) {
        const int id = towers[std::size_t(r)].id;
        if (const auto p = std::ranges::find(party, id); p != party.end()) party.erase(p);
        else party.push_back(id);
      } else {
        selected = r == selected ? -1 : r, party.clear();
      }
      return;
    }
    if (selected >= 0) send_to(at);
  }

  bool can_send() const { return !over() && !wave_running && (endless || wave + 1 < written_waves); }
  void send_wave() {
    if (!can_send()) return;
    grow_waves(wave + 2);
    ++wave;
    wave_time = 0;
    wave_running = true;
  }
  bool over() const {
    return lives <= 0 || (!endless && wave >= 0 && wave + 1 >= written_waves && !wave_running);
  }

  /// The wave the side column tells of: the one under way, else the next; -1 when none is left.
  int shown_wave() const {
    const int w = wave_running ? wave : wave + 1;
    return w < int(waves.waves.size()) ? w : -1; // grown waves are there once a wave is sent
  }
  std::string wave_title() const {
    const int w = shown_wave();
    return w < 0 ? std::string() : std::format("Wave {}, {}", w + 1, wave_running ? "under way" : "coming");
  }
  /// More than one of a kind, in words.
  static std::string many(const std::string& kind) {
    static const std::map<std::string, std::string> own{{"swarm", "swarmlings"}, {"colossus", "colossi"}, {"crossbowman", "crossbowmen"}, {"fizz", "fizzes"}, {"lich", "liches"}};
    const auto it = own.find(kind);
    return it != own.end() ? it->second : kind + "s";
  }
  std::string wave_words() const {
    const int w = shown_wave();
    if (w < 0) return {};
    std::string out;
    std::vector<std::string> told;
    for (const living::Group& gr : waves.waves[std::size_t(w)].groups) {
      out += std::format("{} {}", gr.count, gr.count == 1 ? gr.kind : many(gr.kind));
      const int k = kind_named(gr.kind);
      if (k >= 0 && *enemy_kinds[k].says && std::ranges::find(told, gr.kind) == told.end()) {
        out += std::format(": {}", enemy_kinds[k].says);
        told.push_back(gr.kind);
      }
      out += "\n";
    }
    if (w > 0) out += std::format("\nThey are {:.0f}% tougher than at first", 100 * toughening * w);
    return out;
  }

  Tower* selected_tower() { return selected >= 0 && selected < int(towers.size()) ? &towers[selected] : nullptr; }
  const Tower* selected_tower() const {
    return selected >= 0 && selected < int(towers.size()) ? &towers[selected] : nullptr;
  }
  /// The selected tower's i-th upgrade on offer, or nothing.
  const living::Node* offered(int i) const {
    const Tower* t = selected_tower();
    if (!t) return nullptr;
    const auto open = trees[t->kind].open(t->taken);
    return i < int(open.size()) ? open[std::size_t(i)] : nullptr;
  }
  void take(int i) {
    const living::Node* n = offered(i);
    if (!n || money < upgrade_cost(*n)) return;
    Tower* t = selected_tower();
    const int cost = upgrade_cost(*n);
    money -= cost, t->spent += cost;
    t->taken.push_back(n->id);
    log("{} became {}", tower_kinds[t->kind].name, n->name);
    play(heard(440, 880, 0.1));
  }
  int sell_price() const {
    const Tower* t = selected_tower();
    return t ? int(t->spent * rule("sell_back")) : 0;
  }
  void sell() {
    if (!selected_tower()) return;
    money += sell_price();
    numbers.erase(key_of(towers[std::size_t(selected)]));
    towers.erase(towers.begin() + selected);
    selected = -1, party.clear();
    lay_ways();
  }
  void retarget() {
    if (Tower* t = selected_tower()) t->prefer = (t->prefer + 1) % 5;
  }
  std::string aim_name() const {
    const Tower* t = selected_tower();
    return std::string(living::name_of(living::Prefer(t ? t->prefer : 0)));
  }
  std::string describe_selected() const {
    const Tower* t = selected_tower();
    if (!t) return {};
    const living::Stats& s = stats_of(*t);
    std::string title = tower_kinds[t->kind].name;
    if (!way_of(*t).empty())
      if (const living::Node* last = trees[t->kind].find(t->taken.back())) title = last->name; // its class's last step
    std::string out = std::format("{}  ({} of {} upgrades)\nhealth {:.0f} of {:.0f}", title, t->taken.size(), path_length(t->kind),
                                  std::max(0.0, t->health), get(s, "hp"));
    if (get(s, "block") > 1) out += std::format(", holds {:.0f} foes", get(s, "block"));
    if (get(s, "ward") > 0) out += std::format("\nturns {:.0f}% of each bite", get(s, "ward") * 100);
    if (get(s, "aura") > 0) {
      out += std::format("\nlifts the recruits within {:.1f}:", get(s, "aura"));
      if (get(s, "aura_damage") > 0) out += std::format(" hits +{:.0f}%", get(s, "aura_damage") * 100);
      if (get(s, "aura_speed") > 0) out += std::format(", faster +{:.0f}%", get(s, "aura_speed") * 100);
      if (get(s, "aura_range") > 0) out += std::format(", reach +{:.1f}", get(s, "aura_range"));
      if (get(s, "aura_pierce") > 0) out += std::format(", ignore {:.0f} armor", get(s, "aura_pierce"));
      if (get(s, "aura_gold") > 0) out += std::format("; foes falling near pay +{:.0f}%", get(s, "aura_gold") * 100);
    }
    if (get(s, "income") > 0) out += std::format("\n{:.0f} money a wave held", get(s, "income"));
    if (!t->gear.empty()) {
      out += "\ngear:";
      for (const std::string& id : t->gear)
        if (const int i = item_named(id); i >= 0) out += std::format(" {} ({})", items[std::size_t(i)].name, items[std::size_t(i)].says);
    }
    if (const int k = int(get(s, "skill")); k > 0) {
      const int n = int(get(s, "skill_shots"));
      const std::string what = k == 1   ? std::format("a barrage, a fan of {}", n)
                               : k == 2 ? std::format("a burst, a ring of {}", n)
                               : k == 3 ? std::format("a spiral of {}", n)
                               : k == 4 ? std::string("a beam on one foe for 3 s")
                               : k == 6 ? std::format("{} bubbles swinging out through it", n)
                                        : std::format("{} blades turning about it for 4 s", n);
      out += std::format("\nskill: {}, x{:.1f}, every {:.0f} s", what, get(s, "skill_mult"), get(s, "skill_every"));
    }
    if (get(s, "support") > 0) {
      out += std::format("\nlifts the towers within {:.1f}", get(s, "range"));
      if (get(s, "aura_damage") > 0) out += std::format("\ntheir hits +{:.0f}%", get(s, "aura_damage") * 100);
      if (get(s, "aura_speed") > 0) out += std::format("\nthey fire +{:.0f}% faster", get(s, "aura_speed") * 100);
      if (get(s, "aura_range") > 0) out += std::format("\nthey reach +{:.1f}", get(s, "aura_range"));
      if (get(s, "aura_pierce") > 0) out += std::format("\nthey ignore {:.0f} armor", get(s, "aura_pierce"));
      if (get(s, "aura_gold") > 0) out += std::format("\nfoes falling near pay +{:.0f}%", get(s, "aura_gold") * 100);
      if (get(s, "income") > 0) out += std::format("\n{:.0f} money a wave held", get(s, "income"));
      if (trees[t->kind].open(t->taken).empty()) out += "\nfully grown";
      return out;
    }
    out += std::format("\ndamage {:.0f}, range {:.1f}\none shot every {:.2f} s", get(s, "damage"), get(s, "range"),
                       get(s, "reload"));
    if (get(s, "air") <= 0) out += "\ncannot hit what flies";
    if (get(s, "magic") > 0) out += "\nmagic: no armor stops it";
    if (get(s, "shield_mult") > 1) out += std::format("\nx{:.1f} against shields", get(s, "shield_mult"));
    if (get(s, "shield_stop") > 0) out += std::format("\nshields stay down {:.0f} s", get(s, "shield_stop"));
    if (get(s, "poison") > 0)
      out += std::format("\nvenom {:.0f} a second, up to {:.0f} stacks, {:.0f} s", get(s, "poison"), get(s, "poison_stacks"),
                         get(s, "poison_time"));
    if (get(s, "spread") > 0) out += std::format("\nthe fallen pass it on, {:.1f} tiles", get(s, "spread"));
    if (get(s, "mark") > 0) out += std::format("\nmarks: every hit +{:.0f}%, {:.0f} s", get(s, "mark") * 100, get(s, "mark_time"));
    if (get(s, "stun") > 0)
      out += std::format("\n{:.0f}% of hits stun {:.1f} s", get(s, "stun_chance") * 100, get(s, "stun"));
    if (get(s, "shred") > 0) out += std::format("\nstrips {:.0f} armor a hit", get(s, "shred"));
    if (get(s, "knock") > 0)
      out += std::format("\n{:.0f}% of hits throw back {:.0f} tiles", get(s, "knock_chance") * 100, get(s, "knock"));
    if (get(s, "multishot") > 1) out += std::format("\n{:.0f} shots at once", get(s, "multishot"));
    if (get(s, "crit") > 0) out += std::format("\n{:.0f}% strike x{:.0f}", get(s, "crit") * 100, get(s, "crit_mult"));
    if (get(s, "air_mult") > 1) out += std::format("\nx{:.1f} against fliers", get(s, "air_mult"));
    if (get(s, "boss_mult") > 1) out += std::format("\nx{:.1f} against bosses", get(s, "boss_mult"));
    if (get(s, "slow") > 0) out += std::format("\nslows {:.0f}% for {:.1f} s", get(s, "slow") * 100, get(s, "slow_time"));
    if (get(s, "pierce") > 0) out += std::format("\nignores {:.0f} armor", get(s, "pierce"));
    if (get(s, "chain") > 0) out += std::format("\nleaps to {:.0f} more", get(s, "chain"));
    if (get(s, "focus") > 0) out += std::format("\n+{:.0f}% a shot at one foe", get(s, "focus") * 100);
    if (get(s, "burn") > 0) out += std::format("\nburns {:.0f} a second", get(s, "burn"));
    if (get(s, "shards") > 0) out += std::format("\n{:.0f} shards", get(s, "shards"));
    if (get(s, "freeze") > 0) out += std::format("\nfreezes {:.1f} s", get(s, "freeze"));
    if (get(s, "brittle") > 0) out += std::format("\nchilled take +{:.0f}%", get(s, "brittle") * 100);
    if (trees[t->kind].open(t->taken).empty()) out += "\nfully grown";
    out += std::format("\n\nhas dealt {:.0f}, felled {}", t->dealt, t->kills);
    if (const int rank = rank_of(*t); rank < int(rank_kills.size()))
      out += std::format("\nrank {}; rank {} at {} felled", rank, rank + 1, rank_kills[std::size_t(rank)]);
    else
      out += std::format("\nrank {}, the highest", rank);
    if (t->spent > 0) out += std::format("\n{:.1f} damage for each 1 spent", t->dealt / t->spent);
    return out;
  }

  // ---- the world ----

  /// A foe at the way in, or, given a parent, where the parent fell, `back` pixels behind it.
  void add_enemy(int kind, const Enemy* parent = nullptr, double back = 0, int way = 0) {
    const EnemyKind& k = enemy_kinds[std::size_t(kind)];
    const double tougher = 1 + toughening * std::max(0, wave);
    Enemy e;
    e.id = next_id++, e.kind = kind;
    if (parent && !flies(*parent) && !k.flies) {
      const Vector2 ahead = goal_of(*parent) - parent->at;
      e.at = parent->at - (ahead.length() > 0 ? ahead.normalized() * back : Vector2{back, 0});
      e.next_col = parent->next_col, e.next_row = parent->next_row, e.face_col = parent->face_col, e.face_row = parent->face_row;
    } else {
      const std::size_t in = std::size_t(way) % entries.size();
      e.at = parent ? parent->at : entry_points[in];
      e.next_col = entries[in].col, e.next_row = entries[in].row;
    }
    e.health = e.most = k.health * tougher;
    e.shield = e.shield_most = k.shield * tougher;
    enemies.push_back(e);
  }

  void spawn(double dt) {
    if (!wave_running) return;
    const double begins = waves.start(wave), from = begins + wave_time;
    wave_time += dt;
    for (const living::Spawn& s : waves.due(from, begins + wave_time))
      if (s.wave == wave) add_enemy(std::max(0, kind_named(s.kind)), nullptr, 0, s.index + s.group);
  }

  static double speed_of(const Enemy& e) {
    if (e.frozen_for > 0 || e.stunned_for > 0) return 0;
    const EnemyKind& k = enemy_kinds[e.kind];
    double slow = e.slow_for > 0 ? e.slowed : 0;
    if (k.boss) slow *= 0.5;
    const double angry = k.boss && e.health < e.most / 2 ? 1.6 : 1;
    return k.speed * tile * (1 - slow) * angry;
  }

  /// The recruit with an id, standing; or none.
  Tower* standing(int id) {
    for (Tower& t : towers)
      if (t.id == id && !down(t)) return &t;
    return nullptr;
  }
  /// Who holds whom: a foe on foot that meets a standing recruit with room is held by it and bites
  /// it; a boss is held by none, and bites each it tramples.
  void meet(double dt) {
    std::vector<int> holding(towers.size(), 0);
    for (Enemy& e : enemies)
      if (Tower* t = standing(e.held_by); t && t->at.distance_to(e.at) <= tile * 0.6) ++holding[std::size_t(t - towers.data())];
      else e.held_by = 0;
    for (Enemy& e : enemies) {
      const EnemyKind& k = enemy_kinds[e.kind];
      if (k.haunts > 0)
        for (Tower& t : towers)
          if (!down(t) && t.at.distance_to(e.at) <= tile * 0.8) bitten(t, k.haunts * dt);
      if (k.shoots > 0 && (e.shot_wait -= dt) <= 0 && e.frozen_for <= 0 && e.stunned_for <= 0) {
        // A bolt at the nearest recruit in reach.
        Tower* aim = nullptr;
        double nearest = k.shot_reach * tile;
        for (Tower& t : towers)
          if (const double d = t.at.distance_to(e.at); !down(t) && d <= nearest) nearest = d, aim = &t;
        if (aim) {
          arcs.push_back({e.at, aim->at, 0.15});
          bitten(*aim, k.shoots);
          e.shot_wait = k.shot_every;
        }
      }
      if (flies(e) || e.leaping) continue;
      if (k.boss) {
        for (Tower& t : towers)
          if (!down(t) && t.at.distance_to(e.at) <= tile * 0.6) bitten(t, k.bite * dt);
        continue;
      }
      if (e.held_by == 0 && !e.sieging)
        for (std::size_t i = 0; i < towers.size(); ++i) {
          Tower& t = towers[i];
          if (down(t) || t.at.distance_to(e.at) > tile * 0.45) continue;
          const int block = int(get(stats_of(t), "block"));
          if (t.id == e.chase) { // what it came for: it fights it, room or not
            e.held_by = t.id, ++holding[i];
            break;
          }
          if (k.role == raider_role && block < 2) continue; // a raider slips past all but a warden
          if (holding[i] >= block) continue;
          e.held_by = t.id, ++holding[i];
          break;
        }
      if (e.held_by != 0 && e.frozen_for <= 0 && e.stunned_for <= 0)
        if (Tower* t = standing(e.held_by)) bitten(*t, k.bite * dt);
    }
  }
  /// A bite on a recruit: its ward turns a share; at none left it falls, to rise at the base.
  void bitten(Tower& t, double amount) {
    const living::Stats& s = stats_of(t);
    t.health -= amount * (1 - std::clamp(get(s, "ward"), 0.0, 0.9));
    t.quiet_for = 0;
    if (t.health > 0) return;
    t.down_for = fall_time + 2 * rank_of(t);
    log("The {} fell; it rises at the base in {:.0f} s", tower_kinds[t.kind].name, t.down_for);
    bursts.push_back({t.at, tile * 0.5, 0.4, 0});
    for (Enemy& e : enemies)
      if (e.held_by == t.id) e.held_by = 0;
    if (selected >= 0 && &towers[std::size_t(selected)] == &t) selected = -1, party.clear();
  }
  /// Recruits walk to their posts, get their health back when it is quiet, and rise again.
  void move_recruits(double dt) {
    // Heroes standing too close ease apart.
    for (std::size_t i = 0; i < towers.size(); ++i)
      for (std::size_t j = i + 1; j < towers.size(); ++j) {
        Tower &a = towers[i], &c = towers[j];
        if (down(a) || down(c)) continue;
        const Vector2 apart = c.at - a.at;
        const double d = apart.length();
        if (d >= tile * 0.42 || d <= 0.01) continue;
        const Vector2 push = apart.normalized() * ((tile * 0.42 - d) * 0.5 * std::min(1.0, dt * 10));
        if (hero_ground(a.at - push)) a.at -= push;
        if (hero_ground(c.at + push)) c.at += push;
      }
    for (Tower& t : towers) {
      const living::Stats& s = stats_of(t);
      if (down(t)) {
        if ((t.down_for -= dt) <= 0) {
          t.down_for = 0, t.health = get(s, "hp"), t.at = muster(t.goal);
          log("The {} rose again at the base", tower_kinds[t.kind].name);
        }
        continue;
      }
      const Vector2 gap = t.goal - t.at;
      double step = get(s, "pace") * tile * dt;
      if (const auto c = board().cell_at({t.at.x, t.at.y}))
        if (const Wall* d = defense_at(*c); d && d->kind == tar_defense) step *= 0.5;
      if (gap.length() > 0.5) {
        // Toward its goal; where water or rock is in the way, along its side.
        const Vector2 to = gap.length() <= step ? t.goal : t.at + gap.normalized() * step;
        if (hero_ground(to) || !hero_ground(t.at)) t.at = to;
        else if (hero_ground({to.x, t.at.y})) t.at.x = to.x;
        else if (hero_ground({t.at.x, to.y})) t.at.y = to.y;
      }
      if ((t.quiet_for += dt) > 2) t.health = std::min(get(s, "hp"), t.health + get(s, "regen") * dt);
      for (const Building& b : buildings)
        if (b.kind == infirmary_building && middle_of(b).distance_to(t.at) <= tile * 3) {
          t.health = std::min(get(s, "hp"), t.health + 8 * dt);
          break;
        }
    }
  }

  /// Whether a foe could get at a hero: a flier, any; one on foot, not a hero up on a wall or
  /// across water.
  bool can_reach(const Enemy& e, const Tower& h) const {
    if (flies(e)) return true;
    const auto c = board().cell_at({h.at.x, h.at.y});
    return c && walkable(*c);
  }
  /// Brawlers go for a hero near them; assassins hunt the hero with the least health left.
  void choose_prey() {
    const Grid b = board();
    for (Enemy& e : enemies) {
      const EnemyKind& k = enemy_kinds[e.kind];
      const int was = e.chase;
      Tower* now = nullptr;
      if (!e.sieging && (k.role == brawler_role || k.role == assassin_role)) {
        now = e.chase ? standing(e.chase) : nullptr;
        if (now && (!can_reach(e, *now) || (k.role == brawler_role && now->at.distance_to(e.at) > tile * 5))) now = nullptr;
        if (!now) {
          double best = k.role == brawler_role ? tile * 3 : 1e18;
          for (Tower& t : towers) {
            if (down(t)) continue;
            const double score = k.role == brawler_role
                                     ? t.at.distance_to(e.at)
                                     : t.health / std::max(1.0, get(stats_of(t), "hp")) * (get(stats_of(t), "block") > 1 ? 3 : 1) * 1e6 +
                                           t.at.distance_to(e.at);
            if (score < best && can_reach(e, t)) best = score, now = &t;
          }
        }
      }
      e.chase = now ? now->id : 0;
      if (was != 0 && e.chase == 0 && !flies(e))
        if (const auto c = b.cell_at({e.at.x, e.at.y})) e.next_col = c->col, e.next_row = c->row; // back to its way
    }
  }
  /// The way to a hero for foes on foot, kept until the hero is on another tile or the ways change.
  const std::vector<int>& way_to(const Tower& h) {
    const Grid b = board();
    const auto c = b.cell_at({h.at.x, h.at.y});
    const int cell = c ? b.index(*c) : -1;
    PreyWay& way = prey_ways[h.id];
    if (way.cell != cell || way.version != ways_version) {
      way.cell = cell, way.version = ways_version;
      way.field = c ? b.costs_to(*c, [this](Cell x) { return step_cost(x, false); }) : std::vector<int>();
    }
    return way.field;
  }
  struct PreyWay {
    int cell = -1, version = -1;
    std::vector<int> field;
  };
  std::unordered_map<int, PreyWay> prey_ways;
  /// A chaser moves toward its hero: by the way to it, then straight at it. True once at it.
  bool chase_step(Enemy& e, double step) {
    Tower* h = standing(e.chase);
    if (!h) return false;
    const double gap = e.at.distance_to(h->at);
    if (gap <= tile * 0.35) return true;
    Vector2 target = h->at;
    if (!flies(e) && gap > tile * 1.3) {
      const Grid b = board();
      if (const auto c = b.cell_at({e.at.x, e.at.y}))
        if (const auto next = b.downhill(way_to(*h), *c)) target = b.center(*next);
    }
    const Vector2 to = target - e.at;
    if (to.length() > 0) e.at += to.normalized() * std::min(step, to.length());
    return false;
  }

  void move_enemies(double dt) {
    std::vector<int> out;
    choose_prey();
    meet(dt);
    // A broodmother's swarm, a lich's dead: left behind as it walks.
    std::vector<std::pair<int, Enemy>> broods;
    for (Enemy& e : enemies)
      if (const EnemyKind& k = enemy_kinds[e.kind]; k.brood_every > 0 && (e.since_brood += dt) >= k.brood_every) {
        e.since_brood = 0;
        if (const int into = kind_named(k.brood); into >= 0)
          for (int n = 0; n < k.brood_count; ++n) broods.push_back({into, e});
      }
    for (std::size_t n = 0; n < broods.size(); ++n) add_enemy(broods[n].first, &broods[n].second, 14.0 + 9 * double(n % 3));
    const Grid b = board();
    for (Enemy& e : enemies) {
      const EnemyKind& k = enemy_kinds[e.kind];
      if (e.sieging) {
        // At the keep: it strikes it, so many of its lives' worth a blow, until it falls; and the
        // keep's garrison strikes back at every foe at its walls.
        wound(e, garrison * (1 + 0.2 * std::max(0, wave)) * dt, 0);
        if ((e.siege_wait -= dt) <= 0) {
          lives -= std::max(1, k.lives), e.siege_wait = siege_every * (k.boss ? 1.5 : 1);
          if (time() - blow_heard >= blow_sounds) blow_heard = time(), play(heard(440, 220, blow_sounds, Tone::Wave::Triangle));
        }
        continue;
      }
      if (k.role == sapper_role && e.held_by == 0 && e.next_col >= 0 && !flies(e))
        if (const auto here = b.cell_at({e.at.x, e.at.y}); here && e.at.distance_to(b.center(*here)) < 2) {
          // A sapper before a wall on its way strikes it until it gives.
          if (const auto next = b.downhill(sapper_flow, *here, {e.face_col, e.face_row}))
            for (auto w = walls.begin(); w != walls.end(); ++w)
              if (w->col == next->col && w->row == next->row && w->kind == wall_defense) {
                if (e.frozen_for <= 0 && e.stunned_for <= 0) w->hp -= 30 * (1 + 0.1 * std::max(0, wave)) * dt;
                if (w->hp <= 0) {
                  log("A sapper broke the wall at {},{}", w->col, w->row);
                  bursts.push_back({b.center(*next), tile * 0.5, 0.4, 0});
                  walls.erase(w);
                  lay_ways();
                }
                goto next_foe;
              }
        }
      {
        double pace = speed_of(e) * dt;
        if (!flies(e))
          if (const auto here = b.cell_at({e.at.x, e.at.y}))
            if (const Wall* d = defense_at(*here); d && d->kind == tar_defense) pace *= 0.35;
        if (e.chase != 0) {
          if (e.held_by == 0) chase_step(e, pace);
        } else if (e.held_by == 0 && walk(e, pace)) {
          e.sieging = true, e.siege_wait = 0.5, ++leaked;
          log("A {} is at the keep", k.name);
        }
      }
    next_foe:;
      e.slow_for = std::max(0.0, e.slow_for - dt);
      e.frozen_for = std::max(0.0, e.frozen_for - dt);
      e.guard_for = std::max(0.0, e.guard_for - dt);
      e.stunned_for = std::max(0.0, e.stunned_for - dt);
      e.mark_for = std::max(0.0, e.mark_for - dt);
      e.knock_guard = std::max(0.0, e.knock_guard - dt);
      e.leap_wait = std::max(0.0, e.leap_wait - dt);
      e.unhit_for += dt;
      if (e.shield_most > 0 && e.unhit_for > shield_rest)
        e.shield = std::min(e.shield_most, e.shield + e.shield_most * shield_return * dt);
    }
    // Menders heal the others near them, now and then.
    for (Enemy& m : enemies) {
      const double heals = enemy_kinds[m.kind].heals;
      if (heals <= 0 || (m.since_heal += dt) < heal_every) continue;
      m.since_heal = 0;
      const Vector2 at = where(m);
      for (Enemy& e : enemies)
        if (&e != &m && where(e).distance_to(at) <= heal_reach * tile) e.health = std::min(e.most, e.health + e.most * heals);
      bursts.push_back({at, heal_reach * tile, 0.25, 1});
    }
    lives = std::max(lives, 0);
  }

  /// Takes from a foe: from its shield first, more if it is chilled and brittle; and puts what it
  /// truly took (no more than the foe had) to the tower `from`.
  void wound(Enemy& e, double amount, int from, double shield_mult = 1) {
    if (e.slow_for > 0) amount *= 1 + e.brittle;
    if (e.mark_for > 0) amount *= 1 + e.mark;
    const double had = e.shield + std::max(0.0, e.health);
    // Against a shield a hit may count several times; what the shield does not take goes on.
    const double soaked = std::min(e.shield, amount * shield_mult);
    e.shield -= soaked;
    e.health -= amount - soaked / shield_mult;
    e.unhit_for = 0;
    if (from == 0) return;
    e.last_by = from;
    if (Tower* t = recruit_of(from)) t->dealt += std::min(amount, had);
  }
  /// The recruit with an id, standing or fallen. A fire's and a blast's hits are many and all of one, so the one found
  /// last is looked at first.
  Tower* recruit_of(int id) {
    if (found_last < towers.size() && towers[found_last].id == id) return &towers[found_last];
    for (std::size_t i = 0; i < towers.size(); ++i)
      if (towers[i].id == id) return found_last = i, &towers[i];
    return nullptr;
  }
  std::size_t found_last = 0;
  /// A hit: armor (less what is stripped and what pierces it, none for magic) is taken off first,
  /// down to one.
  void hurt(Enemy& e, double damage, double pierce, int from, bool magic = false, double shield_mult = 1) {
    const double armor = magic ? 0 : std::max(0.0, enemy_kinds[e.kind].armor - e.shred - pierce);
    wound(e, std::max(1.0, damage - armor), from, shield_mult);
  }
  /// The next number from the kept stream, in [0, 1).
  double chance() {
    std::uint64_t z = (chance_state += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return double((z ^ (z >> 31)) >> 11) / double(1ull << 53);
  }
  /// Throws a walking foe back `tiles` along its way: uphill on the flow, to a tile it has walked.
  void throw_back(Enemy& e, int tiles) {
    if (flies(e) || enemy_kinds[e.kind].boss || e.next_col < 0 || e.leaping || flow.empty()) return;
    const Grid b = board();
    Cell at{e.next_col, e.next_row};
    const Cell ahead = at;
    for (int n = 0; n < tiles; ++n) {
      const int here = flow[std::size_t(b.index(at))];
      bool moved = false;
      for (const Cell d : {Cell{-1, 0}, {0, -1}, {0, 1}, {1, 0}}) {
        const Cell back{at.col + d.col, at.row + d.row};
        if (back.col < 0 || back.row < 0 || back.col >= cols || back.row >= rows || !walkable(back)) continue;
        if (flow[std::size_t(b.index(back))] == here + 1) {
          at = back, moved = true;
          break;
        }
      }
      if (!moved) break;
    }
    if (at == ahead) return;
    bursts.push_back({e.at, tile * 0.35, 0.3, 2});
    e.at = b.center(at);
    if (const auto next = b.downhill(flow, at, {e.face_col, e.face_row}))
      e.next_col = next->col, e.next_row = next->row;
    bursts.push_back({e.at, tile * 0.35, 0.3, 2});
  }

  void burn(double dt) {
    for (Fire& f : fires) {
      f.left -= dt;
      for (Enemy& e : enemies)
        if (!flies(e) && where(e).distance_to(f.at) <= f.radius) wound(e, f.per_second * dt, f.from);
    }
    const Grid b = board();
    for (Enemy& e : enemies)
      if (!flies(e))
        if (const auto here = b.cell_at({e.at.x, e.at.y}))
          if (const Wall* d = defense_at(*here); d && d->kind == spikes_defense) wound(e, 14 * (1 + 0.12 * std::max(0, wave)) * dt, 0);
    for (Enemy& e : enemies) {
      if (e.poison_for <= 0) continue;
      wound(e, e.poison * dt, e.poison_from);
      if ((e.poison_for -= dt) <= 0) e.poison = 0, e.poison_stacks = 0;
    }
    std::erase_if(fires, [](const Fire& f) { return f.left <= 0; });
    reap();
  }

  /// What a recruit's shot does, at a damage of its own.
  Hit hit_of(const Tower& t, const living::Stats& s, double damage) const {
    const bool hits_air = get(s, "air") > 0;
    return {.damage = damage,
            .splash = get(s, "splash") * tile,
            .slow = get(s, "slow"),
            .slow_time = get(s, "slow_time"),
            .brittle = get(s, "brittle"),
            .freeze = get(s, "freeze"),
            .pierce = get(s, "pierce"),
            .burn = get(s, "burn"),
            .burn_time = get(s, "burn_time"),
            .chain = int(get(s, "chain")),
            .shards = int(get(s, "shards")),
            .air = hits_air,
            .from = t.id,
            .poison = get(s, "poison"),
            .poison_time = get(s, "poison_time"),
            .spread = get(s, "spread"),
            .poison_stacks = int(get(s, "poison_stacks")),
            .magic = get(s, "magic") > 0,
            .shield_mult = std::max(1.0, get(s, "shield_mult")),
            .shield_stop = get(s, "shield_stop"),
            .mark = get(s, "mark"),
            .mark_time = get(s, "mark_time"),
            .stun = get(s, "stun"),
            .stun_chance = get(s, "stun_chance"),
            .shred = get(s, "shred"),
            .air_mult = get(s, "air_mult"),
            .boss_mult = get(s, "boss_mult"),
            .knock = get(s, "knock"),
            .knock_chance = get(s, "knock_chance")};
  }

  /// The keep shoots an arrow a second at the nearest foe near it.
  void keep_fire(double dt) {
    if ((keep_wait -= dt) > 0) return;
    const Enemy* aim = nullptr;
    double nearest = tile * 2.6;
    for (const Enemy& e : enemies)
      if (const double d = where(e).distance_to(exit_point); e.health > 0 && d <= nearest) nearest = d, aim = &e;
    if (!aim) return;
    keep_wait = 1;
    Shot shot;
    shot.at = exit_point, shot.toward = where(*aim), shot.target = aim->id, shot.tower_kind = 0, shot.speed = 10 * tile;
    shot.hit = {.damage = 12 * (1 + 0.15 * std::max(0, wave)), .air = true};
    shots.push_back(std::move(shot));
  }

  void fire(double dt) {
    // What each tower may aim at: everything, or what walks; and which foe each is.
    std::vector<living::Candidate> all, walking;
    std::vector<std::size_t> walker;
    for (std::size_t i = 0; i < enemies.size(); ++i) {
      const Enemy& e = enemies[i];
      const Vector2 at = where(e);
      const living::Candidate c{{at.x, at.y}, -remaining(e), e.health + e.shield};
      all.push_back(c);
      if (!flies(e)) walking.push_back(c), walker.push_back(i);
    }
    for (Tower& t : towers) {
      t.cooldown = std::max(0.0, t.cooldown - dt * (overcharge_left > 0 ? 2 : 1));
      if (t.cooldown > 0 || down(t)) continue;
      const living::Stats& s = stats_of(t);
      if (get(s, "support") > 0) continue;
      const bool hits_air = get(s, "air") > 0;
      const Vector2 from = center_of(t);
      const auto& sight = hits_air ? all : walking;
      const int i = living::pick({from.x, from.y}, get(s, "range") * tile, sight, living::Prefer(t.prefer));
      if (i < 0) continue;
      const Enemy& e = enemies[hits_air ? std::size_t(i) : walker[std::size_t(i)]];
      const Vector2 ahead = goal_of(e) - e.at;
      const Vector2 heading = ahead.length() > 0 ? ahead.normalized() : Vector2{0, 0};
      const double pace = speed_of(e), shot_speed = get(s, "shot_speed") * tile;
      const auto meet = living::lead({from.x, from.y}, shot_speed, sight[std::size_t(i)].at,
                                     {heading.x * pace, heading.y * pace});
      const living::Vec aim = meet ? *meet : sight[std::size_t(i)].at;

      t.focus = t.focus_on == e.id ? std::min(t.focus + 1, 8) : 0;
      t.focus_on = e.id;
      const bool true_strike = get(s, "crit") > 0 && chance() < get(s, "crit");
      if (true_strike) bursts.push_back({from, tile * 0.3, 0.2, 0});
      Shot shot;
      shot.at = from, shot.toward = {aim.x, aim.y}, shot.target = e.id, shot.tower_kind = t.kind, shot.speed = shot_speed;
      shot.hit = hit_of(t, s, get(s, "damage") * (1 + get(s, "focus") * t.focus) * (true_strike ? get(s, "crit_mult") : 1));
      // A weapon's pattern for the default attack, carrying the hero's own effects.
      if (const int attack = int(get(s, "attack")); attack > 0) {
        const Vector2 to = shot.toward - from;
        const double toward = std::atan2(to.y, to.x), reach = get(s, "range") * tile, damage = shot.hit.damage * get(s, "attack_mult");
        const int n = std::max(1, int(get(s, "attack_shots")));
        if (attack == 1)
          for (int k = 0; k < n; ++k) loose(t, s, from, toward + (n > 1 ? 0.6 * (double(k) / (n - 1) - 0.5) : 0), reach * 1.2, damage);
        else if (attack == 2)
          for (int k = 0; k < n; ++k) loose(t, s, from, toward + 6.2832 * k / n, reach, damage);
        else if (attack == 3) {
          if (t.burst_left <= 0) t.burst_left = n, t.burst_wait = 0, t.burst_angle = toward, t.beam_mult = get(s, "attack_mult");
        } else if (attack == 4) {
          t.beam_left = std::max(t.beam_left, get(s, "reload") + 0.1), t.beam_on = e.id, t.beam_mult = get(s, "attack_mult");
        } else if (attack == 6) {
          swing_bubbles(t, s, 1, 2.2, get(s, "damage") / std::max(0.1, get(s, "reload")) * get(s, "attack_mult") * 1.4);
        } else {
          loose(t, s, from, toward, reach * 1.4, damage, true);
        }
        t.cooldown = get(s, "reload");
        continue;
      }
      // Shots more at once: at the others in range, nearest the way out first.
      const int more = int(get(s, "multishot")) - 1;
      if (more > 0) {
        std::vector<std::pair<double, const Enemy*>> others;
        for (const Enemy& o : enemies)
          if (o.id != e.id && (hits_air || !flies(o)) && where(o).distance_to(from) <= get(s, "range") * tile)
            others.push_back({remaining(o), &o});
        std::ranges::stable_sort(others, {}, &std::pair<double, const Enemy*>::first);
        for (int n = 0; n < more && n < int(others.size()); ++n) {
          Shot extra = shot;
          extra.toward = where(*others[std::size_t(n)].second), extra.target = others[std::size_t(n)].second->id;
          shots.push_back(std::move(extra));
        }
      }
      shots.push_back(std::move(shot));
      t.cooldown = get(s, "reload");
    }
  }

  /// A shot of a skill's pattern: straight from `from` at an angle, as far as `reach` pixels.
  void loose(const Tower& t, const living::Stats& s, Vector2 from, double angle, double reach, double damage = -1,
             bool through = false) {
    Shot shot;
    shot.at = from, shot.toward = from + Vector2{std::cos(angle), std::sin(angle)} * reach;
    shot.tower_kind = t.kind, shot.speed = get(s, "shot_speed") * tile, shot.loose = true, shot.through = through;
    shot.hit = hit_of(t, s, damage >= 0 ? damage : get(s, "damage") * get(s, "skill_mult"));
    shots.push_back(std::move(shot));
  }
  Enemy* foe(int id) {
    for (Enemy& e : enemies)
      if (e.id == id && e.health > 0) return &e;
    return nullptr;
  }
  /// The nearest foe in a recruit's reach that it can hit, or none.
  Enemy* nearest_foe(const Tower& t, const living::Stats& s) {
    Enemy* best = nullptr;
    double nearest = get(s, "range") * tile;
    for (Enemy& e : enemies)
      if (const double d = where(e).distance_to(t.at); e.health > 0 && (!flies(e) || get(s, "air") > 0) && d <= nearest)
        nearest = d, best = &e;
    return best;
  }
  /// Bubbles of the arcane pattern about a hero: the first from the top, the rest spaced round, each
  /// cast with a little chance in its reach, its beat and its axis's turn.
  void swing_bubbles(const Tower& t, const living::Stats& s, int n, double seconds, double per_second) {
    // One draw a line: two in one expression are taken in another order by the box's compiler.
    const double side = chance() < 0.5 ? -1 : 1;
    const double turn = (0.45 + 0.35 * chance()) * side;
    const double reach = get(s, "range") * tile * (0.8 + 0.35 * chance());
    const double beat = 1.4 + 0.6 * chance();
    for (int k = 0; k < n; ++k) {
      Orb o;
      o.owner = t.id, o.axis = -1.5708 + 6.2832 * k / n + 0.25 * (chance() - 0.5), o.turn = turn, o.reach = reach;
      o.beat = beat * (0.9 + 0.2 * chance()), o.phase = 0, o.left = seconds, o.power = per_second;
      o.pierce = get(s, "pierce"), o.shield_mult = std::max(1.0, get(s, "shield_mult")), o.magic = get(s, "magic") > 0;
      o.air = get(s, "air") > 0, o.at = t.at;
      orbs.push_back(o);
    }
  }
  /// Bubbles swing on, and hurt what they touch.
  void move_orbs(double dt) {
    for (Orb& o : orbs) {
      const Tower* t = standing(o.owner);
      if (!t) {
        o.left = 0;
        continue;
      }
      o.left -= dt, o.phase += o.beat * dt, o.axis += o.turn * dt;
      o.at = t->at + Vector2{std::cos(o.axis), std::sin(o.axis)} * (o.reach * std::sin(o.phase));
      for (Enemy& e : enemies)
        if (e.health > 0 && (!flies(e) || o.air) && where(e).distance_to(o.at) <= tile * (0.22 + enemy_kinds[e.kind].radius))
          hurt(e, o.power * dt, o.pierce, o.owner, o.magic, o.shield_mult);
    }
    std::erase_if(orbs, [](const Orb& o) { return o.left <= 0; });
  }

  /// Skills: each recruit's passive attack in its pattern, cast by itself when a foe is in reach;
  /// and those under way (a spiral's shots, a beam, turning blades).
  void skills(double dt) {
    for (Tower& t : towers) {
      if (down(t)) continue;
      const living::Stats& s = stats_of(t);
      const double per_second = get(s, "damage") / std::max(0.1, get(s, "reload")) * get(s, "skill_mult");
      if (t.burst_left > 0)
        for (t.burst_wait -= dt; t.burst_wait <= 0 && t.burst_left > 0; t.burst_wait += 0.06, --t.burst_left) {
          loose(t, s, t.at, t.burst_angle, get(s, "range") * tile * 1.2, get(s, "damage") * t.beam_mult);
          t.burst_angle += 0.55;
        }
      if (t.beam_left > 0) {
        Enemy* e = foe(t.beam_on);
        if (!e || where(*e).distance_to(t.at) > get(s, "range") * tile * 1.2) e = nearest_foe(t, s), t.beam_on = e ? e->id : 0;
        if (e)
          hurt(*e, get(s, "damage") / std::max(0.1, get(s, "reload")) * t.beam_mult * dt, get(s, "pierce"), t.id, get(s, "magic") > 0,
               std::max(1.0, get(s, "shield_mult")));
        t.beam_left = e ? t.beam_left - dt : 0;
      }
      if (t.orbit_left > 0) {
        t.orbit_left -= dt, t.orbit_angle += 3 * dt;
        const int blades = std::max(1, int(get(s, "skill_shots")));
        for (int b = 0; b < blades; ++b) {
          const double a = t.orbit_angle + 6.2832 * b / blades;
          const Vector2 at = t.at + Vector2{std::cos(a), std::sin(a)} * (tile * 0.9);
          for (Enemy& e : enemies)
            if (e.health > 0 && (!flies(e) || get(s, "air") > 0) && where(e).distance_to(at) <= tile * (0.18 + enemy_kinds[e.kind].radius))
              hurt(e, per_second * dt, get(s, "pierce"), t.id);
        }
      }
      const int skill = int(get(s, "skill"));
      if (skill <= 0 || (t.skill_wait -= dt) > 0) continue;
      Enemy* aim = nearest_foe(t, s);
      if (!aim) {
        t.skill_wait = 0.5; // a look again soon
        continue;
      }
      const Vector2 to = where(*aim) - t.at;
      const double toward = std::atan2(to.y, to.x), reach = get(s, "range") * tile;
      const int n = std::max(1, int(get(s, "skill_shots")));
      if (skill == 1)
        for (int k = 0; k < n; ++k) loose(t, s, t.at, toward + (n > 1 ? 0.9 * (double(k) / (n - 1) - 0.5) : 0), reach * 1.3);
      else if (skill == 2)
        for (int k = 0; k < n; ++k) loose(t, s, t.at, toward + 6.2832 * k / n, reach);
      else if (skill == 3)
        t.burst_left = n, t.burst_wait = 0, t.burst_angle = toward, t.beam_mult = get(s, "skill_mult");
      else if (skill == 4)
        t.beam_left = 3, t.beam_on = aim->id, t.beam_mult = get(s, "skill_mult");
      else if (skill == 5)
        t.orbit_left = 4;
      else if (skill == 6)
        swing_bubbles(t, s, n, 5, per_second);
      bursts.push_back({t.at, tile * 0.4, 0.25, 4});
      t.skill_wait = get(s, "skill_every");
    }
  }

  /// Foes' shots in their patterns: an aimed burst at the nearest recruit in reach, a ring, a spiral.
  void foe_patterns(double dt) {
    for (Enemy& e : enemies) {
      const EnemyKind& k = enemy_kinds[e.kind];
      if (k.pattern <= 0 || e.frozen_for > 0 || e.stunned_for > 0 || (e.shot_wait -= dt) > 0) continue;
      e.shot_wait = k.pattern_every;
      const Tower* aim = nullptr;
      double nearest = (k.pattern == 1 ? k.pattern_reach : 3.5) * tile;
      for (const Tower& t : towers)
        if (const double d = t.at.distance_to(e.at); !down(t) && d <= nearest) nearest = d, aim = &t;
      if (!aim) {
        e.shot_wait = 0.3;
        continue;
      }
      const double flight = 3.5 * tile, toward = std::atan2(aim->at.y - e.at.y, aim->at.x - e.at.x);
      const auto shoot = [&](double angle) {
        bullets.push_back({e.at, Vector2{std::cos(angle), std::sin(angle)} * flight, k.pattern_damage * (1 + 0.1 * std::max(0, wave)), 1.6});
      };
      if (k.pattern == 1)
        for (int n = 0; n < k.pattern_shots; ++n) shoot(toward + 0.12 * (n - (k.pattern_shots - 1) / 2.0));
      else if (k.pattern == 2)
        for (int n = 0; n < k.pattern_shots; ++n) shoot(e.spin + 6.2832 * n / k.pattern_shots);
      else
        shoot(e.spin);
      e.spin += k.pattern == 3 ? 0.5 : 0.3;
    }
  }
  /// Bullets fly straight on; each hurts the first standing recruit it touches.
  void move_bullets(double dt) {
    for (Bullet& b : bullets) {
      b.at += b.velocity * dt, b.left -= dt;
      for (Tower& t : towers)
        if (!down(t) && t.at.distance_to(b.at) <= tile * 0.3) {
          bitten(t, b.damage);
          b.left = 0;
          break;
        }
    }
    std::erase_if(bullets, [](const Bullet& b) { return b.left <= 0; });
  }

  void move_shots(double dt) {
    std::vector<Shot> landed;
    for (Shot& s : shots) {
      if (s.loose) {
        // A skill's shot: straight on; the first foe it meets is struck (a shell bursts there).
        for (Enemy& e : enemies)
          if (e.health > 0 && (!flies(e) || s.hit.air) && where(e).distance_to(s.at) <= tile * (0.12 + enemy_kinds[e.kind].radius)) {
            if (s.through) {
              // A lance: every foe it passes, once.
              if (std::ranges::find(s.struck, e.id) == s.struck.end()) strike(e, s.hit), s.struck.push_back(e.id);
              continue;
            }
            if (s.hit.splash > 0) s.toward = s.at, landed.push_back(s);
            else strike(e, s.hit);
            s.speed = 0;
            break;
          }
        if (s.speed == 0) continue;
        const Vector2 gap = s.toward - s.at;
        const double step = s.speed * dt;
        if (gap.length() <= step) {
          if (s.hit.splash > 0) s.at = s.toward, landed.push_back(s);
          s.speed = 0;
        } else {
          s.at += gap.normalized() * step;
        }
        continue;
      }
      // A splash lands where it was led; a single shot follows its target while it lives.
      if (s.hit.splash <= 0)
        for (const Enemy& e : enemies)
          if (e.id == s.target) s.toward = where(e);
      const Vector2 gap = s.toward - s.at;
      const double step = s.speed * dt;
      if (gap.length() <= step) {
        s.at = s.toward;
        landed.push_back(s);
        s.speed = 0; // spent
      } else {
        s.at += gap.normalized() * step;
      }
    }
    std::erase_if(shots, [](const Shot& s) { return s.speed == 0; });
    for (const Shot& s : landed) land(s); // may add shots: chains and shards
    reap();
  }

  /// Takes away the fallen, paying for each; a splitter leaves its brood where it fell.
  void reap() {
    std::vector<std::tuple<int, Enemy, double>> brood;
    for (Enemy& e : enemies) {
      if (e.health > 0) continue;
      const EnemyKind& k = enemy_kinds[e.kind];
      if (k.rises && !e.risen) {
        // It lies a moment, and stands again at half its health; paid for only the second time.
        e.risen = true, e.health = e.most * 0.5, e.stunned_for = 2, e.poison = 0, e.poison_for = 0, e.held_by = 0;
        bursts.push_back({where(e), tile * 0.35, 0.3, 3});
        continue;
      }
      // A quartermaster's banner near where it falls pays more; the best of those near.
      double more = 0;
      for (const Tower& b : towers)
        if (const living::Stats& bs = stats_of(b); get(bs, "aura_gold") > 0 && !down(b) && center_of(b).distance_to(where(e)) <= get(bs, "aura") * tile)
          more = std::max(more, get(bs, "aura_gold"));
      money += int(std::lround(k.bounty * rule("bounty") * (1 + more))), ++killed;
      // Venom passes on to those near when a poisoned foe falls.
      if (e.poison > 0 && e.poison_spread > 0)
        for (Enemy& o : enemies)
          if (o.health > 0 && &o != &e && where(o).distance_to(where(e)) <= e.poison_spread * tile) {
            o.poison = std::max(o.poison, e.poison), o.poison_stacks = std::max(o.poison_stacks, e.poison_stacks);
            o.poison_for = std::max(o.poison_for, 3.0), o.poison_from = e.poison_from;
            o.poison_spread = std::max(o.poison_spread, e.poison_spread);
          }
      if (e.poison > 0 && e.poison_spread > 0) bursts.push_back({where(e), e.poison_spread * tile, 0.35, 3});
      for (Tower& t : towers)
        if (t.id == e.last_by && e.last_by != 0) {
          if (const double g = get(stats_of(t), "gold"); g > 0) money += int(g);
          const int was = rank_of(t);
          if (++t.kills, rank_of(t) > was) {
            forget_stats();
            log("The {} at {},{} rose to rank {}: {}% more damage", tower_kinds[t.kind].name, t.col, t.row, rank_of(t),
                int(std::lround(rank_damage * rank_of(t) * 100)));
            bursts.push_back({center_of(t), tile * 0.6, 0.4, 1});
          }
        }
      if (const int into = kind_named(k.splits); into >= 0)
        for (int n = 0; n < k.split_count; ++n) brood.push_back({into, e, n * 9.0});
    }
    std::erase_if(enemies, [](const Enemy& e) { return e.health <= 0; });
    for (const auto& [kind, parent, back] : brood) add_enemy(kind, &parent, back);
  }

  void strike(Enemy& e, const Hit& h) {
    if (flies(e) && !h.air) return;
    const EnemyKind& k = enemy_kinds[e.kind];
    const double damage = h.damage * (k.flies ? h.air_mult : 1) * (k.boss ? h.boss_mult : 1);
    if (damage > 0) hurt(e, damage, h.pierce, h.from, h.magic, h.shield_mult);
    if (h.shield_stop > 0 && e.shield_most > 0) e.unhit_for = std::min(e.unhit_for, -h.shield_stop);
    if (h.shred > 0) e.shred = std::min(double(k.armor), e.shred + h.shred);
    if (h.mark > 0) e.mark = std::max(e.mark_for > 0 ? e.mark : 0.0, h.mark), e.mark_for = std::max(e.mark_for, h.mark_time);
    if (h.poison > 0) {
      // A stack more, up to the most; each the hit's strength; the venom is the last tower's.
      const double each = e.poison_stacks > 0 ? e.poison / e.poison_stacks : 0;
      e.poison_stacks = std::min(e.poison_stacks + 1, std::max(1, h.poison_stacks));
      e.poison = std::max(each, h.poison) * e.poison_stacks;
      e.poison_for = h.poison_time, e.poison_from = h.from, e.poison_spread = std::max(e.poison_spread, h.spread);
    }
    if (h.stun > 0 && !k.boss && chance() < h.stun_chance) e.stunned_for = std::max(e.stunned_for, h.stun);
    if (h.knock > 0 && e.knock_guard <= 0 && chance() < h.knock_chance) {
      throw_back(e, int(h.knock));
      e.knock_guard = 2;
    }
    if (h.slow > 0) {
      const bool still = e.slow_for > 0;
      e.slowed = std::max(still ? e.slowed : 0.0, h.slow);
      e.brittle = std::max(still ? e.brittle : 0.0, h.brittle);
      e.slow_for = std::max(e.slow_for, h.slow_time);
    }
    if (h.freeze > 0 && e.guard_for <= 0 && !enemy_kinds[e.kind].boss)
      e.frozen_for = h.freeze, e.guard_for = h.freeze + freeze_guard;
  }

  /// The living foes nearest a point within reach, nearest first, leaving out those named.
  std::vector<Enemy*> near(Vector2 at, double reach, const std::vector<int>& leave_out) {
    std::vector<std::pair<double, Enemy*>> found;
    for (Enemy& e : enemies) {
      if (e.health <= 0 || std::ranges::find(leave_out, e.id) != leave_out.end()) continue;
      if (const double d = where(e).distance_to(at); d <= reach) found.push_back({d, &e});
    }
    std::ranges::stable_sort(found, {}, &std::pair<double, Enemy*>::first);
    std::vector<Enemy*> out;
    for (auto& f : found) out.push_back(f.second);
    return out;
  }

  void land(const Shot& s) {
    const Hit& h = s.hit;
    if (h.splash > 0) {
      for (Enemy& e : enemies)
        if (where(e).distance_to(s.at) <= h.splash) strike(e, h);
      bursts.push_back({s.at, h.splash, 0.25, 0});
      if (h.burn > 0) fires.push_back({s.at, h.splash * 0.8, h.burn, h.burn_time, h.from});
      if (h.shards > 0) {
        // Shards fly at the foes nearest the blast, fliers too, one each, a third of the shell.
        const auto targets = near(s.at, 1.8 * tile, {});
        for (int k = 0; k < h.shards && k < int(targets.size()); ++k) {
          Shot shard;
          shard.at = s.at, shard.toward = where(*targets[std::size_t(k)]), shard.target = targets[std::size_t(k)]->id;
          shard.tower_kind = s.tower_kind, shard.speed = 10 * tile;
          shard.hit = {.damage = h.damage * 0.33, .pierce = h.pierce, .air = true, .from = h.from};
          shots.push_back(std::move(shard));
        }
      }
      return;
    }
    for (Enemy& e : enemies)
      if (e.id == s.target) {
        strike(e, h);
        if (h.chain > 0) {
          // The bolt leaps on to the nearest foe it has not struck, a little weaker each time.
          std::vector<int> struck = s.struck;
          struck.push_back(e.id);
          const auto next = near(s.at, 1.8 * tile, struck);
          if (!next.empty()) {
            Shot leap;
            leap.at = s.at, leap.toward = where(*next.front()), leap.target = next.front()->id;
            leap.tower_kind = s.tower_kind, leap.speed = 18 * tile, leap.struck = std::move(struck);
            leap.hit = h;
            leap.hit.damage *= 0.8, --leap.hit.chain;
            arcs.push_back({s.at, leap.toward, 0.18});
            shots.push_back(std::move(leap));
          }
        }
        return;
      }
  }

  // ---- how it looks ----

  void draw_tower(Graphics& g, const Tower& t, bool chosen, bool in_party = false) const {
    const Vector2 c = center_of(t);
    const TowerKind& k = tower_kinds[t.kind];
    g.fill_circle({c.x + 3, c.y + tile * 0.3}, tile * 0.28, Color::hex(0x000000).faded(0.22)); // its shadow
    if (in_party) g.draw_circle(c, tile * 0.48, Color::hex(0xfff060).faded(0.6), 2);
    if (chosen) {
      const double range = get(stats_of(t), "range") * tile;
      g.fill_circle(c, range, Color::hex(0xffffff).faded(0.08));
      g.draw_circle(c, range, Color::hex(0xffffff).faded(0.4), 2);
    }
    if (const std::string way = way_of(t); !way.empty()) g.draw_circle(c, tile * 0.44, accent_of(way), 3);
    if (t.kind == banner_kind) {
      // A pole and a flag; its aura's reach shown faintly, as what it lifts.
      g.draw_circle(c, get(stats_of(t), "aura") * tile, k.color.faded(0.12), 1);
      g.fill_rectangle({c.x - tile * 0.24, c.y - tile * 0.36, 4, tile * 0.72}, Color::hex(0x6a5a40));
      g.fill_shape({{c.x - tile * 0.2, c.y - tile * 0.36}, {c.x + tile * 0.34, c.y - tile * 0.2}, {c.x - tile * 0.2, c.y - tile * 0.04}},
                   k.color);
    } else if (t.kind == 3)
      // A drop.
      g.fill_shape({{c.x, c.y - tile * 0.38}, {c.x + tile * 0.28, c.y + tile * 0.06}, {c.x + tile * 0.18, c.y + tile * 0.28},
                    {c.x - tile * 0.18, c.y + tile * 0.28}, {c.x - tile * 0.28, c.y + tile * 0.06}},
                   k.color);
    else if (t.kind == 4)
      // A diamond.
      g.fill_shape({{c.x, c.y - tile * 0.38}, {c.x + tile * 0.32, c.y}, {c.x, c.y + tile * 0.38}, {c.x - tile * 0.32, c.y}}, k.color);
    else if (t.kind == 1)
      g.fill_rectangle({c.x - tile * 0.32, c.y - tile * 0.32, tile * 0.64, tile * 0.64}, k.color, k.color.darker(0.4), 6);
    else if (t.kind == 2)
      g.fill_shape({{c.x, c.y - tile * 0.38}, {c.x + tile * 0.33, c.y + tile * 0.26}, {c.x - tile * 0.33, c.y + tile * 0.26}},
                   k.color);
    else
      g.fill_circle(c, tile * 0.34, k.color.lighter(0.2), k.color.darker(0.4));
    if (t.kind != banner_kind) g.fill_circle(c, tile * 0.11, Color::hex(0x20283a));
    for (int l = 0; l < int(t.taken.size()); ++l)
      g.fill_circle({c.x - tile * 0.36 + l * 8, c.y + tile * 0.4}, 3, Color::hex(0xfff0a0));
    // Its rank: a chevron each, at the top right.
    for (int r = 0; r < rank_of(t); ++r) {
      const double x = c.x + tile * 0.26, y = c.y - tile * 0.38 + r * 6;
      g.draw_line({x - 5, y}, {x, y + 4}, Color::hex(0xffc040), 2);
      g.draw_line({x, y + 4}, {x + 5, y}, Color::hex(0xffc040), 2);
    }
    // Its health, when hurt.
    if (const double most = get(stats_of(t), "hp"); t.health < most) {
      const Rectangle back{c.x - tile * 0.32, c.y - tile * 0.5, tile * 0.64, 4};
      g.fill_rectangle(back, Color::hex(0x301010));
      g.fill_rectangle({back.x, back.y, back.width * std::max(0.0, t.health / most), back.height}, Color::hex(0x40c0ff));
    }
  }

  void draw_enemy(Graphics& g, const Enemy& e) const {
    const EnemyKind& k = enemy_kinds[e.kind];
    Vector2 at = where(e);
    double r = k.radius * tile;
    if (e.leaping) {
      // In the air: a shadow on the ground, and it drawn above and larger.
      g.fill_circle({at.x + 4, at.y + 8}, r * 0.8, Color::hex(0x000000).faded(0.3));
      at.y -= 12, r *= 1.3;
    }
    if (k.leaps) {
      // Two springs below it.
      g.draw_line({at.x - r * 0.5, at.y + r * 0.6}, {at.x - r * 0.9, at.y + r * 1.3}, k.color.darker(0.4), 3);
      g.draw_line({at.x + r * 0.5, at.y + r * 0.6}, {at.x + r * 0.9, at.y + r * 1.3}, k.color.darker(0.4), 3);
    }
    if (k.flies) {
      // A shadow below, and wings.
      g.fill_circle({at.x + 6, at.y + 10}, r * 0.8, Color::hex(0x000000).faded(0.25));
      g.fill_shape({{at.x - r * 2.2, at.y - r * 0.6}, {at.x, at.y - r * 0.2}, {at.x - r * 0.6, at.y + r * 0.5}}, k.color.darker(0.2));
      g.fill_shape({{at.x + r * 2.2, at.y - r * 0.6}, {at.x, at.y - r * 0.2}, {at.x + r * 0.6, at.y + r * 0.5}}, k.color.darker(0.2));
    }
    if (k.boss && e.health < e.most / 2) g.fill_circle(at, r + 5, Color::hex(0xff3020).faded(0.35));
    g.fill_circle(at, r, k.color.lighter(0.25), k.color.darker(0.3));
    if (k.heals > 0) {
      g.fill_rectangle({at.x - r * 0.15, at.y - r * 0.6, r * 0.3, r * 1.2}, Color::hex(0x40a040));
      g.fill_rectangle({at.x - r * 0.6, at.y - r * 0.15, r * 1.2, r * 0.3}, Color::hex(0x40a040));
    }
    if (k.boss) g.draw_circle(at, r * 0.6, k.color.darker(0.5), 3);
    if (e.shield > 0) g.draw_circle(at, r + 4, Color::hex(0x90b8ff).faded(0.3 + 0.6 * e.shield / e.shield_most), 3);
    if (e.poison_for > 0) g.fill_circle(at, r + 2, Color::hex(0x70d040).faded(0.2 + 0.1 * std::min(e.poison_stacks, 5)));
    if (e.mark_for > 0) {
      g.draw_line({at.x - r, at.y - r}, {at.x + r, at.y + r}, Color::hex(0xff5070), 2);
      g.draw_line({at.x + r, at.y - r}, {at.x - r, at.y + r}, Color::hex(0xff5070), 2);
    }
    if (e.stunned_for > 0) g.draw_circle({at.x, at.y - r - 3}, r * 0.6, Color::hex(0xffe85a), 2);
    if (e.frozen_for > 0) g.fill_circle(at, r + 3, Color::hex(0xe8ffff).faded(0.55));
    else if (e.slow_for > 0) g.draw_circle(at, r + 2, e.brittle > 0 ? Color::hex(0xe070ff) : Color::hex(0x80d8e8), 2);
    if (e.health < e.most || e.shield < e.shield_most) {
      const double w = std::max(r * 2, 24.0);
      const Rectangle back{at.x - w / 2, at.y - r - 9, w, 4};
      g.fill_rectangle(back, Color::hex(0x301010));
      g.fill_rectangle({back.x, back.y, back.width * std::max(0.0, e.health / e.most), back.height}, Color::hex(0x60e060));
      if (e.shield_most > 0)
        g.fill_rectangle({back.x, back.y - 4, back.width * e.shield / e.shield_most, 3}, Color::hex(0x90b8ff));
    }
  }

  static void draw_arc(Graphics& g, const Arc& a) {
    // A jagged line in three pieces, bent across the way it goes.
    const Vector2 along = a.to - a.from;
    const Vector2 across = Vector2{-along.y, along.x}.normalized() * 6;
    const Vector2 p1 = a.from + along * 0.33 + across, p2 = a.from + along * 0.66 - across;
    const Color c = Color::hex(0xd8c8ff).faded(a.left / 0.18);
    g.draw_line(a.from, p1, c, 2);
    g.draw_line(p1, p2, c, 2);
    g.draw_line(p2, a.to, c, 2);
  }

  void draw_hover(Graphics& g) const {
    if (!input.mouse_over() || aiming) return;
    const Vector2 m = mouse_world();
    const auto cell = board().cell_at({m.x, m.y});
    if (!cell || !view_box().contains(input.mouse())) return;
    if (raising()) {
      bool ok = money >= building_info[std::size_t(choice - building_choice)].cost;
      for (int dc = 0; dc < 2; ++dc)
        for (int dr = 0; dr < 2; ++dr) ok = ok && buildable({cell->col + dc, cell->row + dr});
      const Rectangle box{board().box(*cell).x + 4, board().box(*cell).y + 4, tile * 2 - 8, tile * 2 - 8};
      g.fill_rectangle(box, (ok ? Color::hex(0xc0a070) : Color::hex(0xff4040)).faded(0.45), 8);
      return;
    }
    if (!building()) {
      // Where the chosen would go.
      if (selected >= 0 && recruit_at(m) < 0)
        g.draw_rectangle({board().box(*cell).x + 6, board().box(*cell).y + 6, tile - 12, tile - 12}, Color::hex(0xfff060).faded(0.5), 2);
      return;
    }
    if (built_on(*cell)) return;
    {
      const int kind = choice - wall_choice;
      const bool blocks = kind == wall_defense || kind == moat_defense;
      const bool ok = buildable(*cell) && money >= defense_cost(kind) && (!blocks || closes(*cell).empty());
      const Rectangle box{board().box(*cell).x + 4, board().box(*cell).y + 4, tile - 8, tile - 8};
      g.fill_rectangle(box, (ok ? Color::hex(0x9a8f7a) : Color::hex(0xff4040)).faded(0.5), 4);
    }
  }
};

void Field::leave_run() {
  // Back to the command below, with the stars this run won; or to a new command, when this run was
  // kept from before there was one.
  if (Camp* c = below<Camp>()) {
    c->ran(held(), won());
    pop();
  } else {
    go_to<Camp>().ran(held(), won());
  }
}

// ---- the command ----

Camp::Camp() {
  std::string why;
  if (auto t = living::Tree::parse(research_text, &why)) tree = std::move(*t);
  else log("The research does not read: {}", why);
  auto& top = root.add<Layout>().horizontal().spacing(22).pin(Spot::Top, {0, 16});
  top.add<Text>("Command").text_size(26);
  top.add<Text>([this] { return std::format("Stars {}", stars); }).text_size(22);
  top.add<Text>([this] { return runs ? std::format("{} run{}, best {} wave{}", runs, runs == 1 ? "" : "s", best, best == 1 ? "" : "s") : std::string(); })
      .text_size(18);
  auto& start = root.add<Layout>().spacing(8).width(370).pin(Spot::BottomRight, {-30, -24});
  start.add<Button>([this] { return std::format("Foes: {} (F)", factions[std::size_t(faction) % factions.size()].name); })
      .width(fill())
      .on_click([this] { faction = (faction + 1) % int(factions.size()); });
  start.add<Text>([this] { return std::string(factions[std::size_t(faction) % factions.size()].says); }).text_size(14);
  // The map that Enter begins is first, and the others follow in their order; which it is changes with the first run.
  for (const int first : {newcomers_map, first_map}) {
    const auto now = [this, first] { return enter_map() == first; };
    for (int shown = 0; shown < int(maps.size()); ++shown) {
      const int m = shown == 0 ? first : shown <= first ? shown - 1 : shown;
      auto& b = start.add<Button>(std::format("Start a run on {}{}", maps[std::size_t(m)].name, m == first ? " (Enter)" : ""))
                    .width(fill())
                    .shown_when(now)
                    .on_click([this, m] { begin_run(m); });
      if (m == first) b.primary();
      start.add<Text>(std::format("{}", maps[std::size_t(m)].says)).text_size(14).shown_when(now);
    }
  }
}

void Camp::update(double) {
  if (input.pressed(Key::Enter)) begin_run(enter_map());
  if (input.pressed(Key::F)) faction = (faction + 1) % int(factions.size());
  if (input.clicked() && input.mouse_over())
    if (const int i = node_at(input.mouse()); i >= 0) buy(i);
  if (input.pressed(Key::F9)) stars += 10, log("Developer stars: +10, {} now", stars); // for trying things
}

void Camp::ran(int waves, bool won) {
  const int won_stars = waves + (won ? stars_for_winning : 0);
  stars += won_stars, ++runs, best = std::max(best, waves);
  last_waves = waves, last_stars = won_stars, last_won = won;
  log("A run ended: {} waves held{}, {} stars", waves, won ? ", every one" : "", won_stars);
}

int Camp::node_at(Vector2 at) const {
  const auto places = tree.places();
  for (std::size_t i = 0; i < places.size(); ++i)
    if (box_of(places[i]).contains(at)) return int(i);
  return -1;
}

void Camp::buy(int i) {
  const living::Node& n = tree.nodes[std::size_t(i)];
  if (tree.can_take(taken, n.id) != living::Can::Take || stars < n.cost) return;
  stars -= n.cost;
  taken.push_back(n.id);
  log("Researched {}", n.name);
  play(heard(520, 1040, 0.12));
}

void Camp::begin_run(int map) {
  Field& f = push<Field>();
  f.map = map, f.faction = faction % int(factions.size());
}

void Camp::draw(Graphics& g) {
  g.fill_rectangle(screen(), Color::hex(0x161c24));
  const auto places = tree.places();
  const auto has = [&](const std::string& id) { return std::ranges::find(taken, id) != taken.end(); };
  // What comes after what, as lines from the right of one box to the left of the next.
  for (std::size_t i = 0; i < tree.nodes.size(); ++i)
    for (const std::string& a : tree.nodes[i].after)
      for (std::size_t j = 0; j < tree.nodes.size(); ++j)
        if (tree.nodes[j].id == a) {
          const Rectangle from = box_of(places[j]), to = box_of(places[i]);
          g.draw_line({from.x + from.width, from.y + from.height / 2}, {to.x, to.y + to.height / 2},
                      has(a) ? Color::hex(0xc8a840) : Color::hex(0x3a4250), 2);
        }
  const int hover = input.mouse_over() ? node_at(input.mouse()) : -1;
  for (std::size_t i = 0; i < tree.nodes.size(); ++i) {
    const living::Node& n = tree.nodes[i];
    const Rectangle box = box_of(places[i]);
    const living::Can can = tree.can_take(taken, n.id);
    const bool open = can == living::Can::Take, afford = stars >= n.cost;
    Color fill = Color::hex(0x1e232b), edge = Color::hex(0x3a4250), ink = Color::hex(0x8890a0);
    if (can == living::Can::Taken) fill = Color::hex(0x5a4a18), edge = Color::hex(0xffd860), ink = Color::hex(0xfff4d0);
    else if (open && afford) fill = Color::hex(0x24405e), edge = Color::hex(0x8ac0ff), ink = Color::hex(0xffffff);
    else if (open) fill = Color::hex(0x252e3a), ink = Color::hex(0xc8d0dc);
    if (int(i) == hover) edge = edge.lighter(0.5);
    g.fill_rectangle(box, fill, 8);
    g.draw_rectangle(box, edge, 2, 8);
    g.draw_text(n.name, {box.x + 12, box.y + 8}, 17, ink);
    const std::string under = can == living::Can::Taken    ? std::string("taken")
                              : can == living::Can::Closed ? std::string("the other doctrine is taken")
                                                           : std::format("{} stars", n.cost);
    g.draw_text(under, {box.x + 12, box.y + 31}, 14, ink.faded(0.8));
  }
  // Under the research: what the box under the mouse does, or how the last run went.
  std::string words;
  if (hover >= 0) {
    const living::Node& n = tree.nodes[std::size_t(hover)];
    const living::Can can = tree.can_take(taken, n.id);
    std::string state;
    if (can == living::Can::Taken) state = "Taken.";
    else if (can == living::Can::Closed) state = "The other doctrine is taken.";
    else if (can == living::Can::Needs) {
      state = "Needs first:";
      for (const std::string& a : n.after)
        if (!has(a)) state += " " + tree.find(a)->name + ",";
      state.back() = '.';
    } else if (stars < n.cost) state = std::format("Needs {} stars; you have {}.", n.cost, stars);
    else state = std::format("Click to take it, for {} stars.", n.cost);
    words = std::format("{}\n{}.\n{}", n.name, n.says, state);
  } else if (last_waves >= 0) {
    words = std::format("{} {} wave{} held: {} star{}.\nSpend them here on research: click a box that is lit. Every run after begins with it.",
                        last_won ? "Every wave held!" : "The keep fell.", last_waves, last_waves == 1 ? "" : "s", last_stars, last_stars == 1 ? "" : "s");
  } else {
    words = "Foes come in waves, and want to get into your keep. Hire recruits, send them where the foes come by, and hold "
            "as many waves as you can. Each wave held is a star, and stars buy research in these boxes: every run after begins with it.\n"
            "Press Enter to begin.";
  }
  const Vector2 room = g.measure_text(words, 17, 720);
  g.draw_text(words, Rectangle{40, 580, 720, room.y}, 17, Color::hex(0xdde4ee), Align::Start);
}

ZEN_GAME(Camp)
