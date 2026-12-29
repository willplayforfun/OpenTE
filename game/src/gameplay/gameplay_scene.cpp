#include "gameplay/gameplay_scene.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <utility>

#include "gameplay/building_hint.h"
#include "gameplay/event_icons.h"
#include "gameplay/event_text.h"
#include "gameplay/merchant_text.h"
#include "render/area_overlay.h"
#include "render/iso.h"
#include "sim/game_session.h"
#include "sim/trading.h"
#include "ui/hud.h"
#include "ui/number_format.h"
#include "ui/scaling.h"
#include "ui/text_layout.h"

namespace opente::gameplay {

namespace {

constexpr float kPanSpeed = 600.0f;  // world-pixels/sec at zoom 1.0
constexpr float kZoomStep = 0.1f;

/// The pointer in the window.
SDL_Point mouse_position() {
    SDL_Point at{};
    SDL_GetMouseState(&at.x, &at.y);
    return at;
}

}  // namespace

GameplayScene::GameplayScene(SDL_Window* window,
                             SDL_Renderer* renderer,
                             const data::DataRegistry& registry,
                             audio::AudioSystem& audio,
                             const input::KeyBindings& keys,
                             sim::GameSession& session)
    : window_(window),
      renderer_(renderer),
      registry_(&registry),
      audio_(&audio),
      keys_(&keys),
      session_(&session),
      world_(&session.world()),
      view_sprites_(renderer, registry),
      map_sprites_(renderer, registry),
      map_renderer_(renderer, registry, session, map_sprites_),
      map_labels_(renderer, registry, session, map_sprites_),
      region_view_(registry, view_sprites_),
      episode_view_(registry, view_sprites_),
      messages_(registry, view_sprites_, audio),
      construction_(renderer, registry, session, view_sprites_, ui_manager_, messages_,
                    audio),
      advances_(registry, session, view_sprites_, ui_manager_, messages_, audio),
      merchants_(registry, session, view_sprites_, ui_manager_, messages_, audio),
      routes_(renderer, registry, session, view_sprites_, ui_manager_, messages_, audio, keys),
      windows_({registry, session, view_sprites_, messages_, audio}, ui_manager_),
      combat_(registry, session, view_sprites_, audio),
      graduation_(registry, session, view_sprites_, audio)
{
    session_->set_combat_enabled(!g_disable_combat);
    dev_tools_.on_ability_offered = [this](int merchant) {
        return session_->offer_ability(merchant);
    };
    dev_tools_.on_ambush = [this](int merchant) {
        return session_->force_encounter(merchant);
    };
    dev_tools_.on_episode_selected = [this](const std::string& id) { dev_episode_ = id; };
    dev_tools_.on_region_selected = [this](int index) { activate_region(index); };
    dev_tools_.on_zoom_selected = [this](float zoom) { set_zoom_centered(zoom); };
    dev_tools_.on_advance_preview = [this](const std::string& id) {
        advances_.preview_dialog(id);
    };
    dev_tools_.on_spawn_selected = [this](const std::string& id) {
        set_view(View::Terrain);
        construction_.begin_spawn(id);
    };

    dev_tools_.on_merchant_transporter = [this](int merchant, const std::string& id) {
        session_->equip_merchant(merchant, id);
    };
    dev_tools_.on_event_forced = [this](const std::string& type) {
        return session_->force_event(type);
    };

    windows_.on_travel = [this](int region, int tx, int ty) {
        set_view(View::Terrain);
        activate_region(region);
        center_on(tx, ty);
    };

    merchants_.on_center = [this](int region, int tx, int ty) {
        activate_region(region);
        center_on(tx, ty);
    };
    routes_.on_center = merchants_.on_center;
    routes_.on_saved = [this] { show_side_panel(""); };
    merchants_.on_edit_route = [this](const std::string& route) {
        show_side_panel("rout");
        if (!route.empty()) routes_.edit(route);
    };

    if (!ui_manager_.init(renderer_, registry.game_data_dir())) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "GameplayScene: UIManager::init failed");
    }

    update_ui_layout();
    auto hud = std::make_unique<ui::HudBars>(renderer_, registry, audio);
    hud_ptr_ = hud.get();
    hud->on_mode_clicked = [this](const std::string& tag) {
        if (tag == "game") {
            wants_main_menu_ = true;
            return;
        }
        if (tag == "terr") { set_view(View::Terrain); return; }
        if (tag == "regi") { set_view(View::Region); return; }
        if (tag == "worl") { set_view(View::Episode); return; }
        // The rest toggle the side panels. The HUD has already updated its
        // active mode.
        show_side_panel(hud_ptr_->active_mode());
    };
    // Top-bar Game-Speed dropdown; code 0 is PAUSE.
    hud->on_speed_selected = [this](int code, const std::string&) {
        session_->set_speed(code);
        update_hud_state();
    };
    // Top-bar Region dropdown: switch the active region. Picking the current one
    // does nothing.
    hud->on_region_selected = [this](int index) {
        if (index != active_region_index_ && index >= 0 && index < world_->region_count())
            activate_region(index);
    };
    ui_manager_.set_hud(std::move(hud), ui_w_, ui_h_);

    build_world_views();
}

