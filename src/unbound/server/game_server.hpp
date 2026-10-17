#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "src/unbound/core/types.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/server/overtime.hpp"
#include "src/unbound/sync/state_history.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/game_mode.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/match_event.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"

namespace unbound {

/// \brief Per-agent session stats, accumulated AUTHORITATIVELY (server-only) from stepWorld's
///   event stream plus top-speed sampling.
/// \detail Keyed by the stable agent id, so they persist across death/respawn (resetAgent keeps
///   the id). NOT part of WorldState / snapshots -- broadcast separately for the client
///   scoreboard. `captures`/`returns` come from the flag event stream: a `FlagEvent::k_captured`
///   credits its `agent` with a capture; a `FlagEvent::k_returned` with `agent != 0` credits its
///   `agent` with a return; a timed return (`agent == 0`) credits nobody. `midairs` counts midair
///   contacts, credited to source_owner: +1 per DamageEvent of the tick with `midair` and source
///   k_projectile, and +1 per one with `midair` and source k_explosion for which the tick holds no
///   `midair` k_projectile DamageEvent with the same source_owner and target_agent (a contact
///   blast carries the hit alone only when the direct contact dealt nothing).
struct PlayerStats {
    std::int64_t kills = 0;
    std::int64_t deaths = 0;
    std::int64_t damage_dealt = 0;  // to OTHER agents (self-damage excluded)
    std::int64_t damage_taken = 0;
    std::int32_t top_speed_mm_s = 0;
    std::int64_t captures = 0;
    std::int64_t returns = 0;
    std::int64_t midairs = 0;
};

/// \brief Adds `from` into `into`: kills, deaths, damage_dealt, damage_taken, captures, returns
///   and midairs add; top_speed_mm_s becomes the larger of the two. Pure.
void foldStats(PlayerStats& into, PlayerStats const& from);

/// \brief The authoritative, headless game server: owns the canonical WorldState and advances it
///   one fixed tick at a time via stepWorld -- the exact same deterministic kernel the client
///   runs, with no SDL/render dependency.
/// \detail Clients feed per-agent inputs (latest-wins) and read serialized snapshots; the retained
///   history is for a future rewind/correction consumer (unbuilt). Agent ids are server-assigned
///   starting at 1 (0 is reserved for a client's local ego). Unlike the local prototype there is
///   no never-removed "ego": every agent is removed on death.
class GameServer {
   public:
    /// \brief Empty world (just the slice); populate it with addAgent -- the dedicated-server
    ///   "players join over time" flow.
    /// \detail Seeds `m_world.flags` from `map`'s own `k_flag_stand` objectives (`initialFlags`).
    GameServer(GameMap map, Slice slice, std::size_t history_capacity);

    /// \brief Pre-composed world -- the listen-server/host flow, where the world already holds
    ///   the host's ego (conventionally k_ego_agent_id) plus any bots.
    /// \detail Future addAgent ids continue past the highest id already present; likewise future
    ///   addDeployable ids continue past the highest DeployableSpawn::id already in
    ///   `initial.deployables`. `initial.flags` is kept as given when non-empty; an empty vector is
    ///   seeded from `map`'s own `k_flag_stand` objectives (`initialFlags`), same as the other
    ///   constructor. Every agent already in `initial.agents` gets the same default `nameOf` as
    ///   `addAgent` would give it (`botDisplayName` of its own `suit_type`, overridable by
    ///   `setAgentName`) and `isPresent` true, exactly as if it had just been added -- there is no
    ///   "pre-composed and not yet counted" state.
    GameServer(GameMap map, WorldState initial, std::size_t history_capacity);

    /// \brief Replaces the map and world for a new match on `map`, keeping the session's roster
    ///   and chat: a server-administered map change (see server/chat_commands.hpp).
    /// \detail Replaces `m_map` and `m_world`; `initial.flags` empty is seeded from `map`'s own
    ///   `k_flag_stand` objectives (`initialFlags`), same as the constructors. Clears the history
    ///   (re-recording the fresh state as its baseline, like a constructor), every
    ///   buffered/queued input, the `lateControlsDropped()`, `lateActionsApplied()`,
    ///   `actionsRejected()`, `stats()`, every uid association (`setAgentUid`'s bookkeeping),
    ///   `teamScores()`, the current round's eliminations, and the match-over flag/winner. Also
    ///   drops `nameOf`/`isPresent` bookkeeping for every currently departed id (its name and stats
    ///   row are gone for good); a PRESENT id's own name survives. KEEPS team assignments
    ///   (`teamOf`) of every id without a body in `initial`, while every agent in `initial` takes
    ///   its own `team_id` as its team (so a rebuilt bot follows its re-resolved team), recorded
    ///   as the constructor records it: a team-0 body holds no assignment at all, so a later
    ///   `assignTeam` on it is a first assignment, never a switch;
    ///   `recentChat()`, the match queue/ladder, the next agent id counter, the active
    ///   ModeRules and the auto-join parity cursor. Finishes by calling
    ///   `setModeRules(modeRules())`, which re-seeds the phase clock (warmup, or live for k_roam),
    ///   `m_world.rules.friendly_fire`/`flag_return_ns`, the round index and the live zone owners
    ///   against the NEW map's own zones.
    /// \pre Between ticks, same discipline as setConstraint.
    /// \todo ISSUE 26-09-29-14 Pouch Doxygen, test gaps and ArmPouch placement
    void resetWorld(GameMap map, WorldState initial);

