# PLAN-advent-shenanigans: the "... and shenanigans" sections of advent videos 2–5

Status: ready
Pair: normal
Backlog source: `docs/backlog/short-videos.md` ("Shenanigans: ... tumi swinging around imot on drop with the grapple", "imot doing donuts with grapple around the orb on drop", "friendly no-damage catapult by mortar from playtest", "tripple grapple merry go around from playtest"); runway `docs/plans/PLAN-RUNWAY-advent-videos.md` pieces V2-sh, V3-sh, V4-sh, V5-sh.
Concept sources: none (video tooling; no game rule changes).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The four shenanigans sections that videos 2–5 need: four short clips of grapple and rubber tricks from the 12-02 playtest, each about 5 s long, captured from one replay.
The scenes were found by scanning the replay, not from developer time marks, so V2-asm and the later assemblies are no longer waiting on the developer.

## Scope

- In:
  - `tools/capture/advent/shenanigans.sh`: builds `generated/advent/NN/shenanigans.mp4` for NN in 02 03 04 05, or for the one NN given as its argument.
  - Four camera tracks, `tools/capture/advent/NN/shenanigans.track`.
  - `tools/capture/advent/SHENANIGANS.md`: each clip's scene, window and capture line, as `02/README.md` does for V2.
- Out:
  - Assembly (titles, logo, ad still), which belongs to the V2-asm and V3..5-asm plans.
  - Any C++ or BUILD change.
  - Fixes to the capture issues listed under "Current state". A clip that hits one of them names the issue in its track comment.
  - The mortar catapult that the draft names for V4. It is not in the replays (see Design); V4 uses the rubber jump that the developer named instead.

## Current state

- Every scene is in one replay: `20261202-214646-ubd_drop-client-low.ubreplay` in the main checkout's `replays/` (snapshot 84, git-ignored). The roster there is imot = 0, tumi = 1, hendrik = 2.
  - Probe `advent-shenanigans-1` (`generated/probe/advent-shenanigans-1/`, BASE `4f60b0d`): the other eight replays hold no grapple attachment at all (`episodes=0`).
  - Its sanity line reproduced the known 90 m disc kill of the 21:11 drop file: `kill time_ms=210740 ... gap_mm=80554`, and the probe's own world read gave `gap_mm=80554`.
- How V2 captures (`tools/capture/advent/02/gameplay.sh`):
  - It builds `//src/unbound/app:main` and fills a config dir `generated/advent/02/config` from `configs/default.*.cfg` and the `*.hud.cfg` sets.
  - It reads the replays through `$(git rev-parse --path-format=absolute --git-common-dir)/../replays`.
  - It runs `./play --config-dir C --replay R --capture DIR --capture-from MS --capture-to MS --capture-track T --capture-hud SET`, then `python3 tools/capture/mux.py DIR OUT.mp4`.
- Track grammar: `src/unbound/shell/camera_track.hpp` `parseCameraTrack`.
  - The key lines are `pose`, `follow`, `orbit`, `look_at`, `pov`, `chase` and `speed @<ms> <percent> [ramp <ms>]`.
  - Every time is a multiple of 10 ms. A speed percent is a multiple of 5 in [5, 400] (`unbound/common/playback_speed.hpp`).
  - `chase` follows a projectile, not an agent.
  - `follow`/`orbit`/`chase` eyes are clipped against the map. `pose` and `look_at` eyes are never clipped.
  - `look_at <id> eye <x,y,z>` aims a fixed eye at the agent's centre.
  - An `orbit` with `rate 0` keeps a fixed world offset from its agent.
- Drop's small orbs (`maps/ubd_drop_source/ubd_drop.json`, `kind: sphere`, radius 1000 mm) include ones at (-38823, -144889, 9565) and (-64984, -178542, 9049) mm. The donut anchors below sit on them.
- Known capture issues near these shots:
  - `26-12-06-10`: a clipped track eye overshoots. Only `orbit` keys here can clip.
  - `26-12-06-12`: a flying grapple hook is drawn at whole-tick positions. All clips here run at 100 % or faster, so it does not show.
  - `26-12-06-06`: a follow camera sits inside walls. Drop has no walls near these scenes.
- `configs/no.hud.cfg` is the empty HUD set; these clips use `--capture-hud no`.

## Design

