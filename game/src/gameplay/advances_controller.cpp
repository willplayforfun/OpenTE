#include "gameplay/advances_controller.h"

#include <memory>
#include <utility>
#include <vector>

#include "sim/game_session.h"
#include "ui/number_format.h"
#include "ui/text_layout.h"

namespace opente::gameplay {

namespace {

/// The advance's id without its episode.
std::string tag_of(const std::string& id) {
    const auto dot = id.rfind('.');
    return dot == std::string::npos ? id : id.substr(dot + 1);
}

std::string join(const std::vector<std::string>& names) {
    std::string out;
    for (const std::string& name : names) {
        if (!out.empty()) out += ", ";
        out += name;
    }
    return out;
}

/// The value of a key whose value is a string; empty otherwise.
std::string string_at(const nlohmann::json& j, const char* key) {
    const auto it = j.find(key);
    return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
}

}  // namespace

AdvancesController::AdvancesController(const data::DataRegistry& registry,
                                       sim::GameSession& session,
                                       render::SpriteCache& sprites,
                                       ui::UIManager& ui_manager, MessageStack& messages,
                                       audio::AudioSystem& audio)
    : registry_(&registry),
      session_(&session),
      sprites_(&sprites),
      ui_manager_(&ui_manager),
      messages_(&messages),
      audio_(&audio),
      dialog_(registry, sprites, audio) {}

void AdvancesController::open_panel(int canvas_w, int canvas_h) {
    if (panel_) return;
    auto panel = std::make_unique<ui::AdvancesPanel>(*registry_, *sprites_, *audio_);
    panel->describe = [this](const std::string& id) { return describe(id); };
    panel->on_purchase = [this](const std::string& id) { purchase(id); };
    panel->on_license = [this](const std::string& id) {
        audio_->play(audio::Cue::LicenceOffered);
        session_->offer_advance(id);
    };
    panel_ = panel.get();
    refresh();
    ui_manager_->open(std::move(panel), canvas_w, canvas_h);
}

void AdvancesController::close_panel() {
    if (!panel_) return;
    ui_manager_->close(panel_);
    panel_ = nullptr;
}

int AdvancesController::panel_right() const {
    return panel_ ? panel_->bounds().x + panel_->bounds().w : 0;
}

void AdvancesController::set_region(int region_index) { region_index_ = region_index; }

std::string AdvancesController::summary(const std::string& id) const {
    const data::Technology& technology = registry_->technology(id);
    const data::Episode& episode = registry_->episode(session_->episode_id());
    std::string out;
    const auto block = [&](const std::vector<std::string>& names, const char* one,
                           const char* many) {
        if (names.empty()) return;
        const char* key = names.size() > 1 ? many : one;
        out += registry_->text(key, key) + join(names) + "\n";
    };

    std::vector<std::string> names;
    for (const std::string& p : technology.prerequisites)
        names.push_back(registry_->technology(p).name);
    block(names, "tech.desc.prer", "tech.desc.pres");

    names.clear();
    for (const std::string& path : technology.unlocks.pathways)
        names.push_back(registry_->text("uist.path." + path, path));
    block(names, "tech.desc.path", "tech.desc.path");

    names.clear();
    for (const std::string& unit : technology.unlocks.transporters)
        names.push_back(registry_->transporter(unit).name);
    block(names, "tech.desc.unit", "tech.desc.unis");

    names.clear();
    const std::string& culture = session_->world().region(region_index_).culture_set();
    for (const std::string& building : technology.unlocks.buildings) {
        const auto it = registry_->buildings().find(culture + "." + building);
        if (it != registry_->buildings().end()) names.push_back(it->second.name);
    }
    block(names, "tech.desc.bldg", "tech.desc.blds");

    names.clear();
    const std::string tag = tag_of(id);
    const auto demand = episode.demand.find("dwel");
    for (const auto& [commodity, entry] : episode.commodities.items()) {
        if (string_at(entry, "research_required") != tag) continue;
        std::string name = registry_->commodity(commodity).name;
        const auto obsolescence = entry.find("obsolescence");
        if (obsolescence != entry.end()) {
            const std::string older = string_at(*obsolescence, "superseded_by");
            if (!older.empty())
                name += " (" + registry_->text("tech.desc.supe", "Superior to ") +
                        registry_->commodity(older).name + ")";
        }
        if (demand != episode.demand.end() && demand->contains(commodity))
            name += " (" + registry_->text("tech.desc.dmnd", "Consumer demand") + ")";
        names.push_back(std::move(name));
    }
    block(names, "tech.desc.comm", "tech.desc.coms");
    return out;
}

ui::AdvanceDetail AdvancesController::describe(const std::string& id) const {
    const data::Technology& technology = registry_->technology(id);
    return {technology.name, summary(id) + "\n" + technology.flavor_text};
}

std::string AdvancesController::name_and_price(const std::string& id, const char* key,
                                               const char* fallback) const {
    // The placeholders are worded differently from string to string; they are
    // filled in order: the name, then the price.
    std::string text = registry_->text(key, fallback);
    const std::string values[] = {registry_->technology(id).name,
                                  ui::format_number(session_->advances().price(id))};
    std::size_t at = 0;
    for (const std::string& value : values) {
        const std::size_t open = text.find('[', at);
        const std::size_t close = text.find(']', open);
        if (open == std::string::npos || close == std::string::npos) break;
        text.replace(open, close - open + 1, value);
        at = open + value.size();
    }
    return text;
}

void AdvancesController::refresh() {
    shown_revision_ = session_->advances().revision();
    shown_money_ = session_->money();
    if (!panel_) return;
    const sim::Advances& advances = session_->advances();
    const int family = session_->human().number;
    const bool rivals = session_->players().size() > 1;
    const auto mark = [&](const char* kind, int owner) {
        const int colour = session_->colour_of(owner);
        return rivals && colour > 0 ? "ui.d_ui.tech." + std::string(kind) +
                                          std::to_string(colour)
                                    : std::string();
    };

    // Each list is in the episode's order, in two runs: what can be bought then
    // what another family keeps, and what was bought first then what is free or
    // licensed.
    std::vector<ui::AdvanceRow> sale, closed, mine, open;
    for (const std::string& id : advances.ids()) {
        const std::string& name = registry_->technology(id).name;
        const int holder = advances.exclusive_holder(id);
        switch (advances.standing(id, family)) {
        case sim::Standing::ForSale:
            sale.push_back({id,
                            name_and_price(id, holder ? "tech.list.lice" : "tech.list.pric",
                                           "[1] [2]"),
                            holder ? mark("opp", holder) : std::string(), true, false});
            break;
        case sim::Standing::Closed:
            closed.push_back({id, name, mark("clp", holder), false, false});
            break;
        case sim::Standing::Exclusive:
            mine.push_back({id,
                            rivals ? name_and_price(id, "prog.labl.item", "[1] [2]") : name,
                            mark("clp", holder), false, rivals});
            break;
        case sim::Standing::Offering:
            mine.push_back({id,
                            rivals ? name_and_price(id, "prog.labl.item", "[1] [2]") : name,
                            mark("opp", holder), false, false});
            break;
        case sim::Standing::Licensed:
        case sim::Standing::Free:
            open.push_back({id, name, std::string(), false, false});
            break;
        case sim::Standing::Unknown:
            break;
        }
    }
    sale.insert(sale.end(), closed.begin(), closed.end());
    mine.insert(mine.end(), open.begin(), open.end());
    panel_->set_rows(std::move(sale), std::move(mine));
}

void AdvancesController::purchase(const std::string& id) {
    if (session_->buy_advance(id))
        audio_->play(audio::Cue::Spend);
    else
        messages_->show("mont");
}

void AdvancesController::announce(const std::string& id) {
    messages_->show_text(registry_->text("tech.anno.avai", "Advance") + "- " +
                             name_and_price(id, "tech.anno.newt", "[1] ([2] coins)"),
                         "ptec");
}

void AdvancesController::ask_next() {
    while (!dialog_.is_open() && !to_ask_.empty()) {
        asking_ = std::move(to_ask_.front());
        to_ask_.pop_front();
        // Nobody is asked about what they cannot pay for.
        if (session_->advances().price(asking_) > session_->money()) {
            announce(asking_);
            continue;
        }
        show_dialog(asking_);
    }
    session_->hold_clock(dialog_.is_open());
}

void AdvancesController::show_dialog(const std::string& id) {
    dialog_.open(name_and_price(id, "adva.labl.name", "[1] ([2] coins)"), summary(id),
                 registry_->technology(id).flavor_text);
    audio_->play(audio::Cue::AdvanceOffered);
}

void AdvancesController::preview_dialog(const std::string& id) {
    if (dialog_.is_open()) return;
    previewing_ = true;
    show_dialog(id);
    session_->hold_clock(true);
}

void AdvancesController::handle_dialog_event(const SDL_Event& ui_event) {
    const ui::AdvanceDialog::Choice choice = dialog_.handle_event(ui_event);
    if (choice == ui::AdvanceDialog::Choice::None) return;
    if (std::exchange(previewing_, false)) {
        // A try-out changes nothing.
    } else if (choice == ui::AdvanceDialog::Choice::Purchase)
        purchase(asking_);
    else
        announce(asking_);
    ask_next();
}

void AdvancesController::update(float dt) {
    for (const sim::AdvanceEvent& event : session_->take_advance_events()) {
        const std::string& name = registry_->technology(event.id).name;
        const auto with_family = [&](const char* key) {
            std::string text = registry_->text(key, key);
            const sim::Player* player = session_->find_player(event.family);
            ui::replace_token(text, "[1 player name]", player ? player->family : "");
            ui::replace_token(text, "[2 tech name]", name);
            return text;
        };
        switch (event.kind) {
        case sim::AdvanceEvent::Kind::Offered:
            to_ask_.push_back(event.id);
            break;
        case sim::AdvanceEvent::Kind::Announced:
            announce(event.id);
            break;
        case sim::AdvanceEvent::Kind::Free: {
            std::string text = registry_->text("tech.anno.free", "[1:name]");
            ui::replace_token(text, "[1:name]", name);
            messages_->show_text(registry_->text("tech.anno.intr", "Advance") + "- " + text,
                                 "ftec");
            break;
        }
        case sim::AdvanceEvent::Kind::Bought:
            messages_->show_text(with_family("uist.mess.tpur"), "ptec");
            break;
        case sim::AdvanceEvent::Kind::Licensing:
            messages_->show_text(with_family("uist.mess.loff"), "ptec");
            break;
        }
    }
    ask_next();
    dialog_.update(dt);
    if (panel_) {
        panel_->update(dt);
        if (shown_revision_ != session_->advances().revision() ||
            shown_money_ != session_->money())
            refresh();
    }
}

}  // namespace opente::gameplay
