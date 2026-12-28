#include "gameplay/construction_controller.h"

#include <algorithm>
#include <array>
#include <memory>
#include <utility>

#include "render/iso.h"
#include "sim/construction.h"
#include "sim/game_session.h"
#include "world/placement.h"

namespace opente::gameplay {

namespace {

constexpr std::array<const char*, 4> kPathTypes = {"trai", "road", "rail", "cana"};

ui::SkinSprite skin_sprite(render::SpriteCache& sprites, const std::string& id) {
    const render::Texture* texture = sprites.get(id);
    if (!texture) return {};
    const data::SpriteEntry& entry = *sprites.entry(id);
    return {texture->handle(), entry.width, entry.height, entry.anchor_x, entry.anchor_y};
}

/// Lights up the footprint of `b`.
render::OverlayTileSet footprint_overlay(const world::PlacedBuilding& b) {
    render::OverlayTileSet overlay;
    overlay.anchor_tx = b.x;
    overlay.anchor_ty = b.y;
    overlay.footprint_w = b.width;
    overlay.footprint_h = b.height;
    return overlay;
}

/// A single tile, red if not `valid`.
render::OverlayTileSet tile_overlay(int tx, int ty, bool valid) {
    render::OverlayTileSet overlay;
    overlay.anchor_tx = tx;
    overlay.anchor_ty = ty;
    overlay.is_valid = valid;
    return overlay;
}

}  // namespace

ConstructionController::ConstructionController(SDL_Renderer* renderer,
                                               const data::DataRegistry& registry,
                                               sim::GameSession& session,
                                               render::SpriteCache& sprites,
                                               ui::UIManager& ui_manager, MessageStack& messages,
                                               audio::AudioSystem& audio)
    : renderer_(renderer),
      registry_(&registry),
      session_(&session),
      ui_manager_(&ui_manager),
      messages_(&messages),
      audio_(&audio) {
    load_build_menu_skin(sprites);
    if (const data::SpriteEntry* marker = sprites.entry("ui.m_ui.cons.endp"))
        path_marker_ = render::load_anchored_sprite(renderer, registry.game_data_dir(), *marker);

    mode_.accept_waypoint = [this](int tx, int ty) -> std::optional<TrailMarker> {
        if (!path_plan_ || !path_plan_->add_point(tx, ty)) return std::nullopt;
        const auto [x, y] = path_plan_->last_point();
        return TrailMarker{x, y};
    };
    mode_.accept_building = [this](int tx, int ty) {
        const auto type = registry_->buildings().find(mode_.selected_id());
        if (type == registry_->buildings().end()) return false;
        const char* refusal = world::check_placement(region(), registry_->buildings(),
                                                     type->second, tx, ty, session_->money());
        if (refusal) messages_->show(refusal);
        return refusal == nullptr;
    };
    mode_.accept_path = [this]() {
        if (!path_plan_ || path_plan_->price() <= session_->money()) return true;
        messages_->show("path");
        return false;
    };
}

const world::Region& ConstructionController::region() const {
    return session_->world().region(region_index_);
}

void ConstructionController::set_region(int region_index) {
    cancel();
    region_index_ = region_index;
}

void ConstructionController::refresh_build_menu() {
    if (build_menu_ && shown_revision_ != session_->advances().revision()) {
        shown_revision_ = session_->advances().revision();
        build_menu_->set_data(build_menu_data());
    }
}

// ---------------------------------------------------------------------------
// Build menu
// ---------------------------------------------------------------------------

void ConstructionController::load_build_menu_skin(render::SpriteCache& sprites) {
    menu_skin_.background    = skin_sprite(sprites, "ui.a_ui.cons.back");
    menu_skin_.selection     = skin_sprite(sprites, "ui.a_ui.cons.sele");
    menu_skin_.row_selection = skin_sprite(sprites, "ui.a_ui.stdc.sele");
    menu_skin_.confirm_btn   = skin_sprite(sprites, "ui.a_ui.cons.conf");
    menu_skin_.cancel_btn    = skin_sprite(sprites, "ui.a_ui.cons.canc");
    menu_skin_.scrollbar     = skin_sprite(sprites, "ui.a_ui.stdc.vscr");
    if (!menu_skin_.valid())
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "build menu sprites not found -- it will use flat colours");

    for (const char* type : kPathTypes) {
        const ui::SkinSprite picture = skin_sprite(sprites, std::string("ui.a_ui.path.") + type);
        if (picture.valid()) path_pictures_[type] = picture;
    }
    if (path_pictures_.empty())
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "path pictures not found -- the build menu will use a placeholder");
}

