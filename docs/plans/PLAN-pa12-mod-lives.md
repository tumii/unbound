# PLAN-pa12-mod-lives: TDM team lives on the loopback harness (P-MOD-31, P-MOD-50)

Status: ready
Pair: low (three small edits to the harness plus one test file that a probe already ran green 3 of 3; no sim, wire or threading change)
Backlog source: `docs/plans/PLAN-RUNWAY-playtest-automation.md`, piece PA-12, the first conversion onto the PA-3a harness. Triage rows: P-MOD-31 "(d) loopback lives + (b) 'No lives left' panel" and P-MOD-50 "(d) loopback rejoin at 0 lives" (`docs/reports/2026-12-11-playtest-triage-tables.md:864,869`).
Concept sources: none. The rules are the code's (`rulesFor(k_tdm)`, `rules/spawn_gate`).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

P-MOD-31 and P-MOD-50 need a human, a listen host and two or three clients to check the TDM lives rule. This plan runs the same flow through the app's own thread mains on the loopback harness:
- a warmup death is free;
- every team starts live with `score_limit` lives;
- a live death costs the team one life;
- at 0 lives a team takes no new bodies, but the other team does;
- the last body of a team at 0 lives dying ends the match for the other team.

What stays human: the lives row and the funnel panel's look, and the client-side banner and clock.

## Scope

- In:
  - `HostSpec::rule_overlay` in `tests/loopback/loopback_harness.{hpp,cpp}`, a rule-settings overlay over `rulesFor(mode)`;
  - `tests/loopback/tdm_lives_test.cc` with its BUILD target;
  - the PLAYTEST edits below.
