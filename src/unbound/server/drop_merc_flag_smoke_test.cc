/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke, through GameServer as the sessions drive it: the shipped drop map under the rabbit preset
// holds a MERC flag on its team-0 stand, and a body of every suit set down above that stand with
// no input takes it; under plain duel rules the map holds no MERC flag at all. Relations only:
// the stand is read from the map, the tick budget is a bound, not the expected grab tick.
#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <optional>

#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/rule_settings.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr int k_tick_budget = 400;
constexpr double k_drop_height_mm = 2000.0;
constexpr std::uint64_t k_body = 1;

GameMap const& dropMap() {
    static GameMap const k_map = loadMap("maps/ubd_drop.map.ubd");
    return k_map;
}

std::optional<MapObjective> mercStand(GameMap const& map) {
    for (MapObjective const& o : map.objectives) {
        if (o.kind == ObjectiveKind::k_flag_stand && o.team_id == 0) return o;
    }
    return std::nullopt;
}

std::optional<FlagState> mercFlag(WorldState const& w) {
    for (FlagState const& f : w.flags) {
        if (f.spawn.team_id == 0) return f;
    }
    return std::nullopt;
}

ModeRules rabbitRules() {
    ModePreset const* rabbit = findModePreset("rabbit");
    EXPECT_NE(rabbit, nullptr);
    return rabbit == nullptr ? ModeRules{} : withModePreset(rulesFor(rabbit->kind), *rabbit);
}

TEST(DropMercFlagSmokeTest, EverySuitDroppedOnTheStandTakesTheMercFlagUnderRabbit) {
    std::optional<MapObjective> const stand = mercStand(dropMap());
    ASSERT_TRUE(stand.has_value()) << "drop has no team-0 flag stand";

    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(static_cast<int>(suit));
        GameServer server(dropMap(), WorldState{}, 64);
        server.setModeRules(rabbitRules());
        ASSERT_TRUE(mercFlag(server.state()).has_value());

        WorldState initial = server.state();
        initial.agents.clear();
        PlayerState body = makeAgent(stand->x_mm, stand->z_mm + k_drop_height_mm, k_body, suit);
        body.spawn.team_id = 0;
        body.live.body.position.y = std::llround(stand->y_mm) * mm;
        body.live.body.prev_position = body.live.body.position;
        initial.agents = {body};
        server.resetWorld(dropMap(), initial);

        bool carried = false;
        for (int t = 0; t < k_tick_budget && !carried; ++t) {
            server.tick();
            std::optional<FlagState> const flag = mercFlag(server.state());
            ASSERT_TRUE(flag.has_value());
            carried = flag->live.phase == FlagPhase::k_carried && flag->live.holder == k_body;
        }
        EXPECT_TRUE(carried);
    }
}

TEST(DropMercFlagSmokeTest, DuelRulesHoldNoMercFlag) {
    ASSERT_TRUE(mercStand(dropMap()).has_value());
    GameServer server(dropMap(), WorldState{}, 64);
    server.setModeRules(rulesFor(ModeKind::k_duel));
    EXPECT_FALSE(mercFlag(server.state()).has_value());
    server.tick();
    EXPECT_FALSE(mercFlag(server.state()).has_value());
}

}  // namespace
}  // namespace unbound
