#pragma once

#include <string>

#include "data/registry.h"

namespace opente::gameplay {

/// What a good is and who makes it, as two lines: "[good] is a food resource."
/// and "These are produced by: [building]." `culture` picks the building's name.
std::string commodity_hint(const data::DataRegistry& registry, const data::Episode& episode,
                           const std::string& culture, const std::string& commodity);

}  // namespace opente::gameplay
