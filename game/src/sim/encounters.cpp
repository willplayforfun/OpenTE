// GameSession's side of bandit encounters; sim/combat.h has the rules.

#include <algorithm>

#include "sim/game_session.h"
#include "sim/travel.h"

namespace opente::sim {

namespace {

// Indices into the abilities table.
constexpr int kMilitaryKickbacks = 5;
constexpr int kFamineRelief = 6;
constexpr int kLeadership = 10;
constexpr int kPersuasion = 11;
constexpr int kEscapeArtist = 12;

bool has(const Merchant& merchant, int ability) {
    return (merchant.abilities & (1u << ability)) != 0;
}

bool percent(Random& random, int chance) {
    return static_cast<int>(random() % 100) < chance;
}

combat::Fighter fighter(const std::string& type, const data::CombatStats& stats) {
    combat::Fighter f;
    f.type = type;
    f.attack = stats.attack;
    f.defense = stats.defense;
    f.range = stats.range;
    f.speed = stats.speed;
    return f;
}

}  // namespace

bool GameSession::bandits_about() const {
    const auto& bandits = registry_->episode(episode_id_).bandits;
    return combat_enabled_ && world_.region_count() > 1 &&
           std::any_of(bandits.begin(), bandits.end(), [&](const std::string& id) {
               return !registry_->bandit(id).amphibious;
           });
}

void GameSession::raise_bandits() {
    for (const auto& [id, sign] : registry_->episode(episode_id_).signs)
        bandit_force_[id] = sign.force;
}

void GameSession::recover_bandits() {
    if (tick_ % (registry_->economy().bandit_recovery_ticks + 1) != 0) return;
    for (auto& [id, force] : bandit_force_) {
        const auto sign = world_.find_signpost(id);
        const int usual = events_.bandit_force(sign ? sign->region : -1, id);
        force += force < usual ? 1 : force > usual ? -1 : 0;
    }
}

bool GameSession::at_sea(const std::string& signpost) const {
    const auto sign = world_.find_signpost(signpost);
    if (!sign) return false;
    const std::string category = signpost_category(travel_map(), *sign->point);
    return world::accepts(category, world::Network::Canal) ||
           world::accepts(category, world::Network::Deep);
}

void GameSession::meet_bandits(int index) {
    const Merchant& m = merchants_[static_cast<std::size_t>(index)];
    if (m.owner != human().number || !bandits_about()) return;
    const auto force = bandit_force_.find(m.crossing);
    if (force == bandit_force_.end() || force->second <= 0) return;
    if (!percent(random_, events_.bandit_presence(m.region, m.crossing))) return;
    raise_encounter(index, m.crossing);
}

bool GameSession::raise_encounter(int merchant, const std::string& signpost) {
    const auto force = bandit_force_.find(signpost);
    if (force == bandit_force_.end()) return false;
    const bool sea = at_sea(signpost);
    std::vector<combat::BanditKind> kinds;
    for (const std::string& id : registry_->episode(episode_id_).bandits) {
        const data::Bandit& type = registry_->bandit(id);
        if (type.amphibious == sea) kinds.push_back({id, type.force});
    }
    std::vector<std::string> party =
        combat::muster_bandits(force->second, kinds, random_);
    if (party.empty()) return false;
    encounters_.push_back({merchant, signpost, std::move(party)});
    return true;
}

bool GameSession::force_encounter(int merchant) {
    const Merchant* m = find_merchant(merchant);
    if (!m || m->owner != human().number) return false;
    // The signpost it is leaving by, else any of its region's with bandits.
    if (!m->crossing.empty() && raise_encounter(merchant, m->crossing)) return true;
    for (const world::SpecialPoint& point :
         world_.region(m->region).special_points())
        if (raise_encounter(merchant, point.id)) return true;
    return false;
}

std::vector<combat::Fighter> GameSession::guard_party(const Merchant& merchant) const {
    std::vector<combat::Fighter> party;
    const float lead = has(merchant, kLeadership)
                           ? static_cast<float>(registry_->ability(kLeadership).bonus) / 100.0f
                           : 0.0f;
    for (const std::string& id : merchant.guards) {
        combat::Fighter f = fighter(id, registry_->guard(id).combat);
        f.attack = static_cast<int>(f.attack * (1.0 + lead));
        f.defense = static_cast<int>(f.defense * (1.0 + lead));
        party.push_back(f);
    }
    return party;
}

std::vector<combat::Fighter> GameSession::bandit_party(
    const std::vector<std::string>& types) const {
    std::vector<combat::Fighter> party;
    for (const std::string& id : types)
        party.push_back(fighter(id, registry_->bandit(id)));
    return party;
}

std::vector<combat::Cargo> GameSession::cargo_of(const Merchant& merchant) const {
    std::vector<combat::Cargo> cargo;
    const std::vector<Market>& markets = economy_.markets();
    for (const auto& [id, quantity] : merchant.cargo) {
        const data::Commodity& good = registry_->commodity(id);
        int total = 0;
        for (const Market& market : markets) {
            const auto found = market.goods.find(id);
            if (found != market.goods.end())
                total += static_cast<int>(found->second.price);
        }
        const float average =
            markets.empty() ? 0.0f
                            : static_cast<float>(total) / static_cast<float>(markets.size());
        cargo.push_back({quantity, good.base_price, average, good.military, good.food});
    }
    return cargo;
}

int GameSession::ransom_for(const Merchant& merchant) const {
    if (has(merchant, kPersuasion)) return 0;
    // Half what the next hire would cost, or failing one, what the last did.
    int ransom = hire_price() / 2;
    if (ransom != 0) return ransom;
    const auto& roster = registry_->episode(episode_id_).merchants;
    const auto hired = static_cast<std::size_t>(
        std::count_if(merchants_.begin(), merchants_.end(),
                      [&](const Merchant& m) { return m.owner == human().number; }));
    return hired > 0 && hired <= roster.size() ? roster[hired - 1].hire_cost / 2 : 0;
}

int GameSession::ability_bonus(const Merchant& merchant, int ability) const {
    return has(merchant, ability) ? registry_->ability(ability).bonus : 0;
}

int GameSession::flee_speed(const Merchant& merchant) const {
    const auto* stats =
        registry_->transporter_stats(merchant.transporter, episode_id_);
    if (!stats) return 0;
    const data::TransporterSpeed& s = stats->speed;
    return std::max({0, s.trai, s.road, s.rail, s.cana, s.deep});
}

std::optional<EncounterView> GameSession::encounter() const {
    if (encounters_.empty()) return std::nullopt;
    const PendingEncounter& pending = encounters_.front();
    const Merchant& m = merchants_[static_cast<std::size_t>(pending.merchant)];

    EncounterView view;
    view.merchant = pending.merchant;
    view.signpost = pending.signpost;
    view.bandits = pending.bandits;
    const data::Signpost& sign =
        registry_->episode(episode_id_).signs.at(pending.signpost);
    view.signpost_name = sign.name;
    if (const auto here = world_.find_signpost(pending.signpost))
        view.from_region = world_.region(here->region).name();
    if (const auto there = world_.find_signpost(sign.mate))
        view.to_region = world_.region(there->region).name();

    const std::vector<combat::Fighter> guards = guard_party(m);
    const std::vector<combat::Fighter> bandits = bandit_party(pending.bandits);
    const std::vector<combat::Cargo> cargo = cargo_of(m);
    const int ransom = ransom_for(m);
    const int escape = ability_bonus(m, kEscapeArtist);
    const int speed = flee_speed(m);
    view.group = combat::group_of(bandits);
    view.bribe = combat::bribe(cargo, ransom, registry_->economy().parley_factor);
    view.fight_odds = combat::fight_odds(guards, bandits);
    view.parley_odds = combat::parley_odds(
        view.fight_odds, view.bribe, ransom, cargo,
        ability_bonus(m, kMilitaryKickbacks), ability_bonus(m, kFamineRelief));
    view.flee_odds = combat::flee_odds(speed, bandits, escape);
    view.abandon_odds = combat::abandon_odds(speed, bandits, escape);
    view.can_parley = view.bribe <= money();
    view.can_abandon = !m.cargo.empty() && !at_sea(pending.signpost);
    return view;
}

void GameSession::strengthen_bandits(const std::string& signpost,
                                     const std::vector<combat::Cargo>& cargo, int coins) {
    const data::EconomyConfig& config = registry_->economy();
    int& force = bandit_force_[signpost];
    force = std::max(0, force + combat::loot_strength(cargo, coins, config.bandit_loot_kept,
                                                      config.bandit_force_value));
}

bool GameSession::fight_encounter(int& coins) {
    const PendingEncounter pending = encounters_.front();
    Merchant& m = merchants_[static_cast<std::size_t>(pending.merchant)];
    const combat::FightResult result =
        combat::fight(guard_party(m), bandit_party(pending.bandits), random_);

    int& force = bandit_force_[pending.signpost];
    force = std::max(0, force - result.bandits_killed);
    for (std::size_t i = result.guard_fell.size(); i-- > 0;)
        if (result.guard_fell[i])
            m.guards.erase(m.guards.begin() + static_cast<std::ptrdiff_t>(i));

    if (result.won) {
        coins = combat::winnings(static_cast<int>(pending.bandits.size()), force, random_);
        m.earnings += coins;
        m.lifetime_earnings += coins;
        players_[human_].money += coins;
        if (coins > 0) reward(pending.merchant);
        return true;
    }
    strengthen_bandits(pending.signpost, cargo_of(m), ransom_for(m));
    capture(pending.merchant);
    return false;
}

void GameSession::capture(int index) {
    Merchant& m = merchants_[static_cast<std::size_t>(index)];
    const int ransom = ransom_for(m);
    const std::string route = m.route;

    trade().clear_orders(m);
    halt(m);
    m.via.clear();
    m.cargo.clear();
    m.guards.clear();
    players_[human_].money -= ransom;
    m.transporter = starting_transporter();

    // Home, and standing beside the headquarters.
    const world::Region& map = world_.region(home_.region);
    if (const world::PlacedBuilding* head = map.building_with_corner(home_.x, home_.y)) {
        const std::optional<world::Tile> tile =
            tile_beside(map, home_.region, *head, merchants_, random_);
        m.region = home_.region;
        m.tile = tile ? *tile : world::Tile{head->x, head->y};
        m.x = m.tile.x + 0.5;
        m.y = m.tile.y + 0.5;
        m.inside.reset();
        if (!tile) m.inside = Stay{head->x, head->y, head->width, head->height, {}};
    }
    trade_events_.push_back({TradeEvent::Kind::Captured, index, "", route});
}

std::optional<CombatReport> GameSession::resolve_encounter(CombatChoice choice) {
    const std::optional<EncounterView> view = encounter();
    if (!view) return std::nullopt;
    if (choice == CombatChoice::Parley && !view->can_parley) return std::nullopt;
    if (choice == CombatChoice::Abandon && !view->can_abandon) return std::nullopt;

    Merchant& m = merchants_[static_cast<std::size_t>(view->merchant)];
    CombatReport report;
    report.merchant = m.name;
    report.bandits = view->group.type;
    report.ransom = ransom_for(m);

    switch (choice) {
    case CombatChoice::Fight:
        report.outcome = fight_encounter(report.coins) ? CombatOutcome::Won
                                                       : CombatOutcome::Lost;
        break;
    case CombatChoice::Parley:
        report.bribe = view->bribe;
        if (percent(random_, view->parley_odds)) {
            players_[human_].money -= report.bribe;
            report.outcome = CombatOutcome::Bribed;
        } else if (fight_encounter(report.coins)) {
            report.outcome = CombatOutcome::RefusedWon;
        } else {
            // They keep what was offered as well, but by now that is only the
            // share of the ransom: the cargo has already gone.
            report.bribe = combat::bribe({}, report.ransom,
                                         registry_->economy().parley_factor);
            players_[human_].money -= report.bribe;
            report.outcome = CombatOutcome::RefusedLost;
        }
        break;
    case CombatChoice::Flee:
    case CombatChoice::Abandon: {
        const bool abandon = choice == CombatChoice::Abandon;
        if (percent(random_, abandon ? view->abandon_odds : view->flee_odds)) {
            // What is left behind is gone before the bandits count their loot.
            if (abandon) {
                m.cargo.clear();
                m.guards.clear();
            }
            report.outcome = CombatOutcome::GotAway;
        } else {
            strengthen_bandits(view->signpost, cargo_of(m), report.ransom);
            capture(view->merchant);
            report.outcome = CombatOutcome::Caught;
        }
        break;
    }
    }
    encounters_.pop_front();
    return report;
}

}  // namespace opente::sim
