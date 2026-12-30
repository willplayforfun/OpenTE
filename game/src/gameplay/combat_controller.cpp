#include "gameplay/combat_controller.h"

#include "ui/number_format.h"
#include "ui/sprite_draw.h"
#include "ui/text_layout.h"

namespace opente::gameplay {

namespace {

using ui::fill_placeholders;

/// Turns the line breaks written out in a string as `\n` into real ones.
std::string with_line_breaks(std::string text) {
    for (std::size_t at = text.find("\\n"); at != std::string::npos; at = text.find("\\n"))
        text.replace(at, 2, "\n");
    return text;
}

const char* odds_word(int odds) {
    if (odds <= 0) return "comb.labl.odd0";
    if (odds < 5) return "comb.labl.odd1";
    if (odds < 20) return "comb.labl.odd2";
    if (odds < 55) return "comb.labl.odd3";
    return "comb.labl.odd4";
}

/// The choice a button of the window makes; nothing for one that is no choice.
std::optional<sim::CombatChoice> choice_of(ui::CombatDialog::Click click) {
    switch (click) {
    case ui::CombatDialog::Click::Fight:   return sim::CombatChoice::Fight;
    case ui::CombatDialog::Click::Parley:  return sim::CombatChoice::Parley;
    case ui::CombatDialog::Click::Flee:    return sim::CombatChoice::Flee;
    case ui::CombatDialog::Click::Abandon: return sim::CombatChoice::Abandon;
    case ui::CombatDialog::Click::Close:
    case ui::CombatDialog::Click::None:    break;
    }
    return std::nullopt;
}

}  // namespace

CombatController::CombatController(const data::DataRegistry& registry,
                                   sim::GameSession& session,
                                   render::SpriteCache& sprites, audio::AudioSystem& audio)
    : registry_(&registry),
      session_(&session),
      sprites_(&sprites),
      audio_(&audio),
      dialog_(sprites, audio) {}

void CombatController::open_if_waiting() {
    const std::optional<sim::EncounterView> view = session_->encounter();
    if (!view) return;
    dialog_.open(describe(*view));
    audio_->play(audio::Cue::CombatMet);
}

ui::CombatDialog::Content CombatController::describe(
    const sim::EncounterView& view) const {
    const data::DataRegistry& r = *registry_;
    const sim::Merchant& merchant =
        session_->merchants()[static_cast<std::size_t>(view.merchant)];

    ui::CombatDialog::Content content;
    content.title = r.text("comb.labl.titl", "E  N  C  O  U  N  T  E  R  !");
    const std::string size =
        r.text("comb.labl.siz" + std::to_string(view.group.size), "band");
    content.met = fill_placeholders(r.text("comb.labl.enca", "[1] encountered a [2] of [3]"),
                                    {merchant.name, size, r.bandit(view.group.type).name});
    content.where = fill_placeholders(
        r.text("comb.labl.loca", "while crossing from [1] to [2] by way of the [3]"),
        {view.from_region, view.to_region, view.signpost_name});
    content.cargo_label = r.text("comb.labl.carl", "Current Cargo:");
    content.guards_label = r.text("comb.labl.defl", "Guards");
    content.bandits_label = r.text("comb.labl.attl", "Bandits");
    for (const auto& [good, units] : merchant.cargo.counts())
        content.cargo.insert(content.cargo.end(), static_cast<std::size_t>(units),
                             ui::commodity_icon(*sprites_, good));
    for (const std::string& id : merchant.guards)
        content.guards.push_back("ui.d_ui.guar." + id);
    for (const std::string& id : view.bandits)
        content.bandits.push_back("ui.d_ui.band." + id);

    const auto option = [&](const char* key, const char* fallback, int odds) {
        ui::CombatDialog::Option made;
        made.label = r.text(key, fallback);
        made.odds = fill_placeholders(r.text("comb.labl.odds", "Odds: [1]"),
                                      {r.text(odds_word(odds))}) +
                    "   {" + std::to_string(odds) + "}";
        return made;
    };
    content.options = {option("comb.labl.fbut", "Fight", view.fight_odds),
                       option("comb.labl.pbut", "Parley", view.parley_odds),
                       option("comb.labl.rbut", "Flee", view.flee_odds),
                       option("comb.labl.abut", "Abandon Cargo", view.abandon_odds)};
    content.options[1].label +=
        "   " + fill_placeholders(r.text("comb.labl.amou", "Bribe: [1]"),
                                  {ui::format_number(view.bribe)});
    content.options[1].offered = view.can_parley;
    content.options[3].offered = view.can_abandon;
    return content;
}

std::string CombatController::result_text(const sim::CombatReport& report) const {
    const std::string bandits = registry_->bandit(report.bandits).name;
    const std::string coins = ui::format_number(report.coins);
    const std::string bribe = ui::format_number(report.bribe);
    const std::string ransom = ui::format_number(report.ransom);
    const auto message = [&](const char* key, const std::vector<std::string>& values) {
        return fill_placeholders(with_line_breaks(registry_->text(key)), values);
    };
    switch (report.outcome) {
    case sim::CombatOutcome::Won:         return message("comb.mess.winf", {bandits, coins});
    case sim::CombatOutcome::Lost:
        return message("comb.mess.lose", {bandits, report.merchant, ransom});
    case sim::CombatOutcome::Bribed:      return message("comb.mess.barg", {bandits, bribe});
    case sim::CombatOutcome::RefusedWon:  return message("comb.mess.nob2", {bandits, coins});
    case sim::CombatOutcome::RefusedLost:
        return message("comb.mess.noba", {bandits, bribe, report.merchant, ransom});
    case sim::CombatOutcome::GotAway:     return message("comb.mess.rana", {});
    case sim::CombatOutcome::Caught:
        return message("comb.mess.capt", {ransom, report.merchant});
    }
    return "";
}

void CombatController::handle_dialog_event(const SDL_Event& ui_event) {
    const ui::CombatDialog::Click click = dialog_.handle_event(ui_event);
    if (click == ui::CombatDialog::Click::Close) dialog_.close();
    const std::optional<sim::CombatChoice> choice = choice_of(click);
    if (!choice) return;
    const std::optional<sim::CombatReport> report =
        session_->apply({session_->local(), sim::command::AnswerEncounter{*choice}}).report;
    if (!report) return;
    switch (report->outcome) {
    case sim::CombatOutcome::Won:     audio_->play(audio::Cue::CombatWon); break;
    case sim::CombatOutcome::Bribed:  audio_->play(audio::Cue::CombatBargained); break;
    case sim::CombatOutcome::GotAway: audio_->play(audio::Cue::CombatRanAway); break;
    default:                          audio_->play(audio::Cue::CombatLost); break;
    }
    dialog_.show_result(result_text(*report), registry_->text("uist.misc.okay", "OK"));
}

}  // namespace opente::gameplay
