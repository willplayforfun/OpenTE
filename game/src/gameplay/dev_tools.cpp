#include "gameplay/dev_tools.h"

#include <imgui.h>

#include <cmath>
#include <cstdio>
#include <map>
#include <utility>

#include "core/settings.h"
#include "render/iso.h"
#include "ui/hud.h"
#include "ui/scaling.h"

namespace opente::gameplay {

namespace {
/// A length given in pixels at 1x, at the current UI scale.
float scaled(float pixels) { return pixels * ImGui::GetFontSize() / 13.0f; }

/// Resizes the current window when the UI scale changes, to fit its contents'
/// new size. Call right after Begin.
void follow_ui_scale() {
    if (ImGui::IsWindowCollapsed()) return;  // caught up when expanded
    ImGuiStorage* storage = ImGui::GetStateStorage();
    const ImGuiID id = ImGui::GetID("##font_size");
    const float size = ImGui::GetFontSize();
    const float last = storage->GetFloat(id, size);
    if (last != size) {
        const ImVec2 window = ImGui::GetWindowSize();
        ImGui::SetWindowSize({window.x * size / last, window.y * size / last});
    }
    storage->SetFloat(id, size);
}
}  // namespace

DevTools::DevTools()
    : defaults_{render::kSlopeGradientScale,
                render::kAmbientR,
                render::kAmbientG,
                render::kAmbientB,
                render::kVertexColorScale} {}

void DevTools::render(SDL_Renderer* renderer, render::FontCache& fonts, const State& state) {
    if (show_font_test_) render_font_test(renderer, fonts);
    if (show_main_) render_main(state);
    if (show_spawn_) render_spawn(state);
    if (show_advance_) render_advance(state);
    if (show_send_) render_send(state);
    if (show_events_) render_events(state);
    if (show_lighting_) render_lighting(state.terrain);
}

void DevTools::render_main(const State& state) {
    ImGui::Begin("Dev Tools", &show_main_);
    follow_ui_scale();

    if (ImGui::CollapsingHeader("Episode", ImGuiTreeNodeFlags_DefaultOpen))
        render_episode_section(state);
    ImGui::Separator();

    if (ImGui::Button("Spawn farms and mines...")) show_spawn_ = true;
    if (ImGui::Button("Test advance pop-up...")) show_advance_ = true;
    if (ImGui::Button("Send a merchant...")) show_send_ = true;
    if (ImGui::Button("Start an event...")) show_events_ = true;
    if (ImGui::Button("End the episode now")) on_end_episode();
    render_preferences(state);
    ImGui::Separator();

    if (ImGui::CollapsingHeader("Terrain")) render_terrain_section(state.terrain);
    ImGui::Separator();
    if (ImGui::Button("Lighting controls...")) show_lighting_ = true;
    ImGui::Separator();

    if (ImGui::CollapsingHeader("Interface", ImGuiTreeNodeFlags_DefaultOpen))
        render_interface_section(state);
    ImGui::Separator();

    if (ImGui::CollapsingHeader("Camera")) {
        ImGui::Checkbox("Show zoom overlay", &show_zoom_overlay_);
        ImGui::Text("Zoom: %.2fx", state.zoom);
        if (ImGui::Button("Snap zoom to nearest integer"))
            on_zoom_selected(std::round(state.zoom));
    }
    ImGui::Separator();

    if (ImGui::CollapsingHeader("Font")) {
        ImGui::Checkbox("Font test overlay", &show_font_test_);
        ImGui::TextDisabled("Shows text samples with baseline guides.");
    }
    ImGui::End();
}

void DevTools::render_preferences(const State& state) {
    ImGui::TextDisabled("This game:");
    sim::GamePreferences preferences = state.preferences;
    bool changed = ImGui::Checkbox("Combat", &preferences.combat);
    changed |= ImGui::Checkbox("Random events", &preferences.random_events);
    changed |= ImGui::Checkbox("Historical events", &preferences.historical_events);
    if (changed) on_preferences_changed(preferences);
}

void DevTools::render_episode_section(const State& state) {
    const world::Region& region = state.world.region(state.region_index);
    ImGui::TextDisabled("Episode: %-6s  Region: %s  Culture: %s", state.episode_id.c_str(),
                        region.name().c_str(), region.culture_set().c_str());

    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginListBox("##eplist", ImVec2(0, scaled(120)))) {
        for (const auto& [id, episode] : state.registry.episodes()) {
            const bool selected = id == state.episode_id;
            char label[64];
            std::snprintf(label, sizeof(label), "%-6s  %s", id.c_str(), episode.name.c_str());
            if (ImGui::Selectable(label, selected) && !selected) on_episode_selected(id);
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndListBox();
    }

    if (state.world.region_count() < 2) return;
    ImGui::Separator();
    ImGui::TextUnformatted("Regions:");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginListBox("##reglist", ImVec2(0, scaled(80)))) {
        for (int i = 0; i < state.world.region_count(); ++i) {
            const bool selected = i == state.region_index;
            if (ImGui::Selectable(state.world.region(i).name().c_str(), selected))
                on_region_selected(i);
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndListBox();
    }
}

void DevTools::render_spawn(const State& state) {
    ImGui::SetNextWindowSize({scaled(320), 0}, ImGuiCond_FirstUseEver);
    ImGui::Begin("Spawn farms and mines", &show_spawn_);
    follow_ui_scale();
    ImGui::TextWrapped("Pick one, then left-click the map. Right-click or Escape stops.");

    const std::string& culture = state.world.region(state.region_index).culture_set();
    std::map<std::pair<std::string, std::string>, std::string> by_name;  // (name, id) -> id
    for (const auto& [id, building] : state.registry.buildings())
        if (building.type == "bres" && building.culture_set == culture)
            by_name.emplace(std::make_pair(building.name, id), id);

    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginListBox("##spawnlist", ImVec2(0, scaled(160)))) {
        for (const auto& [key, id] : by_name) {
            const std::string label = key.first + "##" + id;
            if (ImGui::Selectable(label.c_str())) on_spawn_selected(id);
        }
        ImGui::EndListBox();
    }
    ImGui::End();
}

