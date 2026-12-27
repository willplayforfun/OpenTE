#include "gameplay/merchants_controller.h"

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "sim/game_session.h"

namespace opente::gameplay {

namespace {

// The `d_ui/abil` picture of each ability, by ability index.
constexpr std::array<const char*, 13> kAbilityIcons = {
    "path", "seam", "anim", "pion", "rive", "mili", "fami",
    "pric", "prio", "hone", "lead", "pers", "esca"};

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
    panel_ = panel.get();
    refresh();
    ui_manager_->open(std::move(panel), canvas_w, canvas_h);
}

void MerchantsController::close_panel() {
    if (!panel_) return;
    ui_manager_->close(panel_);
    panel_ = nullptr;
}

int MerchantsController::panel_right() const {
    return panel_ ? panel_->bounds().x + panel_->bounds().w : 0;
}

void MerchantsController::refresh() {
    if (!panel_) return;
    const auto& roster = registry_->episode(session_->episode_id()).merchants;
    std::vector<ui::CandidateRow> rows;
    for (const int i : session_->hire_candidates()) {
        const data::Merchant& record = roster[static_cast<std::size_t>(i)];
        rows.push_back({i, record.name, registry_->ability(record.ability).name,
                        std::string("ui.d_ui.abil.") +
                            kAbilityIcons.at(static_cast<std::size_t>(record.ability))});
    }
    panel_->set_candidates(std::move(rows), session_->hire_price());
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
}

}  // namespace opente::gameplay
