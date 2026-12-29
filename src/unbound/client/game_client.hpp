/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

#include "src/unbound/physics/late_action.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/kinematics/remote_round.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/debug.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief The distance (mm) beyond the proximity reach that every agent must keep, before the
///   step, from a proximity-armed own round for its blast to count as one that no agent caused
///   (PredictedTick::explosions). Covers an agent's travel during one step and the step's later
///   position changes.
inline constexpr double k_proximity_lead_clearance_mm = 2'000.0;

/// \brief Where a GameClient's prediction takes remote agents' rounds (isRemoteAgentRound) from.
enum class RemoteRoundSource : std::uint8_t {
    /// Snapshots: a full snapshot's rounds are adopted, a lean one keeps the predicted ones
    /// (applySnapshot). The default.
    k_snapshots,
    /// Only addRemoteRounds adds them; no snapshot ever does (applySnapshot).
    k_feed,
};

/// \brief How a predicted step ended a remote agent's round at an agent (FedRoundContact).
enum class FedRoundContactKind : std::uint8_t {
    /// It ended on the agent's capsule (`scratch.struck_agent`).
    k_struck,
    /// It attached to the agent (`live.attached_agent`).
    k_attached,
    /// It ended without touching the agent's capsule: a proximity detonation near the agent, or
    /// (kill guard) a removal of a round whose bounce or blast would have killed the agent.
    k_near,
};

/// \brief A remote agent's round that a predicted step ended on or near an agent, or attached to
///   one.
struct FedRoundContact {
    std::uint64_t projectile_id = 0;
    /// k_struck: the agent whose capsule ended it (`scratch.struck_agent`); k_attached: the agent
    /// it attached to (`live.attached_agent`); k_near: the agent whose proximity detonated it
    /// (the k_proximity agent of firstAgentContact, client/round_contact.hpp), else, for a
    /// kill-guard removal, the agent its lethal DamageEvent named first.
    std::uint64_t agent_id = 0;
    /// The tick the step produced.
    TickPoint tick = tickFromNanos(0);
    /// The round's `live.position` in that step's result.
    Vec3Point<ExactLength> position;
    FedRoundContactKind kind = FedRoundContactKind::k_struck;
};

/// \brief What one predicted tick produced, for the caller to send: the local agent's controls
///   stamped with the produced tick and its performed actions with their seqs assigned; plus what
///   the step's events say for the local sounds and the led own blasts.
/// \detail `local_hit`: true iff this predicted step produced a DamageEvent with source_owner ==
///   the local agent, target_agent != the local agent and amount > 0. `local_blocked_hit`: true
///   iff `blockedHitFor(step events, local agent)` is set (net/game_events.hpp): a raised buckler
///   of another agent absorbed a hit of the local agent's on a step with no `local_hit`; never true
///   together with `local_hit`. `bounces`: the BounceEvents of this predicted step whose owner is
///   the local agent, in event order. `fires`: the step's FireEvents whose owner is the local
///   agent, in event order (one per round, so a shotgun shot gives one per pellet and a shockwave
///   shot one per part; thrown rounds and the local agent's protector-turret rounds included,
///   since the turret's placer owns them). `explosions`: see the member. `fed_round_contacts`:
///   see the member; empty with RemoteRoundSource::k_snapshots. Reconciliation replays never
///   report.
struct PredictedTick {
    PlayerControls controls;
    std::vector<AgentAction> actions;
    bool local_hit = false;
    bool local_blocked_hit = false;
    std::vector<BounceEvent> bounces;
    /// The predicted step's MeleeSwingEvents whose owner is the local agent, in event order.
    std::vector<MeleeSwingEvent> melee_swings;
    std::vector<FireEvent> fires;
    /// \brief The predicted step's own blasts a joined client may show and sound before the
    ///   server's event, in event order: every ExplosionEvent `e` of the step with owner == the
    ///   local agent and an agent-minted projectile_id (`projectile_id &
    ///   game::k_deployable_projectile_id_flag` is 0, so never a mine's or a turret round's
    ///   blast) whose round `p` (the element of state() after the step with spawn.id ==
    ///   e.projectile_id; it stays there, despawning, until the next step) has no
    ///   `scratch.struck_agent`, has `live.motion != k_attached`, and, when `r =
    ///   contactRule(p, e.tick).proximity_radius` is > 0, is clear of every agent `a` of state()
    ///   as it was BEFORE the step: `|p.live.position - c| > r + h / 2 + |p.live.position -
    ///   p.live.prev_position| + k_proximity_lead_clearance_mm`, with `h =
    ///   suitCapsule(a.spawn.suit_type).heightMm()` and `c = a.live.body.position + (0, 0, h / 2)`.
    /// \detail So a round that ends on a surface, a structure, a deployable, another round, or by
    ///   its own fuse or countdown while stuck to a surface is reported, and so is a
    ///   proximity-armed round (a grenade launcher's, a bouncy grenade, a mortar shell past its
    ///   bounce window) that blows up clear of every agent. A round that ends on an agent's
    ///   capsule, rides an agent, or blows up with a live proximity fuse within that reach of any
    ///   agent (the local agent included; whatever ended it) is not. An event whose round state()
    ///   lacks is not reported. Each forward step reports its own blasts only, but a round that a
    ///   snapshot re-adopted alive after an earlier predict() reported its blast can be reported
    ///   again by a later predict(): callers dedupe by projectile_id (OwnBlastLeads,
    ///   session/sound_feed.hpp).
    std::vector<ExplosionEvent> explosions;
    /// \brief With RemoteRoundSource::k_feed: every remote agent round (isRemoteAgentRound) that
    ///   this predicted step ended on or near an agent or attached to one, in the result's
    ///   projectile order: one whose state in the result has `live.should_despawn` and
    ///   `scratch.struck_agent` set (k_struck, agent_id = that agent); one that is `k_attached` in
    ///   the result and was not `k_attached` (or was absent) before the step (k_attached, agent_id
    ///   = `live.attached_agent`); or one with `live.should_despawn` and no struck agent for which
    ///   firstAgentContact (client/round_contact.hpp) of its result state with should_despawn
    ///   cleared, against contactTargetOf of every agent of the result at the produced tick, is a
    ///   k_proximity contact (k_near, agent_id = that contact's agent). The k_near test cannot tell
    ///   a proximity detonation from a solid, fuse or lifetime end (or a round-round end) of a
    ///   round within proximity reach of an agent: such a round is reported too, and the
    ///   reconstructor drops that note when its own truth ends at that tick
    ///   (RemoteProjectileReconstructor::notePredictedContact's `untouched`). `position` is its
    ///   `live.position` in the result, `tick` the produced tick. The result is the step's kept
    ///   result after the endRound removal. Every round the kill guard (GameClient class \detail)
    ///   removed is reported after those, from the attempt it was removed from, by the same rule;
    ///   one that rule does not name (a bounce or a blast) is reported as k_near with agent_id the
    ///   target of the first lethal DamageEvent naming it. Empty with k_snapshots; reconciliation
    ///   replays never report.
    std::vector<FedRoundContact> fed_round_contacts;
};