    /// \brief Adds an agent (e.g. on connect) with a server-assigned stable id, which is returned
    ///   and also written into the stored agent's `agent_id`.
    /// \detail `uid` is the joiner's stable config uid if already known at spawn time (see
    ///   setAgentUid) -- 0 (default) when none was announced yet.
    std::uint64_t addAgent(PlayerState initial, std::uint64_t uid = 0);
    /// \brief `agent_id` leaves the match: its body is removed from the world and its scoreboard
    ///   row departs (or folds into a present twin, below).
    /// \detail Only a leaving player takes this path: a team change (`assignTeam`), spectating
    ///   (`assignSpectator`), a ladder promotion/demotion, and the round-end reset `tick()` runs
    ///   under `k_slice_wars` rules take the body alone and leave the agent present, its row,
    ///   name, team and uid association untouched.
    ///   With a uid that one or more other PRESENT agents also carry: this agent's stats
    ///   fold (`foldStats`) into the PRESENT claimant with the LOWEST agent id (deterministic on
    ///   the rare case that more than one live twin shares the uid) and this id vanishes from
    ///   `stats()`, `nameOf` and `teamOf`'s own bookkeeping (`isPresent` still reads true for it,
    ///   per its own "unknown id" rule); the survivor becomes the uid's owner. A folded-away id's
    ///   own uid association is dropped along with its row, so it can never resurface as a later
    ///   fold's survivor. Otherwise the row, name and team stay, `isPresent(agent_id)` turns
    ///   false, and a later `setAgentUid` with the same uid folds it. Without a uid the row stays
    ///   as a departed row for the rest of the match. Removing an unknown id is a no-op.
    void removeAgent(std::uint64_t agent_id);

    /// \brief The pouch `agent_id` would respawn with holding `item` on `suit`: `carriedArmPouch(
    ///   record.pouch, current world tick - record.at, suit, item)` when `agent_id` has a pouch
    ///   record, nullopt otherwise.
    /// \detail The record is written at the end of every `tick()` for every agent in the world
    ///   with `vitals.armor > 0` (its `items_ready`, `refill_remaining_ns` and the world tick
    ///   after the step), keyed by agent id, so it outlives the body on death like the team. A
    ///   flag carrier (`arm.item == ArmItem::k_flag`) is recorded as the empty pouch with a fresh
    ///   refill, `ArmPouch{0, 0}` (the pouch a flag release leaves), so a carrier who dies or
    ///   suicides respawns from zero aged by the time dead, not with the pouch from before the
    ///   grab. `removeAgent` erases the id's record, and `resetWorld` and every round
    ///   boundary erase all of them: a round-based round's end (live -> intermission, so the
    ///   intermission respawn starts full), `beginRound` (warmup or intermission -> live), a slice
    ///   wars round-end reset (elimination or capture), and a finished match's intermission ->
    ///   warmup. A continuous match's end (live -> intermission, e.g. CTF) is not a boundary;
    ///   its intermission -> warmup is. So a first spawn, a rejoin after removal, every agent after
    ///   `resetWorld`, and the first respawn after a boundary of an agent whose record the boundary
    ///   erased start full; a later death in the same round respawns from its new record. At each
    ///   of those round or match boundaries (not `resetWorld`) every live agent's arm pouch is set
    ///   full as well: `items_ready = armCapacity(suit, item)` minus its live placed items (the
    ///   `resetAgent` trim, floored at 0) and `refill_remaining_ns = 0`, so survivors start the new
    ///   round full too; a live flag carrier keeps its flag pouch. `addAgent` and `resetAgent`
    ///   leave records as they are.
    /// \pre `suit` valid.
    [[nodiscard]] std::optional<ArmPouch> carriedPouchFor(std::uint64_t agent_id,
                                                          suit::SuitType suit, ArmItem item) const;

    /// \brief Sets the display name the scoreboard shows for `agent_id`.
    /// \detail An empty `name` is ignored. Unknown ids are accepted (the name waits for the id).
    ///   Until called, an agent's name is `botDisplayName` of the suit it was added with.
    void setAgentName(std::uint64_t agent_id, std::string name);

    /// \brief The scoreboard name of `agent_id`: the last non-empty `setAgentName`, else the
    ///   `botDisplayName` default from `addAgent`, else "" for an id this server never saw.
    ///   Survives `removeAgent` until the row is folded away (see setAgentUid) or `resetWorld`.
    [[nodiscard]] std::string nameOf(std::uint64_t agent_id) const;

    /// \brief False exactly for an id that was removed by `removeAgent` and still has a stats row
    ///   waiting; true for every added, not-removed id, dead or alive, with or without a body
    ///   (spectating, between a team switch and its respawn, waiting on the ladder), and for an
    ///   unknown id.
    [[nodiscard]] bool isPresent(std::uint64_t agent_id) const;

    /// \brief Associates `agent_id` with a stable per-player uid. uid == 0 is a no-op.
    /// \detail Let `old` be the agent that last owned this uid. `old` departed: its stats are
    ///   folded (`foldStats`) into `agent_id`'s row and `old` disappears from `stats()`, `nameOf`
    ///   ("") and `isPresent` (true) -- one row per player, and `old`'s own uid association is
    ///   dropped along with its row, so it can never resurface as a later fold's survivor. `old`
    ///   still present: nothing moves now; when either of the two is later removed, its row folds
    ///   into the other (see removeAgent).
    ///   No previous owner, or `old == agent_id`: only the association is recorded. Calling it
    ///   twice with the same arguments changes nothing the second time. UNAUTHENTICATED: whoever
    ///   announces a uid inherits that uid's departed row, and a second live claimant inherits the
    ///   first's row when the first leaves; a connected player's row is never taken while it is
    ///   present (see game_config.hpp `player_uid`).
    void setAgentUid(std::uint64_t agent_id, std::uint64_t uid);

