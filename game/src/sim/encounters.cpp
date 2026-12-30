#include "sim/encounters.h"

#include <algorithm>
#include <utility>

#include "sim/abilities.h"

namespace opente::sim {

namespace {

combat::Fighter fighter(const std::string& type, const data::CombatStats& stats) {
    combat::Fighter f;
    f.type = type;
    f.attack = stats.attack;
    f.defense = stats.defense;
    f.range = stats.range;
    f.speed = stats.speed;
    return f;
}

/// Whether a signpost takes boats.
bool at_sea(const TravelMap& map, const std::string& signpost) {
    const auto sign = map.world.find_signpost(signpost);
    if (!sign) return false;
    const std::string category = signpost_category(map, *sign->point);
    return world::accepts(category, world::Network::Canal) ||
           world::accepts(category, world::Network::Deep);
}

/// How fast a merchant's transporter goes on the best way it could be on.
int top_speed(const TravelMap& map, const Merchant& merchant) {
    const auto* stats = map.registry.transporter_stats(merchant.transporter, map.episode);
    if (!stats) return 0;
    const data::TransporterSpeed& s = stats->speed;
    return std::max({0, s.trai, s.road, s.rail, s.cana, s.deep});
}

std::vector<combat::Cargo> cargo_of(const EncounterContext& context, const Merchant& merchant) {
    std::vector<combat::Cargo> cargo;
    for (const auto& [id, quantity] : merchant.cargo.counts()) {
        const data::Commodity& good = context.map.registry.commodity(id);
        const float average = static_cast<float>(context.economy.mean_price(id));
        cargo.push_back({quantity, good.base_price, average, good.military, good.food});
    }
    return cargo;
}

const Merchant& merchant_of(const EncounterContext& context, const PendingEncounter& encounter) {
    return context.merchants[static_cast<std::size_t>(encounter.merchant)];
}

}  // namespace

Encounters::Encounters(const data::DataRegistry& registry, const std::string& episode_id)
    : registry_(&registry), episode_(&registry.episode(episode_id)) {
    for (const auto& [id, sign] : episode_->signs) force_[id] = sign.force;
}

void Encounters::recover(const world::World& world, const Events& events, long long now) {
    if (now % (registry_->economy().bandit_recovery_ticks + 1) != 0) return;
    for (auto& [id, force] : force_) {
        const auto sign = world.find_signpost(id);
        const int usual = events.bandit_force(sign ? sign->region : -1, id);
        force += force < usual ? 1 : force > usual ? -1 : 0;
    }
}

// --- Meeting them -----------------------------------------------------------------

void Encounters::set_out(const EncounterContext& context, int merchant, Random& random) {
    const Merchant& m = context.merchants[static_cast<std::size_t>(merchant)];
    const auto force = force_.find(m.crossing);
    if (force == force_.end() || force->second <= 0) return;
    if (random.percent(context.events.bandit_presence(m.region, m.crossing)))
        raise_party(context, merchant, m.crossing, random);
}

bool Encounters::ambush(const EncounterContext& context, int merchant, Random& random) {
    // At the signpost it is leaving by, else any of its region's with bandits.
    const Merchant& m = context.merchants[static_cast<std::size_t>(merchant)];
    if (!m.crossing.empty() && raise_party(context, merchant, m.crossing, random)) return true;
    for (const world::SpecialPoint& point : context.map.world.region(m.region).special_points())
        if (raise_party(context, merchant, point.id, random)) return true;
    return false;
}

bool Encounters::raise_party(const EncounterContext& context, int merchant,
                             const std::string& signpost, Random& random) {
    const auto force = force_.find(signpost);
    if (force == force_.end()) return false;
    const bool sea = at_sea(context.map, signpost);
    std::vector<combat::BanditKind> kinds;
    for (const std::string& id : episode_->bandits) {
        const data::Bandit& type = registry_->bandit(id);
        if (type.amphibious == sea) kinds.push_back({id, type.force});
    }
    std::vector<std::string> party = combat::muster_bandits(force->second, kinds, random);
    if (party.empty()) return false;
    pending_.push_back({merchant, signpost, std::move(party)});
    return true;
}

// --- The two parties --------------------------------------------------------------

std::vector<combat::Fighter> Encounters::guard_party(const Merchant& merchant) const {
    const float lead =
        static_cast<float>(ability_bonus(*registry_, merchant, kLeadership)) / 100.0f;
    std::vector<combat::Fighter> party;
    for (const std::string& id : merchant.guards) {
        combat::Fighter f = fighter(id, registry_->guard(id).combat);
        f.attack = static_cast<int>(f.attack * (1.0 + lead));
        f.defense = static_cast<int>(f.defense * (1.0 + lead));
        party.push_back(f);
    }
    return party;
}

std::vector<combat::Fighter> Encounters::bandit_party(
    const std::vector<std::string>& types) const {
    std::vector<combat::Fighter> party;
    for (const std::string& id : types) party.push_back(fighter(id, registry_->bandit(id)));
    return party;
}

// --- The player's answer ----------------------------------------------------------

int Encounters::ransom_of(const EncounterContext& context, const Merchant& merchant) const {
    return merchant.has_ability(kPersuasion) ? 0 : context.ransom;
}

bool Encounters::holds(int merchant) const {
    return std::any_of(pending_.begin(), pending_.end(), [&](const PendingEncounter& e) {
        return e.merchant == merchant;
    });
}

std::deque<PendingEncounter>::const_iterator Encounters::first_of(
    const EncounterContext& context) const {
    return std::find_if(pending_.begin(), pending_.end(), [&](const PendingEncounter& e) {
        return merchant_of(context, e).owner == context.family;
    });
}

std::optional<EncounterView> Encounters::current(const EncounterContext& context) const {
    const auto first = first_of(context);
    if (first == pending_.end()) return std::nullopt;
    const PendingEncounter& pending = *first;
    const Merchant& m = merchant_of(context, pending);
    const world::World& world = context.map.world;

    EncounterView view;
    view.merchant = pending.merchant;
    view.signpost = pending.signpost;
    view.bandits = pending.bandits;
    const data::Signpost& sign = episode_->signs.at(pending.signpost);
    view.signpost_name = sign.name;
    if (const auto here = world.find_signpost(pending.signpost))
        view.from_region = world.region(here->region).name();
    if (const auto there = world.find_signpost(sign.mate))
        view.to_region = world.region(there->region).name();

    const auto bonus = [&](int ability) { return ability_bonus(*registry_, m, ability); };
    const std::vector<combat::Fighter> bandits = bandit_party(pending.bandits);
    const std::vector<combat::Cargo> cargo = cargo_of(context, m);
    const int ransom = ransom_of(context, m);
    const int speed = top_speed(context.map, m);
    view.group = combat::group_of(bandits);
    view.bribe = combat::bribe(cargo, ransom, registry_->economy().parley_factor);
    view.fight_odds = combat::fight_odds(guard_party(m), bandits);
    view.parley_odds = combat::parley_odds(view.fight_odds, view.bribe, ransom, cargo,
                                           bonus(kMilitaryKickbacks), bonus(kFamineRelief));
    view.flee_odds = combat::flee_odds(speed, bandits, bonus(kEscapeArtist));
    view.abandon_odds = combat::abandon_odds(speed, bandits, bonus(kEscapeArtist));
    view.can_parley = view.bribe <= context.money;
    view.can_abandon = !m.cargo.empty() && !at_sea(context.map, pending.signpost);
    return view;
}

void Encounters::enrich(const EncounterContext& context, const std::string& signpost,
                        const Merchant& merchant, int ransom) {
    const data::EconomyConfig& config = registry_->economy();
    int& force = force_[signpost];
    force = std::max(0, force + combat::loot_strength(cargo_of(context, merchant), ransom,
                                                      config.bandit_loot_kept,
                                                      config.bandit_force_value));
}

bool Encounters::fight(const EncounterContext& context, const PendingEncounter& encounter,
                       Random& random, EncounterResult& result) {
    const Merchant& m = merchant_of(context, encounter);
    const combat::FightResult fought =
        combat::fight(guard_party(m), bandit_party(encounter.bandits), random);
    result.guard_fell = fought.guard_fell;

    int& force = force_[encounter.signpost];
    force = std::max(0, force - fought.bandits_killed);
    if (fought.won) {
        result.report.coins =
            combat::winnings(static_cast<int>(encounter.bandits.size()), force, random);
    } else {
        enrich(context, encounter.signpost, m, result.report.ransom);
        result.captured = true;
    }
    return fought.won;
}

std::optional<EncounterResult> Encounters::resolve(const EncounterContext& context,
                                                   CombatChoice choice, Random& random) {
    const std::optional<EncounterView> view = current(context);
    if (!view) return std::nullopt;
    if (choice == CombatChoice::Parley && !view->can_parley) return std::nullopt;
    if (choice == CombatChoice::Abandon && !view->can_abandon) return std::nullopt;

    const auto first = first_of(context);
    const PendingEncounter encounter = *first;
    pending_.erase(first);
    const Merchant& m = merchant_of(context, encounter);
    EncounterResult result;
    result.merchant = encounter.merchant;
    CombatReport& report = result.report;
    report.merchant = m.name;
    report.bandits = view->group.type;
    report.ransom = ransom_of(context, m);

    switch (choice) {
    case CombatChoice::Fight:
        report.outcome =
            fight(context, encounter, random, result) ? CombatOutcome::Won : CombatOutcome::Lost;
        break;
    case CombatChoice::Parley:
        if (random.percent(view->parley_odds)) {
            report.bribe = view->bribe;
            report.outcome = CombatOutcome::Bribed;
        } else if (fight(context, encounter, random, result)) {
            report.outcome = CombatOutcome::RefusedWon;
        } else {
            // They keep what was offered as well, but by now that is only the
            // share of the ransom: the cargo has already gone.
            report.bribe =
                combat::bribe({}, report.ransom, registry_->economy().parley_factor);
            report.outcome = CombatOutcome::RefusedLost;
        }
        break;
    case CombatChoice::Flee:
    case CombatChoice::Abandon: {
        const bool abandon = choice == CombatChoice::Abandon;
        if (random.percent(abandon ? view->abandon_odds : view->flee_odds)) {
            result.abandoned = abandon;
            report.outcome = CombatOutcome::GotAway;
        } else {
            enrich(context, encounter.signpost, m, report.ransom);
            result.captured = true;
            report.outcome = CombatOutcome::Caught;
        }
        break;
    }
    }
    return result;
}

// --- What a signpost says ---------------------------------------------------------

BanditOutlook Encounters::outlook(const Events& events, int region,
                                  const std::string& signpost) const {
    int total = 0;
    for (const std::string& id : episode_->bandits) total += registry_->bandit(id).force;
    const int mean =
        episode_->bandits.empty() ? 0 : total / static_cast<int>(episode_->bandits.size());
    // The presence shown is the episode's own figure, whatever events do to it.
    const int force = events.bandit_force(region, signpost);
    const int presence = force < 1 ? 0 : episode_->signs.at(signpost).peril;
    return {combat::presence_word(presence), combat::force_word(force, mean)};
}

}  // namespace opente::sim
