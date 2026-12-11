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
| PA-3 | Loopback multi-client harness | about 75 | large, split in a/b | none |
| PA-4 | Network impairment on the harness | about 11 | medium | PA-3a |
| PA-5 | Browser and JS harness | about 45 | medium | decision D3 |
| PA-6 | `scene_viewer` staging gaps | about 22 | medium, several small plans | none |
| PA-7 | Perf baselines with thresholds | about 20 | medium | decision D4 |
| PA-8 | Two-process smoke and launcher flags | about 9 | small | none |
| PA-9 | Packaging job in the Docker image | 4 | small | none |
| PA-10 | Audio render to WAV | about 6 | medium | none |
| PA-11 | Capture output checks | about 4 | small | none |
| PA-12 | Conversion passes per area | all of the above | one small plan per area and tool | each tool |

## Pieces

### PA-1 PLAYTEST check

Extend `scripts/check_docs_refs.py` (already in the merge gate, already validates `docs/issues/`) with a pass over `docs/PLAYTEST.md`, so no new gate script and no CLAUDE.md change are needed.
Checks, each an error with file and line:
- every step ID `P-<AREA>-<NN>` is unique, sits under the heading `## <AREA>` (MERC steps under COLOR, or give MERC its own heading), and every `P-...` cross-reference names an existing step;
- every `ISSUE`/issue ID named exists in `docs/issues/`;
- every repo path named exists (paths under `generated/`, `replays/`, `$TMPDIR`, `~/` and placeholders with `<...>` are exempt);
- `/force map <stem>` and `--map`/`map_path` name a listed map, never one in `maps/internal_maps.txt`; `/dev_test_map <stem>` names an internal one;
- key names in backticks or as `bind_*` exist in `docs/KEYS.md` or `configs/default.input.cfg`; chat commands are ones the command table parses (the planner finds the machine-readable list or adds one);
- the phrases "as before", "than before", "previous build", "before this plan/change" are errors.
The first run will fail on the current file: the plan's first step is the cleanup pass (the ~100 rewrites and the reorder from the report's open points O1 and O2), done by the orchestrator on the coder's error list, then the gate goes live.
Prototype: the triage's throwaway reference checker (paths, issue IDs, step references, config keys, flags, chat commands) found 27 broken references across 932 steps; its rules are a starting point, not a design.

### PA-2 `scene_trace` expectations