void GameplayScene::suspend() {
    wants_main_menu_ = false;
    stop_panning();
}

void GameplayScene::stop_panning() {
    pan_left_ = pan_right_ = pan_up_ = pan_down_ = false;
}

// The camera is kept as the point in the middle of the window, so that it is the
// same place in a window of another size.

nlohmann::json GameplayScene::view_state() const {
    int win_w = 0, win_h = 0;
    SDL_GetWindowSize(window_, &win_w, &win_h);
    return {{"region", active_region_index_},
            {"x", camera_.world_pixel_offset.x + win_w / (2.0f * camera_.zoom)},
            {"y", camera_.world_pixel_offset.y + win_h / (2.0f * camera_.zoom)},
            {"zoom", camera_.zoom},
            {"told_of_leavers", told_of_leavers_},
            {"shown_tips", construction_.shown_tips()}};
}

void GameplayScene::restore_view(const nlohmann::json& view) {
    try {
        told_of_leavers_ = view.value("told_of_leavers", told_of_leavers_);
        construction_.set_shown_tips(view.value("shown_tips", std::set<std::string>{}));

        const int region = view.at("region").get<int>();
        if (region < 0 || region >= world_->region_count()) return;
        const float x = view.at("x").get<float>();
        const float y = view.at("y").get<float>();
        camera_.set_zoom(view.at("zoom").get<float>());
        activate_region(region);

        int win_w = 0, win_h = 0;
        SDL_GetWindowSize(window_, &win_w, &win_h);
        camera_.world_pixel_offset = {x - win_w / (2.0f * camera_.zoom),
                                      y - win_h / (2.0f * camera_.zoom)};
    } catch (const nlohmann::json::exception& e) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "The saved view was not used: %s", e.what());
    }
}

void GameplayScene::announce(const std::string& text, bool failed) {
    messages_.show_text(text, failed ? "uerr" : "tips");
}

void GameplayScene::update_hud_state() {
    hud_ptr_->set_date(ui::format_year(*registry_, session_->year()));

    // The speed field: "x 1", "x 1/2", or the Paused string.
    const int speed = session_->speed();
    if (session_->paused())
        hud_ptr_->set_speed(registry_->text("uist.misc.paus", "Paused"));
    else if (speed < sim::GameSession::kNormalSpeed)
        hud_ptr_->set_speed("x 1/" + std::to_string(sim::GameSession::kNormalSpeed / speed));
    else
        hud_ptr_->set_speed("x " + std::to_string(speed / sim::GameSession::kNormalSpeed));

    hud_ptr_->set_treasury(ui::format_number(session_->money()));
}

void GameplayScene::show_side_panel(std::string mode) {
    for (const ModePanel& entry : side_panels_)
        if (entry.mode != mode) entry.panel->close_panel();
    hud_ptr_->set_active_mode(mode);
    for (const ModePanel& entry : side_panels_)
        if (entry.mode == mode) entry.panel->open_panel(ui_w_, ui_h_);
}

void GameplayScene::announce_trade_events() {
    for (const sim::TradeEvent& event : session_->take_trade_events()) {
        const sim::Merchant& merchant =
            session_->merchants()[static_cast<std::size_t>(event.merchant)];
        if (merchant.owner != session_->human().number) continue;
        if (event.kind == sim::TradeEvent::Kind::Spent) {
            audio_->map_event(audio::Cue::CharacterPaid, merchant.region,
                              static_cast<float>(merchant.x), static_cast<float>(merchant.y),
                              true);
            continue;
        }
        std::string text;
        if (event.kind == sim::TradeEvent::Kind::Graduated) {
            text = registry_->text("uist.mess.grad",
                                   "[1 character name] has gained an Ability: "
                                   "[2 ability name]!");
            ui::replace_token(text, "[1 character name]", merchant.name);
            ui::replace_token(text, "[2 ability name]",
                              registry_->ability(event.ability).name);
        } else if (event.kind == sim::TradeEvent::Kind::Captured) {
            text = event.route.empty()
                       ? registry_->text("uist.mess.kidn",
                                         "[1 character name] has returned to your "
                                         "headquarters.")
                       : registry_->text("uist.mess.kidr",
                                         "[1 character name] has returned to your "
                                         "headquarters (formerly on route "
                                         "\"[2 route name]\").");
            // The two strings word their first placeholder differently.
            const std::size_t open = text.find("[1");
            const std::size_t close = text.find(']', open);
            if (close != std::string::npos)
                text.replace(open, close - open + 1, merchant.name);
            ui::replace_token(text, "[2 route name]", event.route);
        } else if (event.kind == sim::TradeEvent::Kind::Impatient) {
            text = registry_->text("uist.mess.mimp", "[1 character] is waiting at [2 market].");
            ui::replace_token(text, "[1 character]", merchant.name);
            ui::replace_token(text, "[2 market]", event.market);
        } else {
            text = registry_->text("uist.mess.aban",
                                   "[1 character name] has abandoned [2 route name]: "
                                   "[3 market name] cannot be reached.");
            ui::replace_token(text, "[1 character name]", merchant.name);
            ui::replace_token(text, "[2 route name]", event.route);
            ui::replace_token(text, "[3 market name]", event.market);
        }
        messages_.show_text(text, "tips");
    }
}

