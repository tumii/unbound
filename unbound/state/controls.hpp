/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/held_controls.hpp"

// What an agent asks for and does in one tick, as pure data.
namespace unbound {

/// \brief One agent's continuous per-tick commands: movement keys, jets, skis/attach, the view
///   angles and the aim point. On the wire every tick (k_inputs), applied at their tagged `tick`,
///   coasted when missing. Movement stays server-authoritative.
/// \detail `tick` is the tick these controls are for (the tick they produce; GameClient::predict
///   stamps it). `move_forward`/`move_back` are consumed only in the unclamped (free-heading) sim
///   mode (see MovementConstraint); in clamped (slice) mode the heading is the slice direction
///   and movement is the left/right pair. `jet_held`: jets on this tick (the sim still requires
///   energy). `thrust_z` is the vertical thrust component in {-1, 0, +1}, set by the key mapper
///   from up/down alone; `step()` reads it only while `jet_held`. The thrust vector the sim
///   resolves is (move_x, move_f, thrust_z) in the ego frame. `ski_held` engages the ski field
///   (physics/ski_field.hpp); `attach_held` wants the ski field to lock onto a face steeper than 60
///   degrees (the wall-run, physics_world.hpp's step()). `view_yaw`: uint16 turns (1/65536 of a
///   circle, common/angle.hpp convention; every bit pattern valid, wraps). `view_pitch`: int16
///   turns, same unit, CLAMPED to [-16384, +16384] (+/- a quarter turn). `laser_held`: the laser
///   key's state this tick. `step()` copies it into `AgentLook::laser_on` (so every viewer draws a
///   smaller weapon's laser once it has been held for the warm-up, `AgentLook::laser_warmup_ns`),
///   and a press -- `laser_held` true while the previous tick's `laser_on` is false -- made with
///   the large carrier current flips the dumb-fire latch `AgentLook::large_laser_off`
///   (`nextLargeLaserOff`), which the ballistic aim reads. The client sends the small-weapon laser
///   (V held, or toggled on with `marker_laser_toggle`) on other carriers and V's raw level on the
///   large carrier
///   (`app::updateLaserKey`). `fire_held`: the fire key's level this tick. Automatic weapons fire
///   on it, and `step()` spins a spin-up weapon while it is held (`AgentSlots::spin_ns`). On the
///   wire every tick, so the server spins an authoring client's weapon exactly as its prediction
///   did. `melee_held`: the direct-use melee key's level this tick (`InputAction::k_melee_attack`);
///   its rising edge is `PlayerIntents::melee_pressed`. On the wire every tick, like `fire_held`;
///   false for every producer without a melee key (bots, scripted agents).
/// \todo ISSUE 26-09-02-02 Jet gravity gating: record it once, document it, test it
struct PlayerControls {
    TickPoint tick = tickFromNanos(0);
    bool move_left = false;
    bool move_right = false;
    bool move_forward = false;
    bool move_back = false;
    bool jet_held = false;
    std::int8_t thrust_z = 0;
    bool ski_held = false;
    bool attach_held = false;
    bool laser_held = false;
    bool fire_held = false;
    bool melee_held = false;
    std::uint16_t view_yaw = 0;
    std::int16_t view_pitch = 0;
    /// The world point under the crosshair or cursor (mm), or nullopt when the producer has none
    /// (bots, default input): the agent then aims along its view (`effectiveAimTarget`). On the
    /// wire every tick; `step()` copies it into `AgentLook::aim_target`. Fires, throws and casts
    /// launch toward it, with one exception: a shot from the large carrier with a gravity round
    /// while `ballisticAimApplies` holds (the wrist laser warm, the large laser on, free heading)
    /// flies onto the laser mark the view ray ends on (`ballisticAimTarget`,
    /// physics/ballistic_aim.hpp). So a producer whose view does not look at its aim point (a bot,
    /// a script) reaches the aim point with that weapon only while the laser is cold or off.
    std::optional<Vec3Point<ExactLength>> aim_target;
};

/// \brief The held levels of `controls`: each HeldControls member copied from the PlayerControls
///   member of the same name. Pure.
[[nodiscard]] inline HeldControls heldOf(PlayerControls const& controls) {
    return HeldControls{.move_left = controls.move_left,
                        .move_right = controls.move_right,
                        .move_forward = controls.move_forward,
                        .move_back = controls.move_back,
                        .jet_held = controls.jet_held,
                        .thrust_z = controls.thrust_z,
                        .ski_held = controls.ski_held,
                        .attach_held = controls.attach_held,
                        .fire_held = controls.fire_held,
                        .melee_held = controls.melee_held};
}

/// \brief `controls` with every HeldControls member replaced by `held`'s; tick, view, aim target
///   and laser_held kept. `heldOf(withHeld(c, h)) == h` for every c and h. Pure.
[[nodiscard]] inline PlayerControls withHeld(PlayerControls controls, HeldControls const& held) {
    controls.move_left = held.move_left;
    controls.move_right = held.move_right;
    controls.move_forward = held.move_forward;
    controls.move_back = held.move_back;
    controls.jet_held = held.jet_held;
    controls.thrust_z = held.thrust_z;
    controls.ski_held = held.ski_held;
    controls.attach_held = held.attach_held;
    controls.fire_held = held.fire_held;
    controls.melee_held = held.melee_held;
    return controls;
}

/// \brief What the local keys asked for this tick: edges, the held throw level and the slot
///   selection. Never on the wire -- the sim decides actions from them.
/// \detail `jump_pressed`/`dash_pressed`/`fire_pressed`/`melee_pressed`/`reload_pressed` are edges
///   the mapper (input/keymap.hpp) already detected; `dash_pressed` is a jet double-tap and needs
///   a held direction and the energy (step()). The fire level is a control
///   (`PlayerControls::fire_held`); `fire_pressed` is its rising edge. `throw_held` is the arm
///   key level (stepArm is the arm's own edge detector). `melee_pressed` is the direct-use melee
///   key; step()'s melee rule also treats `fire_pressed` as a melee request
///   while the melee slot is equipped. `reload_pressed` starts a manual magazine reload only when
///   the equipped slot's magazine is partial and no reload runs. `select_slot` is an EDGE: set
///   only on the tick a slot key or cycle key resolved to a slot, empty otherwise; step()
///   switches when it names an occupied slot other than the current one. The aim point is a
///   control (`PlayerControls::aim_target`). `jump_pressed` is read by step() as a level, not an
///   edge: a press still asserted on the tick the jump cooldown clears fires then. The keymap
///   asserts it for one tick per key press (the rising edge), so in play the level and the edge
///   coincide.
/// \todo ISSUE 26-09-21-06 Document jump level, ski hover band and state.hpp nits
struct PlayerIntents {
    bool jump_pressed = false;
    bool dash_pressed = false;
    bool fire_pressed = false;
    bool melee_pressed = false;
    bool reload_pressed = false;
    bool throw_held = false;
    std::optional<std::uint8_t> select_slot;
};

/// \brief One agent's sampled input for one tick -- what KeyMapper, the tutorial boss, the scene
///   runner and the stress client produce: the continuous controls plus the local intents.
struct PlayerInputState {
    PlayerControls controls;
    PlayerIntents intents;
};

/// \brief The discrete effects an agent's step can perform, in the order step() evaluates them
///   (see `AgentStepOutput::actions`).
/// \detail `k_slot_switch`: the equipped slot changed. `k_reload`: a manual magazine reload
///   started on the equipped slot. `k_fire`: the equipped slot fired one volley. `k_melee_swing`:
///   a melee swing was committed. `k_arm_commit`: the arm committed a charge. `k_arm_release`: the
///   arm launched a throw item (the pouch is paid, the throw swing starts). `k_arm_throw`: the
///   throw swing reached its release -- a thrown projectile, a placement or a flag throw spawned.
///   `k_grapple_cast`: the grapple launched and its hook was cast. `k_grapple_cut`: a flying or
///   attached grapple's rope was cut. `k_dash`: a dash impulse. `k_jump`: a jump impulse. The
///   enumerator values are wire bytes (k_actions); step() itself evaluates them in the order dash,
///   jump, slot switch, melee swing, reload, fire, grapple cut, arm commit, arm release / grapple
///   cast, arm throw.
enum class ActionKind : std::uint8_t {
    k_slot_switch,
    k_reload,
    k_fire,
    k_melee_swing,
    k_arm_commit,
    k_arm_release,
    k_arm_throw,
    k_grapple_cast,
    k_grapple_cut,
    k_dash,
    k_jump,
};
inline constexpr std::size_t k_action_kind_count = 11;

/// \brief The geometry a spawn left from, as its author saw it: the spawn point (`origin`: a
///   muzzle or the throw origin as drawn at the start of the spawn tick (`tickStartLaunchBasis`,
///   physics/action_gate.hpp), a placement centre or the grapple muzzle), the aim point, the
///   author's velocity at spawn (inherited by a launched round) and the author's view at spawn
///   (`yaw`/`pitch`: a placement's yaw, a melee swing's wedge, the degenerate-aim fallback).
struct LaunchBasis {
    Vec3Point<ExactLength> origin;
    Vec3Point<ExactLength> aim_target;
    Vec3<ExactSpeed> shooter_velocity;
    std::uint16_t yaw = 0;
    std::int16_t pitch = 0;
};

/// \brief One action an agent performed (or, authored, claims to have performed) at `tick`.
/// \detail `seq` is minted by the author (GameClient) and is 0 for a sim-decided action. `slot`
///   is the target slot of a `k_slot_switch` and the slot of a `k_reload`/`k_fire`.
///   `first_projectile_id` is the id of the first round a `k_fire` or a projectile `k_arm_throw`
///   spawned (the rest follow consecutively; 0 for every other kind and for a flag throw or a
///   placement). `basis` is filled for `k_fire`, `k_arm_throw`, `k_grapple_cast` and
///   `k_melee_swing` (whose `origin` is the author's position and `yaw`/`pitch` the wedge).
///   `thrust` is the (move_x, move_f, thrust_z) direction of a `k_dash`/`k_jump`, each in
///   {-1, 0, 1}.
struct AgentAction {
    ActionKind kind = ActionKind::k_fire;
    TickPoint tick = tickFromNanos(0);
    std::uint64_t seq = 0;
    std::uint8_t slot = 0;
    std::uint64_t first_projectile_id = 0;
    LaunchBasis basis;
    std::array<std::int8_t, 3> thrust{};
};

/// \brief Why an authored action was refused.
/// \detail `k_too_late`: it arrived too late to be applied (lateness at or past
///   `k_action_late_window_ticks`, or the history no longer covers it). `k_gate_closed`: the sim
///   would not perform this kind in the author's running state (or, applied late, a resource ran
///   out). `k_implausible_origin`/`k_implausible_velocity`: a spawn's basis is too far from what
///   the server's own author state yields. `k_bad_projectile_id`: a spawn's projectile id is not
///   the author's own or reuses an already spent one. `k_no_body`: the author is not in the world.
enum class ActionRejectReason : std::uint8_t {
    k_too_late,
    k_gate_closed,
    k_implausible_origin,
    k_implausible_velocity,
    k_bad_projectile_id,
    k_no_body,
};
inline constexpr std::size_t k_action_reject_reason_count = 6;

/// \brief How the server answered an authored action that was not applied exactly at its tick.
enum class VerdictKind : std::uint8_t { k_applied_late, k_rejected };
inline constexpr std::size_t k_verdict_kind_count = 2;

/// \brief The server's answer about the authored action `seq`: `k_applied_late` with the tick it
///   was applied at (`applied_at`), or `k_rejected` with a `reason`. An action applied exactly at
///   its own tick gets no verdict.
struct ActionVerdict {
    std::uint64_t seq = 0;
    VerdictKind kind = VerdictKind::k_rejected;
    TickPoint applied_at = tickFromNanos(0);
    ActionRejectReason reason = ActionRejectReason::k_gate_closed;
};

/// \brief One agent's input for one tick: its controls plus either the local intents (the sim
///   DECIDES this agent's actions) or an authored action list (the sim APPLIES exactly those).
/// \detail Default-constructs to default controls and empty intents. Converts implicitly from a
///   `PlayerInputState` (its controls, its intents).
struct AgentInput {
    /// \brief Default controls and empty intents (a deciding input with no keys held).
    AgentInput() = default;
    /// \brief `input`'s controls and intents: a deciding input. Implicit, because a sampled input
    ///   is a deciding AgentInput.
    // NOLINTNEXTLINE(google-explicit-constructor)
    AgentInput(PlayerInputState const& input)
        : controls(input.controls), decisions(input.intents) {}
    /// \brief `controls_in` with the authored action list `actions`: the sim applies exactly
    ///   those actions.
    AgentInput(PlayerControls const& controls_in, std::vector<AgentAction> actions)
        : controls(controls_in), decisions(std::move(actions)) {}

