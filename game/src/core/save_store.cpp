#include "core/save_store.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
#include <stdexcept>
#include <system_error>

namespace opente::core {

namespace fs = std::filesystem;

namespace {
constexpr const char* kExtension = ".tesave";

std::int64_t seconds_since_1970(std::chrono::system_clock::time_point time) {
    return std::chrono::duration_cast<std::chrono::seconds>(time.time_since_epoch()).count();
}

fs::path utf8_path(const std::string& text) {
    return fs::path(std::u8string(text.begin(), text.end()));
}

std::string utf8_string(const fs::path& path) {
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

std::string lower_ascii(std::string text) {
    for (char& c : text)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return text;
}

/// The file name for a save's name: the name itself, unless Windows keeps it
/// for a device.
std::string key_for_name(const std::string& name) {
    const std::string lower = lower_ascii(name);
    bool device = lower == "con" || lower == "prn" || lower == "aux" || lower == "nul";
    if (lower.size() == 4 && lower[3] >= '0' && lower[3] <= '9')
        device = lower.starts_with("com") || lower.starts_with("lpt");
    return device ? "_" + name : name;
}

std::string new_id() {
    std::random_device random;
    char id[33];
    std::snprintf(id, sizeof(id), "%08x%08x%08x%08x", random(), random(), random(), random());
    return id;
}
}  // namespace

// --- FolderSaveStore ---

fs::path FolderSaveStore::path_of(const std::string& key) const {
    return folder_ / utf8_path(key + kExtension);
}

std::vector<SaveStore::Item> FolderSaveStore::list() const {
    std::vector<Item> items;
    std::error_code error;
    for (fs::directory_iterator it(folder_, error), end; !error && it != end;
         it.increment(error)) {
        const fs::path& path = it->path();
        if (!it->is_regular_file(error) || path.extension() != kExtension) continue;

        Item item;
        item.key = utf8_string(path.stem());
        const auto written = it->last_write_time(error);
        if (!error) {
            // The file clock's epoch is not fixed, so go by how long ago it was.
            const auto age = fs::file_time_type::clock::now() - written;
            item.written_at = seconds_since_1970(
                std::chrono::system_clock::now() -
                std::chrono::duration_cast<std::chrono::system_clock::duration>(age));
        }
        items.push_back(std::move(item));
    }
    return items;
}

std::optional<std::string> FolderSaveStore::read(const std::string& key) const {
    std::ifstream file(path_of(key), std::ios::binary);
    if (!file) return std::nullopt;
    std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    if (file.bad()) return std::nullopt;
    return text;
}

void FolderSaveStore::write(const std::string& key, const std::string& text) {
    fs::create_directories(folder_);
    const fs::path path = path_of(key);
    fs::path partial = path;
    partial += ".tmp";

    std::ofstream file(partial, std::ios::binary | std::ios::trunc);
    file.write(text.data(), static_cast<std::streamsize>(text.size()));
    file.close();
    if (!file) {
        std::error_code error;
        fs::remove(partial, error);
        throw std::runtime_error("could not write " + utf8_string(partial));
    }
    fs::rename(partial, path);  // replaces the old save in one step
}

bool FolderSaveStore::remove(const std::string& key) {
    std::error_code error;
    return fs::remove(path_of(key), error);
}

// --- Names ---

bool allowed_in_save_name(char32_t c) {
    if (c < 32 || c == 127) return false;
    return std::u32string_view(U"<>?/\"\\:|*.").find(c) == std::u32string_view::npos;
}

std::string trimmed_save_name(const std::string& name) {
    const auto first = name.find_first_not_of(' ');
    if (first == std::string::npos) return {};
    return name.substr(first, name.find_last_not_of(' ') - first + 1);
}

// --- SaveLibrary ---

std::vector<SaveLibrary::Entry> SaveLibrary::list() const {
    std::vector<Entry> entries;
    for (const SaveStore::Item& item : store_->list()) {
        Entry entry;
        entry.key = item.key;
        try {
            entry.info = load(item.key).info;
        } catch (const sim::SaveError& error) {
            entry.problem = error.kind();
            entry.info.name = item.key;
            entry.info.saved_at = item.written_at;
        }
        entries.push_back(std::move(entry));
    }
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
        if (a.info.saved_at != b.info.saved_at) return a.info.saved_at > b.info.saved_at;
        return a.key < b.key;
    });
    return entries;
}

std::optional<SaveLibrary::Entry> SaveLibrary::find(const std::string& name) const {
    const std::string wanted = lower_ascii(name);
    const std::string wanted_key = lower_ascii(key_for_name(name));
    for (Entry& entry : list()) {
        if (lower_ascii(entry.info.name) == wanted || lower_ascii(entry.key) == wanted_key)
            return std::move(entry);
    }
    return std::nullopt;
}

sim::SaveDocument SaveLibrary::load(const std::string& key) const {
    const std::optional<std::string> text = store_->read(key);
    if (!text)
        throw sim::SaveError(sim::SaveError::Kind::Corrupted, "the save cannot be read");
    return sim::decode_save(*text);
}

void SaveLibrary::save(const std::string& name, const sim::GameSession& session,
                       const nlohmann::json& view) {
    sim::SaveDocument document;
    const std::optional<Entry> old = find(name);
    if (old && !old->problem) {
        document.info.id = old->info.id;
        document.info.revision = old->info.revision + 1;
    } else {
        document.info.id = new_id();
    }
    document.info.name = name;
    document.info.saved_at = seconds_since_1970(std::chrono::system_clock::now());
    sim::describe(document.info, session);
    document.state = sim::write_state(session);
    document.view = view;
    store_->write(old ? old->key : key_for_name(name), sim::encode_save(document));
}

std::string SaveLibrary::unused_name(const std::string& pattern) const {
    std::vector<std::string> taken;
    for (const Entry& entry : list()) taken.push_back(lower_ascii(entry.info.name));
    const std::size_t at = pattern.find("{}");
    for (int number = 1;; ++number) {
        std::string name = pattern;
        if (at != std::string::npos) name.replace(at, 2, std::to_string(number));
        if (at == std::string::npos ||
            std::find(taken.begin(), taken.end(), lower_ascii(name)) == taken.end())
            return name;
    }
}

}  // namespace opente::core
