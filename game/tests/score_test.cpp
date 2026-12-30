// Checks scoring against the extracted game data:
//
//   score_test <path to game_data>
//
// Covers scores, the end of an episode and the High Scores table.

#include <filesystem>
#include <set>

#include "core/high_scores.h"
#include "sim/save_game.h"
#include "sim/score.h"
#include "sim/trading.h"
#include "support.h"

using namespace opente;
using test::check;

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
    session->resume();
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

/// A unit a merchant buys is still from where it was made, wherever the
/// merchant takes it.
void test_bought_unit(const data::DataRegistry& registry) {
    auto session = sim::GameSession::start(registry, {"ep03", 0, 1, 11, {}});
    if (!session) {
        check(false, "ep03 does not start");
        return;
    }
    const std::string good = registry.episode("ep03").commodities.begin()->first;
    sim::Economy economy;
    const std::set<std::string> technologies;
    std::vector<sim::Merchant> merchants(1);
    const std::vector<sim::Route> routes;
    std::vector<sim::TradeEvent> events;
    sim::MerchantTrade trade({.map = {session->world(), registry, session->episode_id()},
                              .economy = economy,
                              .technologies = technologies,
                              .merchants = merchants,
                              .routes = [&routes](int) -> const std::vector<sim::Route>& {
                                  return routes;
                              },
                              .money = [](int, int) {},
                              .events = events,
                              .knows = [](int, const data::Transporter&) { return true; },
                              .paid = [](int) {}});
    constexpr int kBuyer = -1, kSeller = 1, kMadeIn = 1;
    trade.traded(good, kBuyer, {kSeller, 0, kMadeIn}, 10);
    check(merchants[0].cargo.take(good) == kMadeIn, "a bought unit forgot where it was made");
}

}  // namespace

int main(int argc, char** argv) {
    return test::run_on_data(argc, argv, "score_test", [](const data::DataRegistry& registry) {
        test_sales(registry);
        test_scores_and_end(registry);
        test_high_scores();
        test_bought_unit(registry);
    });
}
