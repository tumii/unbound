# PLAN-commands-7-ready-gate: warmup waits for ready, then counts down 3, 2, 1

Status: ready (starts after plans 4, 5 and 6 merge)
Pair: normal (a rule change in `stepMatch` and `phaseEndsNs`, and many existing warmup tests moved to the new gate)
Backlog source: docs/backlog/commands-and-voting.md, verbatim:

> * add logic to keep warmup mode until READY

Developer, in the planning session: "Warmup s is the minimum overall, after vote passed countdown 3, 2, 1 as announcment"; "For ready, simple majority from both teams' human players" (each team separately).

Concept sources: none. No deviation file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 7 of the commands series (plans 4 and 6 have landed: the ready state in `rules/match.hpp`, `k_countdown` in `game/match_event.hpp`).

Decisions taken with the developer:
- With humans on teams, warmup ends only after `readyPassed` (plan 4), then a 3 s countdown announced 3, 2, 1. The whole warmup is never shorter than `warmup_s`.

Decisions taken by the planner (the developer may veto at review):
- The countdown starts at the earliest tick where ready has passed, the existing go-live gates hold (roster not empty, every duelist slot has a body in round-based modes), and `phase_ticks + 3 s >= warmup_s`. So the live phase starts at max(warmup_s, ready + 3 s).
- Once started, the countdown is not stopped by a player un-readying or joining. Only entering warmup again (`SetModeRules`, the post-match transition) or going live ends it. If the gates fail when it runs out, warmup waits silently until they hold, then goes live.
- With no counting human at all (bots-only server, local play), warmup ends as today: at `warmup_s`, without a countdown. Bots-only and local sessions are unchanged.
- In a continuous mode the live phase starts with `k_countdown` value 0 ("GO", plan 6). A round-based mode announces `k_round_start` as today.
- While waiting for ready, the warmup has no clock (`phaseEndsNs` 0). During the countdown, its clock is the countdown's end.

## Goal

A match does not start while players are still choosing loadouts or reading the map. It starts when most of each team says so, with a clear 3-2-1 for everyone, as in competitive Tribes. This is the second half of the draft's ready bullet; `/ready` exists after plan 5.

## Scope

- In: `MatchState::countdown_left`, `countdown_start_tick`; `k_ready_countdown_s`; the warmup bullet of `stepMatch`; `phaseEndsNs` for warmup; clearing of the countdown; the existing tests whose humans must now ready up.
- Out: the M panel (plan 8); per-mode opt-out; changing `warmup_s` values.

## Current state

