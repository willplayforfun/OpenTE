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
#include "ui/text_layout.h"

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
    panel->select(last_selected_);
    panel->on_hire = [this](int candidate) { hire(candidate); };
    panel->on_center = [this](int merchant) { center(merchant); };
    panel->on_destination = [this](int merchant) { center_destination(merchant); };
    panel->on_route = [this](int merchant) {
        if (on_edit_route)
            on_edit_route(session_->merchants()[static_cast<std::size_t>(merchant)].route);
    };
    panel->on_embark = [this](int merchant, const std::string& route) {
        embark(merchant, route);
    };
    panel->on_clear = [this](int merchant) {
        session_->clear_orders(merchant);
        audio_->play(audio::Cue::OrdersCleared);
        refresh();
    };
    panel->on_reset = [this](int merchant) {
        session_->reset_earnings(merchant);
        refresh();
    };
    panel->on_drop = [this](int merchant, const std::string& good, bool on_offer) {
        session_->drop_cargo(merchant, good, on_offer);
        audio_->play(audio::Cue::CargoRemoved);
        refresh();
    };
    panel_ = panel.get();
    ui_manager_->open(std::move(panel), canvas_w, canvas_h);
    refresh();
    panel_->show(session_->merchants().empty() ? ui::MerchantPanel::View::Hire
                                               : ui::MerchantPanel::View::Roster);
}

void MerchantsController::close_panel() {
    if (!panel_) return;
    last_selected_ = panel_->selected();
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
    for (std::size_t i = 0; i < merchants.size(); ++i)
        if (merchants[i].owner == session_->human().number)
            roster.push_back(roster_row(static_cast<int>(i)));
    std::vector<std::string> routes;
    for (const sim::Route& route : session_->routes()) routes.push_back(route.name);
    panel_->set_routes(std::move(routes));
    panel_->set_roster(std::move(roster));
}

ui::RosterRow MerchantsController::roster_row(int index) const {
    const sim::Merchant& merchant = session_->merchants()[static_cast<std::size_t>(index)];
    ui::RosterRow row;
    row.merchant = index;
    row.name = merchant.name;
    row.picture = "ui.d_ui.unit." + merchant.transporter + ".pla" +
                  std::to_string(session_->colour_of(merchant.owner));
    row.route = merchant_route(*registry_, merchant);
    row.route_name = merchant.route;
    row.action = merchant_action(*registry_, *session_, merchant);
    row.earnings = ui::format_number(merchant.earnings);
    for (int a = 0; a < static_cast<int>(kAbilityIcons.size()); ++a)
        if (merchant.abilities & (1u << a))
            row.abilities.push_back(ability_entry(*registry_, a));
    row.capacity = session_->capacity_of(merchant.transporter);

    const auto goods = [&](const std::map<std::string, int>& cargo) {
        std::vector<ui::RouteIcon> out;
        for (const auto& [id, count] : cargo) {
            const std::string icon = "ui.d_ui.comm." + id;
            out.insert(out.end(), static_cast<std::size_t>(count),
                       {id, sprites_->entry(icon) ? icon : "ui.d_ui.comm._unk",
                        registry_->commodity(id).name});
        }
        return out;
    };
    // What is on offer first, then what is held.
    row.cargo = goods(sim::goods_on_offer(session_->economy(), index));
    for (ui::RouteIcon& unit : row.cargo) unit.mark = ui::GoodMark::Selling;
    const std::vector<ui::RouteIcon> held = goods(merchant.cargo);
    row.cargo.insert(row.cargo.end(), held.begin(), held.end());
    for (const auto& [id, count] : merchant.guards)
        row.guards.insert(row.guards.end(), static_cast<std::size_t>(count),
                          {id, "ui.d_ui.guar." + id, registry_->guard(id).combat.name});

    row.carried_heading = registry_->text("merc.labl.onbo", "On the [1]:");
    ui::replace_token(row.carried_heading, "[1]",
                      registry_->transporter(merchant.transporter).name);
    if (!merchant.orders.empty() && merchant.orders.front().stop.market) {
        const sim::Stop& stop = merchant.orders.front().stop;
        row.order_heading = registry_->text("merc.labl.leav", "Leave [1] with:");
        ui::replace_token(row.order_heading, "[1]", session_->market_name(*stop.market));
        row.order_cargo = goods(stop.cargo);
        for (ui::RouteIcon& unit : row.order_cargo) unit.mark = ui::GoodMark::Buying;
    }
    return row;
}

void MerchantsController::center_destination(int merchant) {
    const std::vector<sim::Merchant>& merchants = session_->merchants();
    if (!on_center || merchant < 0 || merchant >= static_cast<int>(merchants.size())) return;
    const sim::Merchant& found = merchants[static_cast<std::size_t>(merchant)];
    if (const auto& to = found.destination)
        on_center(to->region, to->tile.x, to->tile.y);
    else
        center(merchant);
}

void MerchantsController::embark(int merchant, const std::string& route) {
    if (!session_->embark(merchant, route)) {
        messages_->show("illr", "uerr");
        return;
    }
    audio_->play(audio::Cue::RouteEmbarked);
    refresh();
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
