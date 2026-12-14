# PLAN-RUNWAY-playtest-automation: move playtest steps to machines, the series

Status: runway (not implementable; no coder reads this as a task)
Backlog source: the findings are `docs/reports/2026-12-11-playtest-triage.md`, per-step routes in `docs/reports/2026-12-11-playtest-triage-tables.md`.
Owner: planner + developer.

A piece becomes its own `PLAN-<slug>.md` in the template's shape.

## Goal of the series

`docs/PLAYTEST.md` grows faster than a human can play it; most steps have a criterion a machine could check.
The series builds the checks, converts the steps that become checkable and deletes them, so the list keeps only what a human must see (feel, taste, motion at frame rate, real hardware, a real link, sound).
Out of the series: a Windows CI runner. The playtest rules the series serves are in `docs/ORCHESTRATION.md` ("PLAYTEST.md").

## Landed

The PLAYTEST pass of `check_docs_refs.py` (`scripts/playtest_check.py`, PA-1); `scene_trace --expect` and `scene_trace_test` (PA-2); the loopback harness `tests/loopback` with `ImpairRelay` (PA-3a); soak runs on it (PA-4); `tools/js_check` and the `js_test` macro with the map editor's logic tests (PA-5a, PA-5b); `--hit-marker` staging (PA-6, part); `tools/bench/perf_gate.py` with CPU and render baselines `dev`, `dev-dgpu`, `dev-igpu` (PA-7a, PA-7b); the two-process smoke `tests/two_process` (PA-8); the PA-12 MOV route (a) passes and every MOD route (d) pass. Current state in `docs/status/maps.md`, `docs/status/network.md` and `docs/ORCHESTRATION.md` (perf gate run rule).

## Pieces left

### PA-1 follow-ups (one small plan, low value until the list regrows)

- config keys in `key = value` against `configs/default.*.cfg`, with an exemption list for map-JSON and HUD-element fields;
- `./play` flags against `src/unbound/app/cli_args.cpp`;
- mode names after `/mode` and `/map <map> <mode>` against `commandModeNames()` (accepting preset names such as `rabbit`, `one_flag`, `ftdm`);
- judge and decide questions without an `ISSUE` link (about 67 lines; needs the developer's pass, triage O3).

### PA-2 follow-ups (with the next MOV pass)

- a scene where an agent steps onto an already armed mine (P-WPN-02 keeps that clause);
- a `first(death[...])` band on `trace_g_aim_lead` for the kill time (P-REP-19);
- ISSUE 26-12-11-87 (`run_scene_test.sh` accepts a script whose prose mentions `--expect ` without passing it).
- MOV route (a) leftovers: step-up at walk and skiing in, no sink while braking from a ski, the hill drop with speed over the edge, a lock formed while moving.

### PA-3 follow-ups

- ISSUE 26-12-11-90 (host-side spawn retry); a test-side trigger for server lines other than `/vote`; recording in `LoopbackHarness` (`HostSpec` has none).
- **PA-3b, UI input:** injected key and mouse input into the shell's routing and the ImGui screens (spawn, loadout, map screen, escape menu, chat field), so screen flows are testable without a window; also the spawned-client checks of the two-process smoke need a scripted client input. In process only; tests tagged `large`, run in the normal suite.

### PA-4 follow-up

Decode-failure and resend counts need a `SessionView` field.

### PA-5c Headless browser

Playwright (Chromium or Firefox) driving the served page: scripted clicks, DOM assertions, screenshots for the art critic. A `manual` script, not in the Bazel graph, run by the orchestrator after merges that touch the pages. Converts the CFG browser steps (loadouts, host tab, arm picker, route viewer, setup wizard), the info page order and the map-editor DOM (ISSUE 26-09-13-12 item (a)). Blocked: needs a browser download, so a developer session.

### PA-6 `scene_viewer` staging gaps

Steps marked "unphotographed: the scene viewer cannot ..." each name a missing flag. Small plans for:
- match summary and highlight screens; map-change panel; FFA score and flag column; role tags; spot pings;
- ImGui popups (the loadout combo open), the funnel role step, the map-load progress box;
- tutorial phase staging, an energy override for full-lean flight, a mid-run 2D/3D swap, a render with culling off.
Also correct stale "cannot" notes (the viewer has `--knowledge`, `--scoreboard`, `--backend 2d`, the player's own palette, VGS role pages).
Check whether the Docker dev image (`tools/docker/run.sh`, lavapipe without a display) lets the orchestrator shoot batches in an unattended run.

### PA-9 Packaging job

A job in the Docker image unpacks `tools/package-linux.sh`'s tarball in a clean directory, runs `--version`, a `--serve` start and a map load, and checks the layout (maps, configs, README). Blocked: `docker.sock` refuses the sandbox (developer session or a sandbox exception).

### PA-10 Audio render to WAV

`SoundMixer::renderChunk` (`audio/sound_mixer.hpp`) already mixes offline and `app/capture_audio.hpp` writes WAV, but only inside a capture, which forces 3D. So PA-10 is an audio-only replay renderer reusing both; its plan needs a probe of how a replay becomes `SoundEvent`s without a renderer. Checks: a cue fires on its event, level bands by distance, no clipping, voice budget. Waits for the developer's go-ahead.

### PA-11 Capture output checks

Sample frames and audio levels of `tools/capture` and `tools/clip_edit` output (ffmpeg): brightness, black frames, audio sync and length; sampled frames to the art critic. Needs a GPU for the capture.

### PA-12 Conversion passes

One small plan per area and tool lists the steps it retires; the orchestrator deletes them at merge.
- Next: the REP route (d) pass. It extends `tests/two_process` with `//src/unbound/replay:replay_info` runs on the server and client files `serve_join_test` writes: P-REP-02's file bullets (no truncation, `orphan_deltas` 0, the client file's `world_key`/`world_delta` and `viewer`), and a `--serve` stopped by SIGINT leaving a readable file of the right duration. Start with a probe of the SIGINT stop path and the `replay_info` fields. P-REP-01's growth and F9 bullets and P-REP-10/-13 wait for recording in `LoopbackHarness`.
- Route (d) still open by area (triage count): CFG 12, NET 9, WPN 8, REP 8, REN 7, MAP 5, MOV 3, HUD 3, SHELL 2, FUNNEL 2, AUD 2, ARM 2, VIS 1. Most CFG and WPN rows wait for PA-5c and PA-3b.
- Route (b): visual steps whose scene script exists; an art-critic pass approving the current scene batch retires such a step.

## Decisions that still bind

- Expectations live in the scene script.
- The multi-client harness runs in process with a seeded impairment shim; its tests may be slow and run in the suite.
- The browser harness is a `manual` script the orchestrator runs, not part of the Bazel graph.
- Two-process smoke clients run 2D on SDL's offscreen driver; they run in the normal suite (`size = "large"`).
- An art-critic approval of the scene batch retires a visual step.
- The perf gate judges means only; p99 does not fail it (developer may revisit).

## Not filed

`perf_gate.py` does not validate a scenario's `summary.json` shape before measuring. File it only if it bites.

## For the orchestrator

Run nothing from this file as a task. Wake the planner for the REP pass. For the developer: PA-9 (Docker), PA-5c (browser download), PA-11 (GPU capture), PA-10 (go-ahead).