int GameplayScene::panel_right() const {
    int right = 0;
    for (const ModePanel& entry : side_panels_)
        right = std::max(right, entry.panel->panel_right());
    return right;
}

void GameplayScene::set_view(View view) {
    if (view != view_) windows_.close_all();
    if (view != View::Terrain) {
        show_side_panel("");
        stop_panning();
    }
    if (view == View::Region && view_ != View::Region) region_view_.reset();
    view_ = view;
    hud_ptr_->set_view(view == View::Region ? "regi" : view == View::Episode ? "worl" : "terr");
    hud_ptr_->set_tooltip("");
}

ui::Rect GameplayScene::region_map_area() const {
    // The map runs a pixel under the bottom bar.
    constexpr int kOverlap = 1;
    return {0, ui::HudBars::kTopBarH, ui_w_,
            ui_h_ - ui::HudBars::kTopBarH - ui::HudBars::kBottomBarH + kOverlap};
}

void GameplayScene::center_on(int tx, int ty) {
    render::Vec2 at = render::tile_to_world(tx + 0.5f, ty + 0.5f);
    at.y -= active_terrain_renderer().sample_height(tx, ty) * render::kPixelsPerAltiUnit;
    int win_w = 0, win_h = 0;
    SDL_GetWindowSize(window_, &win_w, &win_h);
    camera_.world_pixel_offset = {at.x - win_w / (2.0f * camera_.zoom),
                                  at.y - win_h / (2.0f * camera_.zoom)};
}

bool GameplayScene::handle_map_view_event(const SDL_Event& event, const SDL_Event& ui_event) {
    if (event.type == SDL_KEYDOWN) {
        const std::optional<input::Action> action = keys_->action(event.key);
        if (action == input::Action::Back && !event.key.repeat) {
            if (!windows_.close_top()) set_view(View::Terrain);
        }
        if (view_ == View::Episode && action == input::Action::Confirm)
            set_view(View::Terrain);
        if (view_ == View::Region && action == input::Action::ToggleLabels)
            region_view_.toggle_labels();
        return true;  // no construction or panning from a map view
    }
    const bool motion = event.type == SDL_MOUSEMOTION;
    const bool click = event.type == SDL_MOUSEBUTTONDOWN &&
                       (event.button.button == SDL_BUTTON_LEFT ||
                        event.button.button == SDL_BUTTON_RIGHT);

    if (view_ == View::Episode) {
        if (motion) episode_view_.on_mouse_move(ui_event.motion.x, ui_event.motion.y);
        if (click && event.button.button == SDL_BUTTON_LEFT) {
            const int region = episode_view_.region_at(ui_event.button.x, ui_event.button.y);
            if (region >= 0 && region < world_->region_count()) {
                audio_->play(audio::Cue::MenuClick);
                activate_region(region);
                set_view(View::Terrain);
            }
        }
        return motion || click || event.type == SDL_MOUSEBUTTONUP ||
               event.type == SDL_MOUSEWHEEL;
    }

    // Region Map: the HUD bars stay up and come first.
    const bool consumed = ui_manager_.handle_event(ui_event);
    if (consumed) return true;
    const world::Region& reg = active_region();
    const ui::Rect area = region_map_area();
    if (click) {
        const bool right = event.button.button == SDL_BUTTON_RIGHT;
        const int x = ui_event.button.x, y = ui_event.button.y;
        if (!region_view_.click_keys(reg, area, x, y, right) &&
            !(SDL_GetModState() & (KMOD_SHIFT | KMOD_CTRL))) {
            const auto tile = region_view_.tile_at(reg, active_terrain_renderer(), area, x, y);
            if (tile && right) {
                const SDL_Point at = region_view_.position_of(reg, active_terrain_renderer(),
                                                               area, tile->x, tile->y);
                const SDL_Point canvas{ui_w_, ui_h_};
                if (!windows_.open_market(active_region_index_, tile->x, tile->y, at, canvas))
                    windows_.open_signpost(active_region_index_, tile->x, tile->y, at, canvas);
            } else if (tile) {
                center_on(tile->x, tile->y);
                set_view(View::Terrain);
            }
        }
    }
    return motion || click || event.type == SDL_MOUSEWHEEL;
}

void GameplayScene::build_world_views() {
    episode_view_.set_episode(session_->episode_id());

    // Build one tileset + renderer per region. unique_ptr ownership ensures
    // the TerrainTileset addresses are stable even if the vectors resize.
    for (int i = 0; i < world_->region_count(); ++i) {
        const world::Region& reg = world_->region(i);
        terrain_tilesets_.push_back(std::make_unique<render::TerrainTileset>(
            render::TerrainTileset::load(renderer_, registry_->game_data_dir(),
                                         *registry_, reg.culture_set())));
        terrain_renderers_.push_back(
            std::make_unique<render::TerrainRenderer>(renderer_, reg));
        terrain_renderers_.back()->set_tileset(terrain_tilesets_.back().get());
    }

    // A game opens on the family's headquarters, zoomed all the way in. The zoom
    // comes first, as centring depends on it.
    camera_.set_zoom(render::Camera::kMaxZoom);
    activate_region(session_->home().region);
    play_region_music();  // even if it is the region the view starts on
    center_on(session_->home().x, session_->home().y);
    update_hud_state();
}