    /// \brief Server-authoritative (re)spawn: overwrite the agent with this id (keeping the id),
    ///   or add it if absent.
    /// \detail Used for respawn -- an agent keeps its id across death even though stepWorld prunes
    ///   its dead body. A no-op while that id is spectating: a spectator has no body until it
    ///   picks a team. Likewise a no-op while that id is eliminated from the current round (see
    ///   isEliminated) -- that is how LifeKind::k_round_based keeps a downed player down until the
    ///   next round starts. When `state`'s own loadout is not a mine loadout
    ///   (`!armCarriesMines(state.live.arm.item, state.spawn.arm_weapon)`, weapon.hpp), every one
    ///   of `agent_id`'s own live `DeployableKind::k_mine` deployables is zeroed (`hitpoints = 0`)
    ///   here -- the next tick's ordinary mine-chain explosion pass (world_step.cpp) detonates it
    ///   exactly like any other zeroed mine, so switching away from a mine loadout on respawn
    ///   always clears the field of it (so a mine cannot be kept across a loadout switch). The
    ///   spawned
    ///   pouch then starts at `armCapacity(state.spawn.suit_type, state.live.arm.item)` minus
    ///   `livePlacedCountForArm(deployables, agent_id, state.live.arm.item,
    ///   state.spawn.arm_weapon)` (floored at 0), whatever `state.live.arm.items_ready` held: the
    ///   owner's still-live mines (mine arm) or marker turrets (marker arm) keep their pouch slots
    ///   across a respawn or arm switch, as the Refill cap does while alive. Before that trim, when
    ///   `agent_id` has a pouch record (see `carriedPouchFor`), `state.live.arm.items_ready` and
    ///   `state.live.arm.refill_remaining_ns` are replaced by `carriedPouchFor(agent_id,
    ///   state.spawn.suit_type, state.live.arm.item)` and the trim then yields `min(carried,
    ///   capacity - live placed)`; with no record (none yet, or erased at a round or match
    ///   boundary, see `carriedPouchFor`) the pouch starts full (minus the trim) and
    ///   `refill_remaining_ns` is kept as given; a flag carrier's record is the empty pouch, so a
    ///   carrier's respawn starts from zero aged by the time dead. The record is not changed here.
    void resetAgent(std::uint64_t agent_id, PlayerState state);

    /// \brief Replaces a living agent's inventory in place -- `weapons`, `current_slot`, every
    ///   `slot_cooldown_remaining` zeroed, and every `magazine_rounds`/`magazine_reload_remaining`
    ///   re-stamped from the new weapons (same rule as a fresh spawn), the spin (`slots.spin_ns`)
    ///   reset to 0 -- leaving
    ///   position, velocity, energy, armor and shield untouched. The tutorial's weapon grants.
    /// \pre Between ticks. `validateLoadout(Loadout{that agent's suit_type, weapons})` holds and
    ///   `weapons[current_slot] != weapon::WeaponType::k_none`; a violation returns false and
    ///   changes nothing.
    /// \detail Returns false when `agent_id` has no body. The change reaches a predicting client
    ///   on its next snapshot like any authoritative overwrite (and the loadout through
    ///   `loadoutChanges`). No input carries a slot level (`select_slot` is an edge), so no input
    ///   of the agent can undo the grant: `slots.current` stays the granted slot until the agent
    ///   itself selects another.
    [[nodiscard]] bool setAgentWeapons(
        std::uint64_t agent_id,
        std::array<weapon::WeaponType, k_inventory_slot_count> const& weapons,
        std::uint8_t current_slot);

    /// \brief Server-authoritative suicide: drains this agent's armor so the NEXT tick's
    ///   stepWorld kills it exactly as any lethal hit would -- one death in the event stream
    ///   (killer == victim), counted by the stats, the ladder and the announcements alike.
    /// \detail Returns false when the id has no living body.
    /// \pre Call between ticks, same discipline as setConstraint.
    [[nodiscard]] bool killAgent(std::uint64_t agent_id);

    /// \brief Clears `agent_id`'s `spawn.hold_until_release` (SPAWN NOW), so its
    ///   spawn hold runs out on the following ticks: a body held at one tick becomes live on the
    ///   second following step (physics_world.hpp step's held-body rule).
    /// \detail Returns true when a flag was cleared; false (and nothing changes) for an unknown
    ///   agent or one without a body, and for a body whose flag is not set. A body whose hold has
    ///   not yet counted down keeps counting down normally once cleared.
    /// \pre Call between ticks, same discipline as killAgent.
    [[nodiscard]] bool releaseSpawnHold(std::uint64_t agent_id);

    /// \brief Buffers a non-authored agent's latest input, consumed on the next tick().
    /// \detail Latest-wins (like the render-side SnapshotBuffer); the agent DECIDES its actions
    ///   from the input's intents (`AgentInput{input.controls, input.intents}`) and coasts on it
    ///   until the next one; an agent with no buffered input is stepped with a default (no-keys)
    ///   input. This is the zero-latency staging path (the listen-server host's own ego, scripted
    ///   bots, the tutorial boss, tests). Ignored for an agent marked setAuthored.
    void setInput(std::uint64_t agent_id, PlayerInputState input);

    /// \brief Marks `agent_id` as client-driven: from the next tick() its input is its queued
    ///   controls plus its authored actions, never intents (its setInput input is ignored).
    /// \detail resetAgent keeps the mark; removeAgent and resetWorld clear it. Its controls coast
    ///   like an input: the controls tagged for the produced tick, else the last applied ones
    ///   (default controls before the first).
    void setAuthored(std::uint64_t agent_id);

    /// \brief Buffers controls tagged for a future tick, applied at exactly that tick (the last
    ///   applied controls coast otherwise).
    /// \detail Controls for an already-produced tick are dropped and counted in
    ///   lateControlsDropped(); a re-send of an already-queued tag overwrites it; at most
    ///   64 tags are kept per agent (the oldest dropped).
    void queueControls(std::uint64_t agent_id, PlayerControls controls);

    /// \brief Takes one tick's authored actions of `agent_id`.
    /// \pre `agent_id` was marked setAuthored; `actions` is non-empty.
    /// \detail `actions` is meant as one tick's list (all share one tick T), in author order, as
    ///   one k_actions message carries it; a list whose actions do not all share the first one's
    ///   tick is rejected `k_gate_closed` as a whole. An author absent from the world gets
    ///   `k_rejected`/`k_no_body` for every action.
    ///   Whatever the outcome, the list's highest seq raises highestActionSeq(agent_id).
    ///   A future T (after the current world tick) waits for its tick, appended in arrival order
    ///   (at most 64 ticks are kept per agent; the oldest tick's actions are dropped with
    ///   `k_rejected`/`k_too_late` verdicts). An already-produced T is late, with lateness `L =
    ///   state().tick - T` in ticks: every action is rejected `k_too_late` when `L >=
    ///   k_action_late_window_ticks` or the history lacks the entries at `T - 1 tick` or `T`, and
    ///   `k_no_body` when the author had no body at `T - 1 tick`; otherwise the list is judged
    ///   together by `checkAuthoredActions` against the history's author state at `T - 1 tick`, the
    ///   author's controls of the history's input at `T` and the world's movement constraint: each
    ///   action is either rejected with its reason or scheduled for the next tick() (applied there
    ///   late, after that tick's own in-time actions) with a `k_applied_late` verdict whose
    ///   `applied_at` is that tick. There its resources are re-checked and every spawn's projectile
    ///   ids judged against the running spawn count (a late spawn whose ids a later spawn already
    ///   used is refused `k_bad_projectile_id`, see stepAuthored); a refusal there adds a
    ///   `k_rejected` after the `k_applied_late`. Every verdict is queued for takeActionVerdicts().
    void queueActions(std::uint64_t agent_id, std::vector<AgentAction> actions);

