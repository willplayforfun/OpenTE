#pragma once

// The Advances panel, down the left side like the build menu: the advances on
// offer with a Purchase button, those the family has with a License button, and
// a description of the selected one. See spec/ui.md "Advances".

#include <functional>
#include <string>
#include <vector>

#include "audio/audio_system.h"
#include "data/registry.h"
#include "render/sprite_cache.h"
#include "ui/scroll_area.h"
#include "ui/widget.h"

namespace opente::ui {

struct AdvanceRow {
    std::string id;
    std::string text;
    std::string icon;  // sprite id of a family's flag mark; empty for none
    bool can_buy = false;
    bool can_license = false;
};

struct AdvanceDetail {
    std::string name;
    std::string text;
};

class AdvancesPanel : public Widget {
public:
    AdvancesPanel(const data::DataRegistry& registry, render::SpriteCache& sprites,
                  audio::AudioSystem& audio);

    /// The two lists. The selection stays if its advance is still listed.
    void set_rows(std::vector<AdvanceRow> for_sale, std::vector<AdvanceRow> owned);

    std::function<AdvanceDetail(const std::string& id)> describe;
    std::function<void(const std::string& id)> on_purchase;
    std::function<void(const std::string& id)> on_license;

    void layout(Rect window_bounds) override;
    void render(SDL_Renderer* renderer, FontCache& fonts) const override;
    bool handle_event(const SDL_Event& e) override;
    void update(float dt);

private:
    const AdvanceRow* selected() const;
    void select(const std::string& id);
    void place_lists();
    void render_list(SDL_Renderer* renderer, FontCache& fonts, const ScrollArea& area,
                     const std::vector<AdvanceRow>& rows) const;
    void render_button(SDL_Renderer* renderer, const Rect& box, bool down) const;

    const data::DataRegistry* registry_;
    render::SpriteCache* sprites_;
    audio::AudioSystem* audio_;

    std::vector<AdvanceRow> for_sale_;
    std::vector<AdvanceRow> owned_;
    std::string selected_id_;
    AdvanceDetail detail_;
    int pressed_ = 0;  // 1 Purchase, 2 License
    int extra_h_ = 0;  // height beyond the art's, given to the owned list

    Rect buy_rect_, license_rect_;
    ScrollArea sale_area_, owned_area_;
    mutable ScrollArea text_area_;  // its height is known once the text is wrapped
};

}  // namespace opente::ui