void GameplayScene::play_region_music() {
    const auto episode = registry_->episodes().find(session_->episode_id());
    if (episode == registry_->episodes().end()) return;
    const std::string& id = active_region().id();
    for (const data::EpisodeRegion& region : episode->second.regions)
        if (session_->episode_id() + "_" + region.id == id) audio_->play_region_music(region.music);
}

void GameplayScene::activate_region(int index) {
    // The build menu starts afresh, as each region has its own buildings.
    const bool reopen_menu = construction_.panel_open() && index != active_region_index_;
    if (reopen_menu) construction_.close_panel();
    construction_.set_region(index);
    advances_.set_region(index);
    if (reopen_menu) construction_.open_panel(ui_w_, ui_h_);
    windows_.close_all();
    map_renderer_.reset_animations();
    const bool changed = index != active_region_index_;
    active_region_index_ = index;
    if (changed) play_region_music();
    const world::Region& reg = world_->region(index);

    const std::string& culture = reg.culture_set();
    std::cout << "Active region '" << reg.name()
              << "' (episode: " << session_->episode_id()
              << ", culture: " << (culture.empty() ? "unknown" : culture)
              << ", " << reg.width() << "x" << reg.height() << ")\n";

    hud_ptr_->set_region_name(reg.name());
    // Feed the top-bar Region dropdown the episode's region list + current.
    std::vector<std::string> names;
    names.reserve(world_->region_count());
    for (int i = 0; i < world_->region_count(); ++i)
        names.push_back(world_->region(i).name());
    hud_ptr_->set_regions(std::move(names), active_region_index_);

    if (!reg.regions().empty()) {
        const world::Headquarters& hq = reg.regions().front().headquarters;
        center_on(static_cast<int>(hq.x), static_cast<int>(hq.y));
    }
}

GameplayScene::~GameplayScene() {
    ui_manager_.shutdown();
}

// ---------------------------------------------------------------------------
// Scene interface
// ---------------------------------------------------------------------------

void GameplayScene::update_ui_layout() {
    int win_w = 0, win_h = 0;
    SDL_GetWindowSize(window_, &win_w, &win_h);
    const float scale = ui::fitted_ui_scale(win_w, win_h);
    // Rounded up, so the bars always reach the window edges. The margin keeps
    // float error from adding a pixel to an exact fit.
    const int w = static_cast<int>(std::ceil(win_w / scale - 0.001f));
    const int h = static_cast<int>(std::ceil(win_h / scale - 0.001f));
    if (scale == ui_scale_ && w == ui_w_ && h == ui_h_) return;
    ui_scale_ = scale;
    ui_w_ = w;
    ui_h_ = h;
    ui_manager_.resize(ui_w_, ui_h_);
}

float GameplayScene::view_scale() const {
    if (view_ != View::Episode) return ui_scale_;
    int win_w = 0, win_h = 0;
    SDL_GetWindowSize(window_, &win_w, &win_h);
    return std::min(static_cast<float>(win_w) / ui::kBaseW,
                    static_cast<float>(win_h) / ui::kBaseH);
}

void GameplayScene::update_dialog_canvas() {
    const float scale = view_scale();
    int win_w = 0, win_h = 0;
    SDL_GetWindowSize(window_, &win_w, &win_h);
    // Rounded up, so the dimming reaches the window edges.
    const int width = static_cast<int>(std::ceil(win_w / scale - 0.001f));
    const int height = static_cast<int>(std::ceil(win_h / scale - 0.001f));
    advances_.set_dialog_canvas(width, height);
    combat_.set_dialog_canvas(width, height);
    graduation_.set_dialog_canvas(width, height);
}

SDL_Event GameplayScene::to_ui_coords(SDL_Event event) const {
    const float scale = view_scale();
    const auto scale_down = [scale](auto& v) {
        v = static_cast<int>(v / scale);
    };
    switch (event.type) {
        case SDL_MOUSEMOTION:
            scale_down(event.motion.x);
            scale_down(event.motion.y);
            break;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
            scale_down(event.button.x);
            scale_down(event.button.y);
            break;
        case SDL_MOUSEWHEEL:
            scale_down(event.wheel.mouseX);
            scale_down(event.wheel.mouseY);
            break;
        default:
            break;
    }
    return event;
}

