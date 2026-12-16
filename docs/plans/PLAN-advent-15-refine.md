# PLAN-advent-15-refine: video 15 cuts after the first review

Status: ready
Pair: low
Backlog source: docs/backlog/advent-improve-15.md
Concept sources: none (capture data only; no game rule touched)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Video 15 ("highlights I") was reviewed by the developer after `PLAN-advent-15-reel` landed.
This plan changes four scenes:
- **The grab:** vorpalkitty's grab opens in tumi's first person (he fires and misses), then cuts to vorpalkitty's first person.
- **The double kill:** its instant replay holds long enough to show the second kill.
- **The rabbit hole long shot:** ends on a fixed camera at the victim instead of jumping back to the shooter, and loses its repeated bullet cam.
- **The shenanigans clip:** circles round the grapple pair instead of trailing imot.

Only capture data under `tools/capture/advent/15/` changes, plus one issue file.

Backlog, verbatim:

> * vorpal cap: start by tumi's perspective (he shots and misses, switch to vorpal first person for the grab)
> * double kill after: needs to stay few hundred ms more so the the kill on imot registers
> * the long distance on rabbit seems buggy: we have the bullet cam (following the disc, fine), but then the camera switches to tumi rather than doing a fixed camera of the exploding bush; also the bullet cam is repeated (don't....)
> * shenanigans needs wider cam that follows the pair on a circular route around the map; ideally, the camera really has the circular trajectory and has the two always in view, even if not centered, cam can stay in position shortly before the wrap around.

Developer decision in the planning session: the double kill is extended in the instant replay only. The orbit freezes at imot's death and the replay runs on at 25 %. imot's first-person clip `s5` stays as it is, because a first-person view cannot outlive its agent (see Current state).

## Scope

- **In:**
  - s4: a new tumi first-person capture `s4_tumi` (his miss) before the grab.
  - s4: vorpalkitty's grab in first person, merged into one capture `s4_pov` that runs from before the grab to the capture approach; the third-person capture `s4_grab` is dropped.
  - s5_replay: a `pose` key freezes the orbit at imot's death, and the capture runs 420 ms (recording) longer.
  - s6: after the bullet cam, a `pose` key holds a fixed camera beyond Busch through the hit; the `follow` back to tumi goes, and the s6 instant replay (`s6_replay`) is removed.
  - Shenanigans: `shenanigans.track.ubd` becomes a chain of `look_at` keys on imot along a circle inside the pair's route, holding still from 263300 on. This closes ISSUE 26-12-16-07.
  - `gameplay.sh`, `gameplay_edit.json`, `README.md` and the stills follow these changes.
- **Out:**
  - ISSUE 26-12-16-08 (m1 shows vorpalkitty with the flag) stays open; the montage cuts m1-m3 are untouched.
  - s3's bullet cam still ends in a `follow` on the shooter Busch, the same pattern the backlog calls buggy for s6. It is not in the draft, so it is a follow-up for the developer (see below).
  - `assemble.py`, `series.json` and the cards are unchanged.

## Current state

Read for this plan; HEAD 918bc7995.

- `tools/capture/advent/15/`: `gameplay.sh` (15 captures, then `tools/clip_edit/edit.py gameplay_edit.json`, then stills via `still CLIP FRAME NAME`), `shenanigans.sh` (one capture, `--capture-hud no`, stills at frames 241 and 450), `README.md` (scene, capture and still tables with expected and measured lengths), and the `*.track.ubd` files quoted below. No Bazel target references any file in this directory (grep over every BUILD.bazel).
- Track grammar and evaluator: `src/unbound/shell/camera_track.hpp`, `parseCameraTrack` and `cameraTrackShot`. The rules this plan relies on, quoted from its Doxygen:
  - `pose @<ms> [<blend>] eye <x,y,z> at <x,y,z> [fov <deg>]` and `look_at @<ms> [<blend>] <id> eye <x,y,z> [fov <deg>]`; eye and at in world mm.
  - "a key whose agent has left the world (dead or respawning) falls back to the first person until the agent is back; a `pose` key holds a shot instead".
  - "`pose`, `look_at` and `pov` keys are never clipped", so their eyes must be clear of the map; the probes check that.
  - Blends: "prev + (cur - prev) * w", with u = (t - at)/blend. A key may start exactly where the previous blend ends.
  - FOV is horizontal degrees (`src/unbound/render/fov.hpp`).
- A `pov <id>` key makes the shell call `spectator.followInstant(id, k_first)` (`src/unbound/shell/shell.cpp:720-730`). When that agent is no longer spectatable, the spectator camera "awaits it … and starts a flight to `top_pose`" (`src/unbound/ui/spectator_camera.hpp`, `step`). This is why the s5 first person cannot be extended past imot's death.
- `tools/capture/advent/15/s4.track.ubd` today:
  ```
  follow @596900 9 eye 0,-5000,1800 at 0,8000,0 fov 75
  speed  @597900 50 ramp 200
  speed  @598700 300 ramp 300
  pov    @599000 9
  speed  @610300 50 ramp 300
  follow @610800 9 eye 0,-5000,1800 at 0,8000,0 fov 75
  speed  @611500 100 ramp 200
  ```
  It is captured as `s4_grab` [596900, 599000] killfeed, `s4_pov` [599000, 610800] ego and `s4_cap` [610800, 612000] killfeed.
- `s5_replay.track.ubd`: `speed @2875400 25` and `orbit @2875400 8 radius 8000 height 2000 rate 60 phase 90 fov 70`. It is captured [2875400, 2875980] killfeed. imot (8) is killed at 2875970, so the clip ends 10 ms after.
- `s6.track.ubd`, from the bullet cam on:
  ```
  chase  @2401390 1 eye 0,-2500,600 at 0,4000,0 fov 70
  speed  @2401400 100 ramp 200
  speed  @2401900 25 ramp 200
  follow @2402220 1 eye 0,-4000,1500 at 0,12000,0 fov 70
  speed  @2402220 100 ramp 300
  ```
  It is captured as `s6_tp` [2401390, 2403400] killfeed. `s6_replay.track.ubd` (the bullet cam again at 50 %) is captured as `s6_replay` [2401390, 2402210].
- `shenanigans.track.ubd`: one `follow @242800 8 eye 0,-6000,2500 at 0,12000,0 fov 75` plus the speed keys below. It carries the link `# ISSUE 26-12-16-07 the follow rig loses tumi during the sprint`; the issue file is `docs/issues/low-26-12-16-07-advent-15-shenanigans-loses-tumi.md`.
- Assembled length today: gameplay expected 43397 (measured 43483), shenanigans 10354 (measured 10400).

## Design

All times are recording ms; all clip lengths are video ms at 60 fps.

Ramp costs (video ms per recording ms of a ramp) are taken from the earlier advent plans' measured table:

| ramp | factor |
|---|---|
| 100↔40 | 1.536 |
| 100↔50 | 1.389 |
| 50↔300 | 0.770 |
| 100↔30 | 1.748 |
| 100↔25 | 1.900 |

A constant stretch at p % costs 100/p.

### s4: tumi's miss, then vorpalkitty's grab in first person

Probe `probes/advent15-refine-1/` (BASE 918bc7995):
- tumi (6) fires a disc at 596880.
- It passes vorpalkitty's (9) centre at about 1.3 m at 597040 and flies on for more than 300 m, still in flight at 598700; it is a miss.
- At the fire, tumi is at (87.7, 128.0, 123.4) m and vorpalkitty at (120.4, 115.6, 128.8) m, moving at 49.9 m/s.
- vorpalkitty grabs at 598430.

The probe's fire time matched its sanity line exactly. Its closest-pass distance did not: it was 2.8 m against an expected value under 1.5 m, from sampling every 10 ms and a centre approximated as body + 900 mm. So the plan uses the fire time and the fact that the round flew on, not the exact 1.3 m.

New file `s4_tumi.track.ubd`:
```
# Dangerous crossing 12-15 22:06, tumi 6's disc at vorpalkitty 9 before the fast grab: fire 596880, passes him at 597040 and flies on.
pov   @594880 6
speed @596680 40 ramp 200
```
- Capture `s4_tumi` [594880, 597240], HUD ego.
- Expected length: 1800 + 200·1.536 + 360·2.5 = 3007.
- Its edit clip has `in_ms` 1000, the same knowledge warm-up as m1-m3. tumi's side starts knowing nothing, so the first 1000 ms of recording are cut.

`s4.track.ubd`:
- Replace the first key `follow @596900 9 eye 0,-5000,1800 at 0,8000,0 fov 75` with `pov    @596240 9`.
- Delete the line `pov    @599000 9`; that key is now redundant.
- Every other line stays.
- Update the header comment: "tumi's miss is s4_tumi; vorpalkitty's first person from before the grab to the capture approach, from behind at the capture."

Captures:
- `s4_grab` is removed.
- `s4_pov` becomes [596240, 610800], HUD ego, `in_ms` 1000. Expected length: 1660 + 200·1.389 + 600·2 + 300·0.770 + 11300/3 + 300·0.770 + 200·2 = 7767.
- The clip starts at recording 597240, the time `s4_tumi` cuts away. The recording time runs on across the cut.
- `s4_cap` [610800, 612000] is unchanged.

### s5_replay: freeze at imot's death

Probe `probes/advent15-refine-1/` evaluated `cameraTrackShot` on the current s5_replay track:
- imot is present at 2875960, 2875970 and 2875980.
- The orbit's eye and target at 2875960 are eye (116865,−16249,13599) / at (121114,−22645,11679) at sub-tick fraction 0 and eye (116803,−15796,13556) / at (121257,−22500,11544) at fraction 1. The pose below is their mean, so the cut moves the view by at most about 2° at 8 m.
- The sanity line held: the orbit eye at 2875400 sits at the centre + (0, 8000, 2200) mm.

The freeze goes at 2875960, a whole tick before the death, so no frame can show the absent-agent fallback.

Append to `s5_replay.track.ubd`:
```
pose  @2875960 eye 116834,-16022,13578 at 121186,-22572,11612 fov 70
```
- Header comment: "frozen at 2875960, 10 ms before imot dies, so the impaler hit and both kill lines show."
- Capture `s5_replay` becomes [2875400, 2876400]: 1000 ms at 25 % gives an expected 4000 (1680 more than today).

### s6: fixed camera beyond Busch, no repeated bullet cam

Probe `probes/advent15-refine-2/` (BASE 918bc7995; all three sanity lines passed):
- Busch's (2) centre 20 ms before the hit is (236657, −68892, 111470) mm.
- tumi's disc 50 ms before the hit is at (235913, −75053, 107527) mm, moving (12.4, 136.1, 70.1) m/s.
- 36 fixed eyes were tested. The chosen one stands 15 m beyond Busch along the disc's horizontal direction, 5 m to its side and 2 m up, looking at Busch. Measured:
  - its eye is clear;
  - Busch is in frame (|u|, |v| ≤ 0.9) with a clear line of sight over the last 150 ms;
  - the disc is in frame from at least 400 ms before the hit (2401820 or earlier, the start of the probe's window).

The side cameras of round 1 saw the disc for at most 100 ms, so the plan does not use them.

`s6.track.ubd`:
- Replace `follow @2402220 1 eye 0,-4000,1500 at 0,12000,0 fov 70` and `speed  @2402220 100 ramp 300` with:
  ```
  pose   @2402070 eye 233040,-53500,113470 at 236657,-68892,111470 fov 70
  speed  @2402500 100 ramp 300
  ```
- The cut at 2402070 is 150 ms before the hit, inside the window where the probe checked Busch.
- Header comment line 2 becomes: "First person to the fire, the bullet cam on the disc, then a fixed camera beyond Busch as the disc arrives."

Captures:
- `s6_tp` becomes [2401390, 2403000]. Expected length: 10·100/30 + 200·1.748 + 300 + 200·1.900 + 400·4 + 300·1.900 + 200 = 3433.
- `s6_replay` and `s6_replay.track.ubd` are deleted.

### Shenanigans: a circling camera

The pair's route from the attach (243400) to the pillar (264550) is close to a circle. An earlier probe's track of both players fits a centre C = (25000, 6000) mm, radius about 142 m, and they run anticlockwise from about 8° to 206° round it.

The camera's eye moves on a concentric circle inside the route:
- radius R, height z = H (world mm);
- it lags the pair's angle by 15°;
- it looks at imot (`look_at … 8`) with a horizontal FOV of 75°;
- one key every 500 ms, each blended linearly from the previous one;
- the pair's angle is the mean of their positions' angle about C at t−500, t and t+500, never decreasing;
- the last key arrives at 263300, where the speed returns to 100 %, and the camera holds still from there on: "cam can stay in position shortly before the wrap around".

Probe rounds:

| round | path | what it tried | result |
|---|---|---|---|
| 2 | `probes/advent15-refine-2/` | 72 settings, ending in a jump to the wrap's angle | best 0.928 of the video time both in view; the jump hid both |
| 3 | `probes/advent15-refine-3/` | 54 settings (R 80, 95, 110 m; H 50, 65, 80 m; lag 15, 30, 45°; stop at 263300 or glide on to the wrap angle) | winner R=110 m, H=80 m, lag 15°, stop at 263300 |
| 4 | `probes/advent15-refine-4/` | R=95 m, H=50 m at FOV 60° | rejected (see below) |

Every round had BASE 918bc7995, and every sanity line passed: imot at 255500 = (36.2, 146.4, 6.6) m, and the look_at centres its agent.

Round 3's winner:
- Every eye is clear of the map.
- Both players are in frame and unoccluded for 0.932 of the video time. The hidden runs (recording ms) are:

  | run | hidden | where |
  |---|---|---|
  | 255400-255460 | imot | at 400 % |
  | 262720-262920 | each in turn | at 400 % |
  | 264720-264840 | imot | behind the pillar the rope wraps, at 40 % |
  | 265440-265640 | tumi | after the release |

- At 255600 (still) and 264600 (still) both are in view.
- Distance to imot is 80-105 m.

Round 4 (the lower circle at FOV 60°, so the players look bigger) was rejected by the rule fixed before it ran: it hides imot for 240 ms of recording at 260900-261120, outside the pillar window.

New `shenanigans.track.ubd`. Copy the keys verbatim from round 3's winner; keep the header idea, drop the `# ISSUE 26-12-16-07` line, and drop the `follow` key:
```
# Drop 12-15 21:55, imot 8 grapples tumi 6 at 243400; both sprint with speed lances out; at 264550 the rope wraps a pillar.
# The eye circles inside the pair's route (centre 25,6 m, radius 110 m, 80 m up, 15 degrees behind them) looking at imot,
# one key every 500 ms; it stops at 263300 and holds through the pillar catch. Attach at 100 %, sprint at 400 %, catch at 40 %.
look_at @242800 8 eye 133871,-9716,80000 fov 75
look_at @243800 linear 500 8 eye 133997,-8824,80000 fov 75
look_at @244300 linear 500 8 eye 134186,-7354,80000 fov 75
look_at @244800 linear 500 8 eye 134463,-4858,80000 fov 75
look_at @245300 linear 500 8 eye 134702,-2098,80000 fov 75
look_at @245800 linear 500 8 eye 134907,1481,80000 fov 75
look_at @246300 linear 500 8 eye 134997,5212,80000 fov 75
look_at @246800 linear 500 8 eye 134955,9159,80000 fov 75
look_at @247300 linear 500 8 eye 134782,12924,80000 fov 75
look_at @247800 linear 500 8 eye 134440,17082,80000 fov 75
look_at @248300 linear 500 8 eye 133747,22553,80000 fov 75
look_at @248800 linear 500 8 eye 132451,29543,80000 fov 75
look_at @249300 linear 500 8 eye 130410,37444,80000 fov 75
look_at @249800 linear 500 8 eye 127659,45510,80000 fov 75
look_at @250300 linear 500 8 eye 124312,53298,80000 fov 75
look_at @250800 linear 500 8 eye 120437,60696,80000 fov 75
look_at @251300 linear 500 8 eye 116243,67438,80000 fov 75
look_at @251800 linear 500 8 eye 111741,73645,80000 fov 75
look_at @252300 linear 500 8 eye 106859,79479,80000 fov 75
look_at @252800 linear 500 8 eye 101235,85298,80000 fov 75
look_at @253300 linear 500 8 eye 94441,91311,80000 fov 75
look_at @253800 linear 500 8 eye 86297,97338,80000 fov 75
look_at @254300 linear 500 8 eye 76815,103032,80000 fov 75
look_at @254800 linear 500 8 eye 66175,108003,80000 fov 75
look_at @255300 linear 500 8 eye 54400,111998,80000 fov 75
look_at @255800 linear 500 8 eye 41786,114712,80000 fov 75
look_at @256300 linear 500 8 eye 28584,115942,80000 fov 75
look_at @256800 linear 500 8 eye 15218,115564,80000 fov 75
look_at @257300 linear 500 8 eye 2042,113578,80000 fov 75
look_at @257800 linear 500 8 eye -10472,110124,80000 fov 75
look_at @258300 linear 500 8 eye -22268,105326,80000 fov 75
look_at @258800 linear 500 8 eye -33492,99159,80000 fov 75
look_at @259300 linear 500 8 eye -44343,91390,80000 fov 75
look_at @259800 linear 500 8 eye -54285,82249,80000 fov 75
look_at @260300 linear 500 8 eye -62872,72170,80000 fov 75
look_at @260800 linear 500 8 eye -69927,61578,80000 fov 75
look_at @261300 linear 500 8 eye -75556,50592,80000 fov 75
look_at @261800 linear 500 8 eye -79907,39085,80000 fov 75
look_at @262300 linear 500 8 eye -82966,27054,80000 fov 75
look_at @262800 linear 500 8 eye -84666,14564,80000 fov 75
speed  @243800 400 ramp 300
speed  @263300 100 ramp 300
speed  @264200 40 ramp 200
speed  @265200 100 ramp 300
```
The capture window, the speed keys and therefore the length (10354 expected) and the still frames 241/450 of `shenanigans.sh` are unchanged; `shenanigans.sh` itself needs no edit.

### Edit list and lengths

The new `gameplay_edit.json` clip order is:

s1, s2 (fade), s3_pov (fade), s3_tp, s4_m1 (fade, in 1000), s4_m2 (in 1000), s4_m3 (in 1000), **s4_tumi (in 1000)**, **s4_pov (in 1000)**, s4_cap, s5 (fade), s5_replay, s6_pov (fade), s6_tp.

- That is 14 clips with five 200 ms fades through black, the same five as today.
- `s4_grab` and `s6_replay` are gone.
- Every changed clip's `out_ms` follows the file's existing rule: the measured length rounded down to 10 ms, minus 20.
- Expected gameplay length: today's expected 43397 + (7767 − 1000 − 4398) − 2709 + (3007 − 1000) + 1680 + 440 − 1640 = 45544.
- Video 15 (`assemble.py 15`, the reel's logo 2000, message 2500, title 1500, ad 4000, fades 5·300) comes to about 2000 + 2500 + 45544 + 1500 + 10354 + 4000 − 1500 ≈ 64.4 s.

### Stills

Frame = round(video ms · 60 / 1000) from the clip start, before any `in_ms`:

| still name | clip | frame | what it shows |
|---|---|---|---|
| `s4_tumi_597040` | s4_tumi | 150 | (1800 + 307 + 400 = 2507 ms) tumi's view, the disc passing vorpalkitty |
| `s4_pov_598430` | s4_pov | 156 | (1660 + 278 + 660 = 2598 ms) vorpalkitty's view at the grab |
| `s5_replay_2875900` | s5_replay | 120 | unchanged |
| `s5_replay_2876200` | s5_replay | 192 | (3200 ms) the frozen orbit, imot breaking up, both kill lines |
| `s6_tp_2402200` | s6_tp | 88 | (1463 ms) the fixed camera beyond Busch, the disc coming at him; replaces today's frame 89 |

Removed: `s4_grab_598430` and `s6_replay_2401800`.

### Blast radius

No C++, Python or BUILD file changes; nothing outside `tools/capture/advent/15/` but one issue file. `rdeps` of every touched file: 0 (not in any Bazel target).

Size:
- 4 tracks changed: s4, s5_replay, s6, shenanigans;
- 1 track added: s4_tumi;
- 1 track deleted: s6_replay;
- `gameplay.sh`, `gameplay_edit.json` and `README.md` changed;
- 1 issue file deleted.

10 files in all, about 20-40 coder turns plus the capture run.

### Derived data

`generated/advent/15/*.mp4`, the stills and `generated/advent/final/15.mp4` are regenerated by the scripts; nothing else is invalidated. The README's measured column is refilled from the new run.

## Acceptance criteria

- **`tools/capture/advent/15/s4_tumi.track.ubd`** exists with `pov @594880 6` and `speed @596680 40 ramp 200`.
  - `gameplay.sh` captures `s4_tumi` from `$r_dc` [594880, 597240] with HUD `ego`.
  - Its edit clip has `in_ms` 1000 and sits directly before `s4_pov`.
- **`s4.track.ubd`:**
  - Its first camera key is `pov @596240 9`.
  - It has no `follow @596900` line and no `pov @599000` line.
  - Its other lines are as in "Current state".
- **`gameplay.sh`:**
  - It has no `s4_grab` capture.
  - `s4_pov` is captured [596240, 610800] with HUD `ego`, and its edit clip has `in_ms` 1000.
- **`s5_replay.track.ubd`** ends with `pose @2875960 eye 116834,-16022,13578 at 121186,-22572,11612 fov 70`, and `s5_replay` is captured [2875400, 2876400].
- **`s6.track.ubd`:**
  - It has `pose @2402070 eye 233040,-53500,113470 at 236657,-68892,111470 fov 70` and `speed @2402500 100 ramp 300`.
  - It has no `follow` key.
  - `s6_tp` is captured [2401390, 2403000].
- **s6 replay removal:** `s6_replay.track.ubd` is deleted, and the strings `s6_replay` and `s4_grab` appear nowhere under `tools/capture/advent/15/`.
- **`shenanigans.track.ubd`:**
  - Its camera keys are exactly the 40 `look_at` lines above.
  - Its speed keys are unchanged.
  - It has no `follow` key and no `ISSUE 26-12-16-07` line.
- **The issue file** `docs/issues/low-26-12-16-07-advent-15-shenanigans-loses-tumi.md` is deleted, and `grep -rn "26-12-16-07"` finds nothing outside `docs/plans/`.
- **Every changed track parses:** `./play --replay … --capture-track` runs without a track error. `gameplay.sh` and `shenanigans.sh` run to completion and print no ffmpeg error.
- **`gameplay_edit.json`** has the 14 clips in the order of "Edit list and lengths" with exactly five fades.
- **Measured lengths (README):**

  | capture | expected | allowed range |
  |---|---|---|
  | `s4_tumi` | 3007 | 2950-3100 |
  | `s4_pov` | 7767 | 7650-7900 |
  | `s5_replay` | 4000 | 3950-4080 |
  | `s6_tp` | 3433 | 3350-3550 |
  | `gameplay.mp4` | 45544 | 44500-46700 |

- **The README:**
  - The scene table names tumi's miss and the fixed Busch camera.
  - The capture table matches the scripts and has the measured column refilled.
  - The still list matches "Stills".
  - The note "Every victim is visible in the shooter's first person at the fire" is extended to `s4_tumi_597040`.
- **Stills (each a file named in "Stills"; the reviewer and art critic read them):**
  - `s4_tumi_597040` shows vorpalkitty and the disc near him.
  - `s4_pov_598430` shows vorpalkitty's first person (no third-person body in the centre).
  - `s5_replay_2876200` shows the orbit view with the killfeed's impaler line naming imot.
  - `s6_tp_2402200` shows Busch in the middle of the frame and the disc's trail coming toward him.
  - `shenanigans_255600` and `shenanigans_264600` both show imot and tumi.
- **Scope:** no file outside `tools/capture/advent/15/` and the one issue file changes.

## Test contract

No public function changes, so there is nothing for the tester. The checks are the capture run, the measured lengths and the stills in the acceptance criteria.

Do not test exact pixel positions in stills.

## Playtest steps

The new step `P-REP-104` supersedes P-REP-101 (the orchestrator deletes P-REP-101 at merge).

- P-REP-104 Advent video 15, "highlights I". From the main checkout, with a display: run `tools/capture/advent/15/gameplay.sh` and `tools/capture/advent/15/shenanigans.sh`, then `python3 tools/capture/advent/assemble.py 15`. Watch `generated/advent/final/15.mp4` at 1080p.
  - Correct:
    - the card "thanks for the playtest, guys!" follows the logo, the "!" sits on the baseline like the other letters;
    - six scenes on four maps;
    - each kill's slow motion starts before the shot and is back to normal speed within half a second after the hit, except the two held hits:
      - the s5 replay holds about 1.7 s after imot's death, its frozen camera showing imot break up and the second kill line appear;
      - s6's fixed camera holds about 1.9 s after Busch's burst before the scene ends;
    - the four tumi cuts read as one quick sequence (three hits, then the miss) and the cut from tumi's miss to vorpalkitty's first person keeps the motion going;
    - s6 has one bullet ride, then the fixed camera, and no repeat;
    - in the shenanigans clip the camera visibly travels round a curve while both players and the rope stay in frame, then holds still before the pillar catch;
    - nothing stutters at a speed change or at the s5 replay's freeze.
  - Wrong:
    - a cut lands on a first-person view of an unrelated player (a key named an absent agent);
    - the s5 replay jumps by more than a few degrees at the freeze;
    - the s6 fixed camera shows no disc before the burst;
    - the shenanigans camera swings wildly or loses both players for longer than a blink outside the pillar catch;
    - a slow-motion stretch drags on after the hit outside the two held hits.

## Sequencing

Each step leaves a green tree: nothing here is built or tested by Bazel.

1. **Tracks:**
   - add `s4_tumi.track.ubd`;
   - edit `s4.track.ubd`, `s5_replay.track.ubd`, `s6.track.ubd` and `shenanigans.track.ubd`;
   - delete `s6_replay.track.ubd`;
   - delete the issue file `low-26-12-16-07-…`.

   Commit.
2. **`gameplay.sh`:**
   - add the `s4_tumi` capture after `s4_m3`;
   - drop `s4_grab`;
   - change the `s4_pov`, `s5_replay` and `s6_tp` windows;
   - drop `s6_replay`;
   - update the stills to the table;
   - update the header comment (s4: "tumi's miss, then vorpalkitty's grab in first person"; s6: "the bullet cam, then a fixed camera on Busch").

   Update `gameplay_edit.json` to the clip list with provisional `out_ms` = expected − 20. Commit.
3. **Capture and record:**
   - run `gameplay.sh` and `shenanigans.sh` (display needed);
   - set every changed `out_ms` from the measured lengths;
   - rerun `tools/clip_edit/edit.py` (or `gameplay.sh`);
   - fill the README tables and still list;
   - check the stills against the acceptance criteria.

   Commit.

This can run in parallel with any plan that does not touch `tools/capture/advent/15/`.

## Out of scope / follow-ups

- **s3 bullet cam:** s3's bullet cam ends in `follow @2545840 7` behind the shooter Busch, the same pattern the backlog calls buggy for s6. A fixed camera at Katar would need its own probe; the developer decides whether to file it.
- **Bigger players in the shenanigans clip:** a lower circle (95 m, 50 m up, FOV 60°) frames the players about twice as large but hides imot behind a tower for 240 ms of recording at 400 % (60 ms of video), `probes/advent15-refine-4/`. Its track is in that probe's `output.txt` if the developer prefers it.
- **Issue 08:** ISSUE 26-12-16-08 (m1 with the flag) is unchanged.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief` (no API change).
- [x] Every number has a source (probes refine-1 to refine-4, the ramp table, the current tracks) and every length was recomputed.
- [x] Current state cited from the files read at 918bc7995.
- [x] Camera premises carry probe results with passed sanity lines. Exception: round 1's closest-pass distance failed its sanity line and is not used; only the fire time and the round flying on are.
- [x] Playtest step P-REP-104 is free and supersedes P-REP-101; issue 26-12-16-07 exists; all track times are 10 ms multiples.
- [x] No dependency edge; blast radius 0 targets.
- [x] Simulation untouched.
- [x] Acceptance covers every In line.
- [x] Open questions empty.
