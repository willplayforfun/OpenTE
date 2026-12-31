#include "sim/game_session.h"

#include <algorithm>
#include <exception>
#include <iostream>
#include <random>

#include "data/building_id.h"
#include "sim/abilities.h"
#include "sim/construction.h"
#include "sim/session_view.h"
#include "sim/starting_buildings.h"
#include "sim/travel.h"
#include "world/pathway.h"
#include "world/placement.h"

namespace opente::sim {

std::unique_ptr<GameSession> GameSession::start(const data::DataRegistry& registry,
                                                const NewGameSettings& settings) {
    const auto it = registry.episodes().find(settings.episode_id);
    if (it == registry.episodes().end()) return nullptr;
    const data::Episode& episode = it->second;
    if (settings.family < 0 ||
        settings.family >= static_cast<int>(episode.players.size()))
        return nullptr;

    std::unique_ptr<GameSession> session(new GameSession);
    session->episode_id_ = settings.episode_id;
    session->preferences_ = settings.preferences;
    session->registry_ = &registry;
    session->seed_ = settings.seed ? settings.seed : std::random_device{}();
    session->random_.seed(session->seed_);
    try {
        session->world_ = world::World::load_episode(registry, settings.episode_id);
    } catch (const std::exception& e) {
        std::cerr << "GameSession: failed to load episode '" << settings.episode_id
                  << "': " << e.what() << '\n';
        return nullptr;
    }
    session->ticks_per_year_ = std::max(episode.ticks_per_year, 1);

    // Each family's colour is its record's place, except that the chosen family
    // takes the chosen colour and whoever had it gets the chosen family's.
    const int own_colour = settings.family + 1;
    for (int i = 0; i < static_cast<int>(episode.players.size()); ++i) {
        const data::EpisodePlayer& record = episode.players[static_cast<std::size_t>(i)];
        const bool chosen = i == settings.family;
        const Rival rival = i < static_cast<int>(settings.rivals.size())
                                ? settings.rivals[static_cast<std::size_t>(i)]
                                : Rival{};
        if (!chosen && (episode.no_ai || !rival.present)) continue;
        int colour = i + 1;
        if (chosen) colour = settings.colour;
        else if (colour == settings.colour) colour = own_colour;
        if (chosen) session->human_ = session->players_.size();
        session->players_.push_back({.family = record.family,
                                     .region = record.region,
                                     .colour = colour,
                                     .money = record.money,
                                     .number = i + 1,
                                     .kind = chosen && !settings.watched ? FamilyKind::Human
                                                                         : rival.kind,
                                     .difficulty = rival.difficulty});
    }
    session->find_homes();
    session->add_headquarters(registry);
    // The advances of the first day come before the buildings, which depend on
    // them.
    std::vector<int> families;
    for (const Player& player : session->players_) families.push_back(player.number);
    session->advances_ = Advances(registry, episode, std::move(families),
                                  session->human().number);
    session->welcome_advances();
    session->economy_ = Economy(registry, settings.episode_id);
    session->events_ = Events(registry, settings.episode_id);
    session->encounters_ = Encounters(registry, settings.episode_id);
    for (int i = 0; i < session->world_.region_count(); ++i) {
        session->market_names_.emplace_back(registry);
        populate(session->world_.region(i), registry, session->quotas(i),
                 session->technologies_, session->random_);
    }
    session->populated_ = true;
    return session;
}

void GameSession::add_headquarters(const data::DataRegistry& registry) {
    for (int i = 0; i < world_.region_count(); ++i) {
        world::Region& reg = world_.region(i);
        const std::string id = reg.culture_set() + ".head";
        const auto it = registry.buildings().find(id);
        if (it == registry.buildings().end()) continue;
        for (const world::MapRegion& map_region : reg.regions()) {
            const world::Headquarters& hq = map_region.headquarters;
            // A map names each headquarters' family by `play` record, 0 for
            // none. Only those of families in the game are there.
            const int owner = map_region.starting_player;
            if (!find_player(owner)) continue;
            world::PlacedBuilding placed = world::make_placed(
                id, it->second, static_cast<int>(hq.x), static_cast<int>(hq.y));
            placed.owner = owner;
            reg.add_building(std::move(placed));
        }
    }
}

const Player* GameSession::find_player(int number) const {
    for (const Player& player : players_)
        if (player.number == number) return &player;
    return nullptr;
}

int GameSession::colour_of(int owner) const {
    const Player* player = find_player(owner);
    return player ? player->colour : 0;
}

void GameSession::find_homes() {
    // A map's headquarters names its family by 1-based `play` record.
    for (Player& player : players_) {
        bool found = false;
        for (int i = 0; i < world_.region_count() && !found; ++i)
            for (const world::MapRegion& map_region : world_.region(i).regions())
                if (map_region.starting_player == player.number) {
                    player.home = {i, static_cast<int>(map_region.headquarters.x),
                                   static_cast<int>(map_region.headquarters.y)};
                    found = true;
                    break;
                }
    }
}

void GameSession::advance(double real_ms) {
    if (paused_ || clock_stopped()) return;
    animation_ms_ += real_ms;
    pending_ms_ += real_ms * speed_ / kNormalSpeed;
    // At most two ticks a frame, so a long frame slows the game down.
    for (int i = 0; i < 2 && !paused_ && !clock_stopped() && pending_ms_ >= kTickMs; ++i) {
        pending_ms_ -= kTickMs;
        step();
        run_controllers(std::nullopt);
    }
    pending_ms_ = std::min(pending_ms_, kTickMs);
    // Computer families keep to real time, so the game speed does not hurry them.
    if (!paused_ && !clock_stopped()) run_controllers(real_ms);

    // Merchants move on their own, quicker beat, under the same limit.
    walk_ms_ = std::min(walk_ms_ + real_ms * speed_ / kNormalSpeed, 2 * kTickMs);
    const TravelMap map = travel_map();
    while (!paused_ && !clock_stopped() && walk_ms_ >= kStepMs) {
        walk_ms_ -= kStepMs;
        for (std::size_t i = 0; i < merchants_.size(); ++i)
            if (!awaiting_answer(i)) travel_step(map, merchants_[i]);
    }
}

const Merchant* GameSession::find_merchant(int merchant) const {
    if (merchant < 0 || merchant >= static_cast<int>(merchants_.size())) return nullptr;
    return &merchants_[static_cast<std::size_t>(merchant)];
}

void GameSession::attach_controllers(const ControllerFactory& factory) {
    controllers_.clear();
    for (const Player& player : players_) {
        if (player.kind != FamilyKind::Modern && player.kind != FamilyKind::Classic) continue;
        const SessionView view(*this, *registry_, player.number);
        // Each has a generator of its own, so that a rival more or less does
        // not change what the game rolls.
        const std::uint32_t seed = seed_ * 2654435761u + static_cast<std::uint32_t>(player.number);
        std::unique_ptr<PlayerController> controller = factory(player, view, seed);
        if (!controller) continue;
        const auto memory = memories_.find(player.number);
        if (memory != memories_.end()) controller->load(memory->second);
        controllers_[player.number] = std::move(controller);
    }
    memories_.clear();
}

void GameSession::run_controllers(std::optional<double> real_ms) {
    for (auto& [family, controller] : controllers_) {
        const SessionView view(*this, *registry_, family);
        const Commands commands = [this, number = family](command::Action action) {
            return apply({number, std::move(action)});
        };
        if (real_ms)
            controller->think(view, *real_ms, commands);
        else
            controller->tick(view, commands);
    }
}

bool GameSession::awaiting_answer(std::size_t merchant) const {
    const Merchant& m = merchants_[merchant];
    return (m.owner != local() || !played()) &&
           (!m.offer.empty() || encounters_.holds(static_cast<int>(merchant)));
}

Merchant* GameSession::merchant_of(int family, int merchant) {
    Merchant* m = find_merchant(merchant);
    return m && m->owner == family ? m : nullptr;
}

Result GameSession::apply(const Command& command) {
    if (!find_player(command.family)) return {};
    return std::visit([&](const auto& action) { return run(command.family, action); },
                      command.action);
}

Result GameSession::run(int family, const command::MoveMerchant& c) {
    Merchant* m = merchant_of(family, c.merchant);
    if (!m || c.region < 0 || c.region >= world_.region_count() ||
        !world_.region(c.region).contains(c.x, c.y))
        return {};
    send_to(*m, c.region, {c.x, c.y});
    return {.outcome = Outcome::done()};
}

void GameSession::equip_merchant(int merchant, const std::string& transporter) {
    Merchant* m = find_merchant(merchant);
    if (!m) return;
    m->transporter = transporter;
    // It stops where it is, to plan again for what it now travels on.
    m->path.clear();
    m->next_point = 0;
    m->steps_left = 0;
    m->speed = 0;
}

std::vector<int> GameSession::quotas(int region_index) const {
    // The world's regions are the episode's, in order.
    return episode().regions[static_cast<std::size_t>(region_index)].quotas;
}

std::vector<int> GameSession::hire_candidates(int family) const {
    constexpr std::size_t kOnOffer = 3;
    const auto& roster = episode().merchants;
    std::vector<int> out;
    for (int i = 0; i < static_cast<int>(roster.size()) && out.size() < kOnOffer; ++i) {
        const bool hired = std::any_of(
            merchants_.begin(), merchants_.end(), [&](const Merchant& m) {
                return m.owner == family && m.roster_index == i;
            });
        if (!hired) out.push_back(i);
    }
    return out;
}

std::size_t GameSession::hired_count(int family) const {
    return static_cast<std::size_t>(
        std::count_if(merchants_.begin(), merchants_.end(),
                      [&](const Merchant& m) { return m.owner == family; }));
}

int GameSession::hire_price(int family) const {
    // The n-th hire costs what the n-th merchant of the list is priced at.
    const auto& roster = episode().merchants;
    const std::size_t hired = hired_count(family);
    return hired < roster.size() ? roster[hired].hire_cost : 0;
}

Result GameSession::run(int family, const command::Hire& c) {
    const int candidate = c.candidate;
    const auto failed = [](Hiring why) {
        return Result{.outcome = Outcome::ignored(), .hiring = why};
    };
    const std::vector<int> offered = hire_candidates(family);
    if (std::find(offered.begin(), offered.end(), candidate) == offered.end())
        return failed(Hiring::NotOnOffer);
    const int price = hire_price(family);
    Player& player = *find_player(family);
    if (price > player.money) return failed(Hiring::TooDear);

    const Home home = player.home;
    world::Region& map = world_.region(home.region);
    const world::PlacedBuilding* head = map.building_with_corner(home.x, home.y);
    if (!head || head->owner != family) return failed(Hiring::NoRoom);
    const std::optional<world::Tile> tile =
        tile_beside(map, home.region, *head, merchants_, random_);
    if (!tile) return failed(Hiring::NoRoom);

    const data::Merchant& record = episode().merchants[static_cast<std::size_t>(candidate)];
    Merchant merchant;
    merchant.name = record.name;
    merchant.owner = family;
    merchant.roster_index = candidate;
    merchant.learn(record.ability);
    merchant.region = home.region;
    // It starts inside the headquarters and walks out to the tile.
    merchant.x = head->x;
    merchant.y = head->y;
    merchant.tile = {head->x, head->y};
    merchant.inside = Stay{head->x, head->y, head->width, head->height, {}};
    send_to(merchant, home.region, *tile);
    merchant.transporter = starting_transporter();
    player.money -= price;
    merchants_.push_back(std::move(merchant));
    return {.outcome = Outcome::done(),
            .hiring = Hiring::Hired,
            .merchant = static_cast<int>(merchants_.size()) - 1};
}

std::string GameSession::starting_transporter() const {
    std::string found;
    int cheapest = 0;
    for (const auto& [id, type] : registry_->transporters()) {
        const data::TransporterEpisodeStats* stats = type.in_episode(episode_id_);
        if (!stats || stats->path_type != "none") continue;
        if (found.empty() || stats->cost < cheapest) {
            found = id;
            cheapest = stats->cost;
        }
    }
    return found;
}

Result GameSession::run(int family, const command::BuyAdvance& c) {
    Player& buyer = *find_player(family);
    if (advances_.standing(c.id, buyer.number) != Standing::ForSale) return {};
    const int price = advances_.price(c.id);
    if (price > buyer.money) return {.outcome = Outcome::refused("monu")};
    buyer.money -= price;
    if (Player* holder = find_player(advances_.buy(c.id, buyer.number))) holder->money += price;
    welcome_advances();
    return {.outcome = Outcome::done()};
}

Result GameSession::run(int family, const command::OfferAdvance& c) {
    if (advances_.standing(c.id, family) != Standing::Exclusive) return {};
    advances_.offer_licence(c.id, family);
    return {.outcome = Outcome::done()};
}

void GameSession::welcome_advances() {
    for (const std::string& id : advances_.take_arrivals()) {
        if (!technologies_.insert(id).second) continue;
        // Before the starting buildings are up, `populate` will see to them.
        if (!populated_) continue;
        const std::vector<std::string>& unlocked = registry_->technology(id).unlocks.buildings;
        if (unlocked.empty()) continue;
        for (int i = 0; i < world_.region_count(); ++i)
            unlock_sites(world_.region(i), *registry_, quotas(i), unlocked, random_);
    }
}

void GameSession::step() {
    ++tick_;
    advances_.tick(tick_);
    welcome_advances();
    MerchantTrade merchants = trade();
    economy_.tick(world_, technologies_, random_, tick_, &merchants, &events_);
    for (const auto& [family, coins] : economy_.take_payments())
        if (Player* player = find_player(family)) player->money += coins;
    for (const Sale& sale : economy_.take_sales())
        if (const Player* seller = find_player(sale.family))
            sales_.record(*registry_, episode_id_, seller->region, sale);
    // The new year's events start before the running ones are counted down, so
    // one started now has already had a tick of its time.
    if (tick_ % ticks_per_year_ == 0) {
        EventContext context = event_context();
        events_.new_year(context, year());
    }
    events_.tick();
    encounters_.recover(world_, events_, tick_);
    const TravelMap map = travel_map();
    const auto under_way = [](const Merchant& m) {
        return !m.crossing.empty() && m.crossing_ticks >= 0;
    };
    for (std::size_t i = 0; i < merchants_.size(); ++i) {
        if (awaiting_answer(i)) continue;
        Merchant& merchant = merchants_[i];
        merchants.follow_orders(merchant);
        const bool before = under_way(merchant);
        travel_tick(map, merchant);
        // Bandits never meet a Classic family's merchants.
        if (!before && under_way(merchant) && bandits_about() &&
            find_player(merchant.owner)->kind != FamilyKind::Classic)
            encounters_.set_out(encounter_context(merchant.owner), static_cast<int>(i),
                                random_);
    }
    // The last year is played in full.
    if (tick_ % ticks_per_year_ == 0 && year() - 1 == episode().end_year) {
        game_over_ = true;
        paused_ = true;
    }
}

Score GameSession::score_of(int family) const {
    std::vector<Contender> families;
    for (const Player& player : players_)
        families.push_back({player.number, player.region, player.money});
    const auto found =
        std::find_if(families.begin(), families.end(),
                     [&](const Contender& c) { return c.number == family; });
    if (found == families.end()) return {};
    return sim::score_of({*registry_, episode_id_, world_, economy_, merchants_, families,
                          sales_},
                         *found);
}

void GameSession::end_episode() {
    const long long years = episode().end_year - episode().start_year + 1;
    const long long last = years * ticks_per_year_ - 1;
    if (tick_ < last) tick_ = last;
    pending_ms_ = kTickMs;
    paused_ = false;
}

EventContext GameSession::event_context() {
    return {.world = world_,
            .economy = economy_,
            .technologies = technologies_,
            .random = random_,
            .preferences = preferences_,
            .ticks_per_year = ticks_per_year_,
            .bandits = bandits_about()};
}

bool GameSession::start_event(const std::string& type) {
    refresh_markets();
    EventContext context = event_context();
    return events_.start_anywhere(context, type);
}

MerchantTrade GameSession::trade() {
    return MerchantTrade({.map = travel_map(),
                          .economy = economy_,
                          .technologies = technologies_,
                          .merchants = merchants_,
                          .routes = [this](int family) -> const std::vector<Route>& {
                              return routes(family);
                          },
                          .money =
                              [this](int family, int coins) {
                                  if (Player* player = find_player(family))
                                      player->money += coins;
                              },
                          .events = trade_events_,
                          .knows =
                              [this](int family, const data::Transporter& type) {
                                  return knows_transporter(family, type);
                              },
                          .paid = [this](int merchant) { teach_if_due(merchant); },
                          .now = tick_});
}

// --- Bandit encounters ------------------------------------------------------------

bool GameSession::bandits_about() const {
    const auto& bandits = episode().bandits;
    return preferences_.combat && world_.region_count() > 1 &&
           std::any_of(bandits.begin(), bandits.end(), [&](const std::string& id) {
               return !registry_->bandit(id).amphibious;
           });
}

int GameSession::ransom(int family) const {
    // Capture costs half what the next hire would, or failing one, what the last
    // did.
    int ransom = hire_price(family) / 2;
    const auto& roster = episode().merchants;
    const std::size_t hired = hired_count(family);
    if (ransom == 0 && hired > 0 && hired <= roster.size())
        ransom = roster[hired - 1].hire_cost / 2;
    return ransom;
}

EncounterContext GameSession::encounter_context(int family) const {
    return {.map = travel_map(),
            .economy = economy_,
            .events = events_,
            .merchants = merchants_,
            .family = family,
            .money = money(family),
            .ransom = ransom(family)};
}

std::optional<EncounterView> GameSession::encounter(int family) const {
    if (!encounters_.pending()) return std::nullopt;
    return encounters_.current(encounter_context(family));
}

bool GameSession::force_encounter(int merchant) {
    const Merchant* m = find_merchant(merchant);
    return m && m->owner == local() &&
           encounters_.ambush(encounter_context(m->owner), merchant, random_);
}

Result GameSession::run(int family, const command::AnswerEncounter& c) {
    const std::optional<EncounterResult> result =
        encounters_.resolve(encounter_context(family), c.choice, random_);
    if (!result) return {};

    const CombatReport& report = result->report;
    Merchant& m = merchants_[static_cast<std::size_t>(result->merchant)];
    for (std::size_t i = result->guard_fell.size(); i-- > 0;)
        if (result->guard_fell[i])
            m.guards.erase(m.guards.begin() + static_cast<std::ptrdiff_t>(i));
    if (result->abandoned) {
        m.cargo.clear();
        m.guards.clear();
    }
    find_player(family)->money += report.coins - report.bribe;
    if (report.coins > 0) {
        m.earn(report.coins);
        teach_if_due(result->merchant);
    }
    if (result->captured) capture(result->merchant, report.ransom);
    return {.outcome = Outcome::done(), .report = report};
}

void GameSession::capture(int merchant, int ransom) {
    Merchant& m = merchants_[static_cast<std::size_t>(merchant)];
    const std::string route = m.route;

    trade().clear_orders(m);
    m.cargo.clear();
    m.guards.clear();
    Player& player = *find_player(m.owner);
    player.money -= ransom;
    m.transporter = starting_transporter();

    // Home, and standing beside the headquarters.
    const Home home = player.home;
    const world::Region& map = world_.region(home.region);
    if (const world::PlacedBuilding* head = map.building_with_corner(home.x, home.y)) {
        const std::optional<world::Tile> tile =
            tile_beside(map, home.region, *head, merchants_, random_);
        m.region = home.region;
        m.tile = tile ? *tile : world::Tile{head->x, head->y};
        m.x = m.tile.x + 0.5;
        m.y = m.tile.y + 0.5;
        m.inside.reset();
        if (!tile) m.inside = Stay{head->x, head->y, head->width, head->height, {}};
    }
    trade_events_.push_back(
        {.kind = TradeEvent::Kind::Captured, .merchant = merchant, .route = route});
}

// --- Abilities --------------------------------------------------------------------

void GameSession::teach_if_due(int merchant) {
    if (ability_due(merchants_[static_cast<std::size_t>(merchant)], episode()))
        teach_merchant(merchant);
}

bool GameSession::teach_merchant(int merchant) {
    Merchant& m = merchants_[static_cast<std::size_t>(merchant)];
    // Humans and Modern families choose between the two; the others take the
    // better one.
    const FamilyKind kind = find_player(m.owner)->kind;
    const bool picks = kind == FamilyKind::Human || kind == FamilyKind::Modern;
    const Teaching teaching = teach(m, *registry_, episode(), picks, random_);
    if (m.owner == local() && teaching.result == Teaching::Result::Learned)
        trade_events_.push_back({.kind = TradeEvent::Kind::Graduated,
                                 .merchant = merchant,
                                 .ability = teaching.ability});
    return teaching.result != Teaching::Result::Nothing;
}

std::optional<int> GameSession::graduating(int family) const {
    for (std::size_t i = 0; i < merchants_.size(); ++i)
        if (merchants_[i].owner == family && !merchants_[i].offer.empty())
            return static_cast<int>(i);
    return std::nullopt;
}

Result GameSession::run(int family, const command::ChooseAbility& c) {
    Merchant* m = merchant_of(family, c.merchant);
    if (!m || std::find(m->offer.begin(), m->offer.end(), c.ability) == m->offer.end())
        return {};
    m->learn(c.ability);
    m->offer.clear();
    return {.outcome = Outcome::done()};
}

bool GameSession::offer_ability(int merchant) {
    return find_merchant(merchant) && teach_merchant(merchant);
}

// --- Routes -----------------------------------------------------------------------

const std::vector<Route>& GameSession::routes(int family) const {
    static const std::vector<Route> none;
    const auto found = routes_.find(family);
    return found == routes_.end() ? none : found->second;
}

const char* GameSession::check_route(int family, const Route& route,
                                     const std::string& replacing) const {
    const std::vector<Route>& own = routes(family);
    if (route.name != replacing &&
        std::any_of(own.begin(), own.end(),
                    [&](const Route& r) { return r.name == route.name; }))
        return "nexi";
    if (route.name.empty()) return "nona";
    if (route.stops.size() < 2) return "rone";
    const Stop& first = route.stops.front();
    const Stop& last = route.stops.back();
    if (first.market && last.market && *first.market == *last.market) return "oide";
    for (std::size_t i = 0; i < route.stops.size(); ++i)
        if (!stop_valid(family, route, i)) return "invo";
    if (!markets_linked(travel_map(), economy_, *last.market, *first.market, last.transporter))
        return "noac";
    return nullptr;
}

Result GameSession::run(int family, const command::SaveRoute& c) {
    refresh_markets();
    // A route from outside the route editor may name no market at all.
    for (const Stop& stop : c.route.stops)
        if (stop.market && (stop.market->region < 0 ||
                            stop.market->region >= world_.region_count()))
            return {};
    if (const char* refusal = check_route(family, c.route, c.replacing))
        return {.outcome = Outcome::refused(refusal)};
    std::vector<Route>& own = routes_[family];
    for (Route& saved : own) {
        // Under a new name it is another route, and `replacing` stays as it was.
        if (saved.name != c.route.name) continue;
        saved = c.route;
        return {.outcome = Outcome::done()};
    }
    own.push_back(c.route);
    return {.outcome = Outcome::done()};
}

Result GameSession::run(int family, const command::DeleteRoute& c) {
    // Merchants on the route finish their lap and then stop.
    const auto removed = std::erase_if(routes_[family],
                                       [&](const Route& r) { return r.name == c.name; });
    return {.outcome = removed ? Outcome::done() : Outcome::ignored()};
}

Result GameSession::run(int family, const command::Embark& c) {
    Merchant* m = merchant_of(family, c.merchant);
    if (!m) return {};
    const std::vector<Route>& own = routes(family);
    const auto route = std::find_if(own.begin(), own.end(),
                                    [&](const Route& r) { return r.name == c.route; });
    if (route == own.end()) return {};
    const auto& goods = episode().commodities;
    for (const Stop& stop : route->stops) {
        const Market* market = economy_.market_hub(*stop.market);
        for (const auto& [id, count] : stop.cargo)
            if (!goods.count(id) || (market && !market->goods.count(id)))
                return {.outcome = Outcome::refused("invo")};
    }
    MerchantTrade orders = trade();
    const Market* here = market_of(economy_, *m);
    const bool staying =
        here && !route->stops.empty() && here->ref() == *route->stops.front().market;
    orders.clear_orders(*m, staying);
    m->route = c.route;
    orders.follow_orders(*m);
    return {.outcome = Outcome::done()};
}

Result GameSession::run(int family, const command::ClearOrders& c) {
    Merchant* m = merchant_of(family, c.merchant);
    if (!m) return {};
    trade().clear_orders(*m);
    return {.outcome = Outcome::done()};
}

Result GameSession::run(int family, const command::ResetEarnings& c) {
    Merchant* m = merchant_of(family, c.merchant);
    if (!m) return {};
    m->earnings = 0;
    return {.outcome = Outcome::done()};
}

Result GameSession::run(int family, const command::DropCargo& c) {
    Merchant* m = merchant_of(family, c.merchant);
    if (!m) return {};
    if (!c.on_offer) {
        if (m->cargo.count(c.good) == 0) return {};
        m->cargo.take(c.good);
        return {.outcome = Outcome::done()};
    }
    // The unit that would have sold last comes off the market's sale queue.
    const int number = -c.merchant - 1;
    for (Market& market : economy_.trading_markets()) {
        const auto found = market.goods.find(c.good);
        if (found == market.goods.end()) continue;
        auto& sellers = found->second.sellers;
        const auto mine = std::find_if(sellers.rbegin(), sellers.rend(),
                                       [&](const Offer& o) { return o.seller == number; });
        if (mine != sellers.rend()) {
            sellers.erase(std::next(mine).base());
            return {.outcome = Outcome::done()};
        }
    }
    return {};
}

std::vector<TradeEvent> GameSession::take_trade_events() {
    std::vector<TradeEvent> taken;
    taken.swap(trade_events_);
    return taken;
}

std::map<int, int> GameSession::merchants_in(const Market& market) const {
    std::map<int, int> present;
    for (const Merchant& merchant : merchants_) {
        if (market_of(economy_, merchant) != &market) continue;
        const Member* place = economy_.member_at(market.region, merchant.inside->x,
                                                 merchant.inside->y);
        if (place && data::building_tag(place->id) == "head") continue;
        ++present[merchant.owner];
    }
    return present;
}

std::string GameSession::market_name(const MarketRef& market) const {
    return sim::market_name(world_, *registry_, economy_, market);
}

int GameSession::capacity_of(const std::string& transporter) const {
    const auto* stats = registry_->transporter_stats(transporter, episode_id_);
    return stats ? stats->capacity : 0;
}

std::vector<MarketRef> GameSession::stop_markets(const Route& route, std::size_t stop) const {
    const Stop* before = stop > 0 ? &route.stops[stop - 1] : nullptr;
    const Stop* after = stop + 1 < route.stops.size() ? &route.stops[stop + 1] : nullptr;
    const std::string own = stop < route.stops.size() ? route.stops[stop].transporter : "";
    const TravelMap map = travel_map();
    std::vector<MarketRef> found;
    for (const Market& market : economy_.markets()) {
        const MarketRef here = market.ref();
        if (before && before->market &&
            (*before->market == here ||
             !markets_linked(map, economy_, *before->market, here, before->transporter)))
            continue;
        if (after && after->market &&
            (*after->market == here ||
             (!own.empty() &&
              !markets_linked(map, economy_, here, *after->market, own))))
            continue;
        found.push_back(here);
    }
    return found;
}

bool GameSession::knows_transporter(int family, const data::Transporter& type) const {
    const data::TransporterEpisodeStats* stats = type.in_episode(episode_id_);
    if (!stats) return false;
    if (stats->tech.empty()) return true;
    const std::string tech = episode_id_ + "." + stats->tech;
    return technologies_.count(tech) && usable(advances_.standing(tech, family));
}

bool GameSession::water_in_radius(const MarketRef& market, bool canals) const {
    const world::Region& region = world_.region(market.region);
    const world::PlacedBuilding* hub = region.building_with_corner(market.x, market.y);
    if (!hub) return false;
    const std::vector<world::Tile> tiles = world::radius_tiles(*hub);
    return std::any_of(tiles.begin(), tiles.end(), [&](world::Tile tile) {
        return region.contains(tile.x, tile.y) &&
               (region.is_water(tile.x, tile.y) ||
                (canals && region.connectivity_at(tile.x, tile.y).canal));
    });
}

std::vector<std::string> GameSession::depotless_transporters(int family, const Route& route,
                                                             std::size_t stop) const {
    std::vector<std::string> found;
    if (stop >= route.stops.size() || !route.stops[stop].market) return found;
    const MarketRef& here = *route.stops[stop].market;
    const Market* market = economy_.market_hub(here);
    if (!market) return found;
    for (const auto& [id, type] : registry_->transporters()) {
        if (!knows_transporter(family, type) ||
            has_depot(*registry_, episode_id_, *market, id))
            continue;
        // A boat is only worth listing where there is water to put it on.
        const std::string& path = type.by_episode.at(episode_id_).path_type;
        if ((path == "cana" || path == "deep") && !water_in_radius(here, path == "cana"))
            continue;
        found.push_back(id);
    }
    return found;
}

std::vector<std::string> GameSession::stop_transporters(int family, const Route& route,
                                                        std::size_t stop) const {
    std::vector<std::string> found;
    if (stop >= route.stops.size() || !route.stops[stop].market) return found;
    const MarketRef& here = *route.stops[stop].market;
    const Market* market = economy_.market_hub(here);
    if (!market) return found;
    const Stop* after = stop + 1 < route.stops.size() ? &route.stops[stop + 1] : nullptr;
    const TravelMap map = travel_map();
    for (const auto& [id, type] : registry_->transporters()) {
        if (!knows_transporter(family, type)) continue;
        if (has_depot(*registry_, episode_id_, *market, id) &&
            (!after || !after->market ||
             markets_linked(map, economy_, here, *after->market, id)))
            found.push_back(id);
    }
    const auto cheaper = [&](const std::string& a, const std::string& b) {
        const auto cost = [&](const std::string& id) {
            return registry_->transporter(id).by_episode.at(episode_id_).cost;
        };
        return cost(a) < cost(b);
    };
    std::stable_sort(found.begin(), found.end(), cheaper);
    return found;
}

bool GameSession::stop_valid(int family, const Route& route, std::size_t stop) const {
    const Stop& s = route.stops[stop];
    if (!s.market) return false;
    const std::vector<std::string> usable = stop_transporters(family, route, stop);
    if (std::find(usable.begin(), usable.end(), s.transporter) == usable.end())
        return false;
    int carried = 0;
    for (const auto& [id, count] : s.cargo) carried += count;
    return carried <= capacity_of(s.transporter);
}

void GameSession::refresh_markets() { economy_.sync(world_, technologies_, tick_); }

int GameSession::year_of(long long tick) const {
    return episode().start_year + static_cast<int>(tick / ticks_per_year_);
}

bool GameSession::can_build(int family, const std::string& building) const {
    for (const std::string& id : technologies_) {
        if (!usable(advances_.standing(id, family))) continue;
        const std::vector<std::string>& unlocked =
            registry_->technology(id).unlocks.buildings;
        if (std::find(unlocked.begin(), unlocked.end(), building) != unlocked.end())
            return true;
    }
    return false;
}

bool GameSession::can_lay(const std::string& path_type) const {
    for (const std::string& id : advances_.ids()) {
        const std::vector<std::string>& paths = registry_->technology(id).unlocks.pathways;
        if (advances_.held_by_anyone(id) &&
            std::find(paths.begin(), paths.end(), path_type) != paths.end())
            return true;
    }
    return false;
}

std::optional<Upgrade> GameSession::upgrade_for(int family, int region, int x, int y) const {
    const world::PlacedBuilding* market = world_.region(region).building_with_corner(x, y);
    if (!market || market->radius == 0) return std::nullopt;
    const std::string tier = data::building_tag(market->id);
    const std::string next = tier == "trad"   ? "mark"
                             : tier == "mark" ? "baza"
                             : tier == "baza" ? "empo"
                                              : "";
    const auto now = registry_->buildings().find(market->id);
    const auto then =
        registry_->buildings().find(data::building_culture(market->id) + "." + next);
    if (next.empty() || now == registry_->buildings().end() ||
        then == registry_->buildings().end() || !can_build(family, next))
        return std::nullopt;
    return Upgrade{next, then->first, then->second.build_cost - now->second.build_cost};
}

Result GameSession::run(int family, const command::Build& c) {
    if (c.region < 0 || c.region >= world_.region_count()) return {};
    const world::Region& map = world_.region(c.region);
    const auto type = registry_->buildings().find(c.building);
    // A family builds in the region's own style, and only what its advances
    // bring it. Dwellings appear by themselves.
    if (type == registry_->buildings().end() ||
        type->second.culture_set != map.culture_set() || type->second.category == "dwel" ||
        !can_build(family, data::building_tag(c.building)))
        return {};
    if (const char* why = world::check_placement(map, registry_->buildings(), type->second,
                                                 c.x, c.y, money(family)))
        return {.outcome = Outcome::refused(why)};
    if (!build(*this, *registry_, c.region, c.building, c.x, c.y, family)) return {};
    return {.outcome = Outcome::done()};
}

Result GameSession::run(int family, const command::LayPath& c) {
    if (c.region < 0 || c.region >= world_.region_count() || !can_lay(c.path_type) ||
        c.points.empty())
        return {};
    const world::Region& map = world_.region(c.region);
    const auto row = episode().path_prices.find(c.path_type);
    world::PathwayPlan plan(
        map, c.path_type, row == episode().path_prices.end() ? data::PathPrices{} : row->second,
        world::path_blockers(map, registry_->buildings(), c.path_type));
    for (const world::Tile point : c.points)
        if (!map.contains(point.x, point.y) || !plan.add_point(point.x, point.y)) return {};
    if (!lay_path(*this, *registry_, c.region, plan, family))
        return {.outcome = Outcome::refused("path")};
    return {.outcome = Outcome::done()};
}

Result GameSession::run(int family, const command::UpgradeMarket& c) {
    if (c.region < 0 || c.region >= world_.region_count()) return {};
    const auto [region, x, y] = c;
    const std::optional<Upgrade> upgrade = upgrade_for(family, region, x, y);
    if (!upgrade) return {};
    if (upgrade->price > money(family)) return {.outcome = Outcome::refused("monu")};

    world::Region& map = world_.region(region);
    const world::PlacedBuilding& old = *map.building_with_corner(x, y);
    world::PlacedBuilding next =
        world::make_placed(upgrade->building, registry_->building(upgrade->building), x, y);
    next.owner = old.owner;
    next.rotation = old.rotation;
    next.name = old.name;
    for (const world::PlacedBuilding& other : map.buildings())
        if (&other != &old && other.radius != 0 && world::markets_within_reach(next, other))
            return {.outcome = Outcome::refused("mkts")};
    refresh_markets();
    map.remove_building(x, y);
    map.add_building(std::move(next));
    economy_.retier(world_, region, x, y, upgrade->building);
    find_player(family)->money -= upgrade->price;
    return {.outcome = Outcome::done()};
}

const world::PlacedBuilding* GameSession::workshop_at(int region, int x, int y) const {
    const world::PlacedBuilding* b = world_.region(region).building_with_corner(x, y);
    if (!b) return nullptr;
    const auto type = registry_->buildings().find(b->id);
    return type != registry_->buildings().end() && type->second.type == "bpro" ? b : nullptr;
}

std::vector<DemandRow> GameSession::demand_rows(
    int region, const world::PlacedBuilding& building) const {
    return economy_.demand_rows(region, building, technologies_, &events_);
}

std::vector<std::string> GameSession::allowed_guards(const std::string& building) const {
    return economy_.allowed_guards(building, technologies_);
}

Member GameSession::workings(int region, const world::PlacedBuilding& building) const {
    return economy_.workings(region, building, technologies_);
}

Result GameSession::run(int family, const command::SetLine& c) {
    if (c.region < 0 || c.region >= world_.region_count()) return {};
    const world::PlacedBuilding* shop = workshop_at(c.region, c.x, c.y);
    if (!shop || shop->owner != family) return {};
    refresh_markets();
    if (!economy_.set_line(c.region, *shop, technologies_, c.commodity, c.mode))
        return {.outcome = Outcome::refused("marr")};
    return {.outcome = Outcome::done()};
}

int GameSession::purchase_price(const std::string& building) const {
    return registry_->building(building).build_cost / 2;
}

Result GameSession::run(int family, const command::BuyWorkshop& c) {
    if (c.region < 0 || c.region >= world_.region_count()) return {};
    const world::PlacedBuilding* shop = workshop_at(c.region, c.x, c.y);
    if (!shop || shop->owner != 0) return {};
    const int price = purchase_price(shop->id);
    if (price > money(family)) return {.outcome = Outcome::refused("monb")};
    refresh_markets();
    world_.region(c.region).set_owner(c.x, c.y, family);
    economy_.set_owner(c.region, c.x, c.y, family);
    find_player(family)->money -= price;
    return {.outcome = Outcome::done()};
}

void GameSession::set_speed(int code) {
    if (code == 0) {
        paused_ = !paused_;
        return;
    }
    speed_ = code;
    paused_ = false;
}

}  // namespace opente::sim