bool GameplayScene::handle_event(const SDL_Event& event) {
    update_ui_layout();
    const SDL_Event ui_event = to_ui_coords(event);

    // Dev-GUI toggle — highest priority, before ImGui and the UI layer.
    if (event.type == SDL_KEYDOWN &&
        event.key.keysym.scancode == SDL_SCANCODE_GRAVE) {
        dev_tools_.toggle();
        return true;
    }

    // Suppress game input while ImGui has keyboard/mouse focus.
    const ImGuiIO& io = ImGui::GetIO();
    if (io.WantCaptureKeyboard &&
        (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP))
        return false;
    if (io.WantCaptureMouse && event.type == SDL_MOUSEWHEEL)
        return false;

    // A question holds everything else up.
    if (question_open()) {
        const bool input = event.type == SDL_KEYDOWN || event.type == SDL_KEYUP ||
                           event.type == SDL_MOUSEMOTION || event.type == SDL_MOUSEWHEEL ||
                           event.type == SDL_MOUSEBUTTONDOWN ||
                           event.type == SDL_MOUSEBUTTONUP;
        if (!input) return false;
        if (combat_.dialog_open()) {
            update_dialog_canvas();
            combat_.handle_dialog_event(ui_event);
        } else if (graduation_.dialog_open()) {
            update_dialog_canvas();
            graduation_.handle_dialog_event(ui_event);
        } else if (advances_.dialog_open()) {
            update_dialog_canvas();
            advances_.handle_dialog_event(ui_event);
        } else {
            routes_.handle_dialog_event(ui_event);
        }
        return true;
    }
    // While a route's name is typed, the keys are its letters and not shortcuts.
    if (routes_.typing() && (event.type == SDL_TEXTINPUT || event.type == SDL_KEYDOWN ||
                             event.type == SDL_KEYUP)) {
        ui_manager_.handle_event(ui_event);
        return true;
    }

    std::optional<input::Action> action;
    if (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) action = keys_->action(event.key);
    if (action && input::KeyBindings::is_button(*action) && !event.key.repeat)
        audio_->play(event.type == SDL_KEYDOWN ? audio::Cue::ShortcutDown
                                               : audio::Cue::ShortcutUp);

    if (event.type == SDL_KEYDOWN) {
        if (action == input::Action::Pause) {
            // Code 0 is PAUSE on the speed menu. A held key toggles only once.
            if (!event.key.repeat) session_->set_speed(0);
            return true;
        }
        if (action == input::Action::QuickSave) {
            if (!event.key.repeat) wants_quick_save_ = true;
            return true;
        }
        if (action == input::Action::TerrainView) { set_view(View::Terrain); return true; }
        if (action == input::Action::RegionView) { set_view(View::Region); return true; }
        if (action == input::Action::EpisodeView) { set_view(View::Episode); return true; }
    }
    if (view_ != View::Terrain) {
        if (io.WantCaptureMouse &&
            (event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP))
            return false;
        return handle_map_view_event(event, ui_event);
    }

    if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT &&
        !io.WantCaptureMouse &&
        messages_.click(ui_manager_.fonts(), panel_right(), ui_w_,
                        ui_event.button.x, ui_event.button.y))
        return true;

    // UI widget layer gets priority over game input.
    if (ui_manager_.handle_event(ui_event))
        return true;
    // A click on an event's icon does not reach the map under it.
    if (event.type == SDL_MOUSEBUTTONDOWN && !io.WantCaptureMouse &&
        event_under(ui_event.button.x, ui_event.button.y))
        return true;

    switch (event.type) {
        case SDL_KEYDOWN:
        case SDL_KEYUP: {
            const bool down = (event.type == SDL_KEYDOWN);
            if (!action) break;
            switch (*action) {
                case input::Action::Back:
                    if (down && !event.key.repeat) {
                        if (construction_.is_active())
                            construction_.cancel_and_deselect();
                        else if (std::any_of(
                                     side_panels_.begin(), side_panels_.end(),
                                     [](const ModePanel& e) { return e.panel->panel_open(); }))
                            show_side_panel("");
                        else if (!windows_.close_top())
                            wants_main_menu_ = true;
                    }
                    return true;
                case input::Action::BuildMenu:
                    if (down) show_side_panel(construction_.panel_open() ? "" : "cons");
                    return true;
                case input::Action::PanLeft:  pan_left_  = down; return true;
                case input::Action::PanRight: pan_right_ = down; return true;
                case input::Action::PanUp:    pan_up_    = down; return true;
                case input::Action::PanDown:  pan_down_  = down; return true;
                case input::Action::ToggleLabels:
                    if (down && !event.key.repeat) map_labels_.toggle_places();
                    return true;
                case input::Action::ToggleMerchantNames:
                    if (down && !event.key.repeat) map_labels_.toggle_merchants();
                    return true;
                default: break;
            }
            break;
        }

        case SDL_MOUSEMOTION:
            if (construction_.is_active()) {
                const world::Tile tile = terrain_view().tile_at({event.motion.x, event.motion.y});
                construction_.on_mouse_move(tile.x, tile.y);
            }
            return false;  // don't consume — let camera hover work

        case SDL_MOUSEBUTTONDOWN: {
            const SDL_Point screen{event.button.x, event.button.y};
            const world::Tile tile = terrain_view().tile_at(screen);
            if (!construction_.is_active()) {
                if (io.WantCaptureMouse || (SDL_GetModState() & (KMOD_SHIFT | KMOD_CTRL)))
                    break;
                const std::optional<int> sent = dev_tools_.merchant_to_send();
                if (sent && event.button.button == SDL_BUTTON_LEFT) {
                    session_->send_merchant(*sent, active_region_index_, tile.x, tile.y);
                    return true;
                }
                // Buildings open on a left click, signposts on either.
                const bool left = event.button.button == SDL_BUTTON_LEFT;
                const bool right = event.button.button == SDL_BUTTON_RIGHT;
                if (left && open_building_window_at(screen)) return true;
                if ((left || right) && open_signpost_window_at(screen)) return true;
                break;
            }
            if (io.WantCaptureMouse) return false;  // a click on a developer window
            construction_.on_mouse_move(tile.x, tile.y);
            if (event.button.button == SDL_BUTTON_LEFT) construction_.on_left_click();
            else if (event.button.button == SDL_BUTTON_RIGHT) construction_.on_right_click();
            return true;
        }

        case SDL_MOUSEWHEEL:
            if (event.wheel.y != 0) {
                set_zoom_at(camera_.zoom + (event.wheel.y > 0 ? kZoomStep : -kZoomStep),
                            {static_cast<float>(event.wheel.mouseX),
                             static_cast<float>(event.wheel.mouseY)});
            }
            return true;

        default:
            break;
    }
    return false;
}

