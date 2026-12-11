# PLAN-pa12-mod-duel: the duel ladder on the loopback harness (P-MOD-32)

Status: ready
Pair: low (one new test file and one BUILD target, both already run green 3 of 3 by the prober; no product code)
Backlog source: `docs/plans/PLAN-RUNWAY-playtest-automation.md`, PA-12, MOD route (d) on the PA-3a harness. Triage row P-MOD-32 "(d) 3-peer loopback duel sets/forfeit/map limit; FORFEIT box visual (b)" (`docs/reports/2026-12-11-playtest-triage-tables.md:866`).
Concept sources: none. The rules are the code's (`GameServer` ladder, `rules/match.hpp` map level, `GameHost` "Spectate as forfeit").
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

P-MOD-32 needs a host and two clients to check the duel ladder. This plan runs that flow through the app's own thread mains:
- a duelist's spectate in warmup is a forfeit, accepted with someone waiting and refused with only two players;
- a duelist's spectate in live is refused with `forfeit is possible during warmup`;
- a won set sends the loser to the back of the ladder and promotes the next player, and the next warmup starts at 0:0;
- after `match_limit` sets the map ends with `k_map_end` naming the winner.

What stays human:
- the M screen's FORFEIT box;
- the MAP WON / MAP OVER banners;
- the free spectator cameras;
- the map clock (see Probe).

## Current state (cited)

- Harness: `tests/loopback/loopback_harness.hpp`. `HostSpec::rule_overlay` was added by PLAN-pa12-mod-lives. `spectate(who)` publishes a spectate TeamRequest:
  - for a joiner, `GameHost` treats it as `requestForfeit` while `isDuelist` (game_host.hpp:297–303);
  - for the host, the host thread's `requestLocalSpectate` does the same (game_host.hpp:575–578).
- Refusal line: `k_forfeit_refused_line = "forfeit is possible during warmup"` (game_host.hpp:90).
- The ladder is `SessionView::match.queue`, front first (render/session_types.hpp:120–122). Entrants join it in the order of their first spawn request (game_host.hpp:291–296).
- Duel defaults (`rulesFor(k_duel)`, game_mode.hpp:202–216): `score_limit` 6 rounds per set, `match_limit` 5 sets, `warmup_s` 10, `intermission_s` 5, `map_time_limit_s` 1200.
- Map clock (rules/match.hpp:288–295, match.cpp:729–750): when the clock runs out and the leaders are tied current duelists, `mapVerdict` returns play-out and sets `map_deciding`; the next set's end then ends the map. A stalled duel with no set won therefore does **not** end on the clock alone, which P-MOD-32's last sentence claims it does.
- Joiner scores follow the host's within a tick since PLAN-match-state-score-push.

## Probe

Rounds `probes/pa12-duel-1` to `pa12-duel-4`, BASE ca1e597. The final, cumulative patch is `probes/pa12-duel-4/probe.patch`.
- Round 1 explored the flow.
- Rounds 2–3 fixed the test's own ordering:
  - a joiner's `server_team` reaches its view shortly after its body, so the test waits for it;
  - a round-based duel gives both duelists a body for the next round by itself, so the test waits for the round index;
  - after a lost set, the host's last-round body leaves its view a little after the ladder rotates.
- Round 4 results:
  - `WarmupForfeitPromotesTheThirdAndAWonSetAndTheMapRotateTheLadder`: 3 of 3, 20.1 s each.
  - `WithTwoPlayersAWarmupForfeitIsRefused`: 3 of 3, 2.0 s each.
  - `AnExpiredMapClockOnATieEndsTheMapWithTheNextSet` failed 3 of 3 before reaching its subject. With `match_limit 0`, `map_time_limit_s 3` and `warmup_s 30`, both players' `/ready` showed "(CORE 1/1, DEEP 1/1)", but no countdown started and the match stayed in warmup for 15 s. In the other tests (`warmup_s` 8 and 2) the same `/ready` started the 3-2-1 countdown at once.
  - Suspected: the map clock running out during warmup sets `map_deciding`, and a deciding map does not start the ready countdown. Not established. This test is **not** in the plan; see follow-ups.

## Design

### `tests/loopback/duel_ladder_test.cc` (new; the coder's, as the conversion itself)

Take the file from `probes/pa12-duel-4/probe.patch` (the `duel_ladder_test.cc` hunk) and **delete the third test**, `AnExpiredMapClockOnATieEndsTheMapWithTheNextSet`. Keep everything else verbatim, including the helpers `hasChat`, `hasEvent`, `isLive`, `isWarmup`, `bodiless`, `onTeam` and `k_refused`.

If `bodiless` becomes unused after the deletion, delete it too: clang-tidy and `-Werror` reject an unused function in an anonymous namespace. It is used by the first test, so it most likely stays.

Flow of the first test, as a check list for the reviewer (rules overlay `score_limit 2`, `match_limit 2`, `warmup_s 8`, `intermission_s 1`):
1. Setup:
   - The host picks team 1 and spawns.
   - Alpha picks team 2 and spawns.
   - Bravo picks team 2, and its spawn is refused, because it waits third.
   - The ladder is `{host, alpha, bravo}` and the match is in warmup.