    /// \brief Drains every verdict produced since the last call, as (agent id, verdict) pairs, in
    ///   production order: the verdicts from queueActions; a `k_rejected` for every authored
    ///   action tick() refused (with the reason stepWorld gave, including a late action whose
    ///   resource ran out or whose projectile ids were already used at application -- after its
    ///   own `k_applied_late`); `k_rejected`/`k_too_late` for a queued action whose tick passed
    ///   without being applied or that the 64-tick queue bound dropped; `k_rejected`/`k_no_body`
    ///   for every queued or accepted-late action that resetAgent, removeAgent, a
    ///   team/spectator/elimination removal or a death dropped with its author's body.
    ///   resetWorld drops every queued action and pending verdict without one.
    [[nodiscard]] std::vector<std::pair<std::uint64_t, ActionVerdict>> takeActionVerdicts();

    /// \brief The highest action seq queueActions ever took for `agent_id` (0 when none), whatever
    ///   its outcome. Read right after tick(), it names every action received before that tick's
    ///   state was produced -- what a snapshot of that state tells its author.
    /// \detail Survives resetAgent; removeAgent and resetWorld clear it.
    [[nodiscard]] std::uint64_t highestActionSeq(std::uint64_t agent_id) const;

    /// \brief Tick-tagged controls that arrived too late to be applied (queueControls, and a
    ///   queued tag whose tick passed while it waited) -- a rising count means the client's lead
    ///   over the server is too small (or the link stalled). Diagnostic; also steers the future
    ///   adaptive-lead work.
    std::int64_t lateControlsDropped() const { return m_late_controls_dropped; }
    /// \brief How many late actions queueActions scheduled with a `k_applied_late` verdict.
    std::int64_t lateActionsApplied() const { return m_late_actions_applied; }
    /// \brief How many `k_rejected` verdicts this server produced.
    std::int64_t actionsRejected() const { return m_actions_rejected; }

    /// \brief Session movement-mode switch: flips the authoritative world between clamped and
    ///   free-heading.
    /// \detail When the incoming constraint carries a plane, the world's `slice` (the single
    ///   source of truth for the clamped plane, see world_state.hpp) is re-pointed at it -- how
    ///   the app's "re-clamp to the plane through the ego's current position" reaches the sim.
    /// \pre Call between ticks only (the session thread's loop top) -- the constraint must never
    ///   change mid-step.
    /// \todo ISSUE 26-09-26-14 no_slice listen host swap failure and SessionInfo
    void setConstraint(MovementConstraint const& constraint) {
        m_world.rules.constraint = constraint;
        if (constraint.clamped()) m_world.rules.slice = constraint.slice();
    }

    /// \brief Configures the match rules (mode preset + config overrides).
    /// \detail Resets the phase clock: k_roam pins phase live with no clock; every other mode
    ///   restarts at warmup. Also (re)seeds m_world.phase/friendly_fire/flag_return_ns (the latter
    ///   from `rules.flag_return_s`), the announced sim state -- see WorldState::phase. Seeds the
    ///   live zone owners from `map().zones` (authored owners); for `k_slice_wars` on a map with
    ///   `sliceWarsLayoutError(map()) == std::nullopt` they are
    ///   `sliceWarsZoneOwners(n, sliceWarsInitialFront(n))` instead and the slice-wars round hooks
    ///   (beginRound's protector, the live capture check, endRoundIfDecided's front move) engage;
    ///   on any other map `k_slice_wars` runs exactly like `k_duel` over the authored owners.
    /// \pre Call between ticks only, same discipline as setConstraint.
    void setModeRules(ModeRules const& rules);

    ModeRules const& modeRules() const { return m_rules; }

    /// \brief The live per-zone owners (one per `map().zones`, map order): the authored owners for
    ///   every mode but slice wars; there, `k_zone_closed` everywhere but the front. What every
    ///   selectSpawn/spawnPickRefusal call on this server must pass, and what k_match_state
    ///   carries.
    [[nodiscard]] std::vector<std::uint8_t> const& zoneOwners() const { return m_zone_owners; }

    /// \brief The slice-wars front, or std::nullopt outside slice wars (or on an invalid layout).
    [[nodiscard]] std::optional<std::uint8_t> sliceWarsFront() const;

    /// \brief Assigns `agent_id` to a team, validated against the active ModeRules: exactly
    ///   [1, team_count] when the mode has teams, and only 0 (no team / FFA) when it has none --
    ///   so a mode with teams has no "no team" slot to sit in.
    /// \detail Returns false and changes nothing on a team the mode has not got, so a hostile or
    ///   stale client cannot land on one. The assignment is server-owned and kept per id, so it
    ///   survives death and respawn like the id itself; it reaches every client on the snapshot.
    ///   CHANGING an existing assignment REMOVES the agent's body -- no body survives a team
    ///   switch, and the server (not the client) is what enforces it; the agent respawns through
    ///   the picker like any other. A first assignment destroys nothing. Either way the agent
    ///   stays present (`isPresent`), and its stats row, name and uid association are untouched --
    ///   only `removeAgent` makes an agent depart.
    /// \pre Call between ticks only, same discipline as setConstraint.
    [[nodiscard]] bool assignTeam(std::uint64_t agent_id, std::uint8_t team_id);

    /// \brief Moves `agent_id` to the spectator sentinel -- a separate entry point from
    ///   assignTeam so k_spectator_team can never be reached by requesting a numbered team.
    /// \detail Always accepted, and it REMOVES the agent's body: a spectator has none at all. The
    ///   id -> team mapping survives, so picking a real team afterwards is all it takes to become
    ///   spawnable again. The agent stays present (`isPresent`), and its stats row, name and uid
    ///   association are untouched -- only `removeAgent` makes an agent depart.
    void assignSpectator(std::uint64_t agent_id);