void GameplayScene::update(float dt) {
    windows_.update(dt);
    construction_.update(dt);
    update_audio(dt);
    session_->set_combat_enabled(!g_disable_combat);
    if (!construction_.is_active()) session_->advance(dt * 1000.0);
    if (!advances_.dialog_open() && !routes_.dialog_open() && !graduation_.dialog_open())
        combat_.update();
    if (!advances_.dialog_open() && !routes_.dialog_open() && !combat_.dialog_open())
        graduation_.update();
    announce_house_events();
    announce_events();
    messages_.update(dt);
    advances_.update(dt);
    merchants_.update(dt);
    routes_.update(dt);
    announce_trade_events();
    update_hud_state();
    update_hint();
    // Keys let go while the question is up are never seen.
    if (question_open()) stop_panning();
    const float distance = kPanSpeed * dt / camera_.zoom;
    if (pan_left_)  camera_.world_pixel_offset.x -= distance;
    if (pan_right_) camera_.world_pixel_offset.x += distance;
    if (pan_up_)    camera_.world_pixel_offset.y -= distance;
    if (pan_down_)  camera_.world_pixel_offset.y += distance;
}

void GameplayScene::announce_house_events() {
    for (const sim::HouseEvent& event : session_->take_house_events()) {
        if (event.sounds)
            audio_->map_event(event.built ? audio::Cue::HouseBuilt : audio::Cue::HouseLost,
                              event.region, static_cast<float>(event.x),
                              static_cast<float>(event.y),
                              event.owner == 0 || event.owner == session_->human().number);
        if (!event.built && !told_of_leavers_) {
            told_of_leavers_ = true;
            messages_.show("ldwe", "tips");
        }
    }
}

void GameplayScene::announce_events() {
    for (const sim::EventNotice& notice : session_->take_event_notices()) {
        const std::string text = event_message(*registry_, notice, session_->episode_id());
        if (!text.empty()) messages_.show_event(text, event_icon(notice.event.type));
    }
}

const sim::ActiveEvent* GameplayScene::event_under(int ux, int uy) const {
    if (view_ == View::Episode) return nullptr;
    return event_icon_at(session_->events().active(), ui_w_, ui_h_, {ux, uy});
}

void GameplayScene::update_audio(float dt) {
    if (view_ == View::Terrain) {
        SDL_Point window{};
        SDL_GetWindowSize(window_, &window.x, &window.y);
        const world::Tile centre = terrain_view().tile_at({window.x / 2, window.y / 2});
        audio_->set_listener(active_region_index_, static_cast<float>(centre.x),
                             static_cast<float>(centre.y));
    } else {
        audio_->clear_listener();
    }

    std::vector<audio::Market> markets;
    for (const world::PlacedBuilding& b : active_region().buildings()) {
        if (b.radius == 0) continue;
        // Every market passes for a quiet one: how busy one is, and how far it
        // scatters its sounds, is not worked out.
        markets.push_back({static_cast<float>(b.x), static_cast<float>(b.y), 0.0f, 0.0f});
    }
    // This runs every frame, but set_markets starts every market's noise script
    // over, at a new random place. Calling it each time would reset the timers
    // before they ever ran out, so it is called only when the region or the
    // number of markets has changed.
    if (active_region_index_ != ambient_region_ || markets.size() != ambient_markets_) {
        ambient_region_ = active_region_index_;
        ambient_markets_ = markets.size();
        audio_->set_markets(markets);
    }
    audio_->update(dt);
}

