#include "gameplay/tips.h"

#include <cstddef>
#include <vector>

#include "sim/game_session.h"
#include "ui/text_layout.h"

namespace opente::gameplay {

namespace {

constexpr const char* kIcon = "tips";
constexpr const char* kOpening = "star";  // how the opening tip is remembered

}  // namespace

bool Tips::on() const { return session_->preferences().tips; }

void Tips::once(const std::string& code) {
    if (on() && given_.insert(code).second) messages_->show(code, kIcon);
}

void Tips::show_opening() {
    if (!on() || session_->tick() != 0) return;
    const std::string key = "epis.blur." + session_->episode_id() + ".star";
    const std::string text = registry_->text(key, "");
    if (!text.empty() && given_.insert(kOpening).second) messages_->show_text(text, kIcon);
}

void Tips::update() {
    // Taken even while tips are off, so that nothing old is told later.
    announce_new_goods();
    if (!on()) {
        idle_.clear();
        looked_ = -1;
        return;
    }
    const data::EconomyConfig& config = registry_->economy();
    if (session_->tick() > config.victory_tip_tick) once("rvic");
    if (session_->tick() > config.pause_tip_tick) once("rpau");
    remind_of_idle_merchants();
}

// A merchant is pointed out once it has been without a route at two looks
// running, and again at every look after that.
void Tips::remind_of_idle_merchants() {
    const int period = registry_->economy().no_route_reminder_ticks;
    if (period <= 0) return;
    const long long now = session_->tick() / period;
    if (looked_ < 0) looked_ = now;
    if (now == looked_) return;
    looked_ = now;

    std::set<int> idle;
    const std::vector<sim::Merchant>& merchants = session_->merchants();
    for (std::size_t i = 0; i < merchants.size(); ++i) {
        const sim::Merchant& m = merchants[i];
        if (m.owner != session_->human().number || !m.route.empty()) continue;
        idle.insert(static_cast<int>(i));
        if (!idle_.count(static_cast<int>(i))) continue;
        std::string text = registry_->text("uist.mess.mnor",
                                           "Merchant [1 character] is not assigned to any route.");
        ui::replace_token(text, "[1 character]", m.name);
        messages_->show_text(text, "warn");
    }
    idle_ = std::move(idle);
}

void Tips::announce_new_goods() {
    const std::vector<std::string> due = session_->take_due_advances();
    if (due.empty() || !on()) return;
    const data::Episode& episode = registry_->episode(session_->episode_id());
    for (const std::string& advance : due)
        for (const auto& [id, good] : episode.commodities)
            if (session_->episode_id() + "." + good.research_required == advance)
                announce_good(id);
}

void Tips::announce_good(const std::string& commodity) {
    const data::Episode& episode = registry_->episode(session_->episode_id());
    std::string buildings;
    bool dwellings = false;
    for (const auto& [tag, demands] : episode.demand) {
        if (!demands.count(commodity)) continue;
        const std::string name = building_name(tag);
        if (name.empty()) continue;
        if (!buildings.empty()) buildings += ", ";
        buildings += name;
        dwellings = dwellings || tag == "dwel";
    }
    if (buildings.empty()) return;

    std::string text = registry_->text(
        "uist.mess.cann",
        "A new commodity, [1 commodity], is demanded by the following structures: [2 buildings]");
    ui::replace_token(text, "[1 commodity]", registry_->commodity(commodity).name);
    ui::replace_token(text, "[2 buildings]", buildings);
    messages_->show_text(text, kIcon);
    if (dwellings) once("cdwe");
}

/// The name of a kind of building, in the style of the family's home region.
std::string Tips::building_name(const std::string& tag) const {
    const std::string culture = session_->world().region(session_->home().region).culture_set();
    const auto found = registry_->buildings().find(culture + "." + tag);
    return found == registry_->buildings().end() ? std::string() : found->second.name;
}

}  // namespace opente::gameplay
