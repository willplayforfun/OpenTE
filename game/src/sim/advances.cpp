#include "sim/advances.h"

#include <algorithm>
#include <utility>

namespace opente::sim {

Advances::Advances(const data::DataRegistry& registry, const data::Episode& episode,
                   std::vector<int> families, int human)
    : registry_(&registry), ids_(episode.technologies), families_(std::move(families)),
      human_(human) {
    for (const std::string& id : ids_) states_[id];

    // What is due on the first day, with its prerequisites free and due too,
    // has happened before the game starts: free advances are held and paid ones
    // are on sale. One can be what another was waiting for.
    for (bool changed = true; changed;) {
        changed = false;
        for (const std::string& id : ids_) {
            State& state = states_[id];
            const data::Technology& technology = registry.technology(id);
            if (state.stage != Stage::Waiting || technology.available_at_tick > 0) continue;
            const bool ready = std::all_of(
                technology.prerequisites.begin(), technology.prerequisites.end(),
                [&](const std::string& p) {
                    const auto it = states_.find(p);
                    return it != states_.end() && it->second.stage == Stage::Open;
                });
            if (!ready) continue;
            if (technology.cost > 0) {
                state.stage = Stage::OnSale;
            } else {
                state.stage = Stage::Open;
                set_all(state, Standing::Free);
                came_into_use(id);
            }
            changed = true;
        }
    }
}

void Advances::tick(long long now) {
    for (const std::string& id : ids_) {
        State& state = states_[id];
        switch (state.stage) {
        case Stage::Exclusive:
            if (--state.ticks_left <= 0) {
                state.stage = Stage::Open;
                state.holder = 0;
                set_all(state, Standing::Free);
                ++revision_;
            }
            break;
        case Stage::OnSale: {
            // Those on sale from the first day are announced once, as soon as
            // their prerequisites are open to all.
            if (state.holder != 0 || state.standing[static_cast<std::size_t>(human_)] !=
                                         Standing::Unknown)
                break;
            const data::Technology& technology = registry_->technology(id);
            const bool open = std::all_of(
                technology.prerequisites.begin(), technology.prerequisites.end(),
                [&](const std::string& p) {
                    const auto it = states_.find(p);
                    return it != states_.end() && it->second.stage == Stage::Open;
                });
            if (!open) break;
            set_all(state, Standing::ForSale);
            events_.push_back({AdvanceEvent::Kind::Announced, id});
            ++revision_;
            break;
        }
        case Stage::Waiting:
            if (now >= registry_->technology(id).available_at_tick) arrive(id, state);
            break;
        case Stage::Open:
            break;
        }
    }
}

void Advances::arrive(const std::string& id, State& state) {
    const data::Technology& technology = registry_->technology(id);
    const bool free = technology.cost <= 0;

    // While a prerequisite is some family's alone, only that family and those it
    // has licensed can go further.
    std::vector<int> eligible = families_;
    for (const std::string& p : technology.prerequisites) {
        const auto it = states_.find(p);
        if (it == states_.end()) return;
        const State& before = it->second;
        if (before.stage == Stage::Waiting) return;
        if (before.stage == Stage::OnSale && (free || before.holder == 0)) return;
        if (before.stage != Stage::Exclusive) continue;
        std::erase_if(eligible, [&](int family) {
            return !usable(before.standing[static_cast<std::size_t>(family)]);
        });
    }

    if (free) {
        state.stage = Stage::Open;
        set_all(state, Standing::Free);
        came_into_use(id);
        events_.push_back({AdvanceEvent::Kind::Free, id});
        ++revision_;
        return;
    }

    const bool everyone = eligible.size() == families_.size();
    if (!everyone && eligible.size() != 1) return;
    state.stage = Stage::OnSale;
    state.holder = everyone ? 0 : eligible.front();
    if (everyone)
        set_all(state, Standing::ForSale);
    else
        state.standing[static_cast<std::size_t>(state.holder)] = Standing::ForSale;
    if (everyone || std::ranges::find(eligible, human_) != eligible.end())
        events_.push_back({AdvanceEvent::Kind::Offered, id});
    ++revision_;
}

Standing Advances::standing(const std::string& id, int family) const {
    const auto it = states_.find(id);
    if (it == states_.end() || family < 0 || family > kMaxFamilies) return Standing::Unknown;
    return it->second.standing[static_cast<std::size_t>(family)];
}

bool Advances::held_by_anyone(const std::string& id) const {
    const auto it = states_.find(id);
    return it != states_.end() && (it->second.stage == Stage::Exclusive ||
                                   it->second.stage == Stage::Open);
}

bool Advances::exclusive(const std::string& id) const {
    const auto it = states_.find(id);
    return it != states_.end() && it->second.stage == Stage::Exclusive;
}

int Advances::exclusive_holder(const std::string& id) const {
    return exclusive(id) ? states_.at(id).holder : 0;
}

int Advances::price(const std::string& id) const {
    const data::Technology& technology = registry_->technology(id);
    if (!exclusive(id) || technology.exclusive_ticks <= 0) return technology.cost;
    // The share left of the exclusive time, in whole twentieths.
    const int twentieths = states_.at(id).ticks_left * 20 / technology.exclusive_ticks;
    return technology.cost * twentieths / 20;
}

int Advances::buy(const std::string& id, int family) {
    if (standing(id, family) != Standing::ForSale) return 0;
    State& state = states_.at(id);
    const auto buyer = static_cast<std::size_t>(family);
    int paid_to = 0;
    if (state.stage == Stage::Exclusive) {
        state.standing[buyer] = Standing::Licensed;
        paid_to = state.holder;
    } else if (const int ticks = registry_->technology(id).exclusive_ticks; ticks > 0) {
        state.stage = Stage::Exclusive;
        state.holder = family;
        state.ticks_left = ticks;
        set_all(state, Standing::Closed);
        state.standing[buyer] = Standing::Exclusive;
        came_into_use(id);
    } else {
        state.stage = Stage::Open;
        state.holder = 0;
        set_all(state, Standing::Free);
        came_into_use(id);
    }
    events_.push_back({AdvanceEvent::Kind::Bought, id, family});
    ++revision_;
    return paid_to;
}

void Advances::offer_licence(const std::string& id, int family) {
    if (standing(id, family) != Standing::Exclusive) return;
    State& state = states_.at(id);
    for (const int other : families_) {
        Standing& s = state.standing[static_cast<std::size_t>(other)];
        if (s == Standing::Exclusive) s = Standing::Offering;
        else if (s == Standing::Closed) s = Standing::ForSale;
    }
    events_.push_back({AdvanceEvent::Kind::Licensing, id, family});
    ++revision_;
}

void Advances::set_all(State& state, Standing s) {
    for (const int family : families_) state.standing[static_cast<std::size_t>(family)] = s;
}

void Advances::came_into_use(const std::string& id) { arrivals_.push_back(id); }

std::vector<std::string> Advances::take_arrivals() { return std::exchange(arrivals_, {}); }

std::vector<AdvanceEvent> Advances::take_events() { return std::exchange(events_, {}); }

}  // namespace opente::sim