### The four scenes (probe `advent-shenanigans-2`, `generated/probe/advent-shenanigans-2/`, BASE `4f60b0d`)

All times are recording ms of the 214646 drop replay, and every window and key time is a multiple of 10.

| video | scene | facts from the probe | capture window | output length |
|---|---|---|---|---|
| 02 | tumi swings imot round on a tether hooked to imot | tumi's grapple is attached to imot from 493360 to 547060. In the best 5 s, 501100–506100, the tether sweeps 2.09 turns at a constant length of 13.8 m. Until about 503100 tumi stands near (-110, 2) m while imot runs the circle; after that both move. Revolutions complete at 503200 and 505200. | 500600–506100 | 5.50 s |
| 03 | imot does donuts round the small orb (-64.98, -178.54, 9.05) m, then is flung away | The grapple is attached to world structure 43 from 1562960, at a radius of 5.5–6.4 m and about 33 m/s. Turns 6–10 complete at 1572620, 1573720, 1574840, 1575960 and 1577060. The rope lets go between 1577380 and 1577480 (44.5 m/s), and imot flies north (velocity ≈ (-17, 39, -3) m/s) at 40–45 m/s for at least 4 s, 3.9–9.4 m above the map. | 1574000–1579400 | 5.40 s |
| 04 | imot's rubber jump, the highest in the file | imot falls onto a `grenade_impact_rubber` patch at (45.2, -165.2, 3.8) m at 82 m/s. Lowest sample: 165660 at z 5.2 m. Climbing at 80.2 m/s by 165760, at about 30 m/s near (36, -127) m by 173360, and still rising at z 484.7 m when the trace ends at 176960. The z trace (m): 110.8 at 164360, 28.7 at 165360, 58.5 at 166360, 135.0 at 167360, 257.0 at 169360, 385.8 at 172360, 444.0 at 174360, 480.2 at 176360. | 164400–176400, sped up after the bounce | 4.56 s |
| 05 | merry-go-round: tumi hooked to hendrik, hendrik to imot, imot to tumi | All three are attached (phase 2) in every 100 ms row from 669040 to 676040. In the best 5 s, 670040–675040, tumi sweeps 1.80 turns. The three stay 4.7–9.3 m apart inside x ∈ [-117, -97], y ∈ [52, 75] m, at z 3.1–7.1 m. | 669540–675040 | 5.50 s |

Spare scenes, not captured (in case the developer rejects one):
- V2: tumi on imot, 815400–893600 (2.42 turns over the episode).
- V3: imot on the orb at (-38.8, -144.9) m, 1451760–1462560 (7.85 turns, flung off at 43.5 m/s).
- V4: imot's second-highest rubber jump, patch 146400, apex 449.4 m at 157500.
- V5: the other three-way windows, 698500–736780 and 885500–893580.

The mortar catapult is not in the replays. Among the 58 velocity kicks the probe found (dvz ≥ 20 m/s or |dv| ≥ 30 m/s), the nearest mortar blast to any kicked agent is 155 m away, and every one of the top ten kicks is on a rubber patch.
So V4's shenanigans is the rubber jump. That is the developer's "super high rubber jumps" request of this session.

### Camera tracks (each file starts with the `# Drop replay 12-02 21:46 ...` comment line naming the scene, as the V2 tracks do)

`02/shenanigans.track`: an orbit round tumi. imot stays within 13.8 m of tumi, so with the eye 26 m out and 10 m up both stay in frame while the view turns.
```
orbit   @500600 1 radius 26000 height 10000 rate 20 phase 300 fov 70
```

`03/shenanigans.track`:
1. A fixed eye 23 m east-south-east of the orb, 6 m above it, aimed just below the orb's centre for the donuts.
2. At the release it turns to imot from the same eye.
3. Then it blends into a trailing orbit with a fixed world offset, so the fling reads as speed. Phase 294° puts the eye behind the flight direction (-17, 39).
```
pose    @1574000 eye -42000,-186500,15000 at -64984,-178542,8000 fov 65
look_at @1577460 smooth 300 0 eye -42000,-186500,15000 fov 65
orbit   @1578000 smooth 600 0 radius 14000 height 5000 rate 0 phase 294 fov 70
```

