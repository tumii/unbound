/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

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

#include "src/unbound/net/messages.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/rules/event_distances.hpp"
#include "src/unbound/rules/match.hpp"
#include "src/unbound/rules/match_stats.hpp"
#include "src/unbound/rules/spawn_gate.hpp"
#include "src/unbound/rules/spotting.hpp"
#include "src/unbound/rules/stats.hpp"
#include "src/unbound/sync/state_history.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/types.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/match.hpp"
#include "unbound/state/match_stats.hpp"
#include "unbound/state/stats.hpp"

namespace unbound {

/// \brief The history capacity a GameServer needs: every entry a late action can read.
/// \detail queueActions accepts lateness `L < k_action_late_window_ticks` and reads the entries at
///   `T` and `T - 1 tick`, so the oldest readable entry is `state().tick -
///   k_action_late_window_ticks ticks`; with the newest that is `k_action_late_window_ticks + 1`
///   entries. Older entries are never read. The same entries, `T` to `state().tick`, are the
///   frames a late round's catch-up is judged against when the action is applied at the next
///   tick.
inline constexpr std::size_t k_server_history_capacity =
    static_cast<std::size_t>(k_action_late_window_ticks) + 1;

/// \brief The blind window W, in ticks, of an authored action tagged `action_tick` whose author's
///   newest acked snapshot as of that tick is `acked_tick` (GameHost passes the ack it held at
///   arrival for an action that arrives before its tick, else the ack it held right before it
///   produced that tick): `floor((action_tick - acked_tick) / tick)` clamped to
///   `[0, k_action_blind_window_cap_ticks]` (physics/action_gate.hpp); the cap when `acked_tick`
///   is nullopt (nothing acked yet).
/// \detail Defined for every pair of ticks (a hostile action tick from the wire included): 0 when
///   `action_tick <= acked_tick`, the difference taken without signed overflow otherwise. Pure.
[[nodiscard]] std::int64_t blindWindowTicks(TickPoint action_tick,
                                            std::optional<TickPoint> acked_tick);

/// \brief How far ahead of the server's world tick a client may tag its controls and actions, in
///   ticks; queueControls drops and queueActions refuses (`k_gate_closed`) anything tagged later.
/// \detail Well above an honest client's lead over the server's tick (about half its round trip
///   plus its jitter margin, bounded through `k_lead_cap_ticks` in client/input_lead.hpp) and equal
///   to the 64 tags queueControls keeps per agent, so a far-future tag can neither displace near
///   ones nor wait forever in a queue.
inline constexpr std::int64_t k_max_authored_lead_ticks = 64;

/// \brief The most authored actions queueActions takes for one agent and one action tick, summed
///   over every message for that tick; the actions of a message that would pass it are refused
///   `k_gate_closed`.
/// \detail One predicted tick authors at most this many (`k_max_actions_per_message`) and an
///   honest client sends each tick's actions once, so honest play never reaches it. It bounds
///   what one client can make a tick simulate: each authored action can cost the server an agent
///   step.
inline constexpr std::size_t k_max_authored_actions_per_tick = k_max_actions_per_message;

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
    /// \detail Keeps `map` without its skybox pixels (`dropSkyboxPixels`; see map()). Seeds
    ///   `m_world.flags` by `seededFlags(map, modeRules())`; at construction the rules
    ///   are `ModeRules{}`, so a team-0 stand seeds no flag until `setModeRules` turns flag scoring
    ///   on, or to CTF for a stand linked to a zone.
    GameServer(GameMap map, Slice slice, std::size_t history_capacity);

    /// \brief Pre-composed world -- the listen-server/host flow, where the world already holds
    ///   the host's ego (conventionally k_ego_agent_id) plus any bots.
    /// \detail Keeps `map` without its skybox pixels (`dropSkyboxPixels`; see map()). Future
    ///   addAgent ids continue past the highest id already present; likewise future
    ///   addDeployable ids continue past the highest DeployableSpawn::id already in
    ///   `initial.deployables`. `initial.flags` is kept as given when non-empty; an empty vector is
    ///   seeded by `seededFlags(map, modeRules())`, same as the other constructor; at construction
    ///   the rules are `ModeRules{}`, so a team-0 stand seeds no flag until `setModeRules` turns
    ///   flag scoring on, or to CTF for a stand linked to a zone. Every agent already in
    ///   `initial.agents` gets the same default `nameOf` as `addAgent` would give it
    ///   (`botDisplayName` of its own `suit_type`, overridable by `setAgentName`) and `isPresent`
    ///   true, exactly as if it had just been added -- there is no "pre-composed and not yet
    ///   counted" state. `initial.rubber_patches` is kept as given.
    GameServer(GameMap map, WorldState initial, std::size_t history_capacity);

    /// \brief Replaces the map and world for a new match on `map`, keeping the session's roster
    ///   and chat: a server-administered map change (see server/chat_commands.hpp).
    /// \detail Replaces `m_map` (without its skybox pixels, as the constructors keep it) and
    ///   `m_world`; `initial.flags` empty is seeded by
    ///   `seededFlags(map, modeRules())`, same as the constructors. Clears the history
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
    ///   against the NEW map's own zones. `initial.rubber_patches` is kept as given (the
    ///   flags rule above applies to flags only). Erases every pouch record (carriedPouchFor).
    /// \pre Between ticks, same discipline as setConstraint.
    void resetWorld(GameMap map, WorldState initial);

    /// \brief Adds an agent (e.g. on connect) with a server-assigned stable id, which is returned
    ///   and also written into the stored agent's `agent_id`.
    /// \detail `uid` is the joiner's stable config uid if already known at spawn time (see
    ///   setAgentUid) -- 0 (default) when none was announced yet. `initial.spawn.team_id` is not
    ///   honoured: it is overwritten with `teamOf(id)` for the new id, which is 0 until a team is
    ///   recorded for it (`assignTeam`). `initial.live.body.prev_position` is set to its position.
    ///   The arm pouch is kept as given (`initial.live.arm.items_ready` and `refill_remaining_ns`;
    ///   no pouch record is read, unlike resetAgent).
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
    ///   Erases `agent_id`'s pouch record (carriedPouchFor), present twin or not.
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
    ///   intermission respawn starts full), a round start (warmup or intermission -> live), a slice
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
    ///   Survives `removeAgent` until the row is folded away (see setAgentUid), the next match
    ///   starts (see stats()) or `resetWorld`.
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
    ///   Likewise a no-op while `shootoutBodyAllowed(match(), agent_id)` is false
    ///   (rules/shootout.hpp): in a shootout's live phase only the round's two fighters get a
    ///   body; in its intermission only the round's surviving fighter does (none after a draw).
    ///   A fourth silent gate after the spectator, elimination and shootout gates:
    ///   spawnRefusalFor(agent_id, teamOf(agent_id), state.spawn.suit_type) has a value ->
    ///   nothing changes (a k_lives team out of lives gets no new body; a body over the team's
    ///   suit cap is not built; a living agent's in-place re-spawn is never refused for lives,
    ///   and its own body never counts against its suit's cap).
    ///   An in-place reset of an agent that has a body continues its life for the match-stats fold
    ///   (its LifeRecord: damagers, spotters, carried flag), because the fold ends a life only when
    ///   the agent is absent from a step's `after`; a reset that gives a dead agent a body starts a
    ///   new life.
    ///   Returns whether `state` was stored as the agent's body: false when any of the silent gates
    ///   above refused (nothing changed), true otherwise.
    /// \detail Round ids stay unique per agent across its bodies: the stored body's
    ///   `live.projectiles_spawned` is the largest of `state`'s own value, the value of the body it
    ///   replaces (if any), and one past the low half (`id & 0xFFFFFFFF`) of every round any
    ///   earlier body of `agent_id` spawned since the last resetWorld (every FireEvent of every
    ///   tick()) and every `projectiles_spawned` such a body held after a tick(). So the next round
    ///   the new body spawns has an id no earlier round of `agent_id` had in this world. resetWorld
    ///   forgets it; removeAgent forgets the agent's part. An id the server never stepped keeps
    ///   `state`'s value.
    bool resetAgent(std::uint64_t agent_id, PlayerState state);

