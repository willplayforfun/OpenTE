#include "audio/audio_system.h"

#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <nlohmann/json.hpp>

namespace opente::audio {

namespace {

// Mixer settings.
constexpr int kFrequency = 22050;
constexpr int kBufferSamples = 1024;
constexpr int kSoundChannels = 6;  // interface sounds
constexpr int kEventChannels = 12;  // sounds on the map
constexpr int kInterfaceGroup = 1;
constexpr int kEventGroup = 2;
constexpr int kHearingRange = 20;  // tiles
// The volume setting that would be the mixer's loudest. The player's settings
// stop at 100, short of it.
constexpr int kFullVolumeSetting = 127;

constexpr int mixer_volume(int setting) { return setting * MIX_MAX_VOLUME / kFullVolumeSetting; }

/// Whether a region's music repeats.
constexpr bool kLoopRegionMusic = false;

constexpr const char* kMenuMusic = "musi.menu";
constexpr const char* kVictoryMusic = "";  // not yet identified

/// The scripts, and the activity from which each one is used.
struct Track {
    const char* name;
    float activity;
};
constexpr Track kTracks[] = {
    {"biz1", 0.0f}, {"biz2", 0.5f}, {"biz3", 1.0f}, {"biz4", 1.5f}, {"biz5", 2.0f}};

/// `value` moved by a random amount of up to `range` either way.
int jitter(int value, int range, int max) {
    if (range > 0) value += std::rand() % (2 * range) - range;
    return std::clamp(value, 0, max);
}

}  // namespace

void AudioSystem::init(const data::DataRegistry& registry) {
    registry_ = &registry;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0 ||
        Mix_OpenAudio(kFrequency, AUDIO_S16SYS, 2, kBufferSamples) != 0) {
        SDL_LogWarn(SDL_LOG_CATEGORY_AUDIO, "no audio: %s", SDL_GetError());
        return;
    }
    open_ = true;
    Mix_AllocateChannels(kSoundChannels + kEventChannels);
    Mix_GroupChannels(0, kSoundChannels - 1, kInterfaceGroup);
    Mix_GroupChannels(kSoundChannels, kSoundChannels + kEventChannels - 1, kEventGroup);
    sources_.assign(kEventChannels, {});
    set_volumes(sound_volume_, music_volume_);

    for (const data::AudioEntry& entry : registry.manifest().audio) {
        const std::string path = (registry.game_data_dir() / entry.file).string();
        if (entry.kind == "music") {
            music_files_[entry.id] = path;
        } else if (Mix_Chunk* chunk = Mix_LoadWAV(path.c_str())) {
            sounds_[entry.id] = chunk;
        } else {
            SDL_LogWarn(SDL_LOG_CATEGORY_AUDIO, "cannot load %s: %s", path.c_str(), Mix_GetError());
        }
    }
    SDL_Log("audio: %d sounds, %d music tracks", static_cast<int>(sounds_.size()),
            static_cast<int>(music_files_.size()));
    load_ambient_tracks();
}

void AudioSystem::shutdown() {
    if (!open_) return;
    stop_music();
    Mix_HaltChannel(-1);
    for (const auto& [id, chunk] : sounds_) Mix_FreeChunk(chunk);
    sounds_.clear();
    Mix_CloseAudio();
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    open_ = false;
}

void AudioSystem::load_ambient_tracks() {
    std::ifstream file(registry_->game_data_dir() / "tables" / "ambient_tracks.json");
    const nlohmann::json table = nlohmann::json::parse(file, nullptr, false);
    if (table.is_discarded()) return;
    for (const Track& track : kTracks) {
        std::vector<Step>& steps = tracks_.emplace_back();
        for (const nlohmann::json& s : table.value(track.name, nlohmann::json::array()))
            steps.push_back({s.value("sound", ""), s.value("variants", 1), s.value("volume", 0),
                             s.value("volume_range", 0), s.value("pan", 64),
                             s.value("pan_range", 0), s.value("time", 0)});
    }
}

void AudioSystem::play(Cue cue) {
    const auto it = sounds_.find(cue_clip(cue));
    if (it == sounds_.end()) return;
    const int channel = Mix_GroupAvailable(kInterfaceGroup);
    if (channel < 0) return;
    Mix_Volume(channel, mixer_volume(sound_volume_));
    Mix_PlayChannel(channel, it->second, 0);
}

void AudioSystem::set_volumes(int sound, int music) {
    sound_volume_ = sound;
    music_volume_ = music;
    if (!open_) return;
    // Map sounds still playing are set again by distance when the view moves.
    Mix_Volume(-1, mixer_volume(sound_volume_));
    Mix_VolumeMusic(mixer_volume(music_volume_));
}

void AudioSystem::set_listener(int region, float tile_x, float tile_y) {
    listening_ = true;
    listener_region_ = region;
    listener_u_ = tile_x - tile_y;  // across the screen
    listener_v_ = tile_x + tile_y;  // down the screen
    for (int i = 0; i < static_cast<int>(sources_.size()); ++i) {
        const int channel = kSoundChannels + i;
        if (open_ && Mix_Playing(channel) && !place(channel, sources_[i]))
            Mix_Volume(channel, 0);
    }
}

