#pragma once

#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/world/map_data.hpp"

// The flag's own per-tick algorithm (PLAN-flag): carry, flight, grounding, timed return, and the
// grab/return/capture touches -- called from world_step.cpp's stepWorld, after the mine chain
// reaction / deployable regen and before the death-attribution block. Lives in :sim (like
// deployable_step.hpp) because advanceFlags calls the ground-clearance kernel
// (world/jet_clearance.hpp).

namespace unbound {

/// \brief Advances every flag of `*next` by one tick: a carried flag follows its holder (looked
///   up by id in `next->agents`) and drops where it is when the holder is missing or has
///   `armor <= 0` (the holder's arm is restored when present); a flying flag falls under
///   `k_gravity` with no drag, x/y clamped into `effectivePlayBounds(map)` (a clamped axis's
///   velocity is zeroed), and settles to `k_dropped` at the first tick its pole base is at or below
///   the ground found by `clearanceAlong` from `k_flag_ground_probe_up_mm` above it (no ground
///   within `k_flag_ground_probe_range_mm` below keeps it flying); a flying or dropped flag's
///   `return_remaining_ns` decays by `dt` and reaching 0 returns it home (`position = stand`,
///   `k_home`, a `k_returned` event with `agent == 0`). A home flag is untouched.
/// \pre `dt > 0`; `next->flag_return_ns >= 0`.
/// \detail A drop sets `return_remaining_ns = next->flag_return_ns` and phase `k_flying` with
///   zero velocity (so it settles to the ground through the ordinary flight rule). `events_out`
///   may be null. Pure over its inputs; called by stepWorld before the death prune.
void advanceFlags(WorldState* next, GameMap const& map, NanosecondI64 dt,
                  WorldStepEvents* events_out);

/// \brief Resolves this tick's flag touches, agents then flags in vector order, at most one action
///   per agent per tick, first match wins; only agents with `armor > 0` and
///   `spawn_hold_remaining_ns == 0` act: (1) CAPTURE -- an agent with `arm_item == k_flag` touching
///   (`flagTouches`) the first flag of ITS OWN team while that flag is `k_home` returns the flag it
///   carries and releases the arm (`k_captured`); an agent on team 0 has no own flag and never
///   captures; (2) GRAB -- an agent with `armCanHandleFlag(arm_item)` touching a `k_home` or
///   `k_dropped` flag of another team (team 0 is another team to every flag) carries it:
///   `k_carried`, `holder`, the arm becomes `k_flag` with `stowed_arm_item` remembering the old
///   item, `grenades_ready = 1`, charge/cooldown/refill zeroed (`k_grabbed`); (3) RETURN -- an
///   agent with `armCanHandleFlag(arm_item)` touching a `k_dropped` flag of its own team returns it
///   (`k_returned` with `agent` set). A `k_flying` flag is never touched; a carried flag only
///   changes hands through its holder's throw or death.
/// \detail Arm release = `arm_item = stowed_arm_item; grenades_ready = 0;
///   grenade_reload_remaining_ns = 0` (CSV "on flag pickup, grenades are lost"). `events_out` may
///   be null. Pure over its inputs.
void resolveFlagTouches(WorldState* next, WorldStepEvents* events_out);

/// \brief The throw of a carried flag by `agent` (called by stepWorld from the throw loop when
///   `agent.arm_item == k_flag && agent.throw_requested_this_tick`): the flag `agent` holds leaves
///   from `throwOrigin(agent, aimDirFromViewAngles(agent))` toward `input.aim_target` (the view
///   direction when the target is within 1 mm of the origin) at
///   `weaponSpec(k_arm_throw).launch_speed_mm_per_second` plus `agent.velocity`, phase `k_flying`,
///   `return_remaining_ns = flag_return_ns`, holder 0; the arm is released (`k_thrown`).
/// \pre `agent` is an element of `next->agents`.
/// \detail When `agent` holds no flag (inconsistent state) only the arm is released and no event
///   is emitted. `events_out` may be null.
void launchFlag(WorldState* next, PlayerState& agent, PlayerInputState const& input,
                WorldStepEvents* events_out);

}  // namespace unbound
