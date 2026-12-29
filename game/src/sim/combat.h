#pragma once

// Bandit encounters: who turns up, how a fight goes, and the chances and costs
// of the ways out. Plain values in, plain values out; GameSession decides when
// there is an encounter and applies what comes of it. See spec/simulation.md
// "Bandit encounters". No SDL.

#include <string>
#include <utility>
#include <vector>

#include "sim/random.h"

namespace opente::sim::combat {

constexpr int kFullStrength = 8;
constexpr int kMostBandits = 8;

/// One guard or bandit.
struct Fighter {
    std::string type;  // key into the guards or bandits table
    int attack = 0;
    int defense = 0;
    int range = 0;
    int speed = 0;
    int strength = kFullStrength;
    int position = 0;  // on the line the fight is fought along
    int target = -1;   // place in the other side's list
};

/// A bandit type that can turn up, and what one of it costs a party.
struct BanditKind {
    std::string type;
    int force = 0;
};

/// The types of the party raised where the bandits have this much `force`, in
/// the order they joined. Empty if `kinds` is.
std::vector<std::string> muster_bandits(int force, const std::vector<BanditKind>& kinds,
                                        Random& random);

/// What a party is called: the type it is named after and its size, 1 to 3.
struct Group {
    std::string type;
    int size = 1;
};
Group group_of(const std::vector<Fighter>& bandits);

/// A rough percentage for the player's guidance; not the chance of winning.
int fight_odds(const std::vector<Fighter>& guards, const std::vector<Fighter>& bandits);

struct FightResult {
    bool won = false;
    int bandits_killed = 0;
    std::vector<bool> guard_fell;  // by place in the list of guards
};
FightResult fight(std::vector<Fighter> guards, std::vector<Fighter> bandits,
                  Random& random);

/// One good a merchant carries.
struct Cargo {
    int quantity = 0;
    int base_price = 0;
    float average_price = 0;  // over all markets
    bool military = false;
    bool food = false;
};

/// Coins that buy the bandits off. `ransom` is what capture would cost.
int bribe(const std::vector<Cargo>& cargo, int ransom, float factor);

/// The percent chance that a bribe is taken. `military_bonus` and `food_bonus`
/// are the percentages the merchant's abilities add, 0 without them.
int parley_odds(int fight_odds, int bribe, int ransom, const std::vector<Cargo>& cargo,
                int military_bonus, int food_bonus);

/// The percent chance of getting away from `bandits` for a merchant whose
/// transporter is good for `speed` on the best way it could be on.
int flee_odds(int speed, const std::vector<Fighter>& bandits, int escape_bonus);
/// The same for getting away with nothing to carry.
int abandon_odds(int speed, const std::vector<Fighter>& bandits, int escape_bonus);

/// How much stronger the bandits become for taking `cargo` and `coins`.
int loot_strength(const std::vector<Cargo>& cargo, int coins, float share_kept,
                  float force_value);

/// Coins taken from beaten bandits.
int winnings(int bandits, int force_left, Random& random);

/// The `comb.qual` key for how often bandits are met where the chance is
/// `presence`.
const char* presence_word(int presence);
/// The `comb.qual` key for how strong a force is beside the mean of the
/// episode's bandit types.
const char* force_word(int force, int mean_type_force);

}  // namespace opente::sim::combat
