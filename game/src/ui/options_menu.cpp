#include "ui/options_menu.h"

#include <cstdio>
#include <utility>
#include <vector>

#include "render/font.h"
#include "ui/palette.h"
#include "ui/text_layout.h"

namespace opente::ui {

namespace {

using input::Action;
using input::KeyBindings;
using input::KeyChord;

// Between the background's two borders, and clear of its shaded right side.
constexpr Rect kPanel = {16, 80, 566, 602};
constexpr Rect kTitle = {kPanel.x, kPanel.y + 10, kPanel.w, 30};
constexpr Rect kContent = {kPanel.x + 30, kPanel.y + 44, kPanel.w - 60, kPanel.h - 58};

// The key list, under the scrolling speed.
constexpr int kHeaderY = kContent.y + 32;
constexpr int kKeysY = kHeaderY + 22;
constexpr int kKeyRow = 23;
constexpr int kSlotW = 144;
constexpr int kSlotX = kContent.x + kContent.w - KeyBindings::kSlots * kSlotW;
constexpr int kHintY = kKeysY + input::kActionCount * kKeyRow + 14;
constexpr Rect kResetButton = {kContent.x, kPanel.y + kPanel.h - 38, 220, 28};
constexpr Rect kCancelButton = {kContent.x + kContent.w - 160, kResetButton.y, 160, 28};

constexpr Rect kColumn = {655, 135, 354, 30};  // as the main menu's buttons
constexpr int kColumnStep = 52;

}  // namespace

OptionsMenu::Section OptionsMenu::section_of(int button) {
    switch (button) {
    case kInterface: return Section::Interface;
    case kAudio:     return Section::Audio;
    case kControls:  return Section::Controls;
    default:         return Section::None;
    }
}

const char* OptionsMenu::title_of(int button) {
    switch (button) {
    case kInterface: return "Interface";
    case kAudio:     return "Audio";
    case kControls:  return "Controls";
    default:         return "Back";
    }
}

OptionsMenu::OptionsMenu(SDL_Renderer* renderer, const data::DataRegistry& registry,
                         audio::AudioSystem& audio, input::KeyBindings& keys,
                         core::UserSettings& settings, render::FontCache& fonts,
                         std::function<void()> on_changed)
    : renderer_(renderer),
      registry_(&registry),
      audio_(&audio),
      keys_(&keys),
      settings_(&settings),
      fonts_(&fonts),
      on_changed_(std::move(on_changed)),
      confirm_(renderer, registry, audio, keys) {
    stone_ = load_stone(renderer, registry);
}

void OptionsMenu::open() {
    open_ = true;
    show(Section::None);
    press_.reset();
    hovered_ = kNone;
}

void OptionsMenu::show(Section section) {
    section_ = section;
    capturing_ = kNone;
    hint_.clear();

    core::UserSettings& s = *settings_;
    const auto text = [this](const char* key, const char* fallback) {
        return registry_->text(std::string("pref.labl.") + key, fallback);
    };
    std::vector<OptionRow> rows;
    std::vector<std::string> scales;
    ui_scale_choice_ = 0;
    // Classic opponents are not offered yet, and a default of Classic gives Modern.
    opponent_choice_ =
        s.default_opponent == static_cast<int>(core::Opponent::None) ? 0 : 1;
    for (const float scale : core::UserSettings::kUiScales) {
        char name[8];
        std::snprintf(name, sizeof(name), "x%g", scale);
        if (scale <= s.ui_scale) ui_scale_choice_ = static_cast<int>(scales.size());
        scales.push_back(name);
    }
    switch (section) {
    case Section::Interface:
        rows = {
            OptionRow::heading("Display"),
            OptionRow::toggle("Full screen", s.fullscreen),
            OptionRow::toggle("Lock cursor to window", s.lock_cursor),
            OptionRow::choice("UI Scale", ui_scale_choice_, 0, std::move(scales)),
            OptionRow::heading("New Games"),
            OptionRow::choice("Default opponent", opponent_choice_, 0, {"None", "Modern"}),
            OptionRow::choice("Difficulty of Modern opponents",s.default_difficulty, 0,
                              {"Easy", "Medium", "Hard"}),
            OptionRow::heading("Help"),
            OptionRow::toggle(text("ptip", "Show game play tips"), s.tips),
            OptionRow::heading("UI"),
            OptionRow::toggle(
                text("hire", "After hiring a new merchant, switch panel to merchant list"),
                s.roster_after_hiring),
            OptionRow::toggle(text("clos", "Close route panel after saving a route"),
                              s.close_route_after_saving),
            OptionRow::toggle(
                text("over", "Prevent overloading of transporters during route editing"),
                s.prevent_overload),
            OptionRow::toggle(text("save", "Warn if route edits are not saved"),
                              s.warn_unsaved_route),
            OptionRow::toggle(
                text("tran", "Include all transporter types in route panel menus, even types "
                             "unavailable at that market"),
                s.list_all_transporters),
        };
        break;
    case Section::Audio:
        rows = {
            OptionRow::stepper(text("svol", "Sound Volume"), s.sound_volume, 0,
                               core::UserSettings::kMaxVolume, core::UserSettings::kVolumeStep),
            OptionRow::stepper(text("mvol", "Music Volume"), s.music_volume, 0,
                               core::UserSettings::kMaxVolume, core::UserSettings::kVolumeStep),
        };
        break;
    case Section::Controls:
        rows = {OptionRow::stepper(text("scro", "Scroll Speed"), s.scroll_speed,
                                   core::UserSettings::kMinScrollSpeed,
                                   core::UserSettings::kMaxScrollSpeed,
                                   core::UserSettings::kScrollStep)};
        break;
    case Section::None:
        break;
    }
    list_.set_rows(std::move(rows), kContent, *fonts_);
}

void OptionsMenu::back() {
    if (section_ == Section::None)
        open_ = false;
    else
        show(Section::None);
}

Rect OptionsMenu::button_rect(int button) const {
    if (button <= kBack) {
        // Back stands apart from the sections.
        const int place = button == kBack ? button + 1 : button;
        return shifted(kColumn, 0, place * kColumnStep);
    }
    if (button == kReset) return kResetButton;
    if (button == kCancelCapture) return kCancelButton;
    const int slot = button - kFirstSlot;
    return {kSlotX + slot % KeyBindings::kSlots * kSlotW,
            kKeysY + slot / KeyBindings::kSlots * kKeyRow, kSlotW - 6, kKeyRow - 3};
}

bool OptionsMenu::button_shown(int button) const {
    if (button <= kBack) return true;
    if (section_ != Section::Controls) return false;
    return button != kCancelCapture || capturing_ != kNone;
}

int OptionsMenu::hit(int x, int y) const {
    const int count = kFirstSlot + input::kActionCount * KeyBindings::kSlots;
    for (int i = 0; i < count; ++i)
        if (button_shown(i) && button_rect(i).contains(x, y)) return i;
    return kNone;
}

void OptionsMenu::changed() {
    if (on_changed_) on_changed_();
}

void OptionsMenu::activate(int button) {
    hint_.clear();
    switch (button) {
    case kInterface:
    case kAudio:
    case kControls: {
        // The open section's button closes it again.
        const Section chosen = section_of(button);
        show(section_ == chosen ? Section::None : chosen);
        break;
    }
    case kBack: open_ = false; break;
    case kReset:
        capturing_ = kNone;
        confirmed_ = [this] {
            keys_->reset();
            changed();
        };
        confirm_.open("Reset Keys", "Put every key back to its default?");
        break;
    case kCancelCapture: capturing_ = kNone; break;
    default: capturing_ = button; break;
    }
}

void OptionsMenu::assign(Action action, int slot, const KeyChord& chord) {
    keys_->set(action, slot, chord);
    changed();
}

void OptionsMenu::capture(const SDL_KeyboardEvent& event) {
    const int index = capturing_ - kFirstSlot;
    const Action action = static_cast<Action>(index / KeyBindings::kSlots);
    const int slot = index % KeyBindings::kSlots;

    switch (event.keysym.sym) {
    // A modifier is waited past, for the key it goes with.
    case SDLK_LSHIFT: case SDLK_RSHIFT: case SDLK_LCTRL: case SDLK_RCTRL:
    case SDLK_LALT: case SDLK_RALT: case SDLK_LGUI: case SDLK_RGUI:
        return;
    default:
        break;
    }
    if (event.keysym.scancode == SDL_SCANCODE_GRAVE) {
        hint_ = "That key is kept for the developer window.";
        return;
    }
    const KeyChord chord{event.keysym.sym, KeyBindings::mod_groups(event.keysym.mod)};
    if (chord.key == SDLK_UNKNOWN || KeyChord{SDL_GetKeyFromName(SDL_GetKeyName(chord.key))}.key !=
                                         chord.key) {
        hint_ = "That key cannot be used.";  // it could not be saved by name
        return;
    }
    capturing_ = kNone;
    hint_.clear();

    const std::optional<KeyBindings::Place> used = keys_->holder(chord);
    // Moving a key between one action's own slots takes nothing from anyone.
    if (!used || used->action == action) {
        assign(action, slot, chord);
        return;
    }
    confirmed_ = [this, action, slot, chord] { assign(action, slot, chord); };
    confirm_.open("Key In Use", KeyBindings::describe(chord) + " is used for \"" +
                                    KeyBindings::label(used->action) + "\". Use it for \"" +
                                    KeyBindings::label(action) + "\" instead?");
}

void OptionsMenu::handle_event(const SDL_Event& event) {
    if (confirm_.is_open()) {
        const ConfirmDialog::Choice choice = confirm_.handle_event(event);
        if (choice == ConfirmDialog::Choice::None) return;
        const auto action = std::exchange(confirmed_, {});
        if (choice == ConfirmDialog::Choice::Okay && action) action();
        return;
    }
    if (event.type == SDL_KEYDOWN) {
        if (event.key.repeat) return;
        if (capturing_ != kNone)
            capture(event.key);
        else if (keys_->action(event.key) == Action::Back)
            back();
        return;
    }
    if (event.type == SDL_MOUSEMOTION) hovered_ = hit(event.motion.x, event.motion.y);
    // The right button empties a key slot.
    if (event.type == SDL_MOUSEBUTTONUP && event.button.button == SDL_BUTTON_RIGHT) {
        const int button = hit(event.button.x, event.button.y);
        if (button >= kFirstSlot) {
            const int index = button - kFirstSlot;
            capturing_ = kNone;
            assign(static_cast<Action>(index / KeyBindings::kSlots), index % KeyBindings::kSlots,
                   {});
        }
        return;
    }
    const int clicked =
        press_.handle_event(event, *audio_, [this](int x, int y) { return hit(x, y); });
    if (clicked != kNone) {
        activate(clicked);
        return;
    }
    if (list_.handle_event(event, *audio_)) {
        if (section_ == Section::Interface) {
            settings_->ui_scale =
                core::UserSettings::kUiScales[static_cast<std::size_t>(ui_scale_choice_)];
            // Left as it is unless changed, so that a stored Classic is kept.
            const bool none = settings_->default_opponent ==
                              static_cast<int>(core::Opponent::None);
            if (none != (opponent_choice_ == 0))
                settings_->default_opponent = static_cast<int>(
                    opponent_choice_ == 0 ? core::Opponent::None : core::Opponent::Modern);
        }
        changed();
    }
}

void OptionsMenu::update(float dt) {
    if (list_.update(dt, *audio_)) changed();
}

void OptionsMenu::render() {
    render::BitmapFont* large = fonts_->get("seri", 24);
    const char* title = nullptr;  // of the open section
    for (int i = kInterface; i <= kBack; ++i) {
        const bool chosen = section_ != Section::None && section_of(i) == section_;
        if (chosen) title = title_of(i);
        draw_text_button(renderer_, large, title_of(i), button_rect(i), TextAlign::Left,
                         chosen || hovered_ == i, press_.held(i));
    }

    if (title) {
        draw_stone_panel(renderer_, stone_, kPanel);
        draw_line(renderer_, large, title, kTitle, kGold, true, 2);
        list_.render(renderer_, *fonts_);
        if (section_ == Section::Controls) render_keys();
    }
    confirm_.render(renderer_, *fonts_);
}

void OptionsMenu::render_keys() {
    render::BitmapFont* font = fonts_->get("seri", 12);
    if (!font) return;

    draw_line(renderer_, fonts_->get("seri", 14), "Keys", {kContent.x, kHeaderY, 200, 22}, kGold,
              false, 1);
    for (int slot = 0; slot < KeyBindings::kSlots; ++slot)
        draw_line(renderer_, font, slot == 0 ? "Key" : "Other key",
                  {kSlotX + slot * kSlotW, kHeaderY, kSlotW - 6, 22}, kGold, true, 1);

    for (int a = 0; a < input::kActionCount; ++a) {
        const Action action = static_cast<Action>(a);
        draw_line(renderer_, font, KeyBindings::label(action),
                  {kContent.x, kKeysY + a * kKeyRow, kSlotX - kContent.x, kKeyRow - 3}, kTan,
                  false, 1);
        for (int slot = 0; slot < KeyBindings::kSlots; ++slot) {
            const int button = kFirstSlot + a * KeyBindings::kSlots + slot;
            const Rect box = button_rect(button);
            const bool lit = hovered_ == button || capturing_ == button;
            draw_well(renderer_, box, lit ? kMenuGold : kBoxEdge);
            const std::string name = capturing_ == button
                                         ? "Press a key"
                                         : KeyBindings::describe(keys_->chord(action, slot));
            draw_line(renderer_, font, name, box, lit ? kWhite : kTan, true, 1);
        }
    }

    const std::string hint =
        !hint_.empty() ? hint_
        : capturing_ != kNone ? "Press the key to use, with Shift, Ctrl or Alt if wanted."
                              : "Left click to set binding; Right click to clear.";
    draw_line(renderer_, font, hint, {kContent.x, kHintY, kContent.w, 18},
              hint_.empty() ? kGrey : kWhite, true, 1);

    render::BitmapFont* large = fonts_->get("seri", 14);
    draw_text_button(renderer_, large, "Reset to Defaults", kResetButton, TextAlign::Left,
                     hovered_ == kReset, press_.held(kReset));
    if (capturing_ != kNone)
        draw_text_button(renderer_, large, "Cancel", kCancelButton, TextAlign::Centre,
                         hovered_ == kCancelCapture, press_.held(kCancelCapture));
}

}  // namespace opente::ui
