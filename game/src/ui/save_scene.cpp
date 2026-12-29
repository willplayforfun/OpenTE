#include "ui/save_scene.h"

#include <algorithm>
#include <cstdlib>

#include "render/font.h"
#include "ui/scaling.h"
#include "ui/sprite_draw.h"
#include "ui/text_layout.h"

namespace opente::ui {

namespace {
constexpr SDL_Color kGold = {252, 189, 47, 255};
constexpr SDL_Color kWhite = {255, 255, 255, 255};
constexpr SDL_Color kFieldText = {255, 212, 103, 255};
constexpr SDL_Color kFieldEdge = {194, 154, 43, 255};

constexpr int kRowH = 77;
constexpr Rect kNameField = {640, 576, 367, 33};
}  // namespace

SaveScene::SaveScene(SDL_Renderer* renderer, const data::DataRegistry& registry,
                     audio::AudioSystem& audio, const input::KeyBindings& keys,
                     core::SaveLibrary& saves, Mode mode)
    : renderer_(renderer),
      registry_(&registry),
      audio_(&audio),
      keys_(&keys),
      saves_(&saves),
      mode_(mode),
      sprites_(renderer, registry),
      confirm_(renderer, registry, audio, keys) {
    SDL_RenderSetLogicalSize(renderer_, kBaseW, kBaseH);
    fonts_.init(renderer_, registry.game_data_dir() / "fonts");
    refresh();

    if (saving()) {
        std::string pattern = registry.text("uist.misc.dena", "Save Game [1 Save Number]");
        replace_token(pattern, "[1 Save Number]", "{}");
        name_ = saves_->unused_name(pattern);
        SDL_StartTextInput();
    }
}

SaveScene::~SaveScene() {
    SDL_RenderSetLogicalSize(renderer_, 0, 0);
}

void SaveScene::refresh() {
    entries_ = saves_->list();
    selected_ = -1;
    scroll(0);
}

// --- Layout ---

Rect SaveScene::list_box() const {
    return saving() ? Rect{640, 139, 367, 385} : Rect{640, 115, 367, 462};
}

Rect SaveScene::box_of(Part part) const {
    switch (part) {
    case Part::Up:     return {777, saving() ? 108 : 84, 78, 27};
    case Part::Down:   return {777, saving() ? 528 : 594, 76, 26};
    case Part::Accept: return saving() ? Rect{839, 640, 170, 25} : Rect{896, 640, 121, 25};
    case Part::Cancel: return {640, 640, saving() ? 114 : 81, 25};
    case Part::Delete: return {777, 640, 80, 25};
    case Part::None:
    case Part::Row:    break;
    }
    return {};
}

int SaveScene::rows() const {
    return list_box().h / kRowH;
}

bool SaveScene::shown(Part part) const {
    switch (part) {
    case Part::Up:     return first_row_ > 0;
    case Part::Down:   return first_row_ + rows() < static_cast<int>(entries_.size());
    case Part::Accept: return !saving() || !core::trimmed_save_name(name_).empty();
    case Part::Delete: return !saving();
    case Part::Cancel: return true;
    case Part::None:
    case Part::Row:    break;
    }
    return false;
}

SaveScene::Hit SaveScene::hit(int x, int y) const {
    for (const Part part :
         {Part::Up, Part::Down, Part::Accept, Part::Cancel, Part::Delete}) {
        if (shown(part) && box_of(part).contains(x, y)) return {part};
    }
    const Rect list = list_box();
    if (list.contains(x, y)) {
        const int row = (y - list.y) / kRowH;
        const int index = first_row_ + row;
        if (row < rows() && index < static_cast<int>(entries_.size()))
            return {Part::Row, index};
    }
    return {};
}

// --- Input ---

void SaveScene::scroll(int by) {
    const int last = std::max(0, static_cast<int>(entries_.size()) - rows());
    first_row_ = std::clamp(first_row_ + by, 0, last);
}

void SaveScene::ask(Question question, const std::string& title, const std::string& body) {
    question_ = question;
    confirm_.open(title, body);
    hovered_ = pressed_ = {};
}

void SaveScene::report_failure(const std::string& title, const std::string& message) {
    refresh();
    ask(Question::Failure, title, message);
}

void SaveScene::activate(Hit target) {
    switch (target.part) {
    case Part::None:
        break;
    case Part::Row:
        selected_ = target.index;
        if (saving()) name_ = entries_[static_cast<std::size_t>(selected_)].info.name;
        break;
    case Part::Up:
        scroll(-1);
        break;
    case Part::Down:
        scroll(1);
        break;
    case Part::Cancel:
        audio_->play(audio::Cue::MenuClick);
        wants_close_ = true;
        break;
    case Part::Accept:
        audio_->play(audio::Cue::MenuClick);
        if (saving()) {
            const std::string name = core::trimmed_save_name(name_);
            if (const auto existing = saves_->find(name)) {
                std::string body = registry_->text(
                    "uist.misc.same",
                    "Are you sure you want to write over existing game \"[1 gamename]\"?");
                replace_token(body, "[1 gamename]", existing->info.name);
                ask(Question::Overwrite,
                    registry_->text("uist.misc.sati", "Save Confirmation"), body);
            } else {
                save_ = name;
            }
        } else if (selected_ >= 0) {
            const core::SaveLibrary::Entry& entry =
                entries_[static_cast<std::size_t>(selected_)];
            if (entry.problem)
                audio_->play(audio::Cue::Error);
            else
                load_ = entry.key;
        }
        break;
    case Part::Delete:
        audio_->play(audio::Cue::MenuClick);
        if (selected_ >= 0) {
            std::string body = registry_->text(
                "uist.misc.deme", "Are you sure you want to delete \"[1 gamename]\" ?");
            replace_token(body, "[1 gamename]",
                          entries_[static_cast<std::size_t>(selected_)].info.name);
            ask(Question::Delete, registry_->text("uist.misc.deti", "Delete Confirmation"),
                body);
        }
        break;
    }
}

void SaveScene::type(const SDL_Event& event) {
    if (event.type == SDL_TEXTINPUT) {
        // The game's fonts are ASCII.
        const unsigned char c = static_cast<unsigned char>(event.text.text[0]);
        if (c > 126 || !core::allowed_in_save_name(c) ||
            static_cast<int>(name_.size()) >= core::kMaxSaveNameLength) {
            audio_->play(audio::Cue::KeyRefused);
            return;
        }
        name_ += event.text.text[0];
        audio_->play(audio::Cue::KeyTyped);
    } else if (event.key.keysym.sym == SDLK_BACKSPACE && !name_.empty()) {
        // A name taken from the list may hold longer characters than one byte.
        while (name_.size() > 1 && (static_cast<unsigned char>(name_.back()) & 0xC0) == 0x80)
            name_.pop_back();
        name_.pop_back();
        audio_->play(audio::Cue::KeyErased);
    }
}

bool SaveScene::handle_event(const SDL_Event& event) {
    if (confirm_.is_open()) {
        if (confirm_.handle_event(event) == ConfirmDialog::Choice::Okay) {
            if (question_ == Question::Overwrite) {
                save_ = core::trimmed_save_name(name_);
            } else if (question_ == Question::Delete && selected_ >= 0) {
                saves_->remove(entries_[static_cast<std::size_t>(selected_)].key);
                refresh();
            }
        }
        return false;
    }

    switch (event.type) {
    case SDL_TEXTINPUT:
        if (saving()) type(event);
        break;
    case SDL_KEYDOWN:
        if (keys_->action(event.key) == input::Action::Back && !event.key.repeat)
            wants_close_ = true;
        else if (event.key.keysym.sym == SDLK_UP)
            scroll(-1);
        else if (event.key.keysym.sym == SDLK_DOWN)
            scroll(1);
        else if (saving())
            type(event);
        break;
    case SDL_MOUSEMOTION:
        hovered_ = hit(event.motion.x, event.motion.y);
        break;
    case SDL_MOUSEBUTTONDOWN:
        if (event.button.button == SDL_BUTTON_LEFT) {
            pressed_ = hit(event.button.x, event.button.y);
            if (pressed_.part != Part::None && pressed_.part != Part::Row)
                audio_->button_down();
            if (pressed_.part == Part::Up || pressed_.part == Part::Down) {
                activate(pressed_);  // the arrows act at once
                repeat_.start();
            }
        }
        break;
    case SDL_MOUSEBUTTONUP:
        if (event.button.button == SDL_BUTTON_LEFT) {
            const Hit target = hit(event.button.x, event.button.y);
            const bool arrow = pressed_.part == Part::Up || pressed_.part == Part::Down;
            if (target == pressed_ && target.part != Part::None) {
                if (target.part != Part::Row) audio_->button_up();
                // Double-clicking the selected save is the same as Load Game.
                if (!saving() && target.part == Part::Row && target.index == selected_ &&
                    event.button.clicks >= 2)
                    activate({Part::Accept});
                else if (!arrow)
                    activate(target);
            }
            pressed_ = {};
            if (!confirm_.is_open()) hovered_ = hit(event.button.x, event.button.y);
        }
        break;
    default:
        break;
    }
    return false;
}

void SaveScene::update(float dt) {
    const bool arrow = pressed_.part == Part::Up || pressed_.part == Part::Down;
    if (!arrow || !(hovered_ == pressed_) || !shown(pressed_.part) || !repeat_.due(dt)) return;
    audio_->button_down();
    activate(pressed_);
}

// --- Drawing ---

std::string SaveScene::description(const core::SaveLibrary::Entry& entry) const {
    if (entry.problem) {
        switch (*entry.problem) {
        case sim::SaveError::Kind::TooNew:       return "SAVE FROM A NEWER VERSION";
        case sim::SaveError::Kind::Incompatible: return "SAVE FROM AN OLDER VERSION";
        case sim::SaveError::Kind::Corrupted:    break;
        }
        return registry_->text("uist.misc.corr", "CORRUPTED SAVE FILE");
    }
    const auto episode = registry_->episodes().find(entry.info.episode_id);
    const std::string title = episode != registry_->episodes().end()
                                  ? episode->second.name
                                  : entry.info.episode_id;
    std::string year = entry.info.year < 0 ? registry_->text("uist.misc.dat0", "[1] BC")
                                           : registry_->text("uist.misc.dat1", "[1] AD");
    replace_token(year, "[1]", std::to_string(std::abs(entry.info.year)));
    return title + "  " + year;
}

void SaveScene::render_list() {
    const Rect list = list_box();
    const int count = static_cast<int>(entries_.size());
    for (int i = first_row_; i < std::min(first_row_ + rows(), count); ++i) {
        const core::SaveLibrary::Entry& entry = entries_[static_cast<std::size_t>(i)];
        const int y = list.y + (i - first_row_) * kRowH;
        if (i == selected_) {
            const SDL_Rect row{list.x, y, list.w, kRowH};
            SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
            SDL_RenderFillRect(renderer_, &row);
            SDL_SetRenderDrawColor(renderer_, kGold.r, kGold.g, kGold.b, 255);
            for (int inset = 0; inset < 2; ++inset) {
                const SDL_Rect edge{row.x + inset, row.y + inset, row.w - 2 * inset,
                                    row.h - 2 * inset};
                SDL_RenderDrawRect(renderer_, &edge);
            }
        }
        draw_clipped_line(renderer_, fonts_.get("seri", 14), entry.info.name,
                          {list.x + 15, y + 9, 337, 20}, kGold, true, 2);
        draw_clipped_line(renderer_, fonts_.get("sans", 10), entry.info.family,
                          {list.x + 15, y + 30, 337, 20}, kGold, true, 2);
        draw_clipped_line(renderer_, fonts_.get("sans", 10), description(entry),
                          {list.x + 15, y + 51, 337, 20}, kGold, true, 2);
    }

    if (shown(Part::Up))
        blit_frame(renderer_, sprites_, "ui.a_ui.main.stup", pressed_.part == Part::Up,
                   box_of(Part::Up));
    if (shown(Part::Down))
        blit_frame(renderer_, sprites_, "ui.a_ui.main.stdn", pressed_.part == Part::Down,
                   box_of(Part::Down));
}

void SaveScene::render_name_field() {
    const SDL_Rect field = kNameField.to_sdl();
    SDL_SetRenderDrawColor(renderer_, kFieldEdge.r, kFieldEdge.g, kFieldEdge.b, 255);
    SDL_RenderDrawRect(renderer_, &field);
    draw_clipped_line(renderer_, fonts_.get("seri", 14), name_ + "|",
                      {kNameField.x + 8, kNameField.y, kNameField.w - 16, kNameField.h},
                      kFieldText, false, 2);
}

void SaveScene::render_button(const std::string& label, Part part, Align align) {
    render::BitmapFont* font = fonts_.get("seri", 14);
    if (!font || !shown(part)) return;
    const Rect box = box_of(part);
    const int w = font->measure_text(label.c_str());
    Rect line = box;
    line.w = w;
    if (align == Align::Centre) line.x += (box.w - w) / 2;
    if (align == Align::Right) line.x += box.w - w - 4;
    if (pressed_.part == part) {
        ++line.x;
        ++line.y;
    }
    const bool lit = hovered_.part == part || pressed_.part == part;
    draw_line(renderer_, font, label, line, lit ? kWhite : kGold, false, 2);
}

void SaveScene::render() {
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
    SDL_RenderClear(renderer_);
    blit(renderer_, sprites_, "ui.a_ui.main.dark", 0, 0);

    render_list();
    if (saving()) {
        render_name_field();
        render_button("Save Game", Part::Accept, Align::Right);
    } else {
        render_button("Load Game", Part::Accept, Align::Right);
        render_button("Delete", Part::Delete, Align::Centre);
    }
    render_button("Cancel", Part::Cancel, Align::Left);
    confirm_.render(renderer_, fonts_);
}

}  // namespace opente::ui
