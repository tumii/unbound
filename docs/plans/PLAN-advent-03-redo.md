# PLAN-advent-03-redo: dumb-fire crossing with the heavy's POV, a wall-side raindance burst, disc-then-chaingun on katabatic, the fast lance

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-advent-videos-2-4.md, "video 03":
> dangerous crossing: heavy should use dumb fire (no targeting laser), the cuts are a bit too fast, first angle is good, second angle is good, but then, back up in time for 1s and show the ego perspective of the heavy a bit before the capper is visible.
> raindance: splash damage through the floor that can be seen is more of a bug, let the heavy aim for either the right or the left wall next to the door.
> katabatic: fusor first, then change go chaingun (choreography currently is hard to understand (disc misses, but blue explosion))
> lance: take the fast lance, not the standing one; a still cam of the hit and the crumpling (like in the current final video) should be there, too.

The developer's decisions:
- Dangerous crossing: "Pov ends scene, no hard cut at the kill but let the animation play out".
- Fusor = disc launcher, near miss.
- The ego HUD goes on every POV shot.
- The fast lance's vanishing corpse is fixed in code (`PLAN-replay-follow-hud-debris.md`).

Concept sources: none (capture scripts, scene actions, camera tracks)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 4 of the advent 02–04 redo (list in `PLAN-advent-ad-card.md`). **Waits for** `PLAN-advent-02-redo.md` step 1 (`tools/capture/advent/config.sh`) and for `PLAN-replay-follow-hud-debris.md` (the ego minimap and compass, and the lance corpse).

## Goal

Video 03's feature and gameplay sections show the four fixes from the draft. The assembled video is 28–32 s long.

## Scope

- In, under `tools/capture/advent/03/`:
  - `feature.sh`: config via `advent_config`; a `capture` helper with name and HUD arguments; the dumb-fire tap; the raindance look and fire; the katabatic disc-then-chaingun; a fourth capture (the DC POV).
  - `feature_dangerous_crossing_t2.track`: the two fixed angles only.
  - New `feature_dangerous_crossing_t2_pov.track`.
  - `feature_katabatic_ta.track`: starts at 68300.
  - `feature_edit.json`.
  - `gameplay.sh`: `advent_config`; the fast capture uses the `ego` set.
  - `gameplay_fast_edit.json`.
  - `FEATURE.md` and `GAMEPLAY.md`.
