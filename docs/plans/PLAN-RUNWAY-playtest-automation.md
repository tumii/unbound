# PLAN-RUNWAY-playtest-automation: move playtest steps to machines, the series

Status: runway (not implementable; no coder reads this as a task)
Backlog source: developer request in an orchestrator session; the findings are `docs/reports/2026-12-11-playtest-triage.md`, per-step routes in `docs/reports/2026-12-11-playtest-triage-tables.md`.
Owner: planner + developer.

This file hands the playtest-automation work from one planner session to the next and tells the orchestrator when to ask for the next piece.
A piece becomes its own `PLAN-<slug>.md` in the template's shape; this file shrinks as pieces land.

## Goal of the series

`docs/PLAYTEST.md` holds 842 steps and grows faster than a human can play it. About 590 of them have a criterion a machine could check.
The series builds the checks, converts the steps that become checkable and deletes them, so the list keeps only what a human must see (feel, taste, motion at frame rate, real hardware, a real link, sound), short enough that a developer session clears a section.
Out of the series: a Windows CI runner (the Windows steps stay human).

The playtest rules this series serves are in `docs/ORCHESTRATION.md` ("PLAYTEST.md"); the orchestrator applies them at every merge from now on, independent of these pieces.

## Order

Pieces in the order the planner should take them; the first two are small and stop the regrowth, the rest pay off by step count.

| Piece | What | Steps it unlocks (triage estimate) | Size | Depends on |
|---|---|---|---|---|
| PA-1 | PLAYTEST check in the merge gate | stops setup rot; finds about half of the ~100 partial rewrites | small, Python | none |
| PA-2 | `scene_trace` expectations | about 100 (MOV, WPN, map traversal) | small to medium | none |
| PA-3 | Loopback multi-client harness, with network impairment | about 85 | large, split in a/b | none |
| PA-4 | Soak runs on the impaired harness | about 11 | medium | PA-3a |
| PA-5 | Browser and JS harness | about 45 | medium | none |
| PA-6 | `scene_viewer` staging gaps | about 22 | medium, several small plans | none |
| PA-7 | Perf baselines with thresholds, discrete GPU and iGPU | about 20 | medium | none |
| PA-8 | Two-process smoke and launcher flags | about 9 | small | none |
| PA-9 | Packaging job in the Docker image | 4 | small | none |
| PA-10 | Audio render to WAV | about 6 | medium | none |
| PA-11 | Capture output checks | about 4 | small | none |
| PA-12 | Conversion passes per area | all of the above | one small plan per area and tool | each tool |

## Pieces

### PA-1 PLAYTEST check

