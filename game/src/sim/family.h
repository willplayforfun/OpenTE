#pragma once

// The families of a game and who plays them. No SDL.

#include <string>

namespace opente::sim {

/// Who plays a family.
enum class FamilyKind {
    Human,
    Modern,   // a computer family that plays as a human does
    Classic,  // a computer family with its own, simpler rules
    Idle,     // in the game, but nothing plays it
};

enum class Difficulty { Easy, Medium, Hard };

/// How one of the other families of a new game is to be played.
struct Rival {
    bool present = true;  // false leaves the family out of the game
    FamilyKind kind = FamilyKind::Idle;
    Difficulty difficulty = Difficulty::Medium;  // of a Modern family
};

/// A family's headquarters.
struct Home {
    int region = 0;  // index in the world
    int x = 0;       // tile
    int y = 0;
};

struct Player {
    std::string family;
    std::string region;  // start region id
    int colour = 1;
    int money = 0;
    int number = 0;  // 1-based `play` record; what a building's owner refers to
    FamilyKind kind = FamilyKind::Human;
    Difficulty difficulty = Difficulty::Medium;
    Home home;
};

}  // namespace opente::sim
