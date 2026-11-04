#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/debug.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief What one predicted tick produced, for the caller to send: the local agent's controls
///   stamped with the produced tick and its performed actions with their seqs assigned; plus what
///   the step's events say for the local sounds.
/// \detail `local_hit`: true iff this predicted step produced a DamageEvent with source_owner ==
///   the local agent, target_agent != the local agent and amount > 0. `bounces`: the BounceEvents
///   of this predicted step whose owner is the local agent, in event order. Reconciliation replays
///   never report.
struct PredictedTick {
    PlayerControls controls;
    std::vector<AgentAction> actions;
    bool local_hit = false;
    std::vector<BounceEvent> bounces;
    /// The predicted step's MeleeSwingEvents whose owner is the local agent, in event order.
    std::vector<MeleeSwingEvent> melee_swings;
};

/// \brief Client-side simulation: runs the same deterministic stepWorld kernel locally to predict
///   ahead of the authoritative server, then reconciles on each snapshot by rolling back to it and
///   replaying the client's own logged controls and actions forward.
/// \detail Every other agent is predicted with default controls and an empty action list between
///   snapshots, so a remote never fires, switches, dashes or jets in prediction; its replicated
///   look, jet bit and jet direction are carried from the newest snapshot instead (state()).
///   Headless (no SDL) so it's unit-testable and the app can wrap it.
/// \todo ISSUE 26-09-02-07 Unified simulation buffer and future positioning (design note)
class GameClient {
   public:
    /// \brief Constructs from the server's initial state.
    /// \detail `initial` is the world as of the server's tick-0 snapshot (the client and server
    ///   must start from the same state) -- in practice the Welcome, which carries every agent's
    ///   loadout: the loadout of every agent in `initial` is remembered as if setAgentLoadout had
    ///   been called for it. `local_agent_id` is the server-assigned id of the agent this client
    ///   controls. Authored actions get consecutive seqs from `first_action_seq` on. `initial` is
    ///   also the carry source of state() until the first applySnapshot.
    /// \pre `first_action_seq > 0`.
    GameClient(GameMap map, std::uint64_t local_agent_id, WorldState initial,
               std::size_t input_log_capacity, std::uint64_t first_action_seq = 1);

    /// \brief Remembers `loadout` for `agent_id` and writes it into that agent now, if present.
    /// \detail Every later applySnapshot (full or lean) writes the remembered loadout into the
    ///   agent with that id before replaying (a snapshot never carries loadouts); an agent with no
    ///   remembered loadout keeps the snapshot's own value-initialised one. A remembered loadout is
    ///   kept for this client's lifetime until the next setAgentLoadout for that id: a full
    ///   snapshot without the agent (dead, departed, or older than this call) does not forget it,
    ///   so the agent's next appearance in any snapshot carries it.
    void setAgentLoadout(std::uint64_t agent_id, AgentLoadout const& loadout);

    /// \brief Predicts one tick: the local agent DECIDES from `local_input` (its intents), every
    ///   other agent gets default controls and an empty action list.
    /// \detail Stamps the controls with the tick this step produces (the tag the server applies
    ///   them at) -- required for reconciliation replay to converge. The local agent's performed
    ///   actions (`WorldStepEvents::actions` of this step) get consecutive seqs starting at
    ///   nextActionSeq(), which advances by their number. Logs the stamped controls and the
    ///   actions and returns them. `debug_out`, if non-null, receives the predicted tick's
    ///   per-agent debug samples (see stepWorld's `debug_out`). `melee_swings` = the step's
    ///   `WorldStepEvents::melee_swings` with owner == the local agent id. Reconciliation replays
    ///   inside applySnapshot report none. After the step, every remote agent carries its look,
    ///   jet bit and jet direction from the carry source (state()).
    /// \todo ISSUE 26-07-03-02 Roll back rejected predicted placements
    [[nodiscard]] PredictedTick predict(PlayerInputState local_input,
                                        std::vector<AgentDebugSample>* debug_out = nullptr);

    /// \brief The seq the next authored action gets; pass it to a rebuilt client.
    [[nodiscard]] std::uint64_t nextActionSeq() const { return m_next_action_seq; }

