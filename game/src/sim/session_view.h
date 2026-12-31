#pragma once

// A family's view of a running game. No SDL.

#include "sim/depot_route.h"
#include "sim/game_session.h"
#include "sim/player_view.h"

namespace opente::sim {

class SessionView final : public PlayerView {
public:
    /// The view of the family numbered `family`, which must be in the game.
    /// `session` must outlive this.
    SessionView(const GameSession& session, const data::DataRegistry& registry, int family)
        : session_(&session), registry_(&registry), family_(family) {}

    const data::DataRegistry& registry() const override { return *registry_; }
    const data::Episode& episode() const override {
        return registry_->episode(session_->episode_id());
    }
    const std::string& episode_id() const override { return session_->episode_id(); }
    const world::World& world() const override { return session_->world(); }
    long long tick() const override { return session_->tick(); }
    const std::set<std::string>& technologies() const override {
        return session_->technologies();
    }
    const Advances& advances() const override { return session_->advances(); }
    const std::vector<Market>& markets() const override { return session_->economy().markets(); }
    const Market* market_hub(const MarketRef& at) const override {
        return session_->economy().market_hub(at);
    }
    const Market* market_at(int region, int x, int y) const override {
        return session_->economy().market_at(region, x, y);
    }
    double mean_price(const std::string& commodity) const override {
        return session_->economy().mean_price(commodity);
    }
    std::vector<SeenMerchant> merchants_seen() const override {
        std::vector<SeenMerchant> seen;
        for (const Merchant& m : session_->merchants())
            seen.push_back({m.owner, m.region, m.tile});
        return seen;
    }

    int family() const override { return family_; }
    int money() const override { return session_->money(family_); }
    Home home() const override { return session_->find_player(family_)->home; }
    std::vector<int> own_merchants() const override {
        std::vector<int> own;
        for (std::size_t i = 0; i < session_->merchants().size(); ++i)
            if (session_->merchants()[i].owner == family_) own.push_back(static_cast<int>(i));
        return own;
    }
    const Merchant& merchant(int index) const override {
        // Only its own can be looked into.
        const Merchant& m = session_->merchants().at(static_cast<std::size_t>(index));
        if (m.owner != family_) throw std::out_of_range("not the family's merchant");
        return m;
    }
    const std::vector<Route>& routes() const override { return session_->routes(family_); }
    std::vector<int> hire_candidates() const override {
        return session_->hire_candidates(family_);
    }
    int hire_price() const override { return session_->hire_price(family_); }
    int ransom() const override { return session_->ransom(family_); }
    std::optional<int> graduating() const override { return session_->graduating(family_); }
    std::optional<EncounterView> encounter() const override {
        return session_->encounter(family_);
    }

    bool can_build(const std::string& building) const override {
        return session_->can_build(family_, building);
    }
    bool can_lay(const std::string& path_type) const override {
        return session_->can_lay(path_type);
    }
    std::optional<Upgrade> upgrade_for(int region, int x, int y) const override {
        return session_->upgrade_for(family_, region, x, y);
    }
    int purchase_price(const std::string& building) const override {
        return session_->purchase_price(building);
    }
    std::vector<std::string> stop_transporters(const Route& route,
                                               std::size_t stop) const override {
        return session_->stop_transporters(family_, route, stop);
    }
    bool markets_linked(const MarketRef& from, const MarketRef& to,
                        const std::string& transporter) const override {
        return sim::markets_linked({session_->world(), *registry_, session_->episode_id()},
                                   session_->economy(), from, to, transporter);
    }
    bool can_reach(int merchant, const MarketRef& market) const override {
        const TravelMap map{session_->world(), *registry_, session_->episode_id()};
        const Merchant& m = this->merchant(merchant);
        const world::PlacedBuilding* place =
            stopping_place(map, session_->economy(), market, m.transporter);
        if (!place) return false;
        const world::Network network = network_of(map, m.transporter);
        return can_travel(map, network, m.region, m.tile, market.region,
                          standing_tile(session_->world().region(market.region), network,
                                        *place)) ||
               find_depot_route(map, session_->economy(), m, market).has_value();
    }
    std::optional<Journey> journey_to(int merchant, const MarketRef& market) const override {
        const Merchant& m = this->merchant(merchant);
        return journey(m, market, m.transporter);
    }
    std::optional<Journey> journey_between(const MarketRef& from, const MarketRef& to,
                                           const std::string& transporter,
                                           int merchant) const override {
        const TravelMap map = travel_map();
        const world::PlacedBuilding* start =
            stopping_place(map, session_->economy(), from, transporter);
        if (!start) return std::nullopt;
        Merchant traveller;
        traveller.transporter = transporter;
        if (merchant >= 0) traveller.abilities = this->merchant(merchant).abilities;
        traveller.region = from.region;
        traveller.tile = standing_tile(session_->world().region(from.region),
                                       network_of(map, transporter), *start);
        traveller.x = traveller.tile.x + 0.5;
        traveller.y = traveller.tile.y + 0.5;
        traveller.inside = Stay{start->x, start->y, start->width, start->height, {}};
        return journey(traveller, to, transporter);
    }
    Member workings(int region, const world::PlacedBuilding& building) const override {
        return session_->workings(region, building);
    }
    std::vector<DemandRow> demand_rows(int region,
                                       const world::PlacedBuilding& building) const override {
        return session_->demand_rows(region, building);
    }

private:
    TravelMap travel_map() const {
        return {session_->world(), *registry_, session_->episode_id()};
    }
    /// The way a traveller would go to where it stops at a market.
    std::optional<Journey> journey(const Merchant& traveller, const MarketRef& to,
                                   const std::string& transporter) const {
        const TravelMap map = travel_map();
        const world::PlacedBuilding* end =
            stopping_place(map, session_->economy(), to, transporter);
        if (!end) return std::nullopt;
        const world::Tile tile = standing_tile(session_->world().region(to.region),
                                               network_of(map, transporter), *end);
        return find_journey(map, traveller, to.region, tile);
    }

    const GameSession* session_;
    const data::DataRegistry* registry_;
    int family_;
};

}  // namespace opente::sim