void DevTools::render_events(const State& state) {
    ImGui::SetNextWindowSize({scaled(320), 0}, ImGuiCond_FirstUseEver);
    ImGui::Begin("Start an event", &show_events_);
    follow_ui_scale();
    ImGui::TextWrapped("Pick one to start it wherever it can happen.");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginListBox("##eventlist", ImVec2(0, scaled(220)))) {
        static constexpr const char* kTypes[] = {
            "amba", "binv", "blig", "civi", "cwar", "fami", "icon", "mobi", "outb",
            "patr", "plag", "quak", "raid", "shor", "stri", "typh", "warr"};
        for (const char* type : kTypes) {
            const std::string name = state.registry.event(type).name;
            const std::string label = name + "##" + type;
            if (ImGui::Selectable(label.c_str()))
                event_result_ = name + (on_event_picked(type) ? " started."
                                                              : " can happen nowhere now.");
        }
        ImGui::EndListBox();
    }
    ImGui::TextWrapped("%s", event_result_.c_str());
    ImGui::End();
}

void DevTools::render_send(const State& state) {
    ImGui::SetNextWindowSize({scaled(320), 0}, ImGuiCond_FirstUseEver);
    ImGui::Begin("Send a merchant", &show_send_);
    follow_ui_scale();
    if (state.merchants.empty()) {
        send_merchant_.reset();
        ImGui::TextWrapped("Hire a merchant first.");
        ImGui::End();
        return;
    }
    const int count = static_cast<int>(state.merchants.size());
    if (!send_merchant_ || *send_merchant_ >= count) send_merchant_ = 0;
    ImGui::TextWrapped("Left-click the map to send the picked merchant there, in any region. "
                       "Close this window to stop.");
    for (int i = 0; i < count; ++i) {
        const sim::Merchant& merchant = state.merchants[static_cast<std::size_t>(i)];
        const std::string label = merchant.name + "##" + std::to_string(i);
        if (ImGui::Selectable(label.c_str(), *send_merchant_ == i)) send_merchant_ = i;
    }
    const sim::Merchant& picked = state.merchants[static_cast<std::size_t>(*send_merchant_)];
    ImGui::Separator();
    ImGui::TextDisabled("Speed %d  Tile %d, %d%s", picked.speed, picked.tile.x, picked.tile.y,
                        picked.inside ? "  (inside)" : "");
    if (ImGui::Button("Set bandits on it"))
        ambush_result_ = on_ambush(*send_merchant_) ? "" : "No bandits to be had here.";
    ImGui::TextWrapped("%s", ambush_result_.c_str());
    if (ImGui::Button("Offer it an ability")) on_ability_offered(*send_merchant_);
    ImGui::TextWrapped("Transporter (changed free of charge):");
    for (const auto& [id, type] : state.registry.transporters()) {
        const data::TransporterEpisodeStats* stats = type.in_episode(state.episode_id);
        if (!stats) continue;
        const std::string label = type.name + " (" + stats->path_type + ")##" + id;
        if (ImGui::Selectable(label.c_str(), picked.transporter == id))
            on_merchant_transporter(*send_merchant_, id);
    }
    ImGui::End();
}

