#pragma once

// Writing the player's files. No SDL.

#include <filesystem>
#include <string_view>

namespace opente::core {

/// Makes `text` the contents of `file`, creating its folder if need be. It is
/// written beside the old file and then put in its place in one step, so that a
/// failure part way loses nothing. False if it could not be done.
bool replace_file(const std::filesystem::path& file, std::string_view text);

}  // namespace opente::core
