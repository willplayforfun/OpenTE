#include "gameplay/merchant_text.h"

#include "ui/text_layout.h"

namespace opente::gameplay {

namespace {

const world::PlacedBuilding* building_covering(const world::Region& region, int x, int y) {
    for (const world::PlacedBuilding& b : region.buildings())
        if (x >= b.x && x < b.x + b.width && y >= b.y && y < b.y + b.height) return &b;
    return nullptr;
}

/// The name of the place the merchant is inside.
std::string place_name(const data::DataRegistry& registry, const sim::GameSession& session,
                       const sim::Merchant& merchant) {
    const sim::Stay& stay = *merchant.inside;
    if (!stay.signpost.empty()) {
        const auto& signs = registry.episode(session.episode_id()).signs;
        const auto sign = signs.find(stay.signpost);
        return sign != signs.end() ? sign->second.name : std::string();
    }
    const world::PlacedBuilding* b =
        building_covering(session.world().region(merchant.region), stay.x, stay.y);
    if (!b) return "";
    return b->name.empty() ? registry.building(b->id).name : b->name;
}

}  // namespace

std::string merchant_route(const data::DataRegistry& registry, const sim::Merchant& merchant) {
    if (!merchant.route.empty()) return merchant.route;
    return registry.text("merc.labl.noro", "No Route Assigned");
}

std::string merchant_action(const data::DataRegistry& registry, const sim::GameSession& session,
                            const sim::Merchant& merchant) {
    // Where the order being followed leads, if there is one.
    const std::optional<sim::MarketRef> ordered =
        merchant.orders.empty() ? std::nullopt : merchant.orders.front().stop.market;
    const auto about = [&](const char* key, const char* fallback) {
        std::string text = registry.text(key, fallback);
        ui::replace_token(text, "[1 market name]", session.market_name(*ordered));
        return text;
    };
    if (merchant.destination) {
        if (ordered) return about("uist.hint.enro", "En route to [1 market name]");
        const sim::Destination& to = *merchant.destination;
        const world::PlacedBuilding* market =
            building_covering(session.world().region(to.region), to.tile.x, to.tile.y);
        if (market && market->radius != 0) {
            std::string text = registry.text("uist.hint.enro", "En route to [1 market name]");
            ui::replace_token(text, "[1 market name]", market->name);
            return text;
        }
        return registry.text("uist.hint.ongo", "On the go");
    }
    if (merchant.inside) {
        if (ordered && merchant.orders.front().active)
            return about("uist.hint.trad", "Trading at [1 market name]");
        std::string text = registry.text("uist.hint.stop", " Stopped at [1location]");
        ui::replace_token(text, "[1location]", place_name(registry, session, merchant));
        return text;
    }
    return registry.text("uist.hint.idle", "Idle!");
}

std::string merchant_hint(const data::DataRegistry& registry, const sim::GameSession& session,
                          const sim::Merchant& merchant) {
    std::string title = merchant.name;
    for (const sim::Player& player : session.players())
        if (player.number == merchant.owner) title += " (" + player.family + ")";

    const bool own = merchant.owner == session.human().number;
    std::string line = registry.text(own ? "uist.hint.chst" : "uist.hint.aist",
                                     own ? "Route: [1 route name]. Action: [2 action text]."
                                         : "Action: [1 action text]");
    if (own) {
        ui::replace_token(line, "[1 route name]", merchant_route(registry, merchant));
        ui::replace_token(line, "[2 action text]", merchant_action(registry, session, merchant));
    } else {
        ui::replace_token(line, "[1 action text]", merchant_action(registry, session, merchant));
    }
    return title + "\n" + line;
}

}  // namespace opente::gameplay
