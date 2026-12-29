#pragma once

// How events read and look: their messages, descriptions and icons.

#include <string>

#include "data/registry.h"
#include "sim/events.h"

namespace opente::gameplay {

/// The icon of a type of event, 32x32.
std::string event_icon(const std::string& type);
/// The smaller icon the windows show.
std::string small_event_icon(const std::string& type);
/// What is happening, in a sentence.
std::string event_description(const data::DataRegistry& registry,
                              const sim::ActiveEvent& event);
/// The message an event starting or ending puts up; empty if it has none.
/// `episode_id` is the game's.
std::string event_message(const data::DataRegistry& registry, const sim::EventNotice& notice,
                          const std::string& episode_id);

}  // namespace opente::gameplay
