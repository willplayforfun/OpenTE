#include "gameplay/graduation_controller.h"

#include "gameplay/merchants_controller.h"
#include "ui/text_layout.h"

namespace opente::gameplay {

GraduationController::GraduationController(const data::DataRegistry& registry,
                                           sim::GameSession& session,
                                           render::SpriteCache& sprites,
                                           audio::AudioSystem& audio)
    : registry_(&registry), session_(&session), audio_(&audio), dialog_(sprites, audio) {}

void GraduationController::open_if_waiting() {
    const std::optional<int> waiting = session_->graduating();
    if (!waiting) return;
    merchant_ = *waiting;
    dialog_.open(describe(merchant_));
    audio_->play(audio::Cue::AbilityOffered);
}

void GraduationController::handle_dialog_event(const SDL_Event& ui_event) {
    const int choice = dialog_.handle_event(ui_event);
    if (choice < 0) return;
    const sim::Merchant& merchant =
        session_->merchants()[static_cast<std::size_t>(merchant_)];
    session_->apply(
        {session_->local(),
         sim::command::ChooseAbility{merchant_,
                                     merchant.offer[static_cast<std::size_t>(choice)]}});
    dialog_.close();
}

ui::GraduationDialog::Content GraduationController::describe(int index) const {
    const data::DataRegistry& r = *registry_;
    const sim::Merchant& merchant = session_->merchants()[static_cast<std::size_t>(index)];
    const auto shown = [&](int ability) {
        const ui::AbilityEntry entry = ability_entry(r, ability);
        return ui::GraduationDialog::Ability{entry.icon, entry.name, entry.description};
    };

    ui::GraduationDialog::Content content;
    content.title = r.text("grad.labl.titl", "M E R C H A N T   E X P E R I E N C E");
    content.explanation = r.text("grad.labl.expl",
                                 "[1 merchant name] has traded well enough to merit a new "
                                 "Ability!  Select how to augment your Merchant.");
    ui::replace_token(content.explanation, "[1 merchant name]", merchant.name);
    content.held_label = r.text("grad.labl.abti", "Current Abilities");
    for (const int ability : merchant.held_abilities()) content.held.push_back(shown(ability));
    if (merchant.route.empty()) {
        content.route = r.text("merc.labl.noro", "No Route");
    } else {
        content.route = r.text("grad.labl.rout", "Current Route: [1 route name]");
        ui::replace_token(content.route, "[1 route name]", merchant.route);
    }
    for (std::size_t i = 0; i < content.offered.size(); ++i) {
        content.offered[i] = shown(merchant.offer[i]);
        content.hints[i] =
            r.text("grad.hint.butt", "Click to give [1 merchant name] [2 ability name]");
        ui::replace_token(content.hints[i], "[1 merchant name]", merchant.name);
        ui::replace_token(content.hints[i], "[2 ability name]", content.offered[i].name);
    }
    return content;
}

}  // namespace opente::gameplay
