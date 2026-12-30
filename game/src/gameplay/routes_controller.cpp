#include "gameplay/routes_controller.h"

#include <algorithm>
#include <memory>
#include <tuple>
#include <utility>
#include <vector>

#include "data/building_id.h"
#include "gameplay/building_hint.h"
#include "sim/game_session.h"
#include "ui/sprite_draw.h"
#include "ui/text_layout.h"

namespace opente::gameplay {

namespace {

constexpr int kGuardsPerStop = 4;

const sim::Market* market_of_stop(const sim::GameSession& session, const sim::Stop& stop) {
    if (!stop.market) return nullptr;
    return session.economy().market_hub(stop.market->region, stop.market->x, stop.market->y);
}

/// A stop's guards one by one.
std::vector<std::string> guard_list(const sim::Stop& stop) {
    std::vector<std::string> guards;
    for (const auto& [id, count] : stop.guards)
        for (int i = 0; i < count; ++i) guards.push_back(id);
    return guards;
}

int units(const std::map<std::string, int>& cargo) {
    int total = 0;
    for (const auto& [id, count] : cargo) total += count;
    return total;
}

void take_one(std::map<std::string, int>& counts, const std::string& id) {
    const auto found = counts.find(id);
    if (found != counts.end() && --found->second <= 0) counts.erase(found);
}

}  // namespace

RoutesController::RoutesController(SDL_Renderer* renderer, const data::DataRegistry& registry,
                                   sim::GameSession& session, render::SpriteCache& sprites,
                                   ui::UIManager& ui_manager, MessageStack& messages,
                                   audio::AudioSystem& audio, const input::KeyBindings& keys,
                                   Tips& tips, const core::UserSettings& settings)
    : registry_(&registry),
      session_(&session),
      sprites_(&sprites),
      ui_manager_(&ui_manager),
      messages_(&messages),
      audio_(&audio),
      tips_(&tips),
      settings_(&settings),
      dialog_(renderer, registry, audio, keys) {}

void RoutesController::open_panel(int canvas_w, int canvas_h) {
    if (panel_) return;
    session_->refresh_markets();
    if (session_->economy().markets().size() > 1) tips_->once("orou");
    auto panel = std::make_unique<ui::RoutePanel>(*registry_, *sprites_, *audio_);
    panel->on_new = [this] { leave_route([this] { start_new(); }); };
    panel->on_save = [this] { save(); };
    panel->on_delete = [this] { remove_route(); };
    panel->on_add_stop = [this] { add_stop(); };
    panel->on_fold = [this] {
        folded_ = !folded_;
        refresh();
    };
    panel->on_center = [this] {
        const int stop = selected_;
        if (stop < 0 || stop >= static_cast<int>(draft_.stops.size())) return;
        const auto& market = draft_.stops[static_cast<std::size_t>(stop)].market;
        if (market && on_center) on_center(market->region, market->x, market->y);
    };
    panel->on_pick_route = [this](int index) {
        const std::string name = session_->routes()[static_cast<std::size_t>(index)].name;
        leave_route([this, name] { load(name); });
    };
    panel->on_rename = [this](const std::string& name) {
        draft_.name = name;
        refresh();
    };
    panel->on_select_stop = [this](int stop) {
        selected_ = stop;
        refresh();
    };
    panel->on_market_button = [this](int stop) { market_menu(stop); };
    panel->on_transporter_button = [this](int stop) { transporter_menu(stop); };
    panel->on_guard_slot = [this](int stop, int slot, bool shift) {
        guard_menu(stop, slot, shift);
    };
    panel->on_cargo = [this](int stop, const std::string& good) {
        change_cargo(stop, good, false);
    };
    panel->on_good = [this](const std::string& good, bool add) {
        change_cargo(selected_, good, add);
    };
    panel_ = panel.get();
    ui_manager_->open(std::move(panel), canvas_w, canvas_h);

    if (draft_.stops.empty()) {
        start_new();
        return;
    }
    refresh();
    // A route still waiting for its first market asks for it again.
    if (!draft_.stops.front().market) {
        selected_ = 0;
        refresh();
        market_menu(0);
    }
}

void RoutesController::close_panel() {
    if (!panel_) return;
    ui_manager_->close(panel_);
    panel_ = nullptr;
}

void RoutesController::edit(const std::string& route) {
    if (!panel_ || route == saved_name_) return;
    const auto& routes = session_->routes();
    if (std::none_of(routes.begin(), routes.end(),
                     [&](const sim::Route& r) { return r.name == route; }))
        return;
    panel_->close_menu();
    leave_route([this, route] { load(route); });
}

int RoutesController::panel_right() const {
    return panel_ ? panel_->bounds().x + panel_->bounds().w : 0;
}

std::string RoutesController::hint(int x, int y) const {
    if (!panel_) return {};
    // Over the listed market's name, what hovering the market itself says.
    if (panel_->over_market_name(x, y) && selected_ >= 0 &&
        selected_ < static_cast<int>(draft_.stops.size())) {
        const auto& market = draft_.stops[static_cast<std::size_t>(selected_)].market;
        const world::PlacedBuilding* hub =
            market ? session_->world().region(market->region).building_with_corner(market->x,
                                                                                   market->y)
                   : nullptr;
        if (hub) return building_hint(*registry_, session_->economy(), market->region, *hub);
    }
    return panel_->hint(x, y);
}

void RoutesController::update(float dt) {
    if (!panel_) return;
    refresh();  // prices move as time passes
    panel_->update(dt);
}

void RoutesController::refresh() {
    if (panel_) panel_->set_view(view());
}

ui::RouteView RoutesController::view() const {
    ui::RouteView out;
    out.name = draft_.name;
    out.selected = selected_;
    out.folded = folded_;
    for (const sim::Route& route : session_->routes()) out.routes.push_back(route.name);

    const std::string colour = std::to_string(session_->human().colour);
    for (std::size_t i = 0; i < draft_.stops.size(); ++i) {
        const sim::Stop& stop = draft_.stops[i];
        ui::RouteStopRow row;
        if (stop.market) {
            row.market = session_->market_name(*stop.market);
        } else {
            row.market = registry_->text("rout.labl.selm", "Select Market #[1 number]");
            ui::replace_token(row.market, "[1 number]", std::to_string(i + 1));
        }
        if (!stop.transporter.empty()) {
            row.transporter = "ui.d_ui.unit." + stop.transporter + ".pla" + colour;
            row.capacity = session_->capacity_of(stop.transporter);
        }
        for (const std::string& id : guard_list(stop))
            row.guards.push_back(
                {id, "ui.d_ui.guar." + id, registry_->guard(id).combat.name});
        for (const auto& [id, count] : stop.cargo) {
            const ui::RouteIcon icon{id, ui::commodity_icon(*sprites_, id),
                                     registry_->commodity(id).name};
            row.cargo.insert(row.cargo.end(), static_cast<std::size_t>(count), icon);
        }
        out.stops.push_back(std::move(row));
    }

    if (selected_ < 0 || selected_ >= static_cast<int>(draft_.stops.size())) return out;
    const sim::Stop& stop = draft_.stops[static_cast<std::size_t>(selected_)];
    const sim::Market* market = market_of_stop(*session_, stop);
    if (!market) return out;
    out.market = session_->market_name(*stop.market);

    // What is made here, then what is wanted here, then the rest, by name.
    const sim::Economy& economy = session_->economy();
    std::vector<std::tuple<int, std::string, std::string>> order;
    for (const auto& [id, good] : market->goods) {
        int key = 2;
        if (economy.produced(*market, id)) key = 0;
        else if (economy.demanded(*market, id)) key = 1;
        order.emplace_back(key, registry_->commodity(id).name, id);
    }
    std::sort(order.begin(), order.end());
    for (const auto& [key, name, id] : order) {
        const sim::MarketGood& good = market->goods.at(id);
        ui::RouteGoodRow row;
        row.id = id;
        row.name = name;
        row.icon = ui::commodity_icon(*sprites_, id);
        row.quantity = static_cast<int>(good.sellers.size());
        row.price = static_cast<int>(good.price);
        row.base = good.base;
        row.wanted = good.pool + good.workshop_want + good.merchant_want;
        row.demanded = economy.demanded(*market, id);
        row.produced = economy.produced(*market, id);
        out.goods.push_back(std::move(row));
    }
    return out;
}

void RoutesController::say(const std::string& key, const std::string& icon,
                           const std::string& token, const std::string& value) {
    std::string text = registry_->text(key, key);
    if (!token.empty()) ui::replace_token(text, token, value);
    messages_->show_text(text, icon);
}

bool RoutesController::unsaved() const {
    for (const sim::Route& route : session_->routes())
        if (route.name == saved_name_) return !(route == draft_);
    // A new route is worth keeping once it says anything.
    return !draft_.name.empty() ||
           std::any_of(draft_.stops.begin(), draft_.stops.end(),
                       [](const sim::Stop& s) { return s.market.has_value(); });
}

void RoutesController::ask(const std::string& title, const std::string& body,
                           std::function<void()> action) {
    confirmed_ = std::move(action);
    dialog_.open(title, body);
}

void RoutesController::handle_dialog_event(const SDL_Event& ui_event) {
    const ui::ConfirmDialog::Choice choice = dialog_.handle_event(ui_event);
    if (choice == ui::ConfirmDialog::Choice::None) return;
    const auto action = std::exchange(confirmed_, {});
    if (choice == ui::ConfirmDialog::Choice::Okay && action) action();
}

void RoutesController::leave_route(std::function<void()> action) {
    if (!settings_->warn_unsaved_route || !unsaved()) {
        action();
        return;
    }
    ask("", registry_->text("uist.misc.sdim", "Abandon unsaved changes to route?"),
        std::move(action));
}

void RoutesController::start_new() {
    draft_ = {};
    draft_.stops.resize(1);
    saved_name_.clear();
    selected_ = 0;
    refresh();
    // The first market is asked for straight away.
    market_menu(0);
}

void RoutesController::load(const std::string& name) {
    for (const sim::Route& route : session_->routes()) {
        if (route.name != name) continue;
        draft_ = route;
        saved_name_ = name;
        selected_ = 0;
    }
    refresh();
}

void RoutesController::settle_transporter(int index) {
    sim::Stop& stop = draft_.stops[static_cast<std::size_t>(index)];
    const auto options = session_->stop_transporters(session_->local(), draft_,
                                                     static_cast<std::size_t>(index));
    const auto usable =[&](const std::string& id) {
        return std::find(options.begin(), options.end(), id) != options.end();
    };
    if (usable(stop.transporter)) return;
    // The one the stop before departs on, if it will do here.
    const std::string before =
        index > 0 ? draft_.stops[static_cast<std::size_t>(index - 1)].transporter : "";
    if (usable(before)) stop.transporter = before;
    else if (!options.empty()) stop.transporter = options.front();
}

void RoutesController::add_stop() {
    if (draft_.stops.empty() || !draft_.stops.back().market) {
        if (!draft_.stops.empty()) market_menu(static_cast<int>(draft_.stops.size()) - 1);
        return;
    }
    session_->refresh_markets();
    const std::size_t index = draft_.stops.size();
    draft_.stops.emplace_back();
    const std::vector<sim::MarketRef> markets = session_->stop_markets(draft_, index);
    if (markets.empty()) {
        draft_.stops.pop_back();
        say("rout.labl.noma", "uerr");
        return;
    }
    draft_.stops.back().market = markets.front();
    settle_transporter(static_cast<int>(index));
    selected_ = static_cast<int>(index);
    refresh();
    panel_->show_stop(selected_);
    market_menu(selected_);
}

void RoutesController::market_menu(int index) {
    if (!panel_) return;
    session_->refresh_markets();
    const auto markets = session_->stop_markets(draft_, static_cast<std::size_t>(index));
    std::vector<ui::MenuItem> items;
    for (const sim::MarketRef& ref : markets) {
        std::string text = registry_->text("rout.labl.mmen", "[1 market name]  {pop. [2 pop]}");
        ui::replace_token(text, "[1 market name]", session_->market_name(ref));
        const sim::Market* market = session_->economy().market_hub(ref.region, ref.x, ref.y);
        ui::replace_token(text, "[2 pop]", std::to_string(market ? market->dwellings : 0));
        items.push_back({text, {}});
    }
    if (index > 0)
        items.push_back({registry_->text("rout.labl.rems", "* Remove this Stop *"), {}});
    if (items.empty()) {
        say("rout.labl.noma", "uerr");
        return;
    }
    const auto& picked = draft_.stops[static_cast<std::size_t>(index)].market;
    const auto found = picked ? std::find(markets.begin(), markets.end(), *picked)
                              : markets.end();
    const int current =
        found == markets.end() ? 0 : static_cast<int>(found - markets.begin());
    panel_->open_menu(std::move(items), index, false, current,
                      [this, index, markets](int item, bool) {
        const auto at = static_cast<std::size_t>(index);
        if (at >= draft_.stops.size()) return;
        if (item >= static_cast<int>(markets.size())) {
            draft_.stops.erase(draft_.stops.begin() + index);
            selected_ = index - 1;
        } else {
            draft_.stops[at].market = markets[static_cast<std::size_t>(item)];
            settle_transporter(index);
        }
        refresh();
    });
}

void RoutesController::transporter_menu(int index) {
    if (!panel_) return;
    const auto options = session_->stop_transporters(session_->local(), draft_,
                                                     static_cast<std::size_t>(index));
    const std::string& episode = session_->episode_id();
    const auto depot_name = [&](const std::string& id) -> std::string {
        const std::string& site = registry_->transporter(id).by_episode.at(episode).site;
        for (const auto& [key, building] : registry_->buildings())
            if (data::building_tag(key) == site) return building.name;
        return "none";
    };
    const auto hint = [&](const std::string& id) {
        const data::Transporter& type = registry_->transporter(id);
        const data::TransporterEpisodeStats& stats = type.by_episode.at(episode);
        const data::TransporterSpeed& s = stats.speed;
        const int speed = stats.path_type == "road"   ? s.road
                          : stats.path_type == "trai" ? s.trai
                          : stats.path_type == "rail" ? s.rail
                          : stats.path_type == "cana" ? s.cana
                          : stats.path_type == "deep" ? s.deep
                          : stats.path_type == "dese" ? s.dese
                                                      : s.none;
        std::string text = registry_->text(
            "uist.hint.tran",
            "[1 name]:  Depot: [2 depot]  Capacity: [3 capacity]  Cost: [4 cost]  Speed: [5 speed]");
        ui::replace_token(text, "[1 name]", type.name);
        ui::replace_token(text, "[2 depot]", depot_name(id));
        ui::replace_token(text, "[3 capacity]", std::to_string(stats.capacity));
        ui::replace_token(text, "[4 cost]", std::to_string(stats.cost));
        ui::replace_token(text, "[5 speed]", std::to_string(speed));
        return text;
    };
    // Listed by name, those without a depot here after those that can be picked.
    struct Entry {
        std::string id;
        bool usable;
    };
    std::vector<Entry> entries;
    for (const std::string& id : options) entries.push_back({id, true});
    if (settings_->list_all_transporters) {
        for (const std::string& id :
             session_->depotless_transporters(session_->local(), draft_,
                                              static_cast<std::size_t>(index)))
            entries.push_back({id, false});
    }
    std::sort(entries.begin(), entries.end(), [&](const Entry& a, const Entry& b) {
        if (a.usable != b.usable) return a.usable;
        return registry_->transporter(a.id).name < registry_->transporter(b.id).name;
    });
    if (entries.empty()) return;

    std::vector<ui::MenuItem> items;
    std::vector<std::string> ids;
    int current = 0;
    for (const Entry& entry : entries) {
        const data::Transporter& type = registry_->transporter(entry.id);
        std::string text =
            entry.usable
                ? registry_->text("rout.labl.tram", "[1 transporter name] ([2 cargo])")
                : registry_->text("rout.labl.itrm", "[1 transporter name] ([2 depot])");
        ui::replace_token(text, "[1 transporter name]", type.name);
        ui::replace_token(text, "[2 cargo]", std::to_string(session_->capacity_of(entry.id)));
        ui::replace_token(text, "[2 depot]", depot_name(entry.id));
        if (entry.id == draft_.stops[static_cast<std::size_t>(index)].transporter)
            current = static_cast<int>(ids.size());
        ids.push_back(entry.id);
        items.push_back({text, hint(entry.id), entry.usable});
    }
    panel_->open_menu(std::move(items), index, true, current,
                      [this, index, ids](int item, bool) {
        const auto at = static_cast<std::size_t>(index);
        if (at >= draft_.stops.size() || item >= static_cast<int>(ids.size())) return;
        sim::Stop& stop = draft_.stops[at];
        stop.transporter = ids[static_cast<std::size_t>(item)];
        const int excess = units(stop.cargo) - session_->capacity_of(stop.transporter);
        if (excess > 0) {
            std::string text = registry_->text(
                "rout.labl.perr", "Your payload is [1 number] too large for a [2 transporter].");
            ui::replace_token(text, "[1 number]", std::to_string(excess));
            ui::replace_token(text, "[2 transporter]",
                              registry_->transporter(stop.transporter).name);
            messages_->show_text(text, "uerr");
        }
        refresh();
    });
}

void RoutesController::guard_menu(int index, int slot, bool shift_click) {
    if (!panel_ || index >= static_cast<int>(draft_.stops.size())) return;
    const sim::Stop& stop = draft_.stops[static_cast<std::size_t>(index)];
    const sim::Market* market = market_of_stop(*session_, stop);
    if (!market) return;
    const std::vector<std::string> held = guard_list(stop);
    const std::string old =
        slot < static_cast<int>(held.size()) ? held[static_cast<std::size_t>(slot)] : "";

    std::vector<ui::MenuItem> items;
    std::vector<std::string> ids;
    for (const std::string& id : registry_->episode(session_->episode_id()).guards) {
        const auto price =
            session_->economy().guard_price(*market, id, session_->technologies());
        if (!price) continue;
        std::string text = registry_->text("rout.labl.gmen", "[1 guard name] $[2 price]");
        ui::replace_token(text, "[1 guard name]", registry_->guard(id).combat.name);
        ui::replace_token(text, "[2 price]", std::to_string(*price));
        items.push_back({text, registry_->text("rout.hint.gadd", "")});
        ids.push_back(id);
    }
    if (!old.empty())
        items.push_back({registry_->text("rout.labl.remg", "* Remove This Guard *"),
                         registry_->text("rout.hint.grem", "")});
    if (items.empty()) return;
    panel_->open_menu(
        std::move(items), index, false, 0,
        [this, index, old, ids, shift_click](int item, bool shift) {
            const bool removing = item >= static_cast<int>(ids.size());
            const bool everywhere = shift || shift_click;
            for (std::size_t i = 0; i < draft_.stops.size(); ++i) {
                if (!everywhere && static_cast<int>(i) != index) continue;
                sim::Stop& target = draft_.stops[i];
                if (removing) {
                    take_one(target.guards, old);
                    continue;
                }
                // A new guard takes the clicked one's place.
                if (static_cast<int>(i) == index && !old.empty())
                    take_one(target.guards, old);
                if (static_cast<int>(guard_list(target).size()) < kGuardsPerStop)
                    ++target.guards[ids[static_cast<std::size_t>(item)]];
            }
            refresh();
        });
}

void RoutesController::change_cargo(int index, const std::string& good, bool add) {
    if (index < 0 || index >= static_cast<int>(draft_.stops.size())) return;
    sim::Stop& stop = draft_.stops[static_cast<std::size_t>(index)];
    if (!add) {
        if (!stop.cargo.count(good)) return;
        take_one(stop.cargo, good);
        audio_->play(audio::Cue::CargoRemoved);
    } else if (stop.transporter.empty()) {
        say("rout.labl.notr", "uerr");
    } else if (settings_->prevent_overload &&
               units(stop.cargo) + 1 > session_->capacity_of(stop.transporter)) {
        // With this off a stop can be overloaded while it is being written; the
        // route still cannot be saved that way.
        say("rout.labl.aerr", "uerr", "[1 transporter]",
            registry_->transporter(stop.transporter).name);
    } else {
        ++stop.cargo[good];
        audio_->play(audio::Cue::CargoAdded);
    }
    refresh();
}

void RoutesController::save() {
    const sim::Result result = session_->apply(
        {session_->local(), sim::command::SaveRoute{draft_, saved_name_}});
    if (const char* refusal = result.refusal()) {
        say(std::string("rout.labl.") + refusal, "uerr");
        return;
    }
    // Only a route saved before can have merchants to tell of the change.
    const bool existing = !saved_name_.empty() && saved_name_ == draft_.name;
    saved_name_ = draft_.name;
    audio_->play(audio::Cue::RouteSaved);
    if (existing) say("rout.labl.savn", "tips");
    if (settings_->close_route_after_saving && on_saved)
        on_saved();
    else
        refresh();
}

void RoutesController::remove_route() {
    if (saved_name_.empty()) {
        start_new();
        return;
    }
    std::string question = registry_->text(
        "rout.labl.drom", "Are you sure you want to delete route \"[1 route name]\"?");
    ui::replace_token(question, "[1 route name]", saved_name_);
    ask(registry_->text("rout.labl.drot", "Delete Route"), question, [this] {
        const std::string name = saved_name_;
        session_->apply({session_->local(), sim::command::DeleteRoute{name}});
        say("rout.labl.nrte", "tips", "[1 route name]", name);
        start_new();
    });
}

}  // namespace opente::gameplay