`04/shenanigans.track`:
1. Real time through the fall and bounce, from a fixed eye 31 m south-east of the patch, which tracks imot down and up again.
2. Speed eases to 400 % after the bounce.
3. From 172000 a follow camera behind and above imot looks down past his feet, so the height shows.
```
speed   @164400 100
look_at @164400 0 eye 73000,-179000,8000 fov 70
speed   @166400 400 ramp 400
follow  @172000 smooth 1000 0 eye 0,-3000,3000 at 0,3000,-15000 fov 75
```

`05/shenanigans.track`: a fixed eye about 32 m south-east of the group's middle, 12 m above it. The whole [-117, -97] × [52, 75] m box fits a 60° view at that distance.
```
pose    @669540 eye -82000,45000,16000 at -107000,63500,4000 fov 60
```

These keys are the starting point the coder ships. The coder may change an eye position, radius, height, phase or fov to fix one of the framing failures in the acceptance criteria. The windows, the speed keys and the key times may not change. Any change and its reason go into the track's comment.

### Length arithmetic

- With no speed key, a section is its window: 02 is 506100 − 500600 = 5500 ms, 03 is 5400 ms and 05 is 5500 ms.
- 04:
  - 164400–166400 at 100 % gives 2000 ms.
  - The 400 ms ramp from 100 % to 400 % averages 250 %, which gives 160 ms.
  - 166800–176400 at 400 % gives 9600 / 4 = 2400 ms.
  - Total 4560 ms.
- So each section lies in [4.4, 5.6] s, and the four together fit the "about 30 s" budget beside V2's 8 s feature and 8 s gameplay sections.

### `tools/capture/advent/shenanigans.sh`

- Shape: `#!/usr/bin/env bash`, the copyright line, a header comment in the style of `gameplay.sh`, `set -euo pipefail`, and `cd "$(git rev-parse --show-toplevel)"`.
- Arguments:
  - No argument builds 02 03 04 05 in that order.
  - One argument from {02, 03, 04, 05} builds that one.
  - Anything else prints `usage: tools/capture/advent/shenanigans.sh [02|03|04|05]` to stderr and exits 2.
- It runs `bazel build //src/unbound/app:main` once.
- Per NN:
  - `out=generated/advent/NN` and `config=$out/config`. If `$config/no.hud.cfg` is missing, fill the dir as `gameplay.sh` does: copy `configs/default.*.cfg` and `configs/{no,pov,video}.hud.cfg`, and write `player.<kind>` with `self_view = high`.
  - `rm -rf "$out/cap_shenanigans"`.
  - Run `./play --config-dir "$config" --replay "$replays/20261202-214646-ubd_drop-client-low.ubreplay" --capture "$out/cap_shenanigans" --capture-from FROM --capture-to TO --capture-track tools/capture/advent/NN/shenanigans.track --capture-hud no`, with FROM and TO from the window table.
  - Then `python3 tools/capture/mux.py "$out/cap_shenanigans" "$out/shenanigans.mp4"`.
- Each capture opens a hidden window and needs a display (as V2).
- `tools/capture/advent/SHENANIGANS.md` lists, per clip, the scene line from the table, the four capture lines in the README's `C`/`O`/`H` notation, and the spares.

### Blast radius

- No C++ header or BUILD file changes, so 0 dependent targets. `bazel build //...` and `tools/run_tests.sh` are unaffected.
- Six new files: the script, four tracks and SHENANIGANS.md. One module subtree (`tools/capture/advent/`). About 40–70 coder turns, mostly capture runs and looking at stills.

### Derived data

- None in the tree. The kernel hash and snapshot version are untouched.
- The clips depend on snapshot 84: the replay stops loading at the next snapshot bump, and the runway's branch rule covers that.
- `generated/advent/NN/shenanigans.mp4` is output and git-ignored.

## Acceptance criteria

1. `tools/capture/advent/shenanigans.sh` exists and is executable. With a bad argument (`shenanigans.sh 06`) it exits 2 and prints the usage line.
2. Each `tools/capture/advent/NN/shenanigans.track` (NN = 02..05):
   - parses (the capture runs);
   - holds the keys and times of the Design block for its NN, with the coder's framing changes written in comments;
   - every time in it is a multiple of 10.
