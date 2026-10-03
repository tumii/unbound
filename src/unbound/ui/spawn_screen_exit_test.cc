#include "src/unbound/ui/spawn_screen_exit.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <string_view>

#include "src/unbound/ui/join_flow.hpp"
#include "src/unbound/ui/join_prompt.hpp"

// spawn_screen_exit.hpp (PLAN-spawn-loop-and-death-camera): what M and Escape do on the spawn
// screen, the refused exit's prompt and the own zones' blink.
namespace unbound::ui {
namespace {

constexpr SpawnScreenExitKey k_keys[] = {SpawnScreenExitKey::k_map, SpawnScreenExitKey::k_escape};

SpawnScreenExitInputs ready() {
    SpawnScreenExitInputs in;
    in.funnel_complete = true;
    in.has_spot = true;
    return in;
}

TEST(SpawnScreenExitTest, WatchingAlwaysReturns) {
    for (SpawnScreenExitKey const key : k_keys) {
        SpawnScreenExitInputs in;
        in.watching = true;
        EXPECT_EQ(spawnScreenExit(in, key), SpawnScreenExit::k_return);
        in = ready();
        in.watching = true;
        in.alive = true;
        EXPECT_EQ(spawnScreenExit(in, key), SpawnScreenExit::k_return);
    }
}

TEST(SpawnScreenExitTest, WithoutTheFunnelOrASpotItRefuses) {
    for (SpawnScreenExitKey const key : k_keys) {
        for (bool const alive : {false, true}) {
            SpawnScreenExitInputs in = ready();
            in.alive = alive;
            in.funnel_complete = false;
            EXPECT_EQ(spawnScreenExit(in, key), SpawnScreenExit::k_refuse);
            in = ready();
            in.alive = alive;
            in.has_spot = false;
            EXPECT_EQ(spawnScreenExit(in, key), SpawnScreenExit::k_refuse);
        }
    }
}

TEST(SpawnScreenExitTest, AliveMConfirmsTheRepickAndEscapeReturns) {
    SpawnScreenExitInputs in = ready();
    in.alive = true;
    EXPECT_EQ(spawnScreenExit(in, SpawnScreenExitKey::k_map), SpawnScreenExit::k_confirm);
    EXPECT_EQ(spawnScreenExit(in, SpawnScreenExitKey::k_escape), SpawnScreenExit::k_return);
}

TEST(SpawnScreenExitTest, DeadWithAWaitingBodyReturnsForBothKeys) {
    SpawnScreenExitInputs in = ready();
    in.body_waiting = true;
    for (SpawnScreenExitKey const key : k_keys) {
        EXPECT_EQ(spawnScreenExit(in, key), SpawnScreenExit::k_return);
    }
}

TEST(SpawnScreenExitTest, DeadWithoutAWaitingBodyConfirmsForBothKeys) {
    for (SpawnScreenExitKey const key : k_keys) {
        EXPECT_EQ(spawnScreenExit(ready(), key), SpawnScreenExit::k_confirm);
    }
}

TEST(SpawnExitRefusedPromptTest, PickSpawnAsksForASpawnPosition) {
    for (bool const teams : {false, true}) {
        JoinPrompt const p = spawnExitRefusedPrompt(JoinStage::k_pick_spawn, teams);
        EXPECT_TRUE(p.show);
        EXPECT_EQ(p.step, 3);
        EXPECT_EQ(std::string_view{p.title}, "SELECT A SPAWN POSITION");
        EXPECT_EQ(std::string_view{p.action}, "click inside a blinking zone, aim, release");
        EXPECT_EQ(std::string_view{p.keys}, "");
        EXPECT_EQ(std::string_view{p.aside_keys}, "");
        EXPECT_EQ(std::string_view{p.aside_action}, "");
        EXPECT_EQ(p.tone, JoinPromptTone::k_step);
    }
}

TEST(SpawnExitRefusedPromptTest, OtherStagesAreTheJoinPrompt) {
    for (JoinStage const stage : {JoinStage::k_pick_team, JoinStage::k_pick_loadout,
                                  JoinStage::k_playing, JoinStage::k_watching}) {
        for (bool const teams : {false, true}) {
            JoinPrompt const got = spawnExitRefusedPrompt(stage, teams);
            JoinPrompt const want = joinPromptFor(stage, teams);
            EXPECT_EQ(got.show, want.show);
            EXPECT_EQ(got.step, want.step);
            EXPECT_EQ(std::string_view{got.title}, std::string_view{want.title});
            EXPECT_EQ(std::string_view{got.keys}, std::string_view{want.keys});
            EXPECT_EQ(std::string_view{got.action}, std::string_view{want.action});
            EXPECT_EQ(got.tone, want.tone);
        }
    }
}

TEST(SpawnZoneBlinkOnTest, OnOutsideTheNag) {
    EXPECT_TRUE(spawnZoneBlinkOn(-1));
    EXPECT_TRUE(spawnZoneBlinkOn(k_spawn_exit_nag_ns));
    EXPECT_TRUE(spawnZoneBlinkOn(k_spawn_exit_nag_ns + k_spawn_zone_blink_half_period_ns));
}

TEST(SpawnZoneBlinkOnTest, AlternatesByHalfPeriodDuringTheNag) {
    std::int64_t const h = k_spawn_zone_blink_half_period_ns;
    EXPECT_TRUE(spawnZoneBlinkOn(0));
    EXPECT_TRUE(spawnZoneBlinkOn(h - 1));
    EXPECT_FALSE(spawnZoneBlinkOn(h));
    EXPECT_FALSE(spawnZoneBlinkOn((2 * h) - 1));
    EXPECT_TRUE(spawnZoneBlinkOn(2 * h));
}

}  // namespace
}  // namespace unbound::ui