    /// \brief Stages the live match for a scripted scene: replaces the team scores and, with
    ///   `clock_left_s > 0`, sets the live clock to end `clock_left_s` seconds from now.
    /// \pre Between ticks.
    /// \detail Returns false and changes nothing when the phase is not `MatchPhase::k_live`, when
    ///   `clock_left_s < 0`, or when `clock_left_s > 0` and either `modeRules().time_limit_s == 0`
    ///   (no live clock) or `clock_left_s > modeRules().time_limit_s`. Otherwise:
    ///   `match().team_scores == team_scores`; with `clock_left_s > 0`, `match().phase_start_tick`
    ///   becomes `state().tick - (time_limit_s - clock_left_s) s`, so `phaseEndsNs() ==
    ///   toNanos(state().tick) + clock_left_s * 1e9`; with `clock_left_s == 0` the clock is
    ///   untouched. Returns true. Scores are not checked against `score_limit`: a staged score at
    ///   the limit ends the match on the next tick, as a scored one would. No match event, no chat
    ///   line, no world change.
    bool stageLiveMatch(std::array<std::int64_t, k_max_teams + 1> const& team_scores,
                        std::int64_t clock_left_s);

    /// \brief Stages a carried flag: the first flag in `state().flags` order with
    ///   `spawn.team_id == flag_team` and `live.phase == k_home` becomes carried by the body
    ///   `agent_id`, with the field writes of a grab.
    /// \pre Between ticks.
    /// \detail Returns false and changes nothing when `agent_id` has no body, when a flag already
    ///   has `live.holder == agent_id` and phase `k_carried` (`flagIndexHeldBy`), or when no flag
    ///   of `flag_team` is at home. Otherwise the agent's `live.arm` gets `item = k_flag`,
    ///   `items_ready = 1`, `refill_remaining_ns = 0`, `charge_ns = 0`, `cooldown_remaining = 0`,
    ///   and the flag gets `live.phase = k_carried`, `holder = agent_id`, `position = the agent's
    ///   live.body.position`, `velocity = 0`, `return_remaining_ns = 0`. Returns true. No
    ///   FlagEvent, no match event. A carrier of its own team's flag is not refused here (callers
    ///   decide); the flag rules then treat it as they treat any carried flag (`advanceFlags`: it
    ///   follows the holder's body position).
    bool stageFlagCarry(std::uint8_t flag_team, std::uint64_t agent_id);

    /// \brief Stages one agent's scoreboard numbers for a scripted scene.
    /// \pre Between ticks.
    /// \detail Returns false and changes nothing when the phase is not MatchPhase::k_live, when any
    ///   field of `stats` is negative, when `banked` is set and either the match is not teamless
    ///   k_kills (modeRules().team_count != 0 or scoring != ScoringKind::k_kills) or *banked is
    ///   outside [0, modeRules().score_limit - 1] (score_limit 0: any *banked >= 0), or when
    ///   `banked` is not set in a teamless k_kills match. Otherwise stats()[agent_id] becomes
    ///   `stats` (the row is created when missing; an existing row is replaced whole), and with
    ///   `banked`, match().agent_kills[agent_id] becomes *banked (an entry of 0 is kept as an
    ///   entry). Returns true. scoreboardScore(agent_id) reads the staged values from then on, and
    ///   later ticks accumulate onto them. No event, no chat line, no world change; team scores
    ///   are untouched (stageLiveMatch stages those).
    bool stageAgentStats(std::uint64_t agent_id, PlayerStats const& stats,
                         std::optional<std::int64_t> banked);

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
    ///   itself selects another. `weapons[k_arm]` is written as given; `spawn.arm_weapon` and
    ///   `live.arm` are not re-derived (use setAgentArm to change the arm, which also re-applies
    ///   the fresh-spawn rule to `weapons[k_arm]`).
    [[nodiscard]] bool setAgentWeapons(
        std::uint64_t agent_id,
        std::array<weapon::WeaponType, k_inventory_slot_count> const& weapons,
        std::uint8_t current_slot);

    /// \brief Replaces a living agent's arm in place: with `loadout` = the agent's weapons with
    ///   `arm_entry` in k_arm, `spawn.arm_weapon = armWeapon(loadout)` (k_default_arm_throw for
    ///   k_none), and `weapons[k_arm]` follows the fresh-spawn rule (makeSpawnStateOnSurface): it
    ///   holds `arm_entry` only when armItemForWeapon(arm_weapon) is ArmItem::k_weapon, k_none
    ///   otherwise (so a grapple or grenade arm never makes the arm slot selectable); `live.arm` =
    ///   {item armItemForWeapon(arm_weapon), charge 0, cooldown 0, items_ready armCapacity(suit,
    ///   item), refill 0}; a grapple not idle becomes the default (idle) AgentGrapple. Position,
    ///   velocity, energy, armor, shield, the other slots and the current slot are untouched.
    ///   Calling it with the arm the agent already holds refills its pouch. The tutor's arm grants
    ///   and its respawn refill.
    /// \pre Between ticks. `arm_entry == k_none` or `fitsArmSlot(arm_entry)`, and validateLoadout
    ///   of the agent's suit with its weapons and `arm_entry` in k_arm holds; a violation returns
    ///   false and changes nothing.
    /// \detail Returns false and changes nothing when `agent_id` has no body, when its arm holds
    ///   the flag (`live.arm.item == ArmItem::k_flag`), or when its current slot is
    ///   InventorySlot::k_arm. Records a loadout change (loadoutChanges) on success. Deployables
    ///   are untouched (a mine loadout's mines are resetAgent's business). The pouch record
    ///   (carriedPouchFor) is not changed here; the next tick records the full pouch.
    [[nodiscard]] bool setAgentArm(std::uint64_t agent_id, weapon::WeaponType arm_entry);

