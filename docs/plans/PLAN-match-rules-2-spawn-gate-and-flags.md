# PLAN-match-rules-2-spawn-gate-and-flags: no body past a team's last life, no body before a team pick, no flag carried through go-live

Status: ready (starts after PLAN-match-rules-1-scores-and-local-respawn merges; both edit `server/game_server.*` and `rules/match.*`)
Pair: normal (one rule in the pure spawn gate, one in the go-live edits, the `ResetFlags` application, and the joiner's first-spawn path in `GameHost`; no wire, no `stepWorld`, no threading change)
Backlog source: docs/backlog/fix-match-rules-and-lives.md, verbatim goal: "A match ends when the mode says so, and lives and suit caps hold for everyone, in local play too." Part 2 of 2; part 1 is `PLAN-match-rules-1-scores-and-local-respawn.md`.
Developer decisions (planning session), answering the draft's "Decide first":
- "Refuse first spawns too": during live, a team at 0 lives gives no new body to anyone, first spawn included. Switching onto a team that still has lives stays allowed: lives belong to the team, and the switcher spends that team's lives. No uid binding.
- "Let nobody get a body until a team is selected", the host included. A joiner's first SpawnRequest without a team pick gets no body and no id in every mode with teams (`team_count > 0`: tdm, ctf, duel, slice wars). The server assigns no team for it.
- In roam and arena ("Team modes only"), team 0 (MERC) is the only team, so a pick-less joiner lands there as before. The client sends that pick anyway, and refusing there would rewrite dozens of roam tests and `tests/stress/stress_client.cpp`.
- The host rule is written down, not moved ("Write it down at the session"). Both binaries already start the listen host bodiless: `session.cpp` calls `host.spectateLocal()` right after constructing the `GameHost`, and local play calls `server.assignSpectator(k_ego_agent_id)`. `respawnLocal` builds nothing until `requestLocalTeam` succeeds. `GameHost`'s Doxygen states this and a test pins the sequence.
- The constructor's pre-composed ego body stays as test scaffolding. Moving the bodiless start into the constructor would rewrite most of the 56 `GameHost` fixtures in `game_host_test.cc`, plus `session_test` and the app smoke tests.
- The tutorial's `setAgentWeapons` stays ungated: the tutorial runs roam, whose caps are all 3.
Planner decisions (engineering, recorded here):
- Going live from warmup resets the flags in every mode, round-based included. `stepMatch`'s Doxygen already says so ("a round-based mode thereby resets them when the match's first round starts from warmup"), but the code skips round-based modes.
- Applying `ResetFlags` also frees every flag carrier's arm. The server does that itself rather than exporting `physics/flag_step.cpp`'s file-local `releaseFlagArm`: that would pull `//src/unbound/physics:sim` (179 dependents) or `//unbound/kinematics` (211) into this plan.
Concept sources: `guidance/unbound - gametypes.csv` rows ",tdm,""each team as n lifes + every player has 2 spare ones (after team lifes are used up); there is a flag, who holds it scores double""" and ",ctf,general,core mechanics as usual. overtime when current play might still change result …". No `guidance/deviation-*.md` or `under-playtest-*.md` touches them. The tdm row's spare lives are not in the game and not in this plan.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A player whose team is out of lives cannot get back in by reconnecting. In a mode with teams nobody, host or joiner, gets a body before picking a team, so no body skips the suit caps on an unchosen team 0. The host starts bodiless in every mode. A flag held when the match goes live goes home and leaves the carrier's hand. Today the carrier keeps the flag item with no flag: it cannot grab a flag, and it carries the flag's drag until it throws or dies. That flag also earns no carrier credit in the match stats. These are the last rule holes in lives, caps and flags before v0's team modes are playtested in earnest.

## Scope

- In:
  - `spawnRefusal`'s `k_no_lives` also refuses a requester without an id.
  - `GameHost` refuses a joiner's first spawn without a team pick (no body, no id, the private line `k_pick_team_first_line`) in every mode with `team_count > 0`.
  - `GameHost`'s Doxygen states the host's bodiless start, and a test pins the session's sequence (`spectateLocal`, then `respawnLocal` builds nothing until `requestLocalTeam`).
  - `stepMatch` going live from warmup emits `ResetFlags` in every mode.
  - `GameServer` applying `ResetFlags` frees each flag carrier's arm.
  - The match-stats nits: the `countsForAccuracy` wording and the `clearStatsMemoryWindows` rename.
  - `resetAgent`'s life-for-stats sentence.
  - Closes issues 26-10-29-02, 26-10-29-03, 26-10-28-13, 26-10-28-14, 26-10-29-08.
- Out:
  - The tdm row's per-player spare lives and double-scoring flag.
  - Refusing team switches in live.
  - Binding lives or caps to a uid.
  - Moving the bodiless start into the `GameHost` constructor.
  - Gating `setAgentWeapons`.
  - Assigning a team on the joiner's behalf (no auto-join on spawn).
  - Moving `releaseFlagArm` into a shared leaf (follow-up).
  - Any client funnel change: `ui/join_flow.hpp`'s `teamOutOfLives` already ignores whether the spawn is a first spawn.
  - Bots respawning (filed by part 1).

## Current state

- `src/unbound/rules/spawn_gate.hpp`/`.cpp` (`//src/unbound/rules:spawn_gate`):
  - `spawnRefusal(match, world, agent_id, team_id, suit)`. Its `k_no_lives` rule requires "`agent_id` is set and has no body in `world` (… an empty `agent_id` never matches this rule)". In code: `noLivesRefusal` returns nullopt on `!agent_id.has_value()`.
  - `k_suit_full` only judges played teams (team 0 in a team mode is never capped).
- `src/unbound/server/game_host.cpp`, `case MessageType::k_spawn_request`:
  - `team = joiner->agent_id ? teamOf(id) : joiner->pending_team.value_or(0)`. Then `selectSpawn`, then `spawnRefusalFor(joiner->agent_id, team, suit)`, which passes nullopt for a first spawn.
  - Then `addAgent` (link `// ISSUE 26-10-29-02`), `assignTeam(pending_team)` if any, and `joinQueue`.
  - A joiner without `pending_team` lands on team 0. In duel, `joinQueue` spectates it in the same call. In tdm/ctf it keeps a team-0 body in any suit.
- `k_team_request` with `k_spectate` for an id-less joiner resets `pending_team`. A team or auto pick sets it (auto via `chooseAutoTeam`).
- The client funnel (`ui/join_flow.hpp` `joinStage`, `canRequestSpawn`) never asks for a spawn before a team is picked. In a teamless mode `teamPlayable` makes team 0 the one pick and `shell/funnel.cpp` sends `TeamRequest{…, team 0}`. A well-behaved joiner therefore always has `pending_team` set when it spawns; only a stale or hostile client reaches the team-0 path.
- The constructor link `// ISSUE 26-10-29-03` sits at the ego's `joinQueue`. The class Doxygen bullet "Spawn refusal" in `game_host.hpp` documents the id-less case as "(nullopt, pending funnel team or 0, loadout suit)".
- `src/unbound/rules/match.cpp` `MatchCall::goLive`: `team_scores = startingScores(rules); if (!roundBasedNow()) m_out.edits.emplace_back(ResetFlags{}); beginRound();`. `beginRound` appends `RefillPouches`.
- Every `ResetFlags` the match emits is followed by `RefillPouches` in the same edit list: go-live via `beginRound`, `sliceWarsRoundEndReset`, and the slice-wars intermission -> warmup branch.
- `rules/match.hpp` `struct ResetFlags` Doxygen: "World edit: flags back to the map's own stands (initialFlags)."
- `src/unbound/server/game_server.cpp` `applyEdits`, `ResetFlags` branch: `m_world.flags = initialFlags(m_map);` and nothing else. A carrier holds `ArmItem::k_flag` in `live.arm.item`, and `physics/flag_step.cpp` (anonymous namespace) `releaseFlagArm` is the inverse of a grab:

  ```cpp
  agent.live.arm.item = armItemForWeapon(agent.spawn.arm_weapon);
  agent.live.arm.items_ready = 0;
  agent.live.arm.refill_remaining_ns = 0 * ns;
  ```

  - With the flag reset but the arm still `k_flag`, `resolveFlagTouches` finds no held flag (no capture, no release).
  - `armCanHandleFlag(k_flag)` is false, so the agent can grab nothing.
  - `physics_world.cpp` applies the flag carry load while `prev.live.arm.item == ArmItem::k_flag`.
  - Only a throw, an overcharge drop or death clears it.
- `refillPouchesForNewRound` (`RefillPouches`) refills "every live non-flag arm pouch".
- `src/unbound/rules/match_stats.hpp`:
  - `countsForAccuracy` Doxygen lists "ground mines" under "projectile k_none", though their rows have projectile `k_mine`.
  - `clearStatsMemoryWindows(StatsMemory&)` also empties `lives` (and the grab ticks). Its callers are `match_stats.cpp`, `game_server.cpp` and `match_stats_test.cc`, and `game_server.hpp` names it in Doxygen.
  - Links: `\todo ISSUE 26-10-28-14` there, `// ISSUE 26-10-28-13` in `match_stats.cpp`.
- `src/unbound/server/game_server.hpp` `resetAgent` has `\todo ISSUE 26-10-29-08`. The fold ends a life only when the agent is absent from a step's `after`.
- PLAYTEST: P-MOD-33 (ctf warmup flag), P-MOD-34 (duel medium only, notes 26-10-29-03), P-MOD-31 (tdm lives).

## Design

- Modules: `rules` (`spawn_gate`, `match`, `match_stats`) and `server` (`game_server`, `game_host`). No new target, no new dependency edge. `game_server` already reaches `unbound/game/loadout.hpp` for `armItemForWeapon` through its deps. If `unused_deps`/layering says otherwise, add `//unbound/game:loadout` to `:game_server`; it is an allowed edge.
- Sim invariants: `stepWorld` is untouched (the kernel hash stays). `stepMatch` and `spawnRefusal` stay pure. The carrier release runs between ticks in `applyEdits`.
- No wire, config, binding, map or replay change. `k_team_assigned` is an existing message.
- Numbers: none.

### Public API sketch

`src/unbound/rules/spawn_gate.hpp`, `spawnRefusal` Doxygen, first rule becomes:

```cpp
///   - k_no_lives (team_id = `team_id`) when all hold: match.rules.scoring ==
///     ScoringKind::k_lives, match.phase == MatchPhase::k_live, team_id in [1,
///     match.rules.team_count], match.team_scores[team_id] == 0, and the requester has no body
///     in `world`: `agent_id` empty (a first spawn, which has no body by definition) or set
///     without a body. A living agent's re-spawn in place is never refused for lives.
```

`src/unbound/rules/match.hpp`:

```cpp
/// \brief World edit: flags back to the map's own stands (initialFlags), and every agent whose
///   arm item is ArmItem::k_flag lets go of it: arm item = armItemForWeapon(its arm weapon),
///   items_ready 0, refill_remaining_ns 0 (what a capture or drop does to the carrier). The
///   match always follows it with RefillPouches in the same edit list.
struct ResetFlags { … };
```

`stepMatch` Doxygen, the go-live sentence becomes:

```cpp
///        … Going live sets countdown_left = 0, first resets team_scores to
///        startingScores(rules), then emits ResetFlags (every mode, continuous and round-based)
///        before the round start's edits.
```

`src/unbound/rules/match_stats.hpp`:

```cpp
/// \brief Whether `weapon`'s fired or thrown rounds count for accuracy: the weapon puts a round
///   into the world that can damage an agent on contact or by its own blast. Read from the weapon
///   table: false for a melee-category weapon, for a weapon whose projectile is k_none (melee,
///   placed turrets), k_grapple_hook, k_flag (the flag throw), k_mine (ground mines: a mine's
///   blast carries no round id) or k_shockwave (the boom blaster), and for a payload of
///   k_rubber, k_deployable_protector or k_deployable_marker; true for every other weapon (…
///   unchanged list). k_protector (turret rounds) is false. Pure.
[[nodiscard]] bool countsForAccuracy(weapon::WeaponType weapon);

/// \brief Empties the life records (`lives`: damagers, spotters, carried flag), every damage
///   window and the grab ticks (`last_grab_by_team`, `last_grab_of_team`); rounds and flag runs
///   are kept. GameServer calls it whenever a live phase begins, so nothing done or suffered
///   outside a folded phase credits anyone later.
void clearStatsLivesAndWindows(StatsMemory& memory);
```

(`clearStatsMemoryWindows` is renamed; no alias is kept.)

`src/unbound/server/game_server.hpp`, `resetAgent` Doxygen gains one sentence (the `\todo` goes):

```cpp
///   An in-place reset of an agent that has a body continues its life for the match-stats fold
///   (its LifeRecord: damagers, spotters, carried flag), because the fold ends a life only when
///   the agent is absent from a step's `after`; a reset that gives a dead agent a body starts a
///   new life.
```

The private `applyEdits` Doxygen: "ResetFlags -> `initialFlags(m_map)` and every flag-arm agent released (ResetFlags' contract)". Rename the mention in the match-stats tracker Doxygen ("are cleared (clearStatsLivesAndWindows)").

`src/unbound/server/game_host.hpp`, a new constant beside `k_forfeit_refused_line`:

```cpp
/// \brief The private line a joiner's spawn request answers with while the joiner has picked no
///   team yet.
inline constexpr std::string_view k_pick_team_first_line = "pick a team first";
```

Class Doxygen: a new "No body before a team" bullet before "Spawn refusal", and the "Spawn refusal" and "Ladder entry" wording:

```cpp
///   - No body before a team: in a mode with teams, nobody gets a body before a team is picked.
///     A SpawnRequest from a joiner without an id and without a pending funnel team (no
///     k_team_request yet, or a k_spectate one last) while modeRules().team_count > 0 (in a
///     teamless mode such a joiner lands on team 0, the only team, as before): its
///     last_spawn_request is recorded
///     as for any request; then nothing else happens for a reserve_only request; any other gets
///     k_pick_team_first_line as one private server line on its reliable stream and a Welcome
///     with k_unspawned_agent_id. No spawn marker, no id, no ladder entry, no team assigned on
///     its behalf. The listen host's ego starts bodiless too: the session calls spectateLocal
///     right after construction, and respawnLocal (resetAgent's spectator gate) builds no body
///     until requestLocalTeam succeeds. A world pre-composed with an ego body keeps it (test
///     scaffolding; neither binary does that without spectateLocal).
///   - Spawn refusal: … (nullopt, its pending funnel team, loadout suit) for a joiner without
///     one. A refusal (a k_lives team at 0 lives in live with no body, a first spawn included; or
///     the suit over the team's cap) gives no body and mints no id: …
```

Implementation note (not API): in `k_spawn_request`, the no-team check runs right after `joiner->last_spawn_request = request;` and before `selectSpawn`. It applies when `!joiner->agent_id && !joiner->pending_team && m_server.modeRules().team_count > 0`, ends the case with `break`, and changes nothing else in the handler.

### Blast radius

| Header | Target | rdeps | Change |
|---|---|---|---|
| `rules/spawn_gate.hpp` | `//src/unbound/rules:spawn_gate` | 69 | Doxygen |
| `rules/match.hpp` | `//src/unbound/rules:match` | 73 | Doxygen |
| `rules/match_stats.hpp` | `//src/unbound/rules:match_stats` | 69 | rename |
| `server/game_server.hpp` | `//src/unbound/server:game_server` | 67 | Doxygen |
| `server/game_host.hpp` | `//src/unbound/server:game_host` | 43 | Doxygen and one private helper |

The tree has about 1000 cc targets. Each header edit sits in its own sequencing step.

Size:
- Production files: 10. `spawn_gate.hpp`/`.cpp`, `match.hpp`/`.cpp`, `match_stats.hpp`/`.cpp`, `game_server.hpp`/`.cpp`, `game_host.hpp`/`.cpp`.
- One test call site renamed (`match_stats_test.cc`).
- Five issue files deleted.
- Two modules.
- About 60 coder turns.

### Derived data

- None. No kernel hash, snapshot, map or replay change.
- Tests to rewrite to the new contract, never relax:
  - Tests that expect a first spawn at 0 lives to succeed.
  - Tests that pin a round-based go-live without `ResetFlags`.
  - Tests that pin a flag-arm agent surviving a go-live.
  - Tests that pin an id-less, pick-less joiner spawning in a mode with teams (on team 0, or spectated by the duel ladder). Such a test now picks a team first, or asserts the refusal. Roam and arena tests are unaffected.

## Acceptance criteria

1. `spawnRefusal` returns `k_no_lives` for an empty `agent_id` exactly when it does for an id without a body: `k_lives`, live, team in `[1, team_count]` at 0 lives. A requester with a body is never refused for lives.
2. In a tdm match in live with team t at 0 lives, an id-less joiner's SpawnRequest on t:
   - mints no id;
   - gets "no lives left for <TEAM>" privately;
   - gets a Welcome with `k_unspawned_agent_id`.
   The same request on a team with lives spawns.
3. In every mode with teams (tdm, ctf, duel, slice wars), a SpawnRequest from an id-less joiner that has picked no team:
   - mints no id and builds no body;
   - assigns no team and records no spawn marker;
   - answers a non-reserve_only request with `k_pick_team_first_line` privately and a Welcome with `k_unspawned_agent_id`.
   After a team pick, the same request spawns as before. In roam and arena a pick-less joiner spawns on team 0 as today.
4. The listen host: after `spectateLocal`, `respawnLocal` builds no ego body; after `requestLocalTeam` with a team the mode has, it does.
5. `stepMatch` going live from warmup emits `ResetFlags` before `RefillPouches` in every mode, duel and slice wars included.
6. After any tick whose edits contain `ResetFlags`:
   - every flag is `k_home` with holder 0;
   - no agent's arm item is `ArmItem::k_flag`;
   - each former carrier's arm item equals `armItemForWeapon(spawn.arm_weapon)`, and its pouch equals what `RefillPouches` gives a non-carrier with the same suit, arm item and placed items (`carriedPouchFor`'s boundary rule in `game_server.hpp`).
