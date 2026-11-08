# PLAN-shootout-2-server: the server applies shootout's rules

Status: ready (blocked by PLAN-shootout-1-rules: start only after it has landed on `main`)
Pair: low. `src/unbound/server/` (4 source files plus `BUILD.bazel`) and one function in `src/unbound/rules/match.cpp` (Addendum A); no sim, wire or threading change. Every decision is written below, and the sequencing can be followed literally.
Backlog source: none. The developer's draft and every decision (D1–D9) are in `docs/plans/PLAN-shootout-1-rules.md`, "Developer decisions"; this plan applies D3, D4, D5 and D7 on the server.
Concept sources: `guidance/unbound - gametypes.csv` row `shootout (team-duel-mode)`: "like above, only that the survivor respawns at his last hitpoints, the looser is replaced by his next-in-line team-mate". No deviation or under-playtest file touches it.

## Goal

After PLAN-shootout-1-rules the match rules decide shootout, but the server does not yet act on three of their outputs:
- the bout drain (`DrainArmor`);
- the stats-ordered line (`MatchContext::match_stats`);
- the gate that keeps waiting players bodiless (`shootoutBodyAllowed`).

The host also keeps a surviving fighter's damaged body into the next round, and the front two ladder players cannot spectate. This plan closes those gaps, so a hosted shootout plays as decided.

## Scope

In:
- `GameServer::applyEdits` applies `DrainArmor`.
- `GameServer::matchContext()` passes the current match's stats.
- New `GameServer::skipFighter`.
- `GameServer::isDuelist` is ladder-only.
- `GameServer::resetAgent` gets a silent shootout gate.
- `GameHost`, in shootout:
  - every `k_up_next` gives the fighter a fresh body that replaces any body it has;
  - when it cannot, it calls `skipFighter`;
  - `respawnForLive` does not run.
- Doxygen of every touched declaration and the `GameHost` class doc bullets, described as they now behave.
- Addendum A, the rules: an accepted `SkipFighter` also emits `RemoveBody{agent_id}`. This is plan 1's amended sketch, which the merged rules lack (series log D1).
- Addendum B, the server: a joiner's *first* spawn (`GameServer::addAgent`, which has no gates) in a shootout live phase or intermission is taken back out of the world at once, through new `GameServer::withdrawWaitingBody`. The joiner keeps its new id, team and ladder place and waits for its turn.

Out:
- The client (spectator view while waiting, spawn-screen edits, `wantsPromotionSpawn`, `isLocalDuelist`): PLAN-shootout-3-client.
- Local play (`session/local_session.cpp` drives a `GameServer` without `GameHost`): it stays without fighter spawns (D8).
- Bots in lines (D7), more than 2 teams.
- Any change in `src/unbound/rules/` other than Addendum A.

## Current state

Every item below is as of `main` before PLAN-shootout-1-rules. That plan adds `DrainArmor`, `SkipFighter`, `MatchContext::match_stats`, `ladderRounds` and `rules/shootout.hpp` (`shootoutBodyAllowed`, `shootoutFighter`) with the contracts in its API sketch.

`GameServer`:
- `src/unbound/server/game_server.cpp:125` `applyEdits`: `std::visit` with an `if constexpr` chain over `WorldEdit` and no `else`, so `DrainArmor` is skipped today.
- `game_server.hpp:837` `matchContext()` returns `MatchContext{m_map, m_world}`.
- `m_match_stats.match.base` (`StatsTable`) is the current match's `PlayerStats` table. It is folded in live only (`game_server.cpp:838`) and reset at warmup → live after `stepMatch` (`game_server.cpp:910`).
- `game_server.cpp:297` `isDuelist`: `if (!roundBased(m_match)) return false;`, then the first `team_count` queue entries. So in shootout it is true for the front two ladder entrants, whose spectate then goes to `requestForfeit`, which shootout refuses.
- `game_server.cpp:518` `resetAgent` gates, in order: spectator (`teamOf == k_spectator_team`), eliminated (`isEliminated`), `spawnRefusalFor`. Each gate is a silent no-op.
- `game_server.cpp:655` `killAgent` sets armor to 0 between ticks, and the next `stepWorld` emits the ordinary `DeathEvent` (killer == victim). `DrainArmor` relies on the same path.

