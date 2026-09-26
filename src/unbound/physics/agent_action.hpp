#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/agent_input.hpp"

namespace unbound {

/// \brief The discrete effects an agent's step can perform, in the order step() evaluates them
///   (see `AgentStepOutput::actions`).
/// \detail `k_slot_switch`: the equipped slot changed. `k_reload`: a manual magazine reload
///   started on the equipped slot. `k_fire`: the equipped slot fired one volley. `k_melee_swing`:
///   a melee swing was committed. `k_arm_commit`: the arm committed a charge. `k_arm_release`: the
///   arm launched a throw item (the pouch is paid, the throw swing starts). `k_arm_throw`: the
///   throw swing reached its release -- a thrown projectile, a placement or a flag throw spawned.
///   `k_grapple_cast`: the grapple launched and its hook was cast. `k_grapple_cut`: an attached
///   cord was cut. `k_dash`: a dash impulse. `k_jump`: a jump impulse. The enumerator values are
///   wire bytes (k_actions); step() itself evaluates them in the order dash, jump, slot switch,
///   melee swing, reload, fire, grapple cut, arm commit, arm release / grapple cast, arm throw.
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
///   muzzle, the throw origin, a placement centre or the grapple muzzle), the aim point, the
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
    AgentInput() = default;
    // NOLINTNEXTLINE(google-explicit-constructor): a sampled input is a deciding AgentInput.
    AgentInput(PlayerInputState const& input)
        : controls(input.controls), decisions(input.intents) {}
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

/// \brief How many ticks late an authored action may still be applied: the lateness (produced
///   tick minus the action's tick, when it arrives) must stay below this. Equals the client's
///   prediction lead cap.
inline constexpr int k_action_late_window_ticks = 20;

/// \brief The most actions one k_actions message (one predicted tick) carries.
inline constexpr std::size_t k_max_actions_per_message = 16;

/// \brief The actions-received marker meaning "every action the author sent was received" -- a
///   snapshot that does not concern an author (see GameClient::applySnapshot).
inline constexpr std::uint64_t k_every_action_received = ~std::uint64_t{0};

}  // namespace unbound
