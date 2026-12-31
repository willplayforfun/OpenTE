#pragma once

#include <SDL.h>

#include <filesystem>
#include <memory>
#include <optional>

#include "ai/config.h"
#include "audio/audio_system.h"
#include "core/high_scores.h"
#include "core/save_store.h"
#include "core/scene_manager.h"
#include "core/settings.h"
#include "data/registry.h"
#include "input/key_bindings.h"
#include "sim/game_session.h"

// Forward-declare to avoid pulling in the full headers here.
namespace opente::ui {
class HighScoreScene;
class MainMenuScene;
class NewGameScene;
class SaveScene;
}  // namespace opente::ui
namespace opente::gameplay { class GameplayScene; }

namespace opente::core {

/// Application shell: owns the SDL window/renderer, the shared DataRegistry,
/// the game in progress and the scenes. Runs the main loop and routes raw SDL
/// events.
///
/// The game (`session_`) and its view (`gameplay_scene_`) stay alive while the
/// main menu is up, so it can be resumed; nothing ticks meanwhile. The menu
/// screens are made when shown and destroyed on leaving.
class App {
public:
    App();
    bool init(const std::filesystem::path& executable_path);
    int  run();
    ~App();

private:
    void render();
    /// Acts on what the current scene asked for. Called between frames, so a
    /// scene is never destroyed while it is running.
    void change_scene();
    void show_main_menu();
    void show_new_game();
    void begin_game(const sim::NewGameSettings& settings);
    /// Puts a game on screen in place of any other.
    void play(std::unique_ptr<sim::GameSession> session);
    void show_game();
    /// The High Scores screen; `game_over` with the score of the game that has
    /// just ended its episode.
    void show_high_scores(bool game_over);

    // --- Settings ---

    /// Puts the player's settings into effect.
    void apply_settings();
    /// Keeps the settings and the keys for the next run.
    void store_settings();

    // --- Saved games ---

    void show_saves(bool saving);
    bool save_game(const std::string& name);
    void load_game(const std::string& key);
    void quick_save();
    /// Saves now and then while the game is running.
    void autosave(float dt);

    // SDL resources declared before scene_manager_ so they outlive it.
    SDL_Window*   window_   = nullptr;
    SDL_Renderer* renderer_ = nullptr;

    std::optional<data::DataRegistry> registry_;
    std::shared_ptr<const ai::Config> ai_config_;  // what computer families play by
    audio::AudioSystem audio_;  // the scenes refer to it
    input::KeyBindings keys_;   // and to these
    Settings settings_;
    std::filesystem::path settings_file_;
    std::unique_ptr<FolderSaveStore> save_store_;
    std::optional<SaveLibrary> saves_;  // on the store
    std::unique_ptr<HighScoreService> high_scores_;
    float autosave_clock_ = 0.0f;       // seconds of play since the last one

    // Declared after the SDL resources so scenes' textures are freed first.
    // The view refers to the session, so it is declared after it.
    std::unique_ptr<sim::GameSession>        session_;
    std::unique_ptr<gameplay::GameplayScene> gameplay_scene_;
    std::unique_ptr<ui::MainMenuScene>       main_menu_;
    std::unique_ptr<ui::NewGameScene>        new_game_;
    std::unique_ptr<ui::SaveScene>           save_scene_;
    std::unique_ptr<ui::HighScoreScene>      high_score_scene_;

    SceneManager scene_manager_;  // points at one of the scenes

    bool running_ = false;
    float dev_ui_scale_ = 0.0f;  // the UI scale the developer windows are sized for
};

}  // namespace opente::core
