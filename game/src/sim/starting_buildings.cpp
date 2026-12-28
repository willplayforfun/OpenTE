#include "sim/starting_buildings.h"

#include <algorithm>
#include <map>
#include <optional>
#include <utility>

#include "sim/construction.h"
#include "world/placement.h"

namespace opente::sim {

namespace {

/// How many places round a blocked site are tried before giving up.
constexpr int kNearbyTries = 1000;

const data::Building* type_of(const data::DataRegistry& registry, const world::BuildingSite& site) {
    const auto it = registry.buildings().find(site.culture + "." + site.spec);
    return it == registry.buildings().end() ? nullptr : &it->second;
}

int quota_of(const std::vector<int>& quotas, int group) {
    return group >= 0 && group < static_cast<int>(quotas.size()) ? quotas[group] : 0;
}

/// Dwellings and headquarters need no technology.
bool allowed(const data::DataRegistry& registry, const std::set<std::string>& technologies,
             const std::string& spec) {
    if (spec == "dwel" || spec == "head") return true;
    return std::any_of(technologies.begin(), technologies.end(), [&](const std::string& id) {
        const std::vector<std::string>& unlocked = registry.technology(id).unlocks.buildings;
        return std::find(unlocked.begin(), unlocked.end(), spec) != unlocked.end();
    });
}

int random_below(std::mt19937& random, int bound) {
    return std::uniform_int_distribution<int>(0, bound - 1)(random);
}

void erect(world::Region& region, const data::DataRegistry& registry,
           const data::Building& type, const world::BuildingSite& site, int x, int y) {
    world::PlacedBuilding placed = world::make_placed(site.culture + "." + site.spec, type, x, y);
    placed.rotation = site.rotation;
    put_up(region, registry, type, std::move(placed));
}

/// The first clear spot on the squares round `(x, y)`, smallest first, each
/// walked clockwise from its top-left corner.
std::optional<std::pair<int, int>> nearest_clear(const world::Region& region,
                                                 const data::Building& type, int x, int y) {
    int tries = 0;
    for (int r = 1; tries < kNearbyTries; ++r) {
        for (int side = 0; side < 4; ++side) {
            for (int k = 0; k < 2 * r && tries < kNearbyTries; ++k, ++tries) {
                const int dx = side == 0 ? k - r : side == 1 ? r : side == 2 ? r - k : -r;
                const int dy = side == 0 ? -r : side == 1 ? k - r : side == 2 ? r : r - k;
                if (world::site_clear(region, type, x + dx, y + dy)) return {{x + dx, y + dy}};
            }
        }
    }
    return std::nullopt;
}

}  // namespace

void populate(world::Region& region, const data::DataRegistry& registry,
              const std::vector<int>& quotas, const std::set<std::string>& technologies,
              std::mt19937& random) {
    std::vector<world::BuildingSite> waiting;
    std::map<int, std::vector<world::BuildingSite>> groups;
    for (const world::BuildingSite& site : region.sites()) {
        const data::Building* type = type_of(registry, site);
        if (!type) continue;
        if (allowed(registry, technologies, site.spec))
            groups[site.group].push_back(site);
        else if (type->type != "mark")  // markets are only ever built by families
            waiting.push_back(site);
    }

    for (const auto& [group, sites] : groups) {
        const int count = static_cast<int>(sites.size());
        std::vector<bool> keep(sites.size(), true);
        for (int excess = count - quota_of(quotas, group); excess > 0; --excess) {
            // Drop one at random, or the next one still kept.
            int i = random_below(random, count);
            while (!keep[i]) i = (i + 1) % count;
            keep[i] = false;
        }
        for (int i = 0; i < count; ++i) {
            if (!keep[i]) continue;
            const world::BuildingSite& site = sites[i];
            // The map's own places are trusted: nothing is checked.
            erect(region, registry, *type_of(registry, site), site, static_cast<int>(site.x),
                  static_cast<int>(site.y));
        }
    }
    region.set_sites(std::move(waiting));
}

void unlock_sites(world::Region& region, const data::DataRegistry& registry,
                  const std::vector<int>& quotas, const std::vector<std::string>& buildings,
                  std::mt19937& random) {
    const std::vector<world::BuildingSite>& sites = region.sites();
    std::map<int, std::vector<std::size_t>> groups;  // indices into `sites`
    for (std::size_t i = 0; i < sites.size(); ++i)
        if (std::find(buildings.begin(), buildings.end(), sites[i].spec) != buildings.end())
            groups[sites[i].group].push_back(i);

    std::vector<bool> used(sites.size(), false);
    for (auto& [group, candidates] : groups) {
        int wanted = std::min(quota_of(quotas, group), static_cast<int>(candidates.size()));
        std::vector<std::size_t> blocked;
        while (wanted > 0 && !candidates.empty()) {
            const int pick = random_below(random, static_cast<int>(candidates.size()));
            const std::size_t i = candidates[pick];
            candidates.erase(candidates.begin() + pick);
            const data::Building& type = *type_of(registry, sites[i]);
            const int x = static_cast<int>(sites[i].x), y = static_cast<int>(sites[i].y);
            if (!world::site_clear(region, type, x, y)) {
                blocked.push_back(i);
                continue;
            }
            erect(region, registry, type, sites[i], x, y);
            used[i] = true;
            --wanted;
        }
        for (; wanted > 0 && !blocked.empty(); --wanted) {
            const std::size_t i = blocked.back();
            blocked.pop_back();
            const data::Building& type = *type_of(registry, sites[i]);
            const auto spot = nearest_clear(region, type, static_cast<int>(sites[i].x),
                                            static_cast<int>(sites[i].y));
            if (spot) erect(region, registry, type, sites[i], spot->first, spot->second);
            used[i] = true;  // lost if there was no room anywhere near
        }
    }

    std::vector<world::BuildingSite> waiting;
    for (std::size_t i = 0; i < sites.size(); ++i)
        if (!used[i]) waiting.push_back(sites[i]);
    region.set_sites(std::move(waiting));
}

}  // namespace opente::sim