bool AudioSystem::place(int channel, const Source& source) {
    const float du = source.u - listener_u_;
    const float distance = std::max(std::abs(du), std::abs(source.v - listener_v_));
    if (distance > kHearingRange) return false;
    const int percent =
        static_cast<int>(source.volume * (kHearingRange - distance) / kHearingRange);
    if (percent <= 0) return false;
    Mix_Volume(channel, mixer_volume(sound_volume_) * percent / 100);
    const int pan = std::clamp(64 + static_cast<int>(du * 64 / kHearingRange), 0, 127);
    Mix_SetPanning(channel, static_cast<Uint8>(std::min(255, (127 - pan) * 255 / 63)),
                   static_cast<Uint8>(std::min(255, pan * 255 / 64)));
    return true;
}

void AudioSystem::play_at(const std::string& id, float u, float v, int volume) {
    const auto it = sounds_.find(id);
    if (!listening_ || it == sounds_.end()) return;
    const int channel = Mix_GroupAvailable(kEventGroup);
    if (channel < 0) return;
    Source& source = sources_[channel - kSoundChannels];
    source = {u, v, volume};
    if (place(channel, source)) Mix_PlayChannel(channel, it->second, 0);
}

void AudioSystem::map_event(Cue cue, int region, float tile_x, float tile_y, bool audible) {
    if (audible && region == listener_region_)
        play_at(cue_clip(cue), tile_x - tile_y, tile_x + tile_y, 100);
}

void AudioSystem::set_markets(const std::vector<Market>& markets) {
    std::vector<Ambience> next;
    for (const Market& market : markets) {
        int track = 0;
        for (int i = 0; i < static_cast<int>(tracks_.size()); ++i)
            if (kTracks[i].activity <= market.activity) track = i;
        if (tracks_.empty() || tracks_[track].empty()) continue;
        const auto playing =
            std::find_if(ambiences_.begin(), ambiences_.end(), [&](const Ambience& a) {
                return a.market.tile_x == market.tile_x && a.market.tile_y == market.tile_y;
            });
        if (playing != ambiences_.end() && playing->track == track) {
            next.push_back({market, track, playing->step, playing->wait});
            continue;
        }
        // A script starts anywhere in itself, so markets do not sound in step.
        const std::size_t step = static_cast<std::size_t>(std::rand()) % tracks_[track].size();
        next.push_back({market, track, step, step_wait(track, step)});
    }
    ambiences_ = std::move(next);
}

float AudioSystem::step_wait(int track, std::size_t step) const {
    const std::vector<Step>& steps = tracks_[track];
    const int since = step > 0 ? steps[step - 1].time : 0;
    return static_cast<float>(steps[step].time - since) / 1000.0f;
}

void AudioSystem::update(float dt) {
    for (Ambience& a : ambiences_) {
        a.wait -= dt;
        if (a.wait > 0) continue;
        play_step(a.market, tracks_[a.track][a.step]);
        a.step = (a.step + 1) % tracks_[a.track].size();
        a.wait = step_wait(a.track, a.step);
    }
}

void AudioSystem::play_step(const Market& market, const Step& step) {
    if (step.sound.empty()) return;
    std::string tag = step.sound;
    tag.back() = static_cast<char>(tag.back() + std::rand() % std::max(1, step.variants));
    // The script's pan moves the source across the screen.
    const int pan = jitter(step.pan, step.pan_range, 127);
    const float across = (pan / 64.0f - 1.0f) * market.spread * std::sqrt(8.0f);
    play_at("soun.busy." + tag, market.tile_x - market.tile_y + across,
            market.tile_x + market.tile_y, jitter(step.volume, step.volume_range, 100));
}

void AudioSystem::play_victory_music() {
    if (*kVictoryMusic) play_music(kVictoryMusic, false);
}

void AudioSystem::play_menu_music() {
    if (music_id_ == kMenuMusic && Mix_PlayingMusic()) return;
    play_music(kMenuMusic, true);
}

void AudioSystem::stop_menu_music() {
    if (music_id_ == kMenuMusic) stop_music();
}

void AudioSystem::play_region_music(const std::string& tag) {
    stop_menu_music();
    if (open_ && !Mix_PlayingMusic()) play_music("musi." + tag, kLoopRegionMusic);
}

void AudioSystem::play_music(const std::string& id, bool loop) {
    if (!open_) return;
    stop_music();
    const auto it = music_files_.find(id);
    if (it == music_files_.end()) return;
    music_ = Mix_LoadMUS(it->second.c_str());
    if (!music_ || Mix_PlayMusic(music_, loop ? -1 : 1) != 0) {
        SDL_LogWarn(SDL_LOG_CATEGORY_AUDIO, "cannot play %s: %s", id.c_str(), Mix_GetError());
        return;
    }
    music_id_ = id;
    SDL_Log("audio: playing %s%s", id.c_str(), loop ? " (looping)" : "");
}

void AudioSystem::stop_music() {
    if (!open_) return;
    Mix_HaltMusic();
    if (music_) Mix_FreeMusic(music_);
    music_ = nullptr;
    music_id_.clear();
}

}  // namespace opente::audio
