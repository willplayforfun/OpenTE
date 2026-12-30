#pragma once

// Families' scores: what each is worth, and the special victory points of the
// episode, which depend on its towns or on what it has sold where. See
// spec/simulation.md "Scoring". No SDL.

#include <array>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#include "data/registry.h"
#include "sim/economy.h"
#include "sim/market.h"
#include "sim/merchant.h"
#include "world/world.h"

namespace opente::sim {

/// What an episode's special victory points are awarded for.
enum class Bonus {
    None,
    HomePopulation,      // everyone living in the home region's towns
    HomeLargestTown,     // the most living in one town there
    ImportedSales,       // sales of goods made elsewhere
    FoundedAbroad,       // everyone in the towns founded outside home
    ArmsSales,           // weapons and armour
    ImportsToRome,
    LuxuriesEastWest,    // the listed luxuries in the two listed regions
    ArmsAndMedicineHome, // sales of both in the home region
    LeadingSeller,       // a point for each region it sells the most in
    HubLuxuries,         // the listed luxuries, to or from one region
};

Bonus bonus_of(const std::string& episode_id);

/// The value of the sales the episode's bonus counts, by the region they count
/// for and the family that made them.
class SalesRecord {
public:
    /// Whether a good was made in the region it was sold in, and if not which of
    /// the two the sale is being counted for.
    enum Kind { Local, ImportedHere, ExportedFromHere, kKinds };
    enum Tag { Total, Arms, Medicine, Luxury, kTags };
    using Cell = std::array<long long, kKinds>;
    using Key = std::tuple<int, int, int>;  // region index, family, tag

    /// Counts a sale if the episode's bonus takes it. `home` is the seller's
    /// home region id.
    void record(const data::DataRegistry& registry, const std::string& episode_id,
                const std::string& home, const Sale& sale);
    long long value(int region, int family, Tag tag, Kind kind) const;

    const std::map<Key, Cell>& cells() const { return cells_; }
    void set_cells(std::map<Key, Cell> cells) { cells_ = std::move(cells); }

private:
    std::map<Key, Cell> cells_;
};

struct Score {
    int wealth = 0;
    int special = 0;
    int total() const { return wealth + special; }
};

/// A family as scoring sees it.
struct Contender {
    int number = 0;
    std::string home;  // region id
    int money = 0;
};

struct ScoreContext {
    const data::DataRegistry& registry;
    const std::string& episode_id;
    const world::World& world;
    const Economy& economy;
    const std::vector<Merchant>& merchants;
    const std::vector<Contender>& families;  // every one in the game
    const SalesRecord& sales;
};

/// Wealth is money, transporters, merchants' hire fees, half the cost of the
/// buildings owned other than dwellings and depots, and goods.
Score score_of(const ScoreContext& context, const Contender& family);

/// The rank a score earns, from 1; the highest of `ranks` is Merchant Prince.
int rank_of(const data::Episode& episode, int score, int ranks = 100);

}  // namespace opente::sim
