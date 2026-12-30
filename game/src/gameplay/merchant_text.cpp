#include "gameplay/merchant_text.h"

#include "ui/text_layout.h"

namespace opente::gameplay {

namespace {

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
        session.world().region(merchant.region).building_with_corner(stay.x, stay.y);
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
            session.world().region(to.region).building_at(to.tile.x, to.tile.y);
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
    if (const sim::Player* owner = session.find_player(merchant.owner))
        title += " (" + owner->family + ")";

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

std::string trade_event_message(const data::DataRegistry& registry,
                                const sim::Merchant& merchant, const sim::TradeEvent& event) {
    const auto message = [&](const char* key, const char* fallback,
                             const std::vector<std::string>& values) {
        return ui::fill_placeholders(registry.text(key, fallback), values);
    };
    switch (event.kind) {
    case sim::TradeEvent::Kind::Impatient:
        return message("uist.mess.mimp", "[1 character] is waiting at [2 market].",
                       {merchant.name, event.market});
    case sim::TradeEvent::Kind::Abandoned:
        return message("uist.mess.aban",
                       "[1 character name] has abandoned [2 route name]: [3 market name] cannot "
                       "be reached.",
                       {merchant.name, event.route, event.market});
    case sim::TradeEvent::Kind::Captured:
        if (event.route.empty())
            return message("uist.mess.kidn",
                           "[1 character name] has returned to your headquarters.",
                           {merchant.name});
        return message("uist.mess.kidr",
                       "[1 character name] has returned to your headquarters (formerly on route "
                       "\"[2 route name]\").",
                       {merchant.name, event.route});
    case sim::TradeEvent::Kind::Graduated:
        return message("uist.mess.grad",
                       "[1 character name] has gained an Ability: [2 ability name]!",
                       {merchant.name, registry.ability(event.ability).name});
    // Heard, not said.
    case sim::TradeEvent::Kind::Spent:
    case sim::TradeEvent::Kind::Sold: break;
    }
    return "";
}

}  // namespace opente::gameplay
