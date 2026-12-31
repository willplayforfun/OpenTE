#pragma once

// What a computer family works out from its view: what each market makes and
// asks for, and how long it takes to get between places. No SDL.

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "sim/player_view.h"

namespace opente::ai {

/// What a market makes and asks for, of one good.
struct Flow {
    double made = 0;    // units a tick its producers finish
    double asked = 0;   // coins a tick its buildings add towards buying it
    double input = 0;   // units a tick its workshops use
};

struct MarketInfo {
    sim::MarketRef ref;
    std::map<std::string, Flow> goods;
};

class Survey {
public:
    /// Looks over every market afresh.
    void update(const sim::PlayerView& view);
    const std::vector<MarketInfo>& markets() const { return markets_; }
    const MarketInfo* find(const sim::MarketRef& market) const;

private:
    std::vector<MarketInfo> markets_;
};

/// The units a tick a building makes of a good at the market's price.
double output_rate(const sim::PlayerView& view, const sim::Market& market,
                   const std::string& good);

/// Whether the family can use a transporter, depots aside.
bool knows(const sim::PlayerView& view, const std::string& transporter);

/// How fast a transporter goes on the way it is made for.
int speed_of(const data::TransporterEpisodeStats& stats);

/// The cheapest transporter of the episode that needs no pathway: what a new
/// merchant has.
std::string starting_transporter(const sim::PlayerView& view);

/// The ticks from a tile to another at a speed, crossing regions by signpost,
/// going straight between them: a way that winds takes longer. `risk` is given
/// the chance in a hundred of meeting bandits on the way.
double travel_ticks(const sim::PlayerView& view, int from_region, world::Tile from,
                    int to_region, world::Tile to, int speed, double* risk = nullptr);

/// A market's own tile.
world::Tile tile_of(const sim::MarketRef& market);

}  // namespace opente::ai
