# PLAN-advent-02-clips: video 2's "Grab a flag" and "Midair a friend" sections

Status: ready
Pair: art-ultra
Backlog source: docs/backlog/short-videos.md, video 2:
- Feature: "Grab a flag (3x 3s shots of the bot routes shortly before grab, fast forward to cap)".
- Gameplay: "Midair a friend (3s with shot, slowdown until hit [...]; first person and then 'bullet cam' (camera following the disc a bit above and behind it, stopping for a good perspective on the hit))".

Developer decisions:
- section budgets: feature 8 s, gameplay 7 s;
- gameplay: "a compilation of all the midair hits (with >20m distance) from the only viable rabbit_hole replay, with the longest kill getting the bullet-cam treating, the other is just a quick cut of the shot until hit";
- then "extract all the midair candidates and take the most impressive ones (distance + relative movement speed score)";
- agents run all captures, outside the sandbox, one command at a time.

Concept sources: none (video content). Probes `generated/probe/replay-highlights-{3,4}/` (BASE `cdc9c94`, plans-only on top of `1b304de`).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Video 2 of the advent calendar needs two finished sections, each one mp4 at 1920×1080, 60 fps:
- "Grab a flag" (8.00 s): three route bots, each shown shortly before its grab, then fast-forwarded to its capture.
- "Midair a friend" (7.00 s): the rabbit replay's two best midairs, a quick first-person cut and then a first-person shot that slows down and rides the disc into the hit.

The title cards, the shenanigans section, the logo and the ad still are assembled by a later plan; this plan delivers the two section files and the committed scripts that rebuild them.

## Scope

- In:
  - `tools/capture/advent/02/` with:
    - `feature.sh` (scene_replay runs, captures, mux, edit);
    - `feature_edit.json`;
    - `gameplay_a.track`, `gameplay_b.track`;
    - `gameplay.sh`;
    - `gameplay_edit.json`;
    - `README.md` (what each file makes, in two lines each);
  - the outputs `generated/advent/02/feature.mp4` and `generated/advent/02/gameplay.mp4` (git-ignored, rebuilt by the scripts);
  - stills for the art check.
- Out:
  - title cards, shenanigans, logo, ad still, the whole-video edit (the assembly plan);
  - any code change;
  - music.

## Current state

- **`scene_replay --route-agent 0=<file>`** (`docs/status/network.md` "Scripted replays"; demo `tools/scene_replay/scenes/demo_c_route_runner.sh`):
  - the route bot takes the route's suit, weapons and team and starts in the air over the route's spawn;
  - its grab and capture times equal `route_replay`'s for the same file;
  - `--digest -` prints `flag t_ms=<ms> kind=grabbed|captured ...` lines (`tools/scene_viewer/scene_digest.hpp:41`).
- **Route times** (probe 4, `route_replay`, all `end=captured`, return times within 40 ms of the documented search values):

  | route file | map | grab_ms | capture_ms |
  |---|---|---|---|
  | `routes/katabatic_ta.json` | katabatic_ta | 71400 | 94840 |
  | `routes/raindance_t1.json` | raindance_t1 | 24970 | 43490 |
  | `routes/dangerous_crossing_t2.json` | dangerous_crossing_t2 | 39780 | 65090 |
- **Capture** (`docs/status/network.md` "Offline replay capture"; `app/replay_capture.hpp`):
  - `./play --replay F --capture DIR [--capture-fps 60] [--capture-size 1920x1080] [--capture-hud video|pov|no] [--capture-view third] [--capture-from MS] [--capture-to MS] [--capture-track T]` writes frame PNGs and `audio.wav`;
  - `python3 tools/capture/mux.py DIR OUT.mp4` makes the mp4, whose t = 0 is `--capture-from`;
  - defaults: 60 fps, 1920×1080;
  - `--capture-view third` makes the start follow the viewer in third person.
- **Camera tracks** (`shell/camera_track.hpp` `parseCameraTrack`; example `tools/capture/examples/demo_a_chase.track`):
  - `pov @ms <id>`;
  - `chase @ms <id> eye <r,f,u> at <r,f,u> [fov]`, which gives no shot once its round is gone;
  - `orbit @ms <id> radius height rate [fov]`;
  - `speed @ms <percent> [ramp <ms>]`, 5 % steps up to 400 %, ramps smoothstep;
  - times are recording ms, multiples of 10.
- **`clip_edit`** (`tools/clip_edit/edit.py`):
  - clip keys `file`, `in_ms`, `out_ms`, `speed_percent` (100..10000, silent when ≠ 100), `audio`, `xfade_ms`, `transition`;
  - a clip's length is floor((out − in) × 100 / speed);
  - paths resolve against the edit list's directory;
  - joins without `xfade_ms` are hard cuts.
- **First-person views:**
  - `PLAN-follow-first-person-viewmodel` (ready) makes a followed agent's first person show its weapon. This plan's gameplay captures need it merged, else the POV shows no weapon.
  - `PLAN-replay-pov-knowledge` (merged) draws enemies by the POV agent's knowledge.
