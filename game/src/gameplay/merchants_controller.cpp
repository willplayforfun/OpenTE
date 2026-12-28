#include "gameplay/merchants_controller.h"

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "gameplay/merchant_text.h"
#include "sim/game_session.h"
#include "ui/number_format.h"

namespace opente::gameplay {

namespace {

// The `d_ui/abil` picture of each ability, by ability index.
constexpr std::array<const char*, 13> kAbilityIcons = {
    "path", "seam", "anim", "pion", "rive", "mili", "fami",
    "pric", "prio", "hone", "lead", "pers", "esca"};

ui::AbilityEntry ability_entry(const data::DataRegistry& registry, int index) {
    const data::Ability& ability = registry.ability(index);
    return {std::string("ui.d_ui.abil.") + kAbilityIcons.at(static_cast<std::size_t>(index)),
            ability.name, ability.desc};
}

}  // namespace

MerchantsController::MerchantsController(const data::DataRegistry& registry,
                                         sim::GameSession& session,
                                         render::SpriteCache& sprites,
                                         ui::UIManager& ui_manager, MessageStack& messages,
                                         audio::AudioSystem& audio)
    : registry_(&registry),
      session_(&session),
      sprites_(&sprites),
      ui_manager_(&ui_manager),
      messages_(&messages),
      audio_(&audio) {}

void MerchantsController::open_panel(int canvas_w, int canvas_h) {
    if (panel_) return;
    auto panel = std::make_unique<ui::MerchantPanel>(*registry_, *sprites_, *audio_);
    panel->on_hire = [this](int candidate) { hire(candidate); };
    panel->on_center = [this](int merchant) { center(merchant); };
    panel_ = panel.get();
    ui_manager_->open(std::move(panel), canvas_w, canvas_h);
    refresh();
    panel_->show(session_->merchants().empty() ? ui::MerchantPanel::View::Hire
                                               : ui::MerchantPanel::View::Roster);
}

void MerchantsController::close_panel() {
    if (!panel_) return;
    ui_manager_->close(panel_);
    panel_ = nullptr;
}

int MerchantsController::panel_right() const {
    return panel_ ? panel_->bounds().x + panel_->bounds().w : 0;
}

std::string MerchantsController::hint(int x, int y) const {
    return panel_ ? panel_->hint(x, y) : std::string();
}

void MerchantsController::update(float dt) {
    if (!panel_) return;
    refresh();  // what each merchant is doing changes as time passes
    panel_->update(dt);
}

void MerchantsController::refresh() {
    if (!panel_) return;
    const auto& list = registry_->episode(session_->episode_id()).merchants;
    std::vector<ui::CandidateRow> candidates;
    for (const int i : session_->hire_candidates()) {
        const data::Merchant& record = list[static_cast<std::size_t>(i)];
        candidates.push_back({i, record.name, ability_entry(*registry_, record.ability)});
    }
    panel_->set_candidates(std::move(candidates), session_->hire_price());

    std::vector<ui::RosterRow> roster;
    const std::vector<sim::Merchant>& merchants = session_->merchants();
    for (std::size_t i = 0; i < merchants.size(); ++i) {
        const sim::Merchant& merchant = merchants[i];
        if (merchant.owner != session_->human().number) continue;
        ui::RosterRow row;
        row.merchant = static_cast<int>(i);
        row.name = merchant.name;
        row.picture = "ui.d_ui.unit." + merchant.transporter + ".pla" +
                      std::to_string(session_->colour_of(merchant.owner));
        row.route = merchant_route(*registry_, merchant);
        row.action = merchant_action(*registry_, *session_, merchant);
        // Merchants do not trade yet, so none is earning.
        row.earnings = ui::format_number(0);
        for (int a = 0; a < static_cast<int>(kAbilityIcons.size()); ++a)
            if (merchant.abilities & (1u << a))
                row.abilities.push_back(ability_entry(*registry_, a));
        const auto& by_episode = registry_->transporter(merchant.transporter).by_episode;
        const auto stats = by_episode.find(session_->episode_id());
        if (stats != by_episode.end()) row.capacity = stats->second.capacity;
        roster.push_back(std::move(row));
    }
    panel_->set_roster(std::move(roster));
}

void MerchantsController::hire(int candidate) {
    if (const char* refusal = session_->hire_merchant(candidate)) {
        if (std::string_view(refusal) == "spot")
            messages_->show_text("Can't find spot for headquarters", "uerr");
        else
            messages_->show(refusal);
        return;
    }
    audio_->play(audio::Cue::Spend);
    refresh();
    panel_->show(ui::MerchantPanel::View::Roster);
    // The newest merchant is the last one.
    panel_->select(static_cast<int>(session_->merchants().size()) - 1);
}

void MerchantsController::center(int merchant) {
    const std::vector<sim::Merchant>& merchants = session_->merchants();
    if (!on_center || merchant < 0 || merchant >= static_cast<int>(merchants.size())) return;
    const sim::Merchant& found = merchants[static_cast<std::size_t>(merchant)];
    on_center(found.region, static_cast<int>(found.x), static_cast<int>(found.y));
}

}  // namespace opente::gameplay