- Out:
  - Any game code.
  - The other MOD (d)/(e) rows (P-MOD-32 duel sets, -33, -50's bots, -52/-53 flag lines). Later passes.
  - ISSUE 26-12-11-90 (the harness's spawn retry). This test does not time a spawn hold, so the issue does not affect it.

## Current state

- `HostSpec` (tests/loopback/loopback_harness.hpp:36–53) fixes the rules to `rulesFor(m_spec.mode)`, passed to `runHostThread` at loopback_harness.cpp:90. A test cannot set `score_limit` or `warmup_s`. TDM's defaults are 50 lives and a 10 s warmup (`unbound/game/game_mode.hpp:247–258`).
- `withRuleOverlay(ModeRules, RuleOverlay)` and `RuleOverlay` (`std::map<std::string, std::int64_t, std::less<>>`) are in `unbound/game/rule_settings.hpp:84–93`, target `//unbound/game:rule_settings`.
- `spawnRefusal` (src/unbound/rules/spawn_gate.hpp:30–47) gives `k_no_lives` when all of these hold:
  - the scoring is lives;
  - the phase is live;
  - the team has 0 lives;
  - the requester has no body.

  Its line is `"no lives left for <TEAM>"` (spawn_gate.cpp:83).
- `//tests/loopback:loopback_harness` has 2 rdeps (itself and `:loopback_harness_test`).

## Probe

`probes/pa12-mod-2/` (BASE ebbbfd8, cumulative patch over `pa12-mod-1`): the full change of this plan. Results:
- 3 of 3 runs pass, 9.9 s each.
- `loopback_harness_test` still passes.

Round 1 (`pa12-mod-1`) failed only because it asked for a respawn before the dead player's own view had dropped the body: `spawn` saw the old body and returned at once. The `bodiless` waits fix that, and the plan keeps them.

A joiner's own `match.team_scores` lags the host's: alpha's view read `2,2` with 3 deaths while the host read `2,0`. The test therefore reads scores from the host's view (player 0) only. See follow-ups.

## Design

### 1. `tests/loopback/loopback_harness.hpp`

- `#include "unbound/game/rule_settings.hpp"`.
- In `HostSpec`, after `mode`:

```cpp
    /// Rule settings applied over rulesFor(mode) with withRuleOverlay (key -> value, each within
    ///   its k_rule_settings range); empty = the mode's defaults.
    RuleOverlay rule_overlay;
```

### 2. `tests/loopback/loopback_harness.cpp`

The `runHostThread` argument `rulesFor(m_spec.mode)` becomes `withRuleOverlay(rulesFor(m_spec.mode), m_spec.rule_overlay)`.

### 3. `tests/loopback/BUILD.bazel`

- `:loopback_harness` gains the dep `//unbound/game:rule_settings`.
- New target:

```
cc_test(
    name = "tdm_lives_test",
    size = "large",
    srcs = ["tdm_lives_test.cc"],
    tags = ["requires-network"],
    deps = [
        ":loopback_harness",
        "//src/unbound/shell:session_datums",
        "//src/unbound/world:chat",
        "//unbound/common:suit",
        "//unbound/game:game_mode",
        "//unbound/game:loadout",
        "//unbound/game:match_event",
        "//unbound/game:match_phase",
        "@googletest//:gtest",
        "@googletest//:gtest_main",
    ],
)
```

### 4. `tests/loopback/tdm_lives_test.cc`

This file is the conversion itself, so the coder writes it (as the scene scripts of the MOV passes were the coder's).

Take it from `probes/pa12-mod-2/probe.patch` (the `tdm_lives_test.cc` hunk), with two changes:
- delete the three `std::printf("PROBE ...")` lines and the `<cstdio>` include;
- name the test `TdmLivesTest.WarmupIsFreeLivesFallInLiveAndZeroLivesRefusesTheTeam`, as it is.

Its flow, as a check list for the reviewer:
1. The host spec is TDM with `score_limit 2`, `warmup_s 5`, `time_limit_s 300`. The test skips on `std::runtime_error`.
2. The host is on team 1. Alpha and bravo are on team 2. All three are medium.
3. Warmup: alpha suicides, waits until bodiless and respawns. Both teams' lives are still equal.
4. Everyone `/ready`s; the match goes live within 20 s, with host scores `2,2`.
5. Alpha suicides: the host shows team 2 at 1. Alpha waits until bodiless and respawns. The match is still live, `round_index` unchanged, and team 1 still at 2.
6. Alpha suicides again: the host shows team 2 at 0. Alpha waits until bodiless. `spawn(..., 2s)` is false, and alpha's chat has `no lives left for`. The match is still live, because bravo lives.
7. A new joiner, charlie, picks team 2: `spawn` is false and its chat has `no lives left for`. Charlie picks team 1: `spawn` is true.
8. Bravo suicides: the host reaches intermission, and a `k_match_end` event has `winner_team == 1`.

Scores are read from the host's view only (see Probe).

### Blast radius

- The 3 files under `tests/loopback/` have 2 rdeps.
- `tests/` is outside the checked dependency graph.
- Size: 4 files, 1 package, about 15–25 coder turns.

### Derived data

None.

## Acceptance criteria

1. `HostSpec::rule_overlay` exists with the Doxygen above, and the harness passes `withRuleOverlay(rulesFor(mode), rule_overlay)` to the host.
2. `//tests/loopback:tdm_lives_test` passes. It follows steps 1–8 above, has no `PROBE` printf, and reads scores from view 0 only.
3. `//tests/loopback:loopback_harness_test` still passes.
4. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`HostSpec::rule_overlay` (the tester's, in `loopback_harness_test.cc`):
- An overlay `{"score_limit", 3}` on TDM: once the match is live (`/ready` from the host, alone on team 1), the host's `match.team_scores[1]` is 3. That shows the overlay reaches the host and that it differs from the default.
- An empty overlay: covered by the existing harness tests. Not repeated.
- An overlay value out of its row's range breaks a precondition of `withRuleOverlay` and is not tested.

Smoke: `tdm_lives_test` itself.

Do not test:
- TDM's default lives or warmup length (tuning);
- the exact spawn and connect times;
- a joiner's own `team_scores` (it lags; see follow-ups).

## Playtest steps

None added. Edits in `docs/PLAYTEST.md`:
- **P-MOD-31:**
  - Keep the setup line.
  - Replace the rest of the main bullet with: "The rule (warmup deaths free, lives from score_limit at go-live, a live death costs one, no body at 0 lives, last body's death ends the match) is in `tests/loopback/tdm_lives_test.cc`. Check by eye: at 0 lives the funnel shows 'No lives left: watching until the match ends', and the spawn button does nothing."
  - Keep the "Locally, after go-live..." bullet: client banner, clock, bots not respawning, the lives row at 1280x720 and 1920x1080.
- **P-MOD-50:** delete the step. The host sees a reconnect as a fresh joiner (a new connection, no body), which `tdm_lives_test` covers with charlie: refused on the team at 0 lives, spawned on the other team.

## Sequencing

1. `rule_overlay` in the header, the `.cpp` call and the BUILD dep. Builds alone; `loopback_harness_test` stays green.
2. `tdm_lives_test.cc` and its BUILD target.
3. The PLAYTEST edits (the orchestrator's at merge, from this section).

## Out of scope / follow-ups

- **Finding for the orchestrator to file as an issue:** a joining client's `SessionView::match.team_scores` lagged the host's in the probe.
  - Alpha read `2,2` after its third death (once its own view had dropped the body), while the host read `2,0`.
  - This may be a real defect in the joiner's lives row (P-MOD-31's row on a joiner), or only a delay in a match message the client receives.
  - Not established. A later harness case can check whether a joiner's view ever reaches `team_scores[2] == 0` within a budget.
- **Next MOD harness passes:**
  - P-MOD-32: duel sets, forfeit and map limit, with 3 players;
  - P-MOD-33: the CTF warmup flag;
  - P-MOD-52/-53: flag event lines, which need scripted flag movement through `play`.
- **Other runway pieces still open:** PA-3b (the shell part of the dump), PA-4 (soak).

## Open questions

None.

## Ready checklist (planner)

- [x] Every claim sourced (harness header, rule_settings.hpp, spawn_gate, game_mode.hpp).
- [x] The test ran green 3 of 3 through the prober (`probes/pa12-mod-2`, BASE ebbbfd8). The round-1 failure is explained and the fix is in the file.
- [x] Assertions use relations (host scores vs `score_limit` 2 set in the test's own spec) and the documented refusal line.
- [x] PLAYTEST edits name what stays human.
- [x] No dependency rule touched; blast radius 2.