- **Rabbit replay** `replays/20261202-203218-ubd_rabbit_hole-client-low.ubreplay` (format 9, snapshot 84):
  - `replays/` is git-ignored and exists only in the main checkout. A worktree must read it by the main checkout's path: `$(git rev-parse --path-format=absolute --git-common-dir)/../replays/`.
  - The next snapshot bump makes the file unreadable, so this plan's gameplay capture must run before any plan that bumps the snapshot version.
- **Rabbit midairs** (probe 4 CAND700, the 700 mm rule of `PLAN-replay-highlights-scan`; times recording ms; agents 0 and 1; the recorder is agent 1):

  | hit | fire | shooter → target | distance | rel. speed | score | round in recorded world |
  |---|---|---|---|---|---|---|
  | 520450 | 520120 | 1 → 0 | 46836 mm | 48.6 m/s | 71.1 | 6 of 7 flight samples |
  | 504520 | 504220 | 0 → 1 | 41638 mm | 15.4 m/s | 49.3 | 4 of 7 |

  - These are the only rebuilt midairs of 20 m or more; both are hits, not kills.
  - The file's two midair kills (107 s, 13.9 m; 129 s, 16.4 m) are under 20 m.
  - Score = distance in m + 0.5 × relative speed in m/s (`midairScore`).
  - So the bullet cam goes to the 520450 hit: the highest score, and its round is in the recorded world for at least 80 % of its flight.
  - The 504520 hit gets the quick cut.

## Design

All files under `tools/capture/advent/02/`; outputs and intermediates under `generated/advent/02/` (git-ignored).

The scripts are plain bash (`set -euo pipefail`, run from the repo root). Each capture line in them is also listed in `README.md`. The agent runs every `./play ... --capture` as its own command outside the sandbox, as the developer decided; the scripts' remaining lines (scene_replay, mux, edit) may run inside the sandbox.

### Feature section, "Grab a flag" (8.00 s)

Per route r with grab G and capture C (table above):
1. `bazel-bin/tools/scene_replay/scene_replay --out generated/advent/02/<r>.ubreplay --map <map> --mode ctf --route-agent 0=routes/<r>.json --viewer 0 --until 100000 --digest generated/advent/02/<r>.digest` (after `bazel build //tools/scene_replay:scene_replay //src/unbound/app:main`).
   - The digest's `kind=grabbed` and `kind=captured` `t_ms` must equal G and C. If they differ by Δ, every number below for that route shifts by Δ, and the commit message says so.
2. Capture `./play --replay generated/advent/02/<r>.ubreplay --capture generated/advent/02/cap_<r> --capture-view third --capture-hud video --capture-from <G−1400> --capture-to <C+600>`, then `python3 tools/capture/mux.py generated/advent/02/cap_<r> generated/advent/02/<r>.mp4`.
3. `feature_edit.json`: `output` 1920×1080, 60 fps, crf 18. Six clips, in order katabatic_ta, raindance_t1, dangerous_crossing_t2, two per route, hard cuts. Paths are `../../../../generated/advent/02/<r>.mp4`.
   - Clip a: `in_ms` 0, `out_ms` 1600, `audio` true: the approach and the grab at 1400.
   - Clip b: `in_ms` 1600, `out_ms` C + 400 − (G − 1400), at `speed_percent` p_r: the fast run home through the capture.

| route | capture-from | capture-to | clip b in–out | raw ms | p_r | clip b length |
|---|---|---|---|---|---|---|
| katabatic_ta | 70000 | 95440 | 1600–25240 | 23640 | 2215 | 1067 ms |
| raindance_t1 | 23570 | 44090 | 1600–20320 | 18720 | 1754 | 1067 ms |
| dangerous_crossing_t2 | 38380 | 65690 | 1600–27110 | 25510 | 2393 | 1066 ms |

Total length: 3 × 1600 + 1067 + 1067 + 1066 = 8000 ms. Lengths are floor(raw × 100 / p): 2364000 / 2215 = 1067.3; 1872000 / 1754 = 1067.3; 2551000 / 2393 = 1066.0.

`feature.sh` runs steps 1–3 for the three routes and finally `python3 tools/clip_edit/edit.py tools/capture/advent/02/feature_edit.json generated/advent/02/feature.mp4`.

### Gameplay section, "Midair a friend" (7.00 s)

Replay R = the rabbit file by the main checkout's path. HUD `no` (the section is pure picture; titles come with the assembly).

- **Clip A**, the quick cut: shooter 0's first person, fire 504220, hit 504520.
  - `gameplay_a.track`: `pov @503420 0`.
  - Capture `--capture-from 503420 --capture-to 506000 --capture-track tools/capture/advent/02/gameplay_a.track --capture-hud no`.
  - The mp4's t = 0 is 800 ms before the fire.
