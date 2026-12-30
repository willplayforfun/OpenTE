#include "core/high_scores.h"

#include <algorithm>
#include <fstream>
#include <system_error>

#include <nlohmann/json.hpp>

namespace opente::core {

std::optional<std::size_t> HighScoreService::place(const std::string& episode,
                                                   int score) const {
    const std::vector<HighScore> entries = top(episode);
    const auto ahead = static_cast<std::size_t>(std::count_if(
        entries.begin(), entries.end(),
        [&](const HighScore& entry) { return entry.score >= score; }));
    if (ahead >= kPlaces) return std::nullopt;
    return ahead;
}

LocalHighScores::LocalHighScores(
    std::filesystem::path file,
    const std::map<std::string, std::vector<data::ShippedScore>>& shipped)
    : file_(std::move(file)) {
    std::ifstream in(file_);
    if (in) {
        const nlohmann::json document = nlohmann::json::parse(in, nullptr, false);
        if (document.is_object()) {
            for (const auto& [episode, entries] : document.items()) {
                if (!entries.is_array()) continue;
                for (const nlohmann::json& entry : entries) {
                    if (!entry.is_object()) continue;
                    const auto score = entry.find("score");
                    const auto name = entry.find("name");
                    const auto family = entry.find("family");
                    if (score == entry.end() || !score->is_number_integer() ||
                        name == entry.end() || !name->is_string() || family == entry.end() ||
                        !family->is_number_integer())
                        continue;
                    table_[episode].push_back(
                        {score->get<int>(), name->get<std::string>(), family->get<int>()});
                }
            }
            return;
        }
    }
    for (const auto& [episode, entries] : shipped)
        for (const data::ShippedScore& entry : entries)
            table_[episode].push_back({entry.score, entry.name, entry.family});
}

std::vector<std::string> LocalHighScores::episodes() const {
    std::vector<std::string> ids;
    for (const auto& [episode, entries] : table_)
        if (!entries.empty()) ids.push_back(episode);
    return ids;
}

std::vector<HighScore> LocalHighScores::top(const std::string& episode) const {
    const auto found = table_.find(episode);
    if (found == table_.end()) return {};
    std::vector<HighScore> entries = found->second;
    if (entries.size() > kPlaces) entries.resize(kPlaces);
    return entries;
}

void LocalHighScores::submit(const std::string& episode, const HighScore& entry) {
    const std::optional<std::size_t> at = place(episode, entry.score);
    if (!at) return;
    std::vector<HighScore>& entries = table_[episode];
    entries.insert(entries.begin() + static_cast<std::ptrdiff_t>(*at), entry);
    if (entries.size() > kPlaces) entries.resize(kPlaces);
    write();
}

void LocalHighScores::write() const {
    nlohmann::json document = nlohmann::json::object();
    for (const auto& [episode, entries] : table_)
        for (const HighScore& entry : entries)
            document[episode].push_back(
                {{"score", entry.score}, {"name", entry.name}, {"family", entry.family}});

    // Written beside the old file and then put in its place, so that a failure
    // part way loses nothing.
    std::error_code error;
    std::filesystem::create_directories(file_.parent_path(), error);
    std::filesystem::path partial = file_;
    partial += ".tmp";
    {
        std::ofstream out(partial, std::ios::trunc);
        out << document.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) << '\n';
        if (!out.flush()) return;
    }
    std::filesystem::rename(partial, file_, error);
}

}  // namespace opente::core
