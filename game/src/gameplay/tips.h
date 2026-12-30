#pragma once

// Game play tips: advice given as messages when the player first comes to
// something, and the reminders that go with them. All are silent while the
// player's `tips` setting is off.

#include <set>
#include <string>
#include <utility>

#include "core/settings.h"
#include "data/registry.h"
#include "gameplay/message_stack.h"

namespace opente::sim { class GameSession; }

namespace opente::gameplay {

class Tips {
public:
    Tips(const data::DataRegistry& registry, sim::GameSession& session, MessageStack& messages,
         const core::UserSettings& settings)
        : registry_(&registry), session_(&session), messages_(&messages), settings_(&settings) {}

    /// Gives the `uist.mess.<code>` tip, if it has not been given in this game.
    void once(const std::string& code);
    /// The episode's opening tip, on a game that has not started to run. Call
    /// before the clock first advances.
    void show_opening();
    /// Gives whatever has come due with time. Call once a frame.
    void update();

    // What is kept with a saved game.

    /// The tips already given.
    const std::set<std::string>& given() const { return given_; }
    void set_given(std::set<std::string> given) { given_ = std::move(given); }
    /// The merchants that had no route when last looked at, by their place in
    /// the session's list.
    const std::set<int>& idle_merchants() const { return idle_; }
    void set_idle_merchants(std::set<int> idle) { idle_ = std::move(idle); }

private:
    bool on() const;
    void remind_of_idle_merchants();
    /// Tells of the goods that advances newly due bring, and who asks for them.
    void announce_new_goods();
    void announce_good(const std::string& commodity);
    std::string building_name(const std::string& tag) const;

    const data::DataRegistry* registry_;
    sim::GameSession* session_;
    MessageStack* messages_;
    const core::UserSettings* settings_;
    std::set<std::string> given_;
    std::set<int> idle_;
    long long looked_ = -1;  // the reminder period last seen; -1 before the first
};

}  // namespace opente::gameplay
