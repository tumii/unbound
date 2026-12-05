/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The frame sequence scene_viewer feeds a renderer's DebrisField, reproduced without a GPU.
// scene_viewer renders only at shot times, after the step of loop tick N / 10, with pose time N ms;
// a suit falls apart only when an earlier rendered frame drew it. A blast kill (a scene like
// scenes/death_debris_a_blast_kill.sh) rendered every 100 ms: the field gains the victim's pieces
// at the first frame after it leaves the world and holds them for the hold time.

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/debris.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"

namespace {

constexpr std::int64_t k_tick_ms = 10;
constexpr std::int64_t k_ns_per_ms = 1'000'000;
constexpr std::int64_t k_frame_every_ms = 100;
constexpr std::int64_t k_run_ms = 12'000;

TEST(DeathDebrisSceneTest, ShotOnlyFramesGainTheVictimsPiecesAfterItLeavesAndHoldThem) {
    std::variant<unbound::tools::SceneScript, std::string> const parsed =
        unbound::tools::parseSceneArgs(
            {"--out", "/tmp/s", "--agent", "suit=light,team=2,x=5000", "--suit", "heavy",
             "--ego-team", "1", "--weapons", "sword,shotgun,chaingun_s,disc_launcher_m,mortar,none",
             "--do",
             "0:aim_at:1@0,0:switch:3@0,0:fire_hold:100@600,0:aim_at:1@2400,0:fire_hold:100@2500,"
             "0:aim_at:1@4400,0:fire_hold:100@4500,0:aim_at:1@6400,0:fire_hold:100@6500"});
    ASSERT_TRUE(std::holds_alternative<unbound::tools::SceneScript>(parsed))
        << std::get<std::string>(parsed);
    unbound::tools::SceneScript const& script = std::get<unbound::tools::SceneScript>(parsed);
    unbound::tools::SceneSetup const setup =
        unbound::tools::buildSceneSetup(script, unbound::flatFloor(), unbound::GameConfig{});
    unbound::WorldState world = setup.world;
    unbound::render::DebrisField field;
    std::optional<std::int64_t> left_ms;
    std::optional<std::int64_t> first_frame_after_ms;
    for (std::int64_t tick = 0; tick * k_tick_ms <= k_run_ms; ++tick) {
        world = unbound::tools::stepScene(script, world, setup.map, tick).world;
        std::int64_t const shot_ms = tick * k_tick_ms;
        if (!left_ms && world.agents.size() < 2) left_ms = shot_ms;
        if (shot_ms % k_frame_every_ms != 0) continue;
        std::vector<unbound::render::DebrisSuit> suits;
        for (unbound::PlayerState const& agent : world.agents) {
            suits.push_back(unbound::render::DebrisSuit{.state = agent,
                                                        .aim = unbound::weaponAimOf(agent),
                                                        .motion = {},
                                                        .body_color = {},
                                                        .armor_color = {},
                                                        .effect_color = {}});
        }
        unbound::render::updateDebrisField(field, suits, world.explosions, setup.map,
                                           shot_ms * k_ns_per_ms, 0);
        if (!left_ms) {
            EXPECT_TRUE(field.pieces.empty()) << shot_ms;
            continue;
        }
        if (!first_frame_after_ms) first_frame_after_ms = shot_ms;
        if (shot_ms - *first_frame_after_ms < unbound::render::k_debris_hold_ns / k_ns_per_ms) {
            EXPECT_EQ(field.pieces.size(), unbound::k_body_part_max) << shot_ms;
        }
    }
    ASSERT_TRUE(left_ms.has_value()) << "the victim never left the world";
    ASSERT_TRUE(first_frame_after_ms.has_value());
    EXPECT_LT(*first_frame_after_ms - *left_ms, k_frame_every_ms);
}

}  // namespace
