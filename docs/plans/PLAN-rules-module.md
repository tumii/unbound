# PLAN-rules-module: match rules as a pure module that steps a MatchState datum, out of GameServer

Status: ready
High pair: no
Backlog source: none (the developer, 2026-10-15: "rules module influences world (flag captures, returns, round ends, warmup or not,...) -> I guess those datums are also state-full and can be stepped by events (and time limits) => this module would also manage the join funnel etc. Changing of spawn location..."; "timestamps shall in general be all relative to round start ... anyway, on the wire, we need the stamps").
Concept sources: `guidance/unbound - gametypes.csv` (modes, scoring, rounds). No row changes; the rules move bit-identically.
Owner of the plan: planner + developer.

Plan 4 of the dependency cleanup series. It runs after PLAN-state-datums and PLAN-unbound-self-contained (paths below are the ones that plan creates: `unbound/common/units.hpp`, ...). It may run in parallel with PLAN-shell-orchestrator: this plan does not touch `src/unbound/app/main.cpp`, and the shell plan does not touch `session.cpp`, `session_feed.cpp`, `server/` or `client/`.

## Goal

The match rules live inside `GameServer` as private members and helpers (`server/game_server.cpp` `advanceMatchPhase`, `beginRound`, `endRoundIfDecided`, the ladder, overtime and slice-wars hooks), and they mutate the world directly. That makes them testable only through a whole server, and the match is no datum anyone can read. This plan makes the match an explicit datum, `MatchState` in `//unbound/state`. A pure rules module in `//src/unbound/rules` steps it from the step's events and the world, and applies the between-tick actions (mode change, team picks, ladder). It returns the next `MatchState`, the world edits for the server to apply, and the announcements. `GameServer` becomes orchestration: step the world, step the match, apply the edits. The match phase leaves `WorldState`, since the sim never reads it.

## Scope

- In:
  - `MatchState` datum (`unbound/state/match.hpp`): mode rules, phase, `phase_start_tick`, `round_start_tick`, round index, team scores, overtime, teams, ladder, eliminations, match over/winner, zone owners, slice-wars engagement, auto-join parity, pending announcements.
  - `//src/unbound/rules` (new package):
    - `:match` with `stepMatch`, `applyMatchAction`, `phaseEndsNs` and the queries.
    - `:stats` with `foldStepStats` and `foldStats`.
    - `:overtime`, `:slice_wars` and `:spawn_select`, moved unchanged from `//src/unbound/server`.
  - `WorldEdit` and `MatchAction` datums (in `rules/match.hpp`). `GameServer` applies the edits between steps exactly as it mutates the world today.
  - `world/game_mode.hpp` and `world/match_event.hpp` move to `//unbound/game` (`MatchState` holds `ModeRules`, `OvertimeKind` and `MatchEventData`, and `//unbound/state` may not reach `//src`).
  - `PlayerStats` moves to `//unbound/state/stats.hpp`. The per-tick stats accumulation leaves `GameServer::tick` for `foldStepStats`.
  - `WorldState::phase` is deleted. The phase lives only in `MatchState`, and `GameClient` no longer writes it into its world.
  - One `MatchStateData` projection (`GameServer::matchStateData()`) replaces the two hand-written copies in `server/game_host.cpp` and `app/session.cpp`.