/// \brief Client-side simulation: runs the same deterministic stepWorld kernel locally to predict
///   ahead of the authoritative server, then reconciles on each snapshot by rolling back to it and
///   replaying the client's own logged controls and actions forward.
/// \detail Every other agent is predicted with the controls its own state carries (its view,
///   laser bit and held levels) and an empty action list, so a remote keeps moving as it last did
///   on the server and never fires, switches, jumps or dashes in prediction (predict()).
///   Headless (no SDL) so it's unit-testable and the app can wrap it.
/// \detail Predicted history: after every predict() step and every replayed step of
///   applySnapshot the client keeps that tick's agents and projectiles as the step left them (after
///   the endRound removal), at most `input_log_capacity` ticks, oldest dropped first; empty at
///   construction. applySnapshot reads it at the snapshot tick and replaces it (see there).
/// \detail Remote agents' rounds. With RemoteRoundSource::k_snapshots (the default) they come
///   from full snapshots as described at applySnapshot. With k_feed they enter only through
///   addRemoteRounds and live in state() and the predicted history like any round: predicted
///   steps move them, push and damage agents with them, and end them; a replay starts them from
///   the predicted history at the snapshot tick and re-adds each at the tick addRemoteRounds
///   added it. Kill guard (k_feed only, every predict() step and every replayed step): let K be
///   the ids named by `projectile_id` of the step's DamageEvents on agents of the step's start
///   world that its result lacks, restricted to remote agent rounds of the start world; while K
///   is not empty, the step is redone from the same start world and input without the rounds in
///   K; the last attempt's result and events are kept (its state, presentation fold, predicted
///   damage, PredictedTick and history), with any death it still produces. So a remote agent
///   round never removes an agent from the prediction; such deaths come from snapshots.
/// \detail The "own-round count" of a logged action: 0 when its `first_projectile_id` is 0; 1 for
///   a `k_arm_throw`; for a `k_fire`, the `pellets` of `weapons[slot]` in the local agent's
///   loadout (its body's, else the one remembered through the constructor or setAgentLoadout,
///   else 1); 0 for every other action. Its projectiles are the ids `first_projectile_id` ..
///   `first_projectile_id + own-round count - 1`.
/// \todo ISSUE 26-09-02-07 Unified simulation buffer and future positioning (design note)
class GameClient {
   public:
    /// \brief Constructs from the server's initial state.
    /// \detail `initial` is the world as of the server's tick-0 snapshot (the client and server
    ///   must start from the same state) -- in practice the Welcome, which carries every agent's
    ///   loadout: the loadout of every agent in `initial` is remembered as if setAgentLoadout had
    ///   been called for it. `local_agent_id` is the server-assigned id of the agent this client
    ///   controls. Authored actions get consecutive seqs from `first_action_seq` on. The client
    ///   keeps `map` without its skybox pixels (`dropSkyboxPixels`): it only predicts, never
    ///   renders the sky.
    /// \pre `first_action_seq > 0`.
    GameClient(GameMap map, std::uint64_t local_agent_id, WorldState initial,
               std::size_t input_log_capacity, std::uint64_t first_action_seq = 1);

