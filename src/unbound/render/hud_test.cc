/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/hud.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/view_state.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/flag.hpp"

// grenadePipFills and hudElementSceneGateOk -- drawHudLayout/drawPlayerDebugPanel are ImGui drawers
// exercised by playtest instead.
namespace unbound {
namespace {

TEST(GrenadePipFillsTest, AFullLightPouchFillsExactlyItsThreeOwnPipsAndNoMore) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_light;
    state.live.arm.items_ready = suit::describe(suit::SuitType::k_light).grenades;
    state.live.arm.refill_remaining_ns = 0 * ns;

    std::array<float, 5> const fills = grenadePipFills(state);
    EXPECT_FLOAT_EQ(fills[0], 1.0f);
    EXPECT_FLOAT_EQ(fills[1], 1.0f);
    EXPECT_FLOAT_EQ(fills[2], 1.0f);
    EXPECT_FLOAT_EQ(fills[3], 0.0f);
    EXPECT_FLOAT_EQ(fills[4], 0.0f);
}

// ready 1 of 3, a quarter of the grenade reload left: the refilling pip reads
// 1 - remaining / armReloadNs(k_grenade) = 0.75, per grenadePipFills' own doc comment.
TEST(GrenadePipFillsTest, OneReadyWithAQuarterOfTheReloadLeftShowsSeventyFivePercentOnTheNextPip) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_light;
    state.live.arm.items_ready = 1;
    state.live.arm.refill_remaining_ns =
        (armReloadNs(ArmItem::k_grenade).numerical_value_in(ns) / 4) * ns;

    std::array<float, 5> const fills = grenadePipFills(state);
    EXPECT_FLOAT_EQ(fills[0], 1.0f);
    EXPECT_NEAR(fills[1], 0.75f, 1e-6f);
    EXPECT_FLOAT_EQ(fills[2], 0.0f);
    EXPECT_FLOAT_EQ(fills[3], 0.0f);
    EXPECT_FLOAT_EQ(fills[4], 0.0f);
}

// ready 0: only pip 0 shows the refill progress, every other pip is 0.
TEST(GrenadePipFillsTest, ReadyZeroShowsOnlyTheRefillProgressOnTheFirstPip) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_light;
    state.live.arm.items_ready = 0;
    state.live.arm.refill_remaining_ns =
        (armReloadNs(ArmItem::k_grenade).numerical_value_in(ns) / 5 * 2) * ns;  // 60% of the way

    std::array<float, 5> const fills = grenadePipFills(state);
    EXPECT_NEAR(fills[0], 0.6f, 1e-6f);
    EXPECT_FLOAT_EQ(fills[1], 0.0f);
    EXPECT_FLOAT_EQ(fills[2], 0.0f);
    EXPECT_FLOAT_EQ(fills[3], 0.0f);
    EXPECT_FLOAT_EQ(fills[4], 0.0f);
}

// A full pouch never shows a refill pip, even at index == arm.items_ready --
// "including i == state.live.arm.items_ready on a full pouch -> 0.0" per the doc.
TEST(GrenadePipFillsTest, AFullPouchNeverShowsARefillPipEvenIfTheTimerIsStale) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_heavy;
    state.live.arm.items_ready = suit::describe(suit::SuitType::k_heavy).grenades;
    state.live.arm.refill_remaining_ns = 1'000'000'000 * ns;  // stale/leftover, must be ignored

    std::array<float, 5> const fills = grenadePipFills(state);
    for (std::size_t i = 0; i < suit::describe(suit::SuitType::k_heavy).grenades; ++i) {
        EXPECT_FLOAT_EQ(fills[i], 1.0f) << "pip " << i;
    }
}