- **Clip B**, the bullet cam: shooter 1's first person, slowing into the shot, riding the disc, then an orbit on the target at the hit.
  - `gameplay_b.track`, verbatim:
    ```
    # Rabbit replay 12-02, agent 1's 46.8 m midair on agent 0: fire 520120, hit 520450.
    pov     @518900 1
    speed   @519700 25 ramp 400
    chase   @520180 1 eye 0,-800,200 at 0,4000,0 fov 70
    orbit   @520440 0 radius 5000 height 1000 rate 20 fov 70
    speed   @520900 100
    ```
  - The chase starts 60 ms after the fire, because the round is missing from the first recorded sample after its fire (probe 4: 6 of 7 samples). The orbit cuts in at 520440, 10 ms before the hit, while the round still exists. The chase eye and target are those of `demo_a_chase.track`, which worked on a disc.
  - Capture `--capture-from 518900 --capture-to 521000 --capture-track tools/capture/advent/02/gameplay_b.track --capture-hud no`.
  - Its length L_B is read from the mp4 (frame count / 60, in ms, rounded down to a multiple of 10). The track's time remap makes it about 4.7–5.0 s; the exact value comes from the capture.
- **`gameplay_edit.json`**: 1920×1080, 60 fps, crf 18.
  - Clip A `in_ms` 0, `out_ms` 7000 − L_B, `audio` true.
  - Clip B `in_ms` 0, `out_ms` L_B, `audio` true, hard cut.
  - Total 7000 ms. The chosen L_B goes into the commit message.
- `gameplay.sh`: the two captures, the two muxes, the edit.

### Stills for the art check

`ffmpeg -ss <s> -i <mp4> -frames:v 1 generated/advent/02/stills/<name>.png` at:
- feature.mp4 1.2 s (katabatic approach), 4.0 s (raindance approach), 6.5 s (dangerous crossing approach);
- gameplay.mp4 1.0 s (clip A before the fire), and in clip B the first chase frame plus the first orbit frame (their times from L_B and the remap, listed in the commit message).

### Blast radius

No code: 7 new files in `tools/capture/advent/02/`, no BUILD targets, no rdeps. About 40 coder turns, most of them capture runs (each about 1–3 min of rendering).

### Derived data

The section mp4s and stills under `generated/advent/02/` (ignored); no state or format change.

## Acceptance criteria

- The seven files exist under `tools/capture/advent/02/`; `gameplay_b.track` equals the block above; both tracks parse (`./play --replay R --capture-track T` with no parse error, or `parseCameraTrack` via the existing `camera_track_test` example pattern).
- `python3 tools/clip_edit/edit.py tools/capture/advent/02/feature_edit.json /dev/null --dry-run` and the same for `gameplay_edit.json` exit 0.
- `feature_edit.json` has the six clips of the table, with lengths summing to 8000 ms; `gameplay_edit.json` has two clips summing to 7000 ms.
- The commit message lists:
  - each route's digest grab and capture `t_ms` (equal to the table, or the shift Δ applied);
  - L_B;
  - `ffprobe` durations of `feature.mp4` (8.00 s ± 1 frame) and `gameplay.mp4` (7.00 s ± 1 frame).
- The stills exist and the art critic passes them.
  - Route clips: the bot is in frame, third person, before the grab.
  - Clip A: a first-person weapon is visible.
  - Clip B: the chase frame shows the disc ahead of the camera, and the orbit frame shows the target at the hit.

## Test contract

No code, so no tests. The tester has nothing to add; the edit lists are checked by `--dry-run` above.

## Playtest steps

- P-REP-34 Advent video 2 sections. Watch `generated/advent/02/feature.mp4` and `gameplay.mp4`.
  - Correct:
    - three route bots, each seen just before and at its grab, then a visibly fast run home ending at the capture;
    - a first-person midair at about 42 m;
    - a first-person shot that slows down, follows the disc from behind and above, and cuts to a view of the hit.
  - Wrong:
    - a bot missing from frame or the grab not shown;
    - a frame where the chase camera jumps to the replay's default camera mid-flight;
    - the first-person view without a weapon.
  - Over-corrected: the fast-forward so fast that the capture is not recognisable (then lower p_r and shorten clip a, keeping 8.00 s).

## Sequencing

1. Feature section: `feature.sh`, `feature_edit.json`, the three scene runs, captures and the edit. It needs no other plan.
2. Gameplay section: the tracks, `gameplay.sh`, `gameplay_edit.json`, the captures and the edit.
   - Starts after `PLAN-follow-first-person-viewmodel` merges, and before any snapshot-version bump.
   - If the chase capture shows the default camera in any frame between 520180 and 520440, move the chase start later in 10 ms steps up to 520250 and say so in the commit message. If that does not help, replace the chase key by `look_at @520180 0 eye <shooter's position at the fire, from the replay>` and say so.
3. README.md and stills.

Steps 1 and 2 are independent.

## Out of scope / follow-ups

- The assembly of video 2 (logo sting, title cards "grab a flag" / "midair a friend" / "... and shenanigans" from `tools/logo/make_title.py`, shenanigans clip from the developer's marks, ad still): `PLAN-advent-02-assembly`, once the developer gives the shenanigans replay and marks and the ad text.
- A server-high recording of a rabbit match would make every midair exact and give more than two candidates.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real: no API.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (probe 4: route times, fire and hit times, round presence) with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; track times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no code).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
