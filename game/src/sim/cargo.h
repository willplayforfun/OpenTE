#pragma once

// The goods a merchant carries. No SDL.

#include <deque>
#include <map>
#include <string>

namespace opente::sim {

/// Units by good, each remembering the region it was made in (index in the
/// world). The units of a good are sold and lost latest first.
class Cargo {
public:
    /// The regions of each good's units, latest taken on last. No list is empty.
    using Units = std::map<std::string, std::deque<int>>;

    /// Takes on a unit made in region `origin`.
    void add(const std::string& good, int origin) { units_[good].push_back(origin); }

    /// Takes off the latest unit of a good and says where it was made. Nothing
    /// happens, and -1 is returned, if none is carried.
    int take(const std::string& good) {
        const auto found = units_.find(good);
        if (found == units_.end()) return -1;
        const int origin = found->second.back();
        found->second.pop_back();
        if (found->second.empty()) units_.erase(found);
        return origin;
    }

    void clear() { units_.clear(); }
    bool empty() const { return units_.empty(); }

    int count(const std::string& good) const {
        const auto found = units_.find(good);
        return found == units_.end() ? 0 : static_cast<int>(found->second.size());
    }

    /// How many units are carried of each good.
    std::map<std::string, int> counts() const {
        std::map<std::string, int> counts;
        for (const auto& [good, origins] : units_)
            counts.emplace(good, static_cast<int>(origins.size()));
        return counts;
    }

    int total() const {
        int total = 0;
        for (const auto& [good, origins] : units_) total += static_cast<int>(origins.size());
        return total;
    }

    const Units& units() const { return units_; }

private:
    Units units_;
};

}  // namespace opente::sim
