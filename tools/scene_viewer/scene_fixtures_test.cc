#include "tools/scene_viewer/scene_fixtures.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/hud_weapon_keys.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/state/world.hpp"

namespace unbound::tools {
namespace {

TEST(SceneScoreRowsTest, AnEmptyWorldHasNoRows) {
    EXPECT_TRUE(sceneScoreRows(WorldState{}).empty());
}

TEST(SceneScoreRowsTest, OnePresentRowPerAgentThenOneAbsentRowPerTeam) {
    SceneScript script;
    script.agents.resize(3);
    script.agents[0].suit = suit::SuitType::k_light;
    script.agents[0].team = 2;
    script.agents[1].suit = suit::SuitType::k_heavy;
    script.agents[1].team = 1;
    script.agents[1].x_mm = 2000.0;
    script.agents[2].suit = suit::SuitType::k_medium;
    script.agents[2].team = 2;
    script.agents[2].x_mm = -2000.0;
    WorldState const world = buildSceneSetup(script, flatFloor(), GameConfig{}).world;

    std::vector<ScoreRow> const rows = sceneScoreRows(world);
    ASSERT_EQ(rows.size(), world.agents.size() + 2);
    for (std::size_t i = 0; i < world.agents.size(); ++i) {
        SCOPED_TRACE(i);
        PlayerState const& agent = world.agents[i];
        EXPECT_TRUE(rows[i].present);
        EXPECT_EQ(rows[i].team_id, agent.spawn.team_id);
        EXPECT_EQ(rows[i].name, std::string(botDisplayName(agent.spawn.suit_type)));
        EXPECT_EQ(rows[i].score, static_cast<std::int64_t>(agent.spawn.agent_id));
    }
    EXPECT_FALSE(rows[3].present);
    EXPECT_EQ(rows[3].team_id, 1);
    EXPECT_FALSE(rows[4].present);
    EXPECT_EQ(rows[4].team_id, 2);
}

TEST(SceneDeathPromptTest, ReadyAndTimedReadTheTimerTextOfTheirInputs) {
    GameConfig const config;
    DeathPromptView const ready =
        sceneDeathPrompt(SceneDeathPrompt{.ready = true}, false, config, 1280, 720, 0);
    EXPECT_EQ(ready.timer_text, app::deathPromptTimerText(0 * ns, true));

    DeathPromptView const timed =
        sceneDeathPrompt(SceneDeathPrompt{.hold_left_ms = 2400}, false, config, 1280, 720, 0);
    EXPECT_EQ(timed.timer_text, app::deathPromptTimerText(2'400'000'000 * ns, false));
    EXPECT_NE(timed.timer_text, ready.timer_text);
}

TEST(SceneDeathPromptTest, TheKeysAreTheBindingsLabels) {
    GameConfig config;
    config.bind_respawn = GameConfig::Binding{"F5", ""};
    DeathPromptView const view = sceneDeathPrompt(SceneDeathPrompt{}, false, config, 1280, 720, 0);
    EXPECT_EQ(view.respawn_key, app::bindingKeyLabel(config.bind_respawn));
    EXPECT_EQ(view.map_key, app::bindingKeyLabel(config.bind_map));
}

TEST(SceneDeathPromptTest, WithoutBlinkItIsVisibleAtEveryTime) {
    GameConfig const config;
    for (int half_period = 0; half_period < 4; ++half_period) {
        std::int64_t const now = half_period * app::k_death_prompt_blink_half_period_ns;
        EXPECT_TRUE(sceneDeathPrompt(SceneDeathPrompt{}, false, config, 1280, 720, now).visible);
    }
}

TEST(SceneDeathPromptTest, BlinkDiffersAcrossConsecutiveHalfPeriods) {
    GameConfig const config;
    std::int64_t const half = app::k_death_prompt_blink_half_period_ns;
    for (int period = 0; period < 3; ++period) {
        bool const first =
            sceneDeathPrompt(SceneDeathPrompt{}, true, config, 1280, 720, period * half).visible;
        bool const next =
            sceneDeathPrompt(SceneDeathPrompt{}, true, config, 1280, 720, (period + 1) * half)
                .visible;
        EXPECT_NE(first, next) << period;
        EXPECT_EQ(first, app::deathPromptVisible(true, period * half));
    }
}

TEST(SceneDeathPromptTest, TheRectIsTheSpawnButtonRect) {
    for (auto const [width, height] : {std::pair{1280, 720}, std::pair{1920, 1080}}) {
        app::ScreenRect const rect = app::spawnButtonRect(width, height);
        DeathPromptView const view =
            sceneDeathPrompt(SceneDeathPrompt{}, false, GameConfig{}, width, height, 0);
        EXPECT_FLOAT_EQ(view.x, rect.x);
        EXPECT_FLOAT_EQ(view.y, rect.y);
        EXPECT_FLOAT_EQ(view.width, rect.width);
        EXPECT_FLOAT_EQ(view.height, rect.height);
    }
}

TEST(SceneLiveProfileTest, TwoCallsCompareEqualAndCarryTheName) {
    std::shared_ptr<profile::LiveProfile const> const a = sceneLiveProfile("main");
    std::shared_ptr<profile::LiveProfile const> const b = sceneLiveProfile("main");
    ASSERT_NE(a, nullptr);
    ASSERT_NE(b, nullptr);
    EXPECT_EQ(a->summary.thread_name, "main");
    EXPECT_EQ(sceneLiveProfile("session")->summary.thread_name, "session");

    EXPECT_EQ(a->summary.frames, b->summary.frames);
    EXPECT_EQ(a->summary.budget_ns, b->summary.budget_ns);
    EXPECT_EQ(a->recent_frame_ms, b->recent_frame_ms);
    ASSERT_EQ(a->summary.scopes.size(), b->summary.scopes.size());
    for (std::size_t i = 0; i < a->summary.scopes.size(); ++i) {
        EXPECT_EQ(a->summary.scopes[i].name, b->summary.scopes[i].name);
        EXPECT_EQ(a->summary.scopes[i].total_ns, b->summary.scopes[i].total_ns);
    }
}

}  // namespace
}  // namespace unbound::tools
