#include "ui/save_scene.h"

#include <algorithm>

#include "render/font.h"
#include "ui/number_format.h"
#include "ui/palette.h"
#include "ui/scaling.h"
#include "ui/sprite_draw.h"
#include "ui/text_layout.h"

namespace opente::ui {

namespace {
constexpr SDL_Color kFieldText = {255, 212, 103, 255};
constexpr SDL_Color kFieldEdge = {194, 154, 43, 255};

constexpr int kRowH = 77;
constexpr Rect kNameField = {640, 576, 367, 33};

/// The list of saves, shorter when saving to leave room for the name field.
ScrollList save_list(bool saving) {
    if (saving) return ScrollList({640, 139, 367, 385}, kRowH, {777, 108, 78, 27},
                                  {777, 528, 76, 26});
    return ScrollList({640, 115, 367, 462}, kRowH, {777, 84, 78, 27}, {777, 594, 76, 26});
}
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
      confirm_(renderer, registry, audio, keys),
      list_(save_list(mode == Mode::Save)) {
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
    list_.set_count(static_cast<int>(entries_.size()));
    list_.select(-1);
}

const core::SaveLibrary::Entry* SaveScene::selected() const {
    if (list_.selected() < 0) return nullptr;
    return &entries_[static_cast<std::size_t>(list_.selected())];
}

// --- Layout ---

Rect SaveScene::box_of(Part button) const {
    switch (button) {
    case Part::Accept: return saving() ? Rect{839, 640, 170, 25} : Rect{896, 640, 121, 25};
    case Part::Cancel: return {640, 640, saving() ? 114 : 81, 25};
    case Part::Delete: return {777, 640, 80, 25};
    case Part::None:
    case Part::Row:
    case Part::Up:
    case Part::Down:   break;  // the list's
    }
    return {};
}

bool SaveScene::shown(Part button) const {
    if (button == Part::Accept) return !saving() || !core::trimmed_save_name(name_).empty();
    if (button == Part::Delete) return !saving();
    return button == Part::Cancel;
}

SaveScene::Hit SaveScene::hit(int x, int y) const {
    if (list_.on_up(x, y)) return {Part::Up};
    if (list_.on_down(x, y)) return {Part::Down};
    for (const Part button : {Part::Accept, Part::Cancel, Part::Delete})
        if (shown(button) && box_of(button).contains(x, y)) return {button};
    const int row = list_.row_at(x, y);
    if (row >= 0) return {Part::Row, row};
    return {};
}

// --- Input ---

void SaveScene::ask(Question question, const std::string& title, const std::string& body) {
    question_ = question;
    confirm_.open(title, body);
    mouse_.reset();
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
        list_.select(target.index);
        if (saving()) name_ = selected()->info.name;
        break;
    case Part::Up:
        list_.scroll(-1);
        break;
    case Part::Down:
        list_.scroll(1);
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
        } else if (const core::SaveLibrary::Entry* entry = selected()) {
            if (entry->problem)
                audio_->play(audio::Cue::Error);
            else
                load_ = entry->key;
        }
        break;
    case Part::Delete:
        audio_->play(audio::Cue::MenuClick);
        if (const core::SaveLibrary::Entry* entry = selected()) {
            std::string body = registry_->text(
                "uist.misc.deme", "Are you sure you want to delete \"[1 gamename]\" ?");
            replace_token(body, "[1 gamename]", entry->info.name);
            ask(Question::Delete, registry_->text("uist.misc.deti", "Delete Confirmation"),
                body);
        }
        break;
    }
}

void SaveScene::click(const Hit& target, int clicks) {
    if (!saving() && target.part == Part::Row && target.index == list_.selected() && clicks >= 2)
        activate({Part::Accept});
    else
        activate(target);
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
            } else if (question_ == Question::Delete && selected()) {
                saves_->remove(selected()->key);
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
            list_.scroll(-1);
        else if (event.key.keysym.sym == SDLK_DOWN)
            list_.scroll(1);
        else if (saving() && (event.key.keysym.sym == SDLK_RETURN ||
                              event.key.keysym.sym == SDLK_KP_ENTER)) {
            // The name field always has the keys, so Enter is Save Game.
            if (!event.key.repeat && shown(Part::Accept)) activate({Part::Accept});
        } else if (saving())
            type(event);
        break;
    default:
        mouse_.handle_event(
            event, *audio_,
            // Nothing lights up behind a question.
            [this](int x, int y) { return confirm_.is_open() ? Hit{} : hit(x, y); },
            [this](const Hit& target, int clicks) { click(target, clicks); });
        break;
    }
    return false;
}

void SaveScene::update(float dt) {
    mouse_.update(dt, *audio_, list_.can_scroll(mouse_.held(Part::Up) ? -1 : 1),
                  [this](const Hit& target, int) { activate(target); });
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
    return title + "  " + format_year(*registry_, entry.info.year);
}

void SaveScene::render_list() {
    list_.render(renderer_, sprites_, mouse_.held(Part::Up), mouse_.held(Part::Down),
                 [this](int i, const Rect& row) {
                     const core::SaveLibrary::Entry& entry =
                         entries_[static_cast<std::size_t>(i)];
                     const auto line = [&](const char* face, int size, int dy,
                                           const std::string& text) {
                         draw_clipped_line(renderer_, fonts_.get(face, size), text,
                                           {row.x + 15, row.y + dy, 337, 20}, kMenuGold, true, 2);
                     };
                     line("seri", 14, 9, entry.info.name);
                     line("sans", 10, 30, entry.info.family);
                     line("sans", 10, 51, description(entry));
                 });
}

void SaveScene::render_name_field() {
    draw_outline(renderer_, kNameField, kFieldEdge);
    draw_clipped_line(renderer_, fonts_.get("seri", 14), name_ + "|",
                      {kNameField.x + 8, kNameField.y, kNameField.w - 16, kNameField.h},
                      kFieldText, false, 2);
}

void SaveScene::render_button(const std::string& label, Part part, TextAlign align) {
    if (!shown(part)) return;
    draw_text_button(renderer_, fonts_.get("seri", 14), label, box_of(part), align,
                     mouse_.over(part), mouse_.held(part));
}

void SaveScene::render() {
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
    SDL_RenderClear(renderer_);
    blit(renderer_, sprites_, "ui.a_ui.main.dark", 0, 0);

    render_list();
    if (saving()) {
        render_name_field();
        render_button("Save Game", Part::Accept, TextAlign::Right);
    } else {
        render_button("Load Game", Part::Accept, TextAlign::Right);
        render_button("Delete", Part::Delete, TextAlign::Centre);
    }
    render_button("Cancel", Part::Cancel, TextAlign::Left);
    confirm_.render(renderer_, fonts_);
}

}  // namespace opente::ui
