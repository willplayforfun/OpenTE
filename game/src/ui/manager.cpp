#include "ui/manager.h"

#include <SDL_log.h>
#include <algorithm>

namespace opente::ui {

bool UIManager::init(SDL_Renderer* renderer, const std::filesystem::path& game_data_dir) {
    renderer_ = renderer;
    fonts_.init(renderer, game_data_dir / "fonts");
    return true;
}

void UIManager::shutdown() {
    stack_.clear();
    closed_.clear();
    hud_.reset();
    fonts_.clear();
}

void UIManager::set_hud(std::unique_ptr<Widget> hud, int window_w, int window_h) {
    hud_ = std::move(hud);
    if (hud_) hud_->layout(Rect{0, 0, window_w, window_h});
}

void UIManager::resize(int window_w, int window_h) {
    const Rect bounds{0, 0, window_w, window_h};
    if (hud_) hud_->layout(bounds);
    for (const Entry& entry : stack_) entry.widget->layout(bounds);
}

void UIManager::open(std::unique_ptr<Widget> dialog, int window_w, int window_h) {
    dialog->layout(Rect{0, 0, window_w, window_h});
    // On top of its own layer, but under any higher one and under a modal.
    const int layer = dialog->layer();
    const auto above = std::find_if(stack_.begin(), stack_.end(), [layer](const Entry& e) {
        return e.modal || e.widget->layer() > layer;
    });
    stack_.insert(above, {std::move(dialog), false});
}

void UIManager::open_modal(std::unique_ptr<Widget> dialog, int window_w, int window_h) {
    dialog->layout(Rect{0, 0, window_w, window_h});
    stack_.push_back({std::move(dialog), true});
}

void UIManager::close(Widget* dialog) {
    auto it = std::find_if(stack_.begin(), stack_.end(),
                           [dialog](const Entry& e) { return e.widget.get() == dialog; });
    if (it == stack_.end()) return;
    closed_.push_back(std::move(it->widget));
    stack_.erase(it);
}

bool UIManager::is_open(const Widget* dialog) const {
    return std::any_of(stack_.begin(), stack_.end(),
                       [dialog](const Entry& e) { return e.widget.get() == dialog; });
}

bool UIManager::handle_event(const SDL_Event& e) {
    // A HUD overlay (e.g. an open dropdown) sits above everything, so it gets
    // first crack at events.
    const bool hud_priority = hud_ && hud_->wants_event_priority();
    if (hud_priority && hud_->handle_event(e)) return true;

    // Handling an event may open or close dialogs, so go through the ones that
    // were there when it arrived.
    std::vector<std::pair<Widget*, bool>> dialogs;  // and whether each is modal
    for (const Entry& entry : stack_) dialogs.emplace_back(entry.widget.get(), entry.modal);

    // A dialog in the middle of something (a drag) comes before the others.
    for (const auto& [dialog, modal] : dialogs)
        if (is_open(dialog) && dialog->wants_event_priority() && dialog->handle_event(e))
            return true;

    // Dialogs are above the HUD in z-order, so they get next crack at events,
    // topmost first.
    for (auto it = dialogs.rbegin(); it != dialogs.rend(); ++it) {
        const auto [dialog, modal] = *it;
        if (!is_open(dialog)) continue;
        const bool consumed = dialog->handle_event(e);
        if (modal || consumed) return true;
    }
    // HUD buttons receive events only when no dialog consumed them (and only if
    // the HUD didn't already get a priority pass above).
    if (hud_ && !hud_priority) return hud_->handle_event(e);
    return false;
}

void UIManager::render() {
    closed_.clear();  // nothing of theirs is running now
    // HUD bars are below the dialog stack...
    if (hud_) hud_->render(renderer_, fonts_);
    for (const auto& entry : stack_) {
        entry.widget->render(renderer_, fonts_);
    }
    // ...but a HUD overlay (open dropdown) draws on top of the whole stack.
    if (hud_) hud_->render_overlay(renderer_, fonts_);
}

}  // namespace opente::ui
