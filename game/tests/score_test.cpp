// Scores, the end of an episode and the High Scores table.

#include <filesystem>
#include <iostream>

#include "core/high_scores.h"
#include "sim/save_game.h"
#include "sim/score.h"
#include "support.h"

using namespace opente;
using test::check;
using test::failures;

namespace {

/// The price of a sale counts where the episode's bonus says it does.
void test_sales(const data::DataRegistry& registry) {
    const data::Episode& episode = registry.episode("ep07");
    int rome = -1, other = -1;
    for (int i = 0; i < static_cast<int>(episode.regions.size()); ++i)
        (episode.regions[static_cast<std::size_t>(i)].id == "rome" ? rome : other) = i;
    check(rome >= 0 && other >= 0, "ep07 lacks its regions");
    const std::string good = episode.commodities.begin()->first;

    sim::SalesRecord record;
    record.record(registry, "ep07", "", {good, rome, rome, 1, 40});
    record.record(registry, "ep07", "", {good, other, rome, 1, 50});
    record.record(registry, "ep07", "", {good, rome, other, 1, 60});
    check(record.value(rome, 1, sim::SalesRecord::Total, sim::SalesRecord::ImportedHere) == 60,
          "only imports to Rome count");
    check(record.value(rome, 1, sim::SalesRecord::Total, sim::SalesRecord::Local) == 0,
          "a local sale in Rome counted");
}

void test_scores_and_end(const data::DataRegistry& registry) {
    auto session = sim::GameSession::start(registry, {"ep03", 0, 1, 11, {}});
    check(session != nullptr, "ep03 does not start");
    const int family = session->human().number;
    const sim::Score fresh = session->score_of(family);
    // A headquarters is a depot, so at first there is only the money.
    check(fresh.wealth >= session->money(), "wealth leaves out money");
    check(fresh.special == 0, "there are special points before there are towns");

    check(!session->take_game_over(), "the game starts over");
    session->end_episode();
    session->advance(sim::GameSession::kTickMs);
    check(session->take_game_over(), "the last year's end is not game over");
    check(!session->take_game_over(), "game over is told twice");
    check(session->paused(), "game over does not pause");
    check(session->year() == registry.episode("ep03").end_year + 1,
          "the last year is not played in full");

    // Played on, it does not end again.
    session->set_speed(0);
    for (int i = 0; i < 200; ++i) session->advance(sim::GameSession::kTickMs);
    check(!session->take_game_over(), "the game ends a second time");

    const auto loaded = sim::read_state(registry, sim::write_state(*session));
    check(loaded->score_of(family).total() == session->score_of(family).total(),
          "a loaded game scores differently");
}

void test_high_scores() {
    const std::filesystem::path file =
        std::filesystem::temp_directory_path() / "opente_score_test.json";
    std::filesystem::remove(file);
    const std::map<std::string, std::vector<data::ShippedScore>> shipped = {
        {"ep01", {{300, "a", 1}, {200, "b", 2}, {100, "c", 1}}}};

    core::LocalHighScores scores(file, shipped);
    check(scores.top("ep01").size() == 3, "the shipped scores are not there");
    check(scores.place("ep01", 200) == 2u, "a score does not rank behind its equal");
    scores.submit("ep01", {50, "d", 1});
    scores.submit("ep01", {250, "e", 1});
    check(!scores.place("ep01", 50), "a sixth place was offered for the lowest score");
    check(scores.place("ep01", 51) == 4u, "a better score does not take the last place");

    const core::LocalHighScores again(file, shipped);
    const auto top = again.top("ep01");
    check(top.size() == 5 && top[1].name == "e" && top[4].name == "d",
          "the table was not kept");
    std::filesystem::remove(file);
}

/// A save from before scoring takes its units to be from where they are.
void test_upgrade() {
    using json = nlohmann::json;
    json ten = {
        {"version", 10},
        {"state",
         {{"economy",
           {{"markets",
             json::array({{{"region", 2},
                           {"goods", {{"barl", {{"sellers", json::array({{1, 3}})}}}}}}})}}},
          {"merchants", json::array({json::object()})}}}};
    sim::upgrade_save(ten, sim::save_upgrades(), 11);
    const json& state = ten["state"];
    check(state["economy"]["markets"][0]["goods"]["barl"]["sellers"][0] == json({1, 3, 2}),
          "a unit on offer did not gain its region");
    check(state["merchants"][0]["origins"].empty() && state["sales"].empty(),
          "a version 10 save did not gain its sales");
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "usage: score_test <path to game_data>\n";
        return 2;
    }
    const data::DataRegistry registry = data::DataRegistry::load(argv[1]);
    test_sales(registry);
    test_scores_and_end(registry);
    test_high_scores();
    test_upgrade();
    if (failures) return 1;
    std::cout << "All score tests passed.\n";
    return 0;
}