- In: `tools/capture/advent/series.json`, 03 `"sections": {"gameplay": "gameplay_fast.mp4"}`. One value; `PLAN-advent-ad-card.md` changes other keys of the same file.
- Out:
  - `gameplay_standing.*` (still built, no longer used by the series);
  - 03 shenanigans;
  - the assembly (the runway's last step).

## Current state

All files read for this plan; probes are under `generated/probe/`, BASE `92763ec` unless named.

- `03/feature.sh`:
  - It builds its own config block (defaults with `self_view = high`).
  - `capture <map> <from> <to>` runs `./play ... --capture-view third --capture-hud video --capture-track "$here/feature_$map.track"` and muxes to `$out/<map>.mp4`.
  - Dangerous crossing:
    - heavy `suit=heavy,team=2,x=133467,y=224522,z=110800,yaw=-120,slot=4,weapons=$hw;boom_blaster;none`, actions `1:aim_lead:0@0`, `1:fire@39780`;
    - expects `flag t_ms=39780 kind=grabbed agent="bot_light"` and `kill t_ms=39950 killer="bot_light" victim="bot_light" weapon=none cause=environment`;
    - capture 39000–40500.
  - Raindance:
    - heavy at `x=-153152,y=223590,yaw=54.5`, `1:look:54.5,-12@0`, `1:fire@22670`;
    - expects `kill t_ms=23740 ... weapon=mortar` and no grab;
    - capture 22200–24600.
  - Katabatic:
    - reference run `--until 71000`; `look_keys` prints chaingun keys 67500–69900 (capper at t−500, z+900) and one disc key at 70300 (capper at 70400, z+3900);
    - actions `"${aim[@]}" --do "1:fire_hold:2400@67500" --do "1:switch:3@70000" --do "1:fire@70400"`;
    - expects `kill t_ms=71970 ... weapon=mine_explosive` and no grab;
    - capture 68800–72700.
- `feature_dangerous_crossing_t2.track`:
  - `pose @39000 eye 143077,209161,113772 at 129217,217161,111772 fov 80`;
  - `pose @39600 eye 132047,212063,112972 at 133034,224772,111772 fov 90`;
  - `speed @39750 40 ramp 100`;
  - `pose @39840 eye 132766,220308,113272 at 124717,209367,111772 fov 80`;
  - `speed @40050 100 ramp 100`.
- `feature_katabatic_ta.track`: `follow @68800 1 eye 1200,-3500,3000 at 0,25000,-6000 fov 70`, `pose @70850 eye 198221,203876,37000 at 183221,210876,33000 fov 75`.
- `feature_edit.json`: DC 100–1900, raindance 100–2400, katabatic 100–3900. `feature.mp4` is 7.90 s.
- Dumb fire:
  - `laser:<ms>` with the large carrier current flips the dumb-fire latch (`tools/scene_viewer/scene_script.hpp:215–221`).
  - Probe `advent-redo-2`: with `--do "1:laser:20@500"` added, fire 39780 gives the same digest as today: grab 39780, kill 39950, drop 39950.
- Raindance (probe `advent-redo-3`):
  - Today's shot bursts at (−102454, 294647, 49350), below the slab, inside the door width.
  - `1:look:53.5,-9.0@0` with `1:fire@22620` bursts at 23710 at (−100339, 294899, 53842). That is on the inner ring's south face, 764 mm east of the door edge x = −101103, above the slab z 52769.
  - Digest: `kill t_ms=23710 killer="bot_heavy" victim="bot_light" weapon=mortar cause=explosion`, no `kind=grabbed`.
  - The pick follows the round's pre-set rule: the closest to a door edge among the no-grab kills.
- Katabatic (probe `advent-redo-4`, base `advent-redo-3`), run `kd4_68800_0_72000`:
  - actions `1:switch:3@66800`; one look key at 68600 toward the capper's reference position at 69100 (dz 0); `1:fire@68800`; `1:switch:4@69200`; look keys every 100 ms from 69400 to 72000 (capper at t−500, z+900); `1:fire_hold:2600@69400`.
  - The disc bursts at 69000 at (193579, 220227, 32160): 7.1 m from the capper, 29.3 m from the heavy. The capper takes no damage from it.
  - The heavy then fires 47 chaingun rounds.
  - Digest: `kill t_ms=71970 killer="bot_heavy" victim="bot_light" weapon=mine_explosive`, no grab. The probe's reference run used `--until 74000`.
- `03/gameplay.sh`:
  - `gameplay_fast` is drop replay 212413, 1280330–1284330, track `gameplay_fast.track`, HUD `killfeed`.
  - The track: `pov @1280330 0`, `speed @1282730 25 ramp 300`, a fixed `pose @1283030` beside the victim, `speed @1283630 100 ramp 300`. Kill at 1283330.
  - `gameplay_fast_raw.mp4` is 6.40 s, and `gameplay_fast_edit.json` cuts 0–4250.
  - The victim's corpse vanishes about 30 ms after the kill: `PLAN-replay-follow-hud-debris.md`, probe `advent-redo-3`.
- `series.json`: 03 `"sections": {"gameplay": "gameplay_standing.mp4"}`.
- Lengths today: `final/03.mp4` 26.82 s = 6.90 (framing) + 7.90 + 6.60 + 5.42. `PLAN-advent-ad-card.md` adds 1.50 s.

## Design

### `feature.sh`

1. Replace the config block with `source tools/capture/advent/config.sh` and `advent_config "$config"`.
2. `capture` becomes
   ```bash
   # capture <map> <name> <from> <to> <hud> [play args...]: <map>'s scene replay through
   # feature_<name>.track with HUD set <hud>, muxed to <name>.mp4.
   ```
   It runs `./play --config-dir "$config" --replay "$out/$map.ubreplay" --capture "$out/cap_$name" --capture-hud "$5" --capture-track "$here/feature_$name.track" --capture-from "$3" --capture-to "$4" "${@:6}"`, then `mux.py` to `$out/$name.mp4`.
3. Dangerous crossing:
   - Add `--do "1:laser:20@500"` before `--do "1:aim_lead:0@0"`. The expects are unchanged.
   - Captures:
     - `capture dangerous_crossing_t2 dangerous_crossing_t2 39000 39840 video --capture-view third`
     - `capture dangerous_crossing_t2 dangerous_crossing_t2_pov 38840 40840 ego`
4. Raindance:
   - `--do "1:look:53.5,-9.0@0" --do "1:fire@22620"`; expect `kill t_ms=23710 killer="bot_heavy" victim="bot_light" weapon=mortar cause=explosion`; `expect_no_grab`.
   - Capture `raindance_t1 raindance_t1 22200 24600 video --capture-view third`.
5. Katabatic:
   - Reference run `--until 72000`.
   - `look_keys`'s END block prints:
     - first the disc key `look(x[69100], y[69100], z[69100], 68600)`, with the same `missing` check;
     - then, for `t = 69400; t <= 72000; t += 100`, `look(x[t-500], y[t-500], z[t-500] + 900, t)`.
   - The scene's action tail becomes:
     ```bash
     "${medium_actions[@]//@:/2:}" \
     --do "1:switch:3@66800" "${aim[@]:0:2}" --do "1:fire@68800" --do "1:switch:4@69200" \
     "${aim[@]:2}" --do "1:fire_hold:2600@69400"
     ```
     `aim` holds `--do key` pairs, so `[0:2]` is the disc key. This is the probe's order.
   - The expects are unchanged. No digest check pins the disc's miss; the probe pins it, and the 6.80 s still shows it.
   - Capture `katabatic_ta katabatic_ta 68300 72700 video --capture-view third`.
6. The header comment says what each scene now does.

### Tracks

`feature_dangerous_crossing_t2.track`:
```
# Dangerous crossing: a heavy in the side niche of the flag house blasts the grabbing light into the far wall, its gun on dumb fire.
# A fixed eye on the flag house axis looking at the flag, then an eye showing the stand and the heavy in its right bay.
pose    @39000 eye 143077,209161,113772 at 129217,217161,111772 fov 80
pose    @39600 eye 132047,212063,112972 at 133034,224772,111772 fov 90
```

`feature_dangerous_crossing_t2_pov.track`:
```
# The heavy's first person from 1 s before the second angle ends, through the shot and the light's death, at full speed.
pov     @38840 1
```

`feature_katabatic_ta.track`: the `follow` key moves to `@68300` (same eye). The comment reads "the tower heavy fires a disc that bursts beside the light, then the chaingun; the light trips a floating shock mine, passes the flag and dies on a ground mine". The `pose @70850` line is unchanged.

`feature_raindance_t1.track`: unchanged. The burst lies 23.7° left of the fixed eye's axis, inside its 75° view (computed from the eye, the look target and the burst point). The still below checks it.

### Edit lists and lengths

`feature_edit.json` clips, in order:

| file | in | out | ms |
|---|---|---|---|
| `dangerous_crossing_t2.mp4` | 100 | 840 | 740 |
| `dangerous_crossing_t2_pov.mp4` | 0 | 2000 | 2000 |
| `raindance_t1.mp4` | 100 | 2400 | 2300 |
| `katabatic_ta.mp4` | 400 | 4400 | 4000 |

- Feature: 9.04 s.
- The DC POV starts at 38840 = 39840 (angle 2's end) − 1000, the draft's "back up 1 s". It runs 1110 ms past the kill at 39950, with no cut at the kill.
- The katabatic cut starts at 68700, 100 ms before the disc fires.

`gameplay.sh`:
- `advent_config`;
- `gameplay_fast` with `--capture-hud ego`; the track is unchanged (the POV draws the player layout, the fixed eye the ego set's spectator layout, which is the event log alone);
- `gameplay_standing` keeps `killfeed`.

`gameplay_fast_edit.json`: `out_ms` 5650.
- By the track's speed keys (a ramp runs at the mean of its two speeds), raw 5650 ms is recording ≈ 1283850, 520 ms after the kill: about 1.57 s of quarter-speed crumple.

`series.json`: `"03": {..., "sections": {"gameplay": "gameplay_fast.mp4"}}`.

Assembled 03: 6.90 + 1.50 + 9.04 + 5.65 + 5.42 = 28.51 s.
- If `final/03.mp4` measures under 28.00 s, `gameplay_fast_edit.json`'s `out_ms` rises in steps of 250 up to 6400 until it is 28.00 s or more. That is the only fallback.

### Docs

- `FEATURE.md`: the four new clips, the numbers above with their probes, the new commands, `feature.mp4` 9.04 s.
- `GAMEPLAY.md`: the fast row's length (5.65 s), the `ego` HUD, and that the series uses `gameplay_fast.mp4`.

### Blast radius

- Shell, JSON and Markdown only: `rdeps` of `series.json` is 5 (the assembly tests), and the value change keeps the schema.
- Size: 11 files.
- About 40–60 coder turns, most spent waiting for captures.

### Derived data

- Regenerated, not committed: `generated/advent/03/*.mp4`.
- `final/03.mp4` is the runway's last step.

## Acceptance criteria

- `tools/capture/advent/03/feature.sh` exits 0, so every `expect` held: DC kill 39950, raindance kill 23710 and no grab, katabatic kill 71970 and no grab.
- `ffprobe` gives `feature.mp4` 9.04 ± 0.02 s.
- Stills in `generated/advent-03-redo/`, named in the commit message, from `feature.mp4`:
  - 0.40 s: angle 1;
  - 1.00 s: angle 2 with the heavy in its bay;
  - 1.40 s: the heavy's first person, gun and HUD drawn, no laser beam;
  - 2.80 s: the light's death in the heavy's view;
  - 3.90 s: the raindance shell burst on the wall beside the door, not under the slab;
  - 6.80 s: the katabatic disc burst beside the light;
  - 7.60 s: chaingun tracers.
- `katabatic_ta.digest` has no `kind=grabbed` line; `grep 'laser:20@500' tools/capture/advent/03/feature.sh` matches.
- `gameplay.sh` exits 0. In `gameplay_fast.mp4`:
  - at 1.00 s the skier's first person draws the ego HUD;
  - at 4.60 s and 5.40 s the victim's corpse pieces lie on the ground (needs `PLAN-replay-follow-hud-debris.md`).
- `series.json` 03 names `gameplay_fast.mp4`; `bazel test //tools/capture/advent/...` passes.

## Test contract

No C++ or Python change. The existing assembly tests cover `series.json`'s shape. The tester has nothing to add.

## Playtest steps

- P-REP-51 Advent 03 redo.
  - Watch `generated/advent/03/feature.mp4` and `gameplay_fast.mp4` at 1080p.
  - Right:
    - DC: two fixed angles, then the heavy's first person, with the light coming in, blasted, dying, no cut at the kill and no laser beam;
    - raindance: the burst on the wall beside the door;
    - katabatic: the disc bursts beside the light first, then the chaingun fires;
    - lance: first person, then the fixed eye with the corpse falling apart and staying.
  - Wrong:
    - a red laser from the heavy;
    - the burst visible through the floor;
    - the chaingun before the disc;
    - the corpse gone within a few frames.

## Sequencing

1. After `PLAN-advent-02-redo.md` step 1: `feature.sh` and `gameplay.sh` use `advent_config`, plus the new `capture` helper with the old three calls translated (`<map> <map> ... video --capture-view third`). It runs and renders as before.
2. DC: laser tap, the two tracks, the two captures.
3. Raindance look and fire, and its expect.
4. Katabatic: the reference length, `look_keys`, the action tail, the track.
5. `feature_edit.json`, `FEATURE.md`.
6. `gameplay.sh` ego HUD, `gameplay_fast_edit.json`, `series.json`, `GAMEPLAY.md`.
7. After `PLAN-replay-follow-hud-debris.md` has landed: render all and take the stills.

Steps 1–6 each leave the scripts runnable. Disjoint from the 04 redo's files except `series.json` (04 does not change it).

## Open questions

None.

## Ready checklist (planner)

- [x] No API; the shell helper's contract is its comment.
- [x] Every number has a source:
  - `advent-redo-2` dumb fire;
  - `advent-redo-3` raindance (rule fixed before the run);
  - `advent-redo-4` katabatic (rule fixed before the run; the pick has the most rounds, then the closest miss);
  - the lengths from `ffprobe` of today's files and the speed rule.
- [x] Every "Current state" claim is cited from files read.
- [x] Premises carry probe results; all sanity rows held in rounds 2–4.
- [x] Playtest ID P-REP-51 is free; track times are 10 ms multiples; no "with tests" in coder steps.
- [x] Open questions empty.

Not established by probe:
- the frames of the new DC POV, the raindance burst in the fixed eye, and the katabatic disc in the over-shoulder view (geometry argued, not captured);
- the exact length of the lance cut after the ramp (computed from the speed rule; the fallback covers it).
