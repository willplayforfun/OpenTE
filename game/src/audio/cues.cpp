#include "audio/cues.h"

namespace opente::audio {

const char* cue_clip(Cue cue) {
    switch (cue) {
    case Cue::ButtonDown:       return "axvi.bdwn";
    case Cue::ButtonUp:         return "axvi.bupp";
    case Cue::ShortcutDown:     return "";
    case Cue::ShortcutUp:       return "";
    case Cue::MenuClick:        return "soun.inte.text";
    case Cue::DropdownRow:      return "";
    case Cue::ListRow:          return "";
    case Cue::MessageDismissed: return "";
    case Cue::ViewZoom:         return "";
    case Cue::SliderMoved:      return "axvi.ssli";
    case Cue::KeyTyped:         return "axvi.kkey";
    case Cue::KeyErased:        return "axvi.kbac";
    case Cue::KeyRefused:       return "axvi.kbad";
    case Cue::PlacePinned:      return "soun.inte.donk";
    case Cue::PlaceTakenBack:   return "soun.inte.del2";
    case Cue::Spend:            return "soun.inte.spnd";
    case Cue::Error:            return "soun.inte.nowy";
    case Cue::Message:          return "soun.inte.bety";
    case Cue::Event:            return "soun.inte.bet1";
    case Cue::CargoAdded:       return "soun.inte.addi";
    case Cue::CargoRemoved:     return "soun.inte.remi";
    case Cue::RouteSaved:       return "soun.inte.savr";
    case Cue::RouteEmbarked:    return "soun.inte.embk";
    case Cue::OrdersCleared:    return "soun.inte.dele";
    case Cue::AdvanceOffered:   return "soun.inte.abil";
    case Cue::AbilityOffered:   return "soun.inte.abil";
    case Cue::LicenceOffered:   return "soun.inte.lice";
    case Cue::CharacterPaid:    return "soun.evnt.spnd";
    case Cue::CharacterEarned:  return "soun.evnt.recv";
    case Cue::HouseBuilt:       return "soun.evnt.houn";
    case Cue::HouseLost:        return "soun.evnt.houg";
    case Cue::CombatMet:        return "soun.inte.enco";
    case Cue::CombatWon:        return "soun.inte.winf";
    case Cue::CombatBargained:  return "soun.inte.winp";
    case Cue::CombatRanAway:    return "soun.inte.wine";
    case Cue::CombatLost:       return "soun.inte.loss";
    }
    return "";
}

}  // namespace opente::audio
