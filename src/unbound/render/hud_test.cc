#include "src/unbound/render/hud.hpp"

#include <gtest/gtest.h>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "unbound/common/suit/suits.hpp"

// grenadePipFills only -- drawHudLayout/drawPlayerDebugPanel are ImGui drawers exercised by
// playtest instead (see the plan's Test contract).
namespace unbound {
namespace {

TEST(GrenadePipFillsTest, AFullLightPouchFillsExactlyItsThreeOwnPipsAndNoMore) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_light;
    state.grenades_ready = suit::describe(suit::SuitType::k_light).grenades;
    state.grenade_reload_remaining_ns = 0 * ns;

    std::array<float, 5> const fills = grenadePipFills(state);
    EXPECT_FLOAT_EQ(fills[0], 1.0f);
    EXPECT_FLOAT_EQ(fills[1], 1.0f);
    EXPECT_FLOAT_EQ(fills[2], 1.0f);
    EXPECT_FLOAT_EQ(fills[3], 0.0f);
    EXPECT_FLOAT_EQ(fills[4], 0.0f);
}

// ready 1 of 3, 2.5s left of the 10s reload: the refilling pip reads
// 1 - 2.5/10 = 0.75, per grenadePipFills' own doc comment.
TEST(GrenadePipFillsTest, OneReadyWithTwoPointFiveSecondsLeftShowsSeventyFivePercentOnTheNextPip) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_light;
    state.grenades_ready = 1;
    state.grenade_reload_remaining_ns = 2'500'000'000 * ns;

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
    state.suit_type = suit::SuitType::k_light;
    state.grenades_ready = 0;
    state.grenade_reload_remaining_ns =
        4'000'000'000 * ns;  // 60% of the way to k_grenade_reload_ns

    std::array<float, 5> const fills = grenadePipFills(state);
    EXPECT_NEAR(fills[0], 0.6f, 1e-6f);
    EXPECT_FLOAT_EQ(fills[1], 0.0f);
    EXPECT_FLOAT_EQ(fills[2], 0.0f);
    EXPECT_FLOAT_EQ(fills[3], 0.0f);
    EXPECT_FLOAT_EQ(fills[4], 0.0f);
}

// A full pouch never shows a refill pip, even at index == grenades_ready --
// "including i == state.grenades_ready on a full pouch -> 0.0" per the doc.
TEST(GrenadePipFillsTest, AFullPouchNeverShowsARefillPipEvenIfTheTimerIsStale) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_heavy;
    state.grenades_ready = suit::describe(suit::SuitType::k_heavy).grenades;
    state.grenade_reload_remaining_ns = 1'000'000'000 * ns;  // stale/leftover, must be ignored

    std::array<float, 5> const fills = grenadePipFills(state);
    for (std::size_t i = 0; i < suit::describe(suit::SuitType::k_heavy).grenades; ++i) {
        EXPECT_FLOAT_EQ(fills[i], 1.0f) << "pip " << i;
    }
}

// A Heavy suit's pouch (5) uses every pip -- unlike Light's 3, no trailing 0
// is meaningful.
TEST(GrenadePipFillsTest, HeavysFivePipsAreAllMeaningfulWhenReady) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_heavy;
    state.grenades_ready = suit::describe(suit::SuitType::k_heavy).grenades;
    ASSERT_EQ(suit::describe(suit::SuitType::k_heavy).grenades, 5);

    std::array<float, 5> const fills = grenadePipFills(state);
    for (float f : fills) EXPECT_FLOAT_EQ(f, 1.0f);
}

// PLAN-deployables: grenadePipFills reads armCapacity/armReloadNs by arm_item, not a fixed
// grenade-only formula -- the protector's own 1-pip, 50s pouch.
TEST(GrenadePipFillsTest, ProtectorHalfwayThroughItsFiftySecondReloadShowsFiftyPercentOnPipZero) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_heavy;
    state.arm_item = ArmItem::k_protector_turret;
    state.grenades_ready = 0;
    state.grenade_reload_remaining_ns =
        (armReloadNs(ArmItem::k_protector_turret).numerical_value_in(ns) / 2) * ns;

    std::array<float, 5> const fills = grenadePipFills(state);
    EXPECT_NEAR(fills[0], 0.5f, 1e-6f);
    EXPECT_FLOAT_EQ(fills[1], 0.0f);
    EXPECT_FLOAT_EQ(fills[2], 0.0f);
    EXPECT_FLOAT_EQ(fills[3], 0.0f);
    EXPECT_FLOAT_EQ(fills[4], 0.0f);
}

// PLAN-arm-alternatives: the arm-weapon (railgun) and grapple pouches read through the same
// armCapacity/armReloadNs indirection as the protector above -- a Light's 3-shot pouch, 1/3
// ready, 15s into the 30s k_railgun_reload_ns refill -> pip 1 at 1 - 15/30 = 0.5.
TEST(GrenadePipFillsTest,
     ArmWeaponOneReadyFifteenSecondsIntoTheThirtySecondReloadShowsHalfOnPipOne) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_light;
    state.arm_item = ArmItem::k_weapon;
    state.grenades_ready = 1;
    state.grenade_reload_remaining_ns =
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
    state.suit_type = suit::SuitType::k_heavy;
    state.arm_item = ArmItem::k_grapple;
    state.grenades_ready = suit::describe(suit::SuitType::k_heavy).grenades;
    ASSERT_EQ(suit::describe(suit::SuitType::k_heavy).grenades, 5);

    std::array<float, 5> const fills = grenadePipFills(state);
    for (float f : fills) EXPECT_FLOAT_EQ(f, 1.0f);
}

}  // namespace
}  // namespace unbound
