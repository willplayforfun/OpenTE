#include "gameplay/gameplay_scene.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <utility>

#include "gameplay/building_hint.h"
#include "gameplay/merchant_text.h"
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

const std::string kDecorationSpritePrefix = "flor.";

// Bridge deck sprites, each followed by a `world::bridge_variant`.
const std::string kRoadDeckPrefix = "terrain.brid.";
const std::string kRailDeckPrefix = "terrain.rbrd.";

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
      region_view_(registry, view_sprites_),
      episode_view_(registry, view_sprites_),
      messages_(registry, view_sprites_, audio),
      construction_(renderer, registry, session, view_sprites_, ui_manager_, messages_,
                    audio),
      advances_(registry, session, view_sprites_, ui_manager_, messages_, audio),
      merchants_(registry, session, view_sprites_, ui_manager_, messages_, audio),
      routes_(renderer, registry, session, view_sprites_, ui_manager_, messages_, audio, keys),
      signpost_windows_(registry, session.world(), view_sprites_, ui_manager_, audio),
      market_windows_(registry, session, view_sprites_, ui_manager_, messages_, audio),
      resource_windows_(registry, session, view_sprites_, ui_manager_, audio),
      production_windows_(registry, session, view_sprites_, ui_manager_, messages_, audio),
      demand_windows_(registry, session, view_sprites_, ui_manager_, audio)
{
    load_sprites();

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

    signpost_windows_.on_travel = [this](int region, int tx, int ty) {
        set_view(View::Terrain);
        activate_region(region);
        center_on(tx, ty);
    };

    merchants_.on_center = [this](int region, int tx, int ty) {
        activate_region(region);
        center_on(tx, ty);
    };
    routes_.on_center = merchants_.on_center;
    routes_.on_saved = [this] { close_routes(); };
    merchants_.on_edit_route = [this](const std::string& route) {
        close_merchants();
        hud_ptr_->set_active_mode("rout");
        routes_.open_panel(ui_w_, ui_h_);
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
        const std::string& active = hud_ptr_->active_mode();
        if (active != "play") merchants_.close_panel();
        if (active != "rout") routes_.close_panel();
        if (active == "rout") routes_.open_panel(ui_w_, ui_h_);
        if (active != "cons") construction_.close_build_menu();
        if (active != "tech") advances_.close_panel();
        if (active == "play") merchants_.open_panel(ui_w_, ui_h_);
        if (active == "cons") construction_.open_build_menu(ui_w_, ui_h_);
        if (active == "tech") advances_.open_panel(ui_w_, ui_h_);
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
    pan_left_ = pan_right_ = pan_up_ = pan_down_ = false;
}

void GameplayScene::update_hud_state() {
    const int year = session_->year();
    std::string date = year < 0 ? registry_->text("uist.misc.dat0", "[1] BC")
                                : registry_->text("uist.misc.dat1", "[1] AD");
    ui::replace_token(date, "[1]", std::to_string(year < 0 ? -year : year));
    hud_ptr_->set_date(std::move(date));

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

void GameplayScene::close_build_menu() {
    construction_.close_build_menu();
    if (hud_ptr_->active_mode() == "cons") hud_ptr_->set_active_mode("");
}

void GameplayScene::close_advances() {
    advances_.close_panel();
    if (hud_ptr_->active_mode() == "tech") hud_ptr_->set_active_mode("");
}

void GameplayScene::close_merchants() {
    merchants_.close_panel();
    if (hud_ptr_->active_mode() == "play") hud_ptr_->set_active_mode("");
}

void GameplayScene::close_routes() {
    routes_.close_panel();
    if (hud_ptr_->active_mode() == "rout") hud_ptr_->set_active_mode("");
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
        if (event.kind == sim::TradeEvent::Kind::Impatient) {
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
    return std::max({construction_.build_menu_right(), advances_.panel_right(),
                     merchants_.panel_right(), routes_.panel_right()});
}

void GameplayScene::set_view(View view) {
    if (view != view_) {
        signpost_windows_.close_all();
        market_windows_.close_all();
        resource_windows_.close_all();
        production_windows_.close_all();
        demand_windows_.close_all();
    }
    if (view != View::Terrain) {
        close_build_menu();
        close_advances();
        close_merchants();
        close_routes();
        pan_left_ =pan_right_ = pan_up_ = pan_down_ = false;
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
            if (!market_windows_.close_top() && !signpost_windows_.close_top())
                set_view(View::Terrain);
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
    const world::Region& reg = world_->region(active_region_index_);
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
                if (!market_windows_.open(active_region_index_, tile->x, tile->y, at,
                                          {ui_w_, ui_h_}))
                    signpost_windows_.open(reg, tile->x, tile->y, at, {ui_w_, ui_h_});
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
    const std::string& id = world_->region(active_region_index_).id();
    for (const data::EpisodeRegion& region : episode->second.regions)
        if (session_->episode_id() + "_" + region.id == id) audio_->play_region_music(region.music);
}

void GameplayScene::activate_region(int index) {
    // The build menu starts afresh, as each region has its own buildings.
    const bool reopen_menu = construction_.build_menu_open() && index != active_region_index_;
    if (reopen_menu) construction_.close_build_menu();
    construction_.set_region(index);
    advances_.set_region(index);
    if (reopen_menu) construction_.open_build_menu(ui_w_, ui_h_);
    signpost_windows_.close_all();
    market_windows_.close_all();
    resource_windows_.close_all();
    production_windows_.close_all();
    demand_windows_.close_all();
    animations_.clear();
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

render::TerrainRenderer& GameplayScene::active_terrain_renderer() const {
    return *terrain_renderers_[active_region_index_];
}

GameplayScene::~GameplayScene() {
    ui_manager_.shutdown();
}

void GameplayScene::load_sprites() {
    for (const data::SpriteEntry& entry : registry_->manifest().sprites) {
        const bool decoration = entry.id.starts_with(kDecorationSpritePrefix);
        const bool bridge = entry.id.starts_with(kRoadDeckPrefix) ||
                            entry.id.starts_with(kRailDeckPrefix);
        if (!decoration && !bridge) continue;
        (decoration ? decoration_sprites_ : bridge_sprites_)
            .emplace(entry.id, render::load_anchored_sprite(
                                   renderer_, registry_->game_data_dir(), entry));
    }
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
    advances_.set_dialog_canvas(static_cast<int>(std::ceil(win_w / scale - 0.001f)),
                                static_cast<int>(std::ceil(win_h / scale - 0.001f)));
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

    // A question about a new advance holds everything else up.
    if (advances_.dialog_open()) {
        const bool input = event.type == SDL_KEYDOWN || event.type == SDL_KEYUP ||
                           event.type == SDL_MOUSEMOTION || event.type == SDL_MOUSEWHEEL ||
                           event.type == SDL_MOUSEBUTTONDOWN ||
                           event.type == SDL_MOUSEBUTTONUP;
        if (!input) return false;
        update_dialog_canvas();
        advances_.handle_dialog_event(ui_event);
        return true;
    }
    if (routes_.dialog_open()) {
        const bool input = event.type == SDL_KEYDOWN || event.type == SDL_KEYUP ||
                           event.type == SDL_MOUSEMOTION || event.type == SDL_MOUSEWHEEL ||
                           event.type == SDL_MOUSEBUTTONDOWN ||
                           event.type == SDL_MOUSEBUTTONUP;
        if (!input) return false;
        routes_.handle_dialog_event(ui_event);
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

    switch (event.type) {
        case SDL_KEYDOWN:
        case SDL_KEYUP: {
            const bool down = (event.type == SDL_KEYDOWN);
            if (!action) break;
            switch (*action) {
                case input::Action::Back:
                    if (down && !event.key.repeat) {
                        if (construction_.is_active()) {
                            construction_.cancel_and_deselect();
                        } else if (construction_.build_menu_open()) {
                            close_build_menu();
                        } else if (advances_.panel_open()) {
                            close_advances();
                        } else if (merchants_.panel_open()) {
                            close_merchants();
                        } else if (routes_.panel_open()) {
                            close_routes();
                        } else if (!market_windows_.close_top() &&
                                   !resource_windows_.close_top() &&
                                   !production_windows_.close_top() &&
                                   !demand_windows_.close_top() &&
                                   !signpost_windows_.close_top()) {
                            wants_main_menu_ = true;
                        }
                    }
                    return true;
                case input::Action::BuildMenu:
                    if (down) {
                        if (construction_.build_menu_open()) {
                            close_build_menu();
                        } else {
                            close_advances();
                            close_merchants();
                            close_routes();
                            hud_ptr_->set_active_mode("cons");
                            construction_.open_build_menu(ui_w_, ui_h_);
                        }
                    }
                    return true;
                case input::Action::PanLeft:  pan_left_  = down; return true;
                case input::Action::PanRight: pan_right_ = down; return true;
                case input::Action::PanUp:    pan_up_    = down; return true;
                case input::Action::PanDown:  pan_down_  = down; return true;
                case input::Action::ToggleLabels:
                    if (down && !event.key.repeat) name_labels_ = !name_labels_;
                    return true;
                case input::Action::ToggleMerchantNames:
                    if (down && !event.key.repeat) merchant_names_ = !merchant_names_;
                    return true;
                default: break;
            }
            break;
        }

        case SDL_MOUSEMOTION:
            if (construction_.is_active()) {
                const SDL_Point tile = pick_tile_from_mouse(event.motion.x, event.motion.y);
                construction_.on_mouse_move(tile.x, tile.y);
            }
            return false;  // don't consume — let camera hover work

        case SDL_MOUSEBUTTONDOWN: {
            if (!construction_.is_active()) {
                if (io.WantCaptureMouse || (SDL_GetModState() & (KMOD_SHIFT | KMOD_CTRL)))
                    break;
                const std::optional<int> sent = dev_tools_.merchant_to_send();
                if (sent && event.button.button == SDL_BUTTON_LEFT) {
                    const SDL_Point tile = pick_tile_from_mouse(event.button.x, event.button.y);
                    session_->send_merchant(*sent, active_region_index_, tile.x, tile.y);
                    return true;
                }
                // Markets, farms and mines open on a left click, signposts on a
                // right one.
                if (event.button.button == SDL_BUTTON_LEFT &&
                    open_building_window_at(event.button.x, event.button.y))
                    return true;
                if (event.button.button == SDL_BUTTON_RIGHT &&
                    open_signpost_window_at(event.button.x, event.button.y))
                    return true;
                break;
            }
            if (io.WantCaptureMouse) return false;  // a click on a developer window
            const SDL_Point tile = pick_tile_from_mouse(event.button.x, event.button.y);
            construction_.on_mouse_move(tile.x, tile.y);
            if (event.button.button == SDL_BUTTON_LEFT) construction_.on_left_click();
            else if (event.button.button == SDL_BUTTON_RIGHT) construction_.on_right_click();
            return true;
        }

        case SDL_MOUSEWHEEL:
            if (event.wheel.y != 0) {
                set_zoom_centered(camera_.zoom +
                                  (event.wheel.y > 0 ? kZoomStep : -kZoomStep));
            }
            return true;

        default:
            break;
    }
    return false;
}

void GameplayScene::update(float dt) {
    signpost_windows_.update();
    market_windows_.update(dt);
    resource_windows_.update();
    production_windows_.update();
    demand_windows_.update(dt);
    construction_.update(dt);
    update_audio(dt);
    if (!construction_.is_active()) session_->advance(dt * 1000.0);
    announce_house_events();
    messages_.update(dt);
    advances_.update(dt);
    merchants_.update(dt);
    routes_.update(dt);
    announce_trade_events();
    update_hud_state();
    update_hint();
    // Keys let go while the question is up are never seen.
    if (question_open()) pan_left_ = pan_right_ = pan_up_ = pan_down_ = false;
    const float distance = kPanSpeed * dt / camera_.zoom;
    if (pan_left_)  camera_.world_pixel_offset.x -= distance;
    if (pan_right_) camera_.world_pixel_offset.x += distance;
    if (pan_up_)    camera_.world_pixel_offset.y -= distance;
    if (pan_down_)  camera_.world_pixel_offset.y += distance;
}

void GameplayScene::announce_house_events() {
    for (const sim::HouseEvent& event : session_->take_house_events()) {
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

void GameplayScene::update_audio(float dt) {
    if (view_ == View::Terrain) {
        SDL_Point window{};
        SDL_GetWindowSize(window_, &window.x, &window.y);
        const SDL_Point centre = pick_tile_from_mouse(window.x / 2, window.y / 2);
        audio_->set_listener(active_region_index_, static_cast<float>(centre.x),
                             static_cast<float>(centre.y));
    } else {
        audio_->clear_listener();
    }

    std::vector<audio::Market> markets;
    for (const world::PlacedBuilding& b : world_->region(active_region_index_).buildings()) {
        if (b.radius == 0) continue;
        // Nothing is traded yet, so every market is a quiet one; how far one
        // scatters its sounds is not known.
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
        render_bridges();
        render_decorations();
        render_buildings();
    }

    update_ui_layout();
    const float scale = view_scale();
    SDL_RenderSetScale(renderer_, scale, scale);
    switch (view_) {
        case View::Terrain:
            render_name_labels();  // part of the map, under the HUD
            render_merchant_names();
            render_hud_overlay(ui_w_, ui_h_);  // before UI widgets so they draw on top
            dev_tools_.render_zoom_overlay(renderer_, ui_manager_.fonts(), camera_.zoom, ui_w_);
            ui_manager_.render();
            messages_.render(renderer_, ui_manager_.fonts(), panel_right(), ui_w_);
            break;
        case View::Region:
            region_view_.render(renderer_, ui_manager_.fonts(), *world_, active_region_index_,
                                 active_terrain_renderer(), region_map_area());
            render_hud_overlay(ui_w_, ui_h_);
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
    SDL_RenderSetScale(renderer_, 1.0f, 1.0f);

    dev_tools_.render(renderer_, ui_manager_.fonts(),
                      {*registry_, *world_, session_->episode_id(), active_region_index_,
                       active_terrain_renderer(), camera_.zoom, ui_w_, ui_h_, ui_scale_,
                       session_->advances().ids(), session_->merchants()});
}

// ---------------------------------------------------------------------------
// World rendering
// ---------------------------------------------------------------------------

void GameplayScene::draw_on_terrain(const render::AnchoredSprite& sprite, double tx, double ty,
                                    SDL_Point offset) const {
    render::draw_anchored(renderer_, camera_, sprite, static_cast<float>(tx),
                          static_cast<float>(ty),
                          active_terrain_renderer().sample_height(tx, ty), offset);
}

void GameplayScene::render_decorations() {
    for (const world::Decoration& dec : world_->region(active_region_index_).decorations()) {
        const auto it = decoration_sprites_.find(dec.sprite);
        if (it == decoration_sprites_.end() || !it->second.texture.valid()) continue;
        draw_on_terrain(it->second, dec.x, dec.y);
    }
}

void GameplayScene::render_bridges() {
    const world::Region& reg = world_->region(active_region_index_);
    const world::PathwayPlan::Tiles* planned = construction_.planned_tiles();

    struct Deck { int tx; int ty; float altitude; const render::AnchoredSprite* sprite; };
    std::vector<Deck> decks;
    for (int ty = 0; ty < reg.height(); ++ty) {
        for (int tx = 0; tx < reg.width(); ++tx) {
            const world::TileConnectivity* tile = &reg.connectivity_at(tx, ty);
            if (planned) {
                const auto found = planned->find(ty * reg.width() + tx);
                if (found != planned->end()) tile = &found->second;
            }
            const int variant = world::bridge_variant(*tile);
            if (variant == 0) continue;
            const std::string id = (tile->rail ? kRailDeckPrefix : kRoadDeckPrefix) +
                                   std::to_string(variant);
            const auto it = bridge_sprites_.find(id);
            if (it == bridge_sprites_.end() || !it->second.texture.valid()) continue;
            // A bridge is level: its tiles share one altitude, whatever the
            // ground below them does.
            decks.push_back({tx, ty, static_cast<float>(tile->bridge), &it->second});
        }
    }
    // Back to front, so that long decks overlap correctly.
    std::sort(decks.begin(), decks.end(), [](const Deck& a, const Deck& b) {
        return a.tx + a.ty < b.tx + b.ty;
    });
    for (const Deck& d : decks)
        render::draw_anchored(renderer_, camera_, *d.sprite, static_cast<float>(d.tx),
                              static_cast<float>(d.ty), d.altitude);
}

const render::AnchoredSprite* GameplayScene::building_sprite(const std::string& building_id) {
    auto it = building_sprites_.find(building_id);
    if (it == building_sprites_.end()) {
        it = building_sprites_.emplace(building_id, render::AnchoredSprite{}).first;
        const std::string sprite_id = "bldg." + building_id;
        for (const data::SpriteEntry& sprite : registry_->manifest().sprites) {
            if (sprite.id != sprite_id) continue;
            it->second = render::load_anchored_sprite(renderer_, registry_->game_data_dir(), sprite);
            break;
        }
    }
    return it->second.texture.valid() ? &it->second : nullptr;
}

namespace {
// A waving flag hangs still (frame 0) for 2 s, then loops frames 1..11.
int waving_flag_frame(double ms) {
    constexpr double kStartMs = 2000.0;
    constexpr double kFrameMs = 100.0;
    constexpr int kWaveFrames = 11;
    if (ms < kStartMs) return 0;
    return 1 + static_cast<int>(static_cast<long long>((ms - kStartMs) / kFrameMs) % kWaveFrames);
}
}  // namespace

// A headquarters' flags always wave. A workshop's waves only while it is
// producing.
void GameplayScene::render_flags(const world::PlacedBuilding& building) {
    const auto type = registry_->buildings().find(building.id);
    if (type == registry_->buildings().end() || type->second.flags.empty()) return;
    const bool waving =
        type->second.type == "bdep" ||
        session_->economy().producing(active_region_index_, building.x, building.y);
    const int frame = waving ? waving_flag_frame(session_->animation_ms()) : 0;
    const render::AnchoredSprite* sprite = building_sprite(
        "flag.pla" + std::to_string(session_->colour_of(building.owner)) + "." +
        std::to_string(frame));
    if (!sprite) return;
    for (const std::array<int, 2>& at : type->second.flags)
        draw_on_terrain(*sprite, building.x, building.y, {at[0], at[1]});
}

int GameplayScene::animation_frame(const world::PlacedBuilding& building,
                                   const std::string& sprite) {
    const auto type = registry_->buildings().find(building.id);
    if (type == registry_->buildings().end() || type->second.type != "bres") return 0;
    const std::tuple<int, int, int> at{active_region_index_, building.x, building.y};
    if (!session_->economy().producing(active_region_index_, building.x, building.y)) {
        animations_.erase(at);  // it starts afresh when work does
        return 0;
    }

    int frames = 1;
    while (building_sprite(sprite + ".f" + std::to_string(frames))) ++frames;
    if (frames == 1) return 0;

    auto running = animations_.find(at);
    // A script that plays once is run again for as long as work goes on.
    if (running == animations_.end() || running->second.finished()) {
        // The building's own script, else the one it names, else its
        // category's, else the default.
        const std::string tag = building.id.substr(building.id.find('.') + 1);
        std::string script;
        for (const std::string& name :
             {tag, type->second.anim, type->second.category, std::string("defa")}) {
            script = registry_->animation(name);
            if (!script.empty()) break;
        }
        running = animations_
                      .insert_or_assign(
                          at, AnimScript(script, frames, session_->animation_ms()))
                      .first;
    }
    return running->second.frame(session_->animation_ms(), animation_random_);
}

void GameplayScene::render_buildings() {
    const world::Region& reg = world_->region(active_region_index_);

    std::vector<world::PlacedBuilding> draws = reg.buildings();
    constexpr int kNoFlags = -1;  // the pinned preview is not a building yet
    if (const auto pinned = construction_.pinned_building()) {
        draws.push_back(*pinned);
        draws.back().owner = kNoFlags;
    }
    // Signposts are one-tile buildings whose art is shared by all cultures
    // and picked by the way they face.
    for (const world::SpecialPoint& sign : reg.special_points()) {
        const std::string id = "cher." + sign.kind + ".rot" + std::to_string(sign.rotation);
        draws.push_back({id, static_cast<int>(sign.x), static_cast<int>(sign.y), 1, 1});
    }
    // Back to front by the footprint's nearest corner.
    std::stable_sort(draws.begin(), draws.end(),
                     [](const world::PlacedBuilding& a, const world::PlacedBuilding& b) {
                         return a.x + a.y + a.width + a.height < b.x + b.y + b.width + b.height;
                     });
    // A merchant goes just before the first building that stands in front of
    // them: one whose footprint reaches past their tile both ways.
    std::vector<std::vector<const sim::Merchant*>> before(draws.size() + 1);
    for (const sim::Merchant& m : session_->merchants()) {
        if (m.region != active_region_index_ || m.inside) continue;
        // Boats sort as if further back, so that what overhangs the water
        // covers them.
        const double back = registry_->transporter(m.transporter).is_boat ? 3.0 : 0.0;
        std::size_t at = 0;
        while (at < draws.size() && !(m.x - back < draws[at].x + draws[at].width &&
                                      m.y - back < draws[at].y + draws[at].height))
            ++at;
        before[at].push_back(&m);
    }
    for (std::size_t i = 0; i < draws.size(); ++i) {
        for (const sim::Merchant* m : before[i]) render_merchant(*m);
        const world::PlacedBuilding& b = draws[i];
        const std::string facing = b.rotation ? ".rot" + std::to_string(b.rotation) : "";
        std::string key = b.id + facing;
        if (const int frame = animation_frame(b, key); frame > 0)
            key += ".f" + std::to_string(frame);
        if (const render::AnchoredSprite* sprite = building_sprite(key))
            draw_on_terrain(*sprite, b.x, b.y);
        if (b.owner != kNoFlags) render_flags(b);
    }
    for (const sim::Merchant* m : before[draws.size()]) render_merchant(*m);
}

void GameplayScene::render_merchant(const sim::Merchant& merchant) {
    int frames = 1;
    if (const auto* rows = registry_->unit_rows(merchant.transporter)) {
        const auto row = rows->find("row0");
        if (row != rows->end() && row->second.frames > 0) frames = row->second.frames;
    }
    const std::string id = "unit." + merchant.transporter + ".pla" +
                           std::to_string(session_->colour_of(merchant.owner)) + ".row0.dir" +
                           std::to_string(merchant.direction) + "." +
                           std::to_string(merchant.frame % frames);
    auto it = unit_sprites_.find(id);
    if (it == unit_sprites_.end()) {
        const data::SpriteEntry* entry = view_sprites_.entry(id);
        it = unit_sprites_
                 .emplace(id, entry ? render::load_anchored_sprite(
                                          renderer_, registry_->game_data_dir(), *entry)
                                    : render::AnchoredSprite{})
                 .first;
    }
    if (it->second.texture.valid()) draw_on_terrain(it->second, merchant.x, merchant.y);
}

// The names of markets and, on signposts, of the regions they lead to. They do
// not zoom with the map; each keeps the distance to the top of its sprite that
// it has at 1:1.
SDL_Point GameplayScene::name_label_origin(const render::BitmapFont& font, int tx, int ty,
                                           const std::string& name,
                                           const std::string& sprite_id) {
    constexpr int kBoxH = 25;  // the text is centred in a box this tall
    constexpr int kRise = 20;  // whose top is this far above the tile
    constexpr int kLineH = 31;  // ascender 22 + descender 8 + 1
    const float scale = view_scale();
    const render::Vec2 p = camera_.tile_to_screen(
        static_cast<float>(tx), static_cast<float>(ty),
        active_terrain_renderer().sample_height(tx, ty));
    float rise = kRise;
    if (const render::AnchoredSprite* sprite = building_sprite(sprite_id))
        rise -= sprite->anchor_y * (camera_.zoom / scale - 1.0f);
    return {static_cast<int>(p.x / scale) - font.measure_text(name.c_str()) / 2,
            static_cast<int>(p.y / scale - rise) + (kBoxH - kLineH) / 2 + font.ascender()};
}

void GameplayScene::render_name_labels() {
    render::BitmapFont* font = ui_manager_.fonts().get("clea", 14);
    const auto episode = registry_->episodes().find(session_->episode_id());
    if (!name_labels_ || !font) return;

    const auto label = [&](int tx, int ty, const std::string& name, const std::string& sprite_id) {
        const auto [x, baseline] = name_label_origin(*font, tx, ty, name, sprite_id);
        for (int dx : {-1, 1})
            font->draw_text(renderer_, name.c_str(), x + dx, baseline, {0, 0, 0, 255});
        font->draw_text(renderer_, name.c_str(), x, baseline, {255, 255, 255, 255});
    };

    const world::Region& region = world_->region(active_region_index_);
    for (const world::PlacedBuilding& b : region.buildings())
        if (!b.name.empty()) label(b.x, b.y, b.name, "bldg." + b.id);

    if (episode == registry_->episodes().end()) return;
    for (const world::SpecialPoint& point : region.special_points()) {
        const auto sign = episode->second.signs.find(point.id);
        if (sign == episode->second.signs.end()) continue;
        const auto mate = world_->find_signpost(sign->second.mate);
        if (!mate) continue;
        label(static_cast<int>(point.x), static_cast<int>(point.y),
              world_->region(mate->region).name(),
              "cher." + point.kind + ".rot" + std::to_string(point.rotation));
    }
}

// Each merchant's name in their family's colour, kept at its size like the
// other map names. Those inside a market are listed beside its name.
void GameplayScene::render_merchant_names() {
    constexpr int kBoxH = 25;
    constexpr int kColumnGap = 5;  // between a market's name and its column
    constexpr int kRise = 60;  // the box's top is this far above the merchant
    // By family colour, 0 being none.
    constexpr SDL_Color kColours[] = {{192, 192, 192, 255}, {240, 208, 0, 255},
                                      {240, 64, 64, 255},   {124, 124, 253, 255},
                                      {112, 240, 240, 255}};
    constexpr int kDarkColour = 3;  // edged in grey, as black would not set it off
    render::BitmapFont* font = ui_manager_.fonts().get("clea", 10);
    if (!merchant_names_ || !font) return;

    const float scale = view_scale();
    const int line_h = font->ascender() + font->descender() + 1;
    render::BitmapFont* title = ui_manager_.fonts().get("clea", 14);
    const world::Region& region = world_->region(active_region_index_);
    std::map<const sim::Market*, int> listed;  // names already in each market's column
    for (const sim::Merchant& m : session_->merchants()) {
        if (m.region != active_region_index_) continue;
        const int colour = session_->colour_of(m.owner);
        if (colour < 0 || colour >= static_cast<int>(std::size(kColours))) continue;
        int x = 0, baseline = 0;
        const sim::Market* market = sim::market_of(session_->economy(), m);
        if (market && title) {
            std::string name, sprite;
            for (const world::PlacedBuilding& b : region.buildings()) {
                if (b.x != market->x || b.y != market->y) continue;
                name = b.name;
                sprite = "bldg." + b.id;
            }
            const SDL_Point at =
                name_label_origin(*title, market->x, market->y, name, sprite);
            x = at.x + title->measure_text(name.c_str()) + kColumnGap;
            baseline = at.y - title->ascender() + listed[market]++ * ui::cell_height(*font) +
                       font->ascender();
        } else {
            const render::Vec2 p = camera_.tile_to_screen(
                static_cast<float>(m.x), static_cast<float>(m.y),
                active_terrain_renderer().sample_height(m.x, m.y));
            x = static_cast<int>(p.x / scale) - font->measure_text(m.name.c_str()) / 2;
            // Keeps its distance from the merchant's head, about 30 above the ground.
            const float rise = kRise + 30 * (camera_.zoom / scale - 1.0f);
            baseline = static_cast<int>(p.y / scale - rise) + (kBoxH - line_h) / 2 +
                       font->ascender();
        }
        const SDL_Color edge = colour == kDarkColour ? SDL_Color{64, 64, 64, 255}
                                                     : SDL_Color{0, 0, 0, 255};
        for (int dx : {-1, 1})
            font->draw_text(renderer_, m.name.c_str(), x + dx, baseline, edge);
        font->draw_text(renderer_, m.name.c_str(), x, baseline, kColours[colour]);
    }
}

const sim::Merchant* GameplayScene::hovered_merchant() const {
    if (view_ != View::Terrain || !pointer_on_map()) return nullptr;
    int x = 0, y = 0;
    SDL_GetMouseState(&x, &y);
    const float wx = x / camera_.zoom + camera_.world_pixel_offset.x;
    const float wy = y / camera_.zoom + camera_.world_pixel_offset.y;
    for (const sim::Merchant& m : session_->merchants()) {
        if (m.region != active_region_index_ || m.inside) continue;
        // Undo the tile's own height to test whether it is under the point.
        const float altitude = active_terrain_renderer().sample_height(m.tile.x, m.tile.y);
        const render::Vec2 tile =
            render::world_to_tile(wx, wy + altitude * render::kPixelsPerAltiUnit);
        if (static_cast<int>(std::floor(tile.x)) == m.tile.x &&
            static_cast<int>(std::floor(tile.y)) == m.tile.y)
            return &m;
    }
    return nullptr;
}

const world::SpecialPoint* GameplayScene::signpost_at(int screen_x, int screen_y) const {
    const world::Region& reg = world_->region(active_region_index_);
    const float wx = screen_x / camera_.zoom + camera_.world_pixel_offset.x;
    const float wy = screen_y / camera_.zoom + camera_.world_pixel_offset.y;
    for (const world::SpecialPoint& point : reg.special_points()) {
        const int tx = static_cast<int>(point.x);
        const int ty = static_cast<int>(point.y);
        // Undo the signpost's own height to test whether its tile is under the point.
        const float altitude = active_terrain_renderer().sample_height(tx, ty);
        const render::Vec2 tile =
            render::world_to_tile(wx, wy + altitude * render::kPixelsPerAltiUnit);
        if (static_cast<int>(std::floor(tile.x)) == tx &&
            static_cast<int>(std::floor(tile.y)) == ty)
            return &point;
    }
    return nullptr;
}

bool GameplayScene::open_signpost_window_at(int screen_x, int screen_y) {
    const world::SpecialPoint* point = signpost_at(screen_x, screen_y);
    if (!point) return false;
    const int tx = static_cast<int>(point->x), ty = static_cast<int>(point->y);
    const render::Vec2 p = camera_.tile_to_screen(
        static_cast<float>(tx), static_cast<float>(ty),
        active_terrain_renderer().sample_height(tx, ty));
    const float scale = view_scale();
    return signpost_windows_.open(
        world_->region(active_region_index_), tx, ty,
        {static_cast<int>(p.x / scale), static_cast<int>(p.y / scale)}, {ui_w_, ui_h_});
}

const world::PlacedBuilding* GameplayScene::building_at(int screen_x, int screen_y) const {
    const world::Region& reg = world_->region(active_region_index_);
    const float wx = screen_x / camera_.zoom + camera_.world_pixel_offset.x;
    const float wy = screen_y / camera_.zoom + camera_.world_pixel_offset.y;
    for (const world::PlacedBuilding& b : reg.buildings()) {
        for (int ty = b.y; ty < b.y + b.height; ++ty) {
            for (int tx = b.x; tx < b.x + b.width; ++tx) {
                // Undo the tile's own height to test whether it is under the point.
                const float altitude = active_terrain_renderer().sample_height(tx, ty);
                const render::Vec2 tile = render::world_to_tile(
                    wx, wy + altitude * render::kPixelsPerAltiUnit);
                if (static_cast<int>(std::floor(tile.x)) == tx &&
                    static_cast<int>(std::floor(tile.y)) == ty)
                    return &b;
            }
        }
    }
    return nullptr;
}

bool GameplayScene::open_building_window_at(int screen_x, int screen_y) {
    const world::PlacedBuilding* b = building_at(screen_x, screen_y);
    if (!b) return false;
    const render::Vec2 p = camera_.tile_to_screen(
        static_cast<float>(b->x), static_cast<float>(b->y),
        active_terrain_renderer().sample_height(b->x, b->y));
    const float scale = view_scale();
    const SDL_Point anchor{static_cast<int>(p.x / scale), static_cast<int>(p.y / scale)};
    const int x = b->x, y = b->y;  // opening may change the building list
    return market_windows_.open(active_region_index_, x, y, anchor, {ui_w_, ui_h_}) ||
           resource_windows_.open(active_region_index_, x, y, anchor, {ui_w_, ui_h_}) ||
           production_windows_.open(active_region_index_, x, y, anchor, {ui_w_, ui_h_}) ||
           demand_windows_.open(active_region_index_, x, y, anchor, {ui_w_, ui_h_});
}

std::optional<SDL_Point> GameplayScene::pointer_on_map() const {
    if (view_ == View::Episode || construction_.is_active() || question_open() ||
        ImGui::GetIO().WantCaptureMouse || SDL_GetMouseFocus() != window_)
        return std::nullopt;
    int x = 0, y = 0;
    SDL_GetMouseState(&x, &y);
    const float scale = view_scale();
    const int ux = static_cast<int>(x / scale), uy = static_cast<int>(y / scale);
    // Not through the bars, an open dropdown or a window.
    if (uy < ui::HudBars::kTopBarH || uy >= ui_h_ - ui::HudBars::kBottomBarH ||
        hud_ptr_->wants_event_priority() || market_windows_.covers(ux, uy) ||
        resource_windows_.covers(ux, uy) || production_windows_.covers(ux, uy) ||
        demand_windows_.covers(ux, uy) || signpost_windows_.covers(ux, uy))
        return std::nullopt;
    if (view_ == View::Terrain ? ux < panel_right()
                               : region_view_.on_key(world_->region(active_region_index_),
                                                     region_map_area(), ux, uy))
        return std::nullopt;
    return SDL_Point{ux, uy};
}

const world::PlacedBuilding* GameplayScene::hovered_building() const {
    const std::optional<SDL_Point> at = pointer_on_map();
    if (!at) return nullptr;
    if (view_ == View::Terrain) {
        int x = 0, y = 0;
        SDL_GetMouseState(&x, &y);
        return building_at(x, y);
    }
    const world::Region& reg = world_->region(active_region_index_);
    const auto tile = region_view_.tile_at(reg, active_terrain_renderer(), region_map_area(),
                                           at->x, at->y);
    if (!tile) return nullptr;
    for (const world::PlacedBuilding& b : reg.buildings())
        if (tile->x >= b.x && tile->x < b.x + b.width && tile->y >= b.y &&
            tile->y < b.y + b.height)
            return &b;
    return nullptr;
}

const world::SpecialPoint* GameplayScene::hovered_signpost() const {
    const std::optional<SDL_Point> at = pointer_on_map();
    if (!at) return nullptr;
    if (view_ == View::Terrain) {
        int x = 0, y = 0;
        SDL_GetMouseState(&x, &y);
        return signpost_at(x, y);
    }
    const world::Region& reg = world_->region(active_region_index_);
    const auto tile = region_view_.tile_at(reg, active_terrain_renderer(), region_map_area(),
                                           at->x, at->y);
    if (!tile) return nullptr;
    for (const world::SpecialPoint& point : reg.special_points())
        if (static_cast<int>(point.x) == tile->x && static_cast<int>(point.y) == tile->y)
            return &point;
    return nullptr;
}

const world::PlacedBuilding* GameplayScene::hovered_market() const {
    const world::PlacedBuilding* b = hovered_building();
    return b && b->radius != 0 ? b : nullptr;
}

void GameplayScene::update_hint() {
    if (view_ == View::Episode) return;
    int x = 0, y = 0;
    SDL_GetMouseState(&x, &y);
    const float scale = view_scale();
    const int ux = static_cast<int>(x / scale), uy = static_cast<int>(y / scale);

    // Whatever is on top of the map speaks first.
    std::string hint;
    if (view_ == View::Region) {
        hint = region_view_.hint(world_->region(active_region_index_), region_map_area(), ux, uy);
    } else {
        hint = market_windows_.hint(ux, uy);
        if (hint.empty()) hint = resource_windows_.hint(ux, uy);
        if (hint.empty()) hint = production_windows_.hint(ux, uy);
        if (hint.empty()) hint = demand_windows_.hint(ux, uy);
        if (hint.empty()) hint = merchants_.hint(ux, uy);
        if (hint.empty()) hint = routes_.hint(ux, uy);
    }
    if (hint.empty()) {
        if (const sim::Merchant* m = hovered_merchant())
            hint = merchant_hint(*registry_, *session_, *m);
        else if (const world::PlacedBuilding* b = hovered_building())
            hint = building_hint(*registry_, session_->economy(), active_region_index_, *b);
        else if (const world::SpecialPoint* point = hovered_signpost())
            hint = signpost_hint(*registry_, world_->region(active_region_index_), *point);
    }
    hud_ptr_->set_tooltip(std::move(hint));
}

void GameplayScene::render_market_radii() {
    std::vector<render::OverlayTileSet> overlays;
    if (const world::PlacedBuilding* b = hovered_market()) {
        render::OverlayTileSet set;
        set.anchor_tx = b->x;
        set.anchor_ty = b->y;
        set.footprint_w = b->width;
        set.footprint_h = b->height;
        set.exclusion_shape_id = b->radius;
        set.show_footprint = false;
        set.radius_color = render::kOverlayMarketRadius;
        overlays.push_back(set);
    }
    for (const MarketWindow* window : market_windows_.windows()) {
        const int radius = window->previewed_radius();
        if (radius == 0 || window->region() != active_region_index_) continue;
        for (const world::PlacedBuilding& b : world_->region(window->region()).buildings()) {
            if (b.x != window->tile_x() || b.y != window->tile_y() || b.radius == 0) continue;
            render::OverlayTileSet set;
            set.anchor_tx = b.x;
            set.anchor_ty = b.y;
            set.footprint_w = b.width;
            set.footprint_h = b.height;
            set.exclusion_shape_id = radius;
            set.show_footprint = false;
            overlays.push_back(set);
        }
    }
    if (!overlays.empty())
        upgrade_overlay_.render(renderer_, camera_, active_terrain_renderer(), overlays);
}

void GameplayScene::set_zoom_centered(float new_zoom) {
    float old_zoom = camera_.zoom;
    camera_.set_zoom(new_zoom);
    float new_zoom_clamped = camera_.zoom;
    int win_w = 0, win_h = 0;
    SDL_GetWindowSize(window_, &win_w, &win_h);
    float cx = win_w / 2.0f;
    float cy = win_h / 2.0f;
    camera_.world_pixel_offset.x += cx / old_zoom - cx / new_zoom_clamped;
    camera_.world_pixel_offset.y += cy / old_zoom - cy / new_zoom_clamped;
}

void GameplayScene::render_hud_overlay(int screen_right, int screen_bottom) {
    const bool building = construction_.is_active();
    if (!building && !session_->paused()) return;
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

SDL_Point GameplayScene::pick_tile_from_mouse(int screen_x, int screen_y) const {
    // screen → world (inverse camera projection). Only world-Y carries the
    // terrain-height displacement — the mesh shifts each vertex up by
    // height·kPixelsPerAltiUnit before zoom (see terrain_renderer.cpp /
    // area_overlay.cpp); world-X is unaffected.
    const float wx = static_cast<float>(screen_x) / camera_.zoom
                     + camera_.world_pixel_offset.x;
    const float wy = static_cast<float>(screen_y) / camera_.zoom
                     + camera_.world_pixel_offset.y;

    // Pick as if the ground were flat, then correct for its height.
    render::Vec2 tile = render::world_to_tile(wx, wy);

    // The surface point under the cursor was drawn at world-Y `wy` after its
    // height was subtracted, so its own world-Y is `wy + height·k`. Pick again
    // with that until the tile stops changing, which takes 1-2 steps on smooth
    // terrain.
    for (int i = 0; i < 3; ++i) {
        const int stx = static_cast<int>(std::floor(tile.x));
        const int sty = static_cast<int>(std::floor(tile.y));
        const float h = active_terrain_renderer().sample_height(
            static_cast<double>(stx) + 0.5, static_cast<double>(sty) + 0.5);
        const render::Vec2 next = render::world_to_tile(
            wx, wy + h * render::kPixelsPerAltiUnit);
        const bool stable = static_cast<int>(std::floor(next.x)) == stx &&
                            static_cast<int>(std::floor(next.y)) == sty;
        tile = next;
        if (stable) break;
    }

    return {static_cast<int>(std::floor(tile.x)), static_cast<int>(std::floor(tile.y))};
}

}  // namespace opente::gameplay
