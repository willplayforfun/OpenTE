// Plays games with every family computer-controlled and reports how they went.
//
//   ai_run <game_data> <episode> [options]
//     --difficulty 0|1|2    of the families, easy to hard (1)
//     --seeds N             games to play (1)
//     --ticks N             ticks to play (the whole episode)
//     --speed N             the game speed the real time is counted at (1)
//     --log 1               print every command
//     --config FILE         the AI's numbers (data/ai.json beside game_data)

#include <cstring>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#include "ai/controllers.h"
#include "data/building_id.h"
#include "data/registry.h"
#include "sim/game_session.h"

using namespace opente;

namespace {

struct Tally {
    int commands = 0;
    int refused = 0;
    int ignored = 0;
};

bool logging = false;  // print every command

/// A command in a few words.
std::string describe(const sim::command::Action& action) {
    namespace command = sim::command;
    return std::visit(
        [](const auto& a) -> std::string {
            using T = std::decay_t<decltype(a)>;
            const auto at = [](int r, int x, int y) {
                return std::to_string(r) + ":" + std::to_string(x) + "," + std::to_string(y);
            };
            if constexpr (std::is_same_v<T, command::Hire>) return "hire";
            else if constexpr (std::is_same_v<T, command::SaveRoute>) {
                std::string out = "route " + a.route.name;
                for (const sim::Stop& s : a.route.stops) {
                    out += " | " + at(s.market->region, s.market->x, s.market->y) + " " +
                           s.transporter;
                    for (const auto& [good, n] : s.cargo)
                        out += " " + std::to_string(n) + " " + good;
                }
                return out;
            } else if constexpr (std::is_same_v<T, command::Embark>)
                return "embark " + std::to_string(a.merchant);
            else if constexpr (std::is_same_v<T, command::ClearOrders>)
                return "clear " + std::to_string(a.merchant);
            else if constexpr (std::is_same_v<T, command::Build>)
                return "build " + a.building + " " + at(a.region, a.x, a.y);
            else if constexpr (std::is_same_v<T, command::LayPath>) return "path " + a.path_type;
            else if constexpr (std::is_same_v<T, command::BuyAdvance>) return "advance " + a.id;
            else if constexpr (std::is_same_v<T, command::OfferAdvance>) return "offer " + a.id;
            else if constexpr (std::is_same_v<T, command::BuyWorkshop>)
                return "buy workshop " + at(a.region, a.x, a.y);
            else if constexpr (std::is_same_v<T, command::UpgradeMarket>)
                return "raise " + at(a.region, a.x, a.y);
            else
                return "other";
        },
        action);
}

/// A controller whose commands are counted.
class Counted final : public sim::PlayerController {
public:
    Counted(std::unique_ptr<sim::PlayerController> inner, Tally& tally)
        : inner_(std::move(inner)), tally_(&tally) {}
    void tick(const sim::PlayerView& view, const sim::Commands& commands) override {
        inner_->tick(view, count(view, commands));
    }
    void think(const sim::PlayerView& view, double real_ms,
               const sim::Commands& commands) override {
        inner_->think(view, real_ms, count(view, commands));
    }
    nlohmann::json save() const override { return inner_->save(); }
    void load(const nlohmann::json& state) override { inner_->load(state); }

private:
    sim::Commands count(const sim::PlayerView& view, const sim::Commands& commands) {
        return [this, commands, &view](sim::command::Action action) {
            const std::string said = logging ? describe(action) : std::string();
            const sim::Result result = commands(std::move(action));
            if (logging)
                std::cout << view.tick() << " f" << view.family() << " $" << view.money() << ' '
                          << said << (result.done() ? "" : " -> not done ")
                          << (result.refusal() ? result.refusal() : "") << '\n';
            ++tally_->commands;
            if (result.refusal())
                ++tally_->refused;
            else if (!result.done())
                ++tally_->ignored;
            return result;
        };
    }