- `src/unbound/rules/match.cpp:643–649`: warmup promotes the ladder (round-based), then `goLive()` when `phaseTicks() >= secondsToTicks(warmup_s)`, `!m_roster.empty()` and, round-based, `duelistsPresent()`. `goLive` (`:572`): starting scores, `ResetFlags` (continuous), `beginRound()`.
- `phaseEndsNs` (`match.hpp`, `match.cpp:920`): warmup -> `warmup_s`.
- After plan 4: `readyTally`, `readyPassed`, `ready`/`ready_forced` cleared on every entry to warmup. After plan 5: `/ready`, `/force ready`. After plan 6: `MatchEventKind::k_countdown` (value = seconds left, 0 = the live phase starts) and its banner.
- `MatchStateData::phase_ends_ns` carries `phaseEndsNs` to clients (`net/messages.hpp:224`); 0 = no clock.
- Tests that step a warmup with humans on the ladder: `server/game_server_test.cc` (34 `warmup_s` uses), `rules/match_test.cc` (17), `server/game_host_test.cc` (13), `net/net_session_test.cc` (4), `server/match_smoke_test.cc`, `server/laser_spotting_smoke_test.cc`, `client/game_client_test.cc`. Only those with a counting human (a `JoinQueue`/`joinQueue`'d agent on a counted team, or the listen host ego) change behaviour.

## Design

Modules: `state` (two fields), `rules` (`match.hpp/.cpp`). No new edges or files.

`unbound/state/match.hpp`, after `ready_forced`:

```cpp
std::uint8_t countdown_left = 0;                    ///< seconds the ready countdown has left to announce; 0 = none running
TickPoint countdown_start_tick = tickFromNanos(0);  ///< the tick the ready countdown began
```

`src/unbound/rules/match.hpp`:

```cpp
/// \brief Length of the warmup's ready countdown, announced once per second (k_countdown 3, 2, 1).
inline constexpr std::int32_t k_ready_countdown_s = 3;
```

Source: the developer ("countdown 3, 2, 1").

### Public API sketch

`stepMatch`'s warmup bullet is replaced by:

```cpp
///      - warmup: round-based modes promote the ladder (unchanged). The go-live gates are: the
///        roster is non-empty and, round-based, every duelist slot has a body (unchanged).
///        Without a counting human (readyTally(next) empty) the phase goes live as before, when
///        phase_ticks >= warmup_s and the gates hold, with no countdown. With one:
///        - no countdown running (countdown_left == 0): when readyPassed(next), the gates hold
///          and phase_ticks + k_ready_countdown_s >= warmup_s (both in ticks), countdown_left =
///          k_ready_countdown_s, countdown_start_tick = now and a k_countdown event with value
///          k_ready_countdown_s.
///        - running: with e = now - countdown_start_tick in ticks, n = k_ready_countdown_s -
///          floor(e / one second). While 1 <= n < countdown_left: countdown_left = n and a
///          k_countdown with value n (one event per step at most). When e >= k_ready_countdown_s
///          seconds and the gates hold: countdown_left = 0; a continuous mode emits a k_countdown
///          with value 0; then the phase goes live (see "round start"; a round-based mode's
///          k_round_start follows as before). When e >= k_ready_countdown_s but the gates fail:
///          the phase stays warmup with no event until they hold.
///        Readiness is not read again once the countdown runs. Every k_countdown carries the
///        current round index, subjects 0, winner_team 0, detail 0.
```

In the same `\detail`: entering warmup (the post-match transition) and `applyMatchAction`'s `SetModeRules` also set `countdown_left = 0`. Going live sets it to 0 too.

`phaseEndsNs`'s `\detail`, the warmup clause: with no counting human, `warmup_s` as before. With one: while a countdown runs, `countdown_start_tick + k_ready_countdown_s` seconds, in ns, never before now; otherwise 0 (no clock: waiting for ready).

### Blast radius

| Header | Target | rdeps (of 1105) |
|---|---|---|
| `unbound/state/match.hpp` | `//unbound/state:match` | 74 |
| `src/unbound/rules/match.hpp` | `//src/unbound/rules:match` | 73 |

No tree-wide header. Size: 3 source files (`state/match.hpp`, `rules/match.hpp/.cpp`) plus the existing tests listed under Current state that have counting humans. Modules: state, rules (the tests live in rules, server, net, client). About 100–140 coder turns, most of them moving tests. The plan stays at the size limit and is not split further: the gate and its test moves must land together to keep `main` green.

How to move a test: where a test steps a warmup with counting humans and expects live at `warmup_s`, make the humans ready (`GameServer::setReady` or `forceReady`, or the match action in `rules` tests) before the step, and expect live at max(warmup_s, ready tick + 3 s). A test that is about something other than ready may use `forceReady`. Keep every assertion that is not about timing.

### Derived data

`MatchStateData::phase_ends_ns` can now be 0 in warmup with humans present. Clients that show a warmup timer show none while waiting; that is the intended "waiting for ready". No wire layout change. The relation tests on warmup timing (the ones listed) move with this plan.

## Acceptance criteria

1. With counting humans and `readyPassed` false, the phase stays warmup for any number of steps past `warmup_s`, and `phaseEndsNs` is 0.
2. With `warmup_s = 5` s and ready from the first step: k_countdown 3, 2, 1 at 2 s, 3 s and 4 s after the phase start, and live at 5 s.
3. With `warmup_s = 0` and ready at tick T: k_countdown 3 at T, 2 at T + 1 s, 1 at T + 2 s, live at T + 3 s.
4. With ready reached at 20 s (`warmup_s = 5`): live at 23 s. Total warmup is max(warmup_s, ready + 3 s) in every case.
5. A continuous mode (tdm, ctf) emits k_countdown 0 on the live step; a round-based mode (duel, slice_wars) emits k_round_start on that step and no k_countdown 0.
6. Un-readying during the countdown does not stop it; `SetModeRules` during it clears it (no further k_countdown, phase restarts warmup).
7. Gates failing at the countdown's end (round-based, a duelist without a body) delay live without further events, until the body is there.
8. Without counting humans (bots-only roster), warmup ends at `warmup_s` with no k_countdown, exactly as before (an existing bots-only test stays unchanged).
9. The four merge-gate checks pass.

## Test contract

- `stepMatch` warmup, per class: no counting humans (timing unchanged, no k_countdown); counting humans not ready (stays warmup); ready via majority; ready via `ForceReady`; ready before vs. after `warmup_s - 3 s`; gates failing at the countdown start (no countdown until they hold) and at its end (delay); continuous vs. round-based go-live events; un-ready during the countdown; `SetModeRules` during the countdown.
- Boundaries: `warmup_s` 0, 3 and 5 s; ready exactly at `warmup_s - 3 s`; the steps at exactly 1 s and 2 s after the countdown start (each announces once).
- `phaseEndsNs`: warmup without humans (unchanged), with humans waiting (0), during the countdown (its end).
- Smoke (through `GameHost`, the entry point the app uses): a listen host in tdm (`warmup_s = 5`) with one joiner on DEEP and the host on CORE; both `/ready`; the joiner receives k_match_event k_countdown 3, 2, 1, 0, then phase live in `MatchStateData`.
- Do not test: `k_ready_countdown_s`'s value (use the constant), banner texts (plan 6).

## Playtest steps

- P-MOD-47 Ready gate (host + joiner, `game_mode = tdm`, `warmup_s = 5`, `bots = 2`, 1280x720 and 1920x1080): both pick teams and spawn; after 5 s still warmup (no timer). The host `/ready`: no countdown (DEEP 0/1). The joiner `/ready`: centre banners 3, 2, 1, GO one second apart, readable at both sizes, then live and scores reset. Repeat in `game_mode = duel` on `maps/drop.fpsmap`: banners 3, 2, 1 then "ROUND 1". `/force ready` alone starts the countdown at once. Wrong: live before both are ready; a banner skipped or doubled; "1" still on screen after GO. Over: the countdown restarting when someone un-readies.

## Sequencing

1. `state/match.hpp` fields, `rules/match.hpp` constant, `rules/match.cpp` gate, countdown and clearing, plus `phaseEndsNs`. In the same step, move every existing test with counting humans in warmup to the new timing (see "How to move a test"). The step is large but cannot be split: the gate without the test moves leaves `main` red.

Runs after plans 4, 5 and 6. Disjoint from plans 1, 2 and the vote plan except `state/match.hpp` (plan 4's fields come first).

## Out of scope / follow-ups

- Plan 8: READY on the M screen, the tally there (needs `MatchStateData` to carry the ready set; a wire change).
- A per-mode or config opt-out of the ready gate: not asked.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch: every rule per input class in `stepMatch`'s and `phaseEndsNs`'s `\detail`.
- [x] Numbers: 3 s from the developer; `warmup_s` as the minimum from the developer; criteria 2–4 recomputed from max(warmup_s, ready + 3 s).
- [x] Current state cited (`match.cpp:572,643,920`, `messages.hpp:224`, test files counted by grep).
- [x] No geometric premises; derived data: `phase_ends_ns` 0 in warmup; tests listed.
- [x] Playtest ID P-MOD-47 free.
- [x] No new edge.
- [x] Blast radius filled in; at the size limit, justified.
- [x] Simulation invariants: `stepWorld` untouched; `stepMatch` stays pure and deterministic (integer ticks).
- [x] Criteria and tests cover every "In" line.
- [x] Open questions empty.
