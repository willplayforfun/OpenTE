#include "gameplay/building_hint.h"

#include "ui/text_layout.h"

namespace opente::gameplay {

namespace {

/// The market's goods line, "" if it neither needs nor sells anything.
std::string goods_line(const data::DataRegistry& registry, const sim::Economy& economy,
                       const sim::Market& market) {
    // The good with the most units on offer, and among the rest the one with the
    // most money waiting to be spent on it. Ties go to the first.
    std::string sells, needs;
    std::size_t most_units = 0;
    int most_money = 0;
    for (const auto& [id, good] : market.goods) {
        if (!good.sellers.empty() && economy.produced(market, id)) {
            if (good.sellers.size() > most_units) {
                most_units = good.sellers.size();
                sells = registry.commodity(id).name;
            }
        } else if (good.pool > most_money && economy.demanded(market, id)) {
            most_money = good.pool;
            needs = registry.commodity(id).name;
        }
    }

    if (!needs.empty() && !sells.empty()) {
        std::string text = registry.text("uist.hint.good");
        ui::replace_token(text, "[1 good]", needs);
        ui::replace_token(text, "[2 good]", sells);
        return text;
    }
    if (needs.empty() && sells.empty()) return "";
    std::string text = registry.text(needs.empty() ? "uist.hint.sell" : "uist.hint.need");
    ui::replace_token(text, "[1 good]", needs.empty() ? sells : needs);
    return text;
}

}  // namespace

std::string building_hint(const data::DataRegistry& registry, const sim::Economy& economy,
                          int region, const world::PlacedBuilding& building) {
    const data::Building& kind = registry.building(building.id);
    for (const sim::Market& market : economy.markets()) {
        if (market.region != region || market.x != building.x || market.y != building.y ||
            market.id != building.id)
            continue;
        std::string text = registry.text("uist.hint.stat");
        ui::replace_token(text, "[1 market name]", building.name);
        ui::replace_token(text, "[2 population]", std::to_string(market.dwellings));
        ui::replace_token(text, "[3 market type]", kind.name);
        const std::string goods = goods_line(registry, economy, market);
        return goods.empty() ? text : text + "\n" + goods;
    }
    return kind.desc.empty() ? kind.name : kind.name + "\n" + kind.desc;
}

std::string signpost_hint(const data::DataRegistry& registry, const world::Region& region,
                          const world::SpecialPoint& point) {
    const auto episode = registry.episodes().find(region.episode());
    if (episode == registry.episodes().end()) return "";
    const auto sign = episode->second.signs.find(point.id);
    if (sign == episode->second.signs.end()) return "";
    const auto kind = registry.buildings().find(region.culture_set() + "." + point.kind);
    if (kind == registry.buildings().end() || kind->second.desc.empty()) return sign->second.name;
    return sign->second.name + "\n" + kind->second.desc;
}

}  // namespace opente::gameplay
