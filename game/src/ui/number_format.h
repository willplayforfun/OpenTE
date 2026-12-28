#pragma once

#include <cstdlib>
#include <string>

#include "data/registry.h"
#include "ui/text_layout.h"

namespace opente::ui {

/// `value` with thousands separators ("1,000,000").
inline std::string format_number(long long value) {
    std::string s = std::to_string(value);
    const std::size_t first = value < 0 ? 1 : 0;
    for (std::size_t i = s.size(); i > first + 3; i -= 3) s.insert(i - 3, 1, ',');
    return s;
}

/// A year as the player reads it ("2000 BC"); negative is BC.
inline std::string format_year(const data::DataRegistry& registry, int year) {
    std::string text = year < 0 ? registry.text("uist.misc.dat0", "[1] BC")
                                : registry.text("uist.misc.dat1", "[1] AD");
    replace_token(text, "[1]", std::to_string(std::abs(year)));
    return text;
}

}  // namespace opente::ui
