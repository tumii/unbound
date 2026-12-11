# PLAN-match-state-score-push: a team score change reaches joiners at once (ISSUE 26-12-12-01)

Status: ready
Pair: low (one private member, one condition, one bookkeeping line in `GameHost`, one harness assertion; no wire format change)
Backlog source: ISSUE 26-12-12-01 ("A joiner's team scores (TDM lives) lag the host's"). It blocks joiner-side score assertions in every later MOD harness pass of the playtest-automation runway (PA-12).
Concept sources: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A joining client's score row shows a kill, a lost life or a capture up to one cadence period late. The cadence is `k_roster_rebroadcast_ticks` = 200 ticks, 2 s at the 10 ms tick. The host's own row shows it at once.

After this plan the host sends `k_match_state` on the tick a team score changes, as it already does for a phase flip, a countdown, an overtime change or a shootout-line change. A joiner's row then trails the host's by the link delay only.

## Current state (cited)

- Joiners learn `team_scores` only from `k_match_state`:
  - `encodeMatchState` (src/unbound/net/messages.cpp:1125–1131) carries `team_scores`;
  - the client's `session_feed.cpp:220` copies it into the view.
- `GameHost::tick` (src/unbound/server/game_host.cpp:2373–2399):
  - On a cadence tick (`m_ticks_since_start % k_roster_rebroadcast_ticks == 0`) it broadcasts `encodeMatchState(matchState())`.
  - Otherwise it broadcasts only when `matchStateChangedSinceBroadcast()` holds.
  - After both branches it records `m_last_broadcast_phase`, `_countdown`, `_overtime` and `_lines`.
- `matchStateChangedSinceBroadcast()` (game_host.cpp:1052–1058; declared at game_host.hpp:1477–1479) compares four things: phase, countdown running, overtime and shootout lines. It never compares `team_scores`, so a score change waits for the cadence. The comment above the else branch even says "the clock and score row read them".
- `k_roster_rebroadcast_ticks = 200` (game_host.hpp:87).
- Probe `probes/pa12-mod-2` (BASE ebbbfd8) saw this lag: the joiner read `2,2` after the host read `2,0`.
- Existing tests:
  - `GameHostTest.InTdmNoKMatchStateArrivesBetweenCadenceSends` (game_host_test.cc:7246) asserts no extra `k_match_state` over 4 cadence periods in a TDM match where nobody dies. No score changes there, so it still holds after this plan.
  - `AJoinerHearsSuddenDeathOnKMatchStateAtOnce` (game_host_test.cc:2928) is the pattern for the new test.
- `//src/unbound/server:game_host` has 67 rdeps. The header change is one private member and a comment, so the rebuild is wide but nothing above the server changes.

## Design

### `src/unbound/server/game_host.hpp`

- `matchStateChangedSinceBroadcast`'s comment becomes: "True when the match phase, whether a ready countdown runs, the overtime, the shootout lines or the team scores differ from what the last k_match_state broadcast carried."
- After `m_last_broadcast_lines`:

```cpp
    // The team scores the last k_match_state broadcast carried -- lets tick() send an immediate
    // k_match_state when a kill, a lost life or a capture changes MatchState::team_scores, so a
    // joiner's score row trails the host's by the link delay only.
    std::array<std::int64_t, k_max_teams + 1> m_last_broadcast_scores{};
```

The type must equal `MatchState::team_scores`'s. Check it in `unbound/game/match_state.hpp` (or wherever `MatchState` is declared). If it differs, use `decltype(MatchState::team_scores)`.

### `src/unbound/server/game_host.cpp`

- In `matchStateChangedSinceBroadcast`, add `|| match.team_scores != m_last_broadcast_scores`.
- In `tick`, next to `m_last_broadcast_lines = ...`, add `m_last_broadcast_scores = m_server.match().team_scores;`.
- The comment above the else branch's `if (matchStateChangedSinceBroadcast())` lists the score change too.

Nothing else changes:
- the cadence broadcast;
- the wire format, so there is no snapshot or protocol version bump;
- the client.

Cost: one extra `k_match_state` datagram per score change, plus one on the first tick after a mode change when the starting scores differ from the zeros last recorded. With the `flag_hold_score` presets that is at most one per second per scoring team.

