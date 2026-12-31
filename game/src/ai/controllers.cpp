#include "ai/controllers.h"

#include <utility>

namespace opente::ai {

sim::ControllerFactory controller_factory(std::shared_ptr<const Config> config,
                                          Strategy strategy) {
    return [config = std::move(config), strategy = std::move(strategy)](
               const sim::Player& player, const sim::PlayerView&,
               std::uint32_t seed) -> std::unique_ptr<sim::PlayerController> {
        if (player.kind == sim::FamilyKind::Modern)
            return make_modern_controller(config->skill(player.difficulty), strategy, seed);
        return nullptr;
    };
}

}  // namespace opente::ai