`GameHost`:
- `src/unbound/server/game_host.cpp:1342–1354`: after `m_server.tick`, every `k_up_next` in the tick's match events calls `spawnPromoted(subject)`. When the tick moved warmup → live, `respawnForLive()` runs.
- `game_host.cpp:169` `spawnPromoted`:
  - returns at once when the agent already has a body;
  - takes the last request (`m_local_last_spawn_request` for the ego, `joiner->last_spawn_request` for a joiner) and returns without one;
  - places with `selectSpawn(map, teamOf, zoneOwners, request x/y, reservationsExcept(id), m_reservation_mm, plane)` and records the spawn marker;
  - when `spawnRefusalFor` refuses, sends the refusal line privately and returns;
  - otherwise calls `resetAgent(id, m_spawn_factory(loadout, x, y))` (the factory's timed spawn hold; the recorded request never asks for `hold_until_release`, `game_host.hpp:218`) and sends a joiner a `k_welcome`.
- `game_host.cpp:221` `respawnForLive` gives every agent with a body a fresh one.
- `game_host.cpp:723` `requestLocalSpectate` and the joiner `k_team_request{k_spectate}` path (`game_host.cpp:1019`) go to `requestForfeit` while `isDuelist` holds.
- `session/local_session.cpp:430` reads `isDuelist` the same way.

Landed state the addenda change (read on `main` after plan 1):
- `src/unbound/rules/match.cpp:330` `MatchCall::skipFighter` only appends to `eliminated` and queues the `k_elimination`; it emits no edit. Its doc is in `match.hpp` above `struct SkipFighter`. A repeated skip, or a skip of a fighter a death already eliminated, is accepted with no change.
- `game_server.cpp:210` `addAgent` pushes the body with no gate. `game_host.cpp:917` calls it for a joiner's first non-`reserve_only` spawn request, after the `spawnRefusalFor` check. Then come `assignTeam(pending_team)` and `joinQueue` (`game_host.cpp:924–932`), and a Welcome. So without Addendum B, a joiner whose first spawn comes in shootout live gets a body that is not a fighter. The rules never eliminate it (only fighters are eliminated), and the next round start's `RemoveBody` is the first thing that removes it.

Tests: `src/unbound/server/game_server_test.cc`, `game_host_test.cc` (joiners over a real channel) and `match_smoke_test.cc` exist. No server test names `k_shootout` except the mode list in `chat_commands_test.cc:398`.

Blast radius counts were measured on `main` before plan 1.

## Design

Modules: `src/unbound/server/`, plus Addendum A's one function and doc in `src/unbound/rules/match.cpp|hpp`. `rules:match` has 78 rdeps, and its header change is doc-only.
- Files: `game_server.hpp`, `game_server.cpp`, `game_host.hpp`, `game_host.cpp`, and `src/unbound/server/BUILD.bazel`.
- The only BUILD change: `:game_server` gains the direct dep `//src/unbound/rules:shootout`, for `shootoutBodyAllowed`. No new package edge (`server -> rules` is allowed).

No new threads, config keys, bindings, wire messages or snapshot fields. Armor already rides snapshots, so a drained fighter's armor reaches every client through the ordinary state. A predicting client's own armor is corrected at snapshot rate while it drains, like any server-side armor change.

Numbers: none new. The drain amounts come from `shootoutDrainStep` (plan 1, D5).

Behaviour:
1. **`DrainArmor`** (in `applyEdits`): for the body of `agent_id`, `armor = max(0, armor - e.armor)`; no body is a no-op. Shield, energy and `last_damage` are untouched. A body left at 0 dies on the next tick through `stepWorld`'s ordinary path, exactly as after `killAgent`.
2. **Stats to the rules:** `matchContext()` returns `MatchContext{m_map, m_world, &m_match_stats.match.base}`.
3. **`skipFighter(id)`:** `actOnMatch(SkipFighter{id}).accepted`.
4. **`isDuelist`:** `if (!ladderRounds(m_match)) return false;`, with the rest unchanged. In shootout every spectate request then goes to `assignSpectator`, which (plan 1) takes the agent out of the round's line.
5. **`resetAgent` gate:** after the elimination gate and before `spawnRefusalFor`, `if (!shootoutBodyAllowed(m_match, agent_id)) return;`, silent like the other gates. Effects:
   - in shootout live and intermission, only the two fighters can be given a body;
   - a waiting player's own spawn request is recorded by `GameHost` as its last request, but builds nothing;
   - in warmup every player spawns as today;
   - in every other mode nothing changes.
6. **`GameHost` fighter spawn:**
   - `spawnPromoted` becomes `bool spawnPromoted(std::uint64_t agent_id, bool replace_body)`.
   - With `replace_body` false it keeps today's early return for an agent that has a body.
   - With true it builds the fresh body whether or not one exists.
   - It returns true exactly when it called `resetAgent` and `agent_id` has a body in `m_server.state()` afterwards, i.e. a body was built. The early return, no request, an unknown id and a refusal all return false.
   - So a fighter that still holds an old body (the ego's warmup body) but has no request is skipped. Plan 1's `SkipFighter` removes that body, so no stray body stays in live.
   - In the `k_up_next` loop:
     - in shootout (`m_server.modeRules().kind == ModeKind::k_shootout`), call `spawnPromoted(subject, true)`; when that returns false, call `m_server.skipFighter(subject)`, so the next tick moves that team's line on;
     - otherwise call `spawnPromoted(subject, false)` as today, with the result ignored.
   - So in shootout:
     - every fighter, at a round start and as a mid-round replacement, stands in a fresh body (full armor, shield and energy, and a full pouch, since round starts erase pouch records) at `selectSpawn` of its last requested spot, with the request's loadout, in the factory's timed spawn hold;
     - the survivor of a bout gets no `k_up_next` and stays untouched (D3);
     - a round's survivor who opens the next round as a fighter starts it fresh.
8. **Addendum A** (`rules/match.cpp`, `MatchCall::skipFighter`): on the path that appends to `eliminated`, also call the existing `removeBody(agent_id)` helper, which emits `RemoveBody` and updates the working roster. The accepted no-change path (already eliminated) emits nothing. Update the `SkipFighter` doc in `match.hpp` to match.
9. **Addendum B** (`GameHost` first spawn): in the `k_spawn_request` first-spawn branch, after `joinQueue(*joiner->agent_id)`, call `m_server.withdrawWaitingBody(*joiner->agent_id)`. The Welcome after it goes out as today. With a body withdrawn, it carries the joiner's id and no body for it.
10. **`respawnForLive`** runs on the warmup → live tick only when the mode is not shootout. In shootout the round start's `RemoveBody` edits and the fighters' `k_up_next` already decide every body.

### Public API sketch

`src/unbound/server/game_server.hpp`:

```cpp
/// \brief Applies the match action SkipFighter{agent_id} (rules/match.hpp): the host could not
///   give shootout fighter `agent_id` a body. Returns whether it was accepted (k_shootout, live,
///   `agent_id` a current fighter); then `agent_id` is out of the round and the next tick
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

/// \brief Whether `agent_id` is one of the first team_count ladder entries of a ladder mode
///   (ladderRounds: duel, slice wars), i.e. a current duelist; false in every other mode,
///   shootout included.
[[nodiscard]] bool isDuelist(std::uint64_t agent_id) const;
```

`resetAgent`'s `\detail` adds, after "Likewise a no-op while that id is eliminated…":

> Likewise a no-op while `shootoutBodyAllowed(match(), agent_id)` is false (rules/shootout.hpp): in a shootout's live phase and intermission, only the two current fighters get a body.

The sentence "A third silent gate after the spectator and elimination gates" becomes "A fourth silent gate after the spectator, elimination and shootout gates".

`applyEdits`' doc adds:

> DrainArmor -> the body's armor lowered by its amount, floored at 0 (no body: nothing); a body at 0 dies in the next tick's ordinary death path.

`matchContext()`'s doc:

> The rules' context over this server's map, world and the current match's stats table (`m_match_stats.match.base`).

`src/unbound/server/game_host.hpp`, the private declaration and comment:

```cpp
// Gives `agent_id` (the ego or a joiner) a body from its last spawn request: selectSpawn of the
// request's spot, the spawn factory's body for the request's loadout (its timed hold, never
// hold_until_release), the spawn marker updated, a joiner sent one plain k_welcome. With
// `replace_body` false an agent that already has a body is left alone; with true its body is
// replaced. No request on record, an id that is neither the ego nor a joiner, or a
// spawnRefusalFor refusal (the marker still recorded, spawnRefusalLine sent privately) builds
// nothing. Returns whether this call built a body (resetAgent called and the agent has a body in
// state() afterwards); false for the replace_body=false early return and every case above.
bool spawnPromoted(std::uint64_t agent_id, bool replace_body);
```

`tick()`'s `\detail` gains:

> Fighter spawn: in k_shootout, every k_up_next of the tick's match events calls spawnPromoted(subject, true); when it returns false, GameServer::skipFighter(subject). In every other mode k_up_next calls spawnPromoted(subject, false).

The go-live respawn paragraph begins "In every mode but k_shootout, on the tick whose server step moves…".

The class doc bullets change:
- "Ladder entry" ends "In a ladder mode (duel, slice wars) joinQueue lands every new entrant in spectators until a warmup promotes it."
- "Spectate as forfeit" names `isDuelist`'s ladder-only rule.
- A new bullet, "Shootout fighters", states rule 6 above.

### Blast radius

| Header | Target | rdeps (measured on `main` before plan 1) |
|---|---|---|
| `src/unbound/server/game_server.hpp` | `//src/unbound/server:game_server` | 70 |
| `src/unbound/server/game_host.hpp` | `//src/unbound/server:game_host` | 37 |

- The `game_host.hpp` change is a private member signature plus docs. `game_server.hpp` gains one public member and docs.
- No header the whole tree includes changes.
- Expected size: 7 files (4 server sources, server `BUILD.bazel`, `rules/match.cpp|hpp`), 2 modules, about 40–60 coder turns.

### Derived data

None: no hold tables, maps, kernel hash (no physics change), snapshot or wire version, or relation tests.

## Acceptance criteria

1. After an `applyEdits` with `DrainArmor{id, a}`, the body's armor is `max(0, before - a)`, its shield is unchanged, and an agent without a body is unaffected. A body drained to 0 produces a `DeathEvent` with killer == victim on the next `tick()`.
2. `matchContext()` carries `&m_match_stats.match.base`. Through a `GameServer`-level shootout, the second round's first fighter of a team is the member with the lower k/d over the match.
3. `skipFighter` returns the `SkipFighter` verdict: true for a current shootout fighter in live, false otherwise.
4. `isDuelist` is false for every agent in shootout and unchanged in duel.
5. `resetAgent` in shootout live or intermission builds no body for a non-fighter and builds one for a fighter. In shootout warmup, and in every other mode, it behaves as before.
6. A `GameHost` shootout:
   - at go-live, and at every later round start, leaves exactly the two fighters with bodies, each in a timed spawn hold (`spawn_hold_remaining_ns > 0`, `hold_until_release` false) at full suit armor;
   - a fighter's death brings the next teammate in a fresh held body, while the killer's state (armor, position) is unchanged by it;
   - a round's surviving fighter that opens the next round starts it at full armor;
   - a fighter with no spawn request on record is skipped, and any old body it holds leaves the world: its `k_elimination` with other 0 follows, then the next teammate's `k_up_next` or the round end.
7. In shootout, the warmup → live tick does not call `respawnForLive`: no agent other than the two fighters has a body after it.
7a. An accepted `SkipFighter` that eliminates its agent carries exactly one `RemoveBody{agent}` edit; a repeated one carries none (`match_test.cc`).
7b. A joiner whose first spawn request arrives in shootout live or intermission gets an id, its team and a ladder place, and no body in `state()` after the request is handled. In warmup, and in every other mode, a first spawn still gets a body.
8. Every existing `//src/unbound/server/...` test passes unchanged.
9. `tools/run_tests.sh`, `scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `scripts/check_docs_refs.py --check` pass.

## Test contract

Tests come from the headers and this sketch.
- Do not pin which member the draw puts first: read `shootoutFighter(host.match(), t)`.
- Do not pin exact spawn-hold lengths or drain amounts: compare with `shootoutDrainStep`, and with `suit::describe(suit).armor` for full armor.
- Do not test private `spawnPromoted` directly.

`GameServer` (`game_server_test.cc` style). Setup: `GameServer` on a fixture map, `setModeRules(rulesFor(k_shootout))`, humans entered with `joinQueue` + `assignTeam` and bodies via `resetAgent` in warmup.

`applyEdits(DrainArmor)` is private, so it is reached through `tick()`:
- With an override `time_limit_s` 1 and both fighters bodied, tick past the bout clock: each fighter's armor drops by the summed `shootoutDrainStep` amounts, and shield is unchanged.
- A fighter with 1 armor left dies on a following tick with a `DeathEvent` (killer == victim).

`resetAgent`:
- Non-fighter in live: no body. Fighter in live: a body. Non-fighter in intermission: no body.
- Warmup: a body.
- Duel live: the old behaviour (an eliminated duelist gets none, a non-eliminated one does).

`isDuelist`: false for the front two ladder entrants in shootout; true for them in duel.

`withdrawWaitingBody`:
- In shootout live, a non-fighter with a body: true, no body afterwards, and `teamOf` and the queue place unchanged.
- A fighter: false and the body kept.
- An agent without a body: false.
- Shootout warmup, and duel live: false and the body kept.

Addendum A (`match_test.cc`): an accepted `SkipFighter` of a bodied fighter has edits exactly `{RemoveBody{fighter}}`. A second `SkipFighter` of the same agent is accepted with no edits.

`GameHost` first spawn (Addendum B): a new joiner that picks team 1 and sends its first spawn request while the match is live in shootout gets a `k_welcome` with its new id. `host.state()` holds no body for that id, `teamOf` is 1, and the id is in `queue()`. The same request in warmup gives a body.

`skipFighter`: true for a current fighter in live; false for a non-fighter, in warmup, and in duel.

Stats order: in round 1, team 2's fighter (read it with `shootoutFighter`) kills both team 1 fighters, so its match k/d is above 0. Its teammate never fights, so its k/d is 0. After the intermission, team 2's fighter is that teammate (worst k/d first).

`GameHost` (`game_host_test.cc` style, real channel). Ego on team 1, joiner A on team 1, joiner B on team 2; each sends a spawn request in warmup, then everyone readies.
- Smoke scenario, ticked through the countdown:
  1. Exactly two bodies exist: `shootoutFighter(match, 1)` and `shootoutFighter(match, 2)`. Each is held with `hold_until_release` false and at full armor.
  2. Kill team 1's fighter (`killLocal` for the ego, or a killing edit): the other team 1 member gets a body in a timed hold. B keeps its armor and position from before the kill. A joiner whose agent got a body received a `k_welcome`.
  3. Kill that fighter too: `k_round_end` with winner_team 2.
  4. Tick through `intermission_s`: B is again a fighter at full armor (if it was damaged, it is healed by the fresh body).
- Skip: a joiner always has a request once it has an id (it enters the ladder on its first non-reserve_only request), so only the ego can be a member without one. Use a host whose initial world holds the ego's body and which never calls `respawnLocal`; put the ego on team 1 with `requestLocalTeam` next to joiner A, and B on team 2. Whenever the ego becomes team 1's fighter (at go-live or after A's death, depending on the draw):
  - the next tick carries `k_elimination` (ego, other 0) and then either A's `k_up_next` or the round end;
  - the ego has no body in `state()` from the tick after the skip, its warmup body removed by `SkipFighter`'s edit.
- Spectate in shootout: a joiner's `k_team_request{k_spectate}` while it is among the front two ladder entrants gives `teamOf == k_spectator_team` (not a forfeit refusal line).

Must not be tested: drain per-tick literals, the spawn factory's hold length, the order of the draw.

## Playtest steps

`P-MOD-61` (next free after plan 1's P-MOD-60). Shootout on a hosted game.
- Setup: `./play --host` on map `drop`, server config `game_mode = shootout`, `time_limit_s = 10`, `intermission_s = 5`. Three joiners with `./play --connect <host ip>`. Two per team, each picks a loadout and a spot in warmup. Everyone types `/ready`.
- Drain: both fighters hide, out of sight of each other.
  - Correct: the bout clock counts 10 s down. Then both fighters' armor bars fall steadily while their shield stays; a heavy and a light both fall from full to empty in about 50 s. The first to empty dies, its teammate appears in a spawn orb at its own spot, the clock restarts, and the survivor's armor stays where the drain left it.
  - Wrong: no drain; shield draining; the survivor healed or moved when the replacement appears; the drain continuing into the new bout.
- Intermission: kill the last fighter of one team.
  - Correct: during the 5 s intermission no dead player gets a body. At the next ROUND banner, exactly one fighter per team stands in a spawn orb at full health. That includes the last round's survivor, if it opens again.
  - Wrong: bodies appearing in the intermission; the survivor starting the round damaged.
- Spectate: one of the two players who joined first presses the spectate button during warmup.
  - Correct: moved to spectators.
  - Wrong: "forfeit refused".

## Sequencing

Each step builds and leaves `tools/run_tests.sh` green on its own.

0. **Addendum A** (`src/unbound/rules/match.cpp`, `match.hpp` doc): the `RemoveBody` on an accepted, eliminating `SkipFighter`.
1. **`GameServer`.** Also `withdrawWaitingBody`.
   - `game_server.hpp`/`.cpp`: the `DrainArmor` branch in `applyEdits`, `matchContext()` with the stats pointer, `skipFighter`, `isDuelist` via `ladderRounds`, and the `resetAgent` shootout gate.
   - `BUILD.bazel`: `:game_server` gains `//src/unbound/rules:shootout`.
   - Doxygen as sketched.
   - No `GameHost` change yet; the host still uses `respawnForLive` and the non-replacing promotion.
2. **`GameHost`.**
   - `game_host.hpp`/`.cpp`: the first-spawn `withdrawWaitingBody` call (Addendum B); `spawnPromoted(agent_id, replace_body)` returning whether it built a body; the `k_up_next` dispatch with `skipFighter` in shootout; `respawnForLive` skipped in shootout.
   - Class and `tick()` Doxygen as sketched.

This plan can run in parallel with any plan that does not touch `src/unbound/server/`. It cannot start before PLAN-shootout-1-rules has landed.

## Out of scope / follow-ups

- PLAN-shootout-3-client (session, shell, ui), decisions in PLAN-shootout-1-rules "Out of scope / follow-ups":
  - waiting players get the spectator follow view of their team's fighter;
  - M opens the spawn screen to change loadout and spot, recorded through the ordinary spawn request (the gate above keeps it bodiless);
  - `ui::wantsPromotionSpawn` asks in shootout only in warmup;
  - `ui::isLocalDuelist` is ladder-only;
  - the client mirrors `shootoutBodyAllowed` through one shared predicate in `//unbound/game`;
  - the "next up" line on the wire is a developer decision to take then.
- Until shootout-3 lands, a waiting player's client may re-send its spawn request about once per second during the intermission (`ui::DuelSpawnIntent` retries while bodiless outside live). Each one is silently refused and answered with a Welcome. It is harmless, but listed so the reviewer does not flag it.
- Local-play shootout (D8); bots in lines (D7).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] No new numbers; the drain comes from plan 1's `shootoutDrainStep`.
- [x] "Current state" claims cited from code read for this plan (file:line).
- [x] No geometry premise; derived data: none.
- [x] P-MOD-61 is free (P-MOD-60 is plan 1's); no scene shots; no "with tests" in coder steps.
- [x] No new package edge (`server -> rules` allowed); no cycle.
- [x] Blast radius filled in; 5 files, 1 module.
- [x] Simulation invariants hold: `stepWorld` untouched; drain applied between ticks as world edits, like `killAgent`.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
