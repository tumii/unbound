#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/grenade.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_table.hpp"

// The tutorial boss's scripted input (PLAN-tutorial-map): a pure function of the boss's own
// simulation state and its own private script memory, never reading a clock or device -- the
// same discipline as the sim it feeds. No aim/target intelligence beyond the one point it is
// handed; it never moves horizontally, skis or melees. It always aims at its target (or the
// fallback direction), and while volleying it either fires the standard weapon volley or, when
// the target sits behind it, alternates the arm's grenade throw with the sidearm.
namespace unbound::app {

enum class BossStage : std::uint8_t { k_launch, k_fall, k_volley };

/// \brief The script's own memory between ticks.
struct BossScript {
    BossStage stage = BossStage::k_launch;
    std::int32_t stage_ticks = 0;
    std::uint8_t shot = 0;
    std::int32_t wait_ticks = 0;
};

/// \brief Ticks the launch stage jets for. 3 s of jet: a heavy climbs ~6 m.
inline constexpr std::int32_t k_boss_launch_ticks = 300;
/// \brief Ticks after landing before the first shot.
inline constexpr std::int32_t k_boss_settle_ticks = 20;
/// \brief Ticks added to each weapon's own cooldown (or, for a grenade throw, the arm's own
///   spinup) between volley shots.
inline constexpr std::int32_t k_boss_volley_gap_ticks = 30;
/// \brief InventorySlot indices fired in order when the target is in front: large (mortar),
///   medium (disc M), small (grenade S), sidearm (shotgun) -- the draft's "mortar, medium disc,
///   light grenade, shotgun repeat".
inline constexpr std::array<std::uint8_t, 4> k_boss_volley_slots = {4, 3, 2, 1};
/// \brief The InventorySlot kept equipped throughout the behind-target alternation (shotgun) --
///   irrelevant to the arm throw itself (an independent launcher, physics/physics_world.cpp's
///   stepArm), but keeps `current_slot` off melee between shots.
inline constexpr std::uint8_t k_boss_sidearm_slot =
    static_cast<std::uint8_t>(InventorySlot::k_sidearm);

/// \brief One tick of the heavy's input: launch (jump on the first launch tick, then jet up for
///   k_boss_launch_ticks), fall (no keys until `boss.grounded`), volley (four actions, then
///   launch again), then launch again.
/// \pre `script` non-null; `boss.weapons` is bossLoadout()'s (every volley slot occupied).
/// \detail Aim: `aim_target` = `*target` when given, else 100 m to the boss's -x -- this point
///   feeds BOTH `view_yaw` (`yawToQuantum(atan2)` of the horizontal delta, `view_pitch` always 0)
///   and `input.aim_target` itself, which is what `spawnFiredProjectile`/`spawnThrownProjectile`
///   (physics/projectile.hpp) actually launch a shot's direction from; leaving `aim_target` at
///   its struct default (the world origin) was the bug behind "the boss only shoots forwards" --
///   every shot flew toward (0, 0, 0) regardless of `view_yaw`. `timestamp` = `now`. Never moves
///   left/right or skis. Deterministic: the same (boss, target, now, *script) sequence gives the
///   same inputs and script states.
///
///   The volley stage picks one of two four-action scripts EVERY shot, from the CURRENT target
///   delta's sign (so a target that walks around the boss mid-volley is followed on its very next
///   shot): target in front (`delta.x <= 0`, matching the no-target fallback direction) runs the
///   documented `k_boss_volley_slots` order unchanged (never throws or melees in this branch);
///   target behind (`delta.x > 0`) alternates the arm's grenade throw (shot parity 0, 2) with the
///   sidearm (shotgun, shot parity 1, 3) -- `desired_slot` pinned to `k_boss_sidearm_slot`
///   throughout so the arm throw (which ignores `desired_slot`) is never blocked by an
///   accidental melee switch. A throw shot sets `throw_held` for exactly one tick (stepArm starts
///   charging and auto-launches `k_arm_spinup_ns` later, since `throw_held` reverts to false the
///   very next tick) and waits `k_arm_spinup_ns` (in ticks) + `k_boss_volley_gap_ticks`; a fire
///   shot behaves exactly like the in-front volley's own shots. Either branch relaunches
///   (`BossStage::k_launch`) after its fourth action, so the launch/fall bobbing persists
///   regardless of which branch is running -- the grenade's own chassis/payload (sticky, kinetic)
///   are `PlayerState::grenade`'s concern (the loadout that spawned the boss), not this script's.
[[nodiscard]] inline PlayerInputState bossInput(PlayerState const& boss,
                                                std::optional<Vec3Point<ExactLength>> const& target,
                                                TickPoint now, BossScript* script) {
    PlayerInputState input;
    input.timestamp = now;

    Vec3Point<ExactLength> const aim_target = target.value_or(
        boss.position +
        Vec3<ExactLength>{exactLengthFromMm(-100000), exactLengthFromMm(0), exactLengthFromMm(0)});
    Vec3<ExactLength> const delta = aim_target - boss.position;
    double const dx = static_cast<double>(toMillimeters(delta.x));
    double const dy = static_cast<double>(toMillimeters(delta.y));
    input.view_yaw = yawToQuantum(std::atan2(dy, dx));
    input.view_pitch = 0;
    input.aim_target = aim_target;

    if (script->stage == BossStage::k_launch && script->stage_ticks >= k_boss_launch_ticks) {
        script->stage = BossStage::k_fall;
        script->stage_ticks = 0;
    }
    if (script->stage == BossStage::k_launch) {
        if (script->stage_ticks == 0) input.jump_pressed = true;
        input.jet_held = true;
        input.thrust_z = 1;
        script->stage_ticks += 1;
        return input;
    }
    if (script->stage == BossStage::k_fall) {
        if (!boss.grounded) return input;
        script->stage = BossStage::k_volley;
        script->stage_ticks = 0;
        script->shot = 0;
        script->wait_ticks = k_boss_settle_ticks;
    }

    // Re-read every tick (not latched for the whole volley), so a target that walks around the
    // boss mid-volley is followed on its very next shot -- see this function's own \detail.
    bool const target_behind = dx > 0.0;
    input.desired_slot = target_behind ? k_boss_sidearm_slot : k_boss_volley_slots[script->shot];
    if (script->wait_ticks > 0) {
        --script->wait_ticks;
        return input;
    }
    NanosecondI64 action_cooldown;
    if (target_behind && (script->shot % 2) == 0) {
        input.throw_held = true;
        action_cooldown = k_arm_spinup_ns;
    } else {
        input.fire_pressed = true;
        input.fire_held = true;
        WeaponType const weapon = boss.weapons[input.desired_slot];
        action_cooldown = weaponSpec(weapon).fire_cooldown;
    }
    auto const cooldown_ticks =
        static_cast<std::int32_t>(action_cooldown.numerical_value_in(ns) / k_physics_tick_ns);
    script->wait_ticks = cooldown_ticks + k_boss_volley_gap_ticks;
    script->shot += 1;
    if (script->shot >= k_boss_volley_slots.size()) {
        script->stage = BossStage::k_launch;
        script->stage_ticks = 0;
        script->shot = 0;
    }
    return input;
}

}  // namespace unbound::app
