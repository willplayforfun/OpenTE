#include "sim/score.h"

#include <algorithm>
#include <cmath>

#include "sim/abilities.h"
#include "sim/trading.h"

namespace opente::sim {

namespace {

constexpr const char* kRome = "rome";

/// A world's regions stand in the order of the episode's list of them, which is
/// what names them.
int region_index(const data::Episode& episode, const std::string& id) {
    for (std::size_t i = 0; i < episode.regions.size(); ++i)
        if (episode.regions[i].id == id) return static_cast<int>(i);
    return -1;
}

bool listed(const data::LuxurySales& luxuries, const std::string& region,
            const std::string& commodity) {
    const auto found = luxuries.markets.find(region);
    return found != luxuries.markets.end() &&
           std::find(found->second.begin(), found->second.end(), commodity) !=
               found->second.end();
}

/// Whether a sale is one of the luxuries that score.
bool is_luxury_sale(const data::Episode& episode, const std::string& market_region,
                    const std::string& origin_region, const std::string& commodity) {
    const data::LuxurySales& luxuries = episode.luxury_sales;
    if (luxuries.made_in.empty()) return listed(luxuries, market_region, commodity);
    return (market_region == luxuries.made_in || origin_region == luxuries.made_in) &&
           listed(luxuries, "", commodity);
}

/// The special victory points before the episode's multiplier.
double special_points(const ScoreContext& c, const Contender& family) {
    const Bonus bonus = bonus_of(c.episode_id);
    const data::Episode& episode = c.registry.episode(c.episode_id);
    const int home = region_index(episode, family.home);
    const int regions = c.world.region_count();
    const auto sold = [&](int region, int who, SalesRecord::Tag tag, SalesRecord::Kind kind) {
        return c.sales.value(region, who, tag, kind);
    };
    const auto here = [&](int region, SalesRecord::Tag tag) {
        return sold(region, family.number, tag, SalesRecord::Local) +
               sold(region, family.number, tag, SalesRecord::ImportedHere);
    };

    long long points = 0;
    switch (bonus) {
    case Bonus::None:
        break;
    case Bonus::HomePopulation:
        for (const Market& market : c.economy.markets())
            if (market.region == home) points += market.dwellings;
        break;
    case Bonus::HomeLargestTown:
        for (const Market& market : c.economy.markets())
            if (market.region == home)
                points = std::max<long long>(points, market.dwellings);
        break;
    case Bonus::FoundedAbroad:
        for (const Market& market : c.economy.markets())
            if (market.region != home && market.founder == family.number)
                points += market.dwellings;
        break;
    case Bonus::ImportedSales:
        for (int r = 0; r < regions; ++r)
            points += sold(r, family.number, SalesRecord::Total, SalesRecord::ImportedHere);
        break;
    case Bonus::ImportsToRome: {
        const int rome = region_index(episode, kRome);
        if (rome >= 0)
            points = sold(rome, family.number, SalesRecord::Total, SalesRecord::ImportedHere);
        break;
    }
    case Bonus::ArmsSales:
        for (int r = 0; r < regions; ++r) points += here(r, SalesRecord::Arms);
        break;
    case Bonus::LuxuriesEastWest:
    case Bonus::HubLuxuries:
        for (int r = 0; r < regions; ++r) points += here(r, SalesRecord::Luxury);
        break;
    case Bonus::ArmsAndMedicineHome:
        if (home >= 0)
            points = here(home, SalesRecord::Arms) + here(home, SalesRecord::Medicine);
        break;
    case Bonus::LeadingSeller:
        for (int r = 0; r < regions; ++r) {
            const long long mine = here(r, SalesRecord::Total);
            if (mine <= 0) continue;
            // A tie leads.
            const bool beaten = std::any_of(
                c.families.begin(), c.families.end(), [&](const Contender& other) {
                    return other.number != family.number &&
                           sold(r, other.number, SalesRecord::Total, SalesRecord::Local) +
                                   sold(r, other.number, SalesRecord::Total,
                                        SalesRecord::ImportedHere) >
                               mine;
                });
            if (!beaten) ++points;
        }
        break;
    }
    return static_cast<double>(points);
}

/// A good's price averaged over every market, those without it counting nothing.
double mean_price(const Economy& economy, const std::string& commodity) {
    long long sum = 0;
    for (const Market& market : economy.markets()) {
        const auto found = market.goods.find(commodity);
        if (found != market.goods.end()) sum += static_cast<int>(found->second.price);
    }
    const std::size_t markets = economy.markets().size();
    return markets ? static_cast<double>(sum) / static_cast<double>(markets) : 0.0;
}

/// The goods of a family's merchants. A unit on offer is worth its mean price,
/// with the carrier's kickbacks on top; one merely carried is worth only the
/// kickbacks.
double goods_value(const ScoreContext& c, int family) {
    double value = 0;
    for (std::size_t i = 0; i < c.merchants.size(); ++i) {
        const Merchant& merchant = c.merchants[i];
        if (merchant.owner != family) continue;
        const auto kickback = [&](const std::string& id) {
            const data::Commodity& good = c.registry.commodity(id);
            int percent = 0;
            if (good.military)
                percent += ability_bonus(c.registry, merchant, kMilitaryKickbacks);
            if (good.food) percent += ability_bonus(c.registry, merchant, kFamineRelief);
            return percent / 100.0;
        };
        for (const auto& [id, units] : merchant.cargo)
            value += mean_price(c.economy, id) * kickback(id) * units;
        for (const auto& [id, units] : goods_on_offer(c.economy, static_cast<int>(i)))
            value += mean_price(c.economy, id) * (1.0 + kickback(id)) * units;
    }
    return value;
}

long long wealth_of(const ScoreContext& c, const Contender& family) {
    long long wealth = family.money;

    std::size_t merchants = 0;
    for (const Merchant& merchant : c.merchants) {
        if (merchant.owner != family.number) continue;
        ++merchants;
        if (const data::TransporterEpisodeStats* stats =
                c.registry.transporter_stats(merchant.transporter, c.episode_id))
            wealth += stats->cost;
    }
    const auto& roster = c.registry.episode(c.episode_id).merchants;
    for (std::size_t i = 0; i < std::min(merchants, roster.size()); ++i)
        wealth += roster[i].hire_cost;

    for (int r = 0; r < c.world.region_count(); ++r) {
        for (const world::PlacedBuilding& building : c.world.region(r).buildings()) {
            if (building.owner != family.number) continue;
            const data::Building& kind = c.registry.building(building.id);
            if (kind.type != "bdem" && kind.type != "bdep") wealth += kind.build_cost / 2;
        }
    }

    return wealth + static_cast<long long>(goods_value(c, family.number));
}

int weighted(double amount, double weight) {
    return static_cast<int>(std::clamp(amount * weight + 0.5, -2.0e9, 2.0e9));
}

}  // namespace

Bonus bonus_of(const std::string& episode_id) {
    static const std::map<std::string, Bonus> kBonuses = {
        {"ep02", Bonus::HomePopulation},   {"ep03", Bonus::HomeLargestTown},
        {"ep04", Bonus::ImportedSales},    {"ep05", Bonus::FoundedAbroad},
        {"ep06", Bonus::ArmsSales},        {"ep07", Bonus::ImportsToRome},
        {"ep08", Bonus::LuxuriesEastWest}, {"ep09", Bonus::HomePopulation},
        {"ep10", Bonus::ArmsAndMedicineHome}, {"ep11", Bonus::LeadingSeller},
        {"ep12", Bonus::LuxuriesEastWest}, {"ep13", Bonus::HubLuxuries},
        {"ep14", Bonus::HomeLargestTown},
    };
    const auto found = kBonuses.find(episode_id);
    return found != kBonuses.end() ? found->second : Bonus::None;
}

long long SalesRecord::value(int region, int family, Tag tag, Kind kind) const {
    const auto found = cells_.find({region, family, tag});
    return found != cells_.end() ? found->second[static_cast<std::size_t>(kind)] : 0;
}

void SalesRecord::record(const data::DataRegistry& registry, const std::string& episode_id,
                         const std::string& home, const Sale& sale) {
    const data::Episode& episode = registry.episode(episode_id);
    const int regions = static_cast<int>(episode.regions.size());
    if (sale.region < 0 || sale.region >= regions || sale.origin < 0 || sale.origin >= regions)
        return;
    const data::Commodity& good = registry.commodity(sale.commodity);
    const std::string& market = episode.regions[static_cast<std::size_t>(sale.region)].id;
    const std::string& made_in = episode.regions[static_cast<std::size_t>(sale.origin)].id;
    const bool imported = sale.origin != sale.region;
    const Bonus bonus = bonus_of(episode_id);
    const bool luxury =
        (bonus == Bonus::LuxuriesEastWest || bonus == Bonus::HubLuxuries) &&
        is_luxury_sale(episode, market, made_in, sale.commodity);

    bool counted = false;
    switch (bonus) {
    case Bonus::ImportedSales: counted = imported; break;
    case Bonus::ArmsSales: counted = good.military; break;
    case Bonus::ImportsToRome: counted = imported && market == kRome; break;
    case Bonus::LuxuriesEastWest:
    case Bonus::HubLuxuries: counted = luxury; break;
    case Bonus::ArmsAndMedicineHome:
        counted = (good.military || good.medicine) && market == home;
        break;
    case Bonus::LeadingSeller: counted = true; break;
    case Bonus::None:
    case Bonus::HomePopulation:
    case Bonus::HomeLargestTown:
    case Bonus::FoundedAbroad:
        break;
    }
    if (!counted) return;

    const auto add = [&](Tag tag) {
        if (imported) {
            cells_[{sale.region, sale.family, tag}][ImportedHere] += sale.price;
            cells_[{sale.origin, sale.family, tag}][ExportedFromHere] += sale.price;
        } else {
            cells_[{sale.region, sale.family, tag}][Local] += sale.price;
        }
    };
    add(Total);
    if (good.military) add(Arms);
    if (good.medicine) add(Medicine);
    if (luxury) add(Luxury);
}

Score score_of(const ScoreContext& context, const Contender& family) {
    const data::Episode& episode = context.registry.episode(context.episode_id);
    return {weighted(static_cast<double>(wealth_of(context, family)), episode.wealth_weight),
            weighted(special_points(context, family), episode.victory_weight)};
}

int rank_of(const data::Episode& episode, int score, int ranks) {
    return std::clamp(score / std::max(episode.rank, 1) + 1, 1, std::max(ranks, 1));
}

}  // namespace opente::sim
