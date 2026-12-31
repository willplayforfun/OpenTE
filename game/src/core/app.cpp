#include "core/app.h"

#include <SDL_image.h>
#include <imgui.h>
#include <imgui_impl_sdl2.h>
#include <imgui_impl_sdlrenderer2.h>

#include <cmath>
#include <string>

#include "ai/controllers.h"
#include "core/paths.h"
#include "gameplay/gameplay_scene.h"
#include "ui/high_score_scene.h"
#include "ui/main_menu_scene.h"
#include "ui/new_game_scene.h"
#include "ui/save_scene.h"
#include "ui/scaling.h"

namespace opente::core {

namespace {
constexpr const char* kWindowTitle = "OpenTE";
constexpr const char* kAutosaveName = "Autosave";
constexpr float kAutosaveSeconds = 300.0f;  // of running play

/// Where this player's saves and settings are.
std::filesystem::path player_folder() {
    char* pref = SDL_GetPrefPath("OpenTE", "OpenTE");
    if (!pref) return {};  // beside where the game was run
    const std::string base = pref;
    SDL_free(pref);
    return std::filesystem::path(std::u8string(base.begin(), base.end()));
}

/// Tells the player why the game cannot start.
void show_startup_error(SDL_Window* window, const std::string& message) {
    SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", message.c_str());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kWindowTitle, message.c_str(), window);
}

/// Sizes the developer windows' font and spacing for a UI scale. The font is
/// rebuilt at the new size rather than stretched, so it stays sharp. Must not be
/// called between ImGui's NewFrame and Render.
void scale_dev_ui(float scale) {
    ImFontConfig font;
    font.SizePixels  = std::round(13.0f * scale);  // the built-in font is 13px
    font.OversampleH = 1;
    font.OversampleV = 1;
    font.PixelSnapH  = true;

    ImGui_ImplSDLRenderer2_DestroyFontsTexture();  // remade by the next frame
    ImGui::GetIO().Fonts->Clear();
    ImGui::GetIO().Fonts->AddFontDefault(&font);

    ImGuiStyle style;
    ImGui::StyleColorsDark(&style);
    style.ScaleAllSizes(scale);
    ImGui::GetStyle() = style;
}
}  // namespace

App::App() = default;

bool App::init(const std::filesystem::path& executable_path) {
    // Draw at the display's own resolution. Otherwise Windows stretches the
    // picture on a scaled display, blurring it and misplacing the pointer by a
    // pixel at the edges. Must come before SDL starts.
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "SDL_Init failed: %s", SDL_GetError());
        return false;
    }

    if ((IMG_Init(IMG_INIT_PNG) & IMG_INIT_PNG) == 0) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "IMG_Init failed: %s", IMG_GetError());
        return false;
    }

    window_ = SDL_CreateWindow(kWindowTitle,
                               SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               ui::kBaseW, ui::kBaseH,
                               SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (!window_) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "SDL_CreateWindow failed: %s", SDL_GetError());
        return false;
    }

    // The UI art cannot shrink below the size it was drawn for.
    SDL_SetWindowMinimumSize(window_, ui::kBaseW, ui::kBaseH);

    renderer_ = SDL_CreateRenderer(window_, -1,
                                   SDL_RENDERER_ACCELERATED |
                                   SDL_RENDERER_PRESENTVSYNC);
    if (!renderer_) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "SDL_CreateRenderer failed: %s", SDL_GetError());
        return false;
    }

    const std::optional<std::filesystem::path> game_data_dir =
        find_game_data_dir(executable_path);
    if (!game_data_dir) {
        show_startup_error(window_, "There is no game_data folder next to the game.\n\n"
                                    "Run the extractor first.");
        return false;
    }

    try {
        registry_ = data::DataRegistry::load(*game_data_dir);
    } catch (const std::exception& e) {
        show_startup_error(window_, "The game data in " + game_data_dir->string() +
                                        " could not be loaded.\n\n" + e.what());
        return false;
    }

    try {
        ai_config_ = ai::load_config(std::filesystem::absolute(executable_path).parent_path() /
                                     "data" / "ai.json");
    } catch (const std::exception& e) {
        show_startup_error(window_, std::string("The computer families' settings could not be "
                                                "loaded.\n\n") +
                                        e.what());
        return false;
    }

    audio_.init(*registry_);
    save_store_ = std::make_unique<FolderSaveStore>(player_folder() / "saves");
    saves_.emplace(*save_store_);
    // An online service, when there is one to hook up to, is chosen here.
    high_scores_ = std::make_unique<LocalHighScores>(player_folder() / "scores.json",
                                                     registry_->shipped_scores());
    settings_file_ = player_folder() / "settings.json";
    settings_ = read_settings(settings_file_);
    keys_.from_json(settings_.keys);
    apply_settings();

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui_ImplSDL2_InitForSDLRenderer(window_, renderer_);
    ImGui_ImplSDLRenderer2_Init(renderer_);

    show_main_menu();

    return true;
}

