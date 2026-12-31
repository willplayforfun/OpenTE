// Checks what surrounds the Modern families' strategy, against the extracted game
// data:
//
//   ai_test <path to game_data>
//
// With a strategy of the test's own, which keeps the families as busy as they
// can be, they must keep to a person's pace, stand still while the game is
// paused and play on the same after being saved and loaded.

#include <cmath>
#include <map>
#include <memory>
#include <string>

#include "ai/config.h"
#include "ai/controllers.h"
#include "sim/session_view.h"
#include "support.h"

using namespace opente;
using namespace opente::test;
using namespace opente::sim;

namespace {

/// The numbers the families go by, from the source tree.
std::shared_ptr<const ai::Config> config() {
    static const std::shared_ptr<const ai::Config> loaded = ai::load_config(OPENTE_AI_CONFIG);
    return loaded;
}

/// Hires, then sends each merchant about the map a few times over.
std::optional<command::Action> busy(const ai::Situation& s, const ai::Occasion& occasion) {
    nlohmann::json& count = s.notes["commands"];
    count = count.is_null() ? 0 : count.get<int>() + 1;
    switch (occasion.kind) {
    case ai::Occasion::Kind::Family:
        if (s.view.own_merchants().empty() && !s.last && !s.view.hire_candidates().empty())
            return command::Hire{s.view.hire_candidates().front()};
        return std::nullopt;
    case ai::Occasion::Kind::Merchant: {
        nlohmann::json& steps = s.notes["steps"];
        const int step = steps.is_null() ? 0 : steps.get<int>();
        if (step >= 5) {
            steps = 0;
            return std::nullopt;
        }
        steps = step + 1;
        const Home home = s.view.home();
        return command::MoveMerchant{occasion.merchant, home.region,
                                     home.x + s.random.below(5), home.y + s.random.below(5)};
    }
    default:
        return std::nullopt;
    }
}

/// A Modern controller that counts the commands it gives.
class Counted final : public PlayerController {
public:
    Counted(std::unique_ptr<PlayerController> inner, int& count)
        : inner_(std::move(inner)), count_(&count) {}
    void tick(const PlayerView& view, const Commands& commands) override {
        inner_->tick(view, commands);
    }
    void think(const PlayerView& view, double real_ms, const Commands& commands) override {
        inner_->think(view, real_ms, [&](command::Action action) {
            ++*count_;
            return commands(std::move(action));
        });
    }
    nlohmann::json save() const override { return inner_->save(); }
    void load(const nlohmann::json& state) override { inner_->load(state); }

private:
    std::unique_ptr<PlayerController> inner_;
    int* count_;
};

std::unique_ptr<GameSession> watched(const data::DataRegistry& registry,
                                     Difficulty difficulty) {
    NewGameSettings settings{.episode_id = "ep05", .seed = 7, .watched = true};
    settings.rivals.assign(registry.episode("ep05").players.size(),
                           {.kind = FamilyKind::Modern,.difficulty = difficulty});
    return GameSession::start(registry, settings);
}

void play(GameSession& session, int ticks) {
    for (int i = 0; i < ticks; ++i) {
        session.advance(GameSession::kTickMs);
        session.take_trade_events();
    }
}

void test_pace(const data::DataRegistry& registry) {
    for (const Difficulty difficulty : {Difficulty::Easy, Difficulty::Hard}) {
        for (const int speed : {1, 4}) {
            auto session = watched(registry, difficulty);
            check(session != nullptr, "could not start");
            if (!session) return;
            std::map<int, int> counts;
            session->attach_controllers(
                [&](const Player& player, const PlayerView& view, std::uint32_t seed) {
                    return std::make_unique<Counted>(
                        ai::controller_factory(config(), busy)(player, view, seed),
                        counts[player.number]);
                });
            session->set_speed(GameSession::kNormalSpeed * speed);
            constexpr int kTicks = 1200;
            for (int i = 0; i < kTicks; ++i) session->advance(GameSession::kTickMs / speed);
            const double minutes = kTicks * GameSession::kTickMs / speed / 60000.0;
            const double most = config()->skill(difficulty).actions_per_minute * minutes + 1;
            for (const auto& [family, count] : counts) {
                check(count > 0, "a family never acts");
                check(count <= most, "a family acts faster than it should, " +
                                         std::to_string(count) + " commands");
            }

            // Nothing at all while the game is paused.
            const auto before = counts;
            session->set_speed(0);
            for (int i = 0; i < 500; ++i) session->advance(GameSession::kTickMs);
            check(counts == before, "a family acts while the game is paused");
        }
    }
}

void test_saving(const data::DataRegistry& registry) {
    auto original = watched(registry, Difficulty::Medium);
    if (!original) return;
    original->attach_controllers(ai::controller_factory(config(), busy));
    play(*original, 1000);
    check(!original->merchants().empty(), "nobody hired");

    auto copy = read_state(registry, write_state(*original));
    copy->attach_controllers(ai::controller_factory(config(), busy));
    check(write_state(*copy) == write_state(*original), "the loaded game differs");
    for (int step = 0; step < 20 && failures == 0; ++step) {
        play(*original, 50);
        play(*copy, 50);
        check(write_state(*copy) == write_state(*original),
              "the games drift apart by tick " + std::to_string(original->tick()));
    }
}

/// The journey the view foretells is the one a merchant then makes.
void test_journeys(const data::DataRegistry& registry) {
    auto session = start_rich(registry, "ep05");
    if (!session) return;
    session->set_preferences({.combat = false});
    const std::vector<int> offered = session->hire_candidates(session->local());
    if (offered.empty() || !act(*session, command::Hire{offered.front()}).done()) {
        check(false, "nobody to send");
        return;
    }
    build_markets(*session, registry, 3);
    run(*session, 100);

    const SessionView view(*session, registry, session->local());
    const TravelMap map{session->world(), registry, session->episode_id()};
    int made = 0;
    for (const Market& market : session->economy().markets()) {
        const Merchant& m = *session->find_merchant(0);
        const std::optional<Journey> foretold = view.journey_to(0, market.ref());
        const world::PlacedBuilding* place =
            stopping_place(map, session->economy(), market.ref(), m.transporter);
        if (!foretold || !place || foretold->ticks == 0) continue;
        const world::Tile to = standing_tile(session->world().region(market.region),
                                             network_of(map, m.transporter), *place);
        act(*session, command::MoveMerchant{0, market.region, to.x, to.y});
        const long long start = session->tick();
        for (int i = 0; i < 5000 && (session->find_merchant(0)->destination ||
                                     !session->find_merchant(0)->crossing.empty());
             ++i)
            run(*session, 1);
        check(session->find_merchant(0)->tile == to, "the merchant did not get there");
        const double took = static_cast<double>(session->tick() - start);
        check(std::abs(took - foretold->ticks) <= 3,
              "a journey of " + std::to_string(foretold->ticks) + " ticks took " +
                  std::to_string(took));
        if (++made == 6) break;
    }
    check(made > 0, "no journey to try");
}

}  // namespace

int main(int argc, char** argv) {
    return run_on_data(argc, argv, "ai_test", [](const data::DataRegistry& registry) {
        test_pace(registry);
        test_saving(registry);
        test_journeys(registry);
    });
}
