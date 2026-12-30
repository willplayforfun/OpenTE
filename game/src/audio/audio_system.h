#pragma once

// Sound effects and music. See spec/audio.md.

#include <SDL_mixer.h>

#include <map>
#include <string>
#include <vector>

#include "audio/cues.h"
#include "data/registry.h"

namespace opente::audio {

/// A market that gives off background noise, on the region being watched.
struct Market {
    float tile_x = 0;
    float tile_y = 0;
    /// Trade compared with the average market, which is 1.
    float activity = 0;
    /// How far to either side of the market its sounds are scattered, in tiles.
    float spread = 0;
};

/// Without an audio device every call does nothing.
class AudioSystem {
public:
    AudioSystem() = default;
    ~AudioSystem() { shutdown(); }
    AudioSystem(const AudioSystem&) = delete;
    AudioSystem& operator=(const AudioSystem&) = delete;

    /// Opens the audio device and loads every sound. The registry must outlive
    /// this.
    void init(const data::DataRegistry& registry);
    void shutdown();

    /// How loud effects and music are, each 0 to 100.
    void set_volumes(int sound, int music);

    /// Plays an interface cue once. It is dropped if every channel is busy.
    void play(Cue cue);

    /// The two sounds of every button, tab and toggle: one when the left mouse
    /// button goes down on it, one when it is let go still inside it.
    void button_down() { play(Cue::ButtonDown); }
    void button_up() { play(Cue::ButtonUp); }

    /// Where map sounds are heard from: the tile at the middle of the terrain
    /// view of `region`. Sounds already playing follow it.
    void set_listener(int region, float tile_x, float tile_y);
    /// No terrain view is up, so nothing on the map is heard.
    void clear_listener() { listening_ = false; }

    /// Something happened on a tile of `region`. It is heard only if that region
    /// is being watched and it belongs to the player or to nobody (`audible`).
    void map_event(Cue cue, int region, float tile_x, float tile_y, bool audible);

    /// The markets whose noise can be heard, all on the listener's region. May
    /// be called every frame: a market carries on with its noise until it grows
    /// busy or quiet enough to change it.
    void set_markets(const std::vector<Market>& markets);
    /// Advances the market noise. Call once a frame while the game is running.
    void update(float dt);

    /// Loops the menu music, stopping anything else.
    void play_menu_music();
    void stop_menu_music();
    /// Plays a region's music (`tag` is its `music` field, e.g. "te03") unless
    /// other music than the menu's is still playing.
    void play_region_music(const std::string& tag);
    /// Plays the music of a won scenario. No track is assigned yet.
    void play_victory_music();

private:
    /// One entry of a market noise script.
    struct Step {
        std::string sound;  // first of `variants` clips numbered in its last letter
        int variants = 1;
        int volume = 0, volume_range = 0;
        int pan = 64, pan_range = 0;
        int time = 0;  // milliseconds from the script's start
    };
    struct Ambience {
        Market market;
        int track = 0;
        std::size_t step = 0;
        float wait = 0;  // seconds until the step plays
    };
    /// Where a sound on an event channel comes from, in screen-aligned tiles.
    struct Source {
        float u = 0, v = 0;
        int volume = 100;  // percent
    };

    void load_ambient_tracks();
    void play_at(const std::string& id, float u, float v, int volume);
    /// Sets a channel's volume and pan by distance; false if out of earshot.
    bool place(int channel, const Source& source);
    void play_step(const Market& market, const Step& step);
    float step_wait(int track, std::size_t step) const;

    void play_music(const std::string& id, bool loop);
    void stop_music();

    const data::DataRegistry* registry_ = nullptr;
    bool open_ = false;
    int sound_volume_ = 0;  // silent until `set_volumes`
    int music_volume_ = 0;
    std::map<std::string, Mix_Chunk*> sounds_;
    std::map<std::string, std::string> music_files_;
    Mix_Music* music_ = nullptr;
    std::string music_id_;

    bool listening_ = false;
    int listener_region_ = 0;
    float listener_u_ = 0, listener_v_ = 0;
    std::vector<Source> sources_;  // by event channel
    std::vector<std::vector<Step>> tracks_;  // quietest first
    std::vector<Ambience> ambiences_;
};

}  // namespace opente::audio