// grenadePipFills reads armCapacity/armReloadNs by arm_item, not a fixed grenade-only formula --
// the protector's own 1-pip, 50s pouch.
TEST(GrenadePipFillsTest, ProtectorHalfwayThroughItsFiftySecondReloadShowsFiftyPercentOnPipZero) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_heavy;
    state.live.arm.item = ArmItem::k_protector_turret;
    state.live.arm.items_ready = 0;
    state.live.arm.refill_remaining_ns =
        (armReloadNs(ArmItem::k_protector_turret).numerical_value_in(ns) / 2) * ns;

    std::array<float, 5> const fills = grenadePipFills(state);
    EXPECT_NEAR(fills[0], 0.5f, 1e-6f);
    EXPECT_FLOAT_EQ(fills[1], 0.0f);
    EXPECT_FLOAT_EQ(fills[2], 0.0f);
    EXPECT_FLOAT_EQ(fills[3], 0.0f);
    EXPECT_FLOAT_EQ(fills[4], 0.0f);
}

// The arm-weapon (railgun) and grapple pouches read through the same armCapacity/armReloadNs
// indirection as the protector above -- a Light's 3-shot pouch, 1/3 ready, 15s into the 30s
// k_railgun_reload_ns refill -> pip 1 at 1 - 15/30 = 0.5.
TEST(GrenadePipFillsTest,
     ArmWeaponOneReadyFifteenSecondsIntoTheThirtySecondReloadShowsHalfOnPipOne) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_light;
    state.live.arm.item = ArmItem::k_weapon;
    state.live.arm.items_ready = 1;
    state.live.arm.refill_remaining_ns =
        (armReloadNs(ArmItem::k_weapon).numerical_value_in(ns) / 2) * ns;

    std::array<float, 5> const fills = grenadePipFills(state);
    EXPECT_FLOAT_EQ(fills[0], 1.0f);
    EXPECT_NEAR(fills[1], 0.5f, 1e-6f);
    EXPECT_FLOAT_EQ(fills[2], 0.0f);
    EXPECT_FLOAT_EQ(fills[3], 0.0f);
    EXPECT_FLOAT_EQ(fills[4], 0.0f);
}

// The grapple's own pouch shares the same 3/4/5-shot ladder and 30s reload as the arm weapon
// (both read suit::describe(suit).grenades/Grapple::pouch_reload through the same indirection) -- a
// full Heavy pouch (5) fills every meaningful pip.
TEST(GrenadePipFillsTest, GrappleFullHeavyPouchFillsAllFivePips) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_heavy;
    state.live.arm.item = ArmItem::k_grapple;
    state.live.arm.items_ready = suit::describe(suit::SuitType::k_heavy).grenades;
    ASSERT_EQ(suit::describe(suit::SuitType::k_heavy).grenades, 5);

    std::array<float, 5> const fills = grenadePipFills(state);
    for (float f : fills) EXPECT_FLOAT_EQ(f, 1.0f);
}

// --- hudElementSceneGateOk ---

render::HudElement elementOfType(render::HudElementType type) {
    render::HudElement e;
    e.type = type;
    return e;
}

// Every compass condition met, slice_view off; the vectors outlive the state via the fixture.
struct CompassGateTest : ::testing::Test {
    std::vector<FlagState> flags;
    HudState state;
    void SetUp() override {
        state.world_hud = true;
        state.has_player_state = true;
        state.compass_yaw_rad = 0.0;
        state.flags = &flags;
        state.slice_view = false;
    }
    bool compassOk() const {
        return hudElementSceneGateOk(state, elementOfType(render::HudElementType::k_compass));
    }
};

TEST_F(CompassGateTest, PassesWhenEveryConditionIsMetOutsideASlice) { EXPECT_TRUE(compassOk()); }

TEST_F(CompassGateTest, HiddenInASliceFrameEvenWithEveryOtherConditionMet) {
    state.slice_view = true;
    EXPECT_FALSE(compassOk());
}

TEST_F(CompassGateTest, HiddenWithoutWorldHud) {
    state.world_hud = false;
    EXPECT_FALSE(compassOk());
}

TEST_F(CompassGateTest, HiddenWithoutPlayerState) {
    state.has_player_state = false;
    EXPECT_FALSE(compassOk());
}