2. Alpha spectates in warmup:
   - The ladder becomes `{host, bravo, alpha}`.
   - Alpha is bodiless on `k_spectator_team`.
   - Bravo spawns and shows team 2.
3. Host and bravo ready, and the match goes live within 15 s. The host spectates:
   - its chat has the refusal line;
   - it keeps its body and team 1;
   - the ladder is unchanged and the match is still live.
4. The host dies:
   - `k_round_end` names bravo, team 2;
   - bravo's own view shows `team_scores[2] == 1` within 1 s;
   - round 1 goes live with the host's body back.
5. The host dies again:
   - `k_match_end` names bravo, team 2;
   - the ladder becomes `{bravo, alpha, host}` in warmup, with scores 0:0;
   - the host is bodiless on `k_spectator_team`, and its spawn is refused.
6. Second set:
   - alpha and bravo spawn, with bravo on team 1 and alpha on team 2;
   - both ready and the match goes live;
   - alpha dies twice, with round 1's body coming back in between.
7. Map end:
   - `k_map_end` names bravo, team 1;
   - the ladder becomes `{bravo, host, alpha}` in warmup, with scores 0:0.

Second test (`warmup_s 30`, two players): alpha's spectate in warmup gives alpha the refusal line. Alpha keeps its body and team 2, the ladder is unchanged and the match stays in warmup.

### `tests/loopback/BUILD.bazel`

The `duel_ladder_test` target from the same patch (deps `:loopback_harness`, `//src/unbound/shell:session_datums`, `//src/unbound/world:chat`, `//unbound/common:suit`, `//unbound/game:game_mode`, `//unbound/game:loadout`, `//unbound/game:match_event`, `//unbound/game:match_phase`, gtest), `size = "large"`, `tags = ["requires-network"]`.

### Blast radius

- New files only, in `tests/loopback` (outside the checked dependency graph); 0 rdeps.
- 2 files, about 10–15 coder turns.

### Derived data

None.

## Acceptance criteria

1. `//tests/loopback:duel_ladder_test` exists with exactly the two tests above, taken from `probes/pa12-duel-4/probe.patch`, and passes.
2. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

No new public API: the conversion test is the deliverable. The tester has nothing to add beyond running it. A second, independent duel test would duplicate it.

Do not test:
- the duel defaults;
- the length of warmup or intermission;
- the map clock (see follow-ups).

## Playtest steps

None added. **P-MOD-32** (docs/PLAYTEST.md:1521), rewritten to what stays human:

"- P-MOD-32 Duel screens and map clock: `./play --host` with `game_mode = duel`, `score_limit = 2`, `match_limit = 2`, `warmup_s = 10`, plus two `./play --connect 127.0.0.1` (three players). The ladder rules (warmup forfeit with and without a waiting player, the refusal in live, set and map rotation) are in `tests/loopback/duel_ladder_test.cc`. Check by eye: in a warmup, press 8 as a duelist: the M screen shows FORFEIT with key box 8, and you land in the queue, not in the free spectator cameras. Finish the map: MAP WON for the winner, MAP OVER for the rest. With `map_time_limit_s = 60` and nobody winning a set for a minute, the map plays on, and the next set's end ends it. Wrong: a FORFEIT box without its key, free cameras after a forfeit, the map ending on the clock in the middle of a tied set."

The map-clock clause follows `rules/match.hpp:288–295`, not the old "the map ends after a minute".

## Sequencing

1. The test file and its BUILD target (one step; builds and passes on its own).
2. The PLAYTEST edit (the orchestrator's, at merge).

## Out of scope / follow-ups

- **Finding for the orchestrator to file as an issue:** in a duel with `match_limit 0`, `map_time_limit_s 3` and `warmup_s 30`, both duelists' `/ready` ("CORE 1/1, DEEP 1/1") started no countdown for 15 s (`probes/pa12-duel-4`, the third test's dump).
  - Suspected cause: the map clock runs out during warmup and sets `map_deciding` (`advanceMapClock` runs before every phase's rules), and a deciding map then does not start the ready countdown. Unconfirmed.
  - In the shipped config the clock is 1200 s, so the stall needs a 20-minute warmup. It is reachable with a short `map_time_limit_s` set by `/set`.
  - Next step: a `rules/match` unit case (warmup past the map clock with both ready) to settle whether the countdown starts.
- The same harness can convert P-MOD-33 (CTF warmup flag) once flag movement is scriptable through `play`, and P-MOD-52/-53 (flag lines). Next in line: P-MOD-33, or PA-3b / PA-4 if the orchestrator prefers tooling first.

## Open questions

None.

## Ready checklist (planner)

- [x] Both tests ran green 3 of 3 (`probes/pa12-duel-4`, BASE ca1e597); the failing third is left out and reported as a finding.
- [x] Assertions use relations (ladder order by agent ids, the documented refusal line, event kinds and winners) and overlay values the test sets itself.
- [x] The PLAYTEST rewrite follows the documented map-clock rule, cited.
- [x] No product code; blast radius 0.