### `tests/loopback/tdm_lives_test.cc`

This closes the issue's harness side.
- Delete the line `// ISSUE 26-12-12-01 scores read from the host view: a joiner's team_scores lagged`.
- After `ASSERT_TRUE(h->waitFor(*a, bodiless)) << h->dump(*a);` that follows the wait for the host's `team_scores[2] == 0`, add:

```cpp
    EXPECT_TRUE(h->waitFor(*a, [](SessionView const& v) { return v.match.team_scores[2] == 0; },
                           1s))
        << "the joiner's score row trails the host's by the link delay only\n"
        << h->dump(*a);
```

1 s is half the cadence period. Before this plan the wait passes only when a cadence send falls inside it, so the harness line is a smoke and not the regression test; the regression test is the tester's `GameHostTest` below.

### Blast radius

- `game_host.hpp`: 67 rdeps, private member only.
- 3 files changed in 2 packages: `src/unbound/server` and `tests/loopback`.
- About 10–20 coder turns.

### Derived data

None. There is no wire, snapshot or kernel change, and STATUS's version block is untouched.

## Acceptance criteria

1. `matchStateChangedSinceBroadcast` holds whenever `m_server.match().team_scores` differs from what the last `k_match_state` broadcast carried. Its header comment says so.
2. The new `GameHostTest` case below passes, and `InTdmNoKMatchStateArrivesBetweenCadenceSends` and `AJoinerHearsSuddenDeathOnKMatchStateAtOnce` still pass.
3. `tdm_lives_test` asserts the joiner's view reaches `team_scores[2] == 0` within 1 s, and carries no `ISSUE 26-12-12-01` line.
4. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass. The orchestrator deletes the issue file at merge.

## Test contract

The tester's, in `src/unbound/server/game_host_test.cc`, through the public API and the joiner's wire stream (the `TestClient`/`pumpClient` or `WireShootout` helpers already there):

- **Score change reaches the joiner at once (new).**
  - Setup: a TDM host with `warmup_s = 0`, the host on team 1 and a joiner on team 2 (`handshakeWithTeamPick`), live.
  - Advance until a cadence send has just passed: the tick right after `m_ticks_since_start % k_roster_rebroadcast_ticks == 0`, judged from the joiner's `match_state` arrival ticks.
  - Then make one team's score change: the joiner's body dies by `killAgent`, if the test API reaches it, or a suicide request from the joiner.
  - Within 3 ticks of the host's `matchState().team_scores` changing, the joiner's last received `k_match_state` carries the same `team_scores`, and that is well before the next cadence send.
- **No score change, no extra send:** the existing `InTdmNoKMatchStateArrivesBetweenCadenceSends` covers it. Unchanged.
- Do not test:
  - the exact tick count of the push beyond "before the next cadence send";
  - the cadence length itself;
  - the private member.

Smoke: `//tests/loopback:tdm_lives_test` with the joiner assertion above.

## Playtest steps

None added or changed. P-MOD-31's lives row on a joiner is still checked by eye with the rest of that step.

## Sequencing

1. The header member and comment, and the `.cpp` condition and bookkeeping. `bazel test //src/unbound/server/...` stays green.
2. The `tdm_lives_test.cc` edit.

## Out of scope / follow-ups

- `MatchState::queue` (the duel ladder) and `round_index` also travel only in `k_match_state`.
  - `round_index` changes with a phase flip, so it already goes out at once.
  - A queue change without a phase flip, such as a third player joining during a live duel, still waits for the cadence.
  - The next MOD harness pass (P-MOD-32, duel sets and forfeit) should check that, and add the queue to the same condition if a joiner-side assertion needs it.
- Next in line after this plan: the P-MOD-32 duel harness pass.

## Open questions

None.

## Ready checklist (planner)

- [x] Cause cited from code (game_host.cpp:1052–1058, 2373–2399), and the symptom from the probe `pa12-mod-2`.
- [x] No wire or version change; derived data none.
- [x] Existing tests that constrain the change named, and shown to still hold.
- [x] Blast radius counted (67 for `:game_host`, a private member only).
- [x] The harness budget (1 s) sits below the cadence (2 s) and is stated as a smoke, not the regression test.
- [x] Open questions empty.
