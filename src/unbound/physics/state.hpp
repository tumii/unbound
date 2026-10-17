#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/agent_input.hpp"
#include "src/unbound/physics/grapple_state.hpp"
#include "src/unbound/physics/sim_constants.hpp"  // k_shield_max_hitpoints only -- NOT the tuning
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
// knobs, so retuning never rebuilds state.hpp's
// many consumers (render/net/sync/app).
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {

/// \brief The weapon currently equipped by `s`: `s.weapons[s.live.slots.current]`.
/// \pre `s.live.slots.current < k_inventory_slot_count`.
[[nodiscard]] inline weapon::WeaponType currentWeapon(PlayerState const& s) {
    return s.spawn.loadout.weapons[s.live.slots.current];
}

/// \brief Whether either renderer draws `s`'s grapple cord this tick: attached
///   (`s.live.grapple.target != k_none`) or the post-miss line still showing
///   (`s.live.grapple.remaining_ns > 0`). The cord runs from the arm's hand to
///   `s.live.grapple.anchor` in both cases. Pure.
[[nodiscard]] inline bool grappleCordVisible(PlayerState const& s) {
    return s.live.grapple.target != GrappleTargetKind::k_none ||
           s.live.grapple.remaining_ns > 0 * ns;
}

/// \brief Whether `state` is overcharged: `overcharge_remaining_ns > 0`. `step()`'s own arm gates
///   (physics_world.hpp) read `isOvercharged(prev)` -- the state at the START of a tick, so a tick
///   is wholly overcharged or not from `step()`'s point of view, and an agent that becomes
///   overcharged mid-tick (a dash, or a shock hit landed this same tick) only has its arm gated
///   from the NEXT tick on -- and while true the agent regenerates no energy and its arm is inert
///   for that tick: no grapple cast (an attached cord is cut unconditionally), no arm-slot weapon
///   fire (refused like an empty-cooldown press, cooldown untouched, no `FireEvent`), and no
///   grenade/mine/deployable/flag throw, split into the two ways a throw is denied: (a) a charge
///   NOT yet committed, or committed but still charging/waiting on release, is cancelled outright
///   (fed a charge of 0 into `stepArm`, never resumed once overcharge ends -- a genuinely fresh
///   charge must be committed); (b) a charge already committed and released on an EARLIER,
///   not-yet-overcharged tick, now mid-swing and due to spawn its projectile/deployable/flag-throw
///   on THIS overcharged tick, has that release itself suppressed too
///   (`AgentStepOutput::throw_released` forced false) -- the pouch/mine-slot cost was already paid
///   at that earlier commit and is never refunded, and the cooldown still counts down to 0 on its
///   own schedule regardless, but no projectile/deployable/flag ever spawns for the missed release.
///   Flag grab/return/capture (physics/flag_step.hpp's `resolveFlagTouches`) and the forced drop of
///   a carried flag
///   (`dropFlagsOfOverchargedCarriers`) are NOT gated through `step()`/`prev` at all: they run
///   later in `stepWorld`, after every agent's own `step()`, and read `isOvercharged` against that
///   POST-step (`next`) state instead -- so a carrier is dropped, and can neither grab nor return,
///   starting the very tick it becomes overcharged, one tick sooner than `step()`'s own prev-based
///   gates. Pure.
/// \todo ISSUE 26-09-07-18 Developer decisions: sidearm slots, grenade refill, own mines, throw
[[nodiscard]] constexpr bool isOvercharged(PlayerState const& state) {
    return state.live.vitals.overcharge_remaining_ns > 0 * ns;
}

}  // namespace unbound