TEST_F(CompassGateTest, HiddenWithoutCompassYaw) {
    state.compass_yaw_rad.reset();
    EXPECT_FALSE(compassOk());
}

TEST_F(CompassGateTest, HiddenWithoutFlags) {
    state.flags = nullptr;
    EXPECT_FALSE(compassOk());
}

// The 3D renderer clears slice_view while a follow camera is active; that lives in its private
// draw path and is checked by a capture instead of a unit test:
//   1. Run the turret scene from tools/capture/advent/04/FEATURE.md with scene_replay.
//   2. ./play --replay <that recording> --capture-hud default --capture-track <a track holding
//      `pov @14100 1`>, ticks 14100 to 14300.
//   3. Frame 6 of the capture shows the minimap top-left and the compass bottom-centre.
TEST(HudElementSceneGateOkTest, MinimapIsHiddenInASliceFrame) {
    HudState state;
    state.world_hud = true;
    auto const minimap = elementOfType(render::HudElementType::k_minimap);
    state.slice_view = false;
    EXPECT_TRUE(hudElementSceneGateOk(state, minimap));
    state.slice_view = true;
    EXPECT_FALSE(hudElementSceneGateOk(state, minimap));
}

TEST(HudElementSceneGateOkTest, FpsAndPingDrawExactlyWhileTheWorldHudShows) {
    for (render::HudElementType const type :
         {render::HudElementType::k_fps, render::HudElementType::k_ping}) {
        HudState state;
        state.world_hud = true;
        EXPECT_TRUE(hudElementSceneGateOk(state, elementOfType(type)));
        state.world_hud = false;
        EXPECT_FALSE(hudElementSceneGateOk(state, elementOfType(type)));
    }
}

TEST(HudElementSceneGateOkTest, KeymapDrawsUnderAimHudWhetherOrNotTheKeysAreFollowed) {
    for (bool const followed : {false, true}) {
        HudState state;
        state.aim_hud = true;
        state.gameplay_hud = true;
        state.keymap_followed = followed;
        EXPECT_TRUE(hudElementSceneGateOk(state, elementOfType(render::HudElementType::k_keymap)))
            << "followed=" << followed;
    }
}

TEST(HudElementSceneGateOkTest, KeymapDrawsUnderGameplayHudAloneWhenTheKeysAreFollowed) {
    HudState state;
    state.aim_hud = false;
    state.gameplay_hud = true;
    state.keymap_followed = true;
    EXPECT_TRUE(hudElementSceneGateOk(state, elementOfType(render::HudElementType::k_keymap)));
}

TEST(HudElementSceneGateOkTest, KeymapHiddenUnderGameplayHudAloneWhenTheKeysAreNotFollowed) {
    HudState state;
    state.aim_hud = false;
    state.gameplay_hud = true;
    state.keymap_followed = false;
    EXPECT_FALSE(hudElementSceneGateOk(state, elementOfType(render::HudElementType::k_keymap)));
}

TEST(HudElementSceneGateOkTest, KeymapHiddenWithoutGameplayHudEvenWhenTheKeysAreFollowed) {
    HudState state;
    state.aim_hud = false;
    state.gameplay_hud = false;
    state.keymap_followed = true;
    EXPECT_FALSE(hudElementSceneGateOk(state, elementOfType(render::HudElementType::k_keymap)));
}

TEST(HudElementSceneGateOkTest, FollowedKeysDoNotWidenTheTextGate) {
    HudState state;
    state.aim_hud = false;
    state.gameplay_hud = true;
    state.keymap_followed = true;
    EXPECT_FALSE(hudElementSceneGateOk(state, elementOfType(render::HudElementType::k_text)));
}

// slice_view must not change the result of any non-minimap/compass gate, whether that gate
// passes or fails.
void expectSliceViewIrrelevant(HudState state, render::HudElement const& element) {
    state.slice_view = false;
    bool const off = hudElementSceneGateOk(state, element);
    state.slice_view = true;
    EXPECT_EQ(hudElementSceneGateOk(state, element), off);
}

