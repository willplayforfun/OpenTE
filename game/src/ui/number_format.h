#pragma once

#include <string>

namespace opente::ui {

/// `value` with thousands separators ("1,000,000"). The original prints bare
/// digits; see implementation/spec-deviations.md.
inline std::string format_number(long long value) {
    std::string s = std::to_string(value);
    const std::size_t first = value < 0 ? 1 : 0;
    for (std::size_t i = s.size(); i > first + 3; i -= 3) s.insert(i - 3, 1, ',');
    return s;
}

}  // namespace opente::ui