void GameplayScene::render() {
    SDL_SetRenderDrawColor(renderer_, 10, 15, 25, 255);
    SDL_RenderClear(renderer_);

    if (view_ == View::Terrain) {
        active_terrain_renderer().render(camera_);
        SDL_Point window_size{};
        SDL_GetWindowSize(window_, &window_size.x, &window_size.y);
        construction_.render(camera_, active_terrain_renderer(), window_size);
        render_market_radii();
        map_renderer_.render(terrain_view(), construction_.planned_tiles(),
                             construction_.pinned_building());
    }

    update_ui_layout();
    const float scale = view_scale();
    SDL_RenderSetScale(renderer_, scale, scale);
    switch (view_) {
        case View::Terrain:
            // Part of the map, under the HUD.
            map_labels_.render(terrain_view(), ui_manager_.fonts(), scale);
            render_hud_overlay(ui_w_, ui_h_);  // before UI widgets so they draw on top
            dev_tools_.render_zoom_overlay(renderer_, ui_manager_.fonts(), camera_.zoom, ui_w_);
            render_event_icons(renderer_, view_sprites_, session_->events().active(), ui_w_,
                               ui_h_);
            ui_manager_.render();
            messages_.render(renderer_, ui_manager_.fonts(), panel_right(), ui_w_);
            break;
        case View::Region:
            region_view_.render(renderer_, ui_manager_.fonts(), *world_, active_region_index_,
                                 active_terrain_renderer(), region_map_area());
            render_hud_overlay(ui_w_, ui_h_);
            render_event_icons(renderer_, view_sprites_, session_->events().active(), ui_w_,
                               ui_h_);
            ui_manager_.render();
            messages_.render(renderer_, ui_manager_.fonts(), panel_right(), ui_w_);
            break;
        case View::Episode: {  // the HUD bars are hidden
            int win_w = 0, win_h = 0;
            SDL_GetWindowSize(window_, &win_w, &win_h);
            const int canvas_w = static_cast<int>(std::lround(win_w / scale));
            const int canvas_h = static_cast<int>(std::lround(win_h / scale));
            episode_view_.render(renderer_, ui_manager_.fonts(), canvas_w, canvas_h);
            // At the corner of the Episode Map's screen, centred on the canvas.
            render_hud_overlay((canvas_w + ui::kBaseW) / 2, (canvas_h + ui::kBaseH) / 2);
            break;
        }
    }
    update_dialog_canvas();  // the window may have changed size
    advances_.render_dialog(renderer_, ui_manager_.fonts());
    routes_.render_dialog(renderer_, ui_manager_.fonts());
    graduation_.render_dialog(renderer_, ui_manager_.fonts());
    combat_.render_dialog(renderer_, ui_manager_.fonts());
    SDL_RenderSetScale(renderer_, 1.0f, 1.0f);

    dev_tools_.render(renderer_, ui_manager_.fonts(),
                      {*registry_, *world_, session_->episode_id(), active_region_index_,
                       active_terrain_renderer(), camera_.zoom, ui_w_, ui_h_, ui_scale_,
                       session_->advances().ids(), session_->merchants()});
}

SDL_Point GameplayScene::canvas_position(int tx, int ty) const {
    const render::Vec2 p = terrain_view().screen_position(tx, ty);
    const float scale = view_scale();
    return {static_cast<int>(p.x / scale), static_cast<int>(p.y / scale)};
}

bool GameplayScene::open_signpost_window_at(SDL_Point screen) {
    const world::SpecialPoint* point = terrain_view().signpost_at(screen);
    if (!point) return false;
    const auto [tx, ty] = world::tile_of(point->x, point->y);
    return windows_.open_signpost(active_region_index_, tx, ty, canvas_position(tx, ty),
                                  {ui_w_, ui_h_});
}

bool GameplayScene::open_building_window_at(SDL_Point screen) {
    const world::PlacedBuilding* b = terrain_view().building_at(screen);
    return b && windows_.open_building(active_region_index_, b->x, b->y,
                                       canvas_position(b->x, b->y), {ui_w_, ui_h_});
}

std::optional<SDL_Point> GameplayScene::pointer_on_map() const {
    if (view_ == View::Episode || construction_.is_active() || question_open() ||
        ImGui::GetIO().WantCaptureMouse || SDL_GetMouseFocus() != window_)
        return std::nullopt;
    const SDL_Point mouse = mouse_position();
    const float scale = view_scale();
    const int ux = static_cast<int>(mouse.x / scale), uy = static_cast<int>(mouse.y / scale);
    // Not through the bars, an open dropdown or a window.
    if (uy < ui::HudBars::kTopBarH || uy >= ui_h_ - ui::HudBars::kBottomBarH ||
        hud_ptr_->wants_event_priority() || windows_.covers(ux, uy) || event_under(ux, uy))
        return std::nullopt;
    if (view_ == View::Terrain ? ux < panel_right()
                               : region_view_.on_key(active_region(), region_map_area(), ux, uy))
        return std::nullopt;
    return SDL_Point{ux, uy};
}

std::optional<world::Tile> GameplayScene::region_map_tile(SDL_Point pointer) const {
    return region_view_.tile_at(active_region(), active_terrain_renderer(), region_map_area(),
                                pointer.x, pointer.y);
}

const world::PlacedBuilding* GameplayScene::hovered_building() const {
    const std::optional<SDL_Point> pointer = pointer_on_map();
    if (!pointer) return nullptr;
    if (view_ == View::Terrain) return terrain_view().building_at(mouse_position());
    const auto tile = region_map_tile(*pointer);
    return tile ? active_region().building_at(tile->x, tile->y) : nullptr;
}

