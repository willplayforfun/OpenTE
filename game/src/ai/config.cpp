#include "ai/config.h"

#include <fstream>
#include <stdexcept>

#include <nlohmann/json.hpp>

namespace opente::ai {

namespace {

using nlohmann::json;

void read(const json& j, Skill& s) {
    j.at("reaction_ms").get_to(s.reaction_ms);
    j.at("actions_per_minute").get_to(s.actions_per_minute);
    if (s.actions_per_minute <= 0)
        throw std::runtime_error("actions_per_minute must be above 0");
}

}  // namespace

std::shared_ptr<const Config> load_config(const std::filesystem::path& file) {
    try {
        std::ifstream in(file);
        if (!in) throw std::runtime_error("it could not be opened");
        const json document = json::parse(in);
        auto config = std::make_shared<Config>();
        const json& levels = document.at("difficulty");
        read(levels.at("easy"), config->difficulty[0]);
        read(levels.at("medium"), config->difficulty[1]);
        read(levels.at("hard"), config->difficulty[2]);
        return config;
    } catch (const std::exception& e) {
        throw std::runtime_error(file.string() + ": " + e.what());
    }
}

}  // namespace opente::ai
