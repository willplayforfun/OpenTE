#include "sim/game_session.h"

#include <algorithm>
#include <exception>
#include <iostream>

#include "world/placement.h"

namespace opente::sim {

std::unique_ptr<GameSession> GameSession::start(const data::DataRegistry& registry,
                                                const NewGameSettings& settings) {
    const auto it = registry.episodes().find(settings.episode_id);
    if (it == registry.episodes().end()) return nullptr;
    const data::Episode& episode = it->second;
    if (settings.family < 0 ||
        settings.family >= static_cast<int>(episode.players.size()))
        return nullptr;

    std::unique_ptr<GameSession> session(new GameSession);
    session->episode_id_ = settings.episode_id;
    try {
        session->world_ = world::World::load_episode(registry, settings.episode_id);
    } catch (const std::exception& e) {
        std::cerr << "GameSession: failed to load episode '" << settings.episode_id
                  << "': " << e.what() << '\n';
        return nullptr;
    }
    session->find_home(settings.family);
    session->year_ = episode.start_year;
    session->ticks_per_year_ = std::max(episode.ticks_per_year, 1);

    // Each family's colour is its record's place, except that the chosen family
    // takes the chosen colour and whoever had it gets the chosen family's.
    const int own_colour = settings.family + 1;
    for (int i = 0; i < static_cast<int>(episode.players.size()); ++i) {
        const data::EpisodePlayer& record = episode.players[static_cast<std::size_t>(i)];
        const bool chosen = i == settings.family;
        if (!chosen && episode.no_ai) continue;
        int colour = i + 1;
        if (chosen) colour = settings.colour;
        else if (colour == settings.colour) colour = own_colour;
        if (chosen) session->human_ = session->players_.size();
        session->players_.push_back({record.family, record.region, colour, record.money, i + 1});
    }
    session->add_headquarters(registry);
    return session;
}

void GameSession::add_headquarters(const data::DataRegistry& registry) {
    for (int i = 0; i < world_.region_count(); ++i) {
        world::Region& reg = world_.region(i);
        const std::string id = reg.culture_set() + ".head";
        const auto it = registry.buildings().find(id);
        if (it == registry.buildings().end()) continue;
        for (const world::MapRegion& map_region : reg.regions()) {
            const world::Headquarters& hq = map_region.headquarters;
            // A map names each headquarters' family by `play` record, 0 for
            // none. Only those of families in the game are there.
            const int owner = map_region.starting_player;
            if (colour_of(owner) == 0) continue;
            world::PlacedBuilding placed = world::make_placed(
                id, it->second, static_cast<int>(hq.x), static_cast<int>(hq.y));
            placed.owner = owner;
            reg.add_building(std::move(placed));
        }
    }
}

Player* GameSession::find_player(int number) {
    for (Player& player : players_)
        if (player.number == number) return &player;
    return nullptr;
}

int GameSession::colour_of(int owner) const {
    for (const Player& player : players_)
        if (player.number == owner) return player.colour;
    return 0;
}

void GameSession::find_home(int family) {
    // A map's headquarters names its family by 1-based `play` record.
    for (int i = 0; i < world_.region_count(); ++i)
        for (const world::MapRegion& map_region : world_.region(i).regions())
            if (map_region.starting_player == family + 1) {
                home_ = {i, static_cast<int>(map_region.headquarters.x),
                         static_cast<int>(map_region.headquarters.y)};
                return;
            }
}

void GameSession::advance(double real_ms) {
    if (paused_) return;
    animation_ms_ += real_ms;
    pending_ms_ += real_ms * speed_ / kNormalSpeed;
    // At most two ticks a frame, so a long frame slows the game down.
    for (int i = 0; i < 2 && pending_ms_ >= kTickMs; ++i) {
        pending_ms_ -= kTickMs;
        step();
    }
    pending_ms_ = std::min(pending_ms_, kTickMs);
}

void GameSession::step() {
    ++tick_;
    if (tick_ % ticks_per_year_ == 0) ++year_;
    // Not yet here: game over after `endy` and the episode's yearly events.
}

void GameSession::set_speed(int code) {
    if (code == 0) {
        paused_ = !paused_;
        return;
    }
    speed_ = code;
    paused_ = false;
}

}  // namespace opente::sim