Done: `check_docs_refs.py --check` runs the PLAYTEST pass (`scripts/playtest_check.py`). Recount: every `./play` flag in PLAYTEST exists; 8 unknown `key = value` keys, 7 of them map-JSON fields and `dev_blast_push_t2` on a branch-only step; mode words include preset names (`rabbit`, `one_flag`, `ftdm`, `keycaps`?) that a check must accept. Low value until the list regrows. Follow-ups for a later small plan:
- config keys in `key = value` against `configs/default.*.cfg`, with an exemption list for map-JSON and HUD-element fields (17 false keys today);
- `./play` flags against `src/unbound/app/cli_args.cpp`;
- mode names after `/mode` and `/map <map> <mode>` against `commandModeNames()`;
- judge and decide questions without an `ISSUE` link (about 67 lines; needs the developer's pass, triage O3).

### PA-2 `scene_trace` expectations

Done: `# expect:` lines, `scene_trace --expect`, `scene_trace_test` (`docs/status/maps.md`, scene viewer bullet). Follow-ups for the PA-12 route (a) pass:
- a scene where an agent steps onto an already armed mine (P-WPN-02 keeps that clause);
- a `first(death[...])` band on `trace_g_aim_lead` for the kill time (P-REP-19 keeps it);
- `run_scene_test.sh` accepts a script whose prose mentions `--expect ` without passing it (ISSUE 26-12-11-87).

### PA-3 Loopback multi-client harness

The step class that most needs two humans: what a joiner sees, what a second client sees of a first, warmup and ready flows, map changes, votes, kill-cam and spectate on a remote.
Many `game_host_*_test.cc` tests already run a host and joiners over loopback (`src/unbound/testing/net_test_util.hpp`), but they assert server state, not what each client presents.
- **PA-3a, the harness**: done (`tests/loopback`, `docs/status/network.md`). Follow-ups: the host-side spawn retry (ISSUE 26-12-11-90); a test-side trigger for server lines other than `/vote`.
- **PA-3b, UI input**: injected key and mouse input into the shell's routing and the ImGui screens (spawn screen, loadout screen, map screen, escape menu, chat field), so screen flows are testable without a window; the screen-state half of the funnel, shell, tutorial and replay-key steps.
In process only, because the shim models delay and loss; real sockets are PA-8's job.
These are functional tests, not unit tests: they may take seconds each. They run in the normal suite (tagged `large`), because a converted step is only retired while its test keeps guarding it.

### PA-4 Soak runs

On the PA-3a harness and its shim: soak runs of a few minutes of bot play that count snap-backs (correction magnitude over a bound), freezes (no new snapshot for longer than a bound), decode failures and resends, with thresholds. Runs of minutes are tagged `manual` and run by the orchestrator after merges that touch the net code.
Converts the NET real-link group (P-NET-24..33 style "smooth on a real link") and the audio-under-loss steps to soak results; one human real-link step per release stays.
The net plans in `docs/plans/` (adaptive resend, correction blending, own reconcile) need the same measurements; the planner checks whether one of them already brings a shim and shares it.

### PA-5 Browser and JS harness

About 45 steps live in the `--configure` page, the info page and the map editor, and the editor's JS has no tests at all (ISSUE 26-09-13-12, ISSUE 26-10-28-03).
- Logic: the editor and page scripts under QuickJS, hermetic (developer: a standalone tool that tests and scripts call, never linked into a unit test). PA-5a, the syntax check of every page script: done (`tools/js_check`). PA-5b, the editor's logic tests on the stock `qjs` interpreter, with a round trip over every shipped map source and three save fixes: done (`js_test` macro, `docs/status/maps.md`). PA-5c, the headless browser half (editor DOM, ISSUE 26-09-13-12 item (a) after PA-5b), needs a browser download, so it runs in a developer session.
- DOM and pictures: a headless browser (Playwright with Chromium or Firefox) driving the served page, with scripted clicks, DOM assertions and screenshots for the art critic. Not in the Bazel graph: a script tagged `manual`, run by the orchestrator after merges that touch the pages.
Converts the CFG browser steps (loadouts, host tab, arm picker, route viewer, setup wizard), the info page order and the map-editor round trips.

### PA-6 `scene_viewer` staging gaps

Steps marked "unphotographed: the scene viewer cannot ..." each name a missing staging flag. Group them into small plans:
- match summary screen and highlight screen; map-change panel; FFA score and flag column; role tags; spot pings;
- hit marker, including the blocked marker: done (`--hit-marker`, ISSUE 26-12-11-91 for the look);
- ImGui popups (the loadout combo open), the funnel role step, the map-load progress box;
- tutorial phase staging (a tutorial step with its dialog), an energy override for full-lean flight, a mid-run 2D/3D swap, a render with culling off for an edge diff.
Also correct the stale "cannot" notes the triage found (the viewer has `--knowledge`, `--scoreboard`, `--backend 2d`, the player's own palette, VGS role pages).
The Docker dev image (`tools/docker/run.sh`) renders on lavapipe without a display; the planner checks whether that lets the orchestrator shoot batches inside an unattended run, which today needs a session that can leave the sandbox.

### PA-7 Perf baselines

`tools/bench` (scenarios, `--compare`, `compare.py`) and `tools/profile.sh` exist and are run by hand, once per perf plan, and every perf plan added its own before/after step.
- A `tools/perf_gate.sh <machine>` that runs the bench scenarios a fixed number of times, compares against stored baselines with `compare.py`, and fails on a regression beyond a threshold per scope.
- Baselines for the developer's machine on both of its GPUs: the discrete RX 7700 XT and the Ryzen's integrated Radeon 610M (the "iGPU machine" and "target machine" of the PERF steps). Both are RADV; `MESA_VK_DEVICE_SELECT=1002:164e MESA_VK_DEVICE_SELECT_FORCE_DEFAULT_DEVICE=1` makes Vulkan enumerate only the iGPU, so SDL's device pick lands on it (checked with `vulkaninfo --summary`). The baselines live in the repo; the orchestrator refreshes one, with the developer's go, after a merge that changes performance on purpose.
- `tools/bench` measures the client's CPU work only. The GPU steps read the F3 profile panel (`render.gpu`, `render.passes`, `render.agents`, `render.world`), so the plan adds a headless way to dump those means over a fixed frame count of a staged scene (a `scene_viewer` or client flag).
- The sandbox hides `/dev/dri`: the gate runs outside it, or in the Docker image with `--gpu` and the same Mesa variables.
- The orchestrator runs it after merges that touch render, sync or the server tick, and weekly; the iGPU and target-machine steps become one periodic run on that machine instead of a step per plan.
- `profile.sh` symbol and frame-pointer checks (perf, valgrind) as a smoke run in the same script.

### PA-8 Two-process smoke

A smoke test that starts `./play --serve` (headless already) and one or two clients against it, and checks stdout lines, exit codes and files on disk: version refusal, `--configure` and launcher flags, replay recording on both sides, dedicated-server commands.
Clients need a renderer. Developer's decision: the real client in `render_mode = 2d` (SDL_Renderer) on SDL's offscreen video driver with dummy audio, on the host; no GPU, no Docker, no new client mode. A client stops by itself after `--profile-out D --profile-seconds N` (`main.cpp`). 3D client paths stay out of PA-8. Planned: `PLAN-pa8-two-process-smoke.md`. Left for later: anything that needs a spawned client (no input path without a window) and the version refusal (P-NET-50, needs a second version).

### PA-9 Packaging job

`tools/package-linux.sh` builds the tarball; a job in the Docker image unpacks it in a clean directory and runs `--version`, a `--serve` start and a map load, and checks the tarball's layout (maps, configs, README). Converts the Linux packaging steps of the WIN section.

### PA-10 Audio render to WAV

`src/unbound/audio` mixes on the sound thread (`SoundMixer`, `sound_cues`, `spatial`, `synth`). An offline render of a scripted scene or a replay's sound events to WAV, with checks: a cue fires on its event, level bands by distance, no clipping, voice budget respected.
What a human hears (placement, Doppler feel, tone) stays human.

### PA-11 Capture output checks

For the advent videos and clip tools: sample frames and audio levels of `tools/capture` and `tools/clip_edit` output (ffmpeg), check brightness, black frames, audio sync and length, and hand sampled frames to the art critic. The judgment of a finished video stays human.

### PA-12 Conversion passes

Each tool unlocks steps only when they are converted. After a tool lands, one small plan per area takes the tables' steps for that route, writes the tests, scenes or expectations, and lists the steps to delete; the orchestrator deletes them at merge.
Also without new tooling, right away:
- route (d) in the tables: about 100 steps whose criterion fits an existing module's tests, usually one extra case each;
- route (b): about 250 visual steps whose scene script exists; an art-critic pass that approves the current scene batch retires such a step outright.

## Decisions taken

- Expectations live in the scene script (PA-2).
- The multi-client harness runs in process, with a seeded impairment shim; its tests may be slow and run in the suite (PA-3, PA-4).
- The browser harness is a `manual` script the orchestrator runs, not part of the Bazel graph (PA-5).
- Perf baselines: the developer's machine, discrete GPU and iGPU, selected through Mesa (PA-7).
- Two-process smoke clients run 2D on SDL's offscreen driver, not on lavapipe and not in a windowless mode (PA-8).
- An art-critic approval of the scene batch retires a visual step (PA-12).
- The CPU perf gate judges means only (10 % / 50 us, 3 runs); p99 hitches do not fail it (PA-7a, planner decision on probe data, developer may revisit).
- The two-process smoke tests run in the normal suite (`size = "large"`), not in a separate stage (PA-8, planner decision).

## Resume here

- Waiting on: the orchestrator's ping that PA-8 merged; then plan the REP route (d) pass (last State bullet), starting with a probe of the `--serve` SIGINT stop path and the `replay_info` fields.
- For the developer:
  - PA-7b: run the GPU noise measurement outside the sandbox, on the discrete GPU and the iGPU (Mesa selection in PA-7), so the plan can fix runs and thresholds.
  - PA-9: Docker session or a sandbox exception for `docker.sock`.
  - PA-5c: browser download in a developer session.
  - PA-11: needs a GPU for the capture.
  - PA-10: go-ahead to plan it (audio-only replay renderer, needs a probe first, see State).
- To check after PA-8 lands: two of its cases rest on code reading, not a probe run (local play with a bad `map_path` and `tutorial_completed = true`; the local `[load]` lines on `ubd_drop`). If its first run disagrees, the fix is in the test, not the plan's premise.
- Not filed: `perf_gate.py` does not validate a scenario's `summary.json` shape before measuring (an unclear error instead of a refusal). Low value; file it only if it bites.

## State

- Triage done; 90 steps dropped; playtest rules in `docs/ORCHESTRATION.md` and the agent files.
- PA-1 and PA-2 done; PA-12 MOV route (a) first and second passes done (dash, hover, step-up, corner-hill fall line and lock, wall lock by look direction; left for a later MOV pass: step-up at walk and skiing in, no sink while braking from a ski, the hill drop with speed over the edge, a lock formed while moving). PA-3a done (`tests/loopback`; follow-up ISSUE 26-12-11-90); PA-6 hit-marker staging done. PA-12 route (d) passes done: TDM lives (P-MOD-31/50, with the joiner score push), duel ladder (P-MOD-32). PA-4 planned (`PLAN-pa4-soak.md`: view-side soak with snap, freeze, stall and tick bounds; decode-failure and resend counts need a `SessionView` field, a follow-up). PA-4 and PA-5a done. PA-5b done (probes `pa5b-js-1`/`-2` found that the editor's save rounds `z_step_mm`, drops the fade pair and rewrites `top_scale`, fixed there). PA-12 MOD scoring pass planned (`PLAN-pa12-mod-scoring.md`, probes `pa12-score-1`/`-2`: spot-line facts and turret line, role points kept through intermission; retires P-MOD-36/73/83/98, rewrites P-MOD-72 to the minimap check). PA-12 MOD roster pass planned (`PLAN-pa12-mod-roster.md`, probes `pa12-host-1`/`-2`: promotion body test; P-MOD-92 and -94 retired, -94's premise impossible; P-MOD-64 cut to the client's intermission text). PA-12 MOD rules pass planned (`PLAN-pa12-mod-rules.md`, probes `pa12-rules-1`/`-2`: respawn flag drop, restart keeps a stored setting unapplied, tdm-to-roam flags; retires P-MOD-05, -76, -79, -81, -86). PA-12 MOD tutorial pass planned (`PLAN-pa12-mod-tutorial.md`, probe `pa12-tut-1`: switch after a grant or booth sticks, "box" wording, the 2D wheel zoom through cameras and `applyZoom`; retires P-MOD-10, -18, -39, -74, -75, cuts P-MOD-87 to the 720p popup fit). PA-12 MOD loopback pass planned (`PLAN-pa12-mod-loopback.md`, probe `pa12-loop-1`: bot suit and team through rebuilds, an internal map through `map_path`; retires P-MOD-04, -09, -44, -60, -61, cuts P-MOD-97 to the host's 3D start, which sits in `main`). The MOD route (d) passes have all landed. PA-8 with a coder (`PLAN-pa8-two-process-smoke.md`, probes `pa8-2p-1`/`-2`: serve and 2D join, server full, replay files, exit-1 paths; spawned-client checks need a scripted client input, a follow-up next to PA-3b). PA-7a done (`tools/bench/perf_gate.py`, means only at 10 % / 50 us because bench p99 is noise at any affordable run count; `dev` baseline in `tools/bench/baselines/dev`; run rule in `docs/ORCHESTRATION.md`). PA-7b (GPU half) needs a noise measurement outside the sandbox on the developer's machine. After that: PA-5c (developer session).
- Blocked on the sandbox (developer session or a sandbox exception): PA-9 needs Docker (`docker.sock` refuses the sandbox), PA-7b needs `/dev/dri`, PA-5c needs a browser download. PA-11 needs a capture, and a capture renders 3D, which needs a GPU.
- PA-10 found: `SoundMixer::renderChunk` (`audio/sound_mixer.hpp`) already mixes offline, and `app/capture_audio.hpp` writes WAV, but only inside a capture, which forces 3D. PA-10 is therefore an audio-only replay renderer that reuses those two. It reaches into the app's presentation pipeline, so its plan needs a probe of how a replay becomes `SoundEvent`s without a renderer.
- PA-12 route (d), still open by area (steps whose triage route includes (d) and that are still in PLAYTEST): MOD 17, CFG 12, NET 9, WPN 8, REP 8, REN 7, MAP 5, MOV 3, HUD 3, SHELL 2, FUNNEL 2, AUD 2, ARM 2, VIS 1. Most CFG and WPN rows are "covered except the browser or ImGui half", so their payoff waits for PA-5c and PA-3b. Next route (d) pass, after PA-8 merges: REP. It extends `tests/two_process` with `//src/unbound/replay:replay_info` runs on the server and client files PA-8's `serve_join_test` already writes. That covers P-REP-02's file bullets: no truncation, `orphan_deltas` 0, the client file's `world_key`/`world_delta` and `viewer`, and a `--serve` stopped by SIGINT leaving a readable file of the right duration (the SIGINT path needs a probe). P-REP-01's growth and F9 bullets and P-REP-10/-13 need recording in `LoopbackHarness` (`HostSpec` has no recording today), so they come later.
