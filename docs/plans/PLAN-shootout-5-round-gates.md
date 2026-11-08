# PLAN-shootout-5-round-gates: no body for the round's losers in the intermission, and one round rule shared by server and client

Status: ready
Pair: low. About 12 small files; every rule and its location is written below; no sim, wire or threading change.
Backlog source: none. The developer's decisions D1–D12 are in `docs/plans/PLAN-shootout-1-rules.md`; this plan applies D1 ("a downed fighter is out for the round") and D9 (waiting players stay bodiless), and fixes a defect found while planning.
Concept sources: `guidance/unbound - gametypes.csv` row `shootout (team-duel-mode)`: "like above, only that the survivor respawns at his last hitpoints, the looser is replaced by his next-in-line team-mate". No deviation or under-playtest file touches it.

## Goal

The rules' round end leaves both stored fighters as they were, and eliminations are cleared there. So during the intermission the losing team's dead last fighter (after a draw, both dead fighters) still counts as a fighter. The client asks for a spawn whenever it is bodiless outside live, and `GameServer::resetAgent`'s shootout gate lets those requests through. Result: the round's losers pop back into bodies for the intermission.

This plan:
- fixes that rule;
- stops the client from asking for a body while a shootout round runs;
- makes the client's "forfeit" button wording follow the server's ladder-only rule.

All three client mirrors read one shared predicate in `//unbound/game`, as GUIDELINES asks when a client mirrors a server rule.

## Scope

In:
- Rules, round end: each team's stored fighter becomes that step's front (nullopt for a team whose line ran out).
- New leaf `unbound/game/round_roster.hpp` (`//unbound/game:round_roster`) with `shootoutRoundRunning` and `usesLadder`. The server rules `shootoutBodyAllowed` and `ladderRounds` are rewritten on them, with unchanged behaviour.
- Client:
  - `ui::DuelSpawnState` gains `shootout_round_running`;
  - `ui::wantsPromotionSpawn` is false while it is set;
  - `duelSpawnState` (session) fills it;
  - `ui::isLocalDuelist` reads `usesLadder`.

Out:
- The waiting player's view (spectator cameras instead of the spawn screen, no SPAWN NOW, follow the team's fighter): PLAN-shootout-6-waiting-view.
- Local-play shootout (D8).
- Any wire change.

## Current state

Rules:
- `src/unbound/rules/match.cpp:469` `MatchCall::advanceShootout`:
  - `up[t]` = the first entry of `shootoutLine(m, t)`;
  - when `!up[1] || !up[2]` it calls `finishRound(std::nullopt, winner_team)` without touching `m.shootout_fighters`;
  - `finishRound` clears `eliminated`.
- `match.hpp:240` documents it: "shootout_fighters is kept (the survivor stays the fighter through the intermission)".
- `src/unbound/rules/shootout.cpp:156` `shootoutBodyAllowed`: true outside k_shootout and in warmup, else true for `shootoutFighter(match, 1 or 2)`. So in the intermission it is true for the losing team's dead last fighter.
- `match.cpp:1221` `ladderRounds`: `roundBased(match) && match.rules.kind != ModeKind::k_shootout`.

Server:
- `GameServer::resetAgent` silently refuses when `!shootoutBodyAllowed` (merged with shootout-2), so a request from that dead fighter in the intermission gets a body.
- `GameServer::isDuelist` is ladder-only.

Client:
- `src/unbound/ui/duel_spawn.hpp:42` `wantsPromotionSpawn` is true when round-based, a confirmed spawn, no body, phase not live, and a numbered team. So every dead shootout player's client asks for a spawn about once a second (`k_duel_spawn_retry_ns`) through the intermission.
- `src/unbound/session/session_agent.cpp:26` `duelSpawnState` builds `DuelSpawnState` from `MatchStateData`.
- `src/unbound/ui/join_flow.hpp:274` `isLocalDuelist` is true for the first `team_count` queue entries when `match.round_based`, which includes shootout. So the spectate button reads "forfeit" in shootout, although the server answers a spectate there with a plain `assignSpectator`.

Data: `unbound/game/game_mode.hpp` holds `ModeKind`, `LifeKind` and `rulesFor` (`//unbound/game:game_mode`, 671 rdeps); `unbound/game/match_phase.hpp` holds `MatchPhase` (`//unbound/game:match_phase`).

## Design

Modules:
- game: new leaf;
- rules: `shootout.cpp`, `match.cpp`, `match.hpp` doc, `BUILD.bazel`;
- ui: `duel_spawn.hpp`, `join_flow.hpp`, `BUILD.bazel`;
- session: `session_agent.cpp`, `BUILD.bazel`.

About 12 files. All four modules read the one new predicate, and that is the point of the plan; each edit is a few lines.