const world::SpecialPoint* GameplayScene::hovered_signpost() const {
    const std::optional<SDL_Point> pointer = pointer_on_map();
    if (!pointer) return nullptr;
    if (view_ == View::Terrain) return terrain_view().signpost_at(mouse_position());
    const auto tile = region_map_tile(*pointer);
    return tile ? active_region().signpost_at(tile->x, tile->y) : nullptr;
}

const sim::Merchant* GameplayScene::hovered_merchant() const {
    if (view_ != View::Terrain || !pointer_on_map()) return nullptr;
    return terrain_view().merchant_at(mouse_position(), session_->merchants());
}

void GameplayScene::update_hint() {
    if (view_ == View::Episode) return;
    const SDL_Point mouse = mouse_position();
    const float scale = view_scale();
    const int ux = static_cast<int>(mouse.x / scale), uy = static_cast<int>(mouse.y / scale);

    // Whatever is on top of the map speaks first: a window, then the map's keys or
    // the side panel.
    std::string hint;
    if (graduation_.dialog_open()) {
        hud_ptr_->set_tooltip(graduation_.hint());
        return;
    }
    if (windows_.covers(ux, uy)) {
        hint = windows_.hint(ux, uy);
    } else if (const sim::ActiveEvent* event = event_under(ux, uy)) {
        hint = event_description(*registry_, *event);
    } else if (view_ == View::Region) {
        hint = region_view_.hint(active_region(), region_map_area(), ux, uy);
    } else {
        for (const ModePanel& entry : side_panels_)
            if (hint.empty()) hint = entry.panel->hint(ux, uy);
    }
    if (hint.empty()) {
        if (const sim::Merchant* m = hovered_merchant())
            hint = merchant_hint(*registry_, *session_, *m);
        else if (const world::PlacedBuilding* b = hovered_building())
            hint = building_hint(*registry_, session_->economy(), active_region_index_, *b);
        else if (const world::SpecialPoint* point = hovered_signpost())
            hint = signpost_hint(*registry_, active_region(), *point);
    }
    hud_ptr_->set_tooltip(std::move(hint));
}

void GameplayScene::render_market_radii() {
    std::vector<render::OverlayTileSet> overlays;
    if (const world::PlacedBuilding* b = hovered_building(); b && b->radius != 0)
        overlays.push_back(render::radius_overlay(*b, b->radius, render::kOverlayMarketRadius));
    for (const MapWindow* window : windows_.windows()) {
        const int radius = window->previewed_radius();
        const MapWindow::Place& place = window->place();
        if (radius == 0 || place.region != active_region_index_) continue;
        if (const world::PlacedBuilding* market =
                active_region().building_with_corner(place.x, place.y))
            overlays.push_back(render::radius_overlay(*market, radius, render::kOverlayExclusion));
    }
    render::render_area_overlays(renderer_, camera_, active_terrain_renderer(), overlays);
}

void GameplayScene::set_zoom_at(float new_zoom, render::Vec2 anchor) {
    const float old_zoom = camera_.zoom;
    camera_.set_zoom(new_zoom);
    // camera_.zoom is now the clamped value, so nothing moves at either limit.
    camera_.world_pixel_offset.x += anchor.x / old_zoom - anchor.x / camera_.zoom;
    camera_.world_pixel_offset.y += anchor.y / old_zoom - anchor.y / camera_.zoom;
}

void GameplayScene::set_zoom_centered(float new_zoom) {
    int win_w = 0, win_h = 0;
    SDL_GetWindowSize(window_, &win_w, &win_h);
    set_zoom_at(new_zoom, {win_w / 2.0f, win_h / 2.0f});
}

void GameplayScene::render_hud_overlay(int screen_right, int screen_bottom) {
    const bool building = construction_.is_active();
    // The pop-ups that stop the clock say so too.
    const bool popup = advances_.dialog_open() || combat_.dialog_open() ||
                       graduation_.dialog_open();
    if (!building && !popup && !session_->paused()) return;
    render::BitmapFont* font = ui_manager_.fonts().get("sans", 24);
    if (!font) return;

    // The text ends at the right edge of a box, and is centred up and down in it.
    constexpr int kBoxH = 57;
    constexpr int kRight = 2;    // box to the right edge of the screen
    constexpr int kBottom = 60;  // box to the bottom edge of the screen
    const std::string text =
        building ? registry_->text("uist.misc.cpau", "Paused: Construction Mode")
                 : registry_->text("uist.misc.paus", "Paused");
    const int x = screen_right - kRight - font->measure_text(text.c_str());
    const int box_y = screen_bottom - kBottom - kBoxH;
    const int baseline = box_y + (kBoxH - ui::cell_height(*font)) / 2 + font->ascender();
    font->draw_text_shadowed(renderer_, text.c_str(), x, baseline, {255, 204, 0, 255},
                             {0, 0, 0, 255}, 2, 2);
}

}  // namespace opente::gameplay