- Out:
  - Wire changes: `MatchStateData`, `SimRulesData` (it keeps its `phase` byte) and every codec stay byte-identical.
  - Roster bookkeeping (names, uids, presence, the stats rows' uid folds), chat, inputs, actions, history and pouch records stay in `GameServer`.
  - Host plumbing (`/map`, bots, `/record`, `/kick`, `mode_changes`) stays in `GameHost`/session.
  - Client-side funnel UI (PLAN-shell-orchestrator), new modes, and any behaviour change.
  - The 2026-10-15 idea of consuming admin actions inside `stepMatch`: replaced by `applyMatchAction` (Decisions).

## Decisions (developer)

- 2026-10-15: one monotonic session tick. `MatchState` carries `round_start_tick` and `phase_start_tick`, and "time in round/phase" is derived from them. No clock change on the wire.
- 2026-10-15: the match phase leaves `WorldState`. Anything the sim must know about the match reaches it as a `SessionRules` field written through a `WorldEdit` (today `friendly_fire` and `flag_return_ns`; the sim reads no phase, since `physics/world_step.cpp` only copies it).
- 2026-10-15: stats are a separate fold, not part of `stepMatch`.
- 2026-10-17: between-tick changes (mode rules, team picks, spectate, auto-team, ladder join/leave, the roster's team records) are `MatchAction` datums applied immediately by the pure `applyMatchAction`, at the moment the server receives them, with the same output shape as `stepMatch`. Behaviour stays bit-identical: `assignTeam` still answers synchronously, and `chooseAutoTeam` sees a mode change made between the same two ticks.
- Planner (engineering): the `GameServer` public match API (`setModeRules`, `assignTeam`, `assignSpectator`, `chooseAutoTeam`, `assignAutoTeam`, `joinQueue`, `leaveQueue`, `teamOf`, `teamPopulation`, `queue`, `isEliminated`, `matchEvents`, `teamScores`, `roundIndex`, `overtime`, `phaseEndsNs`, `zoneOwners`, `sliceWarsFront`, `modeRules`, `stats`) stays with the same signatures and contracts, except `queue()` (returns `std::vector`). It becomes a thin facade over `m_match` plus the rules functions. Every existing server, host and session test therefore stays the behavioural spec and must pass unchanged, except for the mechanical `state().phase` -> `match().phase` rename.

## Current state

- `src/unbound/server/game_server.hpp`/`.cpp` (748/1257 lines):
  - Match members: `m_rules`, `m_phase_ticks` (incremented once per `advanceMatchPhase`, zeroed at every phase change and by `setModeRules`), `m_team_scores`, `m_round_index`, `m_overtime`, `m_sudden_death_spent`, `m_overtime_started_ticks`, `m_teams` (`unordered_map`), `m_auto_join_parity`, `m_queue` (`deque`), `m_eliminated`, `m_match_events`, `m_pending_match_events`, `m_match_over`, `m_match_winner`, `m_zone_owners`, `m_slice_wars_active`.
  - Helpers: `advanceMatchPhase` (l.998), `endRoundIfDecided`, `beginRound`, `endContinuousMatch`, `enterOvertime`, `applyOvertimeVerdict`, `currentOvertimeVerdict`, `carriedFlags`, `promoteFromQueue`, `rotateQueue`, `duelists`, `duelistsPresent`, `isQueued`, `hasBody`, `sliceWarsRoundEndReset`, `sliceWarsHandleCapture`, `refillPouchesForNewRound`, `freeArmSlots`, `secondsToTicks` (anonymous namespace, `k_ticks_per_second = 1e9 / k_physics_tick_ns`).
  - The stats loop lives in `tick()` (l.832-870). `foldStats(PlayerStats&, PlayerStats const&)` is declared in `game_server.hpp`.
- World mutations from the match code:
  - `m_world.phase` writes.
  - `m_world.rules.friendly_fire`/`flag_return_ns` (`setModeRules`).
  - `removeBody` (team switch, spectate, slice-wars reset).
  - The body's `spawn.team_id` (a first `assignTeam`).
  - `refillPouchesForNewRound` (erases `m_pouches`, refills live agents).
  - `m_world.flags = initialFlags(m_map)` and `m_world.deployables.clear()` (slice-wars resets).
  - `addDeployable(sliceWarsProtector(...))` (`beginRound`).
- Ordering fact the module must keep: inside one `advanceMatchPhase`, later reads of bodies see earlier removals. In warmup, `promoteFromQueue` may remove a switching duelist's body and the same call's `duelistsPresent()` then reads false. `teamPopulation` counts bodies by `spawn.team_id`, which a first `assignTeam` has just rewritten.
- `src/unbound/server/{overtime,slice_wars,spawn_select}.hpp/.cpp` plus tests: pure rule helpers. `spawn_select` is used by app (`BUILD.bazel` l.107, 194, 1619) and by world tests (l.534, 552); `slice_wars` by app (l.106, 1618, 1681).
- `src/unbound/world/game_mode.hpp` (`ModeKind`, `ModeRules`, `rulesFor`, `LifeKind`, `ScoringKind`, `OvertimeKind`, `k_max_teams`, `k_spectator_team`, `k_zone_closed`; 61 includers, target `world:game_mode`, a dep of `world:world`) and `world/match_event.hpp` (`MatchEventKind`, `MatchEventData`, `k_kill_detail_*`, `k_kill_value_midair`; 24 includers) are std-only leaves. `world/score_rules.hpp` depends on `game_mode` and stays in world.
- Phase readers outside the server:
  - `server/game_host.cpp` l.221, 234, 1110-1115.
  - `app/session.cpp` l.984 (`matchStateFromServer`) and l.2422/2443/2734 (`setMatchOverride`).
  - `app/session_feed.cpp` l.35 (`world->phase = rules.phase`).
  - `client/game_client.cpp` l.126-136 (`setMatchOverride(MatchPhase, bool)`, `applyMatchOverride`).
  - `physics/world_step.cpp` l.127 (`next.phase = prev.phase`).
  - Tests: `state().phase` 42x in `game_server_test.cc`, 5x in `game_host_test.cc`, 2x in `net_session_test.cc`.
- `MatchStateData` is built twice with the same body: `GameHost::matchState` (`game_host.cpp` l.218-230) and `matchStateFromServer` (`session.cpp` l.981-993).

## Design

### Packages and edges

- `//unbound/game` gains `game_mode.hpp` (target `:game_mode`) and `match_event.hpp` (`:match_event`), moved by `git mv`. Namespaces stay as they are (plain `namespace unbound`, no `inline namespace game`), so the move is pure. Every includer and BUILD dep is rewritten. Rules: `world -> game` added (`world:world` and `world:score_rules` use `:game_mode`), plus every other `X -> game` line `scripts/dependency-graph.sh --check` reports for former `world:game_mode`/`world:match_event` users (today config and several render targets; a package already allowed `-> game` needs nothing).
- `//unbound/state` gains `match.hpp` (`:match`; deps `//unbound/game:{game_mode,match_event,match_phase}`, `//unbound/common:units`) and `stats.hpp` (`:stats`; std only).
- `//src/unbound/rules` (new):
  - `:overtime`, `:slice_wars` and `:spawn_select` are `git mv`ed from `src/unbound/server/` with their tests, unchanged apart from includes.
  - `:stats` (`stats.hpp`/`.cpp`; deps `//unbound/state:{stats,events,agent}`).
  - `:match` (`match.hpp`/`.cpp`; deps `//unbound/state:{match,world,events,agent,flag,deployable}`, `//unbound/game:*` as included, `//unbound/kinematics:tuning` for `k_physics_tick_ns`, `//src/unbound/world`, `:overtime`, `:slice_wars`).
  - Allowed edges: `rules -> state, game, common, kinematics, world`. Added: `server -> rules`; `app -> rules` is covered by `app -> *`. World's two map tests (`skatepark_map_test`, `drop_map_test`) switch their `server:spawn_select` dep to `rules:spawn_select`. They need no rule line, because `scripts/depgraph.py` graphs only `cc_library`/`cc_binary` rules.
  - `rules` never depends on `physics`, `server`, `net` or `sync`.
- `//src/unbound/server:game_server` adds deps `//src/unbound/rules:{match,stats}`, `//unbound/state:{match,stats}`.

### MatchState and the derived clock

- `phase_ticks(now) = (now - phase_start_tick) / k_physics_tick`. This equals today's `m_phase_ticks`, because the match is stepped exactly once per world tick, right after `stepWorld` (`now` = the stepped world's tick), and every place that zeroes `m_phase_ticks` stamps `phase_start_tick = now` instead:
  - in `stepMatch`, `now` = `ctx.world.tick`;
  - in `applyMatchAction`, `now` = `ctx.world.tick`, the current tick between steps.
- `k_roam` never ages: today's roam branch returns before `++m_phase_ticks`, so `stepMatch` sets `phase_start_tick = now` on every roam step. `phaseEndsNs` for a roam rules override with `time_limit_s > 0` stays `now + time_limit`, as today.
- `overtime_start_tick` replaces `m_overtime_started_ticks`: stamped `now` on entering sudden death.
- `round_start_tick` is stamped `now` whenever a round goes live (`beginRound`) and by `SetModeRules`. Nothing reads it yet besides tests: it is the round-relative time base the developer asked for.
- `teams` is a `std::map` (value semantics and `operator==` for tests; nothing iterates it for an outcome). `queue` is a `std::vector`.

### Edits and the working roster

- `stepMatch` and `applyMatchAction` never mutate the world. They return `WorldEdit`s in the order today's code performs the mutations. `GameServer::applyEdits` applies them in that order, at the same point in `tick()` where `advanceMatchPhase` ran, and right after each between-tick action.
- Each call keeps a private working roster built from `ctx.world.agents` (agent id and `spawn.team_id` per body). A `RemoveBody` it emits erases the id from that roster, and a `SetBodyTeam` rewrites the team there. Every read of "has a body", "no agents" and team population inside the call goes through the roster, so it sees the call's own earlier edits exactly as today's in-place mutation did. Every other world read (flags for overtime and the slice-wars capture, agent velocity for `k_flag_taken`'s value) reads `ctx.world` as given. None of them follows an edit in the same call today.
- Edit application in `GameServer`:
  - `RemoveBody` runs `removeBody(id)` (body, inputs, queues with `k_no_body` verdicts).
  - `SetBodyTeam` sets the body's `spawn.team_id`.
  - `RefillPouches` runs today's `refillPouchesForNewRound()`.
  - `ResetFlags` sets `m_world.flags = initialFlags(m_map)`.
  - `ClearDeployables` clears `m_world.deployables`.
  - `AddDeployable` runs `std::ignore = addDeployable(state)`.
  - `SetMatchSessionRules` writes `m_world.rules.friendly_fire` and `flag_return_ns`.

### Phase out of WorldState

- `WorldState::phase` and its include of `match_phase.hpp` are deleted, along with `world_step.cpp`'s copy line.
- `GameClient::setMatchOverride(MatchPhase, bool)` becomes `setMatchOverride(bool friendly_fire)`. Its `MatchOverride` keeps only `friendly_fire`, and the callers in `session.cpp` pass `r.friendly_fire`.
- `session_feed.cpp`'s `applyStreamRules` writes only `friendly_fire`.
- `GameHost::simRules()` and the broadcast-on-change check read `m_server.match().phase`.
- `SimRulesData`/`MatchStateData` keep `phase` on the wire. Snapshot bytes are unchanged (phase was never serialized), so the kernel identity hash is unchanged.

### Numbers

- No new numbers. `k_ticks_per_second` stays `1'000'000'000 / k_physics_tick_ns` (`unbound/kinematics/tuning.hpp`), moved into `rules/match.cpp`. `flag_return_ns = flag_return_s * 1e9 ns`, as in `setModeRules` today.

### Public API sketch

```cpp
// unbound/state/match.hpp
namespace unbound {

/// \brief The match a server runs: mode rules, phase clock, scores, teams, ladder and the live
///   zone owners. Stepped only by rules/match.hpp; never part of WorldState or a snapshot (the
///   wire carries its projection, MatchStateData).
/// \detail Default-constructed it is the match a fresh server starts with: k_roam rules, phase
///   live, no teams, empty ladder, no zone owners.
struct MatchState {
    ModeRules rules = rulesFor(ModeKind::k_roam);
    MatchPhase phase = MatchPhase::k_live;
    TickPoint phase_start_tick = tickFromNanos(0);   ///< the tick the current phase began
    TickPoint round_start_tick = tickFromNanos(0);   ///< the tick the current round went live
    std::uint32_t round_index = 0;
    std::array<std::int64_t, k_max_teams + 1> team_scores{};  ///< index = team id; 0 = FFA bucket
    OvertimeKind overtime = OvertimeKind::k_none;
    bool sudden_death_spent = false;
    TickPoint overtime_start_tick = tickFromNanos(0); ///< the tick the current sudden death began
    std::map<std::uint64_t, std::uint8_t> teams;      ///< agent id -> team (k_spectator_team incl.)
    std::size_t auto_join_parity = 0;
    std::vector<std::uint64_t> queue;                 ///< the ladder, front first (humans only)
    std::vector<std::uint64_t> eliminated;            ///< out of the current round
    bool match_over = false;
    std::uint64_t match_winner = 0;
    std::vector<std::uint8_t> zone_owners;            ///< one per map zone, map order
    bool slice_wars_active = false;                   ///< k_slice_wars on a valid layout
    std::vector<MatchEventData> pending_events;       ///< announced by the next stepMatch
    [[nodiscard]] bool operator==(MatchState const&) const = default;
};

}  // namespace unbound
```

```cpp
// unbound/state/stats.hpp
/// \brief Per-agent session stats (moved unchanged from game_server.hpp, Doxygen included).
struct PlayerStats { /* kills, deaths, damage_dealt, damage_taken, top_speed_mm_s, captures,
                        returns, midairs -- as today */ };
/// \brief Stats rows by stable agent id.
using StatsTable = std::unordered_map<std::uint64_t, PlayerStats>;
```

```cpp
// src/unbound/rules/stats.hpp
/// \brief Adds `from` into `into` (moved unchanged from game_server.hpp).
void foldStats(PlayerStats& into, PlayerStats const& from);

/// \brief Accumulates one step's stats into `stats`, in place.
/// \detail For each DamageEvent: target's damage_taken += amount; source_owner's damage_dealt +=
///   amount unless source_owner == target_agent. Midairs, credited to source_owner: +1 per
///   DamageEvent with `midair` and source k_projectile; +1 per one with `midair` and source
///   k_explosion when the step holds no `midair` k_projectile DamageEvent with the same
///   source_owner and target_agent. Per DeathEvent: victim's deaths += 1; killer's kills += 1
///   unless killer == victim. Per FlagEvent: k_captured credits `agent` a capture; k_returned with
///   agent != 0 credits a return (a timed return, agent 0, credits nobody). Then for every agent
///   in `agents`: top_speed_mm_s = max(row, llround(|velocity| in mm/s)). A row is created the
///   first time any of these names an id (in that order: damage, midairs, deaths, flags, speed),
///   so every agent in `agents` has a row afterwards.
void foldStepStats(StatsTable& stats, WorldStepEvents const& events,
                   std::span<PlayerState const> agents);
```

```cpp
// src/unbound/rules/match.hpp
namespace unbound {

/// \brief A change to the world the match asks for; the server applies the list in order.
struct RemoveBody { std::uint64_t agent_id = 0; };            ///< body, inputs and queued actions
struct SetBodyTeam { std::uint64_t agent_id = 0; std::uint8_t team_id = 0; };
struct RefillPouches {};    ///< erase every pouch record; refill every live non-flag arm pouch
struct ResetFlags {};       ///< flags back to the map's own stands (initialFlags)
struct ClearDeployables {};
struct AddDeployable { DeployableState state; };              ///< addDeployable's contract
struct SetMatchSessionRules { bool friendly_fire = false; NanosecondI64 flag_return_ns{}; };
using WorldEdit = std::variant<RemoveBody, SetBodyTeam, RefillPouches, ResetFlags,
                               ClearDeployables, AddDeployable, SetMatchSessionRules>;

/// \brief A between-tick change to the match.
struct SetModeRules { ModeRules rules; };
struct AssignTeam { std::uint64_t agent_id = 0; std::uint8_t team_id = 0; };
struct AssignSpectator { std::uint64_t agent_id = 0; };
struct AssignAutoTeam { std::uint64_t agent_id = 0; };
struct ChooseAutoTeam { std::vector<std::uint8_t> reserved; };   ///< choose without assigning
struct JoinQueue { std::uint64_t agent_id = 0; };
struct LeaveQueue { std::uint64_t agent_id = 0; };
struct RecordTeam { std::uint64_t agent_id = 0; std::uint8_t team_id = 0; }; ///< 0 erases
struct ForgetAgent { std::uint64_t agent_id = 0; };           ///< drop the team record
using MatchAction = std::variant<SetModeRules, AssignTeam, AssignSpectator, AssignAutoTeam,
                                 ChooseAutoTeam, JoinQueue, LeaveQueue, RecordTeam, ForgetAgent>;

/// \brief What the match reads besides its own state: the map and the world as it is now (after
///   the step, for stepMatch; between steps, for applyMatchAction).
struct MatchContext {
    GameMap const& map;
    WorldState const& world;
};

/// \brief The result of stepMatch or applyMatchAction.
struct MatchStep {
    MatchState next;
    std::vector<WorldEdit> edits;          ///< in application order
    std::vector<MatchEventData> events;    ///< this step's announcements; always empty from
                                           ///< applyMatchAction (its go to next.pending_events)
    bool accepted = true;                  ///< AssignTeam: false = refused, nothing changed
    std::uint8_t team_id = 0;              ///< AssignAutoTeam/ChooseAutoTeam: the team chosen
};

/// \brief Advances the match by the step that produced `ctx.world` (now = ctx.world.tick).
/// \pre Called once per world step, right after it, with that step's `events`; prev was produced
///   by the previous stepMatch or a later applyMatchAction.
/// \detail In order (every read of bodies and body teams goes through the call's working roster,
///   which sees the call's own RemoveBody/SetBodyTeam edits; see the plan's Design):
///   1. events = prev.pending_events (next.pending_events cleared).
///   2. One k_kill per DeathEvent: subject victim, other killer, winner_team = teamOf(killer),
///      detail k_kill_detail_environment for a self-kill, else by cause (melee, environment,
///      collision constants; the weapon byte for projectile/explosion), value k_kill_value_midair
///      when `midair`, else 0.
///   3. Per FlagEvent: grabbed -> k_flag_taken (value = the grabber's speed in mm/s from
///      ctx.world, 0 if absent), returned -> k_flag_returned, captured -> k_flag_captured,
///      dropped/thrown with agent != 0 -> k_flag_dropped (detail 1 thrown, 0 dropped); subject
///      the agent, winner_team the flag's team. 2 and 3 run in every mode.
///   4. k_roam: phase live, phase_start_tick = now, return.
///   5. Scoring: k_kills banks every non-self kill into teamOf(killer); k_captures banks every
///      capture into the event's agent_team.
///   6. Round-based and live: every queued, not yet eliminated victim is eliminated
///      (k_elimination event).
///   7. Phase clock with phase_ticks = (now - phase_start_tick) in ticks, exactly today's
///      advanceMatchPhase: warmup (promote the ladder in round-based modes; go live when
///      phase_ticks >= warmup and the roster is non-empty and, round-based, every duelist slot
///      has a body), live (round-based: slice-wars capture, else end the round on <= 1 surviving
///      duelist or the time limit; continuous: score limit ends the match, else the time limit
///      asks overtimeVerdict, sudden death ends on the first untied score or its own clock, flag
///      held re-asks when no deciding flag is carried), intermission (after intermission_s:
///      round-based and not over -> promote, next round when every duelist has a body; else
///      back to warmup with scores zeroed, ladder rotated, slice-wars reset).
///   Edits emitted: RefillPouches at every round/match boundary today's code refills at;
///   RemoveBody for every team switch, spectate and slice-wars reset; SetBodyTeam for a first
///   assignment; ResetFlags + ClearDeployables on slice-wars resets; AddDeployable for the
///   slice-wars protector at round start. Deterministic: equal inputs give equal MatchSteps.
[[nodiscard]] MatchStep stepMatch(MatchState const& prev, WorldStepEvents const& events,
                                  MatchContext const& ctx);

/// \brief Applies one between-tick change (now = ctx.world.tick).
/// \detail Per action, exactly today's GameServer method of the same name:
///   - SetModeRules: rules replaced; phase live for k_roam, else warmup; phase_start_tick =
///     round_start_tick = now; round index, scores, eliminations, pending events, overtime
///     (incl. spent flag), match over/winner cleared; zone owners = the map's authored owners,
///     or sliceWarsZoneOwners at the initial front when k_slice_wars and sliceWarsLayoutError is
///     nullopt (then slice_wars_active); one SetMatchSessionRules edit (friendly_fire,
///     flag_return_s in ns). Teams, ladder and parity are kept.
///   - AssignTeam: refused (accepted false, next == prev, no edits) when team_id > team_count,
///     or team_id == 0 while team_count > 0. Else the team is recorded and a k_team_joined is
///     appended to pending_events; a CHANGE of an existing record emits RemoveBody, a first
///     record emits SetBodyTeam.
///   - AssignSpectator: always; team k_spectator_team, pending k_team_joined, RemoveBody.
///   - ChooseAutoTeam: 0 when team_count == 0 (parity untouched); else over teams
///     1..team_count the fewest (population + occurrences in reserved), tie -> lowest score,
///     tie -> the tied team at index parity % tied (ascending ids), parity += 1.
///     Population = bodies on the team + ladder entrants on it without a body.
///   - AssignAutoTeam: ChooseAutoTeam({}) then AssignTeam with it; team_id = the team.
///   - JoinQueue: idempotent append; in a round-based mode also AssignSpectator.
///   - LeaveQueue: removed from the ladder and the eliminations.
///   - RecordTeam: team recorded (team 0 erases the record); no event, no edit.
///   - ForgetAgent: the team record erased; no event, no edit.
/// \pre Between steps.
[[nodiscard]] MatchStep applyMatchAction(MatchState const& prev, MatchAction const& action,
                                         MatchContext const& ctx);

/// \brief The team of `agent_id` (0 when none is recorded).
[[nodiscard]] std::uint8_t teamOf(MatchState const& match, std::uint64_t agent_id);
/// \brief Whether `agent_id` is out of the current round.
[[nodiscard]] bool isEliminated(MatchState const& match, std::uint64_t agent_id);
/// \brief Whether the mode is round-based (LifeKind::k_round_based).
[[nodiscard]] bool roundBased(MatchState const& match);
/// \brief The slice-wars front, nullopt unless slice_wars_active.
[[nodiscard]] std::optional<std::uint8_t> sliceWarsFront(MatchState const& match);
/// \brief Bodies in `world` on `team_id` plus ladder entrants on it without a body.
[[nodiscard]] std::size_t teamPopulation(MatchState const& match, WorldState const& world,
                                         std::uint8_t team_id);
/// \brief Absolute ns the current phase ends at, 0 when no clock runs.
/// \detail GameServer::phaseEndsNs's contract over (match, now): warmup -> warmup_s, live ->
///   time_limit_s (flag held -> 0; sudden death -> overtime_start_tick + overtime_min minutes,
///   never before now, 0 when overtime_min <= 0), intermission -> intermission_s; a 0 duration
///   -> 0; else now + max(0, duration - phase_ticks) ticks.
[[nodiscard]] std::int64_t phaseEndsNs(MatchState const& match, TickPoint now);

}  // namespace unbound
```

```cpp
// src/unbound/server/game_server.hpp (changed members only)
/// \brief The match this server runs.
[[nodiscard]] MatchState const& match() const { return m_match; }
/// \brief The k_match_state payload: mode, phase, phaseEndsNs, scores, round index, team count,
///   ladder, zone owners, overtime; mode_changes 0 (the host sets it).
[[nodiscard]] MatchStateData matchStateData() const;
/// \brief The ladder, front first.
[[nodiscard]] std::vector<std::uint64_t> const& queue() const { return m_match.queue; }
```

## Acceptance criteria

1. `WorldState` has no `phase` member. `grep -rn 'state()\.phase\|world\.phase\|world->phase' src tools tests` finds nothing.
2. `GameServer` has none of the match members or helpers listed under Current state. It holds `MatchState m_match`, and `tick()` calls `foldStepStats` and `stepMatch`, then applies the edits, in that order and at today's position.
3. `//src/unbound/rules` contains `match`, `stats`, `overtime`, `slice_wars` and `spawn_select`. `src/unbound/server/` no longer contains the last three. `rules` depends on none of physics, server, net, sync, app, render or ui (`scripts/dependency-graph.sh --check`).
4. `game_mode.hpp` and `match_event.hpp` live in `unbound/game/`. `//unbound/state` still reaches nothing in `//src` (structural assertions 9 and 13 pass).
5. Every existing test passes. In `server/`, `net/` and `app/` tests, the only diff is `state().phase` -> `match().phase`, include paths, `setMatchOverride`'s argument, and `queue()`'s container type where a test spells it.
6. The kernel identity hash, the snapshot format, `MatchStateData`/`SimRulesData` bytes and the replay format are unchanged.
7. `GameHost::matchState` and `session.cpp`'s `matchStateFromServer` both use `GameServer::matchStateData()`, and the duplicated body is gone.
8. The new rules tests (Test contract) pass. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Tests use `//src/unbound/rules` headers, `//unbound/state` and `testing:map_fixtures`, never `GameServer` internals. Each test builds a `MatchState` through `applyMatchAction(SetModeRules{...})` with its own small `ModeRules` values (they are inputs, not tuning) and a world with hand-placed bodies.

- `applyMatchAction`:
  - SetModeRules: roam gives live, any other mode gives warmup. `phase_start_tick == round_start_tick == world.tick`. Scores, round, eliminated, overtime and match over are cleared, while teams, ladder and parity are kept. The edit is exactly one `SetMatchSessionRules` with the rules' friendly_fire and `flag_return_s` in ns. Slice wars on a valid layout (slice_valley map) gives `slice_wars_active` and owners closed except the front; on an invalid layout it is inactive and the owners are authored.
  - AssignTeam: team > team_count and team 0 with team_count > 0 are refused (`accepted` false, `next == prev`, no edits). A first assignment gives `SetBodyTeam` and no `RemoveBody`. A change gives `RemoveBody` and no `SetBodyTeam`. Re-assigning the same team gives neither. Each accepted call appends one `k_team_joined` to `pending_events` and none to `events`.
  - AssignSpectator: `RemoveBody` and a pending event with `k_spectator_team`.
  - ChooseAutoTeam: team_count 0 gives 0 with parity unchanged. A population difference wins, then score; a full tie alternates over consecutive calls (parity advances by one). `reserved` entries count as population.
  - JoinQueue is idempotent. In a round-based mode it also spectates (`RemoveBody`); in a continuous mode the team is unchanged.
  - LeaveQueue removes the agent from the ladder and the eliminations.
  - RecordTeam(0) erases the record. ForgetAgent erases it.
- `stepMatch`:
  - Pending events come first in `events`, and `next.pending_events` is empty.
  - Kill detail per cause class (self-kill, melee, environment, collision, projectile weapon) and the midair value.
  - Flag event mapping. A timed return drop with agent 0 announces nothing. `k_flag_taken`'s value equals the grabber's speed.
  - In roam, `phase_start_tick` follows `now` and nothing scores.
  - Kill scoring and capture scoring, each only under its own `ScoringKind`.
  - Elimination only for queued victims in a live round.
  - Warmup -> live exactly when phase_ticks reaches warmup with a non-empty roster (and, round-based, duelists with bodies). `round_start_tick` is then `now`, and a `RefillPouches` edit is emitted.
  - The working roster: a duelist whose slot promotion removes its body in the same call blocks the round start in that call.
  - Continuous live: the score limit ends the match (intermission, round index + 1). The time limit with a tie and `overtime_min != 0` gives sudden death (`overtime_start_tick == now`, a `k_overtime` event). Sudden death ends on the first untied score. A deciding carried flag gives flag held, which ends when it is dropped.
  - Round-based live: the first elimination of a 1v1 ends the round (`k_round_end`, the winner's team + 1, intermission). The time limit with both alive is a draw (no score). Reaching score_limit gives `k_match_end`, `match_over` and the winner.
  - Intermission: the next round once every duelist has a body; a finished match goes to warmup with the ladder rotated (winner stays front) and scores zeroed.
  - Slice wars: a capture gives round end then match end, and the edits `RemoveBody` (each duelist), `ResetFlags`, `ClearDeployables`, `RefillPouches`, in that order. A round start with a defending team gives `AddDeployable`.
  - Determinism: two calls with equal inputs give equal `MatchStep`s.
- `phaseEndsNs`: each phase with a zero duration gives 0; a running clock gives `now + remaining`, never before `now`; flag held gives 0; timed and untimed sudden death.
- `foldStepStats`: self-damage is excluded from dealt; projectile midair; an explosion midair counts only without a projectile midair for the same pair; a suicide adds a death but no kill; a capture; a credited return; a timed return credits nobody; top speed keeps the maximum; every agent gets a row.
- Smoke (`src/unbound/server/match_smoke_test.cc`, through `GameServer` as the app drives it): a duel with two humans on the ladder and small warmup/intermission. The test steps until live, kills one duelist via `killAgent`, steps through intermission, respawns the beaten duelist with `resetAgent`, and repeats until score_limit. It asserts relations: the `matchEvents()` sequence round_start, kill, elimination, round_end, ..., match_end; `teamScores()` of the winner's team equals score_limit; `match().phase` after the match is intermission then warmup; the beaten duelist is at the back of `queue()`.
- Do not test: preset values (`rulesFor` numbers), exact tick counts of presets, the order of rows in `StatsTable`, edit application inside `GameServer` beyond what the existing server tests already pin.

## Playtest steps

- P-MATCH: `./play --host` with `game_mode = duel`, `warmup_s = 5`, `intermission_s = 3`, `score_limit = 2` in the server domain, plus one joined client (`./play --connect 127.0.0.1`). Both join the ladder; after warmup the round starts with both bodies. Kill the client: round end banner, intermission, both respawn, next round. The second win ends the match and warmup follows. Correct: the same banners, clock and scoreboard as before the change. Wrong: a round starting while a duelist is still in the spawn screen, or a clock that does not count down.
- P-CTF: `game_mode = ctf`, `time_limit_s = 60`, `overtime_min = 1`, tied 0-0 at the end: sudden death shows, and a capture ends the match.

## Sequencing

Each step is one or more commits that build and pass `tools/run_tests.sh`.
1. **Leaves.** `git mv` `world/game_mode.hpp` and `world/match_event.hpp` into `unbound/game/`, rewrite includes and deps, and add the rule `world -> game`.
2. **Package.** Create `//src/unbound/rules`. `git mv` overtime, slice_wars and spawn_select with their tests, rewrite includes and deps, update the rules file (`server -> rules` and the `rules -> ...` lines).
3. **Stats.** Add `//unbound/state:stats` and `rules:stats` (move `PlayerStats`/`foldStats`, add `foldStepStats` and its tests). `GameServer::tick` calls it, and `stats()` returns `StatsTable const&`.
4. **Match module.** Add `//unbound/state:match` and `rules:match` with its tests. `GameServer` does not use it yet.
5. **Server switch.** `GameServer` holds `m_match`. Every match method becomes a facade (`applyMatchAction` + `applyEdits`); `tick()` calls `stepMatch` + `applyEdits`; the constructors and `resetWorld` issue `RecordTeam` per agent (and `resetWorld` then `SetModeRules(current)`); `removeAgent`/`setAgentUid` folds issue `ForgetAgent`. During this step `m_world.phase` is still mirrored from `m_match.phase` after every call. Add `match()` and `matchStateData()` and switch both projections. The existing tests pass unchanged. Add the smoke test.
6. **Phase out of the world.** Delete `WorldState::phase` and the mirror; update world_step, GameClient, session_feed, GameHost and the tests' `state().phase` -> `match().phase`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (no new numbers; existing ones keep their sources).
- [x] No new dependency edge violates MAP.md; no include cycle (`rules -> state, game, common, kinematics, world`; `server -> rules`; `world -> game`).
- [x] Simulation invariants in GUIDELINES.md hold (`stepWorld` loses a field it only copied; the match is stepped by tick, with no wall clock and no RNG).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

## Out of scope / follow-ups

- Session threads off `GameServer`'s facade (`session.cpp`), with the match view folded on the client from `MatchStateData`: the session follow-up named in PLAN-shell-orchestrator.
- `mode_changes` as a `MatchState` field (issue 26-09-28-21).