int App::run() {
    running_ = true;
    // The fine counter: whole milliseconds would make frames of one length seem
    // to differ, and anything moving at a steady speed would stutter.
    const double count_length = 1.0 / static_cast<double>(SDL_GetPerformanceFrequency());
    Uint64 last_count = SDL_GetPerformanceCounter();
    SDL_Event event;

    while (running_) {
        while (SDL_PollEvent(&event) != 0) {
            ImGui_ImplSDL2_ProcessEvent(&event);

            if (event.type == SDL_QUIT) {
                running_ = false;
                break;
            }

            scene_manager_.handle_event(event);
        }

        if (scene_manager_.wants_quit())
            running_ = false;

        change_scene();

        const Uint64 now = SDL_GetPerformanceCounter();
        const float  dt  = static_cast<float>((now - last_count) * count_length);
        last_count = now;

        scene_manager_.update(dt);
        autosave(dt);
        render();
    }
    return 0;
}

void App::change_scene() {
    if (main_menu_) {
        if (main_menu_->wants_new_game()) show_new_game();
        else if (main_menu_->wants_resume()) show_game();
        else if (main_menu_->wants_load()) show_saves(false);
        else if (main_menu_->wants_save()) show_saves(true);
        else if (main_menu_->wants_high_scores()) show_high_scores(false);
    } else if (high_score_scene_) {
        if (high_score_scene_->wants_continue()) {
            session_->resume();  // the end of the episode paused it
            show_game();
        } else if (high_score_scene_->wants_main_menu()) {
            show_main_menu();
        }
    } else if (save_scene_) {
        if (save_scene_->wants_close()) {
            show_main_menu();
        } else if (const auto name = save_scene_->take_save()) {
            if (save_game(*name))
                show_main_menu();
            else
                save_scene_->report_failure("Save Failed", "The game could not be saved.");
        } else if (const auto key = save_scene_->take_load()) {
            load_game(*key);
        }
    } else if (new_game_) {
        if (new_game_->wants_cancel()) {
            show_main_menu();
        } else if (const auto settings = new_game_->chosen()) {
            begin_game(*settings);
        }
    } else if (gameplay_scene_) {
        const std::string dev_episode = gameplay_scene_->take_dev_episode();
        if (gameplay_scene_->take_quick_save()) quick_save();
        if (!dev_episode.empty()) {
            begin_game({dev_episode});
        } else if (session_->take_game_over()) {
            gameplay_scene_->suspend();
            show_high_scores(true);
        } else if (gameplay_scene_->wants_main_menu()) {
            gameplay_scene_->suspend();
            show_main_menu();
        }
    }
}

// The menu screens set a logical size and clear it when destroyed, so the old
// one goes before the new one is made.

void App::show_high_scores(bool game_over) {
    std::optional<ui::HighScoreScene::Result> result;
    if (game_over) {
        const int family = session_->human().number;
        result = ui::HighScoreScene::Result{session_->episode_id(), family,
                                            session_->score_of(family).total()};
    }
    scene_manager_.set_scene(nullptr);
    main_menu_.reset();
    high_score_scene_ = std::make_unique<ui::HighScoreScene>(
        renderer_, *registry_, audio_, keys_, *high_scores_, std::move(result));
    audio_.play_menu_music();
    scene_manager_.set_scene(high_score_scene_.get());
}

void App::show_main_menu() {
    scene_manager_.set_scene(nullptr);
    high_score_scene_.reset();
    new_game_.reset();
    save_scene_.reset();
    main_menu_.reset();
    main_menu_ = std::make_unique<ui::MainMenuScene>(
        renderer_, *registry_, audio_, keys_, settings_.user,
        [this] {
            apply_settings();
            store_settings();
        },
        session_ != nullptr);
    audio_.play_menu_music();
    scene_manager_.set_scene(main_menu_.get());
}

void App::show_new_game() {
    scene_manager_.set_scene(nullptr);
    main_menu_.reset();
    // Any game in progress was abandoned by the confirmation, so it ends here.
    gameplay_scene_.reset();  // it refers to the session
    session_.reset();
    new_game_ = std::make_unique<ui::NewGameScene>(renderer_, *registry_, audio_, keys_,
                                                   settings_.new_game, settings_.user,
                                                   [this] { store_settings(); });
    audio_.play_menu_music();
    scene_manager_.set_scene(new_game_.get());
}

void App::begin_game(const sim::NewGameSettings& settings) {
    auto session = sim::GameSession::start(*registry_, settings);
    if (!session) {
        show_main_menu();
        return;
    }
    play(std::move(session));
}