    /// The team of `agent_id` as the server has it (0 = no team), including while that agent is
    ///   dead and has no body in the world.
    [[nodiscard]] std::uint8_t teamOf(std::uint64_t agent_id) const;

    /// \brief Number of present players the server has on `team_id`.
    /// \detail present = a body in the world whose team_id == `team_id` (humans
    ///   alive, bots alive) plus every id on the ladder (queue()) with
    ///   teamOf(id) == `team_id` and no body (a dead human awaiting respawn).
    ///   Disconnected ids are absent even though m_teams still remembers
    ///   them. Spectators are on no numbered team. Pure query.
    [[nodiscard]] std::size_t teamPopulation(std::uint8_t team_id) const;

    /// \brief Chooses the team an auto-join lands on.
    /// \pre every entry of `reserved` is in [1, team_count] (teams promised to
    ///   joiners that have no id yet).
    /// \detail Over teams 1..team_count: fewest (teamPopulation(t) +
    ///   occurrences of t in `reserved`); tie -> lowest teamScores()[t]; tie ->
    ///   among the still-tied teams in ascending id, the one at index (parity
    ///   % tied.size()), after which the parity counter advances by one.
    ///   Returns 0 when team_count == 0 (teamless mode) without touching the
    ///   parity. Deterministic: the same server state and `reserved` give the
    ///   same answer, and consecutive full ties alternate.
    [[nodiscard]] std::uint8_t chooseAutoTeam(std::vector<std::uint8_t> const& reserved);

    /// \brief assignTeam(agent_id, chooseAutoTeam({})) and returns the team assigned.
    /// \detail Same body-destroying switch semantics as assignTeam; a team the
    ///   mode has not got cannot come out of chooseAutoTeam, so the assignment
    ///   never fails.
    [[nodiscard]] std::uint8_t assignAutoTeam(std::uint64_t agent_id);

    /// The map the authoritative world runs on -- read for spawn placement (ground height, spawn
    ///   zones) between ticks, never mutated.
    [[nodiscard]] GameMap const& map() const { return m_map; }

    /// \brief Adds a deployable to the authoritative world and returns its id.
    /// \pre Call between ticks (setConstraint's discipline). `state.half_extents` > 0 on every
    ///   axis, `state.hitpoints >= 1`, `0 <= state.live.vitals.shield <= state.shield_max`,
    ///   `state.hitpoints <= state.hitpoints_max`, `state.spawn.team_id` is 0 or in [1,
    ///   k_max_teams] (never k_spectator_team), `state.kind < k_deployable_kind_count` -- a
    ///   violation returns 0 and adds nothing.
    /// \detail `state.id == 0` mints the next id from `state().next_deployable_id` (starting at 1,
    ///   continuing past the highest id in a pre-composed world -- the constructor raises it above
    ///   the highest id already present) and increments that counter; a nonzero `state.id` is
    ///   kept, and replaces an existing deployable with that id in place (same vector position).
    ///   The returned id is what DeployableDamageEvent/DeployableDestroyedEvent name.
    [[nodiscard]] std::uint64_t addDeployable(DeployableState state);

    /// \brief Removes deployable `id` without an event. Returns false when no such id exists.
    /// \pre Between ticks.
    bool removeDeployable(std::uint64_t id);

    /// \brief Accepts one chat line from `from_agent`: the text is sanitized and capped
    ///   (world/chat.hpp) and the line is appended to the recent ring, whose oldest entries fall
    ///   off past k_max_chat_backlog.
    /// \detail Returns the stored line -- the authoritative form the caller routes; the client's
    ///   own text is never forwarded verbatim. Returns std::nullopt, and leaves the ring
    ///   untouched, when the sanitized text has no non-whitespace character -- the server's own
    ///   bound against a line with nothing to say, regardless of how it arrived.
    std::optional<ChatLine> postChat(std::uint64_t from_agent, ChatScope scope,
                                     std::string_view text);

    /// \brief Whether `line` reaches `viewer_agent`: everyone sees a k_all line (spectators
    ///   included); a k_team line normally reaches only agents the server has on the author's own
    ///   team.
    /// \detail DELIBERATE ASYMMETRY: a SPECTATOR is an explicit exception -- it is a permitted
    ///   recipient of EVERY team's chat (reversing the original routing, where k_spectator_team
    ///   compared equal like any other team and a spectator's team chat reached only other
    ///   spectators). A PLAYER still only ever receives its own team's line. Do not fold this back
    ///   into a plain teamOf(viewer) == teamOf(sender) equality -- that is the pre-reversal rule
    ///   this deliberately overrides for spectating viewers.
    [[nodiscard]] bool chatVisibleTo(ChatLine const& line, std::uint64_t viewer_agent) const;

    /// The recent lines, oldest first -- what a joiner receives on connect.
    [[nodiscard]] std::deque<ChatLine> const& recentChat() const { return m_chat; }

    // --- The match queue (LifeKind::k_round_based only) ---

    /// \brief Registers `agent_id` as a HUMAN entrant on the ladder, appended at the back.
    /// \detail The front `team_count` entrants are the duelists (teams 1..n) and everyone behind
    ///   them spectates, so a joiner lands in spectators until a warmup promotes it. Idempotent.
    ///   Bots are never registered, which is the whole of "bots never enter the queue". In a mode
    ///   that is not round-based this is pure bookkeeping: no team is touched and no promotion
    ///   ever runs, so roam/tdm are untouched by it.
    void joinQueue(std::uint64_t agent_id);

    /// Drops `agent_id` from the ladder (disconnect). Its team assignment is left alone --
    ///   removeAgent/assignSpectator own the body.
    void leaveQueue(std::uint64_t agent_id);

    /// The ladder, front first: [0] and [1] are the current duelists.
    [[nodiscard]] std::deque<std::uint64_t> const& queue() const { return m_queue; }

    /// Whether `agent_id` is out of the CURRENT round -- true from the tick it died until the
    ///   next round starts. Always false outside a round-based mode.
    [[nodiscard]] bool isEliminated(std::uint64_t agent_id) const;

