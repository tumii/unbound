/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The arm for one tick: the pouch refill, the charge and launch through stepArm, the grapple's
// cast and cut, the throw release and its overcharge refund, and the grapple's carried state.

#include <cstdint>

#include "src/unbound/physics/authored_actions.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"

namespace unbound {

/// \brief The pouch after this tick's refill and railgun spend.
struct PouchTick {
    /// Items in the pouch after the refill and the railgun spend, before this tick's launches.
    std::uint8_t items_ready = 0;
    /// `arm.refill_remaining_ns` after this tick.
    NanosecondI64 refill_remaining{};
    /// `armCapacity(prev.spawn.suit_type, prev.live.arm.item)` (game/arm.hpp).
    std::uint8_t full_capacity = 0;
};

/// \brief One sequential refill step toward the capacity, then one item spent per railgun round.
/// \detail Starts from `prev.live.arm.items_ready` and `prev.live.arm.refill_remaining_ns`. The
///   refill capacity is `full_capacity`, except for a pouch tied to placed items
///   (`armPouchTiedToPlaced(prev.live.arm.item, prev.spawn.arm_weapon)`,
///   kinematics/deployable.hpp), whose capacity is `full_capacity - live_owned_placed_count`,
///   floored at 0, so a placed item still live on the field counts against the pouch exactly like
///   an unspent slot (see step()'s eight-argument overload for where the count comes from). Below
///   that capacity: a refill timer at or below 0 starts a fresh `armReloadNs(prev.live.arm.item)`
///   countdown (game/arm.hpp; no item granted that tick); a running one decays by one tick, and
///   when it reaches 0 the pouch gains one item and the timer stays 0, so the next tick starts the
///   next countdown if still short. At or above the capacity the timer is 0 and no item is
///   granted (a pouch above a reduced capacity keeps its items). Then each of
///   `railgun_rounds_spent` removes one item, never below 0. Held bodies refill alike. Pure.
[[nodiscard]] PouchTick refillPouch(PlayerState const& prev, std::uint8_t live_owned_placed_count,
                                    int railgun_rounds_spent);

/// \brief The arm's outcome this tick.
struct ArmStep {
    /// `grappleCutGate(prev)`: a grapple is flying or attached.
    bool grapple_out = false;
    /// The rope is cut this tick.
    bool grapple_cut = false;
    /// The admitted late cut's lag (`authored.lagOf`), else 0.
    NanosecondI64 cut_lag{};
    /// `stepArm`'s result on the running arm state.
    ArmTick tick{};
    /// The in-time commit started a charge.
    bool committed = false;
    /// A launch happened (late or in time).
    bool launched = false;
    /// The launch casts the grapple.
    bool launches_grapple = false;
    /// `armThrowRefunded(prev, tick.cooldown)`.
    bool throw_refunded = false;
    /// The thrown object leaves the hand this tick.
    bool releases = false;
    /// `arm.charge_ns` for this tick's output.
    NanosecondI64 charge{};
    /// `arm.cooldown_remaining` for this tick's output.
    NanosecondI64 cooldown{};
    /// `arm.items_ready` for this tick's output.
    std::uint8_t items_ready = 0;
};

/// \brief This tick's arm: the grapple cut, the commit and launch through stepArm, the throw
///   release and its overcharge refund, with `item = prev.live.arm.item`, `spinup =
///   armSpinupNs(item)`, `reload = armFireCooldownNs(item)` (game/arm.hpp) and `tick` one physics
///   tick.
/// \pre `pouch` from `refillPouch` of this tick; `overcharged == isOvercharged(prev)`;
///   `melee_locks_weapons` is `takeMelee`'s `locks_weapons` of this tick.
/// \detail
///   - Cut: `grapple_out = grappleCutGate(prev)`. Deciding (`!authored.applying()`): a cut is
///     requested by `input.intents.throw_held`, `cut_lag` 0. Applied: `input.intents` is not read;
///     every late `k_grapple_cut` is admitted when `!held && grapple_out` and no cut was admitted
///     yet (its lag becomes `cut_lag`), then the in-time one under the same gate (`cut_lag` 0); an
///     empty list requests nothing. `grapple_cut = grapple_out && (requested || overcharged)`, so
///     an overcharged tick cuts a flying or attached rope without a request, held or not.
///   - Late arm sequence (applied only): the late `k_arm_commit` and the late release of the kind
///     `item` launches (`k_grapple_cast` for the grapple, else `k_arm_release`) are taken in tick
///     order before the in-time commit and release, and run on a running charge, cooldown and
///     item count starting from `prev`'s (the charge from 0 when `overcharged`) and
///     `pouch.items_ready`. A late commit is admitted when `!held && !grapple_cut && !overcharged
///     && armUsesThrowKey(item)`, the running charge is 0 and the running pouch count is positive;
///     it sets the charge to its lag. A late release is admitted when `!held`, the charge is
///     positive and `charge + tick >= spinup`; it clears the charge, raises the cooldown to
///     `max(cooldown, reload - lag + tick)` and spends one item (never below 0).
///   - stepArm: called on the running charge (0 when `overcharged`, so a running charge is
///     cancelled, not paused), cooldown and `prev`'s item count less the late releases, with
///     `held = !grapple_cut && !overcharged && key && armUsesThrowKey(item)` and `release_locked =
///     melee_locks_weapons`; `key` is `input.intents.throw_held` deciding, and when applying
///     `!held && (charge == 0 ? an in-time commit exists : no in-time release exists)`. A held
///     throw key on a cut tick is consumed by the cut and never commits. `committed` is a charge
///     going from 0 to positive; an in-time launch spends one more pouch item (never below 0).
///     The in-time commit is admitted when `committed`, the in-time release when stepArm launched.
///     `launched` is any late or in-time launch, `launches_grapple` that and `item == k_grapple`.
///   - Throw release: `throw_refunded = armThrowRefunded(prev, tick.cooldown)`. Deciding:
///     `releases = armThrowGate(prev, tick.cooldown)` (the throw swing's crossing; never for the
///     grapple, never when `overcharged`). Applied: every late `k_arm_throw` is admitted when
///     `item != k_grapple && !overcharged` and sets `releases`; that gate does not check that a
///     release is pending, so a late throw is admitted on a held body and for a tick whose throw
///     was already refunded, once overcharge has ended; the in-time one is admitted on
///     `armThrowGate`; an empty list releases nothing.
///   - Output: `charge` is 0 on a cut tick, else `tick.charge`; `cooldown` is 0 on a refund tick,
///     else `max(tick.cooldown, weapon::describe(k_grapple).cooldown - cut_lag)` on a cut tick,
///     else `tick.cooldown`; `items_ready` is the running pouch count, plus the refunded item on a
///     refund tick, capped at `pouch.full_capacity`.
///   - Caller-side throw sequence (deciding, a non-grapple item): press `throw_held` on an idle arm
///     with a pouch item to commit (`committed`); let go of it to launch, on the first tick with
///     the key up and the charge at or past spin-up (`launched`; a tap shorter than spin-up
///     launches once spin-up is reached). Holding `throw_held` throughout never launches and never
///     releases. The launch sets the arm cooldown to `reload`; `releases` comes on a later tick,
///     when that cooldown crosses `reload - k_arm_throw_swing_ns` (`armThrowGate`).
///   Takes and admits on `authored`.
/// \todo ISSUE 26-11-03-22 overcharge refund leftovers (late throw after a refund)
/// \note A late `k_arm_commit` is gated on the running pouch count (after this tick's refill and
///   railgun spend), an in-time one on the previous tick's count; deciding and applied steps
///   agree, so the split never desyncs.
[[nodiscard]] ArmStep takeArm(PlayerState const& prev, PlayerInputState const& input, bool held,
                              bool overcharged, bool melee_locks_weapons, PouchTick const& pouch,
                              AuthoredActions& authored);

/// \brief The grapple carried into this tick's output: `prev.live.grapple`, with `remaining_ns`
///   decayed by a tick (floored at 0) while `k_flying` or `k_retracting`; cleared to
///   `AgentGrapple{}` with `prev`'s `anchor` kept when `grapple_cut` or when a `k_retracting`
///   grapple's `remaining_ns` reaches 0. Pure.
[[nodiscard]] AgentGrapple carriedGrapple(PlayerState const& prev, bool grapple_cut);

}  // namespace unbound
