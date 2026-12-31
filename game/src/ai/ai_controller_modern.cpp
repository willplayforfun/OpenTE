// A Modern family: another player. It reads its view and gives the commands a
// person would, throttled going in and coming out: a reaction time before it
// acts on what has happened, and only so many actions a minute, both in real
// time. What it does is its strategy's to say.

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "ai/controllers.h"
#include "sim/random.h"

namespace opente::ai {

namespace {

using nlohmann::json;

/// Something that has happened and is not yet dealt with.
struct Waiting {
    Occasion occasion;
    double noticed = 0;  // the controller's clock then
};

class AIController_Modern final : public sim::PlayerController {
public:
    AIController_Modern(const Skill& skill, Strategy strategy, std::uint32_t seed)
        : skill_(skill), strategy_(std::move(strategy)) {
        random_.seed(seed);
    }

    void tick(const sim::PlayerView& view, const sim::Commands&) override {
        if (view.encounter()) notice({Occasion::Kind::Encounter, -1});
        for (const int index : view.own_merchants()) {
            const sim::Merchant& m = view.merchant(index);
            if (!m.offer.empty()) notice({Occasion::Kind::Ability, index});
            if (m.route.empty() && m.orders.empty()) notice({Occasion::Kind::Merchant, index});
        }
    }

    void think(const sim::PlayerView& view, double real_ms,
               const sim::Commands& commands) override {
        clock_ms_ += real_ms;
        // Actions not taken are not saved up: only what falls due now is open.
        next_action_ms_ = std::max(next_action_ms_, clock_ms_ - real_ms);
        while (next_action_ms_ <= clock_ms_) {
            const bool pressing = !waiting_.empty() &&
                                  clock_ms_ - waiting_.front().noticed >= skill_.reaction_ms;
            if (!pressing && view.tick() == quiet_tick_) break;
            const Occasion occasion = pressing ? waiting_.front().occasion : Occasion{};
            const Situation situation{
                view, last_ && last_on_ == occasion ? &*last_ : nullptr, random_, notes_};
            std::optional<sim::command::Action> action = strategy_(situation, occasion);
            if (!action) {
                if (pressing)
                    waiting_.erase(waiting_.begin());
                else
                    quiet_tick_ = view.tick();
                last_.reset();
                continue;
            }
            last_ = commands(std::move(*action));
            last_on_ = occasion;
            next_action_ms_ += 60000.0 / skill_.actions_per_minute;
        }
    }

    json save() const override;
    void load(const json& state) override;

private:
    void notice(Occasion occasion) {
        const bool already = std::any_of(waiting_.begin(), waiting_.end(), [&](const Waiting& w) {
            return w.occasion == occasion;
        });
        if (!already) waiting_.push_back({occasion, clock_ms_});
    }

    Skill skill_;
    Strategy strategy_;
    sim::Random random_;
    double clock_ms_ = 0;
    double next_action_ms_ = 0;  // when it may next give a command
    std::vector<Waiting> waiting_;  // first to be dealt with first
    std::optional<sim::Result> last_;  // of the last command, and on what it was
    Occasion last_on_;
    long long quiet_tick_ = -1;  // the tick there was last nothing to do
    json notes_ = json::object();
};

// --- Memory -----------------------------------------------------------------------

// Of the last result only what a strategy can act on is kept: whether it was
// done, and of what was refused, the reason.

json write_occasion(const Occasion& o) { return {o.kind, o.merchant}; }
Occasion read_occasion(const json& j) {
    return {j.at(0).get<Occasion::Kind>(), j.at(1).get<int>()};
}

json AIController_Modern::save() const {
    json waiting = json::array();
    for (const Waiting& w : waiting_)
        waiting.push_back({write_occasion(w.occasion), w.noticed});
    json last;
    if (last_)
        last = {write_occasion(last_on_), last_->done(),
                last_->refusal() ? last_->refusal() : ""};
    return {{"random", random_.state()},
            {"clock", clock_ms_},
            {"next_action", next_action_ms_},
            {"waiting", waiting},
            {"last", last},
            {"quiet_tick", quiet_tick_},
            {"notes", notes_}};
}

void AIController_Modern::load(const json& state) {
    random_.set_state(state.at("random").get<std::uint64_t>());
    state.at("clock").get_to(clock_ms_);
    state.at("next_action").get_to(next_action_ms_);
    waiting_.clear();
    for (const json& w : state.at("waiting"))
        waiting_.push_back({read_occasion(w.at(0)), w.at(1)});
    last_.reset();
    const json& last = state.at("last");
    if (!last.is_null()) {
        last_on_ = read_occasion(last.at(0));
        const std::string refusal = last.at(2);
        last_.emplace();
        if (last.at(1).get<bool>())
            last_->outcome = sim::Outcome::done();
        else if (!refusal.empty())
            last_->outcome = sim::Outcome::refused(sim::refusal_code(refusal));
    }
    state.at("quiet_tick").get_to(quiet_tick_);
    notes_ = state.at("notes");
}

}  // namespace

std::unique_ptr<sim::PlayerController> make_modern_controller(const Skill& skill,
                                                              Strategy strategy,
                                                              std::uint32_t seed) {
    return std::make_unique<AIController_Modern>(skill, std::move(strategy), seed);
}

}  // namespace opente::ai
