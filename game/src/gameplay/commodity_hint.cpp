#include "gameplay/commodity_hint.h"

#include <utility>
#include <vector>

#include "ui/text_layout.h"

namespace opente::gameplay {

std::string commodity_hint(const data::DataRegistry& registry, const data::Episode& episode,
                           const std::string& culture, const std::string& commodity) {
    const data::Commodity& good = registry.commodity(commodity);
    const auto entry = episode.commodities.find(commodity);
    const bool made = entry != episode.commodities.end() && !entry->second.inputs.empty();

    std::vector<std::string> kinds;
    if (good.food) kinds.push_back(registry.text("uist.comm.food"));
    if (good.luxury) kinds.push_back(registry.text("uist.comm.luxu"));
    if (good.medicine) kinds.push_back(registry.text("uist.comm.medi"));
    if (good.military) kinds.push_back(registry.text("uist.comm.mili"));

    std::string text = registry.text(kinds.empty()       ? "uist.comm.desc"
                                     : kinds.size() == 1 ? "uist.comm.spec"
                                                         : "uist.comm.spe2");
    const std::string noun = registry.text(made ? "uist.comm.prod" : "uist.comm.reso");
    ui::replace_token(text, "[1:commodity name]", good.name);
    if (kinds.empty()) {
        ui::replace_token(text, "[2:product/resource]", noun);
    } else if (kinds.size() == 1) {
        ui::replace_token(text, "[2:specialty]", kinds[0]);
        ui::replace_token(text, "[3:product/resource]", noun);
    } else {
        ui::replace_token(text, "[2:specialty]", kinds[0]);
        ui::replace_token(text, "[3:specialty]", kinds[1]);
        ui::replace_token(text, "[4:product/resource]", noun);
    }

    if (entry == episode.commodities.end()) return text;
    const auto maker = registry.buildings().find(culture + "." +
                                                 entry->second.produced_by_building);
    if (maker == registry.buildings().end()) return text;
    std::string by = registry.text("uist.comm.bldg");
    ui::replace_token(by, "[1:building name]", maker->second.name);
    return text + "\n" + by;
}

}  // namespace opente::gameplay