    std::unique_ptr<sim::PlayerController> inner_;
    Tally* tally_;
};

struct Record {
    Tally tally;
    long long merchant_ticks = 0;
    long long idle_ticks = 0;
    int spells = 0;  // spells of 500 ticks a merchant spent trading
    int losing = 0;  // those it ended poorer from
    std::map<int, int> earned;  // by merchant, as the spell began
};

void play(const data::DataRegistry& registry, const sim::ControllerFactory& factory,
          const std::string& episode, sim::Difficulty difficulty, std::uint32_t seed, long long ticks, int speed) {
    const data::Episode& data = registry.episode(episode);
    sim::NewGameSettings settings{.episode_id = episode, .seed = seed, .watched = true};
    settings.rivals.assign(data.players.size(),
                           {.present = true,
                            .kind = sim::FamilyKind::Modern,
                            .difficulty = difficulty});
    auto session = sim::GameSession::start(registry, settings);
    if (!session) {
        std::cout << episode << ": could not start\n";
        return;
    }
    std::map<int, Record> records;
    session->attach_controllers(
        [&](const sim::Player& player, const sim::PlayerView& view,
            std::uint32_t own) -> std::unique_ptr<sim::PlayerController> {
            auto inner = factory(player, view, own);
            if (!inner) return nullptr;
            return std::make_unique<Counted>(std::move(inner), records[player.number].tally);
        });
    session->set_speed(sim::GameSession::kNormalSpeed * speed);
    const long long last =
        static_cast<long long>(data.end_year - data.start_year + 1) * data.ticks_per_year;
    if (ticks <= 0 || ticks > last) ticks = last;

    std::cout << episode << " seed " << seed << ", " << ticks << " ticks\n  money at";
    for (int tenth = 0; tenth <= 10; ++tenth) std::cout << ' ' << ticks * tenth / 10;
    std::cout << '\n';
    std::map<int, std::vector<int>> money;
    for (const sim::Player& p : session->players()) money[p.number].push_back(p.money);

    for (long long tick = 1; tick <= ticks; ++tick) {
        session->advance(sim::GameSession::kTickMs / speed);
        session->take_trade_events();
        session->take_house_events();
        session->take_event_notices();
        session->take_advance_events();
        session->take_due_advances();
        if (tick % 25 == 0) {
            for (std::size_t i = 0; i < session->merchants().size(); ++i) {
                const sim::Merchant& m = session->merchants()[i];
                Record& r = records[m.owner];
                ++r.merchant_ticks;
                if (m.orders.empty() && m.route.empty()) ++r.idle_ticks;
                if (tick % 500 != 0) continue;
                const int number = static_cast<int>(i);
                const auto before = r.earned.find(number);
                if (before != r.earned.end() && !m.route.empty()) {
                    ++r.spells;
                    if (m.lifetime_earnings < before->second) ++r.losing;
                }
                r.earned[number] = m.lifetime_earnings;
            }
        }
        if (tick % std::max(ticks / 10, 1LL) == 0)
            for (const sim::Player& p : session->players()) money[p.number].push_back(p.money);
    }

    session->refresh_markets();
    for (const sim::Player& p : session->players()) {
        const Record& r = records[p.number];
        int merchants = 0;
        for (const sim::Merchant& m : session->merchants()) merchants += m.owner == p.number;
        // What it owns, and how much of it never earned anything.
        int owned = 0, unused = 0;
        for (const sim::Market& market : session->economy().markets())
            for (const sim::Member& member : market.members)
                if (member.owner == p.number && !member.lines.empty()) {
                    ++owned;
                    unused += member.cash <= 0;
                }
        std::cout << "  " << p.family << ':';
        for (const int m : money[p.number]) std::cout << ' ' << m;
        const sim::Score score = session->score_of(p.number);
        std::cout << "\n    merchants " << merchants << ", idle " << std::fixed
                  << std::setprecision(0)
                  << (r.merchant_ticks ? 100.0 * r.idle_ticks / r.merchant_ticks : 0.0)
                  << "%, losing spells " << r.losing << '/' << r.spells << ", commands "
                  << r.tally.commands << " (refused " << r.tally.refused << ", no effect "
                  << r.tally.ignored << "), workshops " << owned << " (unused " << unused
                  << "), score " << score.total() << '\n';
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "usage: ai_run <game_data> <episode> [--difficulty 0|1|2] "
                     "[--seeds N] [--ticks N] [--speed N] [--log 1] [--config FILE]\n";
        return 2;
    }
    int difficulty = 1, seeds = 1, speed = 1;
    long long ticks = 0;
    std::filesystem::path config =
        std::filesystem::absolute(argv[1]).parent_path() / "data" / "ai.json";
    for (int i = 3; i + 1 < argc; i += 2) {
        const std::string name = argv[i], value = argv[i + 1];
        if (name == "--config") {
            config = value;
        } else if (name == "--difficulty") {
            difficulty = std::stoi(value);
        } else if (name == "--seeds") {
            seeds = std::stoi(value);
        } else if (name == "--ticks") {
            ticks = std::stoll(value);
        } else if (name == "--log") {
            logging = value != "0";
        } else if (name == "--speed") {
            speed = std::max(std::stoi(value), 1);
        }
    }
    try {
        const auto registry = data::DataRegistry::load(std::filesystem::path(argv[1]));
        const sim::ControllerFactory factory = ai::controller_factory(ai::load_config(config));
        for (int seed = 1; seed <= seeds; ++seed)
            play(registry, factory, argv[2], static_cast<sim::Difficulty>(difficulty),
                 static_cast<std::uint32_t>(seed), ticks, speed);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    return 0;
}
