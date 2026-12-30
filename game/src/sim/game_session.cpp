#include "sim/game_session.h"

#include <algorithm>
#include <exception>
#include <iostream>
#include <random>

#include "data/building_id.h"
#include "sim/abilities.h"
#include "sim/starting_buildings.h"
#include "sim/travel.h"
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
    session->random_.seed(settings.seed ? settings.seed : std::random_device{}());
    try {
        session->world_ = world::World::load_episode(registry, settings.episode_id);
    } catch (const std::exception& e) {
        std::cerr << "GameSession: failed to load episode '" << settings.episode_id
                  << "': " << e.what() << '\n';
        return nullptr;
    }
    session->find_home(settings.family);
    session->ticks_per_year_ = std::max(episode.ticks_per_year, 1);

    // Each family's colour is its record's place, except that the chosen family
    // takes the chosen colour and whoever had it gets the chosen family's.
    const int own_colour = settings.family + 1;
    for (int i = 0; i < static_cast<int>(episode.players.size()); ++i) {
        const data::EpisodePlayer& record = episode.players[static_cast<std::size_t>(i)];
        const bool chosen = i == settings.family;
        if (!chosen && episode.no_ai) continue;
        int colour = i + 1;
        if (chosen) colour = settings.colour;
        else if (colour == settings.colour) colour = own_colour;
        if (chosen) session->human_ = session->players_.size();
        session->players_.push_back({record.family, record.region, colour, record.money, i + 1});
    }
    session->add_headquarters(registry);
    // The advances of the first day come before the buildings, which depend on
    // them.
    std::vector<int> families;
    for (const Player& player : session->players_) families.push_back(player.number);
    session->advances_ = Advances(registry, episode, std::move(families),
                                  session->human().number);
    session->welcome_advances();
    session->economy_ = Economy(registry, settings.episode_id);
    session->economy_.set_player(session->human().number);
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

void GameSession::find_home(int family) {
    // A map's headquarters names its family by 1-based `play` record.
    for (int i = 0; i < world_.region_count(); ++i)
        for (const world::MapRegion& map_region : world_.region(i).regions())
            if (map_region.starting_player == family + 1) {
                home_ = {i, static_cast<int>(map_region.headquarters.x),
                         static_cast<int>(map_region.headquarters.y)};
                return;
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
    }
    pending_ms_ = std::min(pending_ms_, kTickMs);

    // Merchants move on their own, quicker beat, under the same limit.
    walk_ms_ = std::min(walk_ms_ + real_ms * speed_ / kNormalSpeed, 2 * kTickMs);
    const TravelMap map = travel_map();
    while (!paused_ && !clock_stopped() && walk_ms_ >= kStepMs) {
        walk_ms_ -= kStepMs;
        for (Merchant& merchant : merchants_) travel_step(map, merchant);
    }
}

const Merchant* GameSession::find_merchant(int merchant) const {
    if (merchant < 0 || merchant >= static_cast<int>(merchants_.size())) return nullptr;
    return &merchants_[static_cast<std::size_t>(merchant)];
}

