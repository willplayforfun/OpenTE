#include "render/area_overlay.h"

#include "render/iso.h"
#include "world/radius_shapes.h"

namespace opente::render {

namespace {

/// One colored isometric tile quad with height displacement. Uses the same
/// vertex layout as TerrainRenderer: the 4 grid-corner vertices of tile (tx,ty)
/// are at grid positions (tx,ty),(tx+1,ty),(tx+1,ty+1),(tx,ty+1).
void render_tile_quad(SDL_Renderer* renderer, const Camera& camera,
                      const TerrainRenderer& terrain, int tx, int ty, SDL_Color color) {
    const int gx[4] = {tx,   tx+1, tx+1, tx  };
    const int gy[4] = {ty,   ty,   ty+1, ty+1};

    SDL_Vertex verts[4];
    for (int i = 0; i < 4; ++i) {
        Vec2 wp = tile_to_world(static_cast<float>(gx[i]),
                                static_cast<float>(gy[i]));
        wp.y -= terrain.sample_height(gx[i], gy[i]) * kPixelsPerAltiUnit;
        Vec2 sp = camera.world_to_screen(wp);
        verts[i].position  = {sp.x, sp.y};
        verts[i].color     = color;
        verts[i].tex_coord = {0.0f, 0.0f};
    }

    const int indices[6] = {0, 1, 2, 0, 2, 3};
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(renderer, nullptr, verts, 4, indices, 6);
}

}  // namespace

OverlayTileSet footprint_overlay(const world::PlacedBuilding& building) {
    OverlayTileSet overlay;
    overlay.anchor_tx = building.x;
    overlay.anchor_ty = building.y;
    overlay.footprint_w = building.width;
    overlay.footprint_h = building.height;
    return overlay;
}

OverlayTileSet radius_overlay(const world::PlacedBuilding& building, int radius,
                              SDL_Color color) {
    OverlayTileSet overlay = footprint_overlay(building);
    overlay.exclusion_shape_id = radius;
    overlay.show_footprint = false;
    overlay.radius_color = color;
    return overlay;
}

void render_area_overlays(SDL_Renderer* renderer, const Camera& camera,
                          const TerrainRenderer& terrain,
                          const std::vector<OverlayTileSet>& overlays) {
    for (const OverlayTileSet& ots : overlays) {
        // 1. Market radius (drawn first so the footprint renders on top),
        //    centred on the middle of the footprint.
        const int shape = ots.exclusion_shape_id;
        if (const world::RowExtent* rows = world::radius_rows(shape)) {
            const int cx = ots.anchor_tx + ots.footprint_w / 2;
            const int cy = ots.anchor_ty + ots.footprint_h / 2;
            for (int r = 0; r < 2 * shape; ++r)
                for (int dx = rows[r].min_dx; dx <= rows[r].max_dx; ++dx)
                    render_tile_quad(renderer, camera, terrain,
                                     cx + dx, cy + r - shape,
                                     ots.radius_color.a > 0 ? ots.radius_color
                                                            : kOverlayExclusion);
        }

        if (!ots.show_footprint) continue;

        // 2. Footprint rectangle on top (anchor = top-left corner).
        const SDL_Color fp_color = (ots.color_override.a > 0)
                                       ? ots.color_override
                                       : (ots.is_valid ? kOverlayValid : kOverlayInvalid);
        for (int dfy = 0; dfy < ots.footprint_h; ++dfy) {
            for (int dfx = 0; dfx < ots.footprint_w; ++dfx) {
                render_tile_quad(renderer, camera, terrain,
                                 ots.anchor_tx + dfx, ots.anchor_ty + dfy,
                                 fp_color);
            }
        }
    }
}

}  // namespace opente::render
