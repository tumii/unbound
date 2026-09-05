#include "src/unbound/app/tutorial_boss.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>

#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/tutorial_course.hpp"
#include "src/unbound/physics/weapon_table.hpp"

// app/tutorial_boss.hpp's bossInput: the launch -> fall -> volley -> launch state machine, its
// shot timing/order, aim, and the "never moves/skis/throws/melees" + determinism guarantees, all
// per the header's own \detail.
namespace unbound::app {
namespace {

std::int32_t cooldownTicks(WeaponType weapon) {
    return static_cast<std::int32_t>(weaponSpec(weapon).fire_cooldown.numerical_value_in(ns) /
                                     k_physics_tick_ns);
}

PlayerState makeBoss() {
    PlayerState boss;
    boss.suit_type = SuitType::k_heavy;
    boss.weapons = tutorial::bossLoadout().weapons;
    boss.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    boss.prev_position = boss.position;
    boss.grounded = false;
    return boss;
}

// -- Launch stage: jump only on the first tick, jet held throughout, thrust_z == 1 -------------

TEST(BossInputTest, LaunchStageJumpsOnceThenJetsForItsWholeDuration) {
    PlayerState boss = makeBoss();
    BossScript script;
    TickPoint const now = tickFromNanos(0);

    PlayerInputState const first = bossInput(boss, std::nullopt, now, &script);
    EXPECT_TRUE(first.jump_pressed);
    EXPECT_TRUE(first.jet_held);
    EXPECT_EQ(first.thrust_z, 1);

    for (int t = 1; t < k_boss_launch_ticks; ++t) {
        PlayerInputState const in = bossInput(boss, std::nullopt, now, &script);
        EXPECT_FALSE(in.jump_pressed) << "tick " << t;
        EXPECT_TRUE(in.jet_held) << "tick " << t;
        EXPECT_EQ(in.thrust_z, 1) << "tick " << t;
    }
}

// -- Fall stage: nothing held while airborne, grounded transitions to k_volley -----------------

TEST(BossInputTest, LaunchEndsInFallWithNothingHeldUntilGrounded) {
    PlayerState boss = makeBoss();
    BossScript script;
    TickPoint const now = tickFromNanos(0);
    for (int t = 0; t < k_boss_launch_ticks; ++t) {
        (void)bossInput(boss, std::nullopt, now, &script);
    }

    // The tick the launch duration elapses: falls, nothing held, while still airborne.
    boss.grounded = false;
    PlayerInputState const falling = bossInput(boss, std::nullopt, now, &script);
    EXPECT_FALSE(falling.jump_pressed);
    EXPECT_FALSE(falling.jet_held);
    EXPECT_EQ(falling.thrust_z, 0);
    EXPECT_FALSE(falling.fire_pressed);
    EXPECT_EQ(script.stage, BossStage::k_fall);

    // Stays that way for as long as it's airborne.
    for (int t = 0; t < 10; ++t) {
        PlayerInputState const in = bossInput(boss, std::nullopt, now, &script);
        EXPECT_FALSE(in.jump_pressed) << t;
        EXPECT_FALSE(in.jet_held) << t;
        EXPECT_FALSE(in.fire_pressed) << t;
    }
    EXPECT_EQ(script.stage, BossStage::k_fall);
}

// -- Volley stage: settle, then one shot per cooldown+gap wait, in k_boss_volley_slots order,
// then back to k_launch. -------------------------------------------------------------------

TEST(BossInputTest, VolleyFiresFourShotsInOrderWithTheDocumentedWaitsThenRelaunches) {
    PlayerState boss = makeBoss();
    BossScript script;
    TickPoint const now = tickFromNanos(0);
    for (int t = 0; t < k_boss_launch_ticks; ++t) {
        (void)bossInput(boss, std::nullopt, now, &script);
    }
    boss.grounded = false;
    (void)bossInput(boss, std::nullopt, now, &script);  // enters k_fall

    boss.grounded = true;
    // Drives one more tick and returns whether it fired this tick.
    auto const drive_one_tick = [&]() {
        PlayerInputState const in = bossInput(boss, std::nullopt, now, &script);
        return in;
    };

    for (std::size_t shot_index = 0; shot_index < k_boss_volley_slots.size(); ++shot_index) {
        std::uint8_t const expected_slot = k_boss_volley_slots[shot_index];
        std::int32_t const expected_wait_ticks =
            shot_index == 0 ? k_boss_settle_ticks
                            : cooldownTicks(boss.weapons[k_boss_volley_slots[shot_index - 1]]) +
                                  k_boss_volley_gap_ticks;
        // expected_wait_ticks non-firing ticks, then the (expected_wait_ticks + 1)-th fires.
        for (std::int32_t t = 0; t < expected_wait_ticks; ++t) {
            PlayerInputState const in = drive_one_tick();
            EXPECT_FALSE(in.fire_pressed) << "shot " << shot_index << " tick " << t;
            EXPECT_EQ(in.desired_slot, expected_slot) << "shot " << shot_index << " tick " << t;
        }
        PlayerInputState const fired = drive_one_tick();
        EXPECT_TRUE(fired.fire_pressed) << "shot " << shot_index;
        EXPECT_TRUE(fired.fire_held) << "shot " << shot_index;
        EXPECT_EQ(fired.desired_slot, expected_slot) << "shot " << shot_index;
    }

    // The fourth shot's own call already reset the script to k_launch; the very next tick
    // relaunches (jump_pressed on a fresh stage_ticks == 0).
    PlayerInputState const relaunch = drive_one_tick();
    EXPECT_TRUE(relaunch.jump_pressed);
    EXPECT_TRUE(relaunch.jet_held);
    EXPECT_EQ(script.stage, BossStage::k_launch);
}

// -- Never moves/skis/throws/melees, at any stage -----------------------------------------------

TEST(BossInputTest, NeverMovesSkisThrowsOrMeleesAcrossEveryStage) {
    PlayerState boss = makeBoss();
    BossScript script;
    TickPoint const now = tickFromNanos(0);
    auto const check_passive = [](PlayerInputState const& in, char const* where) {
        EXPECT_FALSE(in.move_left) << where;
        EXPECT_FALSE(in.move_right) << where;
        EXPECT_FALSE(in.ski_held) << where;
        EXPECT_FALSE(in.throw_held) << where;
        EXPECT_FALSE(in.melee_pressed) << where;
    };
    for (int t = 0; t < k_boss_launch_ticks; ++t) {
        check_passive(bossInput(boss, std::nullopt, now, &script), "launch");
    }
    boss.grounded = false;
    check_passive(bossInput(boss, std::nullopt, now, &script), "fall-transition");
    check_passive(bossInput(boss, std::nullopt, now, &script), "fall");
    boss.grounded = true;
    for (int t = 0; t < 400; ++t) {
        check_passive(bossInput(boss, std::nullopt, now, &script), "volley");
    }
}

// -- Aim: yawToQuantum(atan2) toward the target, or 100 m to the boss's -x with no target -------

TEST(BossInputTest, AimYawZeroTowardPlusXTarget) {
    PlayerState boss = makeBoss();
    BossScript script;
    Vec3Point<ExactLength> const target{50000 * mm, 0 * mm, 0 * mm};
    PlayerInputState const in = bossInput(boss, target, tickFromNanos(0), &script);
    EXPECT_EQ(in.view_yaw, 0);
    EXPECT_EQ(in.view_pitch, 0);
}

TEST(BossInputTest, AimYawHalfTurnTowardMinusXTarget) {
    PlayerState boss = makeBoss();
    BossScript script;
    Vec3Point<ExactLength> const target{-50000 * mm, 0 * mm, 0 * mm};
    PlayerInputState const in = bossInput(boss, target, tickFromNanos(0), &script);
    EXPECT_EQ(in.view_yaw, 32768);
}

TEST(BossInputTest, NoTargetFallsBackToTheMinusXDirection) {
    PlayerState boss = makeBoss();
    BossScript script;
    PlayerInputState const in = bossInput(boss, std::nullopt, tickFromNanos(0), &script);
    EXPECT_EQ(in.view_yaw, 32768);
}

// -- Determinism: the same (boss, target, now, *script) sequence gives the same inputs ----------

TEST(BossInputTest, TwoScriptsFedTheIdenticalSequenceAgreeAtEveryTick) {
    PlayerState boss = makeBoss();
    BossScript script_a;
    BossScript script_b;
    TickPoint const now = tickFromNanos(0);
    for (int t = 0; t < 500; ++t) {
        boss.grounded = (t / 37) % 2 == 0;  // an arbitrary but IDENTICAL sequence for both
        PlayerInputState const a = bossInput(boss, std::nullopt, now, &script_a);
        PlayerInputState const b = bossInput(boss, std::nullopt, now, &script_b);
        EXPECT_EQ(a.jump_pressed, b.jump_pressed) << t;
        EXPECT_EQ(a.jet_held, b.jet_held) << t;
        EXPECT_EQ(a.thrust_z, b.thrust_z) << t;
        EXPECT_EQ(a.fire_pressed, b.fire_pressed) << t;
        EXPECT_EQ(a.desired_slot, b.desired_slot) << t;
        EXPECT_EQ(a.view_yaw, b.view_yaw) << t;
        EXPECT_EQ(script_a.stage, script_b.stage) << t;
        EXPECT_EQ(script_a.stage_ticks, script_b.stage_ticks) << t;
        EXPECT_EQ(script_a.shot, script_b.shot) << t;
        EXPECT_EQ(script_a.wait_ticks, script_b.wait_ticks) << t;
    }
}

}  // namespace
}  // namespace unbound::app
