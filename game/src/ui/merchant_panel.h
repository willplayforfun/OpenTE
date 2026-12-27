#pragma once

// The Merchants panel, down the left side like the build menu. It shows the
// merchants on offer and hires the one picked.

#include <functional>
#include <string>
#include <vector>

#include "audio/audio_system.h"
#include "data/registry.h"
#include "render/sprite_cache.h"
#include "ui/widget.h"

namespace opente::ui {

struct CandidateRow {
    int candidate = 0;  // handed back to `on_hire`
    std::string name;
    std::string ability;
    std::string icon;  // sprite id
};

class MerchantPanel : public Widget {
public:
    MerchantPanel(const data::DataRegistry& registry, render::SpriteCache& sprites,
                  audio::AudioSystem& audio);

    void set_candidates(std::vector<CandidateRow> rows, int price);

    /// Gets the picked candidate, or -1 if none is.
    std::function<void(int candidate)> on_hire;

    void layout(Rect window_bounds) override;
    void render(SDL_Renderer* renderer, FontCache& fonts) const override;
    bool handle_event(const SDL_Event& e) override;

private:
    Rect row_rect(std::size_t index) const;

    const data::DataRegistry* registry_;
    render::SpriteCache* sprites_;
    audio::AudioSystem* audio_;

    std::vector<CandidateRow> rows_;
    int price_ = 0;
    int selected_ = -1;  // a candidate
    bool pressed_ = false;
    int extra_h_ = 0;  // height beyond the art's
};

}  // namespace opente::ui