    /// \brief Replaces a living agent's suit and inventory in place: spawn.suit_type = `suit`; the
    ///   inventory as setAgentWeapons(weapons, current_slot) would set it (cooldowns zeroed,
    ///   magazines re-stamped, spin 0); the arm as setAgentArm(weapons[k_arm]) would set it on the
    ///   new suit (spawn.arm_weapon = armWeapon(Loadout{suit, weapons}), the fresh-spawn rule for
    ///   weapons[k_arm], live.arm full pouch armCapacity(suit, item), a grapple not idle becomes
    ///   idle); vitals.armor and vitals.energy = describe(suit).armor and .energy. Position,
    ///   velocity, look, body flags and shield are untouched. The tutor's armour booths.
    /// \pre Between ticks. validateLoadout(Loadout{suit, weapons}); current_slot <
    ///   k_inventory_slot_count, weapons[current_slot] != k_none and current_slot !=
    ///   InventorySlot::k_arm. A violation returns false and changes nothing.
    /// \detail Returns false and changes nothing when `agent_id` has no body or its arm holds the
    ///   flag. Records a loadout change (loadoutChanges). The capsule follows the suit from the
    ///   next tick (feet stay where they were). The pouch record (carriedPouchFor) is not changed
    ///   here.
    [[nodiscard]] bool setAgentSuit(
        std::uint64_t agent_id, suit::SuitType suit,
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
    /// \detail Controls for an already-produced tick are dropped (that tick, produced without
    ///   them, is what lateControlsDropped() counts), and so are controls tagged more than
    ///   k_max_authored_lead_ticks ticks after state().tick; a re-send of an already-queued tag
    ///   overwrites it; at most 64 tags are kept per agent (the oldest dropped).
    void queueControls(std::uint64_t agent_id, PlayerControls controls);

    /// \brief Takes one tick's authored actions of `agent_id`, whose author had the blind window
    ///   `blind_window_ticks` (W, see blindWindowTicks) when it sent them.
    /// \pre `agent_id` was marked setAuthored; `actions` is non-empty.
    /// \detail `actions` is meant as one tick's list (all share one tick T), in author order, as
    ///   one predicted tick authors it; a list whose actions do not all share the first one's
    ///   tick is rejected `k_gate_closed` as a whole. An author absent from the world gets
    ///   `k_rejected`/`k_no_body` for every action.
    ///   Whatever the outcome, the list's highest seq raises highestActionSeq(agent_id).
    ///   Before any other judgement, a T more than k_max_authored_lead_ticks ticks after the world
    ///   tick is rejected `k_gate_closed` and one at least k_action_late_window_ticks ticks before
    ///   it `k_too_late`, every action of the list; then a list that would take the actions taken
    ///   for `agent_id` at T (by every earlier list for T since the agent last lost its body or
    ///   the world was reset) past k_max_authored_actions_per_tick is rejected `k_gate_closed`.
    ///   A future T (after the current world tick) waits for its tick, appended in arrival order
    ///   (at most 64 ticks are kept per agent; the oldest tick's actions are dropped with
    ///   `k_rejected`/`k_too_late` verdicts). An already-produced T is late, with lateness `L =
    ///   state().tick - T` in ticks: every action is rejected `k_too_late` when `L >=
    ///   k_action_late_window_ticks` or the history lacks the entries at `T - 1 tick` or `T`, and
    ///   `k_no_body` when the author had no body at `T - 1 tick`; otherwise the list is judged
    ///   together by `checkAuthoredActions` (with W) against the history's author state,
    ///   deployables and rubber patches at `T - 1 tick`, the author's controls of the history's
    ///   input at `T` and the world's movement constraint: each action is either rejected with its
    ///   reason or scheduled, with the basis the judgement applied (its own, or the server's launch
    ///   basis at T when its claimed basis lay beyond the tolerance for W), for the next tick()
    ///   (applied there late, after that tick's own in-time actions) with a `k_applied_late`
    ///   verdict whose `applied_at` is that tick. There its resources are re-checked and every
    ///   spawn's projectile ids judged against the running spawn count (a late spawn whose ids a
    ///   later spawn already used is refused `k_bad_projectile_id`, see stepAuthored); a refusal
    ///   there adds a `k_rejected` after the `k_applied_late`. Every verdict is queued for
    ///   takeActionVerdicts(). A future T waits for its tick with W (the larger W when several
    ///   lists arrive for one T); at T, tick() judges its spawns' bases against W (stepWorld's
    ///   blind_window_ticks). No basis is ever refused. W never leaves the server: GameHost
    ///   computes it from the joiner's newest acked snapshot as of T (for a late T, the ack it held
    ///   when it produced T); 0 (the default, local play) is the 2 m / 20 m/s tolerance.
    void queueActions(std::uint64_t agent_id, std::vector<AgentAction> actions,
                      std::int64_t blind_window_ticks = 0);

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

    /// \brief How many times tick() produced a tick for an authored agent (setAuthored) that had
    ///   no controls tagged for it, so the agent coasted (on its last applied controls, or default
    ///   ones before the first). A copy of controls that arrives after its tick was produced, or a
    ///   re-send, adds nothing by itself; only the coasting tick counts, once per agent. A rising
    ///   count means the client's lead over the server is too small (or the link stalled); a
    ///   correct lead keeps it near zero. Diagnostic; also steers the future adaptive-lead work.
    std::int64_t lateControlsDropped() const { return m_late_controls_dropped; }
    /// \brief How many late actions queueActions scheduled with a `k_applied_late` verdict.
    std::int64_t lateActionsApplied() const { return m_late_actions_applied; }
    /// \brief How many `k_rejected` verdicts this server produced.
    std::int64_t actionsRejected() const { return m_actions_rejected; }
    /// \brief How many ticks tick() produced for the authored agent `agent_id` with no controls
    /// tagged
    ///   for them while its body had already been applied tagged controls (since it last appeared:
    ///   addAgent, resetAgent or a respawn after death), so it coasted on its last applied
    ///   controls.
    /// \detail The per-agent, late-only share of lateControlsDropped(): a body's ticks before its
    /// first
    ///   applied tagged controls (the spawn's round trip) and ticks without a body do not count; a
    ///   copy arriving after its tick or a re-send adds nothing by itself. Kept across death and
    ///   resetAgent; removeAgent and resetWorld clear it. 0 for an agent never counted (unknown,
    ///   non-authored, or never late).
    [[nodiscard]] std::int64_t lateCoastedTicks(std::uint64_t agent_id) const;

    /// \brief Session movement-mode switch: flips the authoritative world between clamped and
    ///   free-heading.
    /// \detail When the incoming constraint carries a plane, the world's `slice` (the single
    ///   source of truth for the clamped plane, see world_state.hpp) is re-pointed at it -- how
    ///   the app's "re-clamp to the plane through the ego's current position" reaches the sim.
    /// \pre Call between ticks only (the session thread's loop top) -- the constraint must never
    ///   change mid-step.
    void setConstraint(MovementConstraint const& constraint) {
        m_world.rules.constraint = constraint;
        if (constraint.clamped()) m_world.rules.slice = constraint.slice();
    }

    /// \brief Configures the match rules (mode preset + config overrides).
    /// \detail Resets the phase clock: k_roam pins phase live with no clock; every other mode
    ///   restarts at warmup (match().phase). Also (re)seeds the world's friendly_fire and
    ///   flag_return_ns (the latter from `rules.flag_return_s`), the announced sim state. Seeds the
    ///   live zone owners from `map().zones` (authored owners); for `k_slice_wars` on a map with
    ///   `sliceWarsLayoutError(map()) == std::nullopt` they are
    ///   `sliceWarsZoneOwners(n, sliceWarsInitialFront(n))` instead and the slice-wars round hooks
    ///   (the round start's protector, the live capture check, the round end's front move, see
    ///   rules/match.hpp stepMatch) engage;
    ///   on any other map `k_slice_wars` runs exactly like `k_duel` over the authored owners.
    ///   Team assignments are kept: every id's teamOf reads the same after the call, also when
    ///   `rules.team_count` is lower than before (an agent on a team above the new count stays
    ///   on it). A call whose `rules.kind` differs from the kind before it erases every role
    ///   record (setAgentRole); a call with the same kind keeps them.
    ///   When `flagSeedChanges(map(), <rules before>, rules)` (server/flag_presence.hpp), the
    ///   world's flags are replaced by `seededFlags(map(), rules)` and every agent whose arm item
    ///   is `k_flag` gets its weapon's arm item back, as at a ResetFlags. Otherwise the
    ///   flags are untouched, and a zone flag that stays gives its zone its owner back on the next
    ///   tick (until then the zone has its authored owner).
    ///   A ResetFlags edit (the match going live from warmup, a slice-wars reset, see
    ///   rules/match.hpp) does the same: carried flags are released and every flag is re-seeded at
    ///   home by `seededFlags(map(), modeRules())` under the rules current at that moment.
    /// \pre Call between ticks only, same discipline as setConstraint.
    void setModeRules(ModeRules const& rules);

    /// \brief The active mode rules.
    ModeRules const& modeRules() const { return m_match.rules; }

    /// \brief The live per-zone owners (one per `map().zones`, map order): the authored
    ///   owners, except: in slice wars `k_zone_closed` everywhere but the front; in CTF each zone
    ///   whose flag is seeded has that flag's owner. What every
    ///   selectSpawn/spawnPickRefusal call on this server must pass, and what k_match_state
    ///   carries.
    [[nodiscard]] std::vector<std::uint8_t> const& zoneOwners() const {
        return m_match.zone_owners;
    }

    /// \brief Replaces the live per-zone owners (zoneOwners(), what spawn picks and k_match_state
    ///   read) between ticks. The tutor's way to open and close spawn spots.
    /// \pre Between ticks. `owners.size() == map().zones.size()` and every entry is in
    ///   [0, k_max_teams] or k_zone_closed; the active mode is not slice wars (whose front owns the
    ///   zones). A violation returns false and changes nothing.
    /// \detail Lasts until the next setModeRules or resetWorld, which restore the authored owners;
    ///   in CTF the entry of a zone whose flag is seeded is overwritten by the next tick.
    ///   Returns true on success; matchStateData() carries the new owners from then on.
    [[nodiscard]] bool setZoneOwners(std::vector<std::uint8_t> owners);

    /// \brief The slice-wars front, or std::nullopt outside slice wars (or on an invalid layout).
    [[nodiscard]] std::optional<std::uint8_t> sliceWarsFront() const;

    /// \brief Assigns `agent_id` to a team, validated against the active ModeRules: exactly
    ///   [1, team_count] when the mode has teams, and only 0 (MERC, `k_merc_team`, the FFA side)
    ///   when it has none -- so a mode with teams has no MERC slot to sit in.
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

    /// The team of `agent_id` as the server has it (0 = MERC, `k_merc_team`), including while
    ///   that agent is dead and has no body in the world.
    [[nodiscard]] std::uint8_t teamOf(std::uint64_t agent_id) const;

    /// \brief Records `role` as the role `agent_id` chose.
    /// \detail Accepted (true) when modeHasRoles(modeRules().kind) and teamOf(agent_id) is in
    ///   [1, modeRules().team_count]; otherwise false and nothing changes (a mode without roles, a
    ///   spectator, a team-0 or unknown agent). The record survives death, respawn and resetWorld,
    ///   like the team. It is erased, so agentRole reads k_flex again, whenever teamOf(agent_id)
    ///   changes value by any path (assignTeam or assignAutoTeam onto another team,
    ///   assignSpectator); assignTeam onto the team it already has keeps it. removeAgent erases it;
    ///   a setModeRules whose rules.kind differs from the kind before the call erases every record
    ///   (resetWorld's own setModeRules call keeps the kind, so a map change keeps the records).
    /// \pre Between ticks.
    [[nodiscard]] bool setAgentRole(std::uint64_t agent_id, PlayerRole role);

    /// \brief The role `agent_id` plays: std::nullopt when !modeHasRoles(modeRules().kind); else
    ///   its recorded role, or k_flex without a record (no pick yet, a bot, an unknown id).
    [[nodiscard]] std::optional<PlayerRole> agentRole(std::uint64_t agent_id) const;

    /// \brief spawnRefusal(match(), state(), agent_id, team_id, suit) (rules/spawn_gate.hpp):
    ///   k_no_lives while `agent_id` has no body and `team_id` of a k_lives match in live has 0
    ///   lives; else k_suit_full when one more body of `suit` on `team_id` would pass the mode's
    ///   suit cap. For a requester that has no id yet pass nullopt and the team it will join.
    /// \pre `suit` is a valid SuitType (not k_count).
    [[nodiscard]] std::optional<SpawnRefusal> spawnRefusalFor(std::optional<std::uint64_t> agent_id,
                                                              std::uint8_t team_id,
                                                              suit::SuitType suit) const;

    /// \brief Applies the match action Forfeit{agent_id} (rules/match.hpp); returns whether it
    ///   was accepted (round-based, warmup, `agent_id` a current duelist and the ladder longer
    ///   than team_count, so someone waits to take the slot: it moves to the
    ///   ladder's back and the next tick's warmup promotion re-slots the ladder). Refused: nothing
    ///   changes.
    [[nodiscard]] bool forfeit(std::uint64_t agent_id);

    /// \brief Applies the match action SetReady{agent_id, ready} (rules/match.hpp); returns
    ///   whether it was accepted (warmup and `agent_id` a counting human). Refused: nothing
    ///   changes.
    /// \pre Between ticks.
    [[nodiscard]] bool setReady(std::uint64_t agent_id, bool ready);
    /// \brief Applies the match action ForceReady{}; returns whether it was accepted (the phase is
    ///   warmup). Refused: nothing changes.
    /// \pre Between ticks.
    [[nodiscard]] bool forceReady();
    /// \brief unbound::isReady(match(), agent_id).
    [[nodiscard]] bool isReady(std::uint64_t agent_id) const;
    /// \brief unbound::readyTally(match()).
    [[nodiscard]] std::vector<ReadyTally> readyTally() const;

    /// \brief Applies the match action SkipFighter{agent_id} (rules/match.hpp): the host could not
    ///   give shootout fighter `agent_id` a body. Returns whether it was accepted (k_shootout,
    ///   live, `agent_id` a current fighter); then `agent_id` is out of the round and the next tick
    ///   announces its k_elimination (other 0) and the team's next fighter, or ends the round.
    ///   Refused: nothing changes.
    /// \pre Between ticks.
    [[nodiscard]] bool skipFighter(std::uint64_t agent_id);

    /// \brief Takes `agent_id`'s body out of the world (the body only: row, name, team, uid and
    ///   ladder place stay, as for a team switch) when shootoutBodyAllowed(match(), agent_id) is
    ///   false. Returns whether a body was removed: false for an agent without a body, and in every
    ///   case shootoutBodyAllowed allows (every other mode, shootout warmup, a current fighter).
    /// \pre Between ticks.
    bool withdrawWaitingBody(std::uint64_t agent_id);

    /// \brief Takes `agent_id`'s body out of the world while its spawn hold runs
    ///   (`vitals.spawn_hold_remaining_ns > 0`): no DeathEvent, no stat, no life. Row, name, team,
    ///   uid and ladder place stay, as for a team switch. Returns whether a body was removed: false
    ///   without a body and for one whose hold is over.
    /// \detail The pouch the body had at the last tick is what the next resetAgent gives
    ///   (carriedPouchFor).
    /// \pre Between ticks.
    bool withdrawHeldBody(std::uint64_t agent_id);

    /// \brief Whether `agent_id` is one of the first team_count ladder entries of a ladder mode
    ///   (ladderRounds: duel, slice wars), i.e. a current duelist; false in every other mode,
    ///   shootout included.
    [[nodiscard]] bool isDuelist(std::uint64_t agent_id) const;

    /// \brief Whether `agent_id` is on the ladder of a ladder mode (ladderRounds: duel, slice
    ///   wars), duelists included; false in every other mode, shootout included, and for an id not
    ///   on the ladder.
    /// \detail Every joiner of a ladder mode is on the ladder from its id's assignment until its
    ///   release (GameHost joinQueue / leaveQueue); assignSpectator keeps its place.
    [[nodiscard]] bool isQueueEntrant(std::uint64_t agent_id) const;

    /// \brief Number of present players the server has on `team_id`.
    /// \detail present = a body in the world whose team_id == `team_id` (humans
    ///   alive, bots alive) plus every id on the ladder (queue()) with
    ///   teamOf(id) == `team_id` and no body (a dead human awaiting respawn).
    ///   Disconnected ids are absent even though the match's team record still remembers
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
    ///   zones) between ticks, never mutated after construction or resetWorld. It is the map as
    ///   given minus its skybox pixels (`dropSkyboxPixels`): `skybox.face_size` is 0 and
    ///   `skybox.rgba` empty, every other field is as given.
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

    // --- Voice lines (unbound/game/voice_line.hpp) ---

    /// \brief Whether `speaker` may say `call` now.
    /// \detail false while teamOf(speaker) is k_spectator_team; false when
    ///   !voiceCallAllowed(call, agentRole(speaker)) (a malformed call; a role line in a mode
    ///   without roles, from k_flex, or from a role not in voiceLineRoles); false for a
    ///   k_positional placement or a k_nearby audience while `speaker` has no body in the world;
    ///   true otherwise (a bodiless player may say a radio line to k_team or k_all).
    [[nodiscard]] bool acceptsVoiceCall(std::uint64_t speaker, VoiceCall call) const;

    /// \brief What admitVoiceCall decided.
    enum class VoiceAdmissionKind : std::uint8_t { k_said, k_refused, k_rate_limited };
    /// \brief admitVoiceCall's verdict; `wait_ns` > 0 only for k_rate_limited
    ///   (voiceRateWaitNs's value).
    struct VoiceAdmission {
        VoiceAdmissionKind kind = VoiceAdmissionKind::k_said;
        std::int64_t wait_ns = 0;
    };

    /// \brief Admits `call` from `speaker` at the server's world time toNanos(state().tick).
    /// \detail k_refused when !acceptsVoiceCall(speaker, call) (nothing recorded); else
    ///   k_rate_limited with wait_ns = voiceRateWaitNs(speaker's state, now) when that is > 0
    ///   (nothing recorded); else k_said, and recordVoiceLine(speaker's state, now). Each speaker
    ///   id has its own VoiceRateState, empty at first; resetWorld empties every one. On k_said,
    ///   when voiceGrabCallSeconds(call) is set, also records the speaker's announced grab time:
    ///   the world tick at admission plus that many seconds, replacing the speaker's earlier one
    ///   (grabCallZero). Refused and rate-limited calls record nothing.
    [[nodiscard]] VoiceAdmission admitVoiceCall(std::uint64_t speaker, VoiceCall call);

    /// \brief `speaker`'s announced grab time, if any.
    /// \detail Set by admitVoiceCall; erased in the step in which `speaker` grabs any enemy flag
    ///   that captures no zone (a k_grabbed FlagEvent with agent == speaker and no zone, after that
    ///   step's stats fold has read it), by resetWorld, and for everyone when a live phase begins.
    ///   The stats fold reads every entry as StatsStepInputs::grab_calls.
    [[nodiscard]] std::optional<TickPoint> grabCallZero(std::uint64_t speaker) const;

    /// \brief Whether `delivery` reaches `viewer`.
    /// \detail k_all: every viewer. k_team: exactly chatVisibleTo(ChatLine{delivery.speaker,
    ///   ChatScope::k_team, {}}, viewer) (the speaker's own team, every spectator). k_nearby:
    ///   `viewer` is the speaker; or viewer is on k_spectator_team; or both have a body and the
    ///   Euclidean 3D distance between their body positions is <= k_voice_hearing_radius_mm. A
    ///   speaker without a body reaches only itself and spectators.
    [[nodiscard]] bool voiceReaches(VoiceDelivery const& delivery, std::uint64_t viewer) const;

    /// \brief The private line a rate-limited speaker gets: "voice lines blocked, wait <n> s"
    ///   with n = ceil(wait_ns / 1e9). Pure.
    /// \pre wait_ns > 0.
    [[nodiscard]] static std::string voiceBlockedLine(std::int64_t wait_ns);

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
    [[nodiscard]] std::vector<std::uint64_t> const& queue() const { return m_match.queue; }

    /// Whether `agent_id` is out of the CURRENT round -- true from the tick it died until the
    ///   next round starts. Always false outside a round-based mode.
    [[nodiscard]] bool isEliminated(std::uint64_t agent_id) const;

    /// The match announcements produced by the most recent tick(), for the reliable one-shot
    ///   stream (and, later, on-screen banners). Empty on a tick that announced nothing.
    ///   Round-taxonomy kinds (k_round_start/k_round_end/k_up_next/k_elimination) appear only in
    ///   a round-based mode; k_match_end also ends a continuous match (stepMatch). For a
    ///   continuous match of a teamless mode (team_count 0) whose scoring is not k_kills, tick()
    ///   sets that k_match_end's subject to the top scorer of matchStats().match.base (scoreFor
    ///   with the mode's scoreWeightsFor, world/score_rules.hpp) and its detail to
    ///   k_verdict_detail_winner, or subject 0 and detail 0 when the top score is shared or the
    ///   table is empty; a teamless k_kills k_match_end keeps stepMatch's subject and detail
    ///   (bankedLeader, the ego, agent 0, included); winner_team stays 0;
    ///   k_flag_taken/k_flag_returned/k_flag_captured/ k_flag_dropped appear in ANY mode whose map
    ///   has a flag stand, including roam, independent of the mode being round-based or the scoring
    ///   kind -- a flag stand present in tdm still announces (and so does a drop/throw in roam free
    ///   play), even though neither ever scores there. k_flag_dropped's subject is the agent the
    ///   flag left (a death, a forced drop, or a throw -- game/match_event.hpp's own doc), detail
    ///   0/1 dropped/ thrown. k_overtime appears only in a continuous (non-round-based) mode whose
    ///   live clock ran out into overtime (see overtime()). Every tick, in every mode: one k_kill
    ///   per DeathEvent of the tick (subject = victim, other = killer, winner_team =
    ///   teamOf(killer), detail as game/match_event.hpp); value = k_kill_value_midair when the
    ///   DeathEvent's `midair` is set, otherwise 0. One k_flag_denial per flagDenials() entry, in
    ///   that order, after the tick's stepMatch events (so only in the live phase outside roam).
    [[nodiscard]] std::vector<MatchEventData> const& matchEvents() const { return m_match_events; }

    /// Per-team accumulated score (index = team_id; index 0 is the MERC/FFA bucket every
    ///   k_roam/team_count==0 mode scores into -- see game/game_mode.hpp). Sized
    ///   k_max_teams + 1 so every valid team id [1, k_max_teams] has its own slot alongside
    ///   bucket 0. Fed from the same event stream stats() consumes. A flag capture (the sim's
    ///   `FlagEventKind::k_captured`) scores only under `ScoringKind::k_captures`: it adds 1 to the
    ///   capturing agent's team slot, in every phase (rules/match.hpp stepMatch, step 5);
    ///   a zone capture adds nothing.
    std::array<std::int64_t, k_max_teams + 1> const& teamScores() const {
        return m_match.team_scores;
    }

    /// \brief The current round index (rounds ended so far in this match).
    std::uint32_t roundIndex() const { return m_match.round_index; }

    /// \brief The overtime the live phase is in; k_none outside the live phase, in round-based
    ///   modes and whenever ModeRules::overtime_min == 0.
    /// \detail Entered only when the live clock (time_limit_s > 0) of a continuous mode runs out,
    ///   as overtimeVerdict decides from the tick's scores (captures of that tick included) and
    ///   its carried flags (FlagPhase::k_carried, carrier team = teamOf(holder)), zone flags left
    ///   out.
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
    [[nodiscard]] OvertimeKind overtime() const { return m_match.overtime; }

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
    ///   Order within one tick: stepWorld, then the match-stats fold of that step, then the
    ///   history record, then stepMatch on the step's events, then applyEdits of its edits. A
    ///   tick's edits (ResetFlags included) therefore land after that tick's world step: a
    ///   carrier released by ResetFlags while standing on a flag stand grabs again on the next
    ///   tick's step at the earliest.
    ///   `debug_out`, if non-null, receives stepWorld's per-agent debug samples of this tick (see
    ///   stepWorld's `debug_out`).
    ///   The step judges late actions against this server's own past: stepWorld receives as
    ///   `late_frames` every history entry (its tick and its world's agents), so a late round's
    ///   catch-up step is judged against the agents of the world this server produced at that tick
    ///   (and an own contact or blast on the author is back-dated with it; impulses are back-dated
    ///   without frames, see stepWorld). The history holds every catch-up tick of an applied-late
    ///   action: queueActions refuses an action unless the history holds its tick and the tick
    ///   before it, and the history is contiguous from its last resetWorld on.
    ///   stepWorld's `blind_window_ticks` holds, per agent, the blind window queueActions stored
    ///   with the authored list it applies at this tick (0 when none was queued for it, and for
    ///   every agent that is not authored), so each in-time spawn's basis is judged against its
    ///   author's W.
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

    /// \brief The match this server runs (rules/match.hpp steps it once per tick() and on every
    ///   match method between ticks).
    [[nodiscard]] MatchState const& match() const { return m_match; }

    /// \brief The k_match_state payload: mode and team count from modeRules(), the match phase,
    ///   phaseEndsNs(), teamScores(), roundIndex(), queue(), zoneOwners() and overtime();
    ///   suit_cap_thirds from modeRules().suit_cap_thirds; team_population[t] =
    ///   teamPopulation(match(), state(), t) for every t in [0, k_max_teams], saturated at 255;
    ///   shootout_lines = shootoutShownLines(); mode_changes 0 (the host sets it).
    [[nodiscard]] MatchStateData matchStateData() const;

    /// \brief shootoutShownLine(match(), the current match's stats table, t) for every team id t;
    ///   index = team id, so index 0 and every team past 2 are always empty. Pure query.
    [[nodiscard]] std::array<std::vector<std::uint64_t>, k_max_teams + 1> shootoutShownLines()
        const;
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
    ///   map's key. Every tick() folds its step into it with foldStepStats (rules/stats.hpp). A
    ///   row is created by the first tick() or event that
    ///   names an agent id, and is kept after an agent leaves (until a fold erases its row or the
    ///   next match starts), so departed players keep their final numbers on the scoreboard of
    ///   the match they played in.
    ///   On the tick a live phase begins from k_warmup (the phase before the tick's stepMatch was
    ///   k_warmup and after it k_live), after that tick's fold, every departed id (isPresent false)
    ///   is dropped for good: its row, its nameOf entry, its team record (teamOf reads 0) and its
    ///   uid association (a later rejoin under that uid starts a fresh row); isPresent reads true
    ///   for it again (the "unknown id" rule). Every remaining row is then set to PlayerStats{}:
    ///   a present player keeps a row of zeros, and the numbers count from the next tick on. No
    ///   other phase change touches them; resetWorld empties the table.
    StatsTable const& stats() const { return m_stats; }

    /// \brief The scoreboard's SCORE for `agent_id`.
    /// \detail In a teamless kill-scoring match (modeRules().team_count == 0 and scoring ==
    ///   ScoringKind::k_kills) it is the agent's entry in match().agent_kills, the tally the
    ///   score limit is checked against, or 0 without an entry. In every other mode it is
    ///   scoreFor(kills, damage_dealt, captures, returns, scoreWeightsFor(modeRules().scoring))
    ///   over the agent's stats() entry (world/score_rules.hpp), or 0 for an id without one. The
    ///   value then adds matchStats().map.rows[agent_id].extra_points_milli / 1000 (truncating; 0
    ///   without a row), also for an id without a stats() entry: role points in a mode with roles
    ///   and spot points in every team mode. Agent 0 is a valid id.
    [[nodiscard]] std::int64_t scoreboardScore(std::uint64_t agent_id) const;

    /// \brief The stats this server recorded (rules/match_stats.hpp): the match table since warmup
    ///   last went live, the map table since setModeRules/resetWorld or, after a k_map summary,
    ///   since the next live phase begins from k_warmup.
    /// \detail tick() folds a step only when the match was in k_live before the step and the mode
    ///   is not k_roam; the fold's StatsStepInputs carry roles = the role record (each recorded
    ///   agent's agentRole) when modeHasRoles(modeRules().kind), else null, spots = spots()
    ///   of the same tick and denials = flagDenials() of the same tick. setAgentUid / removeAgent
    ///   fold a departed same-uid row into the survivor in both tables (foldMatchStatsRow, and
    ///   foldStats for `base`) exactly when they fold stats(), and erase the departed row.
    ///   setModeRules and resetWorld empty the whole tracker (both tables and the memory). Whenever
    ///   a live phase begins (the phase before the tick's stepMatch was not k_live, the phase after
    ///   is) the memory's windows, grab ticks and lives are cleared (clearStatsLivesAndWindows);
    ///   the match table is emptied only when that phase came from k_warmup, and the map table
    ///   then too when a k_map summary was built since it was last emptied (so the map's rows,
    ///   role and spot points included, stay readable through the intermission and warmup).
    [[nodiscard]] MatchStatsTracker const& matchStats() const { return m_match_stats; }

    /// \brief The summaries the most recent tick() produced, in event order; empty on most ticks.
    ///   winner_agent = the event's subject_agent when its detail is k_verdict_detail_winner,
    ///   else nullopt (matchEvents() carries the teamless leader or top scorer that way).
    /// \detail One per k_match_end and k_map_end of the tick, in event order: a round-based
    ///   k_match_end -> kind k_match (match table, no awards); a continuous k_match_end or a
    ///   k_map_end -> kind k_map (map table, awards; winner from that event); mode =
    ///   modeRules().kind; round_index, winner_agent (as above) and
    ///   winner_team from the event; team_scores = teamScores() after the tick's stepMatch; tick =
    ///   state().tick; rows = buildSummaryRows of the kind's table (match table for k_match, map
    ///   table for k_map) with at most k_max_summary_rows rows and each id's nameOf (truncated to
    ///   k_max_player_name_bytes), teamOf, isPresent and
    ///   agentRole(id).value_or(PlayerRole::k_flex); awards = pickAwards(mode, rows) for k_map,
    ///   empty for k_match. Each row's `score`: with modeRules().team_count == 0 and scoring ==
    ///   ScoringKind::k_kills, the row id's entry in match().agent_kills after the tick's stepMatch
    ///   (0 without an entry); in every other mode scoreFor(base.kills, base.damage_dealt,
    ///   base.captures, base.returns, scoreWeightsFor(modeRules().scoring)) over the row's own
    ///   `base` (world/score_rules.hpp), plus row.stats.extra_points_milli / 1000 (truncating), in
    ///   every mode. Agent 0 is a valid id. A k_map summary leaves the map table as it is (see
    ///   matchStats() for when it is emptied). The teamless top scorer rule applies to a continuous
    ///   k_match_end only, never to k_map_end.
    [[nodiscard]] std::vector<MatchSummary> const& matchSummaries() const {
        return m_match_summaries;
    }

    /// \brief The spot lines the most recent tick() produced, in foldSpots order; empty on most
    ///   ticks and always in a mode without teams (modeRules().team_count == 0).
    /// \detail Per tick, when team_count > 0: foldSpots(memory, the stepped world, match() as it
    ///   was before the tick's stepMatch); each Spot whose target is in the stepped world gives
    ///   ChatLine{spotter, ChatScope::k_team, spotLineText(facts), spotted_agent = target} with
    ///   facts read from the target's stepped state: speed llround of |velocity| in mm/s,
    ///   vitals.armor, spawn.suit_type, agentRole(target), and calloutAt(map(), position x,
    ///   position y) (mm). A Spot whose target left the world in that step gives no line. The lines
    ///   never enter recentChat(). resetWorld and setModeRules empty the spot memory.
    [[nodiscard]] std::vector<ChatLine> const& spotLines() const { return m_spot_lines; }

    /// \brief The spots behind spotLines() (same order, one per line): who spotted whom.
    [[nodiscard]] std::vector<Spot> const& spots() const { return m_spots; }

    /// \brief The flag denials the most recent tick() found (findFlagDenials over the tick's world
    ///   step), the ones foldMatchStatsStep folded; empty on a tick outside the live phase, in
    ///   roam, or without a qualifying grab or return.
    [[nodiscard]] std::vector<FlagDenial> const& flagDenials() const { return m_flag_denials; }

    /// \brief serializeWorldState of the current state (tests only; the game's snapshots go out as
    ///   GameHost k_snapshot_part parts).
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
    /// \brief The actions queued for one future tick, with the blind window they are judged with
    ///   (the largest W of the lists that arrived for it).
    struct QueuedActions {
        std::vector<AgentAction> actions;
        std::int64_t blind_window_ticks = 0;
    };
    std::unordered_map<std::uint64_t, std::map<std::int64_t, QueuedActions>> m_queued_actions;
    std::unordered_map<std::uint64_t, std::vector<AgentAction>> m_late_actions;
    std::vector<std::pair<std::uint64_t, ActionVerdict>> m_verdicts;
    std::unordered_map<std::uint64_t, std::uint64_t> m_highest_action_seq;
    // Per authored agent, the actions queueActions took per action tick (tag ns -> count), for
    // k_max_authored_actions_per_tick; ticks too old to be taken again are pruned on each call.
    std::unordered_map<std::uint64_t, std::map<std::int64_t, std::size_t>> m_actions_taken;
    /// \brief Forgets every buffered control and action of `agent_id` and its per-tick action
    ///   counts (not the authored mark nor the highest seq), rejecting each dropped queued or
    ///   accepted-late action `k_no_body`.
    void dropAuthoredQueues(std::uint64_t agent_id);
    /// \brief The input of authored `agent_id` for the tick at `produced_ns`: its controls tagged
    ///   for that tick (else the last applied ones) and its actions queued for that tick, then its
    ///   accepted late actions; consumes both and rejects `k_too_late` every queued action of an
    ///   earlier tick. `*blind_window_ticks_out` receives the blind window of the list queued for
    ///   that tick, 0 when none was.
    /// \pre blind_window_ticks_out != nullptr
    AgentInput authoredInput(std::uint64_t agent_id, std::int64_t produced_ns,
                             std::int64_t* blind_window_ticks_out);
    /// \brief Queues a `k_rejected` verdict with `reason` for every action in `actions`.
    void rejectAll(std::uint64_t agent_id, std::vector<AgentAction> const& actions,
                   ActionRejectReason reason);

    std::int64_t m_late_controls_dropped = 0;
    // Per authored agent: its coasting ticks after it had been fed; see lateCoastedTicks().
    std::unordered_map<std::uint64_t, std::int64_t> m_late_coasted_ticks;
    std::int64_t m_late_actions_applied = 0;
    std::int64_t m_actions_rejected = 0;
    // Loadout changes since the last tick() (agent id -> latest loadout), drained into
    // m_loadout_changes at the end of the next tick(); see loadoutChanges().
    std::map<std::uint64_t, AgentLoadout> m_pending_loadout_changes;
    std::vector<AgentLoadoutEntryData> m_loadout_changes;
    // Queues `loadout` as `agent_id`'s latest change for the next loadoutChanges() list.
    void recordLoadoutChange(std::uint64_t agent_id, AgentLoadout const& loadout);
    StatsTable m_stats;
    // Match and map stats tables plus their cross-tick memory; see matchStats().
    MatchStatsTracker m_match_stats;
    // A k_map summary was built since the map table was last emptied: the next live phase begun
    // from k_warmup empties it. Cleared with m_match_stats.
    bool m_map_table_summarized = false;
    // Round muzzles and flag throws remembered across ticks for the match events' distances;
    // folded after every stepWorld in every phase and mode, cleared with m_match_stats.
    EventOrigins m_event_origins;
    // The summaries the most recent tick() built; see matchSummaries().
    std::vector<MatchSummary> m_match_summaries;
    // Marks and cooldown stamps foldSpots carries across ticks; see spotLines().
    SpotMemory m_spot_memory;
    // The spots and their chat lines the most recent tick() produced; see spots(), spotLines().
    std::vector<Spot> m_spots;
    std::vector<ChatLine> m_spot_lines;
    // The flag denials the most recent tick() folded; see flagDenials().
    std::vector<FlagDenial> m_flag_denials;
    /// \brief Refills m_spots and m_spot_lines from foldSpots over the stepped world `next`, as
    ///   spotLines() describes; leaves both empty when modeRules().team_count == 0.
    void collectSpotLines(WorldState const& next);
    // Moves `from`'s rows of both match stats tables into `into`'s and erases `from`'s.
    void foldMatchStatsRows(std::uint64_t into, std::uint64_t from);
    // The top scorer of the match table's base columns under the mode's score weights, nullopt
    // when the top score is shared or the table is empty.
    std::optional<std::uint64_t> matchTopScorer() const;
    // The team an agent had when it picked its role, and the role (see setAgentRole).
    struct RoleRecord {
        std::uint8_t team_id = 0;
        PlayerRole role = PlayerRole::k_flex;
    };
    // agent_id -> its role pick; an entry whose team no longer matches teamOf is dropped by
    // dropStaleRoles after every match change.
    std::map<std::uint64_t, RoleRecord> m_roles;
    // Erases every m_roles entry whose recorded team differs from teamOf(id).
    void dropStaleRoles();
    // Forgets every departed id for good: its m_stats and m_names rows, its team record
    // (ForgetAgent), its m_agent_uid entry and the m_uid_owner entry it still owns; m_departed
    // ends empty. Run when a live phase begins from warmup (see stats()).
    void dropDepartedRows();
    // Builds the summary for one k_match_end of this tick (see matchSummaries()).
    MatchSummary buildMatchSummary(MatchEventData const& event);
    // agent_id -> scoreboard display name: seeded by addAgent (botDisplayName of the added
    // suit) and overridden by setAgentName. Survives removeAgent (see nameOf); resetWorld drops
    // a departed id's entry, keeps a present id's.
    std::unordered_map<std::uint64_t, std::string> m_names;
    // Ids removeAgent has taken the body of, whose m_stats/m_names row and team record is kept
    // waiting for a possible reconnect (see setAgentUid) until the next match starts
    // (dropDepartedRows) -- see isPresent.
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

    /// \brief The match this server runs, stepped by stepMatch after every world step and changed
    ///   between steps by applyMatchAction (rules/match.hpp).
    MatchState m_match;
    /// \brief The match announcements of the most recent tick() (see matchEvents()).
    std::vector<MatchEventData> m_match_events;
    /// \brief The rules' context over this server's map, world and the current match's stats table
    ///   (`m_match_stats.match.base`).
    [[nodiscard]] MatchContext matchContext() const {
        return MatchContext{m_map, m_world, &m_match_stats.match.base};
    }
    /// \brief Applies `action` with applyMatchAction: adopts its next match and applies its edits
    ///   (applyEdits); a refused action changes nothing. Returns the step for its answer fields
    ///   (`accepted`, `team_id`); its `next` is moved out.
    MatchStep actOnMatch(MatchAction const& action);
    /// \brief Applies the rules' world edits in order: RemoveBody -> removeBody, SetBodyTeam -> the
    ///   body's `spawn.team_id`, RefillPouches -> refillPouchesForNewRound, ResetFlags ->
    ///   resetFlags (the flags go home as `seededFlags(map(), modeRules())`),
    ///   ClearDeployables -> no deployables, AddDeployable ->
    ///   addDeployable, SetMatchSessionRules -> `m_world.rules.friendly_fire`/`flag_return_ns`,
    ///   DrainArmor -> the body's armor lowered by its amount, floored at 0 (no body: nothing); a
    ///   body at 0 dies in the next tick's ordinary death path.
    void applyEdits(std::vector<WorldEdit> const& edits);
    /// \brief Replaces the world's flags by `seededFlags(m_map, m_match.rules)` (all at home) and
    ///   gives every agent whose arm item is `k_flag` its weapon's arm item back, ready count 0.
    void resetFlags();
    /// \brief Records every agent of `m_world` with its own body team (RecordTeam), the way the
    ///   constructor and resetWorld take a pre-composed world's teams.
    void recordWorldTeams();
    /// \brief An agent's pouch on its last live tick and that tick, see carriedPouchFor.
    struct PouchRecord {
        ArmPouch pouch;
        TickPoint at = tickFromNanos(0);
    };
    std::unordered_map<std::uint64_t, PouchRecord> m_pouches;
    // agent id -> the lowest round-id low half no earlier body of that id has used; see resetAgent.
    std::map<std::uint64_t, std::uint64_t> m_round_counters;
    void applyTeam(PlayerState& state) const;
    /// \brief Takes `agent_id`'s body out of the world with its buffered inputs and pending slot
    ///   grant; presence, stats row, name, team and uid association stay as they are.
    /// \detail The shared tail of `removeAgent` and the whole of every body-only removal (team
    ///   switch, spectating, slice-wars round reset, a withdrawn waiting or held body). No body is
    ///   a no-op. The body's in-flight projectiles keep its stable id as their owner, so none is
    ///   invalidated; with no body behind that id they hit everyone, with no self-grace.
    void removeBody(std::uint64_t agent_id);
    // Recent chat, oldest first (see postChat) -- server-side metadata beside
    // the stats, never sim state.
    std::deque<ChatLine> m_chat;
    // Every speaker's admitted voice lines (admitVoiceCall), server-side metadata beside the chat;
    // cleared by resetWorld, where the world clock restarts.
    std::unordered_map<std::uint64_t, VoiceRateState> m_voice_rate;
    // Every speaker's announced grab time (grabCallZero), server-side metadata like m_voice_rate;
    // ordered so the stats fold reads it deterministically.
    std::map<std::uint64_t, TickPoint> m_grab_calls;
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
};

}  // namespace unbound