void DevTools::render_advance(const State& state) {
    ImGui::SetNextWindowSize({scaled(320), 0}, ImGuiCond_FirstUseEver);
    ImGui::Begin("Test advance pop-up", &show_advance_);
    follow_ui_scale();
    ImGui::TextWrapped("Pick one to see its pop-up. Its buttons only close it.");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginListBox("##advancelist", ImVec2(0, scaled(160)))) {
        for (const std::string& id : state.advances) {
            const std::string label = state.registry.technology(id).name + "##" + id;
            if (ImGui::Selectable(label.c_str())) on_advance_preview(id);
        }
        ImGui::EndListBox();
    }
    ImGui::End();
}

void DevTools::render_terrain_section(render::TerrainRenderer& terrain) {
    ImGui::Checkbox("Shore overlays",    &terrain.shore_overlays_enabled);
    ImGui::Checkbox("Slope shading",     &terrain.slope_shading_enabled);
    ImGui::Checkbox("Terrain blending",  &terrain.terrain_blending_enabled);
    ImGui::Checkbox("Debug labels",      &terrain.terrain_debug_labels_enabled);
    if (ImGui::DragFloat("Alti scale factor",
                         &render::kAltiScaleFactor, 0.1f, 0.5f, 50.0f,
                         "%.2f (default 10.0)")) {
        render::kAltiToWorldHeight  = render::kAltiScaleFactor / 256.0f;
        render::kPixelsPerAltiUnit  = render::kPixelsPerWorldHeightUnit
                                      * render::kAltiToWorldHeight;
        terrain.rebuild_vertex_colors();
    }
    if (ImGui::DragFloat("Pixels per world-height unit",
                         &render::kPixelsPerWorldHeightUnit, 0.25f, 1.0f, 200.0f,
                         "%.2f (default 45.25)")) {
        render::kPixelsPerAltiUnit = render::kPixelsPerWorldHeightUnit
                                     * render::kAltiToWorldHeight;
    }
}

void DevTools::render_interface_section(const State& state) {
    ImGui::TextUnformatted("UI scale:");
    for (const float scale : core::UserSettings::kUiScales) {
        char label[8];
        std::snprintf(label, sizeof(label), "%gx", scale);
        ImGui::SameLine();
        if (ImGui::RadioButton(label, ui::g_ui_scale == scale)) ui::g_ui_scale = scale;
    }
    ImGui::TextDisabled("Canvas: %dx%d", state.canvas_w, state.canvas_h);
    if (state.ui_scale < ui::g_ui_scale)
        ImGui::TextWrapped("Reduced to %.2fx to fit the window.", state.ui_scale);
}

void DevTools::render_zoom_overlay(SDL_Renderer* renderer, render::FontCache& fonts, float zoom,
                                   int canvas_w) const {
    render::BitmapFont* font = fonts.ui();
    if (!show_zoom_overlay_ || !font) return;
    char text[32];
    std::snprintf(text, sizeof(text), "Zoom: %.2fx", zoom);
    font->draw_text_shadowed(renderer, text, canvas_w - font->measure_text(text) - 8,
                             ui::HudBars::kTopBarH + 6, {220, 220, 220, 255});
}