Today `tools/scene_viewer/scene_trace.cpp` prints a trace (`appendTrace` in `scene_runner.hpp`: agent position, velocity, armor, shield, energy, slot, ski state; projectile, deployable and flag lines; damage, death, fire, explosion, flag and block events) and checks determinism; nothing can fail on a value.
Add expectations a scene states and `scene_trace` checks, with a new exit code, and a Bazel rule that turns a scene script plus its expectations into a test.
- Expectations are bands and relations, never exact tuning values (the repo's rule that tests enforce behaviour, not numbers): "between 20 % and 30 % of armor lost", "z at 4500 ms above z at 1000 ms", "a `flag captured` event before 30 s", "no `ski_locked` between t0 and t1", "agent 1 loses a larger share than agent 0".
- Where they live (decision D1): in the scene script next to its `Correct:` comment, or in a sibling file the test rule reads.
- The scene scripts' prose `Correct:` lines that are numeric become expectations; the art-critic part of a scene stays prose.
Steps it converts: the MOV ski, landing, dash, pipe and wall-run numbers; WPN placement, refill, arming, rebound, push and reach numbers; map traversal (a heavy reaches the flag, no stop at the tunnel roof lines); route (a) in the tables.

### PA-3 Loopback multi-client harness

The step class that most needs two humans: what a joiner sees, what a second client sees of a first, warmup and ready flows, map changes, votes, kill-cam and spectate on a remote.
Many `game_host_*_test.cc` tests already run a host and joiners over loopback (`src/unbound/testing/net_test_util.hpp`), but they assert server state, not what each client presents.
- **PA-3a, the harness**: one `GameHost` plus N `ClientSession`s in one process over loopback, stepped tick by tick; per-client scripted input in the `--do` grammar of `scene_script.hpp` and typed chat; per-client dump of what the client would present (the HUD model, the active screen and funnel step, remote agents' drawn poses and items, chat and event-log lines), as text, so tests assert on it like on a `scene_trace` trace.
- **PA-3b, UI input**: injected key and mouse input into the shell's routing and the ImGui screens (spawn screen, loadout screen, map screen, escape menu, chat field), so screen flows are testable without a window; the screen-state half of the funnel, shell, tutorial and replay-key steps.
Decision D2: in-process only (deterministic, sandbox-runnable, the default) or also a process mode on real sockets (PA-8 covers the process level).

### PA-4 Network impairment

A transport shim inside the PA-3 harness: added latency, jitter, loss and reordering per direction, seeded; soak runs of a few minutes of bot play that count snap-backs (correction magnitude over a bound), freezes (no new snapshot for longer than a bound), decode failures and resends, with thresholds.
Converts the NET real-link group (P-NET-24..33 style "smooth on a real link") and the audio-under-loss steps to soak results; one human real-link step per release stays.
The net plans in `docs/plans/` (adaptive resend, correction blending, own reconcile) need the same measurements; the planner checks whether one of them already brings a shim and shares it.

### PA-5 Browser and JS harness

About 45 steps live in the `--configure` page, the info page and the map editor, and the editor's JS has no tests at all (ISSUE 26-09-13-12, ISSUE 26-10-28-03).
- Logic: the editor and page scripts under QuickJS, hermetic, as ISSUE 26-09-13-12 already decided.
- DOM and pictures (decision D3): a headless browser (Playwright with Chromium or Firefox) driving the served page, with scripted clicks, DOM assertions and screenshots for the art critic; hermetic in Bazel or tagged `manual` and run by the orchestrator.
Converts the CFG browser steps (loadouts, host tab, arm picker, route viewer, setup wizard), the info page order and the map-editor round trips.

### PA-6 `scene_viewer` staging gaps

Steps marked "unphotographed: the scene viewer cannot ..." each name a missing staging flag. Group them into small plans:
- match summary screen and highlight screen; map-change panel; FFA score and flag column; role tags; spot pings;
- hit marker, including the blocked marker;
- ImGui popups (the loadout combo open), the funnel role step, the map-load progress box;
- tutorial phase staging (a tutorial step with its dialog), an energy override for full-lean flight, a mid-run 2D/3D swap, a render with culling off for an edge diff.
Also correct the stale "cannot" notes the triage found (the viewer has `--knowledge`, `--scoreboard`, `--backend 2d`, the player's own palette, VGS role pages).
The Docker dev image (`tools/docker/run.sh`) renders on lavapipe without a display; the planner checks whether that lets the orchestrator shoot batches inside an unattended run, which today needs a session that can leave the sandbox.

### PA-7 Perf baselines

`tools/bench` (scenarios, `--compare`, `compare.py`) and `tools/profile.sh` exist and are run by hand, once per perf plan, and every perf plan added its own before/after step.
- A `tools/perf_gate.sh <machine>` that runs the bench scenarios a fixed number of times, compares against stored baselines with `compare.py`, and fails on a regression beyond a threshold per scope.
- Baselines per named machine (decision D4: which machines, where the baselines live, who refreshes them after an intended change).
- The orchestrator runs it after merges that touch render, sync or the server tick, and weekly; the iGPU and target-machine steps become one periodic run on that machine instead of a step per plan.
- `profile.sh` symbol and frame-pointer checks (perf, valgrind) as a smoke run in the same script.

### PA-8 Two-process smoke

A smoke test that starts `./play --serve` (headless already) and one or two clients against it, and checks stdout lines, exit codes and files on disk: version refusal, `--configure` and launcher flags, replay recording on both sides, dedicated-server commands.
Clients need a renderer: lavapipe in the Docker image, or a client mode without a window (decision for the plan).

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
- route (b): about 250 visual steps whose scene script exists; decision D5 says whether an art-critic pass on the current scene batch retires such a step, or reduces it to a one-line "in motion" step.

## Decisions for the developer

- D1: where `scene_trace` expectations live (in the scene script or a sibling file).
- D2: the harness in-process only, or also on real sockets.
- D3: the browser harness: Playwright in Bazel (hermetic, heavier) or tagged `manual` and run by the orchestrator.
- D4: the perf machines and baseline ownership.
- D5: whether an art-critic verdict on a scene batch is enough to retire a visual step.

## State

- Triage done; 90 steps dropped; playtest rules in `docs/ORCHESTRATION.md` and the agent files.
- No piece planned yet. Next: PA-1, then PA-2.