    /// The match announcements produced by the most recent tick(), for the reliable one-shot
    ///   stream (and, later, on-screen banners). Empty on a tick that announced nothing.
    ///   Round-taxonomy kinds (k_round_start/k_round_end/k_match_end/k_up_next/k_elimination)
    ///   appear only in a round-based mode; k_flag_taken/k_flag_returned/k_flag_captured/
    ///   k_flag_dropped appear in ANY mode whose map has a flag stand, including roam, independent
    ///   of roundBased() or the scoring kind -- a flag
    ///   stand present in tdm still announces (and so does a drop/throw in roam free play), even
    ///   though neither ever scores there. k_flag_dropped's subject is the agent the flag left (a
    ///   death, a forced drop, or a throw -- world/match_event.hpp's own doc), detail 0/1 dropped/
    ///   thrown. k_overtime appears only in a continuous (non-round-based) mode whose live clock
    ///   ran out into overtime (see overtime()). Every tick, in every mode: one k_kill per
    ///   DeathEvent of the tick (subject = victim, other = killer, winner_team = teamOf(killer),
    ///   detail as world/match_event.hpp); value = k_kill_value_midair when the DeathEvent's
    ///   `midair` is set, otherwise 0.
    [[nodiscard]] std::vector<MatchEventData> const& matchEvents() const { return m_match_events; }

    /// Per-team accumulated score (index = team_id; index 0 is the FFA/no-team bucket every
    ///   k_roam/team_count==0 mode scores into -- see world/game_mode.hpp). Sized
    ///   k_max_teams + 1 so every valid team id [1, k_max_teams] has its own slot alongside
    ///   bucket 0. Fed from the same event stream stats() consumes.
    std::array<std::int64_t, k_max_teams + 1> const& teamScores() const { return m_team_scores; }

    std::uint32_t roundIndex() const { return m_round_index; }

    /// \brief The overtime the live phase is in; k_none outside the live phase, in round-based
    ///   modes and whenever ModeRules::overtime_min == 0.
    /// \detail Entered only when the live clock (time_limit_s > 0) of a continuous mode runs out,
    ///   as overtimeVerdict decides from the tick's scores (captures of that tick included) and
    ///   its carried flags (FlagPhase::k_carried, carrier team = teamOf(holder)).
    ///   k_sudden_death ends the match (live -> intermission, the same transition as a time-out)
    ///   on the first tick the scores are not tied, and, with overtime_min > 0, after
    ///   overtime_min minutes of sudden death, when overtimeVerdict (sudden_death_spent = true) is
    ///   asked again. k_flag_held holds until no deciding flag is carried, then asks
    ///   overtimeVerdict again (sudden_death_spent = whether a sudden death already ran in this
    ///   live phase). Reaching score_limit ends the match in any overtime. Each entry into (or
    ///   change of) a non-none kind pushes one k_overtime MatchEventData (detail = the new kind
    ///   as a byte, winner_team 0, round_index = roundIndex()). Returns to k_none when the match
    ///   ends and on setModeRules/resetWorld; the spent flag clears whenever a live phase starts.
    ///   phaseEndsNs() is the sudden death's own end for a timed sudden death, 0 for an untimed
    ///   one or k_flag_held.
    [[nodiscard]] OvertimeKind overtime() const { return m_overtime; }

    /// Absolute world-clock ns the current phase is scheduled to end at, or 0 if that phase has
    ///   no clock running (e.g. roam, or a live phase with neither a score nor a time limit
    ///   configured) -- what k_match_state's phase_ends_ns announces. In the live phase's
    ///   overtime (overtime()): the end of a timed sudden death (its start plus overtime_min
    ///   minutes, never before the current tick), and 0 for an untimed sudden death
    ///   (overtime_min -1) or k_flag_held.
    std::int64_t phaseEndsNs() const;

    /// \brief Advances the authoritative world by one tick (assembling each agent's buffered
    ///   input) and records the result to history.
    /// \detail `timing_out`, if non-null, receives the per-phase step cost. An agent with no input
    ///   on record (its very first tick, or the tick right after `resetAgent` erases the old
    ///   life's) steps on a default `PlayerInputState` (no command, no slot selection).
    ///   `debug_out`, if non-null, receives stepWorld's per-agent debug samples of this tick (see
    ///   stepWorld's `debug_out`).
    WorldState const& tick(WorldStepTiming* timing_out = nullptr,
                           std::vector<AgentDebugSample>* debug_out = nullptr);

    /// \brief Every loadout change since the previous tick() and during it -- `addAgent`,
    ///   `resetAgent`, `setAgentWeapons`, and every agent of a `resetWorld`'s fresh world -- one
    ///   row per agent (ascending agent id) holding its latest loadout; rebuilt by each tick(),
    ///   empty after a tick with no change. What `GameHost` broadcasts as k_agent_loadouts.
    [[nodiscard]] std::vector<AgentLoadoutEntryData> const& loadoutChanges() const {
        return m_loadout_changes;
    }

    WorldState const& state() const { return m_world; }
    StateHistory const& history() const { return m_history; }

    /// \brief The presentation of `state()`: every tick() folds the step's samples into it
    ///   (`foldWorldPresentation(previous, the world before the step, state(), the step's events)`,
    ///   kinematics/presentation_fold.hpp); `resetWorld` empties it. Changes between ticks
    ///   (`resetAgent`, `setAgentWeapons`, ...) fold into the next tick as part of its "before"
    ///   world, never on their own.
    [[nodiscard]] WorldPresentation const& presentation() const { return m_presentation; }

    /// The events emitted by the most recent tick() (fires/explosions for sound, damage/deaths
    ///   already folded into stats above). Authoritative and produced exactly once per tick --
    ///   unlike a predicted client's replayed step, so a caller can consume these directly
    ///   without de-duping.
    WorldStepEvents const& events() const { return m_last_events; }