New edges: `rules`, `ui` and `session` → `//unbound/game:round_roster`. Those package edges already exist (`rules -> game`, ui and session read `//unbound/game` today); the leaf depends on `:game_mode` and `:match_phase` only.

Numbers: none.

### Public API sketch

`unbound/game/round_roster.hpp` (new; constexpr, header-only):

```cpp
/// \brief Whether a shootout round is running: `kind` is k_shootout and `phase` is live or
///   intermission. While it runs, only the round's current fighters may have bodies (the server:
///   rules/shootout.hpp shootoutBodyAllowed), and a client never asks for a body (the client:
///   ui/duel_spawn.hpp wantsPromotionSpawn). Pure.
[[nodiscard]] constexpr bool shootoutRoundRunning(ModeKind kind, MatchPhase phase);

/// \brief Whether a mode runs duel's ladder (the front team_count ladder entrants fight; promotion,
///   rotation, forfeit, map level): `life` is k_round_based and `kind` is not k_shootout. The
///   server reads it through rules/match.hpp ladderRounds and GameServer::isDuelist, the client
///   through ui::isLocalDuelist. Pure.
[[nodiscard]] constexpr bool usesLadder(ModeKind kind, LifeKind life);
```

Rules (behaviour unchanged except the fix):
- `shootoutBodyAllowed(match, id)` becomes `!shootoutRoundRunning(match.rules.kind, match.phase) || id == shootoutFighter(match, 1) || id == shootoutFighter(match, 2)`.
- `ladderRounds(match)` becomes `usesLadder(match.rules.kind, match.rules.life)`.
- **The fix** in `advanceShootout`'s round-end branch: set `m.shootout_fighters[t] = up[t]` for t = 1, 2, then call `finishRound`.
- `stepMatch`'s `\detail` (`match.hpp:240`) becomes: "each team's fighter becomes its front of this step: a surviving fighter stays the fighter through the intermission; a team whose line ran out has none (after a draw, neither has one)".
- `shootoutBodyAllowed`'s doc (`shootout.hpp`) gains: "in an intermission only a round's surviving fighter".

`src/unbound/ui/duel_spawn.hpp`:

```cpp
struct DuelSpawnState {
    // ... existing fields unchanged ...
    /// \brief shootoutRoundRunning(mode, phase) of the server's match (game/round_roster.hpp):
    ///   while set the server builds every body itself (its fighters) and refuses all others,
    ///   so the client never asks.
    bool shootout_round_running = false;
};

/// \brief ... (existing text), and not while `shootout_round_running`: in a running shootout round
///   a bodiless player waits for its turn. (Shootout warmup asks as before, so a player out of the
///   last round respawns at its last pick when the next match's warmup begins.)
[[nodiscard]] inline constexpr bool wantsPromotionSpawn(DuelSpawnState const& state);
```

`duelSpawnState` (`session/session_agent.cpp`) sets `shootout_round_running = shootoutRoundRunning(state.mode, state.phase)`. Its doc in `session_agent.hpp` names the field.

`ui::isLocalDuelist` (`join_flow.hpp`): the first line becomes `if (!usesLadder(match.mode, rulesFor(match.mode).life)) return false;`, with the rest unchanged. Its doc becomes "Whether the local player is a current duelist of a ladder mode (usesLadder; never in shootout): …". So `spectateActionWord` is "spectate" in shootout.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `unbound/game/round_roster.hpp` | new `//unbound/game:round_roster` | 0 (new) |
| `src/unbound/rules/match.hpp` | `//src/unbound/rules:match` | 78 (doc only) |
| `src/unbound/rules/shootout.hpp` | `//src/unbound/rules:shootout` | 80 (doc only) |
| `src/unbound/ui/join_flow.hpp` | `//src/unbound/ui:join_flow` | 30 |
| `src/unbound/ui/duel_spawn.hpp` | `//src/unbound/ui:duel_spawn` | 13 |
| `src/unbound/session/session_agent.hpp` | `//src/unbound/session:session_agent` | 11 (doc only) |

No header the whole tree includes changes; `game_mode.hpp` is untouched. Expected size: about 12 files, 4 modules, 30–50 coder turns.

### Derived data

None. No snapshot, wire, replay format, kernel hash or baked data.

## Acceptance criteria

1. `shootoutRoundRunning` is true exactly for (k_shootout, live) and (k_shootout, intermission), over every `ModeKind` × `MatchPhase`. `usesLadder(kind, rulesFor(kind).life)` is true exactly for k_duel and k_slice_wars.
2. After a shootout round end, in the intermission:
   - `shootoutFighter(m, t)` is the surviving fighter for the winning team and nullopt for the team whose line ran out (both nullopt after a draw);
   - `shootoutBodyAllowed` is false for the losing team's last fighter;
   - `GameServer::resetAgent` gives that agent no body.