void DevTools::render_font_test(SDL_Renderer* renderer, render::FontCache& fonts) {
    render::BitmapFont* font = fonts.ui();
    if (!font) return;

    const SDL_Rect panel{20, 20, 680, 440};
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 10, 10, 20, 230);
    SDL_RenderFillRect(renderer, &panel);
    SDL_SetRenderDrawColor(renderer, 100, 100, 160, 200);
    SDL_RenderDrawRect(renderer, &panel);

    const int lh  = font->line_height();
    const int asc = font->ascender();
    int x = panel.x + 12;
    int y = panel.y + 12 + asc;

    auto row = [&](const char* text, SDL_Color color) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 180, 40, 40, 80);
        SDL_RenderDrawLine(renderer, x, y, panel.x + panel.w - 12, y);
        font->draw_text(renderer, text, x, y, color);
        y += lh + 2;
    };

    const SDL_Color white  = {255, 255, 255, 255};
    const SDL_Color yellow = {220, 200, 100, 255};
    const SDL_Color cyan   = {120, 220, 220, 255};
    const SDL_Color gray   = {160, 160, 160, 255};

    row("The quick brown fox jumps over the lazy dog", white);
    row("ABCDEFGHIJKLMNOPQRSTUVWXYZ", yellow);
    row("abcdefghijklmnopqrstuvwxyz", yellow);
    row("0123456789  !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~", cyan);
    row("Pack my box with five dozen liquor jugs.", white);
    row("Sphinx of black quartz, judge my vow.", white);
    row("Ag Bp Qj Wy Tz  (ascender/descender mix)", gray);
    row("Trade Empires  -  OpenTE clone  -  bitmap font test", white);

    y += 4;
    ImGui::SetNextWindowPos({static_cast<float>(x), static_cast<float>(y)});
    ImGui::SetNextWindowSize({scaled(500), 0});
    ImGui::SetNextWindowBgAlpha(0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, {0, 0, 0, 0});
    ImGui::Begin("##font_info", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
        ImGuiWindowFlags_NoNav        | ImGuiWindowFlags_NoMove);
    ImGui::TextColored({0.5f, 0.5f, 0.7f, 1.0f},
        "clea 12pt  asc=%d  lh=%d  (backtick=dev, toggle in Font section)", asc, lh);
    ImGui::End();
    ImGui::PopStyleColor();
}

void DevTools::render_lighting(render::TerrainRenderer& terrain) {
    ImGui::Begin("Lighting controls", &show_lighting_);
    follow_ui_scale();
    ImGui::TextWrapped(
        "Adjust the terrain slope-shading lighting in realtime. Changes "
        "rebuild the per-vertex mesh colors immediately.");
    ImGui::Separator();

    bool changed = false;
    changed |= ImGui::DragFloat("Slope gradient scale", &render::kSlopeGradientScale,
                                0.01f, 0.0f, 20.0f);
    changed |= ImGui::DragFloat("Ambient R", &render::kAmbientR, 0.001f, 0.0f, 1.0f);
    changed |= ImGui::DragFloat("Ambient G", &render::kAmbientG, 0.001f, 0.0f, 1.0f);
    changed |= ImGui::DragFloat("Ambient B", &render::kAmbientB, 0.001f, 0.0f, 1.0f);
    changed |= ImGui::DragFloat("Vertex color scale", &render::kVertexColorScale,
                                0.01f, 0.0f, 4.0f);

    ImGui::Separator();
    if (ImGui::Button("Reset to defaults")) {
        render::kSlopeGradientScale      = defaults_.slope_gradient_scale;
        render::kAmbientR                = defaults_.ambient_r;
        render::kAmbientG                = defaults_.ambient_g;
        render::kAmbientB                = defaults_.ambient_b;
        render::kVertexColorScale        = defaults_.vertex_color_scale;
        changed = true;
    }

    if (changed) terrain.rebuild_vertex_colors();

    ImGui::End();
}

}  // namespace opente::gameplay
