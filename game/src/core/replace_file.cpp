#include "core/replace_file.h"

#include <fstream>
#include <system_error>

namespace opente::core {

bool replace_file(const std::filesystem::path& file, std::string_view text) {
    std::error_code error;
    if (file.has_parent_path()) std::filesystem::create_directories(file.parent_path(), error);
    std::filesystem::path partial = file;
    partial += ".tmp";

    std::ofstream out(partial, std::ios::binary | std::ios::trunc);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.close();
    if (out) std::filesystem::rename(partial, file, error);
    if (out && !error) return true;
    std::filesystem::remove(partial, error);
    return false;
}

}  // namespace opente::core