7. `clearStatsMemoryWindows` no longer exists; `clearStatsLivesAndWindows` does the same.
8. `rg -n 'ISSUE (26-10-29-02|26-10-29-03|26-10-28-13|26-10-28-14|26-10-29-08)' src unbound` is empty and the five issue files are deleted.
9. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

`spawnRefusal` (pure; build `MatchState` and `WorldState` directly):
- `k_lives`, live, team 1 at 0 lives:
  - nullopt id: `k_no_lives`, team 1.
  - Id without a body: `k_no_lives`.
  - Id with a body (on team 1): not `k_no_lives`.
- Same with team 1 at 1 life: nullopt id is not `k_no_lives`.
- Warmup, or scoring not `k_lives`: never `k_no_lives`.
- Team 0 or above `team_count`: never `k_no_lives`.
- Lives win over caps: at 0 lives with a full suit, the result is `k_no_lives`.

`stepMatch`:
- Duel (round-based) going live from warmup: `edits` contains `ResetFlags`, and it precedes `RefillPouches`.
- A continuous mode: as today (existing test).
- Intermission -> live of a later round-based round: no `ResetFlags` (except slice wars' own resets, which are unchanged).

`GameServer` (`tick()` through go-live; ctf rules on a fixture map with two flag stands. The constructor seeds flags at their stands, so A on team 1 grabs team 2's flag in warmup: place A's body on team 2's stand with `resetAgent` and tick until a `k_grabbed` FlagEvent for A):
- After the go-live tick: all flags home, holder 0; A's arm item equals `armItemForWeapon(A.spawn.arm_weapon)`; A's pouch equals that of an agent B that never carried, with the same suit and arm item, after the same tick.
- An agent not carrying keeps its arm item.
- `resetAgent` on a living agent whose life carries a flag record: the next fold still counts it as carried. Pin this through a public stats result, e.g. a kill of that carrier in live credits `carrier_kills`. Do not pin it by reading `StatsMemory` internals.

`GameHost` (the existing loopback/UDP join harness in `server/game_host_test.cc`):
- No team request, SpawnRequest, in tdm and in duel:
  - no id minted and no agent added (`state().agents` unchanged);
  - the joiner receives one server line equal to `k_pick_team_first_line`;
  - its Welcome carries `k_unspawned_agent_id`;
  - no spawn marker is broadcast for it.
- A `k_spectate` team request, then a SpawnRequest (tdm): the same refusal.
- A reserve_only SpawnRequest without a team (tdm): no line, no id.
- After a team request (tdm: team 1), the same SpawnRequest spawns, with `teamOf` equal to the pick.
- Roam, no team request, SpawnRequest: spawns on team 0, unchanged (boundary: team_count 0).
- Host ego: a world pre-composed with the ego, then `spectateLocal()`, then `respawnLocal(...)`: no ego body. Then `requestLocalTeam(1)` in tdm (or 0 in roam) and `respawnLocal(...)` again: an ego body on that team.
- tdm in live with team 2 at 0 lives and a team-2 body alive: an id-less joiner with `pending_team` 2 is refused "no lives left for <TEAM>". With `pending_team` 1 (lives left) it spawns.

`clearStatsLivesAndWindows`: the existing test, renamed. Its behaviour is unchanged.

Smoke (`GameServer`, ctf on a fixture map with two flag stands, agents A on team 1 and B on team 2):
1. A grabs team 2's flag in warmup (placed on its stand with `resetAgent`, ticked until `k_grabbed`).
2. `forceReady()` and tick through the countdown to live: A's flag is home and A's arm is its own.
3. Move A onto team 2's stand with `resetAgent` (in place) and tick: a `k_grabbed` FlagEvent for A.

Do not test: cap or lives preset values, team display names beyond `spawnRefusalLine`'s documented format, the line's wording beyond equality with `k_pick_team_first_line`, exact tick counts.

## Playtest steps

- CTF warmup flag (extends P-MOD-33): `./play --host` plus one `./play --connect 127.0.0.1`.
  - Server keys: `game_mode = ctf`, `warmup_s = 20`, `bots = 0`, map `drop`. Both join opposite teams.
  - In warmup the host grabs the enemy flag and holds it through the 3-2-1 into live.
  - The flag is back on its stand, the host's arm shows its own item, and the host moves without the flag's drag.
  - Running back to the enemy stand grabs the flag again at once.
  - The joiner then kills the host while it carries: the match summary credits the joiner with a carrier kill.
  - Check at 1280x720 and 1920x1080 that the arm widget shows the own item.
  - Wrong: the flag in hand with none on the map, no grab possible, no carrier-kill credit.
- TDM rejoin: `./play --host` (team 1) plus `./play --connect 127.0.0.1` twice (A and B, both team 2).
  - Server keys: `game_mode = tdm`, `score_limit = 1`, `warmup_s = 5`, `time_limit_s = 300`, `bots = 0`, map `drop`. All type `/ready`.
  - In live, A dies (team 2 at 0 lives, B alive).
  - A quits and reconnects, picks team 2 and spawns: "no lives left for <TEAM 2>" and no body.
  - A picks team 1 instead: A spawns.
  - Wrong: A gets a body on team 2.
- P-MOD-34 keeps holding (duel medium only). Its note on 26-10-29-03 goes.
- Host bodiless start: `./play --host` on `drop`, any mode. Before picking a team, the funnel shows the team step and the host has no body. Pressing spawn does nothing and the minimap shows no own marker. After picking a team and loadout, spawning works. Wrong: a body before the team pick.
- The joiner-side refusal has no human step: the client never sends a spawn before a team pick. It is covered by tests only.

## Sequencing

1. `rules/spawn_gate.hpp` Doxygen and `spawn_gate.cpp` (drop the `!agent_id` early return in `noLivesRefusal`; keep the body check for a set id). Commit.
2. `rules/match.hpp` (`ResetFlags` and go-live Doxygen) and `match.cpp` `goLive` (emit `ResetFlags` unconditionally). Commit.
3. `rules/match_stats.hpp`/`.cpp`:
   - Apply the `countsForAccuracy` Doxygen.
   - Rename to `clearStatsLivesAndWindows` with its Doxygen.
   - Update the callers in `server/game_server.cpp`, the mention in `game_server.hpp` and `rules/match_stats_test.cc` in the same commit, so it builds.
   - Remove the `\todo ISSUE 26-10-28-14` and delete its file. Commit.
4. `server/game_server.cpp` `applyEdits`: `ResetFlags` also releases every agent whose arm item is `k_flag`, as specified.
   - `game_server.hpp`: the `applyEdits` and `resetAgent` Doxygen; remove `\todo ISSUE 26-10-29-08`.
   - Remove `// ISSUE 26-10-28-13` in `match_stats.cpp`.
   - Delete issue files 26-10-28-13 and 26-10-29-08. Commit.
5. `server/game_host.hpp`/`.cpp`:
   - `k_pick_team_first_line`.
   - The no-team check in `k_spawn_request`.
   - The class Doxygen.
   - Remove the `// ISSUE 26-10-29-02` and `// ISSUE 26-10-29-03` links and delete both issue files. Commit.

Each step builds on its own. Steps 1–3 are in `rules` only; 4–5 are in `server`. Starts after part 1 merges (`rules/match.*` and `server/game_server.*` overlap).

## Out of scope / follow-ups

- Move `releaseFlagArm` from `physics/flag_step.cpp`'s anonymous namespace into a shared leaf both the sim and `GameServer` call. Today the three lines are written twice: the sim's and `ResetFlags`' contract. The orchestrator files this as a nit when the plan lands.
- tdm row: per-player spare lives after the team's lives and the double-scoring flag. These need a backlog draft or a `guidance/deviation-*.md` from the developer.
- `setAgentWeapons` stays ungated, and the constructor's pre-composed ego body stays as test scaffolding (the binaries call `spectateLocal`). Both are decisions; no issue.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (no new numbers).
- [x] Every "Current state" claim is cited from code read for this plan (`spawn_gate.cpp` `noLivesRefusal`, `game_host.cpp` `k_spawn_request`/`k_team_request`, `match.cpp` `goLive`/`beginRound`, `game_server.cpp` `applyEdits`, `flag_step.cpp` `releaseFlagArm`/`resolveFlagTouches`, `physics_world.cpp` carry load, `session.cpp` bodiless starts).
- [x] No geometric premise; derived data listed (none).
- [x] Playtest steps carry no new IDs; issue IDs exist; no "with tests" in coder steps.
- [x] No new dependency edge beyond an allowed `server -> game` dep if layering asks for it; no include cycle.
- [x] Blast radius filled in; each shared-header edit is its own step; 10 production files, two modules.
- [x] Simulation invariants hold (`stepWorld` untouched; `stepMatch`, `spawnRefusal` pure).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
