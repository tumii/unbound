Next: D4, O4

# Bugfix series 2026-12-16

Eight plans from the 12-16 playtest findings, run in two lanes:
- client/config: frame-pacing-vsync, fov-range-order, cursor-confine, launch-view-on-join
- net/sim/audio: join-flood-guard, tutorial-technique-detection, respawn-arrival-fallback, own-jet-pan

## Decisions

- D1: Lane order picked by file overlap (main.cpp, game_config.hpp, config_menu.cpp, cameras.cpp shared within the client lane); PLAN-camera-tilted-box-cache (also ready) left out, not part of the series.
- D2: frame-pacing-vsync runs without an art critic: its visible changes (greyed max_render_fps row, HUD fps colour against refresh) are not reachable in the scene viewer; the colour rule is unit-tested (fpsReference), the rest is P-PERF-18.

- D3: fov-range-order, cursor-confine, tutorial-technique-detection, respawn-arrival-fallback, own-jet-pan and launch-view-on-join ran without an art critic: the scene viewer cannot show the config menu, the tutorial or audio, and leaving the sandbox for the viewer was never granted; their visible checks went to PLAYTEST.

## Open points

- O1: The join-flood-guard worktree (`.claude/worktrees/agent-a992dbdac3503aba7`, branch merged) cannot be removed: it holds an untracked `.vscode`, likely a sandbox placeholder, which I may not delete. Also `docs/issues/.claude/.cc-writes` (sandbox-made) trips `check_docs_refs.py`; and the uncommitted `configs/rabbit.server.cfg` (admin password) fails `default_config_files_test` on main locally.
- O2: The fov-range-order worktree (`.claude/worktrees/agent-ac0f5a18aeee18fb5`, branch merged) is also left in place for the same placeholder reason as O1.
- O3: `docs/plans/PLAN-respawn-zoom-funnel.md` (your uncommitted edits) still names issue 26-10-03-07, which respawn-arrival-fallback closed.

## Plans

### frame-pacing-vsync
Deadline pacing to the cap, vsync paces alone, cap ceiling 1000 and default 240, HUD fps coloured against refresh under vsync, cap row greyed under vsync. One round (stale comment), no critic (D2).
MERGED 7367157b0, 1058+2 unit tests, 23 smoke.
Checklist: STATUS unchanged (no summary line on pacing); status/presentation touched: frame pacing bullet; issues touched: 26-12-16-01 capture uncapped under vsync; PLAYTEST touched: P-PERF-08 rewritten, P-PERF-18 added; KEYS unchanged: no binding; MAP touched: frame_pacing.hpp; plan deleted; worktree removed; no journals.

### join-flood-guard
Per (address, port) admission limit 3 per 10 s, GameHost version-refusal count, dedicated server `[serve] net` line per window. One contract-gap round (Doxygen) plus a Windows guard in the smoke test.
MERGED 9a99be352, 1059 unit, 24 smoke.
Checklist: STATUS unchanged; status/network touched: join flood guard bullet; issues touched: 26-12-16-02 listen-host net line and rx overflow; PLAYTEST touched: P-NET-57 added; KEYS unchanged; MAP touched: session net_stats; plan deleted; worktree left (O1); no journals.

### tutorial-technique-detection
Technique latch clears after 0.5 s grounded outside the lesson zone; the pipe hole zone spans the whole pipe.
MERGED aef0ff540.
Checklist: status/modes touched: tutorial bullet; issues unchanged; PLAYTEST touched: leg A line, P-MOD-98 added; KEYS, MAP unchanged; plan deleted; worktree removed.

### respawn-arrival-fallback
Spawn screen opens after 2 s when the re-spawned body never arrives; closed issue 26-10-03-07.
MERGED bf4b4105c.
Checklist: status/presentation touched: respawn arrival fallback bullet; issues: 26-10-03-07 closed, no dangling link; PLAYTEST, KEYS, MAP unchanged; plan deleted; worktree removed.

### fov-range-order
The menu pushes the FOV trio into order; a game save warns when it is out of order. Main merged into the branch before landing.
MERGED b415e2cde, 1060 unit, 24 smoke.
Checklist: status/config touched: FOV trio bullet; PLAYTEST touched: P-CFG-61; MAP touched: fov_order.hpp; KEYS unchanged; plan deleted; worktree left (O2).

### cursor-confine
Fullscreen and borderless confine the cursor.
MERGED 29a61eaae, 1061 unit, 24 smoke.
Checklist: status/presentation touched: cursor confinement bullet; PLAYTEST touched: P-WIN-19; KEYS, MAP unchanged; plan deleted; worktree removed.

### own-jet-pan
The own jet is panned by its exhaust (at most 0.5); own loops play at gain 1 without Doppler; a near-field pan fade of 3 m. One Doxygen-only round (horizontal bearing) plus two tester follow-up tests for the gain-1 cap steal.
MERGED 435ccba1e, 1061 unit, 24 smoke.
Checklist: status/presentation touched: near-field and own-loop placement bullet; PLAYTEST touched: P-AUD-21; KEYS, MAP, issues unchanged; plan deleted; worktree removed.

### launch-view-on-join
A joined client enters its configured first or third person view once the session gives a free heading; the startup mouselook block in main is gone. No fix round.
MERGED 5902a35a3, 1061 unit, 24 smoke.
Checklist: status/presentation touched: launch view bullet; PLAYTEST unchanged (plan names none); KEYS, MAP unchanged; plan deleted; worktree removed.

## Points of attention
- Every merge gate showed one local unit failure (`default_config_files_test`), caused by the uncommitted `configs/rabbit.server.cfg`; smoke was run separately each time.
- No art critic ran in the whole series (D3); the plans' visible checks sit in PLAYTEST.
- Testers often closed header gaps with follow-up tests worth having (the gain-1 cap steal); contract-gap rounds stayed cheap.