ui::BuildMenuData ConstructionController::build_menu_data() const {
    // What the advances allow: a path type once any family has its advance, a
    // building once the human family can use one that brings it.
    const sim::Advances& advances = session_->advances();
    const int family = session_->human().number;
    std::set<std::string> paths;
    std::set<std::string> buildings;
    for (const std::string& id : advances.ids()) {
        const data::TechnologyUnlocks& unlocks = registry_->technology(id).unlocks;
        if (advances.held_by_anyone(id))
            paths.insert(unlocks.pathways.begin(), unlocks.pathways.end());
        if (sim::usable(advances.standing(id, family)))
            buildings.insert(unlocks.buildings.begin(), unlocks.buildings.end());
    }

    ui::BuildMenuData data;
    const ui::BuildMenuEntry path_entries[] = {
        {"trai", "Trail",    "", 0, true},
        {"road", "Road",     "", 0, true},
        {"rail", "Railway",  "", 0, true},
        {"cana", "Canal",    "", 0, true},
    };
    for (const ui::BuildMenuEntry& entry : path_entries)
        if (paths.contains(entry.id)) data.tabs[0].push_back(entry);

    // The other tabs list the region's own culture set, by building type.
    const std::string& culture = region().culture_set();
    for (const auto& [id, building] : registry_->buildings()) {
        if (building.culture_set != culture) continue;
        // Dwellings appear as a market grows; no family can build one.
        if (building.category == "dwel") continue;
        if (!buildings.contains(id.substr(id.rfind('.') + 1))) continue;
        int tab = -1;
        if (building.type == "mark") tab = 1;
        else if (building.type == "bdep" || building.type == "ware") tab = 2;
        else if (building.type == "bpro") tab = 3;
        else if (building.type == "bdem") tab = 4;
        if (tab < 0) continue;
        data.tabs[tab].push_back({id, building.name, building.desc, building.build_cost, false});
    }
    for (int tab = 1; tab < ui::BuildMenuData::kNumTabs; ++tab) {
        std::sort(data.tabs[tab].begin(), data.tabs[tab].end(),
                  [](const ui::BuildMenuEntry& a, const ui::BuildMenuEntry& b) {
                      return a.label < b.label;
                  });
    }
    return data;
}

ui::BuildMenuStrings ConstructionController::build_menu_strings() const {
    ui::BuildMenuStrings s;  // its defaults stand in for missing texts
    s.title         = registry_->text("cons.labl.titl", s.title);
    s.categories[0] = registry_->text("cons.labl.path", s.categories[0]);
    s.categories[1] = registry_->text("cons.labl.mark", s.categories[1]);
    s.categories[2] = registry_->text("cons.labl.depo", s.categories[2]);
    s.categories[3] = registry_->text("cons.labl.prod", s.categories[3]);
    s.categories[4] = registry_->text("cons.labl.dema", s.categories[4]);
    s.confirm       = registry_->text("cons.labl.conf", s.confirm);
    s.cancel        = registry_->text("cons.labl.canc", s.cancel);
    s.row           = registry_->text("cons.labl.bnam", s.row);
    return s;
}

void ConstructionController::open_build_menu(int canvas_w, int canvas_h) {
    if (build_menu_) return;

    auto menu = std::make_unique<ui::BuildMenu>(*audio_, menu_skin_);
    shown_revision_ = session_->advances().revision();
    menu->set_data(build_menu_data());
    menu->set_strings(build_menu_strings());
    menu->set_path_sprites(path_pictures_);
    menu->on_item_selected = [this](const std::string& id) { on_item_selected(id); };
    menu->on_confirm_clicked = [this]() { finish_click(mode_.confirm()); };
    menu->on_exit_clicked = [this]() { cancel_and_deselect(); };

    build_menu_ = menu.get();
    sync_build_menu();
    ui_manager_->open(std::move(menu), canvas_w, canvas_h);
}

void ConstructionController::close_build_menu() {
    cancel();
    if (!build_menu_) return;
    ui_manager_->close(build_menu_);
    build_menu_ = nullptr;
}

int ConstructionController::build_menu_right() const {
    if (!build_menu_) return 0;
    return build_menu_->bounds().x + build_menu_->bounds().w;
}

