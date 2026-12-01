/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/tutorial/boss.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/tutorial/course.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/tuning.hpp"

// tutorial/boss.hpp's bossInput: the launch -> fall -> volley -> launch state machine, its
// shot timing/order and target-behind alternation, aim (including that aim_target itself is set,
// not just view_yaw), and the "never moves/skis/melees, never throws with the target in front" +
// determinism guarantees, all per the header's own \detail.
namespace unbound::tutorial {
namespace {

// A default-constructed agent with the Light suit's own energy/armor maxima and a full arm pouch
// -- what a spawn factory gives a fresh body (PlayerState itself defaults all three to 0).
PlayerState freshAgent() {
    PlayerState state;
    state.live.vitals.energy = suit::describe(state.spawn.suit_type).energy;
    state.live.vitals.armor = suit::describe(state.spawn.suit_type).armor;
    state.live.arm.items_ready = suit::describe(state.spawn.suit_type).grenades;
    return state;
}

std::int32_t cooldownTicks(weapon::WeaponType weapon) {
    return static_cast<std::int32_t>(weapon::describe(weapon).cooldown.numerical_value_in(ns) /
                                     k_physics_tick_ns);
}

std::int32_t armSpinupTicks() {
    return static_cast<std::int32_t>(k_arm_spinup_ns.numerical_value_in(ns) / k_physics_tick_ns);
}

PlayerState makeBoss() {
    PlayerState boss = freshAgent();
    boss.spawn.suit_type = suit::SuitType::k_heavy;
    boss.spawn.loadout.weapons = tutorial::bossLoadout().weapons;
    boss.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    boss.live.body.prev_position = boss.live.body.position;
    boss.live.body.grounded = false;
    return boss;
}

// -- Launch stage: jump only on the first tick, jet held throughout, thrust_z == 1 -------------

TEST(BossInputTest, LaunchStageJumpsOnceThenJetsForItsWholeDuration) {
    PlayerState boss = makeBoss();
    BossScript script;
    TickPoint const now = tickFromNanos(0);

    PlayerInputState const first = bossInput(boss, std::nullopt, now, &script);
    EXPECT_TRUE(first.intents.jump_pressed);
    EXPECT_TRUE(first.controls.jet_held);
    EXPECT_EQ(first.controls.thrust_z, 1);

    for (int t = 1; t < k_boss_launch_ticks; ++t) {
        PlayerInputState const in = bossInput(boss, std::nullopt, now, &script);
        EXPECT_FALSE(in.intents.jump_pressed) << "tick " << t;
        EXPECT_TRUE(in.controls.jet_held) << "tick " << t;
        EXPECT_EQ(in.controls.thrust_z, 1) << "tick " << t;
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
    boss.live.body.grounded = false;
    PlayerInputState const falling = bossInput(boss, std::nullopt, now, &script);
    EXPECT_FALSE(falling.intents.jump_pressed);
    EXPECT_FALSE(falling.controls.jet_held);
    EXPECT_EQ(falling.controls.thrust_z, 0);
    EXPECT_FALSE(falling.intents.fire_pressed);
    EXPECT_EQ(script.stage, BossStage::k_fall);

    // Stays that way for as long as it's airborne.
    for (int t = 0; t < 10; ++t) {
        PlayerInputState const in = bossInput(boss, std::nullopt, now, &script);
        EXPECT_FALSE(in.intents.jump_pressed) << t;
        EXPECT_FALSE(in.controls.jet_held) << t;
        EXPECT_FALSE(in.intents.fire_pressed) << t;
    }
    EXPECT_EQ(script.stage, BossStage::k_fall);
}

// -- Volley stage: settle, then one shot per cooldown+gap wait, in k_boss_volley_slots order,
// then back to k_launch. -------------------------------------------------------------------

TEST(BossInputTest, VolleyFiresTheVolleySlotsInOrderWithTheDocumentedWaitsThenRelaunches) {
    PlayerState boss = makeBoss();
    BossScript script;
    TickPoint const now = tickFromNanos(0);
    for (int t = 0; t < k_boss_launch_ticks; ++t) {
        (void)bossInput(boss, std::nullopt, now, &script);
    }
    boss.live.body.grounded = false;
    (void)bossInput(boss, std::nullopt, now, &script);  // enters k_fall

    boss.live.body.grounded = true;
    // Drives one more tick and returns whether it fired this tick.
    auto const drive_one_tick = [&]() {
        PlayerInputState const in = bossInput(boss, std::nullopt, now, &script);
        return in;
    };

    for (std::size_t shot_index = 0; shot_index < k_boss_volley_slots.size(); ++shot_index) {
        std::uint8_t const expected_slot = k_boss_volley_slots[shot_index];
        std::int32_t const expected_wait_ticks =
            shot_index == 0
                ? k_boss_settle_ticks
                : cooldownTicks(boss.spawn.loadout.weapons[k_boss_volley_slots[shot_index - 1]]) +
                      k_boss_volley_gap_ticks;
        // expected_wait_ticks non-firing ticks, then the (expected_wait_ticks + 1)-th fires.
        for (std::int32_t t = 0; t < expected_wait_ticks; ++t) {
            PlayerInputState const in = drive_one_tick();
            EXPECT_FALSE(in.intents.fire_pressed) << "shot " << shot_index << " tick " << t;
            EXPECT_EQ(in.intents.select_slot, expected_slot)
                << "shot " << shot_index << " tick " << t;
        }
        PlayerInputState const fired = drive_one_tick();
        EXPECT_TRUE(fired.intents.fire_pressed) << "shot " << shot_index;
        EXPECT_TRUE(fired.controls.fire_held) << "shot " << shot_index;
        EXPECT_EQ(fired.intents.select_slot, expected_slot) << "shot " << shot_index;
    }

    // The last shot's own call already reset the script to k_launch; the very next tick
    // relaunches (jump_pressed on a fresh stage_ticks == 0).
    PlayerInputState const relaunch = drive_one_tick();
    EXPECT_TRUE(relaunch.intents.jump_pressed);
    EXPECT_TRUE(relaunch.controls.jet_held);
    EXPECT_EQ(script.stage, BossStage::k_launch);
}

// Drives `boss`/`script` through launch + fall (a fixed, arbitrary target throughout, since aim
// never affects the launch/fall stages) and leaves the boss grounded, `script` freshly entered
// into `BossStage::k_volley` (shot 0, wait_ticks == k_boss_settle_ticks).
void driveToGroundedVolley(PlayerState* boss, BossScript* script, TickPoint now) {
    boss->live.body.grounded = false;
    for (int t = 0; t < k_boss_launch_ticks; ++t) {
        (void)bossInput(*boss, std::nullopt, now, script);
    }
    (void)bossInput(*boss, std::nullopt, now, script);  // enters k_fall
    boss->live.body.grounded = true;
}

// -- Volley stage, target behind ----------------------------------------------------------------

// The boss shoots toward a target behind him, not only forwards:
// bossInput must write the aim into `input.controls.aim_target` -- the field
// spawnFiredProjectile/spawnThrownProjectile launch a shot's direction from -- not only use it to
// derive `view_yaw`; otherwise every shot flies toward the struct default (the world origin)
// regardless of the real target. Pinned at every stage, not just the volley, since the aim
// computation is shared by all of them.
TEST(BossInputTest, AimTargetIsAlwaysSetToTheRealTargetNotLeftAtTheStructDefault) {
    PlayerState boss = makeBoss();
    boss.live.body.position = Vec3Point<ExactLength>{20000 * mm, 5000 * mm, 0 * mm};
    BossScript script;
    TickPoint const now = tickFromNanos(0);
    Vec3Point<ExactLength> const target{-30000 * mm, 12000 * mm, 0 * mm};

    PlayerInputState const during_launch = bossInput(boss, target, now, &script);
    EXPECT_EQ(during_launch.controls.aim_target->x, target.x);
    EXPECT_EQ(during_launch.controls.aim_target->y, target.y);

    driveToGroundedVolley(&boss, &script, now);
    PlayerInputState const during_volley = bossInput(boss, target, now, &script);
    EXPECT_EQ(during_volley.controls.aim_target->x, target.x);
    EXPECT_EQ(during_volley.controls.aim_target->y, target.y);
}

// Finding 6's new behaviour: a target behind the boss (positive x delta, the opposite side from
// the no-target fallback's -x direction) makes the volley alternate the arm's grenade throw
// (shot parity 0, 2) with the sidearm/shotgun (shot parity 1, 3) instead of the documented
// mortar/disc/grenade-launcher/shotgun order, pinned to InventorySlot::k_weapon_1 throughout, and
// still relaunches (jump/jet bobbing) after the fourth action.
TEST(BossInputTest, VolleyWithTargetBehindAlternatesGrenadeThrowAndShotgunFire) {
    PlayerState boss = makeBoss();
    BossScript script;
    TickPoint const now = tickFromNanos(0);
    Vec3Point<ExactLength> const target_behind{50000 * mm, 0 * mm, 0 * mm};  // +x: behind
    driveToGroundedVolley(&boss, &script, now);

    auto const drive_one_tick = [&]() { return bossInput(boss, target_behind, now, &script); };

    struct Action {
        bool throws;
        std::int32_t wait_ticks;
    };
    std::array<Action, 4> const actions = {{
        {true, k_boss_settle_ticks},
        {false, armSpinupTicks() + k_boss_volley_gap_ticks},
        {true, cooldownTicks(weapon::WeaponType::k_shotgun) + k_boss_volley_gap_ticks},
        {false, armSpinupTicks() + k_boss_volley_gap_ticks},
    }};
    for (std::size_t i = 0; i < actions.size(); ++i) {
        for (std::int32_t t = 0; t < actions[i].wait_ticks; ++t) {
            PlayerInputState const in = drive_one_tick();
            EXPECT_FALSE(in.intents.throw_held) << "action " << i << " tick " << t;
            EXPECT_FALSE(in.intents.fire_pressed) << "action " << i << " tick " << t;
            EXPECT_EQ(in.intents.select_slot, k_boss_sidearm_slot)
                << "action " << i << " tick " << t;
        }
        PlayerInputState const acted = drive_one_tick();
        EXPECT_EQ(acted.intents.select_slot, k_boss_sidearm_slot) << "action " << i;
        if (actions[i].throws) {
            EXPECT_TRUE(acted.intents.throw_held) << "action " << i;
            EXPECT_FALSE(acted.intents.fire_pressed) << "action " << i;
        } else {
            EXPECT_FALSE(acted.intents.throw_held) << "action " << i;
            EXPECT_TRUE(acted.intents.fire_pressed) << "action " << i;
            EXPECT_TRUE(acted.controls.fire_held) << "action " << i;
        }
    }

    PlayerInputState const relaunch = drive_one_tick();
    EXPECT_TRUE(relaunch.intents.jump_pressed);
    EXPECT_TRUE(relaunch.controls.jet_held);
    EXPECT_EQ(script.stage, BossStage::k_launch);
}

// Integration check (real stepWorld, not just bossInput in isolation): the behind-target branch's
// sidearm action actually fires the shotgun bossLoadout() carries in InventorySlot::k_weapon_1 --
// a pellet volley, all weapon::ProjectileType::k_bullet_light (the shotgun's own catalogue row,
// unbound/common/weapon/weapon_table.hpp), the unique signature of simultaneous same-kind
// projectiles from one
// fire_requested tick gives among every weapon in bossLoadout().
TEST(BossInputTest, TargetBehindActuallyFiresTheShotgunThroughRealStepWorld) {
    GameMap const map = flatFloor();
    PlayerState boss = makeBoss();
    boss.spawn.agent_id = 1;
    BossScript script;
    TickPoint const now = tickFromNanos(0);
    driveToGroundedVolley(&boss, &script, now);

    WorldState world;
    world.agents = {boss};
    Vec3Point<ExactLength> const target_behind{5000 * mm, 0 * mm, 0 * mm};  // +x: behind

    bool found_shotgun_volley = false;
    for (int t = 0; t < 400 && !found_shotgun_volley; ++t) {
        PlayerInputState const in = bossInput(world.agents[0], target_behind, now, &script);
        WorldInput input;
        input.agent_inputs = {in};
        world = stepWorld(world, input, map);
        int chaingun_round_count = 0;
        for (ProjectileState const& p : world.projectiles) {
            if (projectileBody(p) == weapon::ProjectileType::k_bullet_light) ++chaingun_round_count;
        }
        if (chaingun_round_count ==
            weapon::describe(weapon::WeaponType::k_shotgun).firing.pellets) {
            found_shotgun_volley = true;
        }
    }
    EXPECT_TRUE(found_shotgun_volley)
        << "the boss's behind-target branch never fired a shotgun volley";
}

// Finding 6's own contract: a target in front runs the k_boss_volley_slots volley, never
// throwing -- pinned with an explicit (not std::nullopt) in-front target, complementing
// VolleyFiresTheVolleySlotsInOrderWithTheDocumentedWaitsThenRelaunches's std::nullopt coverage.
TEST(BossInputTest, VolleyWithTargetInFrontRunsTheVolleySlots) {
    PlayerState boss = makeBoss();
    BossScript script;
    TickPoint const now = tickFromNanos(0);
    Vec3Point<ExactLength> const target_in_front{-50000 * mm, 0 * mm, 0 * mm};  // -x: in front
    driveToGroundedVolley(&boss, &script, now);

    auto const drive_one_tick = [&]() { return bossInput(boss, target_in_front, now, &script); };
    for (std::size_t shot_index = 0; shot_index < k_boss_volley_slots.size(); ++shot_index) {
        std::uint8_t const expected_slot = k_boss_volley_slots[shot_index];
        std::int32_t const expected_wait_ticks =
            shot_index == 0
                ? k_boss_settle_ticks
                : cooldownTicks(boss.spawn.loadout.weapons[k_boss_volley_slots[shot_index - 1]]) +
                      k_boss_volley_gap_ticks;
        for (std::int32_t t = 0; t < expected_wait_ticks; ++t) {
            PlayerInputState const in = drive_one_tick();
            EXPECT_FALSE(in.intents.throw_held) << "shot " << shot_index << " tick " << t;
            EXPECT_EQ(in.intents.select_slot, expected_slot)
                << "shot " << shot_index << " tick " << t;
        }
        PlayerInputState const fired = drive_one_tick();
        EXPECT_TRUE(fired.intents.fire_pressed) << "shot " << shot_index;
        EXPECT_FALSE(fired.intents.throw_held) << "shot " << shot_index;
        EXPECT_EQ(fired.intents.select_slot, expected_slot) << "shot " << shot_index;
    }
}

// Boundary: the header documents "target in front (delta.x <= 0, matching the no-target fallback
// direction)" -- delta.x exactly 0 must still count as in front (the front volley's own weapon
// order, never a throw), not fall on the behind side of the comparison.
TEST(BossInputTest, VolleyTreatsExactlyZeroXDeltaAsInFront) {
    PlayerState boss = makeBoss();  // position (0, 0, 0)
    BossScript script;
    TickPoint const now = tickFromNanos(0);
    driveToGroundedVolley(&boss, &script, now);
    Vec3Point<ExactLength> const target{0 * mm, 30000 * mm, 0 * mm};  // delta.x == 0 exactly

    for (std::int32_t t = 0; t < k_boss_settle_ticks; ++t) {
        PlayerInputState const in = bossInput(boss, target, now, &script);
        EXPECT_FALSE(in.intents.throw_held) << t;
        EXPECT_EQ(in.intents.select_slot, k_boss_volley_slots[0]) << t;
    }
    PlayerInputState const shot0 = bossInput(boss, target, now, &script);
    EXPECT_TRUE(shot0.intents.fire_pressed);
    EXPECT_FALSE(shot0.intents.throw_held);
    EXPECT_EQ(shot0.intents.select_slot, k_boss_volley_slots[0]);
}

// A target that walks around the boss mid-volley is followed on its
// very next shot -- the front/behind decision is re-read every tick from the CURRENT target, not
// latched at BossStage::k_volley entry (or at each shot's own start). Starts in front (shot 0 runs
// the front volley's own first slot); the target then steps behind before shot 1's wait elapses,
// and shot 1 must react as the behind branch would (fire off k_boss_sidearm_slot, never the front
// volley's own medium slot), even though shot 0 ran under the front script. Shot 2 (even parity,
// target still behind) must then throw, continuing the alternation from the point the target
// moved, not from wherever the original (front) script would have been.
TEST(BossInputTest, VolleyFollowsATargetSideChangeOnItsVeryNextShot) {
    PlayerState boss = makeBoss();
    BossScript script;
    TickPoint const now = tickFromNanos(0);
    driveToGroundedVolley(&boss, &script, now);

    Vec3Point<ExactLength> target{-50000 * mm, 0 * mm, 0 * mm};  // in front
    auto const drive_one_tick = [&]() { return bossInput(boss, target, now, &script); };

    for (std::int32_t t = 0; t < k_boss_settle_ticks; ++t) {
        PlayerInputState const in = drive_one_tick();
        EXPECT_EQ(in.intents.select_slot, k_boss_volley_slots[0]) << t;
        EXPECT_FALSE(in.intents.throw_held) << t;
    }
    PlayerInputState const shot0 = drive_one_tick();
    EXPECT_TRUE(shot0.intents.fire_pressed);
    EXPECT_FALSE(shot0.intents.throw_held);
    EXPECT_EQ(shot0.intents.select_slot, k_boss_volley_slots[0]);
    ASSERT_EQ(script.shot, 1);

    // The target steps behind before shot 1's wait elapses.
    target = Vec3Point<ExactLength>{50000 * mm, 0 * mm, 0 * mm};
    std::int32_t const wait1 =
        cooldownTicks(boss.spawn.loadout.weapons[k_boss_volley_slots[0]]) + k_boss_volley_gap_ticks;
    for (std::int32_t t = 0; t < wait1; ++t) {
        PlayerInputState const in = drive_one_tick();
        EXPECT_EQ(in.intents.select_slot, k_boss_sidearm_slot)
            << "select_slot follows the target immediately, even mid-wait: tick " << t;
        EXPECT_FALSE(in.intents.throw_held) << t;
    }
    // Shot 1 (odd parity): the behind branch's own "fire" half -- shotgun off the sidearm slot --
    // even though shot 0 ran under the front script.
    PlayerInputState const shot1 = drive_one_tick();
    EXPECT_TRUE(shot1.intents.fire_pressed);
    EXPECT_FALSE(shot1.intents.throw_held);
    EXPECT_EQ(shot1.intents.select_slot, k_boss_sidearm_slot);
    EXPECT_NE(shot1.intents.select_slot, k_boss_volley_slots[1])
        << "must not run the front volley's own slot once the target has moved behind";
    ASSERT_EQ(script.shot, 2);

    // Shot 2 (even parity), target still behind: throws, continuing the behind alternation. The
    // wait before it follows shot 1's OWN cooldown (a shotgun fire), not the arm's spinup.
    std::int32_t const wait2 =
        cooldownTicks(boss.spawn.loadout.weapons[k_boss_sidearm_slot]) + k_boss_volley_gap_ticks;
    for (std::int32_t t = 0; t < wait2; ++t) {
        PlayerInputState const in = drive_one_tick();
        EXPECT_FALSE(in.intents.throw_held) << t;
    }
    PlayerInputState const shot2 = drive_one_tick();
    EXPECT_TRUE(shot2.intents.throw_held);
    EXPECT_FALSE(shot2.intents.fire_pressed);
}

// A target in front gets exactly the k_boss_volley_slots shots, in order,
// then a relaunch -- and never the sidearm (shotgun) when it is not one of those slots.
TEST(BossInputTest, InFrontVolleyFiresExactlyTheVolleySlotsAndNeverTheSidearm) {
    PlayerState boss = makeBoss();
    BossScript script;
    TickPoint const now = tickFromNanos(0);
    Vec3Point<ExactLength> const target_in_front{-50000 * mm, 0 * mm, 0 * mm};
    driveToGroundedVolley(&boss, &script, now);  // grounded; the next call enters the volley

    bool const sidearm_listed = std::find(k_boss_volley_slots.begin(), k_boss_volley_slots.end(),
                                          k_boss_sidearm_slot) != k_boss_volley_slots.end();
    std::vector<std::uint8_t> fired_slots;
    bool volley_seen = false;
    for (int t = 0; t < 10000 && !(volley_seen && script.stage != BossStage::k_volley); ++t) {
        PlayerInputState const in = bossInput(boss, target_in_front, now, &script);
        volley_seen = volley_seen || script.stage == BossStage::k_volley;
        if (!sidearm_listed) EXPECT_NE(in.intents.select_slot, k_boss_sidearm_slot) << t;
        if (in.intents.fire_pressed) {
            ASSERT_TRUE(in.intents.select_slot.has_value()) << t;
            fired_slots.push_back(*in.intents.select_slot);
        }
    }
    EXPECT_EQ(script.stage, BossStage::k_launch) << "the volley never ended";
    std::vector<std::uint8_t> const expected(k_boss_volley_slots.begin(),
                                             k_boss_volley_slots.end());
    EXPECT_EQ(fired_slots, expected);
}

// The documented edge: a target that moves in front once the behind script has taken at least
// k_boss_volley_slots.size() actions relaunches on that tick instead of acting.
TEST(BossInputTest, TargetMovingInFrontPastTheFrontScriptsLastActionRelaunchesThatTick) {
    PlayerState boss = makeBoss();
    BossScript script;
    TickPoint const now = tickFromNanos(0);
    Vec3Point<ExactLength> const behind{50000 * mm, 0 * mm, 0 * mm};
    Vec3Point<ExactLength> const in_front{-50000 * mm, 0 * mm, 0 * mm};
    driveToGroundedVolley(&boss, &script, now);
    ASSERT_GT(k_boss_behind_volley_actions, k_boss_volley_slots.size()) << "test premise";

    for (int t = 0; t < 10000 && script.shot < k_boss_volley_slots.size(); ++t) {
        (void)bossInput(boss, behind, now, &script);
    }
    ASSERT_EQ(script.stage, BossStage::k_volley);
    ASSERT_EQ(script.shot, k_boss_volley_slots.size());

    PlayerInputState const in = bossInput(boss, in_front, now, &script);
    EXPECT_FALSE(in.intents.fire_pressed);
    EXPECT_FALSE(in.intents.throw_held);
    EXPECT_TRUE(in.intents.jump_pressed);
    EXPECT_EQ(script.stage, BossStage::k_launch);
}

// -- Never moves/skis/throws/melees, at any stage -----------------------------------------------

TEST(BossInputTest, NeverMovesSkisThrowsOrMeleesAcrossEveryStageWithTheTargetInFront) {
    PlayerState boss = makeBoss();
    BossScript script;
    TickPoint const now = tickFromNanos(0);
    auto const check_passive = [](PlayerInputState const& in, char const* where) {
        EXPECT_FALSE(in.controls.move_left) << where;
        EXPECT_FALSE(in.controls.move_right) << where;
        EXPECT_FALSE(in.controls.ski_held) << where;
        EXPECT_FALSE(in.intents.throw_held) << where;
        EXPECT_FALSE(in.intents.melee_pressed) << where;
    };
    for (int t = 0; t < k_boss_launch_ticks; ++t) {
        check_passive(bossInput(boss, std::nullopt, now, &script), "launch");
    }
    boss.live.body.grounded = false;
    check_passive(bossInput(boss, std::nullopt, now, &script), "fall-transition");
    check_passive(bossInput(boss, std::nullopt, now, &script), "fall");
    boss.live.body.grounded = true;
    for (int t = 0; t < 400; ++t) {
        check_passive(bossInput(boss, std::nullopt, now, &script), "volley");
    }
}

// Finding 6 adds the arm's grenade throw for a target behind, but must not relax this header's
// top-of-file guarantee that the boss "never moves horizontally, skis or melees" -- only
// throw_held is new in that branch, checked separately by the alternation tests above.
TEST(BossInputTest, NeverMovesSkisOrMeleesWithTargetBehind) {
    PlayerState boss = makeBoss();
    BossScript script;
    TickPoint const now = tickFromNanos(0);
    Vec3Point<ExactLength> const target_behind{50000 * mm, 0 * mm, 0 * mm};
    driveToGroundedVolley(&boss, &script, now);
    for (int t = 0; t < 400; ++t) {
        PlayerInputState const in = bossInput(boss, target_behind, now, &script);
        EXPECT_FALSE(in.controls.move_left) << t;
        EXPECT_FALSE(in.controls.move_right) << t;
        EXPECT_FALSE(in.controls.ski_held) << t;
        EXPECT_FALSE(in.intents.melee_pressed) << t;
    }
}

// -- Aim: yawToQuantum(atan2) toward the target, or 100 m to the boss's -x with no target -------

TEST(BossInputTest, AimYawZeroTowardPlusXTarget) {
    PlayerState boss = makeBoss();
    BossScript script;
    Vec3Point<ExactLength> const target{50000 * mm, 0 * mm, 0 * mm};
    PlayerInputState const in = bossInput(boss, target, tickFromNanos(0), &script);
    EXPECT_EQ(in.controls.view_yaw, 0);
    EXPECT_EQ(in.controls.view_pitch, 0);
}

TEST(BossInputTest, AimYawHalfTurnTowardMinusXTarget) {
    PlayerState boss = makeBoss();
    BossScript script;
    Vec3Point<ExactLength> const target{-50000 * mm, 0 * mm, 0 * mm};
    PlayerInputState const in = bossInput(boss, target, tickFromNanos(0), &script);
    EXPECT_EQ(in.controls.view_yaw, 32768);
}

TEST(BossInputTest, NoTargetFallsBackToTheMinusXDirection) {
    PlayerState boss = makeBoss();
    BossScript script;
    PlayerInputState const in = bossInput(boss, std::nullopt, tickFromNanos(0), &script);
    EXPECT_EQ(in.controls.view_yaw, 32768);
}

// -- Determinism: the same (boss, target, now, *script) sequence gives the same inputs ----------

TEST(BossInputTest, TwoScriptsFedTheIdenticalSequenceAgreeAtEveryTick) {
    PlayerState boss = makeBoss();
    BossScript script_a;
    BossScript script_b;
    TickPoint const now = tickFromNanos(0);
    for (int t = 0; t < 500; ++t) {
        boss.live.body.grounded =
            (t / 37) % 2 == 0;  // an arbitrary but IDENTICAL sequence for both
        PlayerInputState const a = bossInput(boss, std::nullopt, now, &script_a);
        PlayerInputState const b = bossInput(boss, std::nullopt, now, &script_b);
        EXPECT_EQ(a.intents.jump_pressed, b.intents.jump_pressed) << t;
        EXPECT_EQ(a.controls.jet_held, b.controls.jet_held) << t;
        EXPECT_EQ(a.controls.thrust_z, b.controls.thrust_z) << t;
        EXPECT_EQ(a.intents.fire_pressed, b.intents.fire_pressed) << t;
        EXPECT_EQ(a.intents.select_slot, b.intents.select_slot) << t;
        EXPECT_EQ(a.controls.view_yaw, b.controls.view_yaw) << t;
        EXPECT_EQ(script_a.stage, script_b.stage) << t;
        EXPECT_EQ(script_a.stage_ticks, script_b.stage_ticks) << t;
        EXPECT_EQ(script_a.shot, script_b.shot) << t;
        EXPECT_EQ(script_a.wait_ticks, script_b.wait_ticks) << t;
    }
}

}  // namespace
}  // namespace unbound::tutorial