    /// \brief Constructs from the server's initial state on a shared, immutable map.
    /// \detail Same as the by-value constructor, but the client keeps `map` alive instead of
    ///   copying it, so rebuilding a client on the same map (every Welcome) costs no map copy.
    /// \pre `map` is non-null; `first_action_seq > 0`.
    GameClient(std::shared_ptr<GameMap const> map, std::uint64_t local_agent_id, WorldState initial,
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
    ///   other agent gets the controls its own state carries and an empty action list.
    /// \detail Stamps the controls with the tick this step produces (the tag the server applies
    ///   them at) -- required for reconciliation replay to converge. The local agent's performed
    ///   actions (`WorldStepEvents::actions` of this step) get consecutive seqs starting at
    ///   nextActionSeq(), which advances by their number. Logs the stamped controls and the
    ///   actions and returns them. `debug_out`, if non-null, receives the predicted tick's
    ///   per-agent debug samples (see stepWorld's `debug_out`). `melee_swings` = the step's
    ///   `WorldStepEvents::melee_swings` with owner == the local agent id. `fires`, `explosions`,
    ///   `local_blocked_hit` and `fed_round_contacts` as PredictedTick documents; reconciliation
    ///   replays inside applySnapshot report none. With RemoteRoundSource::k_feed the step runs
    ///   under the kill guard (see the class).
    /// \detail Every agent other than the local one is stepped with the controls its own state
    ///   carries: `withHeld(PlayerControls{tick: the tick produced, laser_held: look.laser_on,
    ///   view_yaw: look.view_yaw, view_pitch: look.view_pitch}, look.held)`, no aim target, and no
    ///   actions. So between snapshots a remote keeps the levels, view and laser bit of the newest
    ///   snapshot (or of its own newest predicted step, which writes the same back), and never
    ///   fires, jumps or dashes in the prediction.
    /// \detail Removes from the step's result every round endRound ended at a tick before the
    ///   produced tick (see there), then appends the predicted tick to the predicted history.
    [[nodiscard]] PredictedTick predict(PlayerInputState local_input,
                                        std::vector<AgentDebugSample>* debug_out = nullptr);

    /// \brief The seq the next authored action gets; pass it to a rebuilt client.
    [[nodiscard]] std::uint64_t nextActionSeq() const { return m_next_action_seq; }

    /// \brief Applies the server's verdicts on logged actions, in order.
    /// \detail `k_rejected`: the action leaves the log, and at once: its predicted projectiles
    ///   (its own-round count, see the class, the body being the local agent of state()) are
    ///   removed from state() and from every tick of the predicted history, so no later
    ///   applySnapshot brings them back; when the action is a placement (a `k_arm_throw` of a
    ///   placing arm item, `armPlaces`) whose newest predicted or replayed step created a
    ///   deployable, that deployable (same id, owned by the local agent) is removed from state().
    ///   Nothing is removed when the placement was blocked, when the deployable is already gone, or
    ///   when that step performed several placements of the local agent and created a different
    ///   number of deployables (then it stays until the next snapshot). A protector turret the
    ///   placement's step destroyed stays destroyed until the next snapshot. `k_applied_late`: the
    ///   action is replayed at `applied_at` (as a late action, with its own tick) instead of at its
    ///   own tick. A verdict for a seq not in the log is ignored. The erased rounds leave state()
    ///   at once, so a caller that observes state() each tick (RoundLedger) ends their trails at
    ///   their last observed position. A blast the caller already led for such a round is not
    ///   undone.
    void applyVerdicts(std::vector<ActionVerdict> const& verdicts);

    /// \brief Ends round `projectile_id` on the server's word: the server's k_explosion or
    ///   k_despawn event for it, `end_tick` the event's tick (the server world at `end_tick` still
    ///   holds the round, flagged `should_despawn`; every later world lacks it), or a round listing
    ///   of tick `end_tick` that lacks it (the server's world lost it at or before `end_tick`).
    /// \detail Every world after `end_tick` loses the round, none at or before it: every projectile
    ///   with that id is removed from state() at once when state().tick is after `end_tick`, and
    ///   from every tick of the predicted history after `end_tick` (ticks at or before it keep it).
    ///   It also forgets every join (addRemoteRounds) of that id, so no later replay re-adds the
    ///   round, and a later addRemoteRounds does not add that id while the entry lasts.
    ///   Until an applySnapshot whose `authoritative.tick >= end_tick` returns, every predict()
    ///   step and every replayed step producing a tick after `end_tick` removes that id from its
    ///   result before the step is kept: so neither a history seed, nor a full snapshot older than
    ///   `end_tick` that carries the round, nor an in-flight or late action the replay re-applies,
    ///   nor a call made while state().tick is at or before `end_tick` keeps it past `end_tick`.
    ///   That applySnapshot forgets the id. A second call for the same id keeps the earlier of the
    ///   two ticks. An id state() does not hold (the prediction already ended the round, or never
    ///   had it) changes nothing in state(). It acts on whatever round has that id; the session
    ///   passes the k_explosion and k_despawn events of the local agent's rounds and of every other
    ///   agent's agent-minted id (isAgentMintedProjectileId), and every id
    ///   RemoteProjectileReconstructor::adoptListing ended. When the prediction flagged the round
    ///   at `end_tick` too, the call changes nothing in state() or in any later apply.
    void endRound(std::uint64_t projectile_id, TickPoint end_tick);

    /// \brief Sets where remote agents' rounds come from (see the class \detail).
    /// \detail k_feed: every remote agent round (isRemoteAgentRound) leaves state() and every tick
    ///   of the predicted history at once, and every join (addRemoteRounds) is forgotten.
    ///   k_snapshots: every join is forgotten; state() is unchanged (its remote agent rounds stay
    ///   until a full snapshot replaces them). A call with the current source changes nothing.
    void setRemoteRoundSource(RemoteRoundSource source);

    /// \brief The current RemoteRoundSource (k_snapshots after construction).
    [[nodiscard]] RemoteRoundSource remoteRoundSource() const { return m_remote_source; }

    /// \brief Adds remote agents' rounds the client has just learned of to the prediction at
    ///   state().tick ("joins" them).
    /// \pre Every round is stepped to state().tick: its state is that round's at the end of tick
    ///   state().tick (as RemoteProjectileReconstructor::newRounds() after step(state().tick,
    ///   ...)). Violated: it is added as given, so the prediction flies it from the wrong tick.
    ///   Every round's `spawn.weapon != k_none` (isPredictableRemoteRound's).
    /// \detail With k_snapshots: changes nothing. With k_feed, each round in order is added unless
    ///   it is not a remote agent round (isRemoteAgentRound), it is not a predictable remote round
    ///   (isPredictableRemoteRound: beams and hover mines are never added), its
    ///   `spawn.spawn_timestamp` is after state().tick, state() already holds its id, or endRound
    ///   has an entry for its id. Added: appended to state().projectiles; appended to the predicted
    ///   history's frame of state().tick when the history's newest frame has that tick; and
    ///   remembered as a join at state().tick, which every later applySnapshot whose replay
    ///   produces that tick repeats (see there). Nothing else of state() changes.
    void addRemoteRounds(std::span<ProjectileState const> rounds);

    /// \brief Server-authoritative correction: adopts `authoritative` (tick S <= the client's
    ///   current tick) and replays the ticks after it in APPLY mode for the local agent, so
    ///   prediction continues from corrected ground truth.
    /// \param full Whether `authoritative` carries the viewer's rounds
    ///   (SnapshotSections::k_projectiles). A round it could carry and lacks has ended. false: it
    ///   says nothing about rounds.
    /// \detail Replay inputs: `actions_received` is the snapshot's marker: the highest seq of this
    ///   client's actions the server had taken when it produced S (`k_every_action_received`, the
    ///   default, when every logged action counts as received). Each replayed tick t gets the
    ///   logged controls of t and, in this order, the logged actions with no verdict whose tick is
    ///   t; for t = S + 1 only, the logged actions with no verdict, tick at/before S and a seq
    ///   above `actions_received` (still in flight: the server may yet apply them late), in tick
    ///   order and passed with their own tick, i.e. late; then the logged actions with a
    ///   `k_applied_late` verdict whose `applied_at` is t (passed late the same way); remotes get
    ///   the controls their own state carries (as predict()) and no actions. Controls logged
    ///   at/before S are dropped; a no-verdict action at/before S with a seq at/below
    ///   `actions_received` is not replayed (it is in the snapshot); a no-verdict action leaves the
    ///   log once `S >= tick + k_action_late_window_ticks ticks`; an applied-late action leaves it
    ///   once `S >= applied_at`. Every replayed step passes stepWorld's `prejudged_agent` = the
    ///   local agent: a logged action's basis is never judged or re-based in the replay (it keeps
    ///   its own basis; only the server's k_rejected verdict refuses an action); the
    ///   projectile-id check and every gate still apply. Deployables are the snapshot's (plus the
    ///   own placements the replay re-creates) on every kind of call.
    /// \detail Late judgement: every replayed step whose action list holds an action with a tick
    ///   before the step's produced tick (an in-flight action at S + 1, an applied-late action at
    ///   its `applied_at`) passes stepWorld's `late_frames`: the agents of the predicted history
    ///   before the call at every tick from `S - (k_action_late_window_ticks - 1)` ticks up to S
    ///   (exclusive) that it holds, the replay's start world at S, and the world of every replayed
    ///   tick before the step. Every other replayed step passes none. So the replay judges a late
    ///   round and back-dates a late impulse as the server does against its history; when the
    ///   prediction was exact (every frame equals the server's world at that tick) the replay
    ///   reproduces the server's world. Frames before S are the client's own prediction, which may
    ///   already show the action's in-time effect (the author's own in-time displacement, a
    ///   target's knock from a round that already hit it), and its remotes are the client's
    ///   prediction of them; the result then differs from the server's until a snapshot at or after
    ///   the applied tick. A tick before S the predicted history lacks (it was emptied, or nothing
    ///   was predicted there) gives no frame, and that catch-up tick is not judged. On an
    ///   incomplete snapshot the uncovered agents enter the start world as predicted at the
    ///   client's tick (see Incomplete below), so the frame at S and the replayed frames hold them
    ///   there, not where the server had them.
    /// \detail Full and complete (`full` and `complete` true, the defaults): the replay starts from
    ///   `authoritative` as given, projectiles and explosions included, and state() keeps what the
    ///   replay produced (RemoteRoundSource::k_feed changes both, see below).
    /// \detail Lean or incomplete (`full` false, or `complete` false, which treats `full` as
    ///   false), when the predicted history holds tick S (a "history hit"): the replay starts from
    ///   `authoritative` with the history's projectiles at S instead of `authoritative`'s own, less
    ///   (a) every k_flag_throw round whose id is not flagProjectileId(i, launches) of a flag i
    ///   that is k_flying in `authoritative` (a matching one is kept as it was, owner and spawn
    ///   tick included) and (b) every round whose id lies in `first_projectile_id` .. `+ own-round
    ///   count - 1` (body: the local agent of the replay's start world) of a logged action some
    ///   replayed step passes (a no-verdict action with tick after S; an in-flight one when S + 1
    ///   is replayed; an applied-late one whose `applied_at` is replayed), so no id is in flight
    ///   twice; an action no step passes keeps its rounds, and nothing is removed for (b) when the
    ///   start world holds no local agent. Then every k_flying flag of `authoritative` whose
    ///   projectile the start world lacks gets it rebuilt (flagProjectileFromState, owner
    ///   UINT64_MAX: no agent's). After the replay state() keeps the replayed projectiles; its
    ///   explosions are those of state() before the call.
    /// \detail Lean or incomplete without tick S in the history (a "history miss": no predict()
    ///   since construction or since the last miss reached S, or S lies more than
    ///   `input_log_capacity` ticks back): the replay starts from `authoritative`'s projectiles
    ///   plus the rebuilt projectile (as above) of every k_flying flag whose projectile is in
    ///   neither `authoritative.projectiles` nor state() before the call; afterwards state()'s
    ///   projectiles are those of state() before the call plus the rebuilt flag rounds, its
    ///   explosions those of state() before the call, and the predicted history is emptied.
    /// \detail Incomplete (`complete` false, a snapshot tick decoded from some but not all of its
    ///   parts, see ReceivedSnapshot::complete), uncovered agents. On a history hit, every agent of
    ///   the history at S whose agent_id `authoritative` lacks joins the replay's start world in
    ///   its history state, placed right after the nearest agent before it in the history's agent
    ///   order that the start world already holds (first when none), so the start world keeps the
    ///   history's order; it is folded and replayed exactly like an agent of `authoritative` (steps
    ///   (1) and (3) of presentation(), not (2)) and keeps its replayed state and presentation; one
    ///   the replay kills is gone after the call. When the local agent joins this way, its history
    ///   state already performed every logged action at/before S: no in-flight action and no
    ///   applied-late action whose own tick is at/before S is passed in the replay (only logged
    ///   actions with a tick after S are). Every agent of state() before the call that
    ///   `authoritative` lacks and that is not joined this way (on a history hit: one the history
    ///   at S lacks; on a history miss: every one) is appended to the start world in its state
    ///   before the call, in its order in state(), takes part in every replayed step, and is set
    ///   back to its state and presentation() entry before the call afterwards (appended after the
    ///   other agents when the replay killed it); what it does to other agents during the replay
    ///   is not specified. The authoritative changes (presentation()) are folded for the agents of
    ///   `authoritative` only, and only their predicted hits at or before `authoritative.tick` are
    ///   forgotten: an uncovered agent's predicted damage yaw or shield block still counts as
    ///   predicted when a later snapshot reveals that hit (see presentation()). The input and
    ///   action logs are pruned by `authoritative.tick` as for a complete snapshot.
    /// \detail Equivalence: when `authoritative` is the world the uninterrupted prediction held at
    ///   S (for a lean call without projectiles and explosions; for an incomplete call with any
    ///   subset of its agents, in the prediction's order), every logged action at/before S has a
    ///   seq at/below `actions_received`, no logged action has a verdict, no endRound entry
    ///   disagrees with the prediction and the history holds S, state() after the call equals
    ///   state() before it, every field (flying flags included).
    /// \detail History: after the call the predicted history holds exactly the replayed ticks
    ///   (S, now], each as the replay left it, except after a history miss (emptied). The
    ///   ended-round entries of endRound with an end tick at/before S are forgotten.
    /// \detail With RemoteRoundSource::k_feed, state()'s explosions after any call are those of
    ///   state() before it, and `authoritative.explosions` has no effect.
    /// \detail RemoteRoundSource::k_feed changes the projectiles as follows; everything else is as
    ///   above. (1) No remote agent round (isRemoteAgentRound) of `authoritative` enters the replay
    ///   or state(), whether the call is full or not. (2) Full and complete with a history hit (the
    ///   history holds S): the replay's start projectiles are those of the history at S, in that
    ///   order, with each round that is not a remote agent round replaced by `authoritative`'s
    ///   round of the same id or dropped when `authoritative` lacks that id; then every round of
    ///   `authoritative` that is not a remote agent round and that the history at S lacks is
    ///   appended in `authoritative`'s order. (3) Lean or incomplete with a history hit: as above
    ///   (the history's projectiles at S, remote agent rounds included, with the flag and
    ///   re-applied-action rules, which never remove a remote agent round). (4) Every replayed step
    ///   producing tick t re-adds, after its endRound removal and before it enters the history,
    ///   every join at t (in the order addRemoteRounds added them) whose id the world lacks and
    ///   that has no endRound entry with an end tick before t, so the replay holds a joined round
    ///   from its join tick on exactly as the uninterrupted prediction did; the kill guard (class
    ///   \detail) applies to every replayed step. (5) The history lacks S, for any call, full
    ///   ones included (for a lean or incomplete call this is the "history miss" above; a full call
    ///   with k_feed reads the history only to tell this case apart): the replay runs without
    ///   remote agent rounds and re-adds no join; afterwards state() holds the remote agent rounds
    ///   state() held before the call (a lean or incomplete call puts back all its pre-call
    ///   projectiles anyway; a full call appends them after the replayed projectiles, in their
    ///   order before the call, minus ids with an endRound entry whose end tick is before
    ///   state().tick); every join is forgotten; and the predicted history is emptied when state()
    ///   before the call held a remote agent round; otherwise it is as described above for that
    ///   call (a lean or incomplete miss empties it, a full call keeps the replayed ticks). (6)
    ///   After the call every join at a tick at or before S is forgotten. Equivalence: when
    ///   `authoritative` equals the uninterrupted prediction's world at S in every field but its
    ///   remote agent rounds and its explosions (both ignored) and the order of its projectiles
    ///   (a history hit takes the history's), and the other conditions of the equivalence
    ///   paragraph above hold, a call with a history hit leaves state() equal to state() before
    ///   it in every field, its remote agent rounds, explosions and projectile order included.
    /// \todo ISSUE 26-12-24-05 GameClient::applySnapshot has a parameter that no caller needs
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

    /// \brief The predicted world: the last snapshot advanced by the replayed and predicted ticks
    ///   (every remote on the controls its own state carries, see predict()).
    /// \detail Right after construction, before any predict(), state() is `initial` as given.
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
    ///   `previous_slot`, `hand_slot`, `spin_rising`, `slot_paths`, the respawn clears); (2) the
    ///   authoritative changes below, for every agent present both in `authoritative` and in the
    ///   previously applied snapshot (nothing on the first snapshot, nothing for a new agent);
    ///   (3) every replayed step with its own events, exactly as predict() folds.
    /// \detail The authoritative changes of an agent, `was` its state in the previously applied
    ///   snapshot and `now` in `authoritative`, "hit" meaning `now.live.vitals.last_damage` is set
    ///   and `was`'s is empty or earlier:
    ///   - dash: `now.live.vitals.overcharge_remaining_ns > was`'s and no hit sets
    ///     `last_dash_at = present`, where present is state().tick before the applySnapshot call
    ///     (the client's present, not the snapshot's tick), when that moves it forward. Not for
    ///     the local agent (its prediction reports its
    ///     own dashes). Accepted approximations: a 0-damage shock hit (it raises the overcharge
    ///     without touching `last_damage`) reads as a dash, a dash and a hit in the same snapshot
    ///     interval give no dash, and a dash while a longer overcharge is still running is missed.
    ///   - shield block: a hit with `now.live.vitals.shield < was`'s sets `last_shield_block =
    ///     present` when no predicted or replayed step already sampled that hit's shield block (a
    ///     `shield_blocked` sample of that agent at the tick `*now.live.vitals.last_damage`, which
    ///     keeps its predicted stamp), and that moves it forward: `last_shield_block` never moves
    ///     back. Every agent,
    ///     the local one included.
    ///   - damage yaw: a hit that no predicted or replayed step reported (no sample of that agent
    ///     with a `damage_yaw` at the tick `*now.live.vitals.last_damage`) sets `last_damage_yaw =
    ///     damageYawToward(was.velocity - now.velocity)` (mm/s, physics_world.hpp), the horizontal
    ///     velocity loss the way stepWorld's environment damage points its yaw; unchanged when that
    ///     loss has no horizontal length. Every agent. Accepted approximation: a hit the armour
    ///     reduction removes whole (applyDamage moves `last_damage` but no `DamageEvent` and no
    ///     `damage_yaw` follow) counts here as an unreported hit, so the client flashes the hurt
    ///     ring with a velocity-derived yaw where the host flashes it with the last real hit's yaw.
    /// \detail So for another agent a joined client shows: a dash and a shield block when a
    ///   snapshot reveals them (stamped at the client's present, so the whole flash
    ///   shows at any render lead), a hit's direction approximated from the velocity it lost unless
    ///   the client's own prediction produced that hit, and the ski and support values of its
    ///   prediction on its carried controls. Nothing extra rides the wire.
    [[nodiscard]] WorldPresentation const& presentation() const { return m_presentation; }

    TickPoint tick() const { return m_world.tick; }
    std::uint64_t localAgentId() const { return m_local_agent_id; }

   private:
    // Order must match m_world.agents (WorldInput is parallel-by-index); every agent but the
    // local one gets the controls its own state carries and an empty action list -- see predict().
    WorldInput buildInput(AgentInput const& local_input) const;

    // Applies the sticky constraint override (if set) to m_world -- see
    // setConstraintOverride.
    void applyConstraintOverride();

    // Applies the sticky match override (if set) to m_world -- see
    // setMatchOverride.
    void applyMatchOverride();

    // Writes every remembered loadout into the m_world agent with the same id -- see
    // setAgentLoadout.
    void applyLoadouts();

    /// \brief The own-round count (see the class) of `action`, its loadout taken from `body` when
    ///   non-null, else from the remembered loadout of the local agent.
    [[nodiscard]] std::size_t ownRoundCount(AgentAction const& action,
                                            PlayerState const* body) const;

    /// \brief Removes from `world->projectiles` every round with an m_ended_rounds entry whose end
    ///   tick is before `world->tick`.
    void removeEndedRounds(WorldState* world) const;

    /// \brief stepWorld(`start`, `input`, ...) under the kill guard (see the class) when the source
    ///   is k_feed, a single stepWorld otherwise. `*events` (cleared first) receives the kept
    ///   attempt's events and `*debug_out`, when non-null, its debug samples. When `guarded` is
    ///   non-null, every round a discarded attempt removed is appended to it as the PredictedTick
    ///   fed_round_contacts rule reports a removed round, attempt by attempt.
    [[nodiscard]] WorldState stepGuarded(WorldState const& start, WorldInput const& input,
                                         WorldStepEvents* events,
                                         std::vector<AgentDebugSample>* debug_out,
                                         std::optional<std::uint64_t> prejudged_agent,
                                         std::span<LateJudgeFrame const> late_frames,
                                         std::vector<FedRoundContact>* guarded) const;

    /// \brief Appends to `*out`, in `result`'s projectile order, the PredictedTick
    ///   fed_round_contacts entries of the step from `start` to `result`: with `removed` empty,
    ///   every remote agent round that rule names; otherwise only the rounds whose id is the first
    ///   of an entry (id, lethal target) of `removed`, each reported (k_near with that target when
    ///   the rule names no agent).
    void appendFedContacts(WorldState const& start, WorldState const& result,
                           std::span<std::pair<std::uint64_t, std::uint64_t> const> removed,
                           std::vector<FedRoundContact>* out) const;

    /// \brief Appends to m_world.projectiles every join at m_world.tick, in join order, whose id
    ///   m_world lacks and that has no m_ended_rounds entry with an end tick before that tick.
    void readdJoins();

    /// \brief Appends {m_world.tick, m_world.agents, m_world.projectiles} to m_history, dropping
    ///   the oldest frame beyond m_log_capacity (its vectors are reused).
    void appendHistory();

    /// \brief Pairs the local agent's placement records of one step's `events` (`k_arm_throw`
    ///   with `armPlaces` of its arm in `before`) with the deployables the step minted for it
    ///   (ids at/above `before.next_deployable_id` in `after`, owner the local agent, not a hover
    ///   mine, ascending): the k-th record's logged action (by seq) gets the k-th id when the
    ///   counts match, every one nullopt otherwise.
    void notePlacements(WorldStepEvents const& events, WorldState const& before,
                        WorldState const& after);

    /// \brief Appends to `*world` the flag projectile (flagProjectileFromState, owner UINT64_MAX)
    ///   of every k_flying flag whose projectile id is in neither `world->projectiles` nor
    ///   `preserved`, and returns the appended ids in flag order.
    static std::vector<std::uint64_t> rebuildMissingFlagProjectiles(
        WorldState* world, std::vector<ProjectileState> const& preserved);

    // Folds the authoritative changes between `previous` and `authoritative` into m_presentation
    // and sets m_last_authoritative to `authoritative` -- see presentation().
    // `present` is state().tick before the applySnapshot call. Drops the m_predicted_damage and
    // m_predicted_shield_blocks entries at or before `authoritative.tick`: all of them when
    // `complete`, otherwise only those of agents `authoritative` carries.
    void foldAuthoritativeChanges(WorldState const& authoritative,
                                  std::optional<WorldState> const& previous, TickPoint present,
                                  bool complete);

    // Appends to m_last_authoritative every agent of `previous` whose id m_last_authoritative
    // lacks, in their order in `previous` -- see lastSnapshot().
    void keepUncoveredAuthoritative(std::optional<WorldState> const& previous);

    // Records (agent, tick) for every sample of `events` with a damage_yaw at `tick`, and
    // separately for every sample with shield_blocked.
    void notePredictedDamage(WorldStepEvents const& events, TickPoint tick);

    std::shared_ptr<GameMap const> m_map;
    std::uint64_t m_local_agent_id;
    WorldState m_world;
    WorldPresentation m_presentation;
    // The snapshot applySnapshot last adopted, for deriving what the next one changed.
    std::optional<WorldState> m_last_authoritative;
    // (agent id, tick) of every damage yaw a predicted or replayed step reported after the last
    // adopted snapshot's tick that carried that agent.
    std::vector<std::pair<std::uint64_t, TickPoint>> m_predicted_damage;
    // (agent id, tick) of every shield block a predicted or replayed step sampled after the last
    // adopted snapshot's tick that carried that agent.
    std::vector<std::pair<std::uint64_t, TickPoint>> m_predicted_shield_blocks;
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
    // `placed_deployable_id`: the deployable the newest predicted or replayed step performing
    // this placement minted for it (see notePlacements), nullopt when none or unpaired.
    struct LoggedAction {
        AgentAction action;
        std::optional<TickPoint> applied_at;
        std::optional<std::uint64_t> placed_deployable_id;
    };
    std::deque<LoggedAction> m_action_log;
    std::uint64_t m_next_action_seq;
    // Every agent's loadout as the Welcome and k_agent_loadouts delivered it (agent id ->
    // loadout); see setAgentLoadout.
    std::unordered_map<std::uint64_t, AgentLoadout> m_loadouts;
    // One predicted or replayed tick as the step left it; see the class's predicted history.
    struct PredictedFrame {
        TickPoint tick = tickFromNanos(0);
        std::vector<PlayerState> agents;
        std::vector<ProjectileState> projectiles;
    };
    std::deque<PredictedFrame> m_history;
    // Round id -> the earliest end tick endRound recorded for it.
    std::unordered_map<std::uint64_t, TickPoint> m_ended_rounds;
    RemoteRoundSource m_remote_source = RemoteRoundSource::k_snapshots;
    // A remote agent round addRemoteRounds added at `tick`, as added (a "join").
    struct Join {
        TickPoint tick = tickFromNanos(0);
        ProjectileState round;
    };
    std::vector<Join> m_joins;
};

}  // namespace unbound
