#pragma once

// World: owns all map regions for the running episode.
// See spec/world-and-maps.md.

#include <optional>
#include <string>
#include <vector>

#include "data/registry.h"
#include "world/region.h"

namespace opente::world {

class World {
public:
    struct SignpostPlace {
        int region = 0;  // index in this world
        const SpecialPoint* point = nullptr;
    };

    /// Loads all map regions listed for `episode_id` in the registry.
    /// Throws `data::DataError` if the episode is unknown or any region map
    /// isn't found in the manifest.
    static World load_episode(const data::DataRegistry& registry,
                              const std::string& episode_id);

    int region_count() const { return static_cast<int>(regions_.size()); }
    const Region& region(int index) const { return regions_[index]; }
    Region& region(int index) { return regions_[index]; }
    const std::vector<Region>& regions() const { return regions_; }

    /// Where the signpost `id` stands, if any region has it.
    std::optional<SignpostPlace> find_signpost(const std::string& id) const;

private:
    std::vector<Region> regions_;
};

}  // namespace opente::world