// ISSUE 26-09-12-00 Fix crosshair contrast, rasterisation, placement and gate test
TEST(HudElementSceneGateOkTest, SliceViewDoesNotAffectPanelBarCrosshairOrScore) {
    MatchHudView match;
    match.show = true;
    for (bool on : {false, true}) {
        HudState state;
        state.gameplay_hud = on;
        state.aim_hud = on;
        state.crosshair_hud = on;
        state.world_hud = on;
        state.match = &match;
        expectSliceViewIrrelevant(state, elementOfType(render::HudElementType::k_panel));
        expectSliceViewIrrelevant(state, elementOfType(render::HudElementType::k_bar));
        expectSliceViewIrrelevant(state, elementOfType(render::HudElementType::k_crosshair));
        expectSliceViewIrrelevant(state, elementOfType(render::HudElementType::k_score));
        if (on) {
            state.slice_view = true;
            EXPECT_TRUE(
                hudElementSceneGateOk(state, elementOfType(render::HudElementType::k_panel)));
            EXPECT_TRUE(hudElementSceneGateOk(state, elementOfType(render::HudElementType::k_bar)));
            EXPECT_TRUE(
                hudElementSceneGateOk(state, elementOfType(render::HudElementType::k_crosshair)));
            EXPECT_TRUE(
                hudElementSceneGateOk(state, elementOfType(render::HudElementType::k_score)));
        }
    }
}

TEST(HudElementSceneGateOkTest, QueueNeedsAShownSpectatingMatchView) {
    render::HudElement const queue = elementOfType(render::HudElementType::k_queue);
    HudState state;
    EXPECT_FALSE(hudElementSceneGateOk(state, queue)) << "no match view";
    MatchHudView match;
    match.show = true;
    match.spectating = true;
    state.match = &match;
    EXPECT_TRUE(hudElementSceneGateOk(state, queue));
    match.show = false;
    EXPECT_FALSE(hudElementSceneGateOk(state, queue)) << "match not shown";
    match.show = true;
    match.spectating = false;
    EXPECT_FALSE(hudElementSceneGateOk(state, queue)) << "not spectating";
}

// The round banner and the match strip show to players and watchers alike, dead or alive, while
// the match view is shown, and never without one.
TEST(HudElementSceneGateOkTest, BannerAndMatchStripNeedOnlyAShownMatchView) {
    for (render::HudElementType const type :
         {render::HudElementType::k_banner, render::HudElementType::k_match_strip}) {
        render::HudElement const element = elementOfType(type);
        HudState state;
        EXPECT_FALSE(hudElementSceneGateOk(state, element)) << "no match view";
        MatchHudView match;
        match.show = true;
        state.match = &match;
        EXPECT_TRUE(hudElementSceneGateOk(state, element)) << "no gameplay or world HUD needed";
        match.show = false;
        EXPECT_FALSE(hudElementSceneGateOk(state, element)) << "match not shown";
    }
}

// The O and D boxes show in play and in the free-flying spectator layout, whatever their team.
TEST(HudElementSceneGateOkTest, VoiceTimersNeedTheGameplayHudOrTheSpectatorLayoutsWorldHud) {
    for (std::uint8_t team = 0; team <= render::k_hud_max_team; ++team) {
        render::HudElement timers = elementOfType(render::HudElementType::k_voice_timers);
        timers.team = team;
        for (bool const gameplay : {false, true}) {
            for (bool const world : {false, true}) {
                for (bool const spectator : {false, true}) {
                    HudState state;
                    state.gameplay_hud = gameplay;
                    state.world_hud = world;
                    state.spectator_layout = spectator;
                    EXPECT_EQ(hudElementSceneGateOk(state, timers),
                              gameplay || (world && spectator))
                        << "team=" << int{team} << " gameplay=" << gameplay << " world=" << world
                        << " spectator=" << spectator;
                }
            }
        }
    }
}

}  // namespace
}  // namespace unbound