    /// Accumulated per-agent stats (agent_id -> stats), keyed the same way regardless of uid: a
    ///   reconnect's uid-continuity (see setAgentUid) works by folding the departed row's totals
    ///   into the NEW agent_id's entry here (and erasing the old one), never by changing this
    ///   map's key. A row is created by the first tick() or event that
    ///   names an agent id, and is kept even after an agent leaves (until a
    ///   fold erases its row), so departed players keep their final numbers on a scoreboard (see
    ///   ISSUE 26-09-21-13).
    /// \todo ISSUE 26-09-23-02 Server/session doc and test nits
    std::unordered_map<std::uint64_t, PlayerStats> const& stats() const { return m_stats; }

    /// Serialized authoritative snapshot of the current state -- the snapshot channel's payload.
    std::vector<std::byte> snapshot() const;

   private:
    GameMap m_map;
    WorldState m_world;
    WorldPresentation m_presentation;
    StateHistory m_history;
    // Latest staged input per non-authored agent (setInput) -- what every tick applies until
    // the next one arrives (coasting on the last known input).
    std::unordered_map<std::uint64_t, PlayerInputState> m_inputs;
    // Client-driven agents (setAuthored), their last applied controls, their tick-tagged future
    // controls and actions (tag ns -> value, ascending) and their late actions accepted for the
    // next tick.
    std::unordered_set<std::uint64_t> m_authored;
    std::unordered_map<std::uint64_t, PlayerControls> m_controls;
    std::unordered_map<std::uint64_t, std::map<std::int64_t, PlayerControls>> m_queued_controls;
    std::unordered_map<std::uint64_t, std::map<std::int64_t, std::vector<AgentAction>>>
        m_queued_actions;
    std::unordered_map<std::uint64_t, std::vector<AgentAction>> m_late_actions;
    std::vector<std::pair<std::uint64_t, ActionVerdict>> m_verdicts;
    std::unordered_map<std::uint64_t, std::uint64_t> m_highest_action_seq;
    /// \brief Forgets every buffered control and action of `agent_id` (not the authored mark nor
    ///   the highest seq), rejecting each dropped queued or accepted-late action `k_no_body`.
    void dropAuthoredQueues(std::uint64_t agent_id);
    /// \brief The input of authored `agent_id` for the tick at `produced_ns`: its controls tagged
    ///   for that tick (else the last applied ones) and its actions queued for that tick, then its
    ///   accepted late actions; consumes both and rejects `k_too_late` every queued action of an
    ///   earlier tick.
    AgentInput authoredInput(std::uint64_t agent_id, std::int64_t produced_ns);
    /// \brief Queues a `k_rejected` verdict with `reason` for every action in `actions`.
    void rejectAll(std::uint64_t agent_id, std::vector<AgentAction> const& actions,
                   ActionRejectReason reason);

    std::int64_t m_late_controls_dropped = 0;
    std::int64_t m_late_actions_applied = 0;
    std::int64_t m_actions_rejected = 0;
    // Loadout changes since the last tick() (agent id -> latest loadout), drained into
    // m_loadout_changes at the end of the next tick(); see loadoutChanges().
    std::map<std::uint64_t, AgentLoadout> m_pending_loadout_changes;
    std::vector<AgentLoadoutEntryData> m_loadout_changes;
    // Queues `loadout` as `agent_id`'s latest change for the next loadoutChanges() list.
    void recordLoadoutChange(std::uint64_t agent_id, AgentLoadout const& loadout);
    std::unordered_map<std::uint64_t, PlayerStats> m_stats;
    // agent_id -> scoreboard display name: seeded by addAgent (botDisplayName of the added
    // suit) and overridden by setAgentName. Survives removeAgent (see nameOf); resetWorld drops
    // a departed id's entry, keeps a present id's.
    std::unordered_map<std::uint64_t, std::string> m_names;
    // Ids removeAgent has taken the body of, whose m_stats/m_names/m_teams row is kept waiting
    // for a possible reconnect (see setAgentUid) -- see isPresent.
    std::unordered_set<std::uint64_t> m_departed;
    // agent_id -> uid, for every agent whose row is still live (not yet folded away) and a
    // nonzero uid was ever set on (see setAgentUid) -- read back on removeAgent to find another
    // present agent claiming the same uid. ERASED whenever that agent's own row folds away
    // (removeAgent's live-twin fold, setAgentUid's departed fold): a stale entry left behind here
    // would let a dead id's own isPresent==true "unknown id" reading get mistaken for a live
    // survivor by a LATER removeAgent's scan, resurrecting it as a phantom, nameless stats row
    // (the exact bug this erasure prevents).
    std::unordered_map<std::uint64_t, std::uint64_t> m_agent_uid;
    // uid -> the agent id that last owned it (setAgentUid/removeAgent's own doc): the CURRENT
    // owner, present or departed -- not a history. A departed owner's row folds into whoever
    // next claims the same uid (setAgentUid) or into a present twin that outlives it
    // (removeAgent).
    std::unordered_map<std::uint64_t, std::uint64_t> m_uid_owner;
    WorldStepEvents m_last_events;  // events from the most recent tick() (see events())
    std::uint64_t m_next_agent_id = 1;

    // Match state: the phase clock, driven by tick count only (see
    // advanceMatchPhase in game_server.cpp) -- no wall-clock, no RNG.
    void advanceMatchPhase(WorldStepEvents const& events);
    // Team per stable agent id -- the server's own record, so an agent keeps
    // its team across death/respawn (the body carrying it is pruned on death).
    // Stamped onto every agent this server adds or resets.
    std::unordered_map<std::uint64_t, std::uint8_t> m_teams;
    /// \brief An agent's pouch on its last live tick and that tick, see carriedPouchFor.
    struct PouchRecord {
        ArmPouch pouch;
        TickPoint at = tickFromNanos(0);
    };
    std::unordered_map<std::uint64_t, PouchRecord> m_pouches;
    void applyTeam(PlayerState& state) const;
    /// \brief Takes `agent_id`'s body out of the world with its buffered inputs and pending slot
    ///   grant; presence, stats row, name, team and uid association stay as they are.
    /// \detail The shared tail of `removeAgent` and the whole of every body-only removal (team
    ///   switch, spectating, slice-wars round reset). No body is a no-op. The body's in-flight
    ///   projectiles keep its stable id as their owner, so none is invalidated; with no body
    ///   behind that id they hit everyone, with no self-grace.
    void removeBody(std::uint64_t agent_id);
    // Round-robin cursor for chooseAutoTeam's alternating tie-break: the index
    // (mod the tied set's size) picked on the next full tie, advanced after
    // every full tie.
    std::size_t m_auto_join_parity = 0;
    // Recent chat, oldest first (see postChat) -- server-side metadata beside
    // the stats, never sim state.
    std::deque<ChatLine> m_chat;
    ModeRules m_rules = rulesFor(ModeKind::k_roam);
    std::int64_t m_phase_ticks = 0;  // ticks elapsed in the CURRENT phase
    std::array<std::int64_t, k_max_teams + 1> m_team_scores{};
    std::uint32_t m_round_index = 0;
    OvertimeKind m_overtime = OvertimeKind::k_none;
    bool m_sudden_death_spent = false;
    /// m_phase_ticks when the current sudden death began.
    std::int64_t m_overtime_started_ticks = 0;

