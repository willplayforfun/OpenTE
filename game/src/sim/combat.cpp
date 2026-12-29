#include "sim/combat.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>

namespace opente::sim::combat {

namespace {

bool percent(Random& random, int chance) {
    return static_cast<int>(random() % 100) < chance;
}

/// A fight in progress. The two fronts are as far as either side has come.
struct Line {
    std::vector<Fighter> guards;
    std::vector<Fighter> bandits;
    int guard_front = 0;
    int bandit_front = 0;

    /// One fighter's turn: keep or find someone to strike, and strike them, or
    /// else move up.
    void act(std::size_t index, bool bandit, Random& random) {
        std::vector<Fighter>& own = bandit ? bandits : guards;
        std::vector<Fighter>& other = bandit ? guards : bandits;
        Fighter& self = own[index];
        const int number = static_cast<int>(index);

        if (self.target >= 0) {
            const Fighter& target = other[static_cast<std::size_t>(self.target)];
            if (target.strength <= 0) {
                self.target = -1;
            } else if (self.position - target.position > 1) {
                // Past arm's length on this side: held only by one who is not
                // aimed at and has the target to itself. The fallen count too.
                const bool aimed_at =
                    std::any_of(other.begin(), other.end(),
                                [&](const Fighter& f) { return f.target == number; });
                const auto sharing =
                    std::count_if(own.begin(), own.end(), [&](const Fighter& f) {
                        return f.target == self.target;
                    });
                if (aimed_at || sharing > 1) self.target = -1;
            }
        }
        const auto aim = [&](auto&& within) {
            for (std::size_t i = 0; i < other.size(); ++i) {
                if (other[i].strength <= 0) continue;
                if (!within(std::abs(other[i].position - self.position))) continue;
                self.target = static_cast<int>(i);
                return;
            }
        };
        if (self.target < 0) aim([](int gap) { return gap == 1; });
        if (self.target < 0 && self.range > 1)
            aim([&](int gap) { return gap <= self.range; });

        if (self.target >= 0) {
            Fighter& target = other[static_cast<std::size_t>(self.target)];
            const int total = self.attack + target.defense;
            const int threshold = 1 + (total > 0 ? 100 * self.attack / total : 0);
            int hits = 0;
            for (int i = 0; i < self.strength; ++i)
                if (percent(random, threshold)) ++hits;
            target.strength -= hits;
            return;
        }
        if (bandit) {
            self.position += self.speed;
            if (self.position > guard_front) self.position = guard_front - 1;
            bandit_front = std::max(bandit_front, self.position);
        } else {
            self.position -= self.speed;
            if (self.position < bandit_front) self.position = bandit_front + 1;
            guard_front = std::min(guard_front, self.position);
        }
    }
};

bool standing(const Fighter& fighter) { return fighter.strength > 0; }

int mean_speed(const std::vector<Fighter>& bandits) {
    if (bandits.empty()) return 0;
    int total = 0;
    for (const Fighter& b : bandits) total += b.speed;
    return static_cast<int>(static_cast<double>(total) /
                                static_cast<double>(bandits.size()) +
                            0.5);
}

/// The chance of outrunning a party of mean speed `pace` at `speed`.
int escape_chance(int speed, int pace, int escape_bonus) {
    const double share = std::min(pace / 20.0, 1.0);
    int chance = 2 * speed - static_cast<int>(speed * share);
    if (escape_bonus != 0)
        chance += static_cast<int>(static_cast<float>(escape_bonus) / 100.0f *
                                   static_cast<float>(100 - chance));
    return chance;
}

/// What the cargo is worth to someone weighing a bribe against taking it.
int weighed_value(const std::vector<Cargo>& cargo, int military_bonus, int food_bonus) {
    int value = 0;
    for (const Cargo& item : cargo) {
        const double worth = static_cast<double>(item.quantity) * item.average_price;
        const int bonus =
            (item.military ? military_bonus : 0) + (item.food ? food_bonus : 0);
        // The percentage is of everything counted so far.
        value += static_cast<int>(worth + bonus * static_cast<double>(value) / 100.0);
    }
    return value;
}

}  // namespace

std::vector<std::string> muster_bandits(int force, const std::vector<BanditKind>& kinds,
                                        Random& random) {
    std::vector<std::string> party;
    if (kinds.empty()) return party;
    int budget = force - static_cast<int>(force * 0.2 + 0.5);
    while (budget > 0 && static_cast<int>(party.size()) < kMostBandits) {
        const BanditKind& kind = kinds[random() % kinds.size()];
        party.push_back(kind.type);
        budget -= kind.force;
    }
    return party;
}

Group group_of(const std::vector<Fighter>& bandits) {
    std::map<std::string, int> counts;
    for (const Fighter& b : bandits) ++counts[b.type];
    Group group;
    group.size = bandits.size() > 6 ? 3 : bandits.size() > 3 ? 2 : 1;
    int most = 0;
    int weight = 0;
    for (const Fighter& b : bandits) {
        const int count = counts[b.type];
        const int heavier = 3 * b.attack + 2 * b.defense;
        if (count < most || (count == most && heavier <= weight)) continue;
        group.type = b.type;
        most = count;
        weight = heavier;
    }
    return group;
}

int fight_odds(const std::vector<Fighter>& guards, const std::vector<Fighter>& bandits) {
    if (guards.empty()) return 0;
    struct Sum {
        double attack = 0, defense = 0, range = 0, speed = 0;
    };
    const auto add = [](const std::vector<Fighter>& side) {
        Sum sum;
        for (const Fighter& f : side) {
            sum.attack += f.attack;
            sum.defense += f.defense;
            sum.range += f.range;
            sum.speed += f.speed;
        }
        return sum;
    };
    const Sum g = add(guards);
    const Sum b = add(bandits);
    const auto share = [](double of, double against) {
        return of + against > 0 ? of / (of + against) : 0.0;
    };
    const double ours = 3 * share(g.attack, b.defense) + share(g.range, b.speed);
    const double theirs = 3 * share(b.attack, g.defense) + share(b.range, g.speed);
    return static_cast<int>(100 * share(ours, theirs));
}

FightResult fight(std::vector<Fighter> guards, std::vector<Fighter> bandits,
                  Random& random) {
    Line line{std::move(guards), std::move(bandits)};
    for (const Fighter& f : line.guards) line.guard_front = std::max(line.guard_front, f.range);
    for (const Fighter& f : line.bandits) line.guard_front = std::max(line.guard_front, f.range);
    for (Fighter& f : line.guards) f.position = line.guard_front;

    const auto any_guard = [&] {
        return std::any_of(line.guards.begin(), line.guards.end(), standing);
    };
    bool bandits_acted = !line.bandits.empty();
    while (bandits_acted && any_guard()) {
        for (std::size_t i = 0; i < line.guards.size(); ++i)
            if (standing(line.guards[i])) line.act(i, false, random);
        bandits_acted = false;
        for (std::size_t i = 0; i < line.bandits.size(); ++i) {
            if (!standing(line.bandits[i])) continue;
            bandits_acted = true;
            line.act(i, true, random);
        }
    }

    FightResult result;
    result.bandits_killed = static_cast<int>(
        std::count_if(line.bandits.begin(), line.bandits.end(),
                      [](const Fighter& f) { return !standing(f); }));
    result.won = any_guard();
    for (const Fighter& f : line.guards) result.guard_fell.push_back(!standing(f));
    return result;
}

int bribe(const std::vector<Cargo>& cargo, int ransom, float factor) {
    int total = ransom / 3;
    for (const Cargo& item : cargo)
        total += static_cast<int>(static_cast<double>(item.quantity * item.base_price) *
                                  static_cast<double>(factor));
    return total;
}

int parley_odds(int fight_odds, int bribe, int ransom, const std::vector<Cargo>& cargo,
                int military_bonus, int food_bonus) {
    const double offered =
        bribe / (weighed_value(cargo, military_bonus, food_bonus) + ransom / 3 + 100.0);
    return (2 * fight_odds + static_cast<int>(offered * 100)) / 3;
}

int flee_odds(int speed, const std::vector<Fighter>& bandits, int escape_bonus) {
    return escape_chance(speed, mean_speed(bandits), escape_bonus);
}

int abandon_odds(int speed, const std::vector<Fighter>& bandits, int escape_bonus) {
    return escape_chance(static_cast<int>(speed * 1.25), mean_speed(bandits), escape_bonus);
}

int loot_strength(const std::vector<Cargo>& cargo, int coins, float share_kept,
                  float force_value) {
    float value = 0;
    for (const Cargo& item : cargo)
        value += static_cast<float>(item.quantity) * item.average_price;
    value += static_cast<float>(coins);
    if (force_value <= 0) return 0;
    return static_cast<int>((value - share_kept * value) / force_value);
}

int winnings(int bandits, int force_left, Random& random) {
    return static_cast<int>(random() % 100) + 10 * (bandits + force_left);
}

const char* presence_word(int presence) {
    if (presence <= 0) return "none";
    if (presence <= 3) return "rare";
    if (presence <= 10) return "unco";
    if (presence <= 20) return "comm";
    return "freq";
}

const char* force_word(int force, int mean_type_force) {
    const double ratio =
        mean_type_force > 0 ? force / (mean_type_force * 4.0) : 0.0;
    if (ratio < 0.666) return "weak";
    if (ratio < 1.333) return "mode";
    if (ratio < 2.0) return "dang";
    return "mass";
}

}  // namespace opente::sim::combat
