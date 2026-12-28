#pragma once

// A key of the buildings table is "<culture>.<tag>", e.g. "chi1.dwel". The tag
// names the kind of building, whatever the culture.

#include <string>

namespace opente::data {

inline std::string building_tag(const std::string& id) { return id.substr(id.find('.') + 1); }
inline std::string building_culture(const std::string& id) { return id.substr(0, id.find('.')); }

}  // namespace opente::data
