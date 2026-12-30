#pragma once

// The episode's technological advances: which are on sale, who holds them and
// what each family may do with them. See spec/simulation.md "Advances". Money
// is the caller's business.

#include <array>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "data/registry.h"

namespace opente::sim {

/// Where an advance stands with one family.
enum class Standing {
    Unknown,       // not heard of yet
    ForSale,       // can be bought, outright or as a licence
    Exclusive,     // bought first; nobody else may use it
    Offering,      // bought first, and offered to the others for a licence fee
    Closed,        // another family's alone
    Licensed,      // bought from the family that had it first
    Free,          // open to every family
};

/// Whether a family with this standing can use the advance.
inline bool usable(Standing s) {
    return s == Standing::Exclusive || s == Standing::Offering ||
           s == Standing::Licensed || s == Standing::Free;
}

/// Something the families are told about.
struct AdvanceEvent {
    enum class Kind {
        Free,       // it has arrived for everyone at no cost
        Offered,    // it has just gone on sale: ask the player
        Announced,  // it is on sale
        Bought,     // `family` has bought it
        Licensing,  // `family` offers it for licence
    };
    Kind kind;
    std::string id;
    int family = 0;  // `play` record number
};

class Advances {
public:
    static constexpr int kMaxFamilies = 4;

    Advances() = default;
    /// The advances of an episode at the start of a game played by `families`
    /// (`play` record numbers), `human` among them. Advances that are free and
    /// due are already held. `registry` must outlive this.
    Advances(const data::DataRegistry& registry, const data::Episode& episode,
             std::vector<int> families, int human);

    /// Moves every advance on by one tick.
    void tick(long long now);

    /// The advances in the episode's order.
    const std::vector<std::string>& ids() const { return ids_; }
    Standing standing(const std::string& id, int family) const;
    /// Whether any family can use it.
    bool held_by_anyone(const std::string& id) const;
    /// What it costs to buy now: the full price, or for a licence a share that
    /// falls as the exclusive time runs out.
    int price(const std::string& id) const;
    /// Whether it is some family's alone, so that buying it means a licence.
    bool exclusive(const std::string& id) const;
    /// The family that has it alone; 0 if none.
    int exclusive_holder(const std::string& id) const;

    /// `family` buys an advance that is `ForSale` to it. Returns the family to
    /// be paid, 0 for none. The price is what `price` gave just before.
    int buy(const std::string& id, int family);
    /// `family` offers an advance it has alone to the others.
    void offer_licence(const std::string& id, int family);

    /// The advances that have come into use since the last call.
    std::vector<std::string> take_arrivals();
    /// The advances that have fallen due since the last call, on sale or free,
    /// whether or not anyone has them yet. Those of the first day are not given.
    /// Not saved: take them every frame.
    std::vector<std::string> take_due() { return std::exchange(due_, {}); }
    /// What has happened since the last call, oldest first.
    std::vector<AdvanceEvent> take_events();
    /// Changes whenever any standing does.
    unsigned revision() const { return revision_; }

private:
    friend struct SaveCodec;

    enum class Stage {
        Waiting,    // not due, or its prerequisites are missing
        OnSale,     // to everyone, or only to `holder`
        Exclusive,  // `holder` has it alone for `ticks_left` more
        Open,       // every family has it
    };
    struct State {
        Stage stage = Stage::Waiting;
        int holder = 0;
        int ticks_left = 0;
        std::array<Standing, kMaxFamilies + 1> standing{};  // by family number
    };

    /// Whether every family has all that `technology` builds on.
    bool prerequisites_open(const data::Technology& technology) const;
    void arrive(const std::string& id, State& state);
    /// Gives `state` the standing `s` for every family in the game.
    void set_all(State& state, Standing s);
    void came_into_use(const std::string& id);

    const data::DataRegistry* registry_ = nullptr;
    std::vector<std::string> ids_;
    std::map<std::string, State> states_;
    std::vector<int> families_;
    int human_ = 0;
    std::vector<std::string> arrivals_;
    std::vector<std::string> due_;
    std::vector<AdvanceEvent> events_;
    unsigned revision_ = 0;
};

}  // namespace opente::sim
