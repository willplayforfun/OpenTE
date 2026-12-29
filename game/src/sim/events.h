#pragma once

// War, famine, plague and the other timed events: when they start, what they
// happen to and what they change while they run.
//
// An event is held once, with what it was aimed at. Whether it touches a market
// or a building is worked out from that whenever it is asked, so markets and
// buildings put up while it runs are touched too.

#include <array>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "data/registry.h"
#include "sim/random.h"
#include "sim/route.h"
#include "world/world.h"

namespace opente::sim {

class Economy;
struct Market;
struct Member;

/// A running event.
struct ActiveEvent {
    int serial = 0;      // from 1, in the order events start
    std::string type;    // key into the events table
    std::string record;  // the episode's historical event, "" for a random one
    int ticks_left = 0;
    // What it is aimed at; one of these, by the type's scope.
    int region = -1;                  // index in the world
    std::optional<MarketRef> market;
    std::string signpost;             // id
    std::string good;                 // of a shortage
    /// The names its messages are filled in with, as they were when it started.
    std::array<std::string, 3> names;
};

/// An event started or ended.
struct EventNotice {
    bool started = false;
    ActiveEvent event;
};

/// What the events work on. All of it belongs to the game.
struct EventContext {
    world::World& world;
    Economy& economy;
    const std::set<std::string>& technologies;
    Random& random;
    int ticks_per_year = 1;
    bool combat = true;  // without it, no event is about bandits
};

class Events {
public:
    Events() = default;
    /// The events of one episode. `registry` must outlive this. A game can do
    /// without the random events, the episode's set ones or both.
    Events(const data::DataRegistry& registry, const std::string& episode_id,
           bool random_events = true, bool historical_events = true);

    /// Starts the events of a new year: those the episode has set for it, and
    /// if there are none, maybe one at random.
    void new_year(EventContext& context, int year);
    /// Counts every running event down a tick and ends those that are over.
    void tick();
    /// Starts an event of this type wherever one can happen, whatever the
    /// calendar says. False if it can happen nowhere. For the developer tools.
    bool force(EventContext& context, const std::string& type);

    /// The running events, oldest first.
    const std::vector<ActiveEvent>& active() const { return active_; }
    std::vector<EventNotice> take_notices();

    // --- What the running events change ---

    /// The coins a building in this market adds for a good, given what it adds
    /// when nothing is going on.
    int demand_coins(const Market& market, const std::string& good, int coins) const;
    /// Whether religious buildings in this market buy nothing.
    bool temples_idle(const Market& market) const;
    /// Whether this kind of resource building cannot work.
    bool halted(const Market& market, const data::Building& building) const;
    /// Whether the market's workshops are on strike.
    bool struck(const Market& market) const;
    /// The ticks a resource building takes over a unit of `good`, given what it
    /// takes when nothing is going on.
    int resource_time(const Market& market, const data::Building& building,
                      const std::string& good, int ticks) const;

    /// How strong the bandits at a signpost are when nothing has strengthened or
    /// thinned them, and the percent chance of meeting them.
    int bandit_force(int region, const std::string& signpost) const;
    int bandit_presence(int region, const std::string& signpost) const;

    // --- What to show ---

    // These point into `active()`, so they hold only until the events next
    // change.

    /// The events on a market, oldest first.
    std::vector<const ActiveEvent*> on_market(const Market& market) const;
    /// The events that change what a building does.
    std::vector<const ActiveEvent*> on_building(const Market& market,
                                                const Member& member) const;
    std::vector<const ActiveEvent*> on_signpost(int region,
                                                const std::string& signpost) const;

private:
    friend struct SaveCodec;

    /// Where an event could be aimed.
    struct Aim {
        int region = -1;
        std::optional<MarketRef> market;
        std::string signpost;
        std::string good;
    };

    bool affects(const ActiveEvent& event, const Market& market) const;
    /// What an event of a type multiplies a good's coins by; 0 if it leaves
    /// them alone.
    double multiplier(const ActiveEvent& event, const std::string& good) const;
    /// Whether the game has the goods the event is about.
    bool possible(const EventContext& context, const data::EventType& type) const;
    bool good_available(const EventContext& context, const std::string& category) const;

    std::optional<Aim> aim_at_random(EventContext& context, const std::string& type) const;
    std::optional<Aim> aim_historical(EventContext& context,
                                      const data::HistoricalEvent& event) const;
    std::optional<Aim> aim_at_market(EventContext& context, const std::string& type,
                                     int region) const;
    bool region_qualifies(EventContext& context, const std::string& type, int region,
                          Aim& aim) const;
    bool pick_shortage(EventContext& context, int region, Aim& aim) const;

    void start(EventContext& context, const std::string& type, const Aim& aim,
               const data::HistoricalEvent* record);

    const data::DataRegistry* registry_ = nullptr;
    const data::Episode* episode_ = nullptr;
    std::vector<ActiveEvent> active_;
    std::vector<EventNotice> notices_;
    int chance_ = 0;        // percent, of a random event this year
    std::string last_type_;  // of the event started last
    int serial_ = 0;
    bool random_on_ = true;
    bool historical_on_ = true;
};

}  // namespace opente::sim