    // --- Round/queue algorithm over the data above (round-based modes only) ---
    [[nodiscard]] bool roundBased() const { return m_rules.life == LifeKind::k_round_based; }
    [[nodiscard]] bool isQueued(std::uint64_t agent_id) const;
    [[nodiscard]] bool hasBody(std::uint64_t agent_id) const;
    // The front of the queue that holds the duelist slots, front first.
    [[nodiscard]] std::vector<std::uint64_t> duelists() const;
    // Assigns the front entrants to teams 1..team_count and everyone behind
    // them to spectators. Runs in warmup and in the wait between rounds, so a promotion never
    // lands mid-round.
    void promoteFromQueue();
    // Every duelist slot filled by an entrant that actually has a body.
    [[nodiscard]] bool duelistsPresent() const;
    /// \brief Starts a round: phase live, overtime cleared, no one eliminated, every pouch record
    ///   erased and every live pouch refilled (refillPouchesForNewRound); in round-based modes also
    ///   the k_round_start event and the slice wars front protector.
    void beginRound();
    /// \brief Every carried flag as a CarriedFlag (flag team, teamOf(holder)).
    [[nodiscard]] std::vector<CarriedFlag> carriedFlags() const;
    /// \brief overtimeVerdict over the current scores, team count, overtime_min and carried flags.
    [[nodiscard]] OvertimeKind currentOvertimeVerdict(bool sudden_death_spent) const;
    /// \brief Enters overtime `kind` (non-none): stamps a sudden death's start and pushes the
    ///   k_overtime event.
    void enterOvertime(OvertimeKind kind);
    /// \brief Enters `verdict` as overtime, or ends the match when it is k_none.
    void applyOvertimeVerdict(OvertimeKind verdict);
    /// \brief Ends a continuous match: live -> intermission, next round index, overtime cleared.
    void endContinuousMatch();
    // Ends a live round the moment at most one duelist is left in it (the
    // first kill of a 1v1) or the round's time limit elapses, banking the
    // survivor's round and flagging the match over at score_limit, and resetting
    // pouches (refillPouchesForNewRound) so everyone starts full. In slice
    // wars this also moves the front and resets for the next round (see
    // server/slice_wars.hpp).
    void endRoundIfDecided();
    // The beaten duelists go to the back of the ladder; the winner stays on.
    void rotateQueue(std::uint64_t winner);

    // Slice wars only (m_slice_wars_active): both duelists' bodies removed,
    // flags home, deployables cleared, m_zone_owners reset to `front`, pouches
    // reset (refillPouchesForNewRound) -- run
    // after every round end, win-by-capture or win-by-elimination alike.
    void sliceWarsRoundEndReset(std::uint8_t front);
    /// \brief Round/match boundary pouch reset: erases every pouch record (see carriedPouchFor)
    ///   and sets every live agent's (`vitals.armor > 0`) arm pouch full --
    ///   `items_ready = armCapacity(suit, item)` minus `livePlacedCountForArm` (floored at 0, the
    ///   trim resetAgent applies) and `refill_remaining_ns = 0`.
    /// \detail A flag carrier (`arm.item == ArmItem::k_flag`) keeps its borrowed flag pouch.
    void refillPouchesForNewRound();
    /// \brief The pouch slots `agent_id` has free for `item`: `armCapacity(suit, item)` minus
    ///   `livePlacedCountForArm(deployables, agent_id, item, weapon)`, floored at 0.
    [[nodiscard]] std::uint8_t freeArmSlots(std::uint64_t agent_id, suit::SuitType suit,
                                            ArmItem item, weapon::WeaponType weapon) const;
    // Slice wars only: `holder` just carried the enemy flag home. Banks the
    // round for its team, emits k_round_end then k_match_end, ends the match,
    // and runs sliceWarsRoundEndReset at the CURRENT front (a capture does
    // not move it).
    void sliceWarsHandleCapture(std::uint64_t holder);

    // Ladder order, front first (see joinQueue). Humans only.
    std::deque<std::uint64_t> m_queue;
    // Entrants out of the current round, cleared at every round start.
    std::vector<std::uint64_t> m_eliminated;
    std::vector<MatchEventData> m_match_events;  // produced by the last tick()
    // k_team_joined events from an assignTeam/assignSpectator/assignAutoTeam call made BETWEEN
    // ticks -- advanceMatchPhase (called from tick()) drains this into m_match_events right
    // after clearing it, so a team pick makes its announcement on the very next tick().
    std::vector<MatchEventData> m_pending_match_events;
    // Set when a duelist reaches score_limit: the intermission that follows is
    // the MATCH's, so it rotates the ladder and returns to warmup instead of
    // starting another round.
    bool m_match_over = false;
    std::uint64_t m_match_winner = 0;  // stays on the ladder's front when it rotates

    // Slice wars: the live per-zone owners (server/slice_wars.hpp), one per m_map.zones in map
    // order -- (re)seeded by setModeRules, updated by the round hooks. Empty when m_map has no
    // zones.
    std::vector<std::uint8_t> m_zone_owners;
    // Whether the slice-wars round hooks are engaged: m_rules.kind == k_slice_wars AND m_map
    // passes sliceWarsLayoutError -- cached at setModeRules so the hot path never re-validates the
    // map every tick.
    bool m_slice_wars_active = false;
};

}  // namespace unbound