    /// \brief Applies the server's verdicts on logged actions, in order.
    /// \detail `k_rejected`: the action leaves the log and its predicted projectiles (ids
    ///   `first_projectile_id` .. `+ rounds - 1`, rounds = `roundsSpawnedBy` the local agent's
    ///   current state, or 1 when it has no body; none for `first_projectile_id` 0) are removed
    ///   from state() now; a rejected predicted placement's deployable stays until the next
    ///   snapshot (full or lean: both carry the server's deployables). `k_applied_late`: the action
    ///   is replayed at `applied_at` (as a late action, with its own tick) instead of at its own
    ///   tick. A verdict for a seq not in the log is ignored.
    void applyVerdicts(std::vector<ActionVerdict> const& verdicts);

    /// \brief Server-authoritative correction: adopts `authoritative` (tick S <= the client's
    ///   current tick) and replays the ticks after it in APPLY mode for the local agent, so
    ///   prediction continues from corrected ground truth.
    /// \detail `actions_received` is the snapshot's marker: the highest seq of this client's
    ///   actions the server had taken when it produced S (`k_every_action_received`, the default,
    ///   when every logged action counts as received). Each replayed tick t gets the logged
    ///   controls of t and, in this order, the logged actions with no verdict whose tick is t;
    ///   for t = S + 1 only, the logged actions with no verdict, tick at/before S and a seq above
    ///   `actions_received` (still in flight: the server may yet apply them late), in tick order
    ///   and passed with their own tick, i.e. late; then the logged actions with a
    ///   `k_applied_late` verdict whose `applied_at` is t (passed late the same way); remotes get
    ///   default controls and no actions. Controls logged at/before S are dropped; a no-verdict
    ///   action at/before S with a seq at/below `actions_received` is not replayed (it is in the
    ///   snapshot); a no-verdict action leaves the log once `S >= tick +
    ///   k_action_late_window_ticks ticks`; an applied-late action leaves it once `S >=
    ///   applied_at`. A correct prediction still reconciles as a bit-identical no-op. When `full`
    ///   is true (default), the entire world is adopted including projectiles and explosions
    ///   (server-truth correction). When false (lean snapshot), projectiles and explosions
    ///   are preserved from the client's predicted state so own predicted shots survive across
    ///   lean applies; deployables are the snapshot's (plus the own placements the replay
    ///   re-creates), as after a full snapshot. `authoritative` becomes the carry source of
    ///   state() before the first replayed step, and after every replayed step every remote agent
    ///   carries its look, jet bit and jet direction from it (state()).
    /// \detail `complete` false (a snapshot tick decoded from some but not all of its parts, see
    ///   ReceivedSnapshot::complete): `full` is treated as false (projectiles and explosions
    ///   preserved from the prediction as for a lean snapshot). Every agent of state() before the
    ///   call whose agent_id no agent of `authoritative` has ("uncovered", the local agent
    ///   included) is appended to the replay's start world in its state before the call, in its
    ///   order in state(), takes part in every replayed step, and after the replay (or at once when
    ///   no tick is replayed) is set back to its state before the call. So after the call state()
    ///   holds every agent of `authoritative` reconciled as for a complete snapshot and every
    ///   uncovered agent exactly as before the call, its presentation() entry included; no
    ///   agent disappears, also none the replay kills (it is put back after the other agents of
    ///   state()). Uncovered agents are stepped in the replay from their state before the call
    ///   (the predicted tick, not the snapshot tick), so what they do to the agents of
    ///   `authoritative` and to the world during the replay is an approximation this contract
    ///   does not specify (for example, an uncovered local agent's logged actions may have no
    ///   effect); they themselves end exactly as before the call. The carried look, jet bit
    ///   and jet direction of uncovered remotes stay as they were; the authoritative changes
    ///   (presentation()) are folded for the agents of `authoritative` only. The input and action
    ///   logs are pruned by `authoritative.tick` as for a complete snapshot. With `complete` true
    ///   (default) the behaviour is the one described above, unchanged.
    void applySnapshot(WorldState const& authoritative, bool full = true,
                       std::uint64_t actions_received = k_every_action_received,
                       bool complete = true);

    /// \brief Sticky session-constraint override: SessionRules::constraint is not serialized, so
    ///   every deserialized snapshot reads CLAMPED -- the override must be re-applied before
    ///   replay, or a predicted client would silently re-clamp.
    /// \detail Applied immediately on set and again at the top of every applySnapshot, before the
    ///   replay steps. Like GameServer::setConstraint, a plane carried by the constraint
    ///   re-points the world's `slice` (the clamped plane's source of truth); the server holds
    ///   the same plane, so the two stay consistent.
    void setConstraintOverride(MovementConstraint const& constraint);