void GameSession::send_merchant(int merchant, int region, int x, int y) {
    if (Merchant* m = find_merchant(merchant)) send_to(*m, region, {x, y});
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

std::vector<int> GameSession::hire_candidates() const {
    constexpr std::size_t kOnOffer = 3;
    const auto& roster = episode().merchants;
    std::vector<int> out;
    for (int i = 0; i < static_cast<int>(roster.size()) && out.size() < kOnOffer; ++i) {
        const bool hired = std::any_of(
            merchants_.begin(), merchants_.end(), [&](const Merchant& m) {
                return m.owner == human().number && m.roster_index == i;
            });
        if (!hired) out.push_back(i);
    }
    return out;
}

std::size_t GameSession::hired_count() const {
    return static_cast<std::size_t>(
        std::count_if(merchants_.begin(), merchants_.end(),
                      [&](const Merchant& m) { return m.owner == human().number; }));
}

int GameSession::hire_price() const {
    // The n-th hire costs what the n-th merchant of the list is priced at.
    const auto& roster = episode().merchants;
    const std::size_t hired = hired_count();
    return hired < roster.size() ? roster[hired].hire_cost : 0;
}

Hiring GameSession::hire_merchant(int candidate) {
    const std::vector<int> offered = hire_candidates();
    if (std::find(offered.begin(), offered.end(), candidate) == offered.end())
        return Hiring::NotOnOffer;
    const int price = hire_price();
    if (price > money()) return Hiring::TooDear;

    world::Region& map = world_.region(home_.region);
    const world::PlacedBuilding* head = map.building_with_corner(home_.x, home_.y);
    if (!head || head->owner != human().number) return Hiring::NoRoom;
    const std::optional<world::Tile> tile =
        tile_beside(map, home_.region, *head, merchants_, random_);
    if (!tile) return Hiring::NoRoom;

    const data::Merchant& record = episode().merchants[static_cast<std::size_t>(candidate)];
    Merchant merchant;
    merchant.name = record.name;
    merchant.owner = human().number;
    merchant.roster_index = candidate;
    merchant.learn(record.ability);
    merchant.region = home_.region;
    // It starts inside the headquarters and walks out to the tile.
    merchant.x = head->x;
    merchant.y = head->y;
    merchant.tile = {head->x, head->y};
    merchant.inside = Stay{head->x, head->y, head->width, head->height, {}};
    send_to(merchant, home_.region, *tile);
    merchant.transporter = starting_transporter();
    players_[human_].money -= price;
    merchants_.push_back(std::move(merchant));
    return Hiring::Hired;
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

bool GameSession::buy_advance(const std::string& id) {
    Player& buyer = players_[human_];
    if (advances_.standing(id, buyer.number) != Standing::ForSale) return false;
    const int price = advances_.price(id);
    if (price > buyer.money) return false;
    buyer.money -= price;
    if (Player* holder = find_player(advances_.buy(id, buyer.number))) holder->money += price;
    welcome_advances();
    return true;
}

void GameSession::offer_advance(const std::string& id) {
    advances_.offer_licence(id, human().number);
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
        Merchant& merchant = merchants_[i];
        merchants.follow_orders(merchant);
        const bool before = under_way(merchant);
        travel_tick(map, merchant);
        // Only the player's merchants meet bandits.
        if (!before && under_way(merchant) && merchant.owner == human().number &&
            bandits_about())
            encounters_.set_out(encounter_context(), static_cast<int>(i), random_);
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
                          .routes = routes_,
                          .money =
                              [this](int family, int coins) {
                                  if (Player* player = find_player(family))
                                      player->money += coins;
                              },
                          .events = trade_events_,
                          .knows =
                              [this](const data::Transporter& type) {
                                  return knows_transporter(type);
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

EncounterContext GameSession::encounter_context() const {
    // Capture costs half what the next hire would, or failing one, what the last
    // did.
    int ransom = hire_price() / 2;
    const auto& roster = episode().merchants;
    const std::size_t hired = hired_count();
    if (ransom == 0 && hired > 0 && hired <= roster.size())
        ransom = roster[hired - 1].hire_cost / 2;
    return {.map = travel_map(),
            .economy = economy_,
            .events = events_,
            .merchants = merchants_,
            .money = money(),
            .ransom = ransom};
}

std::optional<EncounterView> GameSession::encounter() const {
    return encounters_.current(encounter_context());
}

bool GameSession::force_encounter(int merchant) {
    const Merchant* m = find_merchant(merchant);
    return m && m->owner == human().number &&
           encounters_.ambush(encounter_context(), merchant, random_);
}

std::optional<CombatReport> GameSession::resolve_encounter(CombatChoice choice) {
    const std::optional<EncounterResult> result =
        encounters_.resolve(encounter_context(), choice, random_);
    if (!result) return std::nullopt;

    const CombatReport& report = result->report;
    Merchant& m = merchants_[static_cast<std::size_t>(result->merchant)];
    for (std::size_t i = result->guard_fell.size(); i-- > 0;)
        if (result->guard_fell[i])
            m.guards.erase(m.guards.begin() + static_cast<std::ptrdiff_t>(i));
    if (result->abandoned) {
        m.cargo.clear();
        m.guards.clear();
    }
    players_[human_].money += report.coins - report.bribe;
    if (report.coins > 0) {
        m.earn(report.coins);
        teach_if_due(result->merchant);
    }
    if (result->captured) capture(result->merchant, report.ransom);
    return report;
}

void GameSession::capture(int merchant, int ransom) {
    Merchant& m = merchants_[static_cast<std::size_t>(merchant)];
    const std::string route = m.route;

    trade().clear_orders(m);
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
    const bool players = m.owner == human().number;
    const Teaching teaching = teach(m, *registry_, episode(), players, random_);
    if (players && teaching.result == Teaching::Result::Learned)
        trade_events_.push_back({.kind = TradeEvent::Kind::Graduated,
                                 .merchant = merchant,
                                 .ability = teaching.ability});
    return teaching.result != Teaching::Result::Nothing;
}

std::optional<int> GameSession::graduating() const {
    for (std::size_t i = 0; i < merchants_.size(); ++i)
        if (!merchants_[i].offer.empty()) return static_cast<int>(i);
    return std::nullopt;
}

void GameSession::choose_ability(int merchant, int ability) {
    Merchant* m = find_merchant(merchant);
    if (!m || std::find(m->offer.begin(), m->offer.end(), ability) == m->offer.end()) return;
    m->learn(ability);
    m->offer.clear();
}

bool GameSession::offer_ability(int merchant) {
    return find_merchant(merchant) && teach_merchant(merchant);
}

// --- Routes -----------------------------------------------------------------------

const char* GameSession::check_route(const Route& route, const std::string& replacing) const {
    if (route.name != replacing &&
        std::any_of(routes_.begin(), routes_.end(),
                    [&](const Route& r) { return r.name == route.name; }))
        return "nexi";
    if (route.name.empty()) return "nona";
    if (route.stops.size() < 2) return "rone";
    const Stop& first = route.stops.front();
    const Stop& last = route.stops.back();
    if (first.market && last.market && *first.market == *last.market) return "oide";
    for (std::size_t i = 0; i < route.stops.size(); ++i)
        if (!stop_valid(route, i)) return "invo";
    if (!markets_linked(travel_map(), economy_, *last.market, *first.market, last.transporter))
        return "noac";
    return nullptr;
}

const char* GameSession::save_route(Route route, const std::string& replacing) {
    refresh_markets();
    if (const char* refusal = check_route(route, replacing)) return refusal;
    for (Route& saved : routes_) {
        // Under a new name it is another route, and `replacing` stays as it was.
        if (saved.name != route.name) continue;
        saved = std::move(route);
        return nullptr;
    }
    routes_.push_back(std::move(route));
    return nullptr;
}

void GameSession::delete_route(const std::string& name) {
    routes_.erase(std::remove_if(routes_.begin(), routes_.end(),
                                 [&](const Route& r) { return r.name == name; }),
                  routes_.end());
}

bool GameSession::embark(int merchant, const std::string& name) {
    Merchant* m = find_merchant(merchant);
    if (!m) return false;
    const auto route = std::find_if(routes_.begin(), routes_.end(),
                                    [&](const Route& r) { return r.name == name; });
    if (route == routes_.end()) return false;
    const auto& goods = episode().commodities;
    for (const Stop& stop : route->stops) {
        const Market* market = economy_.market_hub(*stop.market);
        for (const auto& [id, count] : stop.cargo)
            if (!goods.count(id) || (market && !market->goods.count(id))) return false;
    }
    MerchantTrade orders = trade();
    const Market* here = market_of(economy_, *m);
    const bool staying =
        here && !route->stops.empty() && here->ref() == *route->stops.front().market;
    orders.clear_orders(*m, staying);
    m->route = name;
    orders.follow_orders(*m);
    return true;
}

void GameSession::clear_orders(int merchant) {
    if (Merchant* m = find_merchant(merchant)) trade().clear_orders(*m);
}

void GameSession::reset_earnings(int merchant) {
    if (Merchant* m = find_merchant(merchant)) m->earnings = 0;
}

void GameSession::drop_cargo(int merchant, const std::string& good, bool on_offer) {
    Merchant* m = find_merchant(merchant);
    if (!m) return;
    if (on_offer) {
        // The unit that would have sold last comes off the market's sale queue.
        const int number = -merchant - 1;
        for (Market& market : economy_.trading_markets()) {
            const auto found = market.goods.find(good);
            if (found == market.goods.end()) continue;
            auto& sellers = found->second.sellers;
            const auto mine = std::find_if(sellers.rbegin(), sellers.rend(),
                                           [&](const Offer& o) { return o.seller == number; });
            if (mine != sellers.rend()) {
                sellers.erase(std::next(mine).base());
                return;
            }
        }
        return;
    }
    const auto found = m->cargo.find(good);
    if (found != m->cargo.end() && --found->second <= 0) m->cargo.erase(found);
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

bool GameSession::knows_transporter(const data::Transporter& type) const {
    const data::TransporterEpisodeStats* stats = type.in_episode(episode_id_);
    if (!stats) return false;
    if (stats->tech.empty()) return true;
    const std::string tech = episode_id_ + "." + stats->tech;
    return technologies_.count(tech) && usable(advances_.standing(tech, human().number));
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

std::vector<std::string> GameSession::depotless_transporters(const Route& route,
                                                             std::size_t stop) const {
    std::vector<std::string> found;
    if (stop >= route.stops.size() || !route.stops[stop].market) return found;
    const MarketRef& here = *route.stops[stop].market;
    const Market* market = economy_.market_hub(here);
    if (!market) return found;
    for (const auto& [id, type] : registry_->transporters()) {
        if (!knows_transporter(type) || has_depot(*registry_, episode_id_, *market, id))
            continue;
        // A boat is only worth listing where there is water to put it on.
        const std::string& path = type.by_episode.at(episode_id_).path_type;
        if ((path == "cana" || path == "deep") && !water_in_radius(here, path == "cana"))
            continue;
        found.push_back(id);
    }
    return found;
}

std::vector<std::string> GameSession::stop_transporters(const Route& route,
                                                        std::size_t stop) const {
    std::vector<std::string> found;
    if (stop >= route.stops.size() || !route.stops[stop].market) return found;
    const MarketRef& here = *route.stops[stop].market;
    const Market* market = economy_.market_hub(here);
    if (!market) return found;
    const Stop* after = stop + 1 < route.stops.size() ? &route.stops[stop + 1] : nullptr;
    const TravelMap map = travel_map();
    for (const auto& [id, type] : registry_->transporters()) {
        if (!knows_transporter(type)) continue;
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

bool GameSession::stop_valid(const Route& route, std::size_t stop) const {
    const Stop& s = route.stops[stop];
    if (!s.market) return false;
    const std::vector<std::string> usable = stop_transporters(route, stop);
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

bool GameSession::can_build(const std::string& building) const {
    for (const std::string& id : technologies_) {
        if (!usable(advances_.standing(id, human().number))) continue;
        const std::vector<std::string>& unlocked =
            registry_->technology(id).unlocks.buildings;
        if (std::find(unlocked.begin(), unlocked.end(), building) != unlocked.end())
            return true;
    }
    return false;
}

std::optional<Upgrade> GameSession::upgrade_for(int region, int x, int y) const {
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
        then == registry_->buildings().end() || !can_build(next))
        return std::nullopt;
    return Upgrade{next, then->first, then->second.build_cost - now->second.build_cost};
}

Outcome GameSession::upgrade_market(int region, int x, int y) {
    const std::optional<Upgrade> upgrade = upgrade_for(region, x, y);
    if (!upgrade) return Outcome::ignored();
    if (upgrade->price > money()) return Outcome::refused("monu");

    world::Region& map = world_.region(region);
    const world::PlacedBuilding& old = *map.building_with_corner(x, y);
    world::PlacedBuilding next =
        world::make_placed(upgrade->building, registry_->building(upgrade->building), x, y);
    next.owner = old.owner;
    next.rotation = old.rotation;
    next.name = old.name;
    for (const world::PlacedBuilding& other : map.buildings())
        if (&other != &old && other.radius != 0 && world::markets_within_reach(next, other))
            return Outcome::refused("mkts");
    refresh_markets();
    map.remove_building(x, y);
    map.add_building(std::move(next));
    economy_.retier(world_, region, x, y, upgrade->building);
    players_[human_].money -= upgrade->price;
    return Outcome::done();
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

Outcome GameSession::set_line(int region, int x, int y, const std::string& commodity,
                              LineMode mode) {
    const world::PlacedBuilding* shop = workshop_at(region, x, y);
    if (!shop || shop->owner != human().number) return Outcome::ignored();
    refresh_markets();
    return economy_.set_line(region, *shop, technologies_, commodity, mode)
               ? Outcome::done()
               : Outcome::refused("marr");
}

int GameSession::purchase_price(const std::string& building) const {
    return registry_->building(building).build_cost / 2;
}

Outcome GameSession::buy_workshop(int region, int x, int y) {
    const world::PlacedBuilding* shop = workshop_at(region, x, y);
    if (!shop || shop->owner != 0) return Outcome::ignored();
    const int price = purchase_price(shop->id);
    if (price > money()) return Outcome::refused("monb");
    refresh_markets();
    world_.region(region).set_owner(x, y, human().number);
    economy_.set_owner(region, x, y, human().number);
    players_[human_].money -= price;
    return Outcome::done();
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