3. The script's four capture lines use exactly the windows of the table, the replay `20261202-214646-ubd_drop-client-low.ubreplay` and `--capture-hud no`.
4. After `tools/capture/advent/shenanigans.sh` in the main checkout, each `generated/advent/NN/shenanigans.mp4` is 1920×1080 at 60 fps. Its `ffprobe` duration is within 50 ms of 5.50 s for 02, 5.40 s for 03, 4.56 s for 04 and 5.50 s for 05.
5. Framing, judged on stills the coder extracts to `generated/advent/NN/stills/shenanigans_*.png`. The frame numbers are listed in SHENANIGANS.md and come from the mp4 at the fractions given, taken as round(fraction × frame count):
   - 02 at 0.1, 0.5 and 0.9 of the clip: both tumi and imot fully in frame, and the tether visible in at least two of the three.
   - 03 at 0.2 and 0.5: imot and the orb in frame, and the rope visible. At 0.85: imot in frame and moving away from the orb.
   - 04 at 0.25, 0.28 and 0.31: imot and the ground near the patch in frame (the bounce). By the length arithmetic these are recording 165540, 165680 and 165810, around the lowest sample at 165660. At 0.95: imot in frame and the map far below.
   - 05 at 0.1, 0.5 and 0.9: all three agents in frame, and at least two ropes visible.
   - In every listed still, no eye is inside terrain or an orb, and no agent fills more than half the frame height.
6. `tools/capture/advent/SHENANIGANS.md` lists the four scenes, their windows and capture lines, the still frame numbers and the spares.
7. The commit messages name the four sections. No file outside `tools/capture/advent/` and this plan changes.

## Test contract

No public function, so there is nothing for the tester to test from headers.
The tester checks criteria 1–4 by running the script's usage path and, where a display exists, `ffprobe` on the outputs.
The smoke scenario is `tools/capture/advent/shenanigans.sh 05` followed by `ffprobe` of `generated/advent/05/shenanigans.mp4`.
Not tested: the exact eye positions (the coder may move them), and pixel content beyond the framing statements.

## Playtest steps

- P-REP-39 Advent shenanigans sections. Watch `generated/advent/02/shenanigans.mp4`, `03/`, `04/` and `05/` (rebuild with `tools/capture/advent/shenanigans.sh`; needs a display).
  - Correct:
    - 02: tumi swings imot round twice on a taut tether.
    - 03: imot circles the small orb about four times, then is flung north at about 44 m/s.
    - 04: imot drops onto the rubber patch and climbs to nearly 485 m, the last part at 4× speed.
    - 05: three players spin round each other, each tethered to the next.
  - Wrong: a player out of frame for more than a few frames, or a camera inside the hill or orb.
  - Over-corrected: the camera so far out that the ropes cannot be seen.
  - If a scene is not the one the developer remembers, the spares are in `tools/capture/advent/SHENANIGANS.md`.

## Sequencing

1. `tools/capture/advent/shenanigans.sh` with the usage path and the 02 capture line, plus `02/shenanigans.track`. Run it for 02, extract the stills and fix the framing.
2. `03/shenanigans.track` and its line in the script. Run, take stills, fix.
3. `04/shenanigans.track` and its line. Run, take stills, fix. Check the duration against 4.56 s.
4. `05/shenanigans.track` and its line. Run, take stills, fix.
5. `tools/capture/advent/SHENANIGANS.md`.

Each step leaves the tree green, because nothing is built by `bazel build //...`.
This plan's files do not overlap any other open plan, so it can run in parallel with any of them.

## Open questions

None.

## Ready checklist (planner)

- [x] No public function, so no API sketch is needed.
- [x] Every window and length was recomputed from the probe rows (the length arithmetic above).
- [x] The current-state claims are cited from `camera_track.hpp`, `playback_speed.hpp`, `gameplay.sh` and `ubd_drop.json`, read for this plan.
- [x] The scene premises rest on probes `advent-shenanigans-1` (sanity passed: kill gap 80554 mm both ways) and `advent-shenanigans-2`.
  - Round 2's own check "s1 ends at 3 turns" was mis-specified. Round 1 printed the net sweep (3.03); round 2 counts the largest excursion (k = 4), which a pendulum-like swing exceeds.
  - Round 2 agrees with round 1 on the one-way donuts: 10 turns against 10.36, and 7 against 7.85.
- [x] P-REP-39 is free (the last is P-REP-38). Every track time is a multiple of 10. No coder step says "with tests".
- [x] No dependency edge.
- [x] Blast radius 0. Six files, one subtree.
- [x] No sim change.
- [x] The acceptance criteria cover every "In" line.
- [x] Open questions are empty.