    /// \brief Sticky match-rules override, mirroring setConstraintOverride exactly:
    ///   SessionRules::friendly_fire is not serialized, so every deserialized snapshot reads the
    ///   default (no friendly fire) -- the override must be re-applied before replay.
    /// \detail Applied immediately on set and again at the top of every applySnapshot. Sets
    ///   `SessionRules::friendly_fire`.
    void setMatchOverride(bool friendly_fire);

    /// \brief The predicted world: the last snapshot advanced by the replayed and predicted local
    ///   ticks, with every remote agent's look, jet bit and jet direction as the server last sent
    ///   them.
    /// \detail The carry source is the `authoritative` world of the newest applySnapshot call, or
    ///   the constructor's `initial` before the first. After every predict() step and every
    ///   replayed step of applySnapshot, each agent of state() whose `agent_id` differs from
    ///   localAgentId() and that the carry source holds under the same `agent_id` gets that source
    ///   agent's whole `live.look` (view_yaw, view_pitch, aim_target, laser_on, large_laser_off,
    ///   laser_warmup_ns, laser_mark), its `live.body.jetting` and its `live.body.jet_thrust_dir`,
    ///   unchanged. Without this, remotes step with default controls and would read as view yaw 0,
    ///   level pitch, no aim target, laser off, not jetting and no jet direction.
    /// \detail A remote the carry source does not hold keeps what stepWorld produced. The local
    ///   agent's look, jet bit and jet direction are always its own prediction's (from its own
    ///   controls), never the carry source's.
    /// \detail The carry never changes motion: every other field of a remote (body position,
    ///   velocity, grounded, ski and attach state, vitals, slots, arm, grapple, melee) is exactly
    ///   what stepping the same worlds with that remote on default controls and no actions gives.
    ///   Right after construction, before any predict(), state() is `initial` as given.
    WorldState const& state() const { return m_world; }

    /// \brief The world of the newest applySnapshot call as passed in (before the reconciliation
    ///   replay), or nullptr before the first. Valid until the next applySnapshot.
    /// \detail After a call with `complete` false, it also holds every agent of the previous
    ///   lastSnapshot() whose agent_id that call's `authoritative` lacks, after `authoritative`'s
    ///   agents in their previous order; its tick and every other field are `authoritative`'s.
    [[nodiscard]] WorldState const* lastSnapshot() const;

    /// \brief The presentation of `state()`, one entry per agent of `state()` (the local one and
    ///   every remote one). Empty at construction.
    /// \detail Each predict() folds its own step: `foldWorldPresentation(previous, the world before
    ///   the step, state(), the step's events)` (kinematics/presentation_fold.hpp).
    /// \detail Each applySnapshot(authoritative) folds, in order: (1) the correction from the world
    ///   before the call to `authoritative`, with no samples (only the state-derived values follow:
    ///   `previous_slot`, `spin_rising`, the respawn clears); (2) the
    ///   authoritative changes below, for every agent present both in `authoritative` and in the
    ///   previously applied snapshot (nothing on the first snapshot, nothing for a new agent);
    ///   (3) every replayed step with its own events, exactly as predict() folds.
    /// \detail The authoritative changes of an agent, `was` its state in the previously applied
    ///   snapshot and `now` in `authoritative`, "hit" meaning `now.live.vitals.last_damage` is set
    ///   and `was`'s is empty or earlier:
    ///   - dash: `now.live.vitals.overcharge_remaining_ns > was`'s and no hit sets
    ///     `last_dash_at = authoritative.tick`. Not for the local agent (its prediction reports its
    ///     own dashes). Accepted approximations: a 0-damage shock hit (it raises the overcharge
    ///     without touching `last_damage`) reads as a dash, a dash and a hit in the same snapshot
    ///     interval give no dash, and a dash while a longer overcharge is still running is missed.
    ///   - shield block: a hit with `now.live.vitals.shield < was`'s sets `last_shield_block =
    ///     *now.live.vitals.last_damage` when that moves it forward: `last_shield_block` advances
    ///     to the hit tick and never moves back. Every agent, the local one included.
    ///   - damage yaw: a hit that no predicted or replayed step reported (no sample of that agent
    ///     with a `damage_yaw` at the tick `*now.live.vitals.last_damage`) sets `last_damage_yaw =
    ///     damageYawToward(was.velocity - now.velocity)` (mm/s, physics_world.hpp), the horizontal
    ///     velocity loss the way stepWorld's environment damage points its yaw; unchanged when that
    ///     loss has no horizontal length. Every agent.
    /// \detail So for another agent a joined client shows: a dash and a shield block when a
    ///   snapshot reveals them (stamped at the snapshot's tick, a shield block at its
    ///   hit tick), a hit's direction approximated from the velocity it lost unless the client's
    ///   own prediction produced that hit, and the ski and support values of its neutral-input
    ///   prediction. Nothing extra rides the wire.
    /// \todo ISSUE 26-10-29-17 Remote ski dish, ski lock and attach visuals on a joined client
    [[nodiscard]] WorldPresentation const& presentation() const { return m_presentation; }

