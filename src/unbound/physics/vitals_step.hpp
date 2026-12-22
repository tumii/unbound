/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// An agent's vitals for one tick: the energy pool (dash cost, jet drain, lock drain, regen), the
// shield's regen and the overcharge timer.

#include <cstddef>
#include <cstdint>
#include <span>

#include "src/unbound/physics/authored_actions.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"

namespace unbound {

/// \brief The energy pool and its milli-energy remainders after this tick's drain and regen.
struct EnergyTick {
    /// `vitals.energy` after this tick, before later phases (melee, fire) spend from it.
    std::int32_t energy = 0;
    /// `body.jet_drain_millis` after this tick.
    std::int32_t jet_drain_millis = 0;
    /// `body.ski_lock_drain_millis` after this tick.
    std::int32_t ski_lock_drain_millis = 0;
};

/// \brief The pool after the dash costs, the jet or lock drain and the regen, with `row =
///   suit::describe(prev.spawn.suit_type)` and `tick = k_physics_tick` in seconds.
/// \detail In this order, starting from `prev.live.vitals.energy` and `prev.live.body`'s two
///   milli accumulators:
///   1. Dashes: `row.dash_energy_cost * dash_count` leaves the pool (the dash tick still
///      regenerates as below, because the regen gate reads `prev`).
///   2. Jetting: `llround(k_energy_drain_per_second * tick * 1000 * jet_drain_share)`
///      milli-energy (kinematics/suit.hpp) is added to `jet_drain_millis`; its whole thousands
///      (integer division) leave the pool and the remainder carries, so the pool reaches exactly 0
///      even where the per-tick drain is not a whole unit. `ski_lock_drain_millis` carries
///      unchanged and nothing regenerates. `jet_drain_share` 1 is the full drain (10000
///      milli-energy per tick); a share of 0 drains nothing and still blocks regen.
///   3. Not jetting: the lock cost of an added speed `a` is `llround(k_energy_drain_per_second *
///      tick * share * 1000)` milli-energy with `share = a / (thrustAccel(suit) * tick)` (0 when
///      `thrustAccel(suit)` is not positive). Regen, `llround(row.energy_regen_per_second * tick *
///      1000)` milli-energy, is added unless `isOvercharged(prev)`,
///      `bucklerUp(prev)` (kinematics/buckler.hpp; read at the START of the tick, so a buckler's
///      commit tick still regenerates and its retract tick does not) or the lock cost of
///      `lock_assist_wanted` is positive (the assist is wanted: its fully funded share would cost
///      energy, so a wanted but unfunded assist still blocks regen). It first pays what
///      `jet_drain_millis` owes; the pool then gains whole units, rounded up, and
///      `jet_drain_millis` holds what that rounding advanced, so over any run of regenerating
///      ticks the pool gains the suit's rate exactly. When the tick's gain would lift the pool
///      above `row.energy`, `jet_drain_millis` keeps `prev`'s value. When regen does not run,
///      `jet_drain_millis` carries unchanged. Then the lock cost of `lock_assist_applied` is added
///      to `ski_lock_drain_millis`; its whole thousands leave the pool and the remainder carries.
///   4. The pool is clamped to `[0, row.energy]`; the accumulators are not clamped (they stay in
///      `[0, 1000)` when `prev`'s are).
///   Later phases of the same tick (melee, fire) pay out of the returned pool. `prev`'s spawn hold
///   is not read. Pure.
/// \pre `lock_assist_applied >= 0` and `lock_assist_wanted >= 0` (both `SkiLockAssist::applied`
///   values, ski_step.hpp); `0 <= jet_drain_share <= 1` (`JetThrust::drain_share`,
///   agent_drive.hpp).
[[nodiscard]] EnergyTick stepEnergy(PlayerState const& prev, std::size_t dash_count, bool jetting,
                                    Speed lock_assist_applied, Speed lock_assist_wanted,
                                    double jet_drain_share = 1.0);

/// \brief The shield after this tick's regen.
/// \detail The gate measures `now - 1 tick` against `prev.live.vitals.last_damage`: with a
///   recorded damage the gate is open once that span is at least `k_shield_regen_delay`
///   (game/shield.hpp), and the ramp's elapsed time is the span minus the delay. A never-damaged
///   agent's gate has been open since tick 0, so its elapsed time is `now - 1 tick` itself; it is
///   not treated as "damaged exactly `k_shield_regen_delay` ago, forever", which would hold the
///   elapsed time at 0, where the one-tick gain truncates to 0 and the shield would never leave its
///   value -- the same rule as a never-damaged DeployableState (stepDeployableShield,
///   deployable_step.hpp). While open, `shieldRegenRateHpPerSecond(elapsed seconds) *
///   k_physics_tick` (physics_world.hpp) is added to `prev.live.vitals.shield` in double, clamped
///   to `[0, k_shield_max_hitpoints]` (game/shield.hpp) before narrowing (the rate grows without
///   bound), then truncated to whole hitpoints; a closed gate returns `prev`'s shield clamped the
///   same way. The truncation runs every tick and nothing carries it, on purpose (the pace is
///   tuned by feel): a rate under 100 hp/s adds nothing, so an empty shield starts to rise about
///   2.4 s after the gate opens and is full about 3.9 s after it. Held bodies regenerate alike.
///   Pure.
[[nodiscard]] std::int32_t stepShield(PlayerState const& prev, TickPoint now);

/// \brief The overcharge timer after this tick: `prev.live.vitals.overcharge_remaining_ns`
///   decayed by one tick (floored at 0), raised by each of `dashes` to
///   `dashOverchargeNs(prev.spawn.suit_type) - authored.lagOf(&dash)` (kinematics/suit.hpp; the lag
///   is 0 for a decided or in-time dash, `now - dash.tick` for a late one); a dash never shortens
///   a longer overcharge already running. No dash: the decayed value. Pure.
[[nodiscard]] NanosecondI64 overchargeAfter(PlayerState const& prev,
                                            std::span<AgentAction const> dashes,
                                            AuthoredActions const& authored);

}  // namespace unbound
