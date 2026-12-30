#pragma once

// What the player has chosen for one game. No SDL.

namespace opente::sim {

/// Belongs to a game and is saved with it. It can change while the game runs.
struct GamePreferences {
    bool combat = true;             // whether merchants can meet bandits
    bool random_events = true;      // whether events start by chance
    bool historical_events = true;  // whether the episode's set events happen
    bool tips = true;               // game play tips and merchant reminders
};

}  // namespace opente::sim