void App::play(std::unique_ptr<sim::GameSession> session) {
    scene_manager_.set_scene(nullptr);
    gameplay_scene_.reset();  // the dev GUI and loading replace a running game
    session_ = std::move(session);
    session_->attach_controllers(ai::controller_factory(ai_config_));
    main_menu_.reset();
    new_game_.reset();
    save_scene_.reset();
    autosave_clock_ = 0.0f;
    audio_.stop_menu_music();
    apply_settings();
    gameplay_scene_ = std::make_unique<gameplay::GameplayScene>(
        window_, renderer_, *registry_, audio_, keys_, settings_.user, *session_);
    scene_manager_.set_scene(gameplay_scene_.get());
}

void App::apply_settings() {
    const UserSettings& user = settings_.user;
    audio_.set_volumes(user.sound_volume, user.music_volume);
    ui::g_ui_scale = user.ui_scale;
    const bool fullscreen = (SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN) != 0;
    if (fullscreen != user.fullscreen)
        SDL_SetWindowFullscreen(window_, user.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    // Holds only while the window has the input, so switching away frees it.
    SDL_SetWindowMouseGrab(window_, user.lock_cursor ? SDL_TRUE : SDL_FALSE);
}

void App::store_settings() {
    settings_.keys = keys_.to_json();
    if (!write_settings(settings_, settings_file_))
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "The settings could not be saved.");
}

void App::show_saves(bool saving) {
    scene_manager_.set_scene(nullptr);
    main_menu_.reset();
    save_scene_ = std::make_unique<ui::SaveScene>(
        renderer_, *registry_, audio_, keys_, *saves_,
        saving ? ui::SaveScene::Mode::Save : ui::SaveScene::Mode::Load);
    scene_manager_.set_scene(save_scene_.get());
}

bool App::save_game(const std::string& name) {
    if (!session_ || !gameplay_scene_) return false;
    try {
        saves_->save(name, *session_, gameplay_scene_->view_state());
        return true;
    } catch (const std::exception& e) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Saving failed: %s", e.what());
        return false;
    }
}

void App::load_game(const std::string& key) {
    try {
        const sim::SaveDocument document = saves_->load(key);
        auto session = sim::read_state(*registry_, document.state);
        play(std::move(session));  // the save screen is gone from here on
        gameplay_scene_->restore_view(document.view);
    } catch (const sim::SaveError& e) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Loading failed: %s", e.what());
        if (save_scene_)
            save_scene_->report_failure(
                "Load Failed", registry_->text("uist.misc.corr", "CORRUPTED SAVE FILE"));
    }
}

void App::quick_save() {
    const bool saved = save_game(registry_->text("uist.misc.quic", "Quick Save"));
    gameplay_scene_->announce(saved ? registry_->text("uist.misc.saco", "Game Saved")
                                    : std::string("The game could not be saved."),
                              !saved);
}

void App::autosave(float dt) {
    const bool playing = gameplay_scene_ && scene_manager_.current() == gameplay_scene_.get();
    if (!playing || session_->paused()) return;
    autosave_clock_ += dt;
    if (autosave_clock_ < kAutosaveSeconds || !gameplay_scene_->can_save()) return;
    autosave_clock_ = 0.0f;
    if (!save_game(kAutosaveName))
        gameplay_scene_->announce("The game could not be saved.", true);
}

void App::show_game() {
    scene_manager_.set_scene(nullptr);
    high_score_scene_.reset();
    main_menu_.reset();
    audio_.stop_menu_music();
    scene_manager_.set_scene(gameplay_scene_.get());
}

void App::render() {
    int window_w = 0, window_h = 0;
    SDL_GetWindowSize(window_, &window_w, &window_h);
    const float scale = ui::fitted_ui_scale(window_w, window_h);
    if (scale != dev_ui_scale_) {
        dev_ui_scale_ = scale;
        scale_dev_ui(scale);
    }

    ImGui_ImplSDLRenderer2_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();

    scene_manager_.render();

    ImGui::Render();
    ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData());
    SDL_RenderPresent(renderer_);
}

App::~App() {
    // Destroy the scenes (and their SDL textures/fonts) before tearing down SDL.
    scene_manager_.set_scene(nullptr);
    new_game_.reset();
    main_menu_.reset();
    save_scene_.reset();
    high_score_scene_.reset();
    gameplay_scene_.reset();

    if (ImGui::GetCurrentContext()) {  // not there if `init` failed
        ImGui_ImplSDLRenderer2_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext();
    }

    if (renderer_) SDL_DestroyRenderer(renderer_);
    if (window_)   SDL_DestroyWindow(window_);
    audio_.shutdown();
    IMG_Quit();
    SDL_Quit();
}

}  // namespace opente::core
