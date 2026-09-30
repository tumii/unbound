// PLAN-death-debris: the frame sequence scene_viewer feeds a renderer's DebrisField for
// scenes/death_debris_a_blast_kill.sh, reproduced without a GPU. A shot named N is rendered after
// the step of loop tick N / 10, so it shows world tick N + 10 ms; the renderer's pose time is
// N ms. The victim dies in the step that ends at world tick 2550 ms, so shot 2540 is the death
// frame and a suit falls apart only if an earlier shot (2530) drew it.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/debris.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"

namespace {

constexpr std::int64_t k_tick_ms = 10;
constexpr std::int64_t k_ns_per_ms = 1'000'000;

/// \brief Pieces in the field after each shot of `shots_ms`, running the scene of
///   death_debris_a_blast_kill.sh and updating one field at the shot times only, as scene_viewer
///   renders.
std::vector<std::size_t> piecesAtShots(std::vector<std::int64_t> const& shots_ms) {
    std::variant<unbound::tools::SceneScript, std::string> const parsed =
        unbound::tools::parseSceneArgs(
            {"--out", "/tmp/s", "--agent", "suit=light,team=2,x=5000", "--suit", "heavy",
             "--ego-team", "1", "--weapons", "melee,shotgun,chaingun_s,disc_launcher_m,mortar,none",
             "--do",
             "0:aim_at:1@0,0:switch:3@0,0:fire_hold:100@600,0:aim_at:1@2400,0:fire_hold:100@2500"});
    EXPECT_TRUE(std::holds_alternative<unbound::tools::SceneScript>(parsed));
    unbound::tools::SceneScript const& script = std::get<unbound::tools::SceneScript>(parsed);
    unbound::tools::SceneSetup const setup =
        unbound::tools::buildSceneSetup(script, unbound::flatFloor(), unbound::GameConfig{});
    unbound::WorldState world = setup.world;
    unbound::render::DebrisField field;
    std::vector<std::size_t> counts;
    std::int64_t const last_tick = shots_ms.back() / k_tick_ms;
    for (std::int64_t tick = 0; tick <= last_tick; ++tick) {
        world = unbound::tools::stepScene(script, world, setup.map, tick).world;
        if (!std::ranges::binary_search(shots_ms, tick * k_tick_ms)) continue;
        std::vector<unbound::render::DebrisSuit> suits;
        for (unbound::PlayerState const& agent : world.agents) {
            suits.push_back(unbound::render::DebrisSuit{.state = agent,
                                                        .aim = unbound::weaponAimOf(agent),
                                                        .motion = {},
                                                        .body_color = {},
                                                        .effect_color = {}});
        }
        unbound::render::updateDebrisField(field, suits, world.explosions, setup.map,
                                           tick * k_tick_ms * k_ns_per_ms, 0);
        counts.push_back(field.pieces.size());
    }
    return counts;
}

TEST(DeathDebrisSceneTest, ScriptShotsSpawnTheVictimAtTheDeathFrameAndClearByTheEnd) {
    std::vector<std::int64_t> const shots{2530, 2540, 2740, 3040, 3540, 4040, 4540,
                                          5040, 5540, 6040, 6540, 7040, 7540};
    std::vector<std::size_t> const counts = piecesAtShots(shots);
    ASSERT_EQ(counts.size(), shots.size());
    EXPECT_EQ(counts[0], 0u);
    EXPECT_EQ(counts[1], unbound::k_body_part_max + 2);
    for (std::size_t i = 2; i + 1 < counts.size(); ++i) {
        EXPECT_EQ(counts[i], unbound::k_body_part_max + 2) << shots[i];
    }
    EXPECT_EQ(counts.back(), 0u);
}

TEST(DeathDebrisSceneTest, FirstShotOnTheDeathFrameNeverSawTheVictimAndSpawnsNothing) {
    std::vector<std::int64_t> const shots{2540, 2550, 2750, 3550};
    for (std::size_t const count : piecesAtShots(shots)) EXPECT_EQ(count, 0u);
}

}  // namespace