3. `shootoutBodyAllowed` and `ladderRounds` return the same values as before for every state the existing `rules` tests build. All existing tests pass unchanged.
4. `wantsPromotionSpawn` is false whenever `shootout_round_running` is set, and unchanged otherwise.
5. `duelSpawnState(state, …).shootout_round_running == shootoutRoundRunning(state.mode, state.phase)`.
6. `isLocalDuelist` is false in shootout for every queue position, and unchanged in duel and slice wars. `spectateActionWord` reads "spectate" in shootout.
7. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

Do not pin: draw orders, drain amounts or tick counts other than through the existing helpers.

`shootoutRoundRunning`: the full grid of `k_all_mode_kinds` × {warmup, live, intermission}.

`usesLadder`:
- every `k_all_mode_kinds` entry with `rulesFor(kind).life`;
- (k_shootout, k_round_based) is false;
- (k_duel, k_continuous) is false.

Rules (`match_test.cc`, states built through `stepMatch`/`applyMatchAction`):
- Team 2 wins a round (team 1's last fighter dies): in the intermission `shootoutFighter(1)` is nullopt and `shootoutFighter(2)` is the survivor. `shootoutBodyAllowed` is false for team 1's last fighter and every other non-survivor, and true for the survivor.
- Draw (both last fighters die in one step): both nullopt; `shootoutBodyAllowed` is false for both.
- The next round start still announces both fighters with `k_up_next` (nothing else changes).

Server (`game_server_test.cc`): in that intermission `resetAgent` of team 1's last fighter leaves it bodiless.

`wantsPromotionSpawn`:
- each existing true case stays true with `shootout_round_running` false and becomes false with it true;
- shootout warmup (flag false), bodiless, confirmed, team 1: true.

`duelSpawnState`: a `MatchStateData` with shootout live, intermission and warmup sets the flag true, true and false; duel intermission sets it false.

`isLocalDuelist`:
- shootout with the local id first in `queue`: false;
- duel with it first: true;
- slice wars with it second of two teams: true.

Smoke: the rules intermission case above, run through to the next round start, is the end-to-end check of the fix. No new smoke target.

## Playtest steps

**P-MOD-64** (next free; PLAYTEST ends at P-MOD-63). No body in the intermission for the round's losers.

Setup: `./play --host` on `drop`, server config `game_mode = shootout`, `intermission_s = 8`. One joiner on the other team, one player per team. Both `/ready`.

Steps:
1. Kill the enemy fighter.
   - Correct: through the 8 s intermission the dead player stays bodiless and gets no spawn orb, and its client shows no "spawning" text. At the ROUND banner both players stand fresh in spawn orbs.
   - Wrong: the dead player appears in a body during the intermission.
2. Repeat with both players dying in the same moment (both grenades, or both drained to 0 with `time_limit_s = 5`).
   - Correct: neither has a body in the intermission.
3. The spectate button reads "spectate" for both players during warmup, and pressing it moves the player to spectators.

## Sequencing

Each step builds and leaves `tools/run_tests.sh` green.

1. **The predicates.** `unbound/game/round_roster.hpp` and its target in `unbound/game/BUILD.bazel` (deps `:game_mode`, `:match_phase`).
2. **Rules.** `shootoutBodyAllowed` and `ladderRounds` on the predicates (`rules/BUILD.bazel`: `:shootout` and `:match` gain `//unbound/game:round_roster`); the round-end fix in `advanceShootout`; the two doc sentences.
3. **Client.** `ui/duel_spawn.hpp` (field and rule), `ui/join_flow.hpp` (`isLocalDuelist`), `session/session_agent.cpp` (`duelSpawnState`), and the BUILD deps on `//unbound/game:round_roster` for `:duel_spawn`, `:join_flow` and `:session_agent` where each header or source includes it.

Can run in parallel with PLAN-shootout-6-waiting-view only if 6 has not started its `ui/` step; 6 is written to run after this plan.

## Out of scope / follow-ups

- PLAN-shootout-6-waiting-view: the waiting state, the spectator view, no spawn-screen push, no SPAWN NOW in a running round, and following the team's fighter.
- Local-play shootout (D8).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`; none has a real precondition.
- [x] No numbers.
- [x] Current state cited from code read on `main` after shootout-4 (file:line).
- [x] No geometry; derived data none.
- [x] P-MOD-64 free; no scene shots; no "with tests" in steps.
- [x] No new package edge; the new leaf depends on two game targets only.
- [x] Blast radius filled in; `game_mode.hpp` untouched.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