void ConstructionController::sync_build_menu() {
    if (!build_menu_) return;
    build_menu_->set_construction_mode_active(mode_.is_active());
    build_menu_->set_confirm_visible(mode_.awaiting_confirm());
    build_menu_->set_path_price(path_plan_ ? std::optional<int>(path_plan_->price())
                                           : std::nullopt);
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------

void ConstructionController::begin_spawn(const std::string& building_id) {
    cancel_and_deselect();
    mode_.enter_building(building_id);
    spawning_ = true;
    sync_build_menu();
}

void ConstructionController::on_item_selected(const std::string& id) {
    if (id.empty()) return;
    spawning_ = false;
    if (std::find(kPathTypes.begin(), kPathTypes.end(), id) != kPathTypes.end()) {
        mode_.enter_trail(id);
        start_path_plan(id);
    } else {
        path_plan_.reset();
        cursor_plan_.reset();
        mode_.enter_building(id);

        // Tips for the player, each shown once per game.
        const auto type = registry_->buildings().find(id);
        const char* tip = nullptr;
        if (type != registry_->buildings().end() && type->second.type == "mark") tip = "bmar";
        if (id.ends_with(".dock")) tip = "rivp";
        if (tip && shown_tips_.insert(tip).second) messages_->show(tip, "tips");
    }
    sync_build_menu();
}

void ConstructionController::on_left_click() {
    if (spawning_) {
        const char* refusal = sim::spawn_resource(*session_, *registry_, region_index_,
                                                  mode_.selected_id(), mode_.cursor_tx(),
                                                  mode_.cursor_ty());
        if (refusal) messages_->show(refusal);
        else audio_->play(audio::Cue::PlacePinned);
        return;
    }
    const ConstructionPhase phase = mode_.phase();
    const std::size_t markers = mode_.trail_markers().size();
    const std::optional<ConstructionResult> confirmed = mode_.on_left_click();
    // A building pinned, or a path point added.
    if ((phase == ConstructionPhase::BuildingAiming &&
         mode_.phase() == ConstructionPhase::BuildingPinned) ||
        mode_.trail_markers().size() > markers)
        audio_->play(audio::Cue::PlacePinned);
    finish_click(confirmed);
}

void ConstructionController::on_right_click() {
    const ConstructionPhase phase = mode_.phase();
    const std::size_t markers = mode_.trail_markers().size();
    mode_.on_right_click();
    if (!mode_.is_active()) spawning_ = false;
    // A pinned building or a path point taken back.
    if (phase == ConstructionPhase::BuildingPinned || mode_.trail_markers().size() < markers)
        audio_->play(audio::Cue::PlaceTakenBack);
    finish_click(std::nullopt);
}

void ConstructionController::finish_click(const std::optional<ConstructionResult>& confirmed) {
    if (confirmed) apply(*confirmed);
    sync_path_plan();
    sync_build_menu();
}

void ConstructionController::apply(const ConstructionResult& result) {
    const int owner = session_->human().number;
    bool spent = false;
    if (!result.is_path) {
        spent = sim::build(*session_, *registry_, region_index_, result.id, result.tx, result.ty,
                           owner);
    } else if (path_plan_) {
        spent = sim::lay_path(*session_, *registry_, region_index_, *path_plan_, owner);
        if (!spent) messages_->show("path");
    }
    if (spent) audio_->play(audio::Cue::Spend);
}

void ConstructionController::cancel() {
    mode_.exit();
    spawning_ = false;
    path_plan_.reset();
    cursor_plan_.reset();
    sync_build_menu();
}

void ConstructionController::cancel_and_deselect() {
    cancel();
    if (build_menu_) build_menu_->clear_selection();
}

// ---------------------------------------------------------------------------
// Path planning
// ---------------------------------------------------------------------------

void ConstructionController::start_path_plan(const std::string& path_type) {
    data::PathPrices prices;
    const auto episode = registry_->episodes().find(session_->episode_id());
    if (episode != registry_->episodes().end()) {
        const auto row = episode->second.path_prices.find(path_type);
        if (row != episode->second.path_prices.end()) prices = row->second;
    }
    path_plan_.emplace(region(), path_type, prices,
                       world::path_blockers(region(), registry_->buildings(), path_type));
    cursor_plan_.reset();
}

void ConstructionController::sync_path_plan() {
    if (!path_plan_) return;
    path_plan_->truncate(mode_.trail_markers().size());
    cursor_plan_.reset();
}

void ConstructionController::update_cursor_plan() {
    const int tx = mode_.cursor_tx();
    const int ty = mode_.cursor_ty();
    if (cursor_plan_ && tx == cursor_plan_tx_ && ty == cursor_plan_ty_) return;
    cursor_plan_ = path_plan_;
    cursor_plan_tx_ = tx;
    cursor_plan_ty_ = ty;
    cursor_valid_ = cursor_plan_->add_point(tx, ty);
    if (!cursor_valid_ && path_plan_->point_count() > 0) {
        // Clicking the last point again completes the path.
        const auto [x, y] = path_plan_->last_point();
        cursor_valid_ = x == tx && y == ty;
    }
}

const world::PathwayPlan::Tiles* ConstructionController::planned_tiles() {
    if (!mode_.is_active() || !path_plan_ || path_plan_->point_count() == 0) return nullptr;
    if (mode_.phase() != ConstructionPhase::TrailPlacing) return &path_plan_->tiles();
    update_cursor_plan();
    return &cursor_plan_->tiles();
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------

std::optional<world::PlacedBuilding> ConstructionController::pinned_building() const {
    if (mode_.phase() != ConstructionPhase::BuildingPinned) return std::nullopt;
    const auto type = registry_->buildings().find(mode_.selected_id());
    if (type == registry_->buildings().end()) return std::nullopt;
    return world::make_placed(type->first, type->second, mode_.pinned_tx(), mode_.pinned_ty());
}

void ConstructionController::render(const render::Camera& camera,
                                    const render::TerrainRenderer& terrain,
                                    SDL_Point window_size) {
    std::vector<render::OverlayTileSet> overlays;
    bool path = false;
    switch (mode_.phase()) {
        case ConstructionPhase::None:
            return;
        case ConstructionPhase::BuildingAiming:
        case ConstructionPhase::BuildingPinned:
            overlays = building_overlays();
            break;
        case ConstructionPhase::TrailPlacing:
        case ConstructionPhase::TrailConfirm:
            path = true;
            if (const world::PathwayPlan::Tiles* tiles = planned_tiles())
                terrain.render_preview_path(*tiles, camera);
            overlays = path_overlays(camera, window_size);
            break;
    }
    if (!overlays.empty()) overlay_renderer_.render(renderer_, camera, terrain, overlays);

    if (!path || !path_marker_.texture.valid()) return;
    for (const TrailMarker& m : mode_.trail_markers())
        render::draw_anchored(renderer_, camera, path_marker_, static_cast<float>(m.tx),
                              static_cast<float>(m.ty), terrain.sample_height(m.tx, m.ty));
}

std::vector<render::OverlayTileSet> ConstructionController::market_radius_overlays() const {
    std::vector<render::OverlayTileSet> overlays;
    for (const world::PlacedBuilding& market : region().buildings()) {
        if (market.radius == 0) continue;
        render::OverlayTileSet circle = footprint_overlay(market);
        circle.exclusion_shape_id = market.radius;
        circle.show_footprint = false;
        circle.radius_color = render::kOverlayMarketRadius;
        overlays.push_back(circle);
    }
    return overlays;
}

std::vector<render::OverlayTileSet> ConstructionController::building_overlays() const {
    const auto type = registry_->buildings().find(mode_.selected_id());
    if (type == registry_->buildings().end()) return {};
    const std::optional<world::PlacedBuilding> pinned = pinned_building();
    const world::PlacedBuilding placed =
        pinned ? *pinned
               : world::make_placed(type->first, type->second, mode_.cursor_tx(), mode_.cursor_ty());

    // Other buildings need a market.
    std::vector<render::OverlayTileSet> overlays = market_radius_overlays();

    render::OverlayTileSet own = footprint_overlay(placed);
    own.exclusion_shape_id = placed.radius;
    const char* refusal =
        spawning_ ? world::check_spawn(region(), registry_->buildings(), type->second, placed.x,
                                       placed.y)
                  : world::check_placement(region(), registry_->buildings(), type->second,
                                           placed.x, placed.y, session_->money());
    own.is_valid = pinned || !refusal;
    own.show_footprint = !pinned;  // its sprite is there instead
    overlays.push_back(own);

    // A market lights up the buildings it would serve.
    if (placed.radius != 0) {
        for (const world::PlacedBuilding& other : region().buildings()) {
            if (!world::in_market(placed, other)) continue;
            render::OverlayTileSet lit = footprint_overlay(other);
            lit.color_override = render::kOverlayInRadius;
            overlays.push_back(lit);
        }
    }
    return overlays;
}

std::vector<render::OverlayTileSet> ConstructionController::path_overlays(
        const render::Camera& camera, SDL_Point window_size) {
    const world::Region& reg = region();
    std::vector<render::OverlayTileSet> overlays = market_radius_overlays();

    // Ground too high for a canal is red, where it is in view.
    if (mode_.selected_id() == "cana") {
        const float margin = 128.0f * camera.zoom;
        for (int ty = 0; ty < reg.height(); ++ty) {
            for (int tx = 0; tx < reg.width(); ++tx) {
                if (!world::too_high_for_canal(reg, tx, ty)) continue;
                const render::Vec2 p = camera.tile_to_screen(
                    static_cast<float>(tx), static_cast<float>(ty), reg.height_at(tx, ty));
                if (p.x < -margin || p.y < -margin ||
                    p.x > window_size.x + margin || p.y > window_size.y + margin)
                    continue;
                overlays.push_back(tile_overlay(tx, ty, false));
            }
        }
    }

    // The tile under the cursor is red where a click would be refused.
    if (path_plan_ && reg.contains(mode_.cursor_tx(), mode_.cursor_ty())) {
        update_cursor_plan();
        overlays.push_back(tile_overlay(mode_.cursor_tx(), mode_.cursor_ty(), cursor_valid_));
    }
    return overlays;
}

}  // namespace opente::gameplay
