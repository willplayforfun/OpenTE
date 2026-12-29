#pragma once

// Every sound the game can ask for, by what happened, and the clip each one
// plays. Code raises cues; only the table in cues.cpp names clips.

namespace opente::audio {

enum class Cue {
    // Interface.
    ButtonDown,
    ButtonUp,
    ShortcutDown,  // a button's keyboard shortcut
    ShortcutUp,
    MenuClick,
    DropdownRow,
    ListRow,
    MessageDismissed,
    ViewZoom,
    SliderMoved,
    KeyTyped,
    KeyErased,
    KeyRefused,
    // Building and messages.
    PlacePinned,
    PlaceTakenBack,
    Spend,
    Error,
    Message,
    Event,  // an event starting or ending
    // Merchants and routes.
    CargoAdded,
    CargoRemoved,
    RouteSaved,
    RouteEmbarked,
    OrdersCleared,
    // Advances.
    AdvanceOffered,  // the pop-up opening
    LicenceOffered,  // the License button
    AbilityOffered,  // the window where a merchant gains an ability
    // Map events, heard from where they happen.
    CharacterPaid,
    CharacterEarned,
    HouseBuilt,
    HouseLost,
    // Combat: the window opening, then the results.
    CombatMet,
    CombatWon,
    CombatBargained,
    CombatRanAway,
    CombatLost,
};

/// The clip id a cue plays, or an empty string if it has none yet.
const char* cue_clip(Cue cue);

}  // namespace opente::audio