    PlayerControls controls;
    std::variant<PlayerIntents, std::vector<AgentAction>> decisions;
};

/// \brief One performed action with the agent that performed it (`WorldStepEvents::actions`).
struct AgentActionRecord {
    std::uint64_t agent_id = 0;
    AgentAction action;
};

/// \brief One authored action the sim refused (`WorldStepEvents::rejected_actions`).
struct RejectedAction {
    std::uint64_t agent_id = 0;
    std::uint64_t seq = 0;
    ActionRejectReason reason = ActionRejectReason::k_gate_closed;
};

/// \brief The actions-received marker meaning "every action the author sent was received" -- a
///   snapshot that does not concern an author (see GameClient::applySnapshot).
inline constexpr std::uint64_t k_every_action_received = ~std::uint64_t{0};

/// \brief All agents' inputs for one tick, parallel to WorldState::agents by index.
/// \detail A missing entry (fewer inputs than agents) is treated as a default (no-keys-held,
///   deciding) input -- e.g. the uncontrolled bots.
struct WorldInput {
    std::vector<AgentInput> agent_inputs;
};

/// \brief How many ticks late an authored action may still be applied: the lateness (produced
///   tick minus the action's tick, when it arrives) must stay below this. Equals the client's
///   prediction lead cap.
inline constexpr int k_action_late_window_ticks = 20;

}  // namespace unbound
