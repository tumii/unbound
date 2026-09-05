#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_table.hpp"

// The tutorial boss's scripted input (PLAN-tutorial-map): a pure function of the boss's own
// simulation state and its own private script memory, never reading a clock or device -- the
// same discipline as the sim it feeds. No aim/target intelligence beyond the one point it is
// handed; it never moves horizontally, skis or melees.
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
/// \brief Ticks added to each weapon's own cooldown between volley shots.
inline constexpr std::int32_t k_boss_volley_gap_ticks = 30;
/// \brief InventorySlot indices fired in order: large (mortar), medium (disc M), small (grenade
///   S), sidearm (shotgun) -- the draft's "mortar, medium disc, light grenade, shotgun repeat".
inline constexpr std::array<std::uint8_t, 4> k_boss_volley_slots = {4, 3, 2, 1};

/// \brief One tick of the heavy's input: launch (jump on the first launch tick, then jet up for
///   k_boss_launch_ticks), fall (no keys until `boss.grounded`), volley (four shots in
///   k_boss_volley_slots order: `desired_slot` set every tick, `fire_pressed`/`fire_held` for
///   exactly one tick once `wait_ticks` reaches 0, then wait = that weapon's fire_cooldown in
///   ticks + k_boss_volley_gap_ticks; the first shot waits k_boss_settle_ticks), then launch
///   again.
/// \pre `script` non-null; `boss.weapons` is bossLoadout()'s (every volley slot occupied).
/// \detail Aim: `aim_target` = `*target` when given, else 100 m to the boss's -x; `view_yaw` =
///   yawToQuantum(atan2 of the horizontal aim delta), `view_pitch` 0, `timestamp` = `now`.
///   Never moves left/right, never skis, never throws or melees. Deterministic: the same
///   (boss, target, now, *script) sequence gives the same inputs and script states.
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

    input.desired_slot = k_boss_volley_slots[script->shot];
    if (script->wait_ticks > 0) {
        --script->wait_ticks;
        return input;
    }
    input.fire_pressed = true;
    input.fire_held = true;
    WeaponType const weapon = boss.weapons[input.desired_slot];
    NanosecondI64 const cooldown = weaponSpec(weapon).fire_cooldown;
    auto const cooldown_ticks =
        static_cast<std::int32_t>(cooldown.numerical_value_in(ns) / k_physics_tick_ns);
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