    TickPoint tick() const { return m_world.tick; }
    std::uint64_t localAgentId() const { return m_local_agent_id; }

   private:
    // Order must match m_world.agents (WorldInput is parallel-by-index); every agent but the
    // local one gets default controls and an empty action list, so a remote never acts.
    WorldInput buildInput(AgentInput const& local_input) const;

    // Applies the sticky constraint override (if set) to m_world -- see
    // setConstraintOverride.
    void applyConstraintOverride();

    // Applies the sticky match override (if set) to m_world -- see
    // setMatchOverride.
    void applyMatchOverride();

    // Clears m_carried when `clear` and fills it from every agent of `source` but the local one,
    // overwriting entries with the same id -- see state().
    void rememberCarried(WorldState const& source, bool clear);

    // Writes the carried look, jet bit and jet direction into every remote m_world agent that
    // m_carried holds; others are untouched -- see state().
    void applyCarriedRemotes();

    // Writes every remembered loadout into the m_world agent with the same id -- see
    // setAgentLoadout.
    void applyLoadouts();

    // Folds the authoritative changes between `previous` and `authoritative` into m_presentation
    // and sets m_last_authoritative to `authoritative` -- see presentation().
    void foldAuthoritativeChanges(WorldState const& authoritative,
                                  std::optional<WorldState> const& previous);

    // Appends to m_last_authoritative every agent of `previous` whose id m_last_authoritative
    // lacks, in their order in `previous` -- see lastSnapshot().
    void keepUncoveredAuthoritative(std::optional<WorldState> const& previous);

    // Records (agent, tick) for every sample of `events` with a damage_yaw at `tick`.
    void notePredictedDamage(WorldStepEvents const& events, TickPoint tick);

    GameMap m_map;
    std::uint64_t m_local_agent_id;
    WorldState m_world;
    WorldPresentation m_presentation;
    // The snapshot applySnapshot last adopted, for deriving what the next one changed.
    std::optional<WorldState> m_last_authoritative;
    // (agent id, tick) of every damage yaw a predicted or replayed step reported after the last
    // adopted snapshot's tick.
    std::vector<std::pair<std::uint64_t, TickPoint>> m_predicted_damage;
    // Sticky session constraint (nullopt = never overridden: snapshots rule,
    // i.e. today's always-clamped default). See setConstraintOverride.
    std::optional<MovementConstraint> m_constraint_override;
    struct MatchOverride {
        bool friendly_fire = false;
    };
    // Sticky match state (nullopt = never overridden: snapshot defaults rule).
    // See setMatchOverride.
    std::optional<MatchOverride> m_match_override;
    // (produced tick, the local controls used) per predicted tick, for replay on
    // reconcile. Keyed by the local controls only (other agents are always
    // no-action predictions), so replay rebuilds the WorldInput against whatever
    // agent set the snapshot has -- robust to agents joining/leaving.
    std::deque<std::pair<TickPoint, PlayerControls>> m_input_log;
    std::size_t m_log_capacity;
    // One performed local action and its verdict state (nullopt = none yet, else the tick a
    // k_applied_late verdict names).
    struct LoggedAction {
        AgentAction action;
        std::optional<TickPoint> applied_at;
    };
    std::deque<LoggedAction> m_action_log;
    std::uint64_t m_next_action_seq;
    // Every agent's loadout as the Welcome and k_agent_loadouts delivered it (agent id ->
    // loadout); see setAgentLoadout.
    std::unordered_map<std::uint64_t, AgentLoadout> m_loadouts;
    // A remote agent's replicated values that state() carries over its default-control steps.
    struct CarriedRemote {
        AgentLook look;
        bool jetting = false;
        Vec3<double> jet_thrust_dir{};
    };
    // The carry source (agent id -> carried values), the local agent excluded; only looked up.
    std::unordered_map<std::uint64_t, CarriedRemote> m_carried;
};

}  // namespace unbound
